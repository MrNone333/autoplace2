#pragma once
#include <jni.h>

#include <android/log.h>
#include <pl/Mod.hpp>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "AutoPlace", __VA_ARGS__)

namespace autoplace {

// Подключается один раз при загрузке мода
void initTouch(JavaVM *vm);
// Регистрирует модуль и кнопки в меню лаунчера
bool registerMenu(const std::string &modId);

void setActive(bool on);   // кнопка AUTO
void pickPoint();          // кнопка SET
void setCps(int cps);
void setRadius(float radius);

}  // namespace autoplace
