#pragma once
// Trips from the SD movement trace (gps_trace.cpp writes it; docs/DEBUGGING.md has its columns): a line parser,
// a Builder that splits the points into trips at gaps and keeps the newest, a Picker that takes one trip's points
// thinned for drawing, and the projection into a box. Header-only and host-safe (test/test_trips, the fuzz target
// test/fuzz/fuzz_trips.cpp): the file is on a card a user can edit, so every line is outside input.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../core/geo.h"

namespace services {
    namespace gps_trips {

        constexpr uint32_t TRIP_GAP_S = 600;  // a longer pause (or a restart) ends a trip
        constexpr size_t TRIPS_MAX = 30;  // the newest trips kept for the list
        constexpr size_t TRIP_DRAW_MAX = 96;  // a trip's points drawn on the CYD
        constexpr size_t TRACE_LINE_MAX = 112;  // gps_trace.cpp's line buffer: longer lines aren't its own

        struct Row {
            uint32_t utc;
            int32_t lat_e6, lon_e6, speed_kn10, course10;  // speed and course -1 when unknown
            char grid[7];
        };

        // The SD card is read only when no download holds the network (a mounted card takes the heap a TLS
        // session may need: hw/sdcard.h).
        inline bool read_allowed(bool net_busy) { return !net_busy; }

        namespace detail {
            inline bool digits(const char* f) {
                if (!*f) return false;
                for (; *f; f++)
                    if (*f < '0' || *f > '9') return false;
                return true;
            }
            inline bool number(const char* f, double& v) {
                if (!*f) return false;
                for (const char* p = f; *p; p++)  // plain decimals only: no "inf", "nan" or hex
                    if (!((*p >= '0' && *p <= '9') || *p == '.' || *p == '-')) return false;
                char* end;
                v = strtod(f, &end);
                return end != f && !*end && isfinite(v);
            }
            inline int32_t tenths(double v) { return v < 0 ? -1 : (int32_t)lround(v * 10.0); }
        }  // namespace detail

        // One trace line: "uptime_s,utc,lat,lon,grid,speed_kn,course_deg" (a trailing '\r' is fine). False for
        // the header, a wrong field count, a bad number or one out of range, or a line of TRACE_LINE_MAX or more.
        inline bool parse_line(const char* s, size_t n, Row& out) {
            if (!s || n == 0 || n >= TRACE_LINE_MAX) return false;
            char buf[TRACE_LINE_MAX];
            memcpy(buf, s, n);
            buf[n] = 0;
            if (buf[n - 1] == '\r') buf[n - 1] = 0;
            char* f[7];
            size_t k = 0;
            f[k++] = buf;
            for (char* p = buf; *p; p++)
                if (*p == ',') {
                    if (k == 7) return false;
                    *p = 0;
                    f[k++] = p + 1;
                }
            if (k != 7 || !detail::digits(f[0]) || !detail::digits(f[1]) || strlen(f[1]) > 10) return false;
            const unsigned long utc = strtoul(f[1], nullptr, 10);
            double lat, lon, kn, course;
            if (utc > 0xFFFFFFFFul || !detail::number(f[2], lat) || !detail::number(f[3], lon) ||
                !detail::number(f[5], kn) || !detail::number(f[6], course))
                return false;
            if (lat < -90 || lat > 90 || lon < -180 || lon > 180 || kn > 9999 || course > 360) return false;
            const size_t g = strlen(f[4]);
            if (g == 0 || g > 6) return false;
            for (size_t i = 0; i < g; i++) {
                const char c = f[4][i];
                if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return false;
            }
            out.utc = (uint32_t)utc;
            out.lat_e6 = (int32_t)lround(lat * 1e6);
            out.lon_e6 = (int32_t)lround(lon * 1e6);
            out.speed_kn10 = detail::tenths(kn);
            out.course10 = detail::tenths(course);
            memcpy(out.grid, f[4], g + 1);
            return true;
        }

        struct Trip {
            uint32_t start_utc, end_utc;
            char from_grid[7], to_grid[7];
            float km;
            int32_t top_kn10;  // -1: no speed known
            uint32_t first_row;  // its first point among the accepted rows of both files (Picker counts the same)
            uint16_t points;
        };

        // Feed every parsed row of both files in file order (the previous file first), then finish(). trips[0..count)
        // ends up oldest first, the newest last; at most cap are kept (older_dropped says some went). Rows without
        // UTC are skipped (counted); a trip of one point is no trip.
        struct Builder {
            Trip* trips;
            size_t cap;
            size_t count = 0;
            uint32_t skipped = 0, rows = 0;
            bool older_dropped = false;
            Trip cur = {};
            bool open = false;
            Row last = {};

