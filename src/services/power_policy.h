#pragma once
// Power save policy: level -> limits, and the low-battery step-up. Host-safe (test/test_power).
#include <stdint.h>
#include <stdio.h>

namespace services {
    namespace power {

        enum Level : uint8_t { Off = 0,
                               Saver = 1,
                               Max = 2,
                               Rover = 3,  // owner 2026-12-21: on the move; APRS, HamAlert and the GPS stay on
                               GpsOnly = 4 };  // only from Rover's step-up, never stored
        // Stored as a setting (0-3, keep the values); the picker's order, least saving first.
        constexpr uint8_t STORED_MAX = Rover;
        constexpr Level PICKER[] = {Off, Saver, Rover, Max};

        struct Limits {
            uint8_t backlight_max;  // 0-255, the scale of config brightness
            uint16_t sleep_max_s;  // screen sleep after at most this long; 0 = no limit
            bool cycling;  // screen cycling allowed
            uint8_t download_factor;  // the weather's download interval (and stale age) x this
            bool stop_live;  // APRS and HamAlert stopped
            bool modem_sleep;  // WiFi modem sleep (device-tested 3.5 h with APRS and HamAlert up, 2026-12-17)
            bool wifi_off;  // the radio off (GPS only): the GPS keeps the clock and the trace
        };

        inline Limits limits(Level l) {
            switch (l) {
                case Saver:   return {128, 300, true, 1, false, false, false};
                case Max:     return {64, 60, false, 3, true, true, false};
                case Rover:   return {128, 60, false, 3, false, true, false};
                case GpsOnly: return {64, 60, false, 3, true, false, true};
                default:      return {255, 0, true, 1, false, false, false};
            }
        }

        constexpr int SAVER_BELOW = 30;  // battery percent
        constexpr int MAX_BELOW = 15;
        constexpr uint8_t LOW_READINGS = 3;  // in a row: a voltage dip under WiFi transmit doesn't step up

        // Low-battery step-up. Latches the highest level the battery asked for until the owner picks a level; never
        // lowers the owner's own choice; not saved. Without a battery monitor (percent < 0) it never steps up.
        // Rover saves more than Saver, so only Max's threshold moves it, and then to GPS only (owner 2026-12-21).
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
                return effective(chosen);
            }

            Level effective(Level chosen) const {
                if (chosen == Rover) return latched == Max ? GpsOnly : Rover;
                return latched > chosen ? latched : chosen;
            }

            bool automatic(Level chosen) const { return chosen == Rover ? latched == Max : latched > chosen; }

            void owner_picked() {
                latched = pending = Off;
                count = 0;
            }
        };

        // The serial log's text for the level in force (the picker shows the table below).
        inline const char* level_text(Level l) {
            switch (l) {
                case Saver:   return "Saver: backlight up to 50 %, sleep after 5 min";
                case Max:     return "Max: backlight 25 %, sleep 1 min, cycling off\nWiFi sleeps, weather 3x rarer, no APRS/HamAlert";
                case Rover:   return "Rover: backlight 50 %, sleep 1 min, cycling off\nWiFi sleeps, APRS beacon 5 min while moving";
                case GpsOnly: return "GPS only: WiFi off, GPS trace on, backlight 25 %";
                default:      return "Off: no limits";
            }
        }

        // The APRS position beacon: in Rover every 5 min while the GPS says moving, else every 30 min (APRS-IS
        // etiquette for mobiles; owner 2026-12-21).
        inline uint32_t beacon_interval_s(Level in_force, bool moving) { return in_force == Rover && moving ? 300 : 1800; }

        // The picker's comparison table (owner 2026-12-21): one row per limit, one column per PICKER level, every
        // cell worked out from limits(), the beacon and the step-up above. "-" = no limit / not running.
        enum class Row : uint8_t { Backlight,
                                   Sleep,
                                   Cycling,
                                   Wifi,
                                   Weather,
                                   Aprs,
                                   HamAlert,
                                   Beacon,
                                   Low,
                                   COUNT };
        constexpr int ROWS = static_cast<int>(Row::COUNT);
        static_assert(MAX_BELOW == 15, "the picker's note says under 15 %");
        inline const char* row_label(Row r) {
            static const char* const L[ROWS] = {"Backlight", "Sleep", "Cycling", "WiFi", "Weather",
                                                "APRS", "HamAlert", "Beacon", "Low batt."};
            return r < Row::COUNT ? L[static_cast<int>(r)] : "";
        }
        // A cell: at most 8 characters (the column's width). stepup: the low-battery step-up setting.
        inline void cell_text(Level l, Row r, bool stepup, char* out, size_t n) {
            const Limits m = limits(l);
            switch (r) {
                case Row::Backlight:
                    if (m.backlight_max == 255) snprintf(out, n, "full");
                    else snprintf(out, n, "%d %%", (m.backlight_max * 100 + 127) / 255);
                    break;
                case Row::Sleep:
                    if (!m.sleep_max_s) snprintf(out, n, "-");
                    else snprintf(out, n, "%u min", (unsigned)(m.sleep_max_s / 60));
                    break;
                case Row::Cycling: snprintf(out, n, "%s", m.cycling ? "on" : "off"); break;
                case Row::Wifi:
                    snprintf(out, n, "%s", m.wifi_off ? "off" : m.modem_sleep ? "sleeps"
                                                                              : "on");
                    break;
                case Row::Weather:
                    if (m.download_factor == 1) snprintf(out, n, "normal");
                    else snprintf(out, n, "1 in %u", (unsigned)m.download_factor);
                    break;
                case Row::Aprs:
                case Row::HamAlert: snprintf(out, n, "%s", m.stop_live ? "off" : "on"); break;
                case Row::Beacon:
                    if (m.stop_live) snprintf(out, n, "-");
                    else if (beacon_interval_s(l, true) != beacon_interval_s(l, false))
                        snprintf(out, n, "%u min*", (unsigned)(beacon_interval_s(l, true) / 60));
                    else snprintf(out, n, "%u min", (unsigned)(beacon_interval_s(l, false) / 60));
                    break;
                case Row::Low: {
                    StepUp s;
                    s.latched = Max;  // what the step-up does under MAX_BELOW
                    const Level e = s.effective(l);
                    if (!stepup || e == l) snprintf(out, n, "-");
                    else snprintf(out, n, "%s", e == GpsOnly ? "GPS only" : e == Max ? "Max"
                                                                                     : "Saver");
                    break;
                }
                default: snprintf(out, n, "-");
            }
        }

    }  // namespace power
}  // namespace services
