// Resistive touch calibration maths; see touch_cal.h. Host-safe: no Arduino, no scanf.
#include "touch_cal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace hw {
    namespace tcal {
        namespace {
            int iabs(int v) { return v < 0 ? -v : v; }

            int16_t clamp16(double v) {
                if (v > 32767.0) return 32767;
                if (v < -32768.0) return -32768;
                return (int16_t)(v < 0 ? v - 0.5 : v + 0.5);
            }

            // One axis: raw values at the two targets on the low side (a, b) and the high side (c, d),
            // the targets' panel positions lo and hi, and the panel size. Writes the raw values at 0 and size.
            Result axis(int a, int b, int c, int d, int lo, int hi, int size, int16_t* min_out, int16_t* max_out) {
                const double low = (a + b) / 2.0, high = (c + d) / 2.0;
                const double span = high - low;
                if (span < kMinSpan && span > -kMinSpan) return Result::TooClose;
                const double limit = (span < 0 ? -span : span) * kMaxSkewPct / 100.0;
                if (iabs(a - b) > limit || iabs(c - d) > limit) return Result::Inconsistent;
                const double per_px = span / (hi - lo);
                *min_out = clamp16(low - lo * per_px);
                *max_out = clamp16(high + (size - hi) * per_px);
                return Result::Ok;
            }

            // Reads one integer at *p (after spaces); false if there is none.
            bool next_int(const char** p, long* out) {
                while (**p == ' ') (*p)++;
                char* end = nullptr;
                const long v = strtol(*p, &end, 10);
                if (end == *p) return false;
                *p = end;
                *out = v;
                return true;
            }
        }  // namespace

        void targets(int x0, int y0, int w, int h, Point out[4]) {
            const int l = x0 + kMargin, r = x0 + w - kMargin, t = y0 + kMargin, b = y0 + h - kMargin;
            out[0] = Point{(int16_t)l, (int16_t)t};
            out[1] = Point{(int16_t)r, (int16_t)t};
            out[2] = Point{(int16_t)r, (int16_t)b};
            out[3] = Point{(int16_t)l, (int16_t)b};
        }

        Result solve(const Point raw_in[4], const Point t[4], int w, int h, TouchCal* cal) {
            Point r[4];
            // Moving from the left targets (0, 3) to the right ones (1, 2) changes the screen's x: the
            // raw axis that changes more there is the panel's x.
            const int dx = iabs((raw_in[1].x + raw_in[2].x) - (raw_in[0].x + raw_in[3].x));
            const int dy = iabs((raw_in[1].y + raw_in[2].y) - (raw_in[0].y + raw_in[3].y));
            const bool swap = dy > dx;
            for (int i = 0; i < 4; i++) {
                r[i] = swap ? Point{raw_in[i].y, raw_in[i].x} : raw_in[i];
            }
            TouchCal c{};
            c.swap = swap;
            Result rx = axis(r[0].x, r[3].x, r[1].x, r[2].x, t[0].x, t[1].x, w, &c.x_min, &c.x_max);
            Result ry = axis(r[0].y, r[1].y, r[3].y, r[2].y, t[0].y, t[3].y, h, &c.y_min, &c.y_max);
            if (rx == Result::TooClose || ry == Result::TooClose) return Result::TooClose;
            if (rx != Result::Ok) return rx;
            if (ry != Result::Ok) return ry;
            *cal = c;
            return Result::Ok;
        }

        void apply(const TouchCal& cal, int rx, int ry, int w, int h, int* px, int* py) {
            if (cal.swap) {
                const int t = rx;
                rx = ry;
                ry = t;
            }
            const long sx = (long)cal.x_max - cal.x_min, sy = (long)cal.y_max - cal.y_min;
            *px = sx ? (int)(((long)rx - cal.x_min) * w / sx) : 0;
            *py = sy ? (int)(((long)ry - cal.y_min) * h / sy) : 0;
        }

        Point raw_for(const TouchCal& cal, int px, int py, int w, int h) {
            const int rx = cal.x_min + (int)((long)(cal.x_max - cal.x_min) * px / w);
            const int ry = cal.y_min + (int)((long)(cal.y_max - cal.y_min) * py / h);
            return cal.swap ? Point{(int16_t)ry, (int16_t)rx} : Point{(int16_t)rx, (int16_t)ry};
        }

        size_t format(const char* board_id, const TouchCal& cal, char* buf, size_t len) {
            const int n = snprintf(buf, len, "%s %d %d %d %d %d", board_id, cal.x_min, cal.x_max, cal.y_min,
                                   cal.y_max, cal.swap ? 1 : 0);
            return (n > 0 && (size_t)n < len) ? (size_t)n : 0;
        }

        bool parse(const char* text, const char* board_id, TouchCal* cal) {
            if (!text || !board_id || !*board_id) return false;
            const size_t id_len = strlen(board_id);
            if (strncmp(text, board_id, id_len) != 0 || text[id_len] != ' ') return false;
            const char* p = text + id_len;
            long v[5];
            for (long& x : v) {
                if (!next_int(&p, &x)) return false;
            }
            while (*p == ' ') p++;
            if (*p != '\0') return false;
            for (int i = 0; i < 4; i++) {
                if (v[i] < -32768 || v[i] > 32767) return false;
            }
            if (v[4] != 0 && v[4] != 1) return false;
            if (labs(v[1] - v[0]) < kMinSpan || labs(v[3] - v[2]) < kMinSpan) return false;
            *cal = TouchCal{(int16_t)v[0], (int16_t)v[1], (int16_t)v[2], (int16_t)v[3], v[4] == 1};
            return true;
        }

        size_t report_code(const TouchCal* cal, char* buf, size_t len) {
            const int n = cal ? snprintf(buf, len, "%d.%d.%d.%d.%d", cal->x_min, cal->x_max, cal->y_min, cal->y_max,
                                         cal->swap ? 1 : 0)
                              : snprintf(buf, len, "board");
            return (n > 0 && (size_t)n < len) ? (size_t)n : 0;
        }

    }  // namespace tcal
}  // namespace hw
