// Power save policy (host test of src/services/power_policy.h).
#include <string.h>
#include <unity.h>
#include "../../src/services/power_policy.h"
#include "../../src/hw/battery_model.h"

using namespace services::power;

void setUp() {}
void tearDown() {}

void test_limits_per_level() {
    Limits o = limits(Off), s = limits(Saver), m = limits(Max);
    TEST_ASSERT_EQUAL_UINT8(255, o.backlight_max);
    TEST_ASSERT_EQUAL_UINT16(0, o.sleep_max_s);
    TEST_ASSERT_TRUE(o.cycling);
    TEST_ASSERT_EQUAL_UINT8(1, o.download_factor);
    TEST_ASSERT_EQUAL_UINT8(128, s.backlight_max);
    TEST_ASSERT_EQUAL_UINT16(300, s.sleep_max_s);
    TEST_ASSERT_TRUE(s.cycling);
    TEST_ASSERT_FALSE(s.stop_live);
    TEST_ASSERT_EQUAL_UINT8(64, m.backlight_max);
    TEST_ASSERT_EQUAL_UINT16(60, m.sleep_max_s);
    TEST_ASSERT_FALSE(m.cycling);
    TEST_ASSERT_EQUAL_UINT8(3, m.download_factor);
    TEST_ASSERT_TRUE(m.stop_live);
    TEST_ASSERT_TRUE(m.modem_sleep);
    TEST_ASSERT_FALSE(s.modem_sleep);
    TEST_ASSERT_FALSE(o.modem_sleep);
}

// LOW_READINGS readings in a row; returns the last result.
static Level feed(StepUp& s, int pct, Level chosen) {
    Level l = Off;
    for (int i = 0; i < LOW_READINGS; i++) l = s.update(pct, chosen);
    return l;
}

void test_step_up_thresholds() {
    StepUp a;
    TEST_ASSERT_EQUAL(Off, feed(a, 30, Off));
    TEST_ASSERT_EQUAL(Saver, feed(a, 29, Off));
    StepUp b;
    TEST_ASSERT_EQUAL(Saver, feed(b, 15, Off));
    TEST_ASSERT_EQUAL(Max, feed(b, 14, Off));
    TEST_ASSERT_TRUE(b.automatic(Off));
}

// A dip under WiFi transmit: fewer low readings in a row than LOW_READINGS never steps up.
void test_a_short_dip_does_not_step_up() {
    StepUp s;
    for (int i = 0; i < 10; i++) {
        TEST_ASSERT_EQUAL(Off, s.update(10, Off));
        TEST_ASSERT_EQUAL(Off, s.update(10, Off));
        TEST_ASSERT_EQUAL(Off, s.update(60, Off));
    }
    TEST_ASSERT_FALSE(s.automatic(Off));
}

void test_latches_when_the_battery_recovers() {
    StepUp s;
    feed(s, 10, Off);
    TEST_ASSERT_EQUAL(Max, feed(s, 80, Off));
    TEST_ASSERT_EQUAL(Max, s.update(100, Off));
}

void test_owner_pick_releases_and_choice_is_never_lowered() {
    StepUp s;
    feed(s, 10, Off);
    s.owner_picked();
    TEST_ASSERT_EQUAL(Off, feed(s, 80, Off));
    TEST_ASSERT_FALSE(s.automatic(Off));
    StepUp t;
    TEST_ASSERT_EQUAL(Max, feed(t, 10, Max));
    TEST_ASSERT_FALSE(t.automatic(Max));  // the owner's own Max, not automatic
    TEST_ASSERT_EQUAL(Max, t.update(80, Saver));  // latched: still Max until the owner picks
    StepUp u;
    TEST_ASSERT_EQUAL(Max, feed(u, 25, Max));  // Saver wanted; the owner's Max is never lowered
}

void test_no_monitor_never_steps_up() {
    StepUp s;
    TEST_ASSERT_EQUAL(Off, feed(s, -1, Off));
    TEST_ASSERT_EQUAL(Saver, feed(s, -1, Saver));
    TEST_ASSERT_FALSE(s.automatic(Off));
}

void test_level_text_short_ascii() {  // each line at most 49 characters (the serial log)
    for (int l = Off; l <= GpsOnly; l++) {
        size_t line = 0;
        for (const char* t = level_text((Level)l); *t; t++) {
            if (*t == '\n') {
                line = 0;
                continue;
            }
            TEST_ASSERT_TRUE((unsigned char)*t >= 32 && (unsigned char)*t < 127);
            TEST_ASSERT_TRUE(++line <= 49);
        }
    }
}

// The step-up is fed percent_under_load (power_save.cpp): a cell sagging under the CYD's load must not read as empty.
// 3.65 V at 440 mA is about 28 % at rest (Saver), but 8 % read straight off the curve (Max).
static const char* cell(Level l, Row r, bool stepup = true) {
    static char b[16];
    cell_text(l, r, stepup, b, sizeof(b));
    return b;
}

