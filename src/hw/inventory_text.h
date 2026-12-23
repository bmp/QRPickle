#pragma once
// What the CYD found at boot (hw/inventory.h), as the splash's labelled cells (owner 2026-12-03). One source
// for the splash, the web console, board reports and the screens that adapt. Host-safe (test/test_boards).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <initializer_list>

namespace hw {
    namespace inventory {

        enum class Touch : uint8_t { None,
                                     Xpt2046,
                                     Gt911 };

        struct Info {
            const char* board_id;
            const char* panel;  // the controller the board list says it drives: "ILI9341", "ST7789", "ST7796"
            bool board_detected;  // chosen from the screen's answer (else by the setting)
            uint32_t screen_id;  // the screen's answer (screen_answer()), 24 bits; 0 or 0xFFFFFF = no answer
            Touch touch;
            bool touch_calibrated;
            uint8_t bme280_addr;  // 0 = not found
            uint8_t ina219_addr, ds3231_addr;  // v0.4 add-ons (hw/addons), 0 = not fitted
            int8_t gps_rx;  // v0.4 GPS: the pin listened on (hw/gps), -1 = this edition or board has none
            uint8_t gps_state, gps_sats;  // hw::nmea::State as a number (state_name() for text); satellites in use
            int8_t ldr_gpio;  // -1 = none on this board
            uint32_t fs_used_kb, fs_total_kb;  // total 0 = not mounted
            uint32_t heap_free_kb;
            bool station_set, wifi_set, weather_key_set;
            bool weather_openweather;  // OpenWeather chosen (else Open-Meteo, no key needed)
            // The optional parts this edition has (docs/features.toml): only these are listed.
            bool has_bme280, has_battery, has_rtc, has_gps, has_sd;
            bool battery_read;  // the INA219 has a reading (hw::addons::ina219_last)
            bool battery_open;  // it answers but reads no battery (hw::addons::battery_open)
            float battery_v;
            bool sd_slot, sd_present;  // hw::sdcard::info()
            uint32_t sd_total_mb;
        };

        // The screen's answer: the first of the three ID reads that answered (0x04 RDDID, 0xD3 direct for ST7796, 0xD3
        // through the 0xD9 index for ILI9341); 0 when none did. An ILI9341 answers only the last (issue #34).
        inline uint32_t screen_answer(uint32_t rddid, uint32_t d3_direct, uint32_t d3_indexed) {
            for (uint32_t v : {rddid, d3_direct, d3_indexed}) {
                v &= 0xFFFFFF;
                if (v != 0 && v != 0xFFFFFF) return v;
            }
            return 0;
        }

        // Which box a cell is in (owner 2026-12-14, splash E2): the CYD's own parts (left), the optional ones
        // (right: only those the edition has), the setup (a line under both).
        enum class Group : uint8_t { Cyd,
                                     Optional,
                                     Setup };

        struct Cell {
            const char* key;
            char value[24];
            bool missing;  // shown in amber (look at it)
            bool muted;  // shown muted (optional and absent: nothing to fix)
            Group group;
        };

