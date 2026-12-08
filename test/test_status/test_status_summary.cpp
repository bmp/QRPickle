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
    TEST_ASSERT_EQUAL_INT(1, row_count(f));  // WiFi only
    f.storm = true;
    f.update = true;
    f.cycle = 1;
    TEST_ASSERT_EQUAL_INT(4, row_count(f));  // WiFi, thunderstorm, update, cycling
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_all_well_has_no_dot);
    RUN_TEST(test_wifi_lost_shows_the_dot);
    RUN_TEST(test_thunderstorm_shows_the_dot_until_silenced);
    RUN_TEST(test_update_shows_the_dot);
    RUN_TEST(test_cycling_never_shows_the_dot);
    RUN_TEST(test_rows_follow_the_facts);
    return UNITY_END();
}
