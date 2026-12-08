#pragma once
// Weather NEARBY tab (owner 2026-12-03): one monospace table, units in the header (core/units.h).
#include <unity.h>
#include <string.h>
#include "../../src/services/wx_nearby_text.h"

inline void test_wx_nearby_header_and_rows() {
    char l1[64], l2[64], row[64];
    services::wx_nearby_header(0, 0, 0, 0, l1, sizeof(l1), l2, sizeof(l2));  // metric
    TEST_ASSERT_EQUAL_STRING("FROM      TEMP   HUM  PRESS   WIND    AGE  DIST", l1);
    TEST_ASSERT_EQUAL_STRING(
        "          \xC2\xB0"
        "C     %    hPa     m/s          km",
        l2);  // padded by letters
    services::aprs::Weather w{};
    w.has_temp = w.has_hum = w.has_press = w.has_wind = true;
    w.temp_c = 24.8f;
    w.humidity = 70;
    w.press_hpa = 1015.8f;
    w.wind_ms = 2.0f;
    w.wind_dir = 45;
    services::wx_nearby_row("VU2ABC-13", w, "4m", 3, 0, 0, 0, 0, row, sizeof(row));
    TEST_ASSERT_EQUAL_STRING("VU2ABC-13 24.8   70%  1015.8  2 NE    4m   3", row);
    TEST_ASSERT_TRUE(strlen(row) <= 50);  // the guide's line length
    services::aprs::Weather none{};
    services::wx_nearby_row("Sensor", none, "now", -1, 0, 0, 0, 0, row, sizeof(row));
    TEST_ASSERT_EQUAL_STRING("Sensor    --     --   --      --      now  --", row);
    // other units: F, inHg, mph, miles
    services::wx_nearby_header(1, 1, 2, 1, l1, sizeof(l1), l2, sizeof(l2));
    TEST_ASSERT_EQUAL_STRING(
        "          \xC2\xB0"
        "F     %    inHg    mph          mi",
        l2);
    services::wx_nearby_row("VU2ABC-13", w, "4m", 3, 1, 1, 2, 1, row, sizeof(row));
    TEST_ASSERT_EQUAL_STRING("VU2ABC-13 76.6   70%  30.00   4 NE    4m   2", row);
}
