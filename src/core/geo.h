#pragma once
// Distances, bearings and compass points on the Earth: the one place for them (APRS, DX/POTA/HamAlert
// distances, satellites, weather). Header-only and host-safe (test/test_units). Grid squares and the
// station's own position live in services/sun_calc.h (grid_to_latlon, station_location).
#include <math.h>
#include <stdint.h>

namespace geo {

    constexpr float EARTH_RADIUS_KM = 6371.0f;

    // 16-point compass name of a direction in degrees (any integer, wraps): N covers 348.75-11.25.
    inline const char* compass16(int deg) {
        static const char* const DIRS[16] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                             "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
        const int a = ((deg % 360) + 360) % 360;
        return DIRS[(a * 16 + 180) / 360 % 16];
    }

    // Great-circle distance in km (haversine).
    inline float distance_km(float lat1, float lon1, float lat2, float lon2) {
        const float k = (float)M_PI / 180.0f;
        const float dlat = (lat2 - lat1) * k, dlon = (lon2 - lon1) * k;
        float a = sinf(dlat / 2) * sinf(dlat / 2) + cosf(lat1 * k) * cosf(lat2 * k) * sinf(dlon / 2) * sinf(dlon / 2);
        if (a > 1.0f) a = 1.0f;  // float rounding passes 1 near the antipode: NaN
        return EARTH_RADIUS_KM * 2.0f * atan2f(sqrtf(a), sqrtf(1.0f - a));
    }

    // Initial great-circle bearing from point 1 to point 2, 0-359 degrees.
    inline int bearing_deg(float lat1, float lon1, float lat2, float lon2) {
        const float k = (float)M_PI / 180.0f;
        const float dlon = (lon2 - lon1) * k;
        const float y = sinf(dlon) * cosf(lat2 * k);
        const float x = cosf(lat1 * k) * sinf(lat2 * k) - sinf(lat1 * k) * cosf(lat2 * k) * cosf(dlon);
        const int b = (int)lroundf(atan2f(y, x) * 180.0f / (float)M_PI);
        return ((b % 360) + 360) % 360;
    }

}  // namespace geo
