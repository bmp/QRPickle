// GT911 touch mapping (src/hw/gt911_map.h); test_board_rules.cpp's main() calls run_gt911_map_tests().
#include <unity.h>
#include "../../src/hw/gt911_map.h"

// The 3.2" capacitive board (2432S032C): native portrait 240 x 320, listed landscape 320 x 240 with swap_xy and
// mirror_x. With the chip at its native resolution and no saved orientation: the mapping before v0.3.5.
static void test_gt911_map_native() {
    int x, y;
    hw::gt911map::map(0, 0, 240, 320, true, true, false, 0, 320, 240, &x, &y);
    TEST_ASSERT_EQUAL_INT(319, x);
    TEST_ASSERT_EQUAL_INT(0, y);
    hw::gt911map::map(239, 319, 240, 320, true, true, false, 0, 320, 240, &x, &y);
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(239, y);
}

// A chip configured for another range (issue #30: "wrongly mapped") is scaled to the panel first.
static void test_gt911_map_scales_the_chip_range() {
    int x, y;
    hw::gt911map::map(479, 639, 480, 640, true, true, false, 0, 320, 240, &x, &y);  // its far corner
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(239, y);
    hw::gt911map::map(240, 320, 480, 640, true, false, false, 0, 320, 240, &x, &y);  // its middle
    TEST_ASSERT_EQUAL_INT(160, x);
    TEST_ASSERT_EQUAL_INT(120, y);
    hw::gt911map::map(100, 50, 0, 0, true, false, false, 0, 320, 240, &x, &y);  // range unknown: as reported
    TEST_ASSERT_EQUAL_INT(50, x);
    TEST_ASSERT_EQUAL_INT(100, y);
    hw::gt911map::map(9999, -5, 240, 320, true, false, false, 0, 320, 240, &x, &y);  // out of range: clamped
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(239, y);
}

// The orientation saved on the Check your board page flips touch with the picture.
static void test_gt911_map_follows_the_saved_orientation() {
    int x, y;
    hw::gt911map::map(0, 0, 240, 320, true, true, false, 1, 320, 240, &x, &y);  // left-right undone
    TEST_ASSERT_EQUAL_INT(0, x);
    TEST_ASSERT_EQUAL_INT(0, y);
    hw::gt911map::map(0, 0, 240, 320, true, true, false, 2, 320, 240, &x, &y);  // up-down
    TEST_ASSERT_EQUAL_INT(319, x);
    TEST_ASSERT_EQUAL_INT(239, y);
}

void run_gt911_map_tests() {
    RUN_TEST(test_gt911_map_native);
    RUN_TEST(test_gt911_map_scales_the_chip_range);
    RUN_TEST(test_gt911_map_follows_the_saved_orientation);
}
