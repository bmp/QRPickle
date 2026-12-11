// Battery level from the INA219's voltage (host test of src/hw/battery_model.h, v0.4).
#include <unity.h>
#include "../../src/hw/battery_model.h"

using namespace hw::battery;

void setUp() {}
void tearDown() {}

void test_percent_ends_and_clamps() {
    TEST_ASSERT_EQUAL_INT(100, percent_from_volts(4.20f));
    TEST_ASSERT_EQUAL_INT(100, percent_from_volts(4.35f));  // above full (charging): clamps
    TEST_ASSERT_EQUAL_INT(0, percent_from_volts(3.27f));
    TEST_ASSERT_EQUAL_INT(0, percent_from_volts(2.90f));  // below empty: clamps
    TEST_ASSERT_EQUAL_INT(0, percent_from_volts(0.0f));  // no reading
}

void test_percent_table_points_and_between() {
    TEST_ASSERT_EQUAL_INT(50, percent_from_volts(3.84f));
    TEST_ASSERT_EQUAL_INT(80, percent_from_volts(4.02f));
    TEST_ASSERT_EQUAL_INT(48, percent_from_volts(3.832f));  // between 3.82 (45) and 3.84 (50)
}

void test_percent_never_falls_as_volts_rise() {
    int last = -1;
    for (int mv = 3000; mv <= 4300; mv++) {
        int p = percent_from_volts(mv / 1000.0f);
        TEST_ASSERT_TRUE_MESSAGE(p >= last, "percent must not fall as the voltage rises");
        last = p;
    }
}

void test_icon_levels() {
    TEST_ASSERT_EQUAL_INT(4, icon_level(100));
    TEST_ASSERT_EQUAL_INT(4, icon_level(88));
    TEST_ASSERT_EQUAL_INT(3, icon_level(87));
    TEST_ASSERT_EQUAL_INT(2, icon_level(50));
    TEST_ASSERT_EQUAL_INT(1, icon_level(13));
    TEST_ASSERT_EQUAL_INT(0, icon_level(12));
    TEST_ASSERT_EQUAL_INT(0, icon_level(0));
}

void test_alert_with_hysteresis() {
    Alert a = Alert::Normal;
    a = next_alert(a, 31);
    TEST_ASSERT_EQUAL_INT((int)Alert::Normal, (int)a);
    a = next_alert(a, 29);
    TEST_ASSERT_EQUAL_INT((int)Alert::Low, (int)a);  // amber under 30 %
    a = next_alert(a, 31);
    TEST_ASSERT_EQUAL_INT((int)Alert::Low, (int)a);  // stays amber until 33 %
    a = next_alert(a, 33);
    TEST_ASSERT_EQUAL_INT((int)Alert::Normal, (int)a);
    a = next_alert(a, 14);
    TEST_ASSERT_EQUAL_INT((int)Alert::Critical, (int)a);  // red under 15 %
    a = next_alert(a, 16);
    TEST_ASSERT_EQUAL_INT((int)Alert::Critical, (int)a);  // stays red until 18 %
    a = next_alert(a, 18);
    TEST_ASSERT_EQUAL_INT((int)Alert::Low, (int)a);
}

void test_lowest_and_reset() {
    Tracker t;
    TEST_ASSERT_FALSE(t.has_reading());
    t.add(10, 3.90f);
    t.add(20, 3.85f);
    t.add(30, 3.88f);
    TEST_ASSERT_TRUE(t.has_reading());
    TEST_ASSERT_EQUAL_FLOAT(3.88f, t.volts());
    TEST_ASSERT_EQUAL_FLOAT(3.85f, t.lowest_volts());
    TEST_ASSERT_EQUAL_UINT32(20, t.lowest_at_s());
    TEST_ASSERT_EQUAL_UINT32(10, t.since_s());
    t.reset_lowest(40);
    TEST_ASSERT_EQUAL_FLOAT(3.88f, t.lowest_volts());  // starts again from the latest reading
    TEST_ASSERT_EQUAL_UINT32(40, t.lowest_at_s());
    TEST_ASSERT_EQUAL_UINT32(40, t.since_s());
}

