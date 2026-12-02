#pragma once
// The Weather NEARBY table (owner 2026-12-03): the sensor, the online weather and APRS weather stations
// side by side, units in a second header line (core/units.h). Columns: from 9, temperature 6, humidity 4,
// pressure 7, wind 7, age 4, distance; one space between (48 characters at most). Host-safe.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "aprs_parse.h"
#include "../core/geo.h"
#include "../core/units.h"

namespace services {

    namespace wx_detail {
        // Appends s left-aligned in `width` letters (UTF-8 aware: "°C" is 2 letters, 3 bytes).
        inline void cell(char* out, size_t len, size_t& n, const char* s, int width, bool last = false) {
            int letters = 0;
            for (const char* p = s; *p && n + 1 < len; p++) {
                out[n++] = *p;
                if (((unsigned char)*p & 0xC0) != 0x80) letters++;
            }
            if (!last) {
                for (; letters < width + 1 && n + 1 < len; letters++) out[n++] = ' ';  // the width plus one space
            }
            out[n] = '\0';
        }
    }  // namespace wx_detail

    inline void wx_nearby_header(uint8_t t_unit, uint8_t p_unit, uint8_t w_unit, uint8_t d_unit, char* l1, size_t len1,
                                 char* l2, size_t len2) {
        snprintf(l1, len1, "%-9s %-6s %-4s %-7s %-7s %-4s %s", "FROM", "TEMP", "HUM", "PRESS", "WIND", "AGE", "DIST");
        size_t n = 0;
        l2[0] = '\0';
        wx_detail::cell(l2, len2, n, "", 9);
        wx_detail::cell(l2, len2, n, units::temp_unit(t_unit), 6);
        wx_detail::cell(l2, len2, n, "%", 4);
        wx_detail::cell(l2, len2, n, units::pres_unit(p_unit), 7);
        wx_detail::cell(l2, len2, n, units::wind_unit(w_unit), 7);
        wx_detail::cell(l2, len2, n, "", 4);
        wx_detail::cell(l2, len2, n, units::dist_unit(d_unit), 0, true);
    }

    // dist_km < 0: "--" (the sensor, the online weather, hidden positions).
    inline void wx_nearby_row(const char* from, const aprs::Weather& w, const char* age, int dist_km, uint8_t t_unit,
                              uint8_t p_unit, uint8_t w_unit, uint8_t d_unit, char* out, size_t len) {
        char t[12] = "--", h[8] = "--", p[12] = "--", wd[16] = "--", d[12] = "--";
        if (w.has_temp) snprintf(t, sizeof(t), "%.1f", (double)units::temp_in(t_unit, w.temp_c));
        if (w.has_hum) snprintf(h, sizeof(h), "%d%%", w.humidity);
        if (w.has_press) snprintf(p, sizeof(p), p_unit ? "%.2f" : "%.1f", (double)units::pres_in(p_unit, w.press_hpa));
        if (w.has_wind) snprintf(wd, sizeof(wd), "%ld %s", lroundf(units::wind_in(w_unit, w.wind_ms)), geo::compass16(w.wind_dir));
        if (dist_km >= 0) snprintf(d, sizeof(d), "%ld", lroundf(units::dist_in(d_unit, (float)dist_km)));
        snprintf(out, len, "%-9.9s %-6.6s %-4.4s %-7.7s %-7.7s %-4.4s %s", from, t, h, p, wd, age, d);
    }

}  // namespace services
