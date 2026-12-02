#pragma once
// The spot lists' sort orders and their header-button labels, in one place (DX, POTA, HamAlert, APRS).
// Long labels ("SORT: FAR") for pages whose header buttons say what they set ("FREQ: ALL"); short ones
// ("FAR") for pages with short header buttons (xOTA: FRQ, MOD, Q). Host-safe.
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

}  // namespace ui
