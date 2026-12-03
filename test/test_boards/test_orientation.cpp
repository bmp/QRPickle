// Screen orientation check (src/hw/orientation.h); test_board_rules.cpp's main() calls run_orientation_tests().
#include <unity.h>
#include "../../src/hw/orientation.h"

static void test_orient_madctl_flips_the_mirror_bits() {
    // swap on, no mirror, RGB -> 0x20
    TEST_ASSERT_EQUAL_HEX8(0x20, hw::orient::madctl(false, false, true, false, 0));
    TEST_ASSERT_EQUAL_HEX8(0x60, hw::orient::madctl(false, false, true, false, 1));  // left-right
    TEST_ASSERT_EQUAL_HEX8(0xA0, hw::orient::madctl(false, false, true, false, 2));  // up-down
    TEST_ASSERT_EQUAL_HEX8(0xE0, hw::orient::madctl(false, false, true, false, 3));  // both
    // a board listed as mirrored (E32R28T: mirror_x, BGR): 1 undoes the mirror
    TEST_ASSERT_EQUAL_HEX8(0x68, hw::orient::madctl(true, false, true, true, 0));
    TEST_ASSERT_EQUAL_HEX8(0x28, hw::orient::madctl(true, false, true, true, 1));
}

static void test_orient_saved_per_board() {
    char t[32];
    TEST_ASSERT_TRUE(hw::orient::format("E32R28T", 1, t, sizeof(t)));
    TEST_ASSERT_EQUAL_STRING("E32R28T 1", t);
    TEST_ASSERT_EQUAL_UINT8(1, hw::orient::parse(t, "E32R28T"));
    TEST_ASSERT_EQUAL_UINT8(0, hw::orient::parse(t, "2432S028R"));  // another board's choice: as listed
    TEST_ASSERT_EQUAL_UINT8(0, hw::orient::parse("E32R28T 9", "E32R28T"));
    TEST_ASSERT_EQUAL_UINT8(0, hw::orient::parse("E32R28T 12", "E32R28T"));
    TEST_ASSERT_EQUAL_UINT8(0, hw::orient::parse("", "E32R28T"));
    TEST_ASSERT_EQUAL_UINT8(0, hw::orient::parse("E32R28T1", "E32R28T"));
    TEST_ASSERT_FALSE(hw::orient::format("E32R28T", 4, t, sizeof(t)));
    TEST_ASSERT_FALSE(hw::orient::format("", 1, t, sizeof(t)));
    char tiny[4];
    TEST_ASSERT_FALSE(hw::orient::format("E32R28T", 1, tiny, sizeof(tiny)));
}

// Colours (v0.3.4 board check): 0 as listed, 1 red/blue swapped (the BGR bit), 2 inverted, 3 both.
static void test_colour_fix_flips_bgr_and_inversion() {
    TEST_ASSERT_EQUAL_HEX8(0x20, hw::orient::madctl(false, false, true, false, 0, 0));
    TEST_ASSERT_EQUAL_HEX8(0x28, hw::orient::madctl(false, false, true, false, 0, 1));  // BGR on
    TEST_ASSERT_EQUAL_HEX8(0x20, hw::orient::madctl(false, false, true, true, 0, 1));  // listed BGR: off
    TEST_ASSERT_EQUAL_HEX8(0xE8, hw::orient::madctl(false, false, true, false, 3, 3));  // with an orientation
    TEST_ASSERT_FALSE(hw::orient::inverted(false, 0));
    TEST_ASSERT_TRUE(hw::orient::inverted(false, 2));
    TEST_ASSERT_FALSE(hw::orient::inverted(true, 2));  // a board listed as inverted: back to normal
    TEST_ASSERT_TRUE(hw::orient::inverted(true, 1));  // colour 1 leaves the inversion alone
}

void run_orientation_tests() {
    RUN_TEST(test_colour_fix_flips_bgr_and_inversion);
    RUN_TEST(test_orient_madctl_flips_the_mirror_bits);
    RUN_TEST(test_orient_saved_per_board);
}
