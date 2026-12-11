// The APRS radar's arithmetic (src/ui/radar_model.h): positions on the scope, the range steps, the station
// nearest a tap, when a station counts as stale, the list order and the screenshot builds' made-up positions.
#include <unity.h>
#include <string.h>
#include "../../src/ui/radar_model.h"

using namespace ui::radar;

void setUp() {}
void tearDown() {}

void test_auto_range_empty() { TEST_ASSERT_EQUAL_INT(0, auto_range(nullptr, 0)); }

void test_auto_range_picks_smallest_holding() {
    const float a[] = {3.0f, 7.5f, 24.0f};
    TEST_ASSERT_EQUAL_INT(2, auto_range(a, 3));  // 25 km
    const float b[] = {120.0f, 4.0f};
    TEST_ASSERT_EQUAL_INT(0, auto_range(b, 2));  // beyond 100 km is ignored
    const float c[] = {25.0f};
    TEST_ASSERT_EQUAL_INT(2, auto_range(c, 1));  // exactly on a step
    const float d[] = {100.0f};
    TEST_ASSERT_EQUAL_INT(4, auto_range(d, 1));
}

void test_step_range_clamps() {
    TEST_ASSERT_EQUAL_INT(0, step_range(0, -1));
    TEST_ASSERT_EQUAL_INT(4, step_range(4, +1));
    TEST_ASSERT_EQUAL_INT(3, step_range(2, +1));
    TEST_ASSERT_EQUAL_INT(1, step_range(2, -1));
}

void test_to_screen_centre() {
    Point p{9, 9};
    TEST_ASSERT_TRUE(to_screen(0.0f, 123, 10.0f, 100, p));
    TEST_ASSERT_EQUAL_INT(0, p.x);
    TEST_ASSERT_EQUAL_INT(0, p.y);
}

void test_to_screen_north_east() {
    Point p{};
    TEST_ASSERT_TRUE(to_screen(10.0f, 0, 10.0f, 100, p));
    TEST_ASSERT_EQUAL_INT(0, p.x);
    TEST_ASSERT_EQUAL_INT(-100, p.y);
    TEST_ASSERT_TRUE(to_screen(5.0f, 90, 10.0f, 100, p));
    TEST_ASSERT_EQUAL_INT(50, p.x);
    TEST_ASSERT_EQUAL_INT(0, p.y);
    TEST_ASSERT_TRUE(to_screen(5.0f, 180, 10.0f, 100, p));
    TEST_ASSERT_EQUAL_INT(0, p.x);
    TEST_ASSERT_EQUAL_INT(50, p.y);
}

void test_to_screen_outside() {
    Point p{};
    TEST_ASSERT_FALSE(to_screen(11.0f, 0, 10.0f, 100, p));
}

void test_to_screen_bad_bearing() {
    Point a{}, b{};
    TEST_ASSERT_TRUE(to_screen(5.0f, 360, 10.0f, 100, a));
    TEST_ASSERT_TRUE(to_screen(5.0f, 0, 10.0f, 100, b));
    TEST_ASSERT_EQUAL_INT(b.x, a.x);
    TEST_ASSERT_EQUAL_INT(b.y, a.y);
    TEST_ASSERT_TRUE(to_screen(5.0f, -90, 10.0f, 100, a));
    TEST_ASSERT_TRUE(to_screen(5.0f, 270, 10.0f, 100, b));
    TEST_ASSERT_EQUAL_INT(b.x, a.x);
    TEST_ASSERT_EQUAL_INT(b.y, a.y);
}

void test_nearest_edge() {
    const Point in[] = {{24, 0}};
    TEST_ASSERT_EQUAL_INT(0, nearest(in, 1, 0, 0, REACH_PX));
    const Point out[] = {{25, 0}};
    TEST_ASSERT_EQUAL_INT(-1, nearest(out, 1, 0, 0, REACH_PX));
    TEST_ASSERT_EQUAL_INT(-1, nearest(nullptr, 0, 0, 0, REACH_PX));
}

