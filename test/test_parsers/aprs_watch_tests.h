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
    char out[services::aprs_watch::BUDDY_FILTER_MAX];
    services::aprs_watch::buddy_filter("VU2ABC-9,VU3XYZ", out, sizeof(out));
    // Appended to the login's filter. No SSID on the list: the call and any SSID, not every call that starts
    // with it ("VU3XYZ*" also matched VU3XYZA; review 2026-12-03).
    TEST_ASSERT_EQUAL_STRING(" b/VU2ABC-9/VU3XYZ/VU3XYZ-*", out);
    // The longest list the setting allows (10 calls of 9 characters, none with an SSID) fits.
    services::aprs_watch::buddy_filter(
        "AAAAAA001,AAAAAA002,AAAAAA003,AAAAAA004,AAAAAA005,AAAAAA006,AAAAAA007,AAAAAA008,AAAAAA009,AAAAAA010", out,
        sizeof(out));
    TEST_ASSERT_EQUAL(222, (int)strlen(out));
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
    size_t n = services::aprs_watch::order(st, 5, true, watched, keep, idx, 8);  // CLOSE
    TEST_ASSERT_EQUAL(4, n);
    const uint8_t near_want[] = {3, 1, 2, 0};  // watched newest first (W2, W1), then closest (B, A)
    TEST_ASSERT_EQUAL_UINT8_ARRAY(near_want, idx, 4);
    n = services::aprs_watch::order(st, 5, false, watched, [](const St&) { return true; }, idx, 8);  // NEW, all
    const uint8_t new_want[] = {3, 1, 4, 2, 0};  // W2, W1, then newest heard: C 500, B 300, A 100
    TEST_ASSERT_EQUAL(5, n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(new_want, idx, 5);
    n = services::aprs_watch::order(st, 5, false, watched, [](const St&) { return true; }, idx, 2);  // capped
    TEST_ASSERT_EQUAL(2, n);
}

// The page passes a buffer of exactly `max` entries: order() must never write past it (it wrote one index
// per shown station before, a stack overflow with more than 15 stations; review 2026-12-03), and the
// entries it keeps must be the first ones of the full order.
inline void test_aprs_list_order_bounded() {
    using aprs_watch_test::St;
    const St st[] = {{"A", 50, 100}, {"W1", 300, 200}, {"B", 5, 300}, {"W2", 10, 400}, {"C", 800, 500}};
    auto watched = [](const St& s) { return s.callsign[0] == 'W'; };
    auto all = [](const St&) { return true; };
    struct {
        uint8_t idx[3];
        uint8_t guard[4];
    } b;
    memset(&b, 0xEE, sizeof(b));
    size_t n = services::aprs_watch::order(st, 5, true, watched, all, b.idx, 3);  // CLOSE, room for 3 of 5
    TEST_ASSERT_EQUAL(3, n);
    const uint8_t near3[] = {3, 1, 2};  // W2, W1, then the closest other (B)
    TEST_ASSERT_EQUAL_UINT8_ARRAY(near3, b.idx, 3);
    const uint8_t untouched[] = {0xEE, 0xEE, 0xEE, 0xEE};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(untouched, b.guard, 4);
    n = services::aprs_watch::order(st, 5, false, watched, all, b.idx, 3);  // NEW: W2, W1, C (heard last)
    const uint8_t far3[] = {3, 1, 4};
    TEST_ASSERT_EQUAL(3, n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(far3, b.idx, 3);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(untouched, b.guard, 4);
    memset(&b, 0xEE, sizeof(b));
    n = services::aprs_watch::order(st, 5, false, watched, all, b.idx, 1);  // more watched than room: newest
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL_UINT8(3, b.idx[0]);
    TEST_ASSERT_EQUAL_UINT8(0xEE, b.idx[1]);  // nothing written past max
    memset(&b, 0xEE, sizeof(b));
    n = services::aprs_watch::order(st, 5, true, watched, all, b.idx, 0);
    TEST_ASSERT_EQUAL(0, n);
    TEST_ASSERT_EQUAL_UINT8(0xEE, b.idx[0]);  // max 0 writes nothing
}
