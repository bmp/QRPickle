#pragma once
#include <unity.h>
#include <string.h>
#include "../../src/services/xota_row_text.h"

inline void test_xota_row_text_columns() {
    char out[64];
    services::xota_row_text("06:02", "US-11782", 14.074f, "FT8", "KC5JEC", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("06:02 US-11782    14.074 FT8  KC5JEC", out);
    services::xota_row_text("10:40", "I/LO-297", 10.0f, "CW", "IR0GY/P", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("10:40 I/LO-297    10.000 CW   IR0GY/P", out);
    services::xota_row_text("10:41", "W7W/LC-001X", 145.5f, "SSB", "VERYLONGCALL1/P", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("10:41 W7W/LC-001 145.500 SSB  VERYLONGCALL", out);  // cut, columns kept
    char small[10];
    services::xota_row_text("06:02", "US-11782", 14.074f, "FT8", "KC5JEC", small, sizeof(small));
    TEST_ASSERT_EQUAL_UINT32(9, strlen(small));  // never overflows
}

// SORT FAR on the POTA tab: the time column shows the distance (owner 2026-12-03), unit in the footer.
inline void test_xota_dist_text() {
    char out[8];
    services::xota_dist_text(14210, 0, out, sizeof(out));  // km
    TEST_ASSERT_EQUAL_STRING("14210", out);
    services::xota_dist_text(14210, 1, out, sizeof(out));  // miles
    TEST_ASSERT_EQUAL_STRING("8830", out);
    services::xota_dist_text(-1, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("--", out);
    services::xota_dist_text(0, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("0", out);
    char line[48];
    services::xota_dist_text(14210, 0, out, sizeof(out));
    services::xota_row_text(out, "US-13278", 28.074f, "FT8", "W7JDB", line, sizeof(line));
    TEST_ASSERT_EQUAL_STRING("14210 US-13278    28.074 FT8  W7JDB", line);  // fits the 5-character column
}
