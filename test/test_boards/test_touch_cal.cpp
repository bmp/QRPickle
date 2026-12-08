// Touch calibration maths (src/hw/touch_cal.cpp); test_board_rules.cpp's main() calls run_touch_cal_tests().
#include <unity.h>
#include <cstdlib>
#include <cstring>
#include "../../src/hw/touch_cal.h"
#include "../../src/hw/touch_cal.cpp"  // host-safe; compiled into this test only

namespace tcal_test {
    using namespace hw::tcal;

    // The raw reading a panel point gives under cal (inverse of apply, as a real XPT2046 would).
    inline Point raw_at(const TouchCal& c, int px, int py, int w, int h) {
        int rx = c.x_min + (c.x_max - c.x_min) * px / w;
        int ry = c.y_min + (c.y_max - c.y_min) * py / h;
        if (c.swap) return Point{(int16_t)ry, (int16_t)rx};
        return Point{(int16_t)rx, (int16_t)ry};
    }

    inline void corners(const TouchCal& c, int w, int h, Point raw[4], Point t[4]) {
        targets(0, 0, w, h, t);
        for (int i = 0; i < 4; i++) raw[i] = raw_at(c, t[i].x, t[i].y, w, h);
    }

    inline void assert_near(int expected, int actual, int tol) {
        TEST_ASSERT_TRUE_MESSAGE(std::abs(expected - actual) <= tol, "value outside tolerance");
    }

    inline void assert_cal_near(const TouchCal& e, const TouchCal& a) {
        assert_near(e.x_min, a.x_min, 6);
        assert_near(e.x_max, a.x_max, 6);
        assert_near(e.y_min, a.y_min, 6);
        assert_near(e.y_max, a.y_max, 6);
        TEST_ASSERT_EQUAL(e.swap, a.swap);
    }
}  // namespace tcal_test

static void test_tcal_targets_are_margin_in() {
    using namespace tcal_test;
    Point t[4];
    targets(0, 0, 320, 240, t);
    TEST_ASSERT_EQUAL(20, t[0].x);
    TEST_ASSERT_EQUAL(20, t[0].y);
    TEST_ASSERT_EQUAL(300, t[1].x);
    TEST_ASSERT_EQUAL(20, t[1].y);
    TEST_ASSERT_EQUAL(300, t[2].x);
    TEST_ASSERT_EQUAL(220, t[2].y);
    TEST_ASSERT_EQUAL(20, t[3].x);
    TEST_ASSERT_EQUAL(220, t[3].y);
}

static void test_tcal_solve_recovers_board_values() {
    using namespace tcal_test;
    const TouchCal truth{300, 3800, 200, 3800, false};  // the 2.8" board's list values
    Point raw[4], t[4];
    corners(truth, 320, 240, raw, t);
    TouchCal got{};
    TEST_ASSERT_TRUE(solve(raw, t, 320, 240, &got) == Result::Ok);
    assert_cal_near(truth, got);
}

static void test_tcal_solve_mirrored_axis() {
    using namespace tcal_test;
    const TouchCal truth{3800, 300, 200, 3800, false};  // x runs backwards
    Point raw[4], t[4];
    corners(truth, 320, 240, raw, t);
    TouchCal got{};
    TEST_ASSERT_TRUE(solve(raw, t, 320, 240, &got) == Result::Ok);
    assert_cal_near(truth, got);
}

static void test_tcal_solve_exchanged_axes() {
    using namespace tcal_test;
    const TouchCal truth{250, 3900, 3850, 180, true};  // raw x follows the screen's y, y mirrored
    Point raw[4], t[4];
    corners(truth, 480, 320, raw, t);
    TouchCal got{};
    TEST_ASSERT_TRUE(solve(raw, t, 480, 320, &got) == Result::Ok);
    assert_cal_near(truth, got);
}

// A 480x320 panel shows the 320x240 UI centred (ui_x 80, ui_y 40): the crosses sit inside the UI, and the
// result still covers the whole panel.
static void test_tcal_solve_targets_inside_centred_ui() {
    using namespace tcal_test;
    const TouchCal truth{300, 3800, 200, 3800, false};
    Point t[4], raw[4];
    targets(80, 40, 320, 240, t);
    TEST_ASSERT_EQUAL(100, t[0].x);
    TEST_ASSERT_EQUAL(60, t[0].y);
    TEST_ASSERT_EQUAL(380, t[2].x);
    TEST_ASSERT_EQUAL(260, t[2].y);
    for (int i = 0; i < 4; i++) raw[i] = raw_at(truth, t[i].x, t[i].y, 480, 320);
    TouchCal got{};
    TEST_ASSERT_TRUE(solve(raw, t, 480, 320, &got) == Result::Ok);
    assert_cal_near(truth, got);
}

