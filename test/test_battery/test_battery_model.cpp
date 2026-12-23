// Battery level from the INA219's voltage (host test of src/hw/battery_model.h, v0.4).
#include <unity.h>
#include "../../src/hw/battery_model.h"
#include "../../src/hw/battery_history.h"

using namespace hw::battery;

void setUp() {}
void tearDown() {}

void test_percent_under_load_and_plausible_readings() {
    using namespace hw::battery;
    // 2026-12-17's log: 3.69 V at 290 mA read 10 % from the rest curve; under load it is ~3.76 V at rest
    TEST_ASSERT_EQUAL_INT(percent_from_volts(3.69f), percent_under_load(3.69f, 0));
    TEST_ASSERT_TRUE(percent_under_load(3.69f, 290) > percent_from_volts(3.69f) + 10);
    TEST_ASSERT_TRUE(percent_under_load(3.95f, -200) < percent_from_volts(3.95f));  // charging reads high
    TEST_ASSERT_TRUE(ina219_plausible(1000 << 3, -2900));  // 4.0 V, 290 mA
    TEST_ASSERT_FALSE(ina219_plausible((1000 << 3) | 1, -2900));  // overflow bit
    TEST_ASSERT_FALSE(ina219_plausible(1000 << 3, 32760));  // the shunt at its top: 4.30 V, 3276 mA
    TEST_ASSERT_FALSE(ina219_plausible(1000 << 3, -32000));
    TEST_ASSERT_TRUE(ina219_plausible(1000 << 3, 31899));
    TEST_ASSERT_FALSE(ina219_plausible((1101 << 3), 100));  // 4.404 V on the bus
    TEST_ASSERT_TRUE(ina219_plausible((1100 << 3), 100));  // 4.400 V
    // 2026-12-21, battery side open: 0.168 V and 1638 mA passed as plausible; it is no battery, not an empty one
    TEST_ASSERT_TRUE(ina219_plausible(42 << 3, 16383));
    TEST_ASSERT_FALSE(reads_battery(0.168f));
    TEST_ASSERT_FALSE(reads_battery(2.49f));
    TEST_ASSERT_TRUE(reads_battery(2.5f));
    TEST_ASSERT_TRUE(reads_battery(3.69f));
    Tracker t;
    t.add(0, 0.168f);
    TEST_ASSERT_FALSE(t.has_reading());  // no lowest, no trend from the noise
}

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

void test_time_left_is_available_at_twenty_minutes() {
    Tracker t;
    for (uint32_t s = 0; s <= 20 * 60; s += 60) t.add(s, 3.87f - 0.03f * (s / 3600.0f));
    TEST_ASSERT_TRUE(t.minutes_left() >= 0);
}

void test_time_left_requires_a_fresh_reading() {
    Tracker t;
    for (uint32_t s = 0; s <= 40 * 60; s += 60) t.add(s, volts_for_percent(60 - (int)(s / 360)));
    TEST_ASSERT_TRUE(t.minutes_left() >= 0);
    TEST_ASSERT_EQUAL_INT(-1, t.minutes_left(false));
}

