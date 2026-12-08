#pragma once
// Thunderstorm alert (services/storm.h).
#include <unity.h>
#include "../../src/services/storm.h"

namespace storm_test {
    struct Block {
        uint32_t dt;
        char icon[4];
        uint32_t storm_dt = 0;
    };
}  // namespace storm_test

inline void test_storm_now_soon_none() {
    using services::storm::State;
    using storm_test::Block;
    uint32_t at = 1;
    const uint32_t now = 1700000000;
    const Block clear[] = {{now + 3600, "01d"}, {now + 3 * 3600, "02d"}};
    TEST_ASSERT_TRUE(services::storm::state(true, "11d", now - 600, clear, 2, now, at) == State::Now);  // current conditions
    TEST_ASSERT_TRUE(services::storm::state(true, "04n", now - 600, clear, 2, now, at) == State::None);
    TEST_ASSERT_EQUAL_UINT32(0, at);
    const Block soon[] = {{now + 1800, "10d"}, {now + 2 * 3600, "11n"}};
    TEST_ASSERT_TRUE(services::storm::state(true, "04n", now - 600, soon, 2, now, at) == State::Soon);
    TEST_ASSERT_EQUAL_UINT32(now + 2 * 3600, at);
    const Block later[] = {{now + 4 * 3600, "11d"}};  // more than 3 hours away
    TEST_ASSERT_TRUE(services::storm::state(true, "04n", now - 600, later, 1, now, at) == State::None);
    const Block running[] = {{now - 3600, "11d"}};  // the block started an hour ago and runs 2 more
    TEST_ASSERT_TRUE(services::storm::state(false, "", 0, running, 1, now, at) == State::Now);
    const Block over[] = {{now - 3 * 3600, "11d"}};
    TEST_ASSERT_TRUE(services::storm::state(false, "", 0, over, 1, now, at) == State::None);
    TEST_ASSERT_TRUE(services::storm::state(false, "", 0, soon, 2, 0, at) == State::None);  // no clock yet
    // Open-Meteo's first block starts with the current hour; a storm only in its third hour is Soon, at that
    // hour, not Now (review 2026-12-03: a storm 2 hours ahead raised "now").
    const Block hourly[] = {{now - 1800, "11n", now + 5400}};
    TEST_ASSERT_TRUE(services::storm::state(true, "04n", now - 600, hourly, 1, now, at) == State::Soon);
    TEST_ASSERT_EQUAL_UINT32(now + 5400, at);
    const Block far[] = {{now + 9000, "11n", now + 9000 + 7200}};  // the storm hour 4.5 h ahead: not yet
    TEST_ASSERT_TRUE(services::storm::state(true, "04n", now - 600, far, 1, now, at) == State::None);
    const Block hourly_now[] = {{now - 1800, "11n", now - 1800}};  // in the current hour
    TEST_ASSERT_TRUE(services::storm::state(true, "04n", now - 600, hourly_now, 1, now, at) == State::Now);
}

// The current report counts as "now" only while it is recent: a thunderstorm report kept after failed
// fetches used to keep the alert on for good (review 2026-12-03).
inline void test_storm_current_report_ages_out() {
    using services::storm::State;
    using storm_test::Block;
    uint32_t at = 1;
    const uint32_t now = 1700000000;
    const Block clear[] = {{now + 3600, "01d"}};
    TEST_ASSERT_TRUE(services::storm::state(true, "11d", now - 2 * 3600, clear, 1, now, at) == State::Now);
    TEST_ASSERT_TRUE(services::storm::state(true, "11d", now - services::storm::WINDOW_S, clear, 1, now, at) == State::None);
    TEST_ASSERT_TRUE(services::storm::state(true, "11d", 0, clear, 1, now, at) == State::Now);  // no report time
    TEST_ASSERT_TRUE(services::storm::state(true, "11d", now - 5 * 3600, clear, 1, 0, at) == State::Now);  // no clock
}