        // CYD: BOARD, SCREEN, PANEL, TOUCH, LIGHT, FILES, HEAP. Optional: SENSOR, BATTERY, CLOCK, GPS, SD (those the
        // edition has). Setup: STATION, WIFI, WEATHER. Values fit 14 characters (16 for the CYD box's,
        // e.g. the board id 2432S028R-ST7789).
        constexpr size_t CELLS = 15;
        inline size_t cells(const Info& i, Cell out[CELLS]) {
            size_t n = 0;
            Group g = Group::Cyd;
            auto add = [&](const char* key, bool missing, const char* fmt, auto... args) {
                out[n].key = key;
                snprintf(out[n].value, sizeof(out[n].value), fmt, args...);
                out[n].missing = missing;
                out[n].muted = false;
                out[n].group = g;
                n++;
            };
            add("BOARD", false, "%s", i.board_id ? i.board_id : "?");
            const bool answered = i.screen_id != 0 && i.screen_id != 0xFFFFFF;
            if (answered) add("SCREEN", false, i.board_detected ? "%06lX (auto)" : "%06lX", (unsigned long)i.screen_id);
            else add("SCREEN", false, "%s", "no answer");  // some boards don't answer (#30): not a fault
            // The controller driven (v0.3.5, issues #30/#31): with no answer from the screen it is only what the
            // chosen board assumes, so "?" in amber (a wrong board shows as the wrong picture, not as an error).
            add("PANEL", !answered, answered ? "%s" : "%s?", i.panel ? i.panel : "?");
            add("TOUCH", i.touch == Touch::None, "%s",
                i.touch == Touch::Xpt2046 ? (i.touch_calibrated ? "XPT2046 cal" : "XPT2046")
                : i.touch == Touch::Gt911 ? "GT911"
                                          : "none");
            if (i.ldr_gpio >= 0) add("LIGHT", false, "GPIO%d", i.ldr_gpio);
            else add("LIGHT", true, "%s", "none");
            if (i.fs_total_kb) add("FILES", false, "%lu/%lu KB", (unsigned long)i.fs_used_kb, (unsigned long)i.fs_total_kb);
            else add("FILES", true, "%s", "not mounted");
            add("HEAP", false, "%lu KB", (unsigned long)i.heap_free_kb);

            g = Group::Optional;
            if (i.has_bme280) {
                if (i.bme280_addr) add("SENSOR", false, "BME280 %02X", i.bme280_addr);
                else add("SENSOR", true, "%s", "not found");
            }
            if (i.has_battery) {
                if (!i.ina219_addr) add("BATTERY", true, "%s", "not fitted");
                else if (i.battery_read) add("BATTERY", false, "%.2f V", i.battery_v);
                else if (i.battery_open) add("BATTERY", false, "%s", "not connected");
                else add("BATTERY", false, "INA219 %02X", i.ina219_addr);  // found; its first reading comes in 2 s
            }
            if (i.has_rtc) {
                if (i.ds3231_addr) add("CLOCK", false, "DS3231 %02X", i.ds3231_addr);
                else add("CLOCK", true, "%s", "not fitted");
            }
            if (i.has_gps) {
                // gps_state: hw::nmea::State (Off, Listening, NoData, Searching, Fix)
                switch (i.gps_state) {
                    case 1:
                        add("GPS", false, "%s", "listening");
                        out[n - 1].muted = true;
                        break;
                    case 2: add("GPS", true, "%s", "no data"); break;
                    case 3: add("GPS", false, "searching %u", (unsigned)i.gps_sats); break;
                    case 4: add("GPS", false, "fix %u sats", (unsigned)i.gps_sats); break;
                    default:
                        add("GPS", false, "%s", "not on board");
                        out[n - 1].muted = true;
                        break;
                }
            }
            if (i.has_sd) {
                if (i.sd_present && i.sd_total_mb) add("SD", false, "%.1f GB", i.sd_total_mb / 1000.0);
                else {
                    add("SD", false, "%s", i.sd_slot ? "no card" : "no slot");  // optional: muted, as on System
                    out[n - 1].muted = true;
                }
            }

            g = Group::Setup;
            add("STATION", !i.station_set, "%s", i.station_set ? "set" : "not set");
            add("WIFI", !i.wifi_set, "%s", i.wifi_set ? "set" : "not set");
            if (!i.weather_openweather) add("WEATHER", false, "%s", "Open-Meteo");
            else if (i.weather_key_set) add("WEATHER", false, "%s", "OpenWeather");
            else add("WEATHER", true, "%s", "no key");  // falls back to Open-Meteo (config::wx_source_in_use); amber: add the key
            return n;
        }

    }  // namespace inventory
}  // namespace hw