void test_no_reading_is_ignored() {
    Tracker t;
    t.add(10, 0.0f);  // INA219 answered nothing useful (J1 out): not a battery reading
    TEST_ASSERT_FALSE(t.has_reading());
}

// A steady discharge: the voltage that gives `pct` percent, falling 10 % per hour from 60 %.
static float volts_for_percent(int pct) {
    for (int mv = 3270; mv <= 4200; mv++)
        if (percent_from_volts(mv / 1000.0f) >= pct) return mv / 1000.0f;
    return 4.2f;
}

void test_time_left_needs_twenty_minutes() {
    Tracker t;
    for (uint32_t s = 0; s <= 19 * 60; s += 60) t.add(s, volts_for_percent(60 - (int)(s / 360)));
    TEST_ASSERT_EQUAL_INT(-1, t.minutes_left());
}

void test_time_left_from_a_steady_discharge() {
    Tracker t;
    for (uint32_t s = 0; s <= 40 * 60; s += 60) t.add(s, volts_for_percent(60 - (int)(s / 360)));
    // After 40 min at 10 %/h the pack is near 54 %: about 5.4 h left.
    int m = t.minutes_left();
    TEST_ASSERT_TRUE_MESSAGE(m > 4 * 60 && m < 7 * 60, "about 5-6 hours left");
    TEST_ASSERT_FALSE(t.charging());
}

void test_flat_voltage_gives_no_estimate() {
    Tracker t;
    for (uint32_t s = 0; s <= 40 * 60; s += 60) t.add(s, (s / 60) % 2 ? 3.851f : 3.849f);  // noise only
    TEST_ASSERT_EQUAL_INT(-1, t.minutes_left());
    TEST_ASSERT_FALSE(t.charging());
}

void test_rising_voltage_is_charging() {
    Tracker t;
    for (uint32_t s = 0; s <= 10 * 60; s += 60) t.add(s, 3.80f + 0.002f * (s / 60));  // +0.12 V/h
    TEST_ASSERT_TRUE(t.charging());
    TEST_ASSERT_EQUAL_INT(-1, t.minutes_left());  // no time left while charging
}

void test_charging_ends_when_the_voltage_falls_again() {
    Tracker t;
    uint32_t s = 0;
    for (; s <= 10 * 60; s += 60) t.add(s, 3.80f + 0.002f * (s / 60));
    TEST_ASSERT_TRUE(t.charging());
    float v = 3.82f;
    for (; s <= 30 * 60; s += 60) t.add(s, v -= 0.002f);  // charger unplugged, falling
    TEST_ASSERT_FALSE(t.charging());
}

void test_readings_faster_than_a_minute_keep_the_trend() {
    Tracker t;
    for (uint32_t s = 0; s <= 40 * 60; s += 5) t.add(s, volts_for_percent(60 - (int)(s / 360)));
    int m = t.minutes_left();
    TEST_ASSERT_TRUE_MESSAGE(m > 4 * 60 && m < 7 * 60, "the same estimate when read every 5 s");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_percent_ends_and_clamps);
    RUN_TEST(test_percent_table_points_and_between);
    RUN_TEST(test_percent_never_falls_as_volts_rise);
    RUN_TEST(test_icon_levels);
    RUN_TEST(test_alert_with_hysteresis);
    RUN_TEST(test_lowest_and_reset);
    RUN_TEST(test_no_reading_is_ignored);
    RUN_TEST(test_time_left_needs_twenty_minutes);
    RUN_TEST(test_time_left_from_a_steady_discharge);
    RUN_TEST(test_flat_voltage_gives_no_estimate);
    RUN_TEST(test_rising_voltage_is_charging);
    RUN_TEST(test_charging_ends_when_the_voltage_falls_again);
    RUN_TEST(test_readings_faster_than_a_minute_keep_the_trend);
    return UNITY_END();
}
