#pragma once
// APRS watch list (owner 2026-12-03): callsigns the user follows. The setting (config `aprs_watch`,
// tidied by config::normalize_watch_list) is "CALL[-SSID],..."; an entry without an SSID matches every
// SSID of that call. Host-safe (test/test_parsers).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../core/top_n.h"

namespace services {
    namespace aprs_watch {

        // True when `call` is on the list.
        inline bool matches(const char* list, const char* call) {
            if (!list || !call || !*list) return false;
            const char* dash = strchr(call, '-');
            const size_t base_len = dash ? (size_t)(dash - call) : strlen(call);
            for (const char* p = list; *p;) {
                const char* end = strchr(p, ',');
                const size_t n = end ? (size_t)(end - p) : strlen(p);
                const bool has_ssid = memchr(p, '-', n) != nullptr;
                if (has_ssid ? (n == strlen(call) && strncmp(p, call, n) == 0)
                             : (n == base_len && strncmp(p, call, n) == 0)) {
                    return true;
                }
                if (!end) break;
                p = end + 1;
            }
            return false;
        }

        // The longest filter: 10 calls of 9 characters without SSID, " b" + 10 x "/CALL/CALL-*" + the end.
        constexpr size_t BUDDY_FILTER_MAX = 2 + 10 * (1 + 9 + 1 + 9 + 2) + 1;

        // " b/CALL-9/CALL2/CALL2-*" for the APRS-IS login (watched stations beyond the 50 km range; a call
        // without SSID on the list means that call with any SSID); "" when the list is empty or the filter
        // doesn't fit `len`.
        inline void buddy_filter(const char* list, char* out, size_t len) {
            if (!out || !len) return;
            out[0] = '\0';
            if (!list || !*list) return;
            size_t n = (size_t)snprintf(out, len, " b");
            for (const char* p = list; *p && n < len;) {
                const char* end = strchr(p, ',');
                const size_t m = end ? (size_t)(end - p) : strlen(p);
                const size_t left = n < len ? len - n : 0;
                if (memchr(p, '-', m)) n += (size_t)snprintf(out + n, left, "/%.*s", (int)m, p);
                else n += (size_t)snprintf(out + n, left, "/%.*s/%.*s-*", (int)m, p, (int)m, p);
                if (!end) break;
                p = end + 1;
            }
            if (n >= len) out[0] = '\0';  // cut off: no half filter
        }

        // The APRS list order into idx[]: watched stations first (newest first), then the others closest first
        // (by_distance, CLOSE) or newest heard first (NEW); keep() is the type filter. Writes at most max entries (the first
        // max of the full order) and returns how many.
        template <typename T, typename Watched, typename Keep>
        size_t order(const T* st, size_t n, bool by_distance, Watched watched, Keep keep, uint8_t* idx, size_t max) {
            size_t out = 0;
            for (int pass = 0; pass < 2 && out < max; pass++) {
                const size_t first = out;  // the others fill the places the watched stations leave
                auto before = [&](uint8_t a, uint8_t b) {  // newest first, or (others, CLOSE) closest first
                    return pass == 1 && by_distance ? st[a].distance_km < st[b].distance_km
                                                    : st[a].last_seen_millis > st[b].last_seen_millis;
                };
                size_t count = 0;
                for (size_t i = 0; i < n && i < 256; i++) {
                    if (keep(st[i]) && watched(st[i]) == (pass == 0))
                        count = top_n::insert(idx + first, count, max - first, (uint8_t)i, before);
                }
                out = first + count;
            }
            return out;
        }

    }  // namespace aprs_watch
}  // namespace services
