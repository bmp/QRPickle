// The status LED patterns documented in docs/LEDColours.md (host test of src/hw/led_pattern).
#include <unity.h>
#include "../../src/hw/led_pattern.h"
#include "../../src/hw/led_pattern.cpp"  // host-safe; compiled into this test only

using namespace hw::led_rgb;

void setUp() {}
void tearDown() {}

static void assert_rgb(uint8_t r, uint8_t g, uint8_t b, Rgb c, const char* what) {
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(r, c.r, what);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(g, c.g, what);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(b, c.b, what);
}

static Rgb at(LEDState s, uint32_t now) { return pattern_color(s, now, -1, -1); }
static bool eq(Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

void test_boot_sequence_colours() {
    assert_rgb(180, 45, 0, at(STATE_BOOT_HW, 0), "hardware init: solid amber");
    assert_rgb(180, 45, 0, at(STATE_BOOT_HW, 12345), "amber is steady");
    assert_rgb(0, 0, 150, at(STATE_BOOT_WIFI, 777), "network search: solid blue");
    assert_rgb(0, 25, 0, at(STATE_BOOT_READY, 0), "ready: dim green");
    assert_rgb(0, 0, 0, at(STATE_OFF, 500), "standby: off");
}

void test_disabled_breathing_states_are_off() {
    for (uint32_t t = 0; t < 5000; t += 250) {
        assert_rgb(0, 0, 0, at(STATE_BOOT_SYNC, t), "services sync: off (breathing cyan disabled)");
        assert_rgb(0, 0, 0, at(STATE_WIFI_LOST, t), "link lost: off (breathing magenta disabled)");
    }
}

void test_fault_is_three_red_flashes_every_3_seconds() {
    int flashes = 0;
    bool was_on = false;
    for (uint32_t t = 0; t < 3000; t += 10) {
        Rgb c = at(STATE_FAULT, t);
        bool on = c.r == 200 && c.g == 0 && c.b == 0;
        if (!on) assert_rgb(0, 0, 0, c, "fault: dark between flashes");
        if (on && !was_on) flashes++;
        if (t >= 600) TEST_ASSERT_FALSE_MESSAGE(on, "fault: dark for the rest of the 3 s cycle");
        was_on = on;
    }
    TEST_ASSERT_EQUAL_INT(3, flashes);
    assert_rgb(200, 0, 0, at(STATE_FAULT, 3000), "fault: cycle repeats");
}

void test_priority_strobe_alternates_white_magenta_for_3_seconds() {
    assert_rgb(120, 120, 120, pattern_color(STATE_OFF, 0, 0, -1), "strobe: white");
    assert_rgb(150, 0, 150, pattern_color(STATE_OFF, 125, 125, -1), "strobe: magenta after 125 ms");
    assert_rgb(120, 120, 120, pattern_color(STATE_OFF, 250, 250, -1), "strobe: white again");
    assert_rgb(120, 120, 120, pattern_color(STATE_OFF, 3000, 3000, -1), "strobe: still on at 3 s");
    assert_rgb(0, 0, 0, pattern_color(STATE_OFF, 3001, 3001, -1), "strobe: over after 3 s");
}

void test_traffic_pulse_is_30ms_of_faint_cyan() {
    assert_rgb(0, 40, 60, pattern_color(STATE_OFF, 10, -1, 0), "pulse: faint cyan");
    assert_rgb(0, 40, 60, pattern_color(STATE_OFF, 40, -1, 30), "pulse: lasts 30 ms");
    assert_rgb(0, 0, 0, pattern_color(STATE_OFF, 41, -1, 31), "pulse: over after 30 ms");
}

void test_priorities_strobe_over_pulse_over_state() {
    assert_rgb(120, 120, 120, pattern_color(STATE_FAULT, 0, 0, 0), "strobe wins over pulse and fault");
    assert_rgb(0, 40, 60, pattern_color(STATE_BOOT_WIFI, 0, -1, 0), "pulse wins over state");
    assert_rgb(0, 0, 150, pattern_color(STATE_BOOT_WIFI, 0, 5000, 100), "expired effects show the state");
}

void test_common_anode_inversion() {
    TEST_ASSERT_EQUAL_UINT8(255, pwm_duty(0));   // off
    TEST_ASSERT_EQUAL_UINT8(0, pwm_duty(255));   // fully on
    TEST_ASSERT_EQUAL_UINT8(75, pwm_duty(180));  // amber red channel
}

void test_pass_alert_soon_is_a_purple_double_blink_every_10s() {
    const Rgb purple = {90, 0, 160}, off = {0, 0, 0};
    TEST_ASSERT_TRUE(eq(pattern_color(STATE_OFF, 50, -1, -1, PassAlert::SOON), purple));
    TEST_ASSERT_TRUE(eq(pattern_color(STATE_OFF, 200, -1, -1, PassAlert::SOON), off));
    TEST_ASSERT_TRUE(eq(pattern_color(STATE_OFF, 350, -1, -1, PassAlert::SOON), purple));
    TEST_ASSERT_TRUE(eq(pattern_color(STATE_OFF, 5000, -1, -1, PassAlert::SOON), off));
    TEST_ASSERT_TRUE(eq(pattern_color(STATE_OFF, 10050, -1, -1, PassAlert::SOON), purple));
    // HamAlert strobe and traffic pulse still win.
    TEST_ASSERT_TRUE(eq(pattern_color(STATE_OFF, 50, -1, 10, PassAlert::SOON), Rgb{0, 40, 60}));
}

void test_pass_alert_now_breathes_purple() {
    const Rgb low = pattern_color(STATE_OFF, 0, -1, -1, PassAlert::NOW);
    const Rgb high = pattern_color(STATE_OFF, 2000, -1, -1, PassAlert::NOW);
    TEST_ASSERT_EQUAL_UINT8(9, low.r);  // 10 %
    TEST_ASSERT_EQUAL_UINT8(16, low.b);
    TEST_ASSERT_EQUAL_UINT8(90, high.r);  // 100 % at mid-period
    TEST_ASSERT_EQUAL_UINT8(160, high.b);
    TEST_ASSERT_EQUAL_UINT8(0, high.g);
    TEST_ASSERT_TRUE(eq(pattern_color(STATE_OFF, 1000, -1, -1, PassAlert::NOW),
                        pattern_color(STATE_OFF, 3000, -1, -1, PassAlert::NOW)));  // symmetric
}

void test_setup_hotspot_keeps_amber_after_boot() {
    // docs/LEDColours.md: amber stays on while the setup hotspot is up (the end of setup() and of
    // the splash used to switch it off).
    TEST_ASSERT_EQUAL(STATE_BOOT_HW, boot_done_state(STATE_OFF, true));
    TEST_ASSERT_EQUAL(STATE_BOOT_HW, boot_done_state(STATE_BOOT_READY, true));
    TEST_ASSERT_EQUAL(STATE_OFF, boot_done_state(STATE_OFF, false));
    TEST_ASSERT_EQUAL(STATE_BOOT_READY, boot_done_state(STATE_BOOT_READY, false));
}


// v0.3.3: APRS watch list (owner 2026-12-03): three 100 ms green blinks, 200 ms apart, once.
void test_watch_blink_is_three_green_blinks() {
    const uint32_t on[] = {0, 50, 99, 200, 299, 400, 499}, off[] = {100, 150, 199, 300, 399, 500};
    for (uint32_t age : on)
        assert_rgb(0, 120, 0, pattern_color(STATE_OFF, 1000 + age, -1, -1, PassAlert::NONE, (int32_t)age), "watch: green");
    for (uint32_t age : off)
        assert_rgb(0, 0, 0, pattern_color(STATE_OFF, 1000 + age, -1, -1, PassAlert::NONE, (int32_t)age), "watch: dark between");
    assert_rgb(0, 0, 0, pattern_color(STATE_OFF, 2000, -1, -1, PassAlert::NONE, (int32_t)WATCH_MS + 1), "watch: over");
}

// v0.3.3: thunderstorm (owner 2026-12-03): a 150 ms amber blink every 5 s while the alert lasts, half a
// period after the pass alert's double blink (which starts each 10 s), so both stay readable.
void test_storm_is_an_amber_blink_every_5s() {
    assert_rgb(180, 45, 0, pattern_color(STATE_OFF, 2500, -1, -1, PassAlert::NONE, -1, true), "storm: amber");
    assert_rgb(180, 45, 0, pattern_color(STATE_OFF, 2649, -1, -1, PassAlert::NONE, -1, true), "storm: 150 ms");
    assert_rgb(180, 45, 0, pattern_color(STATE_OFF, 7500, -1, -1, PassAlert::NONE, -1, true), "storm: next period");
    assert_rgb(0, 0, 0, pattern_color(STATE_OFF, 2650, -1, -1, PassAlert::NONE, -1, true), "storm: dark after");
    assert_rgb(0, 0, 0, pattern_color(STATE_OFF, 0, -1, -1, PassAlert::NONE, -1, true), "storm: dark before");
    assert_rgb(0, 0, 0, pattern_color(STATE_OFF, 2499, -1, -1, PassAlert::NONE, -1, true), "storm: dark until 2.5 s");
}

// The storm blink is an overlay: between its blinks the pass alert and the status colours show (review
// 2026-12-03: it used to keep the LED dark, hiding the pass alert and the fault flashes for hours).
void test_storm_blink_leaves_other_signals_visible() {
    assert_rgb(90, 0, 160, pattern_color(STATE_OFF, 0, -1, -1, PassAlert::SOON, -1, true), "pass blink during a storm");
    assert_rgb(90, 0, 160, pattern_color(STATE_OFF, 300, -1, -1, PassAlert::SOON, -1, true), "second pass blink");
    assert_rgb(180, 45, 0, pattern_color(STATE_OFF, 2500, -1, -1, PassAlert::SOON, -1, true), "storm blink between");
    const Rgb now = pattern_color(STATE_OFF, 1000, -1, -1, PassAlert::NOW, -1, false);
    assert_rgb(now.r, now.g, now.b, pattern_color(STATE_OFF, 1000, -1, -1, PassAlert::NOW, -1, true), "breathing kept");
    assert_rgb(200, 0, 0, pattern_color(STATE_FAULT, 0, -1, -1, PassAlert::NONE, -1, true), "fault flash kept");
}

void test_priorities_with_watch_and_storm() {
    // strobe > pulse > watch > storm blink > pass > state
    assert_rgb(120, 120, 120, pattern_color(STATE_OFF, 2500, 0, 0, PassAlert::SOON, 0, true), "strobe first");
    assert_rgb(0, 40, 60, pattern_color(STATE_OFF, 2501, -1, 1, PassAlert::SOON, 0, true), "pulse over watch");
    assert_rgb(0, 120, 0, pattern_color(STATE_OFF, 2500, -1, -1, PassAlert::SOON, 0, true), "watch over storm");
    assert_rgb(180, 45, 0, pattern_color(STATE_OFF, 2500, -1, -1, PassAlert::NOW, -1, true), "storm blink over the pass");
    assert_rgb(90, 0, 160, pattern_color(STATE_OFF, 0, -1, -1, PassAlert::SOON, -1, false), "pass when no storm");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_boot_sequence_colours);
    RUN_TEST(test_disabled_breathing_states_are_off);
    RUN_TEST(test_fault_is_three_red_flashes_every_3_seconds);
    RUN_TEST(test_priority_strobe_alternates_white_magenta_for_3_seconds);
    RUN_TEST(test_traffic_pulse_is_30ms_of_faint_cyan);
    RUN_TEST(test_priorities_strobe_over_pulse_over_state);
    RUN_TEST(test_common_anode_inversion);
    RUN_TEST(test_pass_alert_soon_is_a_purple_double_blink_every_10s);
    RUN_TEST(test_pass_alert_now_breathes_purple);
    RUN_TEST(test_setup_hotspot_keeps_amber_after_boot);
    RUN_TEST(test_watch_blink_is_three_green_blinks);
    RUN_TEST(test_storm_is_an_amber_blink_every_5s);
    RUN_TEST(test_storm_blink_leaves_other_signals_visible);
    RUN_TEST(test_priorities_with_watch_and_storm);
    return UNITY_END();
}
