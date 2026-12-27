// Касания: запоминает точку и повторяет нажатие, пока палец удерживается
#include "AutoPlace.hpp"

#include <android/looper.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <pl/Input.hpp>

namespace autoplace {
namespace {

// Коды MotionEvent
constexpr int DOWN = 0, UP = 1, MOVE = 2, CANCEL = 3, PDOWN = 5, PUP = 6;

JavaVM *g_vm = nullptr;
bool g_on = false;        // кнопка АВТО
bool g_pick = false;      // ждём касание для запоминания точки
float g_px = -1, g_py = -1;
float g_radius = 90;
int g_cps = 10;

struct Pointer { int id; float x, y; };
std::vector<Pointer> g_game;  // пальцы, которые "видит" игра
bool g_owned = false;         // текущий жест пересылает мод
int g_autoId = -1;            // палец на кнопке блока
float g_ax = 0, g_ay = 0;
bool g_pressed = false;
int64_t g_downTime = 0;
int g_timer = -1;

int64_t uptimeMs() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

jobject currentActivity(JNIEnv *env) {
    jclass at = env->FindClass("android/app/ActivityThread");
    jobject thread = env->CallStaticObjectMethod(at, env->GetStaticMethodID(
        at, "currentActivityThread", "()Landroid/app/ActivityThread;"));
    jobject map = env->GetObjectField(thread,
        env->GetFieldID(at, "mActivities", "Landroid/util/ArrayMap;"));
    jclass mapCls = env->FindClass("android/util/ArrayMap");
    jint n = env->CallIntMethod(map, env->GetMethodID(mapCls, "size", "()I"));
    jmethodID valueAt = env->GetMethodID(mapCls, "valueAt", "(I)Ljava/lang/Object;");
    for (jint i = 0; i < n; ++i) {
        jobject rec = env->CallObjectMethod(map, valueAt, i);
        jclass rc = env->GetObjectClass(rec);
        if (env->GetBooleanField(rec, env->GetFieldID(rc, "paused", "Z"))) continue;
        return env->GetObjectField(rec,
            env->GetFieldID(rc, "activity", "Landroid/app/Activity;"));
    }
    return nullptr;
}

// Короткое сообщение на экране
void toast(const char *text) {
    JNIEnv *env = nullptr;
    if (!g_vm ||
        g_vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK) return;
    if (env->PushLocalFrame(16) != 0) return;
    jobject activity = currentActivity(env);
    if (activity) {
        jclass cls = env->FindClass("android/widget/Toast");
        jobject t = env->CallStaticObjectMethod(cls, env->GetStaticMethodID(cls, "makeText",
            "(Landroid/content/Context;Ljava/lang/CharSequence;I)Landroid/widget/Toast;"),
            activity, env->NewStringUTF(text), 0);
        if (t) env->CallVoidMethod(t, env->GetMethodID(cls, "show", "()V"));
    }
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
    env->PopLocalFrame(nullptr);
}

// Отправляет событие в игру, минуя перехватчик касаний
void send(int action, int index) {
    JNIEnv *env = nullptr;
    if (!g_vm || g_game.empty() ||
        g_vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK) return;
    if (env->PushLocalFrame(64) != 0) return;

    jclass propCls = env->FindClass("android/view/MotionEvent$PointerProperties");
    jclass coordCls = env->FindClass("android/view/MotionEvent$PointerCoords");
    jclass evCls = env->FindClass("android/view/MotionEvent");
    const jint n = static_cast<jint>(g_game.size());
    jobjectArray props = env->NewObjectArray(n, propCls, nullptr);
    jobjectArray coords = env->NewObjectArray(n, coordCls, nullptr);
    for (jint i = 0; i < n; ++i) {
        jobject p = env->NewObject(propCls, env->GetMethodID(propCls, "<init>", "()V"));
        env->SetIntField(p, env->GetFieldID(propCls, "id", "I"), g_game[i].id);
        env->SetIntField(p, env->GetFieldID(propCls, "toolType", "I"), 1);
        env->SetObjectArrayElement(props, i, p);
        jobject c = env->NewObject(coordCls, env->GetMethodID(coordCls, "<init>", "()V"));
        env->SetFloatField(c, env->GetFieldID(coordCls, "x", "F"), g_game[i].x);
        env->SetFloatField(c, env->GetFieldID(coordCls, "y", "F"), g_game[i].y);
        env->SetFloatField(c, env->GetFieldID(coordCls, "pressure", "F"), 1.0f);
        env->SetFloatField(c, env->GetFieldID(coordCls, "size", "F"), 1.0f);
        env->SetObjectArrayElement(coords, i, c);
    }
    jmethodID obtain = env->GetStaticMethodID(evCls, "obtain",
        "(JJII[Landroid/view/MotionEvent$PointerProperties;"
        "[Landroid/view/MotionEvent$PointerCoords;IIFFIIII)Landroid/view/MotionEvent;");
    jobject ev = env->CallStaticObjectMethod(evCls, obtain,
        jlong(g_downTime), jlong(uptimeMs()), jint(action | (index << 8)), n,
        props, coords, 0, 0, 1.0f, 1.0f, 0, 0, 0x1002 /* touchscreen */, 0);

    jobject activity = currentActivity(env);
    if (activity && ev) {
        // Метод лаунчера: передаёт касание дальше в игру и не вызывает перехватчик снова.
        // window.superDispatchTouchEvent не подходит: игра (GameActivity) получает касания
        // в Activity.onTouchEvent, а он при этом не вызывается.
        jmethodID toGame = env->GetMethodID(env->GetObjectClass(activity),
            "dispatchTouchEventToGame", "(Landroid/view/MotionEvent;)Z");
        if (toGame) env->CallBooleanMethod(activity, toGame, ev);
        else LOG("dispatchTouchEventToGame not found");
    } else {
        LOG("no activity or event");
    }
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
    if (ev) env->CallVoidMethod(ev, env->GetMethodID(evCls, "recycle", "()V"));
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
    env->PopLocalFrame(nullptr);
}

int indexOf(int id) {
    for (size_t i = 0; i < g_game.size(); ++i)
        if (g_game[i].id == id) return int(i);
    return -1;
}

void gameDown(int id, float x, float y) {
    if (indexOf(id) >= 0) return;
    if (g_game.empty()) g_downTime = uptimeMs();
    g_game.push_back({id, x, y});
    const int i = int(g_game.size()) - 1;
    send(i == 0 ? DOWN : PDOWN, i);
}

void gameUp(int id, bool cancel = false) {
    const int i = indexOf(id);
    if (i < 0) return;
    send(cancel ? CANCEL : (g_game.size() == 1 ? UP : PUP), cancel ? 0 : i);
    g_game.erase(g_game.begin() + i);
}

void setTimer(long ms) {
    if (g_timer < 0) return;
    itimerspec s{};
    s.it_value.tv_sec = s.it_interval.tv_sec = ms / 1000;
    s.it_value.tv_nsec = s.it_interval.tv_nsec = (ms % 1000) * 1000000;
    timerfd_settime(g_timer, 0, &s, nullptr);
}

int onTick(int fd, int, void *) {
    uint64_t n = 0;
    if (read(fd, &n, sizeof(n)) <= 0 || g_autoId < 0) return 1;
    if (g_pressed) gameUp(g_autoId);
    else gameDown(g_autoId, g_ax, g_ay);
    g_pressed = !g_pressed;
    return 1;
}

// Таймер живёт в UI-потоке, поэтому гонок с касаниями нет
bool ensureTimer() {
    if (g_timer >= 0) return true;
    ALooper *looper = ALooper_forThread();
    if (!looper) return false;
    g_timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if (g_timer < 0) return false;
    ALooper_addFd(looper, g_timer, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, onTick, nullptr);
    return true;
}

void stopAuto() {
    setTimer(0);
    g_autoId = -1;
    g_pressed = false;
}

bool onTouch(const pl::input::TouchEvent &e) {
    if (e.action == DOWN) {
        stopAuto();
        g_game.clear();
        g_owned = !g_pick && g_on && g_px >= 0 && ensureTimer();
    }
    // Точку можно указать любым пальцем
    if (g_pick && (e.action == DOWN || e.action == PDOWN)) {
        g_px = e.x; g_py = e.y; g_pick = false;
        LOG("point %.0f %.0f", g_px, g_py);
        toast("Точка сохранена");
    }
    if (!g_owned) return false;  // выключено: всё работает как обычно

    switch (e.action) {
        case DOWN:
        case PDOWN:
            if (g_on && g_autoId < 0 && std::hypot(e.x - g_px, e.y - g_py) <= g_radius) {
                g_autoId = e.pointerId;
                g_ax = e.x; g_ay = e.y;
                g_pressed = true;
                gameDown(e.pointerId, e.x, e.y);
                setTimer(500 / std::max(g_cps, 1));
            } else {
                gameDown(e.pointerId, e.x, e.y);
            }
            break;
        case MOVE: {
            if (e.pointerId == g_autoId) { g_ax = e.x; g_ay = e.y; }
            const int i = indexOf(e.pointerId);
            if (i >= 0) { g_game[i].x = e.x; g_game[i].y = e.y; send(MOVE, 0); }
            break;
        }
        case UP:
        case PUP:
            if (e.pointerId == g_autoId) stopAuto();
            gameUp(e.pointerId);
            break;
        case CANCEL:
            stopAuto();
            if (!g_game.empty()) gameUp(g_game.front().id, true);
            g_game.clear();
            break;
        default:
            break;
    }
    return true;
}

}  // namespace

void initTouch(JavaVM *vm) {
    g_vm = vm;
    pl::input::registerTouchCallback(onTouch);
}

void setActive(bool on) {
    g_on = on;
    toast(!on ? "AUTO выключен" : g_px < 0 ? "Сначала нажмите SET" : "AUTO включён");
    if (!on) stopAuto();
    LOG("auto %d", int(on));
}

void pickPoint() {
    g_pick = true;
    toast("Коснитесь кнопки блока");
    LOG("waiting for point");
}

void setCps(int cps) { g_cps = cps; }
void setRadius(float radius) { g_radius = radius; }

}  // namespace autoplace
