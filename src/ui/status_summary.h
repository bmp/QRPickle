#pragma once
// What the status button and the Status panel show (owner 2026-12-08, v0.4: one button in the top bar instead
// of a row of icons). Host-safe (test/test_status). The battery joins with the INA219 (v0.4 battery level).
#include <stddef.h>
#include <stdint.h>

namespace ui {
    namespace status {

        struct Facts {
            bool wifi;  // connected
            bool storm;  // a thunderstorm alert is on (services/storm_alert)
            bool storm_silenced;  // its LED was silenced: seen
            bool update;  // Cloud OTA found a newer firmware
            uint8_t cycle;  // ui::cycle::State: 0 off, 1 running, 2 paused by a touch, 3 paused by the owner
            bool web_files_stale;  // the web console's files need a littlefs.bin upload (web_files::needs_upload)
            bool old_layout;  // this v0.4 image runs on layout A's table: one USB install (image_marker::wrong_layout)
            const char* time_source;  // NTP, GPS, RTC or none (timekeeper); stable string literal
            bool time_holdover;  // the last trusted source is being held without fresh input
            uint8_t power;  // services::power::Level in force: 0 off, 1 saver, 2 max, 3 rover, 4 GPS only
            bool power_auto;  // the battery stepped it up above the owner's level
        };

        // The amber dot on the status button: something the owner should look at.
        inline bool attention(const Facts& f) {
            return f.old_layout || !f.wifi || (f.storm && !f.storm_silenced) || f.update || f.web_files_stale || f.power_auto;
        }

        // WiFi, time source and power save always; other rows only when they apply.
        inline int row_count(const Facts& f) {
            return 3 + (f.old_layout ? 1 : 0) + (f.storm ? 1 : 0) + (f.update ? 1 : 0) + (f.web_files_stale ? 1 : 0) +
                   (f.cycle ? 1 : 0);
        }

        constexpr size_t MAX_NEEDS = 6;  // the ids needs() can write

        // What needs the owner, as ids in the panel's order ("layout", "wifi", "storm", "update", "web_files", "power"): the web
        // console's status strip shows the same (/api/status "attention"). Returns how many were written.
        inline size_t needs(const Facts& f, const char** out, size_t max) {
            size_t n = 0;
            auto put = [&](bool on, const char* id) {
                if (on && n < max) out[n++] = id;
            };
            put(f.old_layout, "layout");
            put(!f.wifi, "wifi");
            put(f.storm && !f.storm_silenced, "storm");
            put(f.update, "update");
            put(f.web_files_stale, "web_files");
            put(f.power_auto, "power");
            return n;
        }

    }  // namespace status
}  // namespace ui
