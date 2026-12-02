#pragma once
// APRS watch list (owner 2026-12-03): matching, the APRS-IS buddy filter and the list order.
#include <unity.h>
#include <string.h>
#include "../../src/services/aprs_watch.h"

inline void test_aprs_watch_matching() {
    const char* list = "VU2ABC-9,VU3XYZ";
    TEST_ASSERT_TRUE(services::aprs_watch::matches(list, "VU2ABC-9"));
    TEST_ASSERT_FALSE(services::aprs_watch::matches(list, "VU2ABC-7"));  // another SSID than the one given
    TEST_ASSERT_TRUE(services::aprs_watch::matches(list, "VU3XYZ"));  // no SSID in the list: any SSID
    TEST_ASSERT_TRUE(services::aprs_watch::matches(list, "VU3XYZ-12"));
    TEST_ASSERT_FALSE(services::aprs_watch::matches(list, "VU3XYZA"));  // a different call
    TEST_ASSERT_FALSE(services::aprs_watch::matches(list, "VU2ABC"));
    TEST_ASSERT_FALSE(services::aprs_watch::matches("", "VU2ABC"));
    TEST_ASSERT_FALSE(services::aprs_watch::matches(nullptr, "VU2ABC"));
}

inline void test_aprs_watch_buddy_filter() {
    char out[128];
    services::aprs_watch::buddy_filter("VU2ABC-9,VU3XYZ", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING(" b/VU2ABC-9/VU3XYZ*", out);  // appended to the login's filter
    services::aprs_watch::buddy_filter("", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
    char small[10];
    services::aprs_watch::buddy_filter("VU2ABC-9,VU3XYZ", small, sizeof(small));
    TEST_ASSERT_EQUAL_STRING("", small);  // doesn't fit: no half filter
}

namespace aprs_watch_test {
    struct St {
        const char* callsign;
        float distance_km;
        uint32_t last_seen_millis;
    };
}  // namespace aprs_watch_test

inline void test_aprs_list_order() {
    using aprs_watch_test::St;
    const St st[] = {{"A", 50, 100}, {"W1", 300, 200}, {"B", 5, 300}, {"W2", 10, 400}, {"C", 800, 500}};
    auto watched = [](const St& s) { return s.callsign[0] == 'W'; };
    auto keep = [](const St& s) { return strcmp(s.callsign, "C") != 0; };  // a type filter that hides C
    uint8_t idx[8];
    size_t n = services::aprs_watch::order(st, 5, false, watched, keep, idx, 8);  // NEAR
    TEST_ASSERT_EQUAL(4, n);
    const uint8_t near_want[] = {3, 1, 2, 0};  // watched newest first (W2, W1), then nearest (B, A)
    TEST_ASSERT_EQUAL_UINT8_ARRAY(near_want, idx, 4);
    n = services::aprs_watch::order(st, 5, true, watched, [](const St&) { return true; }, idx, 8);  // FAR, all
    const uint8_t far_want[] = {3, 1, 4, 0, 2};  // W2, W1, then C 800, A 50, B 5
    TEST_ASSERT_EQUAL(5, n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(far_want, idx, 5);
    n = services::aprs_watch::order(st, 5, true, watched, [](const St&) { return true; }, idx, 2);  // capped
    TEST_ASSERT_EQUAL(2, n);
}
