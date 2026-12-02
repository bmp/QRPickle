#pragma once
// The spot lists' sort orders and their header-button labels, in one place (DX, POTA, HamAlert, APRS).
// Long labels ("SORT: FAR") for pages whose header buttons say what they set ("FREQ: ALL"); short ones
// ("FAR") for pages with short header buttons (xOTA: FRQ, MOD, Q). Host-safe.
#include <stddef.h>
#include <stdint.h>

namespace ui {

    enum class SortOrder : uint8_t { Newest,
                                     Nearest,
                                     Farthest };

    inline const char* sort_label(SortOrder o, bool short_form = false) {
        switch (o) {
            case SortOrder::Nearest:  return short_form ? "NEAR" : "SORT: NEAR";
            case SortOrder::Farthest: return short_form ? "FAR" : "SORT: FAR";
            default:                  return short_form ? "NEW" : "SORT: NEW";
        }
    }


    // Farthest first; items without a distance (dist(item) < 0) go last. Stable, in place (insertion sort:
    // the lists hold at most 50 items).
    template <typename T, typename DistFn>
    void order_farthest_first(T* items[], size_t n, DistFn dist) {
        for (size_t i = 1; i < n; i++) {
            T* x = items[i];
            const long dx = (long)dist(x);
            size_t j = i;
            while (j > 0) {
                const long dp = (long)dist(items[j - 1]);
                const bool before = dx >= 0 && (dp < 0 || dx > dp);
                if (!before) break;
                items[j] = items[j - 1];
                j--;
            }
            items[j] = x;
        }
    }

}  // namespace ui
