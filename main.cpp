// Точка входа: жизненный цикл мода, как в BedrockTools
#include "AutoPlace.hpp"

class AutoPlaceMod {
public:
    static AutoPlaceMod &instance() {
        static AutoPlaceMod mod;
        return mod;
    }

    bool load(pl::mod::ModContext &context) {
        LOG("load");
        autoplace::initTouch(context.javaVm());
        return true;
    }

    // Меню регистрируется при включении мода, а не при загрузке
    bool enable(pl::mod::ModContext &context) {
        LOG("enable");
        if (!mMenuRegistered) mMenuRegistered = autoplace::registerMenu(context.id());
        return true;
    }

    bool disable(pl::mod::ModContext &) {
        autoplace::setActive(false);
        return true;
    }

    bool unload(pl::mod::ModContext &) {
        autoplace::setActive(false);
        mMenuRegistered = false;  // лаунчер сам убирает меню выгруженного мода
        return true;
    }

private:
    bool mMenuRegistered = false;
};

PL_REGISTER_MOD(AutoPlaceMod, AutoPlaceMod::instance())
