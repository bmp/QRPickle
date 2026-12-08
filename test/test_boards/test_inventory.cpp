// The splash diagnostics cells (src/hw/inventory_text.h); test_board_rules.cpp's main() calls run_inventory_tests().
#include <unity.h>
#include <string.h>
#include "../../src/hw/inventory_text.h"

using namespace hw::inventory;

static Info owners_cyd() {
    Info i{};
    i.board_id = "2432S028R-2USB";
    i.panel = "ILI9341";
    i.board_detected = true;
    i.screen_id = 0x8181B3;
    i.touch = Touch::Xpt2046;
    i.touch_calibrated = false;
    i.bme280_addr = 0x76;
    i.ldr_gpio = 34;
    i.fs_used_kb = 212;
    i.fs_total_kb = 448;
    i.heap_free_kb = 82;
    i.station_set = i.wifi_set = i.weather_key_set = true;
    return i;
}

static void test_inventory_cells_all_found() {
    Cell c[CELLS];
    TEST_ASSERT_EQUAL(11, cells(owners_cyd(), c));
    TEST_ASSERT_EQUAL_STRING("BOARD", c[0].key);
    TEST_ASSERT_EQUAL_STRING("2432S028R-2USB", c[0].value);
    TEST_ASSERT_EQUAL_STRING("XPT2046", c[1].value);
    TEST_ASSERT_EQUAL_STRING("8181B3 (auto)", c[2].value);
    TEST_ASSERT_EQUAL_STRING("BME280 76", c[3].value);
    TEST_ASSERT_EQUAL_STRING("sensor GPIO34", c[4].value);
    TEST_ASSERT_EQUAL_STRING("212/448 KB", c[6].value);
    TEST_ASSERT_EQUAL_STRING("82 KB", c[7].value);
    TEST_ASSERT_EQUAL_STRING("PANEL", c[5].key);
    TEST_ASSERT_EQUAL_STRING("ILI9341", c[5].value);  // v0.3.5: the controller it drives (the board list)
    TEST_ASSERT_EQUAL_STRING("Open-Meteo", c[10].value);  // v0.3.5: no key needed
    for (size_t k = 0; k < 11; k++) TEST_ASSERT_FALSE_MESSAGE(c[k].missing, c[k].key);
}

// The screen's answer is any of the three ID reads (issue #34: 000000-000000-009341 showed "no answer").
static void test_inventory_screen_answer() {
    TEST_ASSERT_EQUAL_HEX32(0x8181B3, screen_answer(0x8181B3, 0xFFFFFF, 0xFFFFFF));  // the developer's board
    TEST_ASSERT_EQUAL_HEX32(0x009341, screen_answer(0x000000, 0x000000, 0x009341));  // #34 (ILI9341, indexed)
    TEST_ASSERT_EQUAL_HEX32(0x007796, screen_answer(0xFFFFFF, 0x007796, 0x000000));  // ST7796 (direct)
    TEST_ASSERT_EQUAL_HEX32(0, screen_answer(0, 0xFFFFFF, 0));  // no answer at all (#30)
    Info i = owners_cyd();
    i.screen_id = screen_answer(0, 0, 0x009341);
    i.board_detected = true;
    Cell c[CELLS];
    cells(i, c);
    TEST_ASSERT_EQUAL_STRING("009341 (auto)", c[2].value);
    TEST_ASSERT_EQUAL_STRING("ILI9341", c[5].value);  // answered: no "?"
}

static void test_inventory_weather_cell() {
    Info i = owners_cyd();
    Cell c[CELLS];
    i.weather_openweather = true;
    cells(i, c);
    TEST_ASSERT_EQUAL_STRING("OpenWeather", c[10].value);
    TEST_ASSERT_FALSE(c[10].missing);
    i.weather_key_set = false;
    cells(i, c);
    TEST_ASSERT_EQUAL_STRING("no key", c[10].value);  // the weather falls back (owner 2026-12-08); fits the splash cell
    TEST_ASSERT_TRUE(c[10].missing);  // amber: the key the owner chose is missing
}

static void test_inventory_cells_missing_parts() {
    Info i = owners_cyd();
    i.touch = Touch::None;
    i.bme280_addr = 0;
    i.ldr_gpio = -1;
    i.fs_total_kb = 0;
    i.station_set = false;
    i.weather_key_set = false;
    i.screen_id = 0;  // the screen didn't answer (#30): information, not a fault
    i.board_detected = false;
    Cell c[CELLS];
    cells(i, c);
    TEST_ASSERT_EQUAL_STRING("none", c[1].value);
    TEST_ASSERT_TRUE(c[1].missing);
    TEST_ASSERT_EQUAL_STRING("no answer", c[2].value);
    TEST_ASSERT_FALSE(c[2].missing);
    TEST_ASSERT_EQUAL_STRING("not found", c[3].value);
    TEST_ASSERT_TRUE(c[3].missing);
    TEST_ASSERT_TRUE(c[4].missing);
    TEST_ASSERT_EQUAL_STRING("not mounted", c[6].value);
    TEST_ASSERT_TRUE(c[6].missing);
    TEST_ASSERT_TRUE(c[8].missing);  // station not set
    TEST_ASSERT_FALSE(c[10].missing);  // no weather key: optional, not amber
    // The screen didn't answer (#30, #31): the panel is only what the chosen board assumes, in amber with "?".
    TEST_ASSERT_EQUAL_STRING("ILI9341?", c[5].value);
    TEST_ASSERT_TRUE(c[5].missing);
    i.touch = Touch::Xpt2046;
    i.touch_calibrated = true;
    i.screen_id = 0x858552;
    cells(i, c);
    TEST_ASSERT_EQUAL_STRING("XPT2046 cal", c[1].value);
    TEST_ASSERT_EQUAL_STRING("858552", c[2].value);  // chosen by the setting: no "(auto)"
}

void run_inventory_tests() {
    RUN_TEST(test_inventory_cells_all_found);
    RUN_TEST(test_inventory_cells_missing_parts);
    RUN_TEST(test_inventory_weather_cell);
    RUN_TEST(test_inventory_screen_answer);
}