            void add(const Row& r) {
                if (!r.utc) {
                    skipped++;
                    return;
                }
                const uint32_t idx = rows++;
                if (open && (r.utc < last.utc || r.utc - last.utc > TRIP_GAP_S)) close();
                if (!open) {
                    cur = Trip{};
                    cur.start_utc = r.utc;
                    cur.first_row = idx;
                    cur.top_kn10 = -1;
                    memcpy(cur.from_grid, r.grid, sizeof(cur.from_grid));
                    open = true;
                } else {
                    cur.km += geo::distance_km(last.lat_e6 / 1e6f, last.lon_e6 / 1e6f, r.lat_e6 / 1e6f, r.lon_e6 / 1e6f);
                }
                cur.end_utc = r.utc;
                memcpy(cur.to_grid, r.grid, sizeof(cur.to_grid));
                if (cur.points < UINT16_MAX) cur.points++;  // two 64 KB files hold far fewer
                if (r.speed_kn10 > cur.top_kn10) cur.top_kn10 = r.speed_kn10;
                last = r;
            }
            void finish() {
                if (open) close();
            }

        private:
            void close() {
                open = false;
                if (cur.points < 2 || !cap) return;
                if (count == cap) {
                    memmove(trips, trips + 1, (cap - 1) * sizeof(Trip));
                    trips[cap - 1] = cur;
                    older_dropped = true;
                } else {
                    trips[count++] = cur;
                }
            }
        };

        // Feed the same rows again: keeps rows first_row .. first_row + count - 1 (counted as Builder counts them),
        // evenly thinned to at most cap, always the first and the last.
        struct Picker {
            uint32_t first_row;
            uint16_t count;
            Row* out;
            size_t cap;
            size_t n = 0;
            uint32_t row = 0;

            void add(const Row& r) {
                if (!r.utc) return;
                const uint32_t idx = row++;
                if (idx < first_row || idx - first_row >= count || cap < 2) return;
                const uint32_t k = idx - first_row;
                const uint32_t step = count <= cap ? 1 : (uint32_t)((count - 1 + (cap - 2)) / (cap - 1));
                const bool last = k == (uint32_t)count - 1;
                if (k % step && !last) return;
                if (n < cap) out[n++] = r;
                else if (last) out[cap - 1] = r;
            }
        };

        // A trip in a w x h box: north up, one scale both ways (longitude shortened by cos(latitude)), centred.
        // One point, or all in one place: scale 0, every point at the centre.
        struct Fit {
            float scale, kx, ox, oy;
            int32_t lat0, lon0;
            int16_t h;
            void place(const Row& r, int16_t& x, int16_t& y) const {
                x = (int16_t)lroundf(ox + (r.lon_e6 - lon0) * kx * scale);
                y = (int16_t)lroundf(h - oy - (r.lat_e6 - lat0) * scale);
            }
        };

        inline Fit fit(const Row* pts, size_t n, int16_t w, int16_t h) {
            Fit f{0, 1, w / 2.0f, h / 2.0f, 0, 0, h};
            if (!pts || !n) return f;
            int32_t la0 = pts[0].lat_e6, la1 = la0, lo0 = pts[0].lon_e6, lo1 = lo0;
            for (size_t i = 1; i < n; i++) {
                if (pts[i].lat_e6 < la0) la0 = pts[i].lat_e6;
                if (pts[i].lat_e6 > la1) la1 = pts[i].lat_e6;
                if (pts[i].lon_e6 < lo0) lo0 = pts[i].lon_e6;
                if (pts[i].lon_e6 > lo1) lo1 = pts[i].lon_e6;
            }
            f.kx = cosf(((la0 + (float)la1) / 2.0f) / 1e6f * (float)M_PI / 180.0f);
            const float wu = (float)(lo1 - lo0) * f.kx, hu = (float)(la1 - la0);  // integer first: e6 values pass float's exact range
            if (wu <= 0 && hu <= 0) {
                f.lat0 = la0;  // every point at the centre: ox/oy already are
                f.lon0 = lo0;
                f.oy = h / 2.0f;
                return f;
            }
            f.scale = wu <= 0 ? h / hu : hu <= 0 ? w / wu
                                                 : fminf(w / wu, h / hu);
            f.lat0 = la0;
            f.lon0 = lo0;
            f.ox = (w - wu * f.scale) / 2.0f;
            f.oy = (h - hu * f.scale) / 2.0f;
            return f;
        }
    }  // namespace gps_trips
}  // namespace services