static void test_tcal_solve_refuses_taps_on_one_spot() {
    using namespace tcal_test;
    Point raw[4] = {{2000, 2000}, {2010, 1995}, {2005, 2003}, {1998, 2001}};
    Point t[4];
    targets(0, 0, 320, 240, t);
    TouchCal got{1, 2, 3, 4, false};
    TEST_ASSERT_TRUE(solve(raw, t, 320, 240, &got) == Result::TooClose);
    TEST_ASSERT_EQUAL(1, got.x_min);  // untouched
}

static void test_tcal_solve_refuses_one_wild_tap() {
    using namespace tcal_test;
    const TouchCal truth{300, 3800, 200, 3800, false};
    Point raw[4], t[4];
    corners(truth, 320, 240, raw, t);
    raw[3].x = 2500;  // bottom-left tapped near the middle
    TouchCal got{};
    TEST_ASSERT_TRUE(solve(raw, t, 320, 240, &got) == Result::Inconsistent);
}

static void test_tcal_apply_hits_the_targets() {
    using namespace tcal_test;
    const TouchCal c{250, 3900, 3850, 180, true};
    Point t[4], raw[4];
    corners(c, 480, 320, raw, t);
    for (int i = 0; i < 4; i++) {
        int px, py;
        apply(c, raw[i].x, raw[i].y, 480, 320, &px, &py);
        assert_near(t[i].x, px, 2);
        assert_near(t[i].y, py, 2);
    }
}

static void test_tcal_raw_for_inverts_apply() {
    using namespace tcal_test;
    const TouchCal cals[] = {{300, 3800, 200, 3800, false}, {250, 3900, 3850, 180, true}};
    for (const TouchCal& c : cals) {
        const Point r = raw_for(c, 160, 120, 320, 240);
        int px, py;
        apply(c, r.x, r.y, 320, 240, &px, &py);
        assert_near(160, px, 1);
        assert_near(120, py, 1);
    }
}

static void test_tcal_text_round_trip() {
    using namespace tcal_test;
    const TouchCal c{3800, 300, 200, 3790, true};
    char buf[48];
    TEST_ASSERT_TRUE(format("2432S028R-2USB", c, buf, sizeof(buf)) > 0);
    TEST_ASSERT_EQUAL_STRING("2432S028R-2USB 3800 300 200 3790 1", buf);
    TouchCal got{};
    TEST_ASSERT_TRUE(parse(buf, "2432S028R-2USB", &got));
    TEST_ASSERT_EQUAL(3800, got.x_min);
    TEST_ASSERT_EQUAL(300, got.x_max);
    TEST_ASSERT_EQUAL(200, got.y_min);
    TEST_ASSERT_EQUAL(3790, got.y_max);
    TEST_ASSERT_TRUE(got.swap);
}

static void test_tcal_parse_refuses_other_board_and_junk() {
    using namespace tcal_test;
    TouchCal got{};
    TEST_ASSERT_FALSE(parse("2432S028R 300 3800 200 3800 0", "2432S028R-2USB", &got));  // prefix only
    TEST_ASSERT_FALSE(parse("", "2432S028R", &got));
    TEST_ASSERT_FALSE(parse("2432S028R 300 3800 200", "2432S028R", &got));
    TEST_ASSERT_FALSE(parse("2432S028R 300 300 200 3800 0", "2432S028R", &got));  // zero span
    TEST_ASSERT_FALSE(parse("2432S028R 300 3800 200 3800 2", "2432S028R", &got));
    TEST_ASSERT_FALSE(parse("2432S028R 300 3800 200 3800 0 9", "2432S028R", &got));
    TEST_ASSERT_TRUE(parse("2432S028R 300 3800 200 3800 0", "2432S028R", &got));
}

static void test_tcal_report_code() {
    using namespace tcal_test;
    char buf[32];
    TEST_ASSERT_TRUE(report_code(nullptr, buf, sizeof(buf)) > 0);
    TEST_ASSERT_EQUAL_STRING("board", buf);
    const TouchCal c{3800, 300, 200, 3790, true};
    TEST_ASSERT_TRUE(report_code(&c, buf, sizeof(buf)) > 0);
    TEST_ASSERT_EQUAL_STRING("3800.300.200.3790.1", buf);
}

void run_touch_cal_tests() {
    RUN_TEST(test_tcal_targets_are_margin_in);
    RUN_TEST(test_tcal_solve_recovers_board_values);
    RUN_TEST(test_tcal_solve_mirrored_axis);
    RUN_TEST(test_tcal_solve_exchanged_axes);
    RUN_TEST(test_tcal_solve_targets_inside_centred_ui);
    RUN_TEST(test_tcal_solve_refuses_taps_on_one_spot);
    RUN_TEST(test_tcal_solve_refuses_one_wild_tap);
    RUN_TEST(test_tcal_apply_hits_the_targets);
    RUN_TEST(test_tcal_raw_for_inverts_apply);
    RUN_TEST(test_tcal_text_round_trip);
    RUN_TEST(test_tcal_parse_refuses_other_board_and_junk);
    RUN_TEST(test_tcal_report_code);
}
