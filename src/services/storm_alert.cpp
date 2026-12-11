#include "storm_alert.h"
#include "weather_manager.h"
#include "../hw/led_rgb.h"
#include <Arduino.h>
#include <time.h>
#include "../core/edition_gen.h"
#if QRP_HAS(WEATHER)

namespace services {
    namespace storm_alert {
        namespace {
            storm::State current = storm::State::None;
            uint32_t at = 0;
            bool quiet = false;
            uint32_t checked = 0;
            int forced = 0;  // screenshot build only
        }  // namespace

        void update() {
            if (checked && millis() - checked < 5000) return;
            checked = millis() | 1;
            const auto& cur = weather_manager::get_current();
            const auto& fc = weather_manager::get_forecast();
            const time_t now = time(nullptr);
            const uint32_t now_utc = now > 1600000000 ? (uint32_t)now : 0;  // 0 until the clock is set
            current = storm::state(cur.valid, cur.icon, cur.dt, fc.valid ? fc.blocks : nullptr, fc.valid ? 8 : 0, now_utc, at);
            if (forced == 1) current = storm::State::Now;
            if (forced == 2) {
                current = storm::State::Soon;
                at = now_utc ? now_utc + 3600 : 0;
            }
            if (current == storm::State::None) quiet = false;  // the next storm alerts again
            hw::led_rgb::set_storm_alert(current != storm::State::None && !quiet);
        }

        storm::State state() { return current; }
        uint32_t expected_utc() { return at; }
        bool silenced() { return quiet; }

#ifdef QRP_SCREEN_TOOLS
        void debug_force(int state) {
            forced = state;
            checked = 0;  // apply now
            update();
        }
#endif

        void silence() {
            quiet = true;
            hw::led_rgb::set_storm_alert(false);
        }
    }  // namespace storm_alert
}  // namespace services
#endif  // QRP_HAS(WEATHER)
