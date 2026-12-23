#pragma once
// Power save on the device (v0.4): the owner's level (setting power_level), stepped up while the battery is low.
// The rules are in power_policy.h (host-tested); this applies them. Main loop only.
#include "power_policy.h"

namespace services {
    namespace power_save {

        void init();  // after config::load(), before the UI and the backlight
        void update();  // main loop: reads the battery every few seconds, starts/stops APRS and HamAlert
        power::Level level();  // in force: the owner's level or the battery's step-up, whichever is higher
        bool automatic();  // the battery stepped it up above the owner's level (the status button's amber dot)
        const power::Limits& limits();  // of level()
        void owner_picked();  // the owner chose a level: the step-up starts again from there

    }  // namespace power_save
}  // namespace services