void test_nearest_tie() {
    const Point pts[] = {{-10, 0}, {10, 0}};
    TEST_ASSERT_EQUAL_INT(0, nearest(pts, 2, 0, 0, REACH_PX));
}

void test_nearest_picks_closest() {
    const Point pts[] = {{20, 0}, {5, 5}, {-3, 0}};
    TEST_ASSERT_EQUAL_INT(2, nearest(pts, 3, 0, 0, REACH_PX));
}

void test_stale_wrap() {
    TEST_ASSERT_FALSE(stale(5u, 0xFFFFFF00u));
    TEST_ASSERT_TRUE(stale(STALE_MS, 0u));
    TEST_ASSERT_FALSE(stale(STALE_MS - 1u, 0u));
}

void test_order_by_distance() {
    const float d[] = {9.0f, 2.0f, 5.0f};
    uint8_t out[3] = {};
    TEST_ASSERT_EQUAL_UINT(3, order_by_distance(d, 3, out, 3));
    TEST_ASSERT_EQUAL_UINT8(1, out[0]);
    TEST_ASSERT_EQUAL_UINT8(2, out[1]);
    TEST_ASSERT_EQUAL_UINT8(0, out[2]);
    uint8_t two[2] = {};
    TEST_ASSERT_EQUAL_UINT(2, order_by_distance(d, 3, two, 2));
    TEST_ASSERT_EQUAL_UINT8(1, two[0]);
    TEST_ASSERT_EQUAL_UINT8(2, two[1]);
}

void test_fake_inside_range() {
    for (size_t i = 0; i < 30; i++) {
        float d1, d2;
        int b1, b2;
        fake_position(i, 25.0f, d1, b1);
        fake_position(i, 25.0f, d2, b2);
        TEST_ASSERT_TRUE(d1 > 0.0f && d1 <= 25.0f);
        TEST_ASSERT_TRUE(b1 >= 0 && b1 < 360);
        TEST_ASSERT_EQUAL_FLOAT(d1, d2);
        TEST_ASSERT_EQUAL_INT(b1, b2);
    }
}

void test_short_age() {
    char b[8];
    short_age(b, sizeof(b), 0);
    TEST_ASSERT_EQUAL_STRING("now", b);
    short_age(b, sizeof(b), 59);
    TEST_ASSERT_EQUAL_STRING("now", b);
    short_age(b, sizeof(b), 60);
    TEST_ASSERT_EQUAL_STRING("1m", b);
    short_age(b, sizeof(b), 3599);
    TEST_ASSERT_EQUAL_STRING("59m", b);
    short_age(b, sizeof(b), 7200);
    TEST_ASSERT_EQUAL_STRING("2h", b);
    short_age(b, sizeof(b), 0xFFFFFFFFu);  // never longer than its buffer
    TEST_ASSERT_TRUE(strlen(b) < sizeof(b));
}

void test_printable_keeps_text_and_utf8() {
    char a[] =
        "Mobile\tQRV\x01 145.500 Qu\xC3\xA9"
        "bec\x7F";
    printable(a);
    TEST_ASSERT_EQUAL_STRING(
        "Mobile QRV  145.500 Qu\xC3\xA9"
        "bec ",
        a);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_auto_range_empty);
    RUN_TEST(test_auto_range_picks_smallest_holding);
    RUN_TEST(test_step_range_clamps);
    RUN_TEST(test_to_screen_centre);
    RUN_TEST(test_to_screen_north_east);
    RUN_TEST(test_to_screen_outside);
    RUN_TEST(test_to_screen_bad_bearing);
    RUN_TEST(test_nearest_edge);
    RUN_TEST(test_nearest_tie);
    RUN_TEST(test_nearest_picks_closest);
    RUN_TEST(test_stale_wrap);
    RUN_TEST(test_order_by_distance);
    RUN_TEST(test_fake_inside_range);
    RUN_TEST(test_short_age);
    RUN_TEST(test_printable_keeps_text_and_utf8);
    return UNITY_END();
}
