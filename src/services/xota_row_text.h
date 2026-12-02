#pragma once
#include <stddef.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "../core/units.h"

// One POTA/SOTA spot as one monospace line for the xOTA page (host-safe; test/test_parsers):
// time 5, reference 10, frequency 7 (MHz, right-aligned), mode 4, activator 12; one space between.
// The page header's columns sit at the same x (6 px per character). One label per row instead of
// five (the page reached 49 KB of the LVGL pool, 2026-11-06).
namespace services {

    inline void xota_row_text(const char* time, const char* ref, float freq_mhz, const char* mode, const char* activator,
                              char* out, size_t len) {
        if (!out || !len) return;
        snprintf(out, len, "%-5.5s %-10.10s %7.3f %-4.4s %.12s", time, ref, (double)freq_mhz, mode, activator);
    }

    // The distance for the time column when POTA is sorted farthest first: a whole number in the user's
    // unit (config::DIST_*; the footer names the unit), "--" when unknown.
    inline void xota_dist_text(int dist_km, uint8_t dist_unit, char* out, size_t len) {
        if (!out || !len) return;
        if (dist_km < 0) snprintf(out, len, "--");
        else snprintf(out, len, "%ld", lroundf(units::dist_in(dist_unit, (float)dist_km)));
    }

}  // namespace services
