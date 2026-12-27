// Меню лаунчера: модуль, настройки и две кнопки на экране
#include "AutoPlace.hpp"

#include <cstdlib>
#include <string>
#include <string_view>

#include <pl/ModMenu.hpp>

namespace autoplace {
namespace {

constexpr const char *MODULE = "autoplace.main";

void onToggle(std::string_view, bool enabled) {
    if (!enabled) setActive(false);
}

void onConfigChanged(std::string_view, std::string_view key, std::string_view value) {
    const int n = std::atoi(std::string(value).c_str());
    if (key == "cps") setCps(n);
    else if (key == "radius") setRadius(float(n));
}

void onAutoButton(std::string_view, pl::modmenu::ButtonEvent event, float value) {
    if (event == pl::modmenu::ButtonEvent::StateChanged) setActive(value > 0.5f);
}

void onSetButton(std::string_view, pl::modmenu::ButtonEvent event, float) {
    // Down приходит сразу при нажатии, а кнопка Hold подсвечивается, пока её держат
    if (event == pl::modmenu::ButtonEvent::Down) pickPoint();
}

}  // namespace

bool registerMenu(const std::string &modId) {
    const bool module = pl::modmenu::ModuleBuilder(MODULE, "Auto Place")
        .description("Repeats the place button while you hold it")
        .modId(modId)
        .defaultEnabled(true)
        .config("cps", "CPS", pl::modmenu::ConfigType::SliderInt, "10", "2", "20")
        .config("radius", "Button radius", pl::modmenu::ConfigType::SliderInt, "90", "30", "200")
        .onToggle(onToggle)
        .onConfigChanged(onConfigChanged)
        .registerModule();

    const bool autoButton = pl::modmenu::ButtonBuilder("autoplace.toggle", "Auto Place")
        .moduleId(MODULE).modId(modId).label("AUTO")
        .behavior(pl::modmenu::ButtonBehavior::Toggle)
        .stylePreset(pl::modmenu::ButtonStylePreset::Accent)
        .onEvent(onAutoButton)
        .registerButton();

    const bool setButton = pl::modmenu::ButtonBuilder("autoplace.pick", "Auto Place point")
        .moduleId(MODULE).modId(modId).label("SET")
        .behavior(pl::modmenu::ButtonBehavior::Hold)
        .onEvent(onSetButton)
        .registerButton();

    LOG("menu: module=%d auto=%d set=%d", int(module), int(autoButton), int(setButton));
    return module && autoButton && setButton;
}

}  // namespace autoplace