void test_picker_table() {
    TEST_ASSERT_EQUAL_STRING("full", cell(Off, Row::Backlight));
    TEST_ASSERT_EQUAL_STRING("50 %", cell(Saver, Row::Backlight));
    TEST_ASSERT_EQUAL_STRING("25 %", cell(Max, Row::Backlight));
    TEST_ASSERT_EQUAL_STRING("-", cell(Off, Row::Sleep));
    TEST_ASSERT_EQUAL_STRING("5 min", cell(Saver, Row::Sleep));
    TEST_ASSERT_EQUAL_STRING("1 min", cell(Rover, Row::Sleep));
    TEST_ASSERT_EQUAL_STRING("sleeps", cell(Rover, Row::Wifi));
    TEST_ASSERT_EQUAL_STRING("on", cell(Saver, Row::Wifi));
    TEST_ASSERT_EQUAL_STRING("1 in 3", cell(Max, Row::Weather));
    TEST_ASSERT_EQUAL_STRING("on", cell(Rover, Row::Aprs));
    TEST_ASSERT_EQUAL_STRING("off", cell(Max, Row::HamAlert));
    TEST_ASSERT_EQUAL_STRING("5 min*", cell(Rover, Row::Beacon));
    TEST_ASSERT_EQUAL_STRING("30 min", cell(Off, Row::Beacon));
    TEST_ASSERT_EQUAL_STRING("-", cell(Max, Row::Beacon));
    TEST_ASSERT_EQUAL_STRING("Max", cell(Off, Row::Low));
    TEST_ASSERT_EQUAL_STRING("Max", cell(Saver, Row::Low));
    TEST_ASSERT_EQUAL_STRING("GPS only", cell(Rover, Row::Low));
    TEST_ASSERT_EQUAL_STRING("-", cell(Max, Row::Low));
    TEST_ASSERT_EQUAL_STRING("-", cell(Rover, Row::Low, false));
    for (const Level l : PICKER)  // the column is 8 characters wide
        for (int r = 0; r < ROWS; r++) TEST_ASSERT_LESS_OR_EQUAL(8, (int)strlen(cell(l, (Row)r)));
}

void test_step_up_from_loaded_readings() {
    StepUp s;
    TEST_ASSERT_EQUAL(Saver, feed(s, hw::battery::percent_under_load(3.65f, 440.0f), Off));
    StepUp raw;
    TEST_ASSERT_EQUAL(Max, feed(raw, hw::battery::percent_from_volts(3.65f), Off));
}

// Rover (owner 2026-12-21): APRS and HamAlert stay on, WiFi sleeps; GPS only turns the radio off.
void test_rover_and_gps_only_limits() {
    const Limits r = limits(Rover), g = limits(GpsOnly);
    TEST_ASSERT_EQUAL_UINT8(128, r.backlight_max);
    TEST_ASSERT_EQUAL_UINT16(60, r.sleep_max_s);
    TEST_ASSERT_FALSE(r.cycling);
    TEST_ASSERT_EQUAL_UINT8(3, r.download_factor);
    TEST_ASSERT_FALSE(r.stop_live);
    TEST_ASSERT_TRUE(r.modem_sleep);
    TEST_ASSERT_FALSE(r.wifi_off);
    TEST_ASSERT_EQUAL_UINT8(64, g.backlight_max);
    TEST_ASSERT_TRUE(g.stop_live);
    TEST_ASSERT_TRUE(g.wifi_off);
    for (int l = Off; l <= Max; l++) TEST_ASSERT_FALSE(limits((Level)l).wifi_off);
    TEST_ASSERT_EQUAL_UINT8(3, STORED_MAX);  // GPS only is never stored
}

void test_rover_steps_up_to_gps_only_under_15() {
    StepUp a;
    TEST_ASSERT_EQUAL(Rover, feed(a, 20, Rover));  // Saver's threshold doesn't touch Rover
    TEST_ASSERT_FALSE(a.automatic(Rover));
    TEST_ASSERT_EQUAL(Rover, feed(a, 15, Rover));
    TEST_ASSERT_EQUAL(GpsOnly, feed(a, 14, Rover));
    TEST_ASSERT_TRUE(a.automatic(Rover));
    TEST_ASSERT_EQUAL(GpsOnly, feed(a, 90, Rover));  // latched until the owner picks
    a.owner_picked();
    TEST_ASSERT_EQUAL(Rover, feed(a, 90, Rover));
    StepUp b;
    TEST_ASSERT_EQUAL(Rover, feed(b, -1, Rover));  // no battery monitor
    StepUp c;
    TEST_ASSERT_EQUAL(Max, feed(c, 10, Off));  // the other levels as before
    TEST_ASSERT_EQUAL(Max, feed(c, 10, Saver));
}

void test_beacon_interval() {
    TEST_ASSERT_EQUAL_UINT32(300, beacon_interval_s(Rover, true));
    TEST_ASSERT_EQUAL_UINT32(1800, beacon_interval_s(Rover, false));
    TEST_ASSERT_EQUAL_UINT32(1800, beacon_interval_s(Off, true));
    TEST_ASSERT_EQUAL_UINT32(1800, beacon_interval_s(Max, true));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_limits_per_level);
    RUN_TEST(test_step_up_thresholds);
    RUN_TEST(test_a_short_dip_does_not_step_up);
    RUN_TEST(test_latches_when_the_battery_recovers);
    RUN_TEST(test_owner_pick_releases_and_choice_is_never_lowered);
    RUN_TEST(test_no_monitor_never_steps_up);
    RUN_TEST(test_level_text_short_ascii);
    RUN_TEST(test_step_up_from_loaded_readings);
    RUN_TEST(test_picker_table);
    RUN_TEST(test_rover_and_gps_only_limits);
    RUN_TEST(test_rover_steps_up_to_gps_only_under_15);
    RUN_TEST(test_beacon_interval);
    return UNITY_END();
}
