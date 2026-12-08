#pragma once
// Auto-brightness: the light sensor's reading -> backlight level. Host-safe (test/test_brightness).
//
// The CYD's light sensor reads HIGH in the dark and LOW in light, and its response is strongly non-linear.
// Measured on the owner's CYD (2026-12-08, 12-bit, 12 dB): dark room ~1880, small bulb 18-65, tubelight 0.
// So the level follows the logarithm of the reading, inverted, eased by a 0.75 power. Levels set by the owner on
// that CYD: tubelight 255, small bulb (~50) about 120, dark 35.
// (Before v0.4 the level followed the reading in a straight line, which made the screen brighter in the dark.)
#include <math.h>
#include <stdint.h>

namespace services {
    namespace auto_brightness {

        constexpr int DARK_RAW = 1800;  // a dark room reads 1845-1940: at or above this, the dimmest level
        constexpr uint8_t MIN_LEVEL = 35;  // dark room: still readable at night
        constexpr float EASE = 0.75f;  // < 1 lowers the middle (bulb ~50 -> ~120) without moving the ends
        constexpr uint8_t MAX_LEVEL = 255;  // bright room

        inline uint8_t level(int raw) {
            if (raw < 0) raw = 0;
            if (raw > DARK_RAW) raw = DARK_RAW;
            const float darkness = powf(logf(1.0f + (float)raw) / logf(1.0f + (float)DARK_RAW), EASE);  // 0 bright .. 1 dark
            return (uint8_t)lroundf(MAX_LEVEL - (MAX_LEVEL - MIN_LEVEL) * darkness);
        }

    }  // namespace auto_brightness
}  // namespace services
