#pragma once
#include "../../src/services/wifi_retry.h"

// After a missed boot connect (6 of 10 boots in 2026-11 tests), retry the saved network every 15 s
// for 5 minutes, then every minute.
static void test_wifi_retry_fast_then_slow() {
    TEST_ASSERT_EQUAL_UINT32(15000, services::sta_retry_interval_ms(0));
    TEST_ASSERT_EQUAL_UINT32(15000, services::sta_retry_interval_ms(299999));
    TEST_ASSERT_EQUAL_UINT32(60000, services::sta_retry_interval_ms(300000));
    TEST_ASSERT_EQUAL_UINT32(60000, services::sta_retry_interval_ms(3600000));
}

// Core 3 retries a failed first connect once, then stops for AUTH_FAIL (reason 202: some routers
// refuse a board that reset seconds ago). While the board wants its saved network, a new attempt
// starts once the station has reported a disconnect since the last begin() and gone quiet for 3 s.
static void test_wifi_sta_retry_when_station_gave_up() {
    using services::sta_retry_due;
    TEST_ASSERT_FALSE(sta_retry_due(true, true, 10000, 1000));  // connected
    TEST_ASSERT_FALSE(sta_retry_due(false, false, 10000, 1000));  // no disconnect since begin(): still trying
    TEST_ASSERT_FALSE(sta_retry_due(false, true, 3999, 1000));  // the library may still be retrying
    TEST_ASSERT_TRUE(sta_retry_due(false, true, 4000, 1000));
    TEST_ASSERT_FALSE(sta_retry_due(false, true, 1500, 0xFFFFFC18u));  // millis() wrapped: 2.5 s ago
    TEST_ASSERT_TRUE(sta_retry_due(false, true, 2000, 0xFFFFFC18u));  // 3 s ago across the wrap
}

#include "../../src/services/wifi_pick.h"

// Several saved networks (v0.3.5): the first saved one in range, in the owner's order; else each in turn.
inline void test_wifi_pick_saved_network() {
    using namespace services::wifi_pick;
    const char* saved[] = {"Home", "", "Phone", "Club", ""};
    const char* seen_phone_club[] = {"Neighbour", "Club", "Phone"};
    TEST_ASSERT_EQUAL_INT(2, pick(saved, 5, SeenArray{seen_phone_club}, 3));  // Phone is above Club in the list
    const char* seen_home[] = {"Home"};
    TEST_ASSERT_EQUAL_INT(0, pick(saved, 5, SeenArray{seen_home}, 1));
    const char* seen_none[] = {"Neighbour", "home"};  // SSIDs are case-sensitive
    TEST_ASSERT_EQUAL_INT(-1, pick(saved, 5, SeenArray{seen_none}, 2));
    TEST_ASSERT_EQUAL_INT(-1, pick(saved, 5, SeenArray{nullptr}, 0));
    TEST_ASSERT_EQUAL_INT(0, next_in_turn(-1, saved, 5));
    TEST_ASSERT_EQUAL_INT(2, next_in_turn(0, saved, 5));
    TEST_ASSERT_EQUAL_INT(3, next_in_turn(2, saved, 5));
    TEST_ASSERT_EQUAL_INT(0, next_in_turn(3, saved, 5));  // wraps, skipping the empty slots
    // After a failed attempt the next one in range, not the same again (review 2026-12-03: network 1 in range
    // but with a changed password blocked network 2 for good).
    const char* seen_home_club[] = {"Club", "Home"};
    TEST_ASSERT_EQUAL_INT(3, pick_after(saved, 5, SeenArray{seen_home_club}, 2, 0));
    TEST_ASSERT_EQUAL_INT(0, pick_after(saved, 5, SeenArray{seen_home_club}, 2, 3));  // wraps
    TEST_ASSERT_EQUAL_INT(0, pick_after(saved, 5, SeenArray{seen_home}, 1, 0));  // the only one: again
    TEST_ASSERT_EQUAL_INT(0, pick_after(saved, 5, SeenArray{seen_home_club}, 2, -1));  // first attempt: in order
    const char* none[] = {"", "", ""};
    TEST_ASSERT_EQUAL_INT(-1, next_in_turn(-1, none, 3));
}
