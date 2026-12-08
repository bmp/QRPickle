#pragma once
// Auto-brightness: the light sensor's reading -> backlight level. Host-safe (test/test_brightness).
//
// The CYD's light sensor reads HIGH in the dark and LOW in light, and its response is strongly non-linear.
// Measured on the owner's CYD (2026-12-08, 12-bit, 12 dB): dark room ~1880, small bulb 18-65, tubelight 0.
// So the level follows the logarithm of the reading, inverted: bright room -> full, dark -> dim but readable.
// (Before v0.4 the level followed the reading in a straight line, which made the screen brighter in the dark.)
#include <math.h>
#include <stdint.h>

namespace services {
    namespace auto_brightness {

        constexpr int DARK_RAW = 2000;  // a dark room reads ~1880: at or above this, the dimmest level
        constexpr uint8_t MIN_LEVEL = 25;  // dark room: still readable at night
        constexpr uint8_t MAX_LEVEL = 255;  // bright room

        inline uint8_t level(int raw) {
            if (raw < 0) raw = 0;
            if (raw > DARK_RAW) raw = DARK_RAW;
            const float darkness = logf(1.0f + (float)raw) / logf(1.0f + (float)DARK_RAW);  // 0 bright .. 1 dark
            return (uint8_t)lroundf(MAX_LEVEL - (MAX_LEVEL - MIN_LEVEL) * darkness);
        }

    }  // namespace auto_brightness
}  // namespace services
