#pragma once
// Thunderstorm alert (owner 2026-12-03): from the icons (OpenWeather's, or Open-Meteo's codes mapped onto them) ("11d"/"11n" = thunderstorm), now or in
// a forecast block that starts within the next 3 hours (its free forecast is 3-hourly). Host-safe
// (test/test_parsers); the main loop turns it into the status-bar icon, the LED and the Weather text.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace services {
    namespace storm {

        enum class State : uint8_t { None,
                                     Now,
                                     Soon };
        constexpr uint32_t WINDOW_S = 3 * 3600;

        inline bool is_thunderstorm(const char* icon) { return icon && strncmp(icon, "11", 2) == 0; }

        // current_dt: when the current report was made (UTC, 0 = unknown); it counts for less than WINDOW_S.
        // Block: anything with `dt` (UTC start), `icon` and `storm_dt` (the storm's own hour when the block is
        // longer than it, Open-Meteo; 0 = from dt). at_utc: the expected start for Soon.
        template <typename Block>
        State state(bool current_valid, const char* current_icon, uint32_t current_dt, const Block* blocks, size_t n,
                    uint32_t now_utc, uint32_t& at_utc) {
            at_utc = 0;
            const bool recent = !now_utc || !current_dt || current_dt + WINDOW_S > now_utc;
            if (current_valid && recent && is_thunderstorm(current_icon)) return State::Now;
            if (!now_utc) return State::None;  // no clock yet: only "now" can be told
            for (size_t i = 0; i < n; i++) {
                const uint32_t dt = blocks[i].dt;
                if (!dt || !is_thunderstorm(blocks[i].icon)) continue;
                if (dt + WINDOW_S <= now_utc) continue;  // that block is over
                const uint32_t start = blocks[i].storm_dt ? blocks[i].storm_dt : dt;
                if (start > now_utc + WINDOW_S) continue;  // later than 3 hours
                at_utc = start > now_utc ? start : now_utc;
                return at_utc == now_utc ? State::Now : State::Soon;
            }
            return State::None;
        }

    }  // namespace storm
}  // namespace services
