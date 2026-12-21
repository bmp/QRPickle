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
    i.has_bme280 = true;
    return i;
}

// The cell with this key (the order changes with the edition's optional parts); fails the test when absent.
static const Cell& find(const Cell* c, size_t n, const char* key) {
    for (size_t k = 0; k < n; k++)
        if (!strcmp(c[k].key, key)) return c[k];
    TEST_FAIL_MESSAGE(key);
    return c[0];
}
static bool listed(const Cell* c, size_t n, const char* key) {
    for (size_t k = 0; k < n; k++)
        if (!strcmp(c[k].key, key)) return true;
    return false;
}

static void test_inventory_cells_all_found() {
    Cell c[CELLS];
    const size_t n = cells(owners_cyd(), c);
    TEST_ASSERT_EQUAL(11, n);  // 7 CYD, the sensor (the only optional part in owners_cyd's edition), 3 setup
    const char* order[] = {"BOARD", "SCREEN", "PANEL", "TOUCH", "LIGHT", "FILES", "HEAP", "SENSOR", "STATION", "WIFI"};
    for (size_t k = 0; k < 10; k++) TEST_ASSERT_EQUAL_STRING(order[k], c[k].key);
    TEST_ASSERT_EQUAL_STRING("2432S028R-2USB", find(c, n, "BOARD").value);
    TEST_ASSERT_EQUAL_STRING("XPT2046", find(c, n, "TOUCH").value);
    TEST_ASSERT_EQUAL_STRING("8181B3 (auto)", find(c, n, "SCREEN").value);
    TEST_ASSERT_EQUAL_STRING("BME280 76", find(c, n, "SENSOR").value);
    TEST_ASSERT_EQUAL_STRING("GPIO34", find(c, n, "LIGHT").value);
    TEST_ASSERT_EQUAL_STRING("212/448 KB", find(c, n, "FILES").value);
    TEST_ASSERT_EQUAL_STRING("82 KB", find(c, n, "HEAP").value);
    TEST_ASSERT_EQUAL_STRING("ILI9341", find(c, n, "PANEL").value);  // v0.3.5: the controller it drives
    TEST_ASSERT_EQUAL_STRING("Open-Meteo", find(c, n, "WEATHER").value);  // v0.3.5: no key needed
    TEST_ASSERT_TRUE(find(c, n, "BOARD").group == Group::Cyd);
    TEST_ASSERT_TRUE(find(c, n, "SENSOR").group == Group::Optional);
    TEST_ASSERT_TRUE(find(c, n, "WIFI").group == Group::Setup);
    for (size_t k = 0; k < n; k++) {
        TEST_ASSERT_FALSE_MESSAGE(c[k].missing, c[k].key);
        TEST_ASSERT_FALSE_MESSAGE(c[k].muted, c[k].key);
        TEST_ASSERT_TRUE_MESSAGE(strlen(c[k].value) <= 14, c[k].key);  // the boxes' width
    }
}

// Splash E2 (owner 2026-12-14): the optional parts the edition has, found, missing (amber) or absent (muted).
static void test_inventory_optional_parts() {
    Info i = owners_cyd();
    i.has_battery = i.has_rtc = i.has_gps = i.has_sd = true;
    i.ina219_addr = 0x40;
    i.battery_read = true;
    i.battery_v = 3.918f;
    i.ds3231_addr = 0x68;
    i.gps_state = 4;  // Fix
    i.gps_sats = 8;
    i.sd_slot = i.sd_present = true;
    i.sd_total_mb = 15200;
    Cell c[CELLS];
    size_t n = cells(i, c);
    TEST_ASSERT_EQUAL(15, n);
    const char* opt[] = {"SENSOR", "BATTERY", "CLOCK", "GPS", "SD"};
    for (size_t k = 0; k < 5; k++) {
        TEST_ASSERT_EQUAL_STRING(opt[k], c[7 + k].key);
        TEST_ASSERT_TRUE(c[7 + k].group == Group::Optional);
    }
    TEST_ASSERT_EQUAL_STRING("3.92 V", find(c, n, "BATTERY").value);
    TEST_ASSERT_EQUAL_STRING("DS3231 68", find(c, n, "CLOCK").value);
    TEST_ASSERT_EQUAL_STRING("fix 8 sats", find(c, n, "GPS").value);
    TEST_ASSERT_EQUAL_STRING("15.2 GB", find(c, n, "SD").value);

    i.battery_read = false;  // found, the first reading not taken yet
    i.ds3231_addr = 0;
    i.gps_state = 2;  // NoData
    i.sd_present = false;
    n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("INA219 40", find(c, n, "BATTERY").value);
    TEST_ASSERT_FALSE(find(c, n, "BATTERY").missing);
    i.battery_open = true;  // answers, but nothing on its terminal
    n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("not connected", find(c, n, "BATTERY").value);
    i.battery_open = false;
    TEST_ASSERT_EQUAL_STRING("not fitted", find(c, n, "CLOCK").value);
    TEST_ASSERT_TRUE(find(c, n, "CLOCK").missing);
    TEST_ASSERT_EQUAL_STRING("no data", find(c, n, "GPS").value);
    TEST_ASSERT_TRUE(find(c, n, "GPS").missing);
    TEST_ASSERT_EQUAL_STRING("no card", find(c, n, "SD").value);
    TEST_ASSERT_TRUE(find(c, n, "SD").muted);  // optional: muted, not amber
    TEST_ASSERT_FALSE(find(c, n, "SD").missing);

    i.ina219_addr = 0;
    i.gps_state = 1;  // Listening (the first seconds)
    i.sd_slot = false;
    n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("not fitted", find(c, n, "BATTERY").value);
    TEST_ASSERT_TRUE(find(c, n, "BATTERY").missing);
    TEST_ASSERT_EQUAL_STRING("listening", find(c, n, "GPS").value);
    TEST_ASSERT_TRUE(find(c, n, "GPS").muted);
    TEST_ASSERT_EQUAL_STRING("no slot", find(c, n, "SD").value);
    i.gps_state = 3;  // Searching
    i.gps_sats = 3;
    n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("searching 3", find(c, n, "GPS").value);

    i.has_battery = i.has_rtc = i.has_gps = i.has_sd = i.has_bme280 = false;  // an edition without them
    n = cells(i, c);
    TEST_ASSERT_EQUAL(10, n);
    for (const char* k : opt) TEST_ASSERT_FALSE_MESSAGE(listed(c, n, k), k);
    TEST_ASSERT_TRUE(listed(c, n, "LIGHT"));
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
    const size_t n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("009341 (auto)", find(c, n, "SCREEN").value);
    TEST_ASSERT_EQUAL_STRING("ILI9341", find(c, n, "PANEL").value);  // answered: no "?"
}

