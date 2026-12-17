#pragma once
// Power save policy: level -> limits, and the low-battery step-up. Host-safe (test/test_power).
#include <stdint.h>

namespace services {
    namespace power {

        enum Level : uint8_t { Off = 0,
                               Saver = 1,
                               Max = 2 };  // stored as a setting: keep the values

        struct Limits {
            uint8_t backlight_max;  // 0-255, the scale of config brightness
            uint16_t sleep_max_s;  // screen sleep after at most this long; 0 = no limit
            bool cycling;  // screen cycling allowed
            uint8_t download_factor;  // the weather's download interval (and stale age) x this
            bool stop_live;  // APRS and HamAlert stopped
            bool modem_sleep;  // WiFi modem sleep (device-tested 3.5 h with APRS and HamAlert up, 2026-12-17)
        };

        inline Limits limits(Level l) {
            switch (l) {
                case Saver: return {128, 300, true, 1, false, false};
                case Max:   return {64, 60, false, 3, true, true};
                default:    return {255, 0, true, 1, false, false};
            }
        }

        constexpr int SAVER_BELOW = 30;  // battery percent
        constexpr int MAX_BELOW = 15;
        constexpr uint8_t LOW_READINGS = 3;  // in a row: a voltage dip under WiFi transmit doesn't step up

        // Low-battery step-up. Latches the highest level the battery asked for until the owner picks a level; never
        // lowers the owner's own choice; not saved. Without a battery monitor (percent < 0) it never steps up.
        struct StepUp {
            Level latched = Off;
            Level pending = Off;  // what the last readings asked for
            uint8_t count = 0;  // readings in a row asking for `pending`

            Level update(int battery_percent, Level chosen) {
                if (battery_percent >= 0) {
                    const Level want = battery_percent < MAX_BELOW ? Max : battery_percent < SAVER_BELOW ? Saver
                                                                                                         : Off;
                    count = want == pending && count < LOW_READINGS ? count + 1 : want == pending ? count
                                                                                                  : 1;
                    pending = want;
                    if (want > latched && count >= LOW_READINGS) latched = want;
                }
                return latched > chosen ? latched : chosen;
            }

            bool automatic(Level chosen) const { return latched > chosen; }

            void owner_picked() {
                latched = pending = Off;
                count = 0;
            }
        };

        // The picker's text: the settings, not an estimated saving; lines of at most 49 characters.
        inline const char* level_text(Level l) {
            switch (l) {
                case Saver: return "Saver: backlight up to 50 %, sleep after 5 min";
                case Max:   return "Max: backlight 25 %, sleep 1 min, cycling off\nWiFi sleeps, weather 3x rarer, no APRS/HamAlert";
                default:    return "Off: no limits";
            }
        }

    }  // namespace power
}  // namespace services
