// The status button's amber dot and the Status panel's rows (host test of src/ui/status_summary.h, v0.4).
#include <unity.h>
#include "../../src/ui/status_summary.h"

using namespace ui::status;

void setUp() {}
void tearDown() {}

static Facts calm() {
    Facts f{};
    f.wifi = true;
    return f;
}

void test_all_well_has_no_dot() { TEST_ASSERT_FALSE(attention(calm())); }

void test_wifi_lost_shows_the_dot() {
    Facts f = calm();
    f.wifi = false;
    TEST_ASSERT_TRUE(attention(f));
}

void test_thunderstorm_shows_the_dot_until_silenced() {
    Facts f = calm();
    f.storm = true;
    TEST_ASSERT_TRUE(attention(f));
    f.storm_silenced = true;  // the owner has seen it (the LED was silenced)
    TEST_ASSERT_FALSE(attention(f));
}

void test_update_shows_the_dot() {
    Facts f = calm();
    f.update = true;
    TEST_ASSERT_TRUE(attention(f));
}

void test_cycling_never_shows_the_dot() {
    Facts f = calm();
    f.cycle = 3;  // paused by the owner
    TEST_ASSERT_FALSE(attention(f));
}

void test_rows_follow_the_facts() {
    Facts f = calm();
    TEST_ASSERT_EQUAL_INT(3, row_count(f));  // WiFi, time source and power save
    f.storm = true;
    f.update = true;
    f.cycle = 1;
    TEST_ASSERT_EQUAL_INT(6, row_count(f));  // WiFi, time source, power save, thunderstorm, update, cycling
}

// v0.4: out-of-date web files need the owner too, and the web console lists the same things (one rule).
void test_web_files_stale_needs_attention() {
    Facts f = calm();
    f.web_files_stale = true;
    TEST_ASSERT_TRUE(attention(f));
    TEST_ASSERT_EQUAL_INT(4, row_count(f));  // WiFi, time source, power save, web files
}

// v0.4 on a CYD that still has layout A (a v0.3 web upload of a v0.4 image): one USB install fixes it.
void test_old_layout_needs_attention_first() {
    Facts f = calm();
    f.old_layout = true;
    TEST_ASSERT_TRUE(attention(f));
    TEST_ASSERT_EQUAL_INT(4, row_count(f));  // WiFi, time source, power save, flash layout
    f.wifi = false;
    f.update = true;
    const char* ids[MAX_NEEDS];
    TEST_ASSERT_EQUAL_UINT(3, needs(f, ids, MAX_NEEDS));
    TEST_ASSERT_EQUAL_STRING("layout", ids[0]);  // above everything: nothing else helps until it is fixed
    TEST_ASSERT_EQUAL_STRING("wifi", ids[1]);
}

void test_needs_lists_ids_in_order() {
    Facts f = calm();
    f.wifi = false;
    f.update = true;
    f.web_files_stale = true;
    f.storm = true;
    f.storm_silenced = true;  // seen: not listed
    f.cycle = 1;  // never listed
    const char* ids[8];
    TEST_ASSERT_EQUAL_UINT(3, needs(f, ids, 8));
    TEST_ASSERT_EQUAL_STRING("wifi", ids[0]);
    TEST_ASSERT_EQUAL_STRING("update", ids[1]);
    TEST_ASSERT_EQUAL_STRING("web_files", ids[2]);
}

void test_every_need_fits_max_needs() {
    Facts f{};
    f.storm = true;
    f.update = true;
    f.web_files_stale = true;
    f.old_layout = true;  // wifi false: all six
    f.power_auto = true;
    f.cycle = 1;
    const char* ids[MAX_NEEDS];
    TEST_ASSERT_EQUAL_UINT(MAX_NEEDS, needs(f, ids, MAX_NEEDS));
    TEST_ASSERT_EQUAL_INT(8, row_count(f));  // with the time source and power save, this is the scrollable-panel case
}

void test_needs_respects_max() {
    Facts f = calm();
    f.wifi = false;
    f.update = true;
    const char* ids[1];
    TEST_ASSERT_EQUAL_UINT(1, needs(f, ids, 1));
    TEST_ASSERT_EQUAL_STRING("wifi", ids[0]);
    TEST_ASSERT_EQUAL_UINT(0, needs(calm(), ids, 1));
}

void test_needs_and_the_dot_agree() {
    for (int m = 0; m < 128; m++) {
        Facts f{};
        f.wifi = m & 1;
        f.storm = m & 2;
        f.storm_silenced = m & 4;
        f.update = m & 8;
        f.web_files_stale = m & 16;
        f.old_layout = m & 32;
        f.power_auto = m & 64;
        const char* ids[8];
        TEST_ASSERT_EQUAL(attention(f), needs(f, ids, 8) > 0);
    }
}

void test_power_step_up_shows_the_dot() {  // owner 2026-12-17: the row always, the dot only when the battery stepped it up
    Facts f = calm();
    f.power = 2;
    TEST_ASSERT_FALSE(attention(f));
    f.power_auto = true;
    TEST_ASSERT_TRUE(attention(f));
    const char* ids[MAX_NEEDS];
    TEST_ASSERT_EQUAL_UINT(1, needs(f, ids, MAX_NEEDS));
    TEST_ASSERT_EQUAL_STRING("power", ids[0]);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_all_well_has_no_dot);
    RUN_TEST(test_wifi_lost_shows_the_dot);
    RUN_TEST(test_thunderstorm_shows_the_dot_until_silenced);
    RUN_TEST(test_update_shows_the_dot);
    RUN_TEST(test_cycling_never_shows_the_dot);
    RUN_TEST(test_rows_follow_the_facts);
    RUN_TEST(test_web_files_stale_needs_attention);
    RUN_TEST(test_old_layout_needs_attention_first);
    RUN_TEST(test_needs_lists_ids_in_order);
    RUN_TEST(test_needs_respects_max);
    RUN_TEST(test_every_need_fits_max_needs);
    RUN_TEST(test_needs_and_the_dot_agree);
    RUN_TEST(test_power_step_up_shows_the_dot);
    return UNITY_END();
}
