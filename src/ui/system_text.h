#pragma once
// The System screen's values (owner 2026-12-08, v0.3.8; the v0.4 Hardware screen brought forward). Host-safe
// (test/test_system): the screen (screens/system.cpp) collects the facts, these turn them into box texts.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "../hw/gps_nmea.h"

namespace ui {
    namespace system_text {

        // How a value is shown: Main text, Muted (not checked, optional and absent), Warn (amber: look at it).
        enum class Tone : uint8_t { Main,
                                    Muted,
                                    Warn };


        // A v0.4 part probed at boot and not there: amber, as every missing part (docs/TASKS.md).
        constexpr const char* NOT_FITTED = "not fitted";

        // A part this edition leaves out (docs/features.toml): muted, nothing to fix.
        constexpr const char* NOT_IN_EDITION = "not in this edition";

        // The battery box from the INA219 (hw/addons): "3.92 V  -210 mA"; amber when not fitted, unreadable or
        // with no battery on its terminal (`open`).
        inline Tone battery(char* buf, size_t len, bool fitted, bool read_ok, float volts, float milliamps,
                            bool open = false) {
            if (!fitted) {
                snprintf(buf, len, "%s", NOT_FITTED);
                return Tone::Warn;
            }
            if (!read_ok) {
                snprintf(buf, len, "%s", open ? "not connected" : "no reading");
                return Tone::Warn;
            }
            snprintf(buf, len, "%.2f V  %.0f mA", volts, milliamps);
            return Tone::Main;
        }

        // The clock card names the selected UTC source; a valid running clock is useful even without a DS3231.
        inline Tone clock(char* buf, size_t len, bool in_edition, bool rtc_fitted, bool valid_time,
                          const char* source, bool holdover, const char* utc) {
            if (!in_edition) {
                snprintf(buf, len, "%s", NOT_IN_EDITION);
                return Tone::Muted;
            }
            if (!valid_time || !source || !utc) {
                snprintf(buf, len, "%s", rtc_fitted ? "RTC found, no time" : "no RTC / no time");
                return Tone::Warn;
            }
            // Held over: "NTP held 12:34:56", the box's width (2026-12-17: "NTP holdover ... UTC" ran over its title).
            if (holdover) snprintf(buf, len, "%s held %.8s", source, utc);
            else snprintf(buf, len, "%s %s", source, utc);
            return Tone::Main;
        }

        // The GPS box (hw/gps): "fix, 8 sats", "searching, 3 sats"; "no data" amber (not fitted, or its TX wire
        // is off); muted while listening after boot and where the edition or the board has no GPS.
        inline Tone gps(char* buf, size_t len, bool in_edition, hw::nmea::State state, uint8_t sats) {
            using S = hw::nmea::State;
            switch (state) {
                case S::Fix:
                case S::Searching:
                    snprintf(buf, len, "%s, %u sats", state == S::Fix ? "fix" : "searching", (unsigned)sats);
                    return Tone::Main;
                case S::NoData:
                    snprintf(buf, len, "%s", "no data");
                    return Tone::Warn;
                case S::Listening:
                    snprintf(buf, len, "%s", "listening");
                    return Tone::Muted;
                case S::Off:
                default:
                    snprintf(buf, len, "%s", in_edition ? "not on this board" : NOT_IN_EDITION);
                    return Tone::Muted;
            }
        }

        // "40 s", "15 min", "2 h 14 min", "3 d 4 h".
        inline void uptime(char* buf, size_t len, uint32_t s) {
            if (s < 60) snprintf(buf, len, "%lu s", (unsigned long)s);
            else if (s < 3600) snprintf(buf, len, "%lu min", (unsigned long)(s / 60));
            else if (s < 86400) snprintf(buf, len, "%lu h %lu min", (unsigned long)(s / 3600), (unsigned long)(s % 3600 / 60));
            else snprintf(buf, len, "%lu d %lu h", (unsigned long)(s / 86400), (unsigned long)(s % 86400 / 3600));
        }

        // esp_reset_reason_t's numbers (ESP-IDF 5.5, esp_system.h); a crash, watchdog or low voltage is amber.
        inline const char* reset_reason(int code, Tone& tone) {
            tone = Tone::Main;
            switch (code) {
                case 1:  return "power on";
                case 2:  return "reset button";
                case 3:  return "update / restart";
                case 8:  return "wake from sleep";
                case 4:  tone = Tone::Warn; return "crash";
                case 5:
                case 6:
                case 7:  tone = Tone::Warn; return "watchdog";
                case 9:  tone = Tone::Warn; return "low voltage";
                default: tone = Tone::Warn; return "other";
            }
        }

        // "15.2 GB, 1 % used"; "no card" when the slot is empty, "no slot" on a board without one (both muted:
        // the card is optional).
        inline Tone sd_card(char* buf, size_t len, bool slot, bool present, uint32_t total_mb, uint32_t free_mb) {
            if (!slot) {
                snprintf(buf, len, "%s", "no slot");
                return Tone::Muted;
            }
            if (!present || total_mb == 0) {
                snprintf(buf, len, "%s", "no card");
                return Tone::Muted;
            }
            const uint32_t used = total_mb > free_mb ? total_mb - free_mb : 0;
            const unsigned pct = (unsigned)((used * 100ULL + total_mb / 2) / total_mb);
            snprintf(buf, len, "%.1f GB, %u %% used", total_mb / 1000.0, pct);
            return Tone::Main;
        }

        // The service in use; amber "no key: Open-Meteo" when OpenWeather is chosen without a key
        // (config::wx_source_in_use falls back).
        inline Tone weather(char* buf, size_t len, const char* source_in_use, bool key_missing) {
            if (key_missing) {
                snprintf(buf, len, "no key: %s", source_in_use);
                return Tone::Warn;
            }
            snprintf(buf, len, "%s", source_in_use);
            return Tone::Main;
        }

        // The web console files (core/web_files.h): their version, amber when missing, unstamped or not the
        // firmware's (match: web_files::State::Match).
        inline Tone files(char* buf, size_t len, const char* version, bool match) {
            if (!version) {
                snprintf(buf, len, "%s", "no web console files");
                return Tone::Warn;
            }
            if (!version[0]) {
                snprintf(buf, len, "%s", "web console before v0.3.5");
                return Tone::Warn;
            }
            snprintf(buf, len, "web console %s", version);
            return match ? Tone::Main : Tone::Warn;
        }

    }  // namespace system_text
}  // namespace ui
