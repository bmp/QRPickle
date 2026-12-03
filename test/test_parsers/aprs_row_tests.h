#pragma once
#include <unity.h>
#include <string.h>
#include "../../src/services/aprs_row_text.h"

inline void test_aprs_row_text_columns() {
    char out[64];
    services::aprs_row_text("VU3HGG-WX", "Station", 12.34f, 47, false, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("VU3HGG-WX Station      12.3 km      47\xC2\xB0 NE", out);  // 9-character calls fit (v0.3.3)
    services::aprs_row_text("VU2ABC-9", "Fixed Base", 3.0f, 359, false, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("VU2ABC-9  Fixed Base   3.0 km       359\xC2\xB0 N", out);
    services::aprs_row_text("VU2ABC-9", "Runner", 3.0f, 200, true, 0, out, sizeof(out));  // screenshot builds
    TEST_ASSERT_EQUAL_STRING("VU2ABC-9  Runner       -- km        --", out);
    services::aprs_row_text("VU2ABC-9", "Runner", 3.0f, -5, false, 0, out, sizeof(out));  // bad bearing -> 0
    TEST_ASSERT_EQUAL_STRING("VU2ABC-9  Runner       3.0 km       0\xC2\xB0 N", out);
}

// The longest type and a 9-character call (VU2RCY-13 used to show as VU2RCY-1, 2026-12-03).
inline void test_aprs_row_text_longest_values() {
    char out[64];
    services::aprs_row_text("VU2RCY-13", "Radios/APRS", 1.0f, 0, false, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("VU2RCY-13 Radios/APRS  1.0 km       0\xC2\xB0 N", out);
}

inline void test_aprs_row_text_miles() {
    char out[64];
    services::aprs_row_text("VU3HGG-WX", "Station", 12.34f, 47, false, 1, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("VU3HGG-WX Station      7.7 mi       47\xC2\xB0 NE", out);
    services::aprs_row_text("VU2ABC-9", "Runner", 3.0f, 200, true, 1, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("VU2ABC-9  Runner       -- mi        --", out);
}