static void test_inventory_weather_cell() {
    Info i = owners_cyd();
    Cell c[CELLS];
    i.weather_openweather = true;
    size_t n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("OpenWeather", find(c, n, "WEATHER").value);
    TEST_ASSERT_FALSE(find(c, n, "WEATHER").missing);
    i.weather_key_set = false;
    n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("no key", find(c, n, "WEATHER").value);  // the weather falls back (owner 2026-12-08)
    TEST_ASSERT_TRUE(find(c, n, "WEATHER").missing);  // amber: the key the owner chose is missing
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
    size_t n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("none", find(c, n, "TOUCH").value);
    TEST_ASSERT_TRUE(find(c, n, "TOUCH").missing);
    TEST_ASSERT_EQUAL_STRING("no answer", find(c, n, "SCREEN").value);
    TEST_ASSERT_FALSE(find(c, n, "SCREEN").missing);
    TEST_ASSERT_EQUAL_STRING("not found", find(c, n, "SENSOR").value);
    TEST_ASSERT_TRUE(find(c, n, "SENSOR").missing);
    TEST_ASSERT_TRUE(find(c, n, "LIGHT").missing);
    TEST_ASSERT_EQUAL_STRING("not mounted", find(c, n, "FILES").value);
    TEST_ASSERT_TRUE(find(c, n, "FILES").missing);
    TEST_ASSERT_TRUE(find(c, n, "STATION").missing);  // station not set
    TEST_ASSERT_FALSE(find(c, n, "WEATHER").missing);  // Open-Meteo: no key needed
    // The screen didn't answer (#30, #31): the panel is only what the chosen board assumes, in amber with "?".
    TEST_ASSERT_EQUAL_STRING("ILI9341?", find(c, n, "PANEL").value);
    TEST_ASSERT_TRUE(find(c, n, "PANEL").missing);
    i.touch = Touch::Xpt2046;
    i.touch_calibrated = true;
    i.screen_id = 0x858552;
    n = cells(i, c);
    TEST_ASSERT_EQUAL_STRING("XPT2046 cal", find(c, n, "TOUCH").value);
    TEST_ASSERT_EQUAL_STRING("858552", find(c, n, "SCREEN").value);  // chosen by the setting: no "(auto)"
}

// The splash refreshes the optional values by position (splash.cpp refresh_optional): with the same edition, the key
// at each index never depends on the values.
static void test_inventory_cells_order_fixed() {
    Info a = owners_cyd(), b = owners_cyd();
    a.has_battery = a.has_rtc = a.has_gps = a.has_sd = b.has_battery = b.has_rtc = b.has_gps = b.has_sd = true;
    a.ina219_addr = 0x40;
    a.battery_read = true;
    a.ds3231_addr = 0x68;
    a.gps_state = 4;
    a.sd_slot = a.sd_present = true;
    a.sd_total_mb = 32000;
    b.touch = Touch::None;
    b.screen_id = 0;
    b.bme280_addr = 0;
    b.ldr_gpio = -1;
    b.fs_total_kb = 0;
    b.gps_state = 0;
    b.station_set = b.wifi_set = false;
    b.weather_openweather = true;
    b.weather_key_set = false;
    for (uint8_t g = 0; g <= 4; g++) {
        b.gps_state = g;
        Cell ca[CELLS], cb[CELLS];
        const size_t na = cells(a, ca), nb = cells(b, cb);
        TEST_ASSERT_EQUAL(na, nb);
        for (size_t k = 0; k < na; k++) {
            TEST_ASSERT_EQUAL_STRING(ca[k].key, cb[k].key);
            TEST_ASSERT_TRUE(ca[k].group == cb[k].group);
        }
    }
}

void run_inventory_tests() {
    RUN_TEST(test_inventory_cells_order_fixed);
    RUN_TEST(test_inventory_cells_all_found);
    RUN_TEST(test_inventory_optional_parts);
    RUN_TEST(test_inventory_cells_missing_parts);
    RUN_TEST(test_inventory_weather_cell);
    RUN_TEST(test_inventory_screen_answer);
}
