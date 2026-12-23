#pragma once
// The BME280's last 12 hours for the web console's Weather page (owner 2026-12-21): one reading every 15 minutes in
// a ring of 48, 6 bytes each, kept since boot. A gap (sensor missing) is stored as empty slots, so the chart's time
// axis stays true. Main loop only. Host-safe (test/test_web_data).
#include <stdint.h>

namespace sensor_history {

    constexpr int N = 48;
    constexpr uint32_t STEP_MS = 15UL * 60UL * 1000UL;
    constexpr int16_t NONE = INT16_MIN;  // an empty slot's t10

    struct Sample {
        int16_t t10;  // °C x 10; NONE = no reading
        uint16_t h10;  // % x 10
        uint16_t p10;  // station hPa x 10
    };

    struct Ring {
        Sample s[N] = {};
        uint8_t head = 0;  // the next slot to write
        uint8_t count = 0;
        uint32_t last_ms = 0;  // when the newest reading was stored

        bool due(uint32_t now_ms) const { return !count || now_ms - last_ms >= STEP_MS; }

        void put(const Sample& x) {
            s[head] = x;
            head = (uint8_t)((head + 1) % N);
            if (count < N) count++;
        }

        // A reading; empty slots first for each whole step missed since the last one (at most a full ring).
        void add(uint32_t now_ms, float t_c, float h_pct, float p_hpa) {
            if (count) {
                uint32_t missed = (now_ms - last_ms) / STEP_MS;
                missed = missed > 0 ? missed - 1 : 0;
                for (uint32_t i = 0; i < missed && i < (uint32_t)N; i++) put({NONE, 0, 0});
            }
            const auto clamp = [](float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi
                                                                                             : v; };
            put({(int16_t)(clamp(t_c, -99.9f, 99.9f) * 10.0f + (t_c < 0 ? -0.5f : 0.5f)),
                 (uint16_t)(clamp(h_pct, 0.0f, 100.0f) * 10.0f + 0.5f),
                 (uint16_t)(clamp(p_hpa, 0.0f, 1200.0f) * 10.0f + 0.5f)});
            // On the 15 min grid (readings come every 10 s, so each lands up to 10 s late); after a gap longer than
            // the ring, from now.
            const uint32_t steps = (now_ms - last_ms) / STEP_MS;
            last_ms = count > 1 && steps <= (uint32_t)N ? last_ms + steps * STEP_MS : now_ms;
        }

        // i = 0 is the oldest of `count`.
        const Sample& at(int i) const { return s[(head + N - count + i) % N]; }
    };

}  // namespace sensor_history
