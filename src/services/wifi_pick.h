#pragma once
// Several saved WiFi networks (v0.3.5): which one to join. The first saved network (the owner's order, web
// console) that a scan saw; when the scan saw none of them (a hidden network, or the scan failed), each saved
// network in turn. Host-safe (test/test_parsers/wifi_retry_tests.h).
#include <stddef.h>
#include <string.h>

namespace services {
    namespace wifi_pick {

        // saved[0..n_saved): SSIDs in order ("" = unused slot); seen(v) for v < n_seen: an SSID a scan saw (no
        // copies, so no limit on how many). The index of the network to join, or -1 when none was seen.
        template <typename Seen>
        int pick(const char* const saved[], size_t n_saved, Seen seen, size_t n_seen) {
            for (size_t s = 0; s < n_saved; s++) {
                if (!saved[s] || !saved[s][0]) continue;
                for (size_t v = 0; v < n_seen; v++)
                    if (seen(v) == saved[s]) return (int)s;
            }
            return -1;
        }

        // The first saved network in range after `after` (wrapping; -1 = from the start, as pick()): after a
        // failed attempt on one, the next in range gets its turn. -1 when none was seen.
        template <typename Seen>
        int pick_after(const char* const saved[], size_t n_saved, Seen seen, size_t n_seen, int after) {
            for (size_t k = 1; k <= n_saved; k++) {
                const size_t s = (size_t)(((after < 0 ? -1 : after) + (int)k) % (int)n_saved);
                if (!saved[s] || !saved[s][0]) continue;
                for (size_t v = 0; v < n_seen; v++)
                    if (seen(v) == saved[s]) return (int)s;
            }
            return -1;
        }

        // An array of SSIDs as seen(v) (host tests; std::string-like compare through a small wrapper).
        struct SeenArray {
            const char* const* list;
            struct Ssid {
                const char* s;
                bool operator==(const char* o) const { return s && o && strcmp(s, o) == 0; }
            };
            Ssid operator()(size_t v) const { return {list[v]}; }
        };

        // The saved network after `last` (-1 = from the start), skipping unused slots; -1 when none is saved.
        inline int next_in_turn(int last, const char* const saved[], size_t n_saved) {
            for (size_t k = 1; k <= n_saved; k++) {
                const size_t i = (size_t)((last + (int)k) % (int)n_saved + (int)n_saved) % n_saved;
                if (saved[i] && saved[i][0]) return (int)i;
            }
            return -1;
        }

    }  // namespace wifi_pick
}  // namespace services
