#pragma once
// Which pages this edition builds (docs/features.toml [[option]]): ui.cpp opens the Dashboard instead of a page that
// isn't built (a cycling entry or a menu destination kept from another edition). Host-safe (test/test_editions).
#include "ui.h"
#include "../core/edition_gen.h"

namespace ui {
    constexpr bool page_built(LocalPage p) {
        switch (p) {
            case PAGE_WEATHER:    return QRP_HAS(WEATHER);
            case PAGE_SPOTS:      return QRP_HAS(DX);
            case PAGE_XOTA:       return QRP_HAS(XOTA);
            case PAGE_APRS:
            case PAGE_APRS_RADAR: return QRP_HAS(APRS);
            case PAGE_APRS_MSG:   return QRP_HAS(APRS) && QRP_HAS(APRS_MSG);
            case PAGE_BAND_COND:  return QRP_HAS(BANDS);
            case PAGE_HAMALERT:   return QRP_HAS(HAMALERT);
            case PAGE_CLOUD_OTA:  return QRP_HAS(CLOUD_OTA);
            case PAGE_SATELLITES: return QRP_HAS(SATELLITES);
            case PAGE_PSK:        return QRP_HAS(PSK);
            case PAGE_MAP:        return QRP_HAS(MAP);
            case PAGE_GPS:        return QRP_HAS(GPS);
            default:              return true;  // Dashboard, Network, Settings, System, touch calibration
        }
    }

    constexpr LocalPage page_or_dashboard(LocalPage p) { return page_built(p) ? p : PAGE_DASHBOARD; }
}  // namespace ui
