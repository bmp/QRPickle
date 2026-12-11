// The home button's tap / hold logic (src/ui/home_hold.h): a tap goes home, a 2 s hold takes a screenshot, and
// a resistive panel's short contact drops during a firm hold don't turn it into a tap (owner's test 2026-12-05).
#include <unity.h>
#include "../../src/ui/home_hold.h"

using ui::HoldTracker;
using Act = ui::HoldTracker::Action;

void setUp() {}
void tearDown() {}

static Act run_until(HoldTracker& h, uint32_t from, uint32_t to) {
    Act got = Act::None;
    for (uint32_t t = from; t <= to; t += 10) {
        const Act a = h.poll(t);
        if (a != Act::None) got = a;
    }
    return got;
}

void test_quick_tap_goes_home_after_the_grace() {
    HoldTracker h;
    h.press(1000);
    h.release(1120, false);
    TEST_ASSERT_EQUAL(Act::None, h.poll(1200));  // still inside the grace period
    TEST_ASSERT_EQUAL(Act::Tap, run_until(h, 1210, 1500));
}

void test_hold_takes_a_screenshot_once_and_no_tap() {
    HoldTracker h;
    h.press(0);
    TEST_ASSERT_EQUAL(Act::Screenshot, run_until(h, 0, 2100));
    TEST_ASSERT_EQUAL(Act::None, run_until(h, 2110, 3000));  // once
    h.release(3000, false);
    TEST_ASSERT_EQUAL(Act::None, run_until(h, 3000, 3600));  // no tap after a hold
}

// An edition without SD card screenshots (docs/features.toml SD): a long hold is just a tap, never swallowed.
void test_without_screenshots_a_hold_is_a_tap() {
    HoldTracker h(false);
    h.press(0);
    TEST_ASSERT_EQUAL(Act::None, run_until(h, 0, 2500));
    h.release(2600, false);
    TEST_ASSERT_EQUAL(Act::Tap, run_until(h, 2610, 3000));
}

void test_firm_hold_with_contact_drops_is_still_a_hold() {
    HoldTracker h;
    h.press(0);
    h.release(700, false);  // contact lost for 80 ms
    h.press(780);
    h.release(1400, true);  // the point drifted off the icon (press lost)
    h.press(1500);
    TEST_ASSERT_EQUAL(Act::Screenshot, run_until(h, 1500, 2100));
    h.release(2500, false);
    TEST_ASSERT_EQUAL(Act::None, run_until(h, 2500, 3000));
}

void test_drop_after_the_screenshot_is_no_tap() {
    // Review 2026-12-05: the user keeps holding after the screenshot; a contact drop then must not go home.
    HoldTracker h;
    h.press(0);
    TEST_ASSERT_EQUAL(Act::Screenshot, run_until(h, 0, 2100));
    h.release(2300, false);
    h.press(2350);
    TEST_ASSERT_EQUAL(Act::None, run_until(h, 2350, 4800));  // no second screenshot either
    h.release(4800, false);
    TEST_ASSERT_EQUAL(Act::None, run_until(h, 4800, 5400));
}

void test_other_input_cancels_the_pending_tap() {
    // Review 2026-12-05: a tap decided 250 ms later must not override a tap elsewhere (menu, Settings).
    HoldTracker h;
    h.press(0);
    h.release(100, false);
    h.cancel_tap();  // another object was pressed after the release
    TEST_ASSERT_EQUAL(Act::None, run_until(h, 100, 600));
}

void test_lost_press_without_return_does_nothing() {
    HoldTracker h;
    h.press(0);
    h.release(300, true);  // slid off the button: neither tap nor screenshot
    TEST_ASSERT_EQUAL(Act::None, run_until(h, 300, 3000));
}

void test_two_taps_apart_are_two_taps() {
    HoldTracker h;
    h.press(0);
    h.release(100, false);
    TEST_ASSERT_EQUAL(Act::Tap, run_until(h, 100, 500));
    h.press(1000);
    h.release(1100, false);
    TEST_ASSERT_EQUAL(Act::Tap, run_until(h, 1100, 1500));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_quick_tap_goes_home_after_the_grace);
    RUN_TEST(test_hold_takes_a_screenshot_once_and_no_tap);
    RUN_TEST(test_without_screenshots_a_hold_is_a_tap);
    RUN_TEST(test_firm_hold_with_contact_drops_is_still_a_hold);
    RUN_TEST(test_drop_after_the_screenshot_is_no_tap);
    RUN_TEST(test_other_input_cancels_the_pending_tap);
    RUN_TEST(test_lost_press_without_return_does_nothing);
    RUN_TEST(test_two_taps_apart_are_two_taps);
    return UNITY_END();
}