void test_time_left_one_percent_per_hour_threshold() {
    Tracker at_threshold, below_threshold;
    // On the 3.85-3.87 V curve segment, a 0.004 V/h fall is exactly 1 %/h.
    for (uint32_t s = 0; s <= 20 * 60; s += 60) {
        at_threshold.add(s, 3.86f - 0.004f * (s / 3600.0f));
        below_threshold.add(s, 3.86f - 0.0036f * (s / 3600.0f));
    }
    TEST_ASSERT_TRUE(at_threshold.minutes_left() >= 0);
    TEST_ASSERT_EQUAL_INT(-1, below_threshold.minutes_left());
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

void test_charging_threshold_is_point_zero_five_volts_per_hour() {
    Tracker at_threshold, below_threshold;
    for (uint32_t s = 0; s <= 10 * 60; s += 60) {
        at_threshold.add(s, 3.80f + 0.05f * (s / 3600.0f));
        below_threshold.add(s, 3.80f + 0.049f * (s / 3600.0f));
    }
    TEST_ASSERT_TRUE(at_threshold.charging());
    TEST_ASSERT_FALSE(below_threshold.charging());
    TEST_ASSERT_EQUAL_INT(-1, at_threshold.minutes_left());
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

// ---- History: 5-minute averages for the web console's Battery page ----
using hw::battery::History;
static History::Slot hist_buf[History::SLOTS];

void test_history_averages_a_slot_and_closes_it_at_the_boundary() {
    History h(hist_buf);
    h.add(0, 4.00f, 100.0f);
    h.add(150, 4.10f, 200.0f);
    TEST_ASSERT_EQUAL(0, h.count());  // still open
    h.add(300, 3.90f, -50.0f);  // the next slot
    TEST_ASSERT_EQUAL(1, h.count());
    TEST_ASSERT_EQUAL(4050, h.at(0).mv);
    TEST_ASSERT_EQUAL(1500, h.at(0).ma10);
    TEST_ASSERT_EQUAL(10, h.newest_age_s(310));
}

void test_history_gap_leaves_empty_slots() {
    History h(hist_buf);
    h.add(10, 4.0f, 100.0f);
    h.add(10 + 3 * 300, 3.9f, 100.0f);  // two slots without a reading
    TEST_ASSERT_EQUAL(3, h.count());
    TEST_ASSERT_EQUAL(4000, h.at(0).mv);
    TEST_ASSERT_EQUAL(0, h.at(1).mv);
    TEST_ASSERT_EQUAL(0, h.at(2).mv);
}

void test_history_keeps_the_last_day_only() {
    History h(hist_buf);
    for (uint32_t t = 0; t <= (History::SLOTS + 10) * 300; t += 300) h.add(t, 3.0f + t / 1e6f, 0);
    TEST_ASSERT_EQUAL(History::SLOTS, h.count());
    TEST_ASSERT_TRUE(h.at(0).mv < h.at(History::SLOTS - 1).mv);  // oldest first
    TEST_ASSERT_EQUAL(lroundf((3.0f + (History::SLOTS + 9) * 300 / 1e6f) * 1000), h.at(History::SLOTS - 1).mv);
}

void test_history_long_gap_is_at_most_a_day() {
    History h(hist_buf);
    h.add(0, 4.0f, 0);
    h.add(3 * 24 * 3600, 4.0f, 0);
    TEST_ASSERT_EQUAL(History::SLOTS, h.count());
    TEST_ASSERT_EQUAL(0, h.at(History::SLOTS - 1).mv);
}

void test_history_totals_used_and_charged() {
    History h(hist_buf);
    h.add(0, 3.9f, 120.0f);  // 5 min at 120 mA = 10 mAh used
    h.add(300, 4.0f, -600.0f);  // 5 min at -600 mA = 50 mAh charged
    h.add(600, 4.0f, 0);
    float used, charged;
    h.totals(used, charged);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, used);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, charged);
}

void test_history_without_storage_does_nothing() {
    History h;
    h.add(0, 4.0f, 1);
    h.add(600, 4.0f, 1);
    TEST_ASSERT_FALSE(h.ready());
    TEST_ASSERT_EQUAL(0, h.count());
    TEST_ASSERT_EQUAL(0, h.at(0).mv);
}

void test_history_clock_going_back_starts_a_new_slot() {
    History h(hist_buf);
    h.add(900, 4.0f, 0);
    h.add(5, 3.9f, 0);  // millis() wrapped
    TEST_ASSERT_EQUAL(1, h.count());
    h.add(400, 3.9f, 0);
    TEST_ASSERT_EQUAL(2, h.count());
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
    RUN_TEST(test_time_left_is_available_at_twenty_minutes);
    RUN_TEST(test_time_left_requires_a_fresh_reading);
    RUN_TEST(test_time_left_one_percent_per_hour_threshold);
    RUN_TEST(test_time_left_from_a_steady_discharge);
    RUN_TEST(test_flat_voltage_gives_no_estimate);
    RUN_TEST(test_rising_voltage_is_charging);
    RUN_TEST(test_charging_threshold_is_point_zero_five_volts_per_hour);
    RUN_TEST(test_charging_ends_when_the_voltage_falls_again);
    RUN_TEST(test_readings_faster_than_a_minute_keep_the_trend);
    RUN_TEST(test_history_averages_a_slot_and_closes_it_at_the_boundary);
    RUN_TEST(test_history_gap_leaves_empty_slots);
    RUN_TEST(test_history_keeps_the_last_day_only);
    RUN_TEST(test_history_long_gap_is_at_most_a_day);
    RUN_TEST(test_history_totals_used_and_charged);
    RUN_TEST(test_history_without_storage_does_nothing);
    RUN_TEST(test_history_clock_going_back_starts_a_new_slot);
    RUN_TEST(test_percent_under_load_and_plausible_readings);
    return UNITY_END();
}
