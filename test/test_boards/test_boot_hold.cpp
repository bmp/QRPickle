// Factory reset by holding BOOT (src/hw/boot_hold.h); test_board_rules.cpp's main() calls run_boot_hold_tests().
#include <unity.h>
#include "../../src/hw/boot_hold.h"

using hw::boot_hold::Phase;
using hw::boot_hold::Tracker;

// Holds the button from `from` to `to` in 20 ms steps (the main loop's pace) and returns the last state.
static hw::boot_hold::State hold(Tracker& t, uint32_t from, uint32_t to) {
    hw::boot_hold::State s{Phase::Idle, 0};
    for (uint32_t ms = from; ms <= to; ms += 20) s = t.update(true, ms);
    return s;
}

static void test_boot_hold_counts_down_then_erases() {
    Tracker t;
    t.update(false, 0);  // seen released
    TEST_ASSERT_TRUE(hold(t, 100, 1000).phase == Phase::Held);  // 0.9 s: nothing yet
    hw::boot_hold::State s = hold(t, 1020, 1100);  // 1.0 s
    TEST_ASSERT_TRUE(s.phase == Phase::Countdown);
    TEST_ASSERT_EQUAL_UINT8(5, s.seconds_left);
    s = hold(t, 1120, 5100);  // 5.0 s held: 1 s left
    TEST_ASSERT_EQUAL_UINT8(1, s.seconds_left);
    TEST_ASSERT_TRUE(hold(t, 5120, 6100).phase == Phase::Erase);  // 6 s
}

static void test_boot_hold_release_cancels() {
    Tracker t;
    t.update(false, 0);
    TEST_ASSERT_TRUE(hold(t, 100, 4000).phase == Phase::Countdown);
    TEST_ASSERT_TRUE(t.update(false, 4020).phase == Phase::Idle);  // released: cancelled
    TEST_ASSERT_TRUE(hold(t, 4040, 5000).phase == Phase::Held);  // a new press starts from zero
}

static void test_boot_hold_needs_a_release_first() {
    Tracker t;  // held from boot (a USB adapter on BOOT): never counts
    TEST_ASSERT_TRUE(hold(t, 0, 10000).phase == Phase::Idle);
    t.update(false, 10020);
    TEST_ASSERT_TRUE(hold(t, 10040, 11100).phase == Phase::Countdown);
}

static void test_boot_hold_gap_restarts() {
    Tracker t;
    t.update(false, 0);
    TEST_ASSERT_TRUE(hold(t, 100, 3000).phase == Phase::Countdown);
    // the loop was busy for 4 s: the hold isn't known to have lasted, so it starts again
    TEST_ASSERT_TRUE(t.update(true, 7000).phase == Phase::Held);
    TEST_ASSERT_TRUE(hold(t, 7020, 8100).phase == Phase::Countdown);
}

void run_boot_hold_tests() {
    RUN_TEST(test_boot_hold_counts_down_then_erases);
    RUN_TEST(test_boot_hold_release_cancels);
    RUN_TEST(test_boot_hold_needs_a_release_first);
    RUN_TEST(test_boot_hold_gap_restarts);
}
