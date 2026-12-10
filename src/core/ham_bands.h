#pragma once
// The amateur bands, one table for every screen that names a band (PSK rows, the xOTA band filter). Host-safe
// (test/test_filters).
#include <math.h>
#include <stddef.h>
#include <stdint.h>

namespace ham_bands {

    struct Band {
        uint32_t lo, hi;  // Hz
        const char* name;
    };

    inline constexpr Band BANDS[] = {
        {1800000, 2000000, "160m"},
        {3500000, 4000000, "80m"},
        {5250000, 5450000, "60m"},
        {7000000, 7300000, "40m"},
        {10100000, 10150000, "30m"},
        {14000000, 14350000, "20m"},
        {18068000, 18168000, "17m"},
        {21000000, 21450000, "15m"},
        {24890000, 24990000, "12m"},
        {28000000, 29700000, "10m"},
        {50000000, 54000000, "6m"},
        {70000000, 71000000, "4m"},
        {144000000, 148000000, "2m"},
        {430000000, 440000000, "70cm"},
    };
    constexpr size_t COUNT = sizeof(BANDS) / sizeof(BANDS[0]);

    // The band of a frequency ("20m"), or "" outside them.
    inline const char* name(uint32_t hz) {
        for (const Band& b : BANDS)
            if (hz >= b.lo && hz <= b.hi) return b.name;
        return "";
    }

    inline const char* name_mhz(float mhz) {
        if (!(mhz > 0.0f) || mhz > 2000.0f) return "";  // below long's limit (32-bit on the ESP32)
        return name((uint32_t)lroundf(mhz * 1000000.0f));
    }

}  // namespace ham_bands
