#pragma once
// The spot lists' sort orders and their header-button labels, in one place (DX, POTA, HamAlert, APRS, PSK).
// Host-safe.
#include <stddef.h>
#include <stdint.h>

namespace ui {

    // NEW: newest first. CLOSE: closest first, no distance last (owner 2026-12-03: one meaning on every list;
    // FAR is gone). Short labels on every list's button.
    enum class SortOrder : uint8_t { Newest,
                                     Closest };

    inline const char* sort_label(SortOrder o) { return o == SortOrder::Closest ? "CLOSE" : "NEW"; }

    inline SortOrder next_sort(SortOrder o) { return o == SortOrder::Newest ? SortOrder::Closest : SortOrder::Newest; }

    // Closest first; items without a distance (dist(item) < 0) go last. Stable, in place (insertion sort:
    // the lists hold at most 50 items).
    template <typename T, typename DistFn>
    void order_closest_first(T* items[], size_t n, DistFn dist) {
        for (size_t i = 1; i < n; i++) {
            T* x = items[i];
            const long dx = (long)dist(x);
            size_t j = i;
            while (j > 0) {
                const long dp = (long)dist(items[j - 1]);
                const bool before = dx >= 0 && (dp < 0 || dx < dp);
                if (!before) break;
                items[j] = items[j - 1];
                j--;
            }
            items[j] = x;
        }
    }

}  // namespace ui
