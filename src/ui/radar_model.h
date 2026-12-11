#pragma once
// The APRS radar's arithmetic (host-tested: test/test_radar). Positions are relative to the scope's centre, +x
// right, +y down; 0 degrees is up (north). No Arduino or LVGL here.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace ui::radar {

    constexpr float RANGES_KM[] = {5.0f, 10.0f, 25.0f, 50.0f, 100.0f};
    constexpr int RANGE_COUNT = sizeof(RANGES_KM) / sizeof(RANGES_KM[0]);
    constexpr int REACH_PX = 24;  // a tap picks the station nearest it within this distance
    constexpr uint32_t STALE_MS = 30u * 60u * 1000u;  // not heard for 30 min: drawn dimmed
    constexpr int PAGE = 5;  // list rows on screen (owner 2026-12-10: the range and count share the top row)

    struct Point {
        int16_t x, y;
    };

    // The smallest range step that holds the farthest station within 100 km (stations beyond are ignored).
    inline int auto_range(const float* dist_km, size_t n) {
        float far = 0.0f;
        for (size_t i = 0; i < n; i++)
            if (dist_km[i] <= RANGES_KM[RANGE_COUNT - 1] && dist_km[i] > far) far = dist_km[i];
        for (int r = 0; r < RANGE_COUNT; r++)
            if (far <= RANGES_KM[r]) return r;
        return RANGE_COUNT - 1;
    }

    inline int step_range(int idx, int dir) {
        const int r = idx + dir;
        return r < 0 ? 0 : (r >= RANGE_COUNT ? RANGE_COUNT - 1 : r);
    }

    // false when the station lies beyond the range (not drawn).
    inline bool to_screen(float dist_km, int bearing_deg, float range_km, int radius_px, Point& out) {
        if (!(range_km > 0.0f) || dist_km > range_km) return false;
        if (dist_km < 0.0f) dist_km = 0.0f;
        bearing_deg %= 360;
        if (bearing_deg < 0) bearing_deg += 360;
        const float r = dist_km / range_km * (float)radius_px;
        const float a = (float)bearing_deg * (float)M_PI / 180.0f;
        out.x = (int16_t)lroundf(r * sinf(a));
        out.y = (int16_t)lroundf(-r * cosf(a));
        return true;
    }

    // The index of the point nearest (tx, ty) within reach_px, or -1. Ties go to the lower index.
    inline int nearest(const Point* pts, size_t n, int tx, int ty, int reach_px) {
        int best = -1;
        long best_d2 = (long)reach_px * reach_px;
        for (size_t i = 0; i < n; i++) {
            const long dx = pts[i].x - tx, dy = pts[i].y - ty;
            const long d2 = dx * dx + dy * dy;
            if (d2 < best_d2 || (best < 0 && d2 == best_d2)) {
                best = (int)i;
                best_d2 = d2;
            }
        }
        return best;
    }

    // Unsigned arithmetic, so millis() wrapping (49.7 days) doesn't make a fresh station stale.
    inline bool stale(uint32_t now_ms, uint32_t last_seen_ms) { return now_ms - last_seen_ms >= STALE_MS; }

    // Indices sorted by distance, nearest first (stable); writes at most max. Returns how many were written.
    inline size_t order_by_distance(const float* dist_km, size_t n, uint8_t* out, size_t max) {
        uint8_t idx[32];
        if (n > sizeof(idx)) n = sizeof(idx);
        for (size_t i = 0; i < n; i++) {
            size_t j = i;
            while (j > 0 && dist_km[idx[j - 1]] > dist_km[i]) {
                idx[j] = idx[j - 1];
                j--;
            }
            idx[j] = (uint8_t)i;
        }
        const size_t k = n < max ? n : max;
        for (size_t i = 0; i < k; i++) out[i] = idx[i];
        return k;
    }

    // A list row's age, short enough for the 100 px panel: "now", "5m", "2h".
    inline void short_age(char* out, size_t n, uint32_t age_s) {
        if (age_s < 60) snprintf(out, n, "now");
        else if (age_s < 3600) snprintf(out, n, "%um", (unsigned)(age_s / 60));
        else snprintf(out, n, "%uh", (unsigned)(age_s / 3600));
    }

    // A comment as heard: control characters (tabs, telemetry bytes) become spaces, so the font draws no empty
    // boxes; UTF-8 letters (0x80 and up) stay.
    inline void printable(char* s) {
        for (; s && *s; s++)
            if ((unsigned char)*s < 0x20 || *s == 0x7F) *s = ' ';
    }

    // Screenshot builds: a made-up position per slot, the same every time, inside the range.
    inline void fake_position(size_t i, float range_km, float& dist_km, int& bearing_deg) {
        bearing_deg = (int)((i * 137u + 23u) % 360u);
        dist_km = range_km * (0.15f + 0.8f * (float)((i * 53u + 7u) % 100u) / 100.0f);
    }

}  // namespace ui::radar
