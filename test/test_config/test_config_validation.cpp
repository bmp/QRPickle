#include <unity.h>
#include <cmath>
#include <cstring>
#include "../../src/config/config.h"
#include "../../src/config/config_validation.h"
#include "../../src/config/config_validation.cpp"  // host-safe; compiled into this test only
#include "../../src/config/config_json.h"
#include "../../src/config/config_json.cpp"
#include "../../src/services/profile_cap.h"
#include "../../src/services/fs_priority.h"

using namespace config;

void setUp() {}
void tearDown() {}

static Config base() {
    Config c{};
    strcpy(c.callsign, "VU3GLJ"); strcpy(c.grid, "MK82tw");
    c.brightness = 100; c.theme_id = 1; c.tz_offset_hh = 11; c.screen_timeout_min = 5;
    c.lat = 12.9f; c.lon = 77.6f; c.dx_port_primary = 7300; c.dx_port_secondary = 7373;
    c.aprs_ssid = 7; strcpy(c.admin_password, "abcd2345");
    strcpy(c.board, "auto");
    return c;
}

void test_valid_config_is_normalised_not_reverted() {
    Config prev = base(), c = base();
    strcpy(c.callsign, "vu2abc"); strcpy(c.grid, "mk82");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("VU2ABC", c.callsign);
    TEST_ASSERT_EQUAL_STRING("MK82", c.grid);
}

void test_invalid_fields_revert_or_clamp() {
    Config prev = base(), c = base();
    strcpy(c.callsign, "<b>x");  c.brightness = 0; c.theme_id = 200; c.tz_offset_hh = -100;
    c.screen_timeout_min = 250;
    c.power_level = 9;
    c.aprs_ssid = 40;
    c.lat = NAN;
    c.lon = 500.0f;
    c.dx_port_primary = 0; strcpy(c.admin_password, "short");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("VU3GLJ", c.callsign);
    TEST_ASSERT_EQUAL_UINT8(10, c.brightness);
    TEST_ASSERT_EQUAL_UINT8(THEME_ID_MAX, c.theme_id);  // 6 = E-Ink Monochrome Dark (all 7 themes valid)
    TEST_ASSERT_EQUAL_INT8(-24, c.tz_offset_hh);
    TEST_ASSERT_EQUAL_UINT8(60, c.screen_timeout_min);
    TEST_ASSERT_EQUAL_UINT8(0, c.power_level);
    TEST_ASSERT_EQUAL_INT8(7, c.aprs_ssid);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.9f, c.lat);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 77.6f, c.lon);
    TEST_ASSERT_EQUAL_UINT16(7300, c.dx_port_primary);
    TEST_ASSERT_EQUAL_STRING("abcd2345", c.admin_password);
}

void test_admin_password_rules() {
    Config prev = base(), c = base();
    strcpy(c.admin_password, "has space1");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("abcd2345", c.admin_password);
    strcpy(c.admin_password, "N3w!Pass#2");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("N3w!Pass#2", c.admin_password);
}

void test_unterminated_strings_are_terminated() {
    Config prev = base(), c = base();
    memset(c.wifi_ssid, 'A', sizeof(c.wifi_ssid));
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_UINT32(sizeof(c.wifi_ssid) - 1, strlen(c.wifi_ssid));
}

void test_profile_names() {
    TEST_ASSERT_TRUE(is_valid_profile_name("Field_Day-2"));
    TEST_ASSERT_FALSE(is_valid_profile_name(""));
    TEST_ASSERT_FALSE(is_valid_profile_name("../www/app"));
    TEST_ASSERT_FALSE(is_valid_profile_name("<img src=x>"));
    TEST_ASSERT_FALSE(is_valid_profile_name("a b"));
    TEST_ASSERT_FALSE(is_valid_profile_name("abcdefghijklmnopqrstuvwxy"));  // 25 chars
}

static Config full() {
    Config c = base();
    strcpy(c.wifi_ssid, "home"); strcpy(c.wifi_password, "wifipass1"); strcpy(c.openweather_api_key, "k123");
    strcpy(c.aprs_passcode, "12345"); strcpy(c.hamalert_password, "hpw"); strcpy(c.aprs_icon, "/-");
    strcpy(c.dx_url_primary, "dx.example"); c.tz_offset_hh = -11;
    for (int i = 0; i < 5; i++) snprintf(c.aprs_macros[i], sizeof(c.aprs_macros[i]), "macro %d", i);
    c.forecast_slots = 0x81; c.auto_brightness = true;
    return c;
}

void test_json_round_trip_with_secrets() {
    Config src = full(), dst{};
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Include);
    TEST_ASSERT_TRUE(doc["admin_pw"].isNull());           // never in JSON
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -5.5f, doc["offset"].as<float>());
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("wifipass1", dst.wifi_password);
    TEST_ASSERT_EQUAL_STRING("hpw", dst.hamalert_password);
    TEST_ASSERT_EQUAL_STRING("/-", dst.aprs_icon);
    TEST_ASSERT_EQUAL_STRING("macro 4", dst.aprs_macros[4]);
    TEST_ASSERT_EQUAL_STRING("dx.example", dst.dx_url_primary);
    TEST_ASSERT_EQUAL_INT8(-11, dst.tz_offset_hh);
    TEST_ASSERT_EQUAL_UINT8(0x81, dst.forecast_slots);
    TEST_ASSERT_TRUE(dst.auto_brightness);
    TEST_ASSERT_EQUAL_STRING("", dst.admin_password);
    TEST_ASSERT_EQUAL_UINT8(POSITION_GRID, dst.position_source);
}

// The low-battery step-up switch travels in /api/config and profiles; an old profile without it leaves it as is.
void test_power_stepup_json() {
    Config c = full();
    c.power_stepup = false;
    JsonDocument doc;
    to_json(c, doc.to<JsonObject>(), Secrets::Include);
    TEST_ASSERT_FALSE(doc["power_stepup"].as<bool>());
    Config d = full();
    d.power_stepup = true;
    from_json(d, doc.as<JsonObjectConst>());
    TEST_ASSERT_FALSE(d.power_stepup);
    JsonDocument old;
    old["callsign"] = "VU3GLJ";
    from_json(d, old.as<JsonObjectConst>());
    TEST_ASSERT_FALSE(d.power_stepup);
}

void test_position_source_json_compatibility() {
    Config c = full();
    JsonDocument doc;
    doc["position_source"] = POSITION_GPS;
    doc["gps_fallback"] = GPS_FALLBACK_LAST;
    doc["gps_ignored"] = true;
    doc["latlon_set"] = true;
    from_json(c, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_UINT8(POSITION_GPS, c.position_source);
    TEST_ASSERT_EQUAL_UINT8(GPS_FALLBACK_LAST, c.gps_fallback);
    TEST_ASSERT_TRUE(c.gps_ignored);
    TEST_ASSERT_TRUE(c.latlon_set);  // GPS mode retains the configured fallback

    JsonDocument legacy;
    legacy["latlon_set"] = false;
    from_json(c, legacy.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_UINT8(POSITION_GRID, c.position_source);
    TEST_ASSERT_FALSE(c.latlon_set);
    legacy["latlon_set"] = true;
    from_json(c, legacy.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_UINT8(POSITION_LATLON, c.position_source);
    TEST_ASSERT_TRUE(c.latlon_set);
}

void test_json_masked_secrets_are_kept_on_input() {
    Config src = full();
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_EQUAL_STRING("", doc["password"].as<const char*>());
    TEST_ASSERT_TRUE(doc["password_set"].as<bool>());
    doc["callsign"] = "VU2XYZ";
    Config dst = full();
    strcpy(dst.wifi_password, "other-pw");
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("other-pw", dst.wifi_password);  // "" keeps the existing secret
    TEST_ASSERT_EQUAL_STRING("VU2XYZ", dst.callsign);
}

void test_json_missing_wrong_type_and_range() {
    Config c = full();
    JsonDocument doc;
    doc["callsign"] = 5;          // wrong type: kept
    doc["brightness"] = 999;      // clamped to the field
    doc["dx_port_p"] = -4;
    doc["aprs_macros"][0] = "only first";
    from_json(c, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("VU3GLJ", c.callsign);
    TEST_ASSERT_EQUAL_UINT8(255, c.brightness);
    TEST_ASSERT_EQUAL_UINT16(0, c.dx_port_primary);   // sanitize() then restores the previous port
    TEST_ASSERT_EQUAL_STRING("only first", c.aprs_macros[0]);
    TEST_ASSERT_EQUAL_STRING("macro 1", c.aprs_macros[1]);
    TEST_ASSERT_EQUAL_STRING("home", c.wifi_ssid);    // missing: kept
}

void test_clear_secrets() {
    Config c = full();
    clear_secrets(c);
    TEST_ASSERT_EQUAL_STRING("", c.wifi_password);
    TEST_ASSERT_EQUAL_STRING("", c.openweather_api_key);
    TEST_ASSERT_EQUAL_STRING("", c.aprs_passcode);
    TEST_ASSERT_EQUAL_STRING("", c.hamalert_password);
    TEST_ASSERT_EQUAL_STRING("abcd2345", c.admin_password);
    TEST_ASSERT_EQUAL_STRING("home", c.wifi_ssid);
}

void test_solar_url() {
    TEST_ASSERT_TRUE(is_valid_solar_url(""));  // hamqsl.com
    TEST_ASSERT_TRUE(is_valid_solar_url("https://www.hamqsl.com/solarxml.php"));
    TEST_ASSERT_TRUE(is_valid_solar_url("http://192.168.0.10:8080/solar.xml"));
    TEST_ASSERT_FALSE(is_valid_solar_url("ftp://example.com/solar.xml"));
    TEST_ASSERT_FALSE(is_valid_solar_url("www.hamqsl.com/solarxml.php"));
    TEST_ASSERT_FALSE(is_valid_solar_url("https://"));
    TEST_ASSERT_FALSE(is_valid_solar_url("https:///path"));
    TEST_ASSERT_FALSE(is_valid_solar_url("https://a b.com/x"));
    TEST_ASSERT_FALSE(is_valid_solar_url("https://x.com/<script>"));

    Config prev = base(), c = base();
    strcpy(prev.solar_url, "https://ok.example/s.xml");
    strcpy(c.solar_url, "javascript:alert(1)");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("https://ok.example/s.xml", c.solar_url);  // invalid -> previous

    Config src = base(), dst{};
    strcpy(src.solar_url, "https://ok.example/s.xml");
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Include);
    TEST_ASSERT_EQUAL_STRING("https://ok.example/s.xml", doc["solar_url"].as<const char*>());
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("https://ok.example/s.xml", dst.solar_url);
}

void test_location_marker_and_band_groups() {
    Config prev = base(), c = base();
    prev.band_groups = 0x0E;
    c.band_groups = 0xE0;  // no valid bit -> previous choice
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_HEX8(0x0E, c.band_groups);
    c.band_groups = 0xFF;  // extra bits dropped
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_HEX8(BAND_GROUPS_ALL, c.band_groups);
    prev.band_groups = 0;
    c.band_groups = 0;  // nothing anywhere -> all
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_HEX8(BAND_GROUPS_ALL, c.band_groups);

    Config src = base(), dst{};
    src.latlon_set = true;
    src.position_source = POSITION_LATLON;
    src.band_groups = 0x06;
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Include);
    TEST_ASSERT_TRUE(doc["latlon_set"].as<bool>());
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_TRUE(dst.latlon_set);
    TEST_ASSERT_EQUAL_HEX8(0x06, dst.band_groups);
}

void test_screen_cycling_settings() {
    Config prev = base(), c = base();
    prev.cycle_screens = 0x15;
    c.cycle_screens = 0;  // nothing chosen -> the previous choice
    c.cycle_seconds = 3;  // below the minimum
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_HEX32(0x15, c.cycle_screens);
    TEST_ASSERT_EQUAL_UINT16(CYCLE_SECONDS_MIN, c.cycle_seconds);
    c.cycle_screens = 0xFFFFFFFF;
    c.cycle_seconds = 5000;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_HEX32(cycle_list::ALL_BITS, c.cycle_screens);
    TEST_ASSERT_EQUAL_UINT16(CYCLE_SECONDS_MAX, c.cycle_seconds);

    Config src = base(), dst{};
    src.cycle_enabled = true;
    src.cycle_screens = 0x31;
    src.cycle_seconds = 45;
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Include);
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_TRUE(dst.cycle_enabled);
    TEST_ASSERT_EQUAL_HEX32(0x31, dst.cycle_screens);
    TEST_ASSERT_EQUAL_UINT16(45, dst.cycle_seconds);
}

void test_satellite_settings() {
    Config prev = base(), c = base();
    prev.sat_categories = 0x05;
    c.sat_categories = 0xE0;  // nothing valid -> previous
    c.sat_min_el = 90;
    c.pass_alert_min = 0;
    strcpy(c.space_url, "file:///etc/passwd");
    strcpy(prev.space_url, "");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_HEX8(0x05, c.sat_categories);
    TEST_ASSERT_EQUAL_UINT8(SAT_MIN_EL_MAX, c.sat_min_el);
    TEST_ASSERT_EQUAL_UINT8(1, c.pass_alert_min);
    TEST_ASSERT_EQUAL_STRING("", c.space_url);  // invalid URL -> previous
    c.pass_alert_min = 200;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_UINT8(PASS_ALERT_MIN_MAX, c.pass_alert_min);

    Config src = base(), dst{};
    strcpy(src.space_url, "http://192.168.0.10:8770/space.json");
    src.sat_categories = 0x06;
    src.sat_min_el = 15;
    src.pass_alert_enabled = true;
    src.pass_alert_min = 45;
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Include);
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("http://192.168.0.10:8770/space.json", dst.space_url);
    TEST_ASSERT_EQUAL_HEX8(0x06, dst.sat_categories);
    TEST_ASSERT_EQUAL_UINT8(15, dst.sat_min_el);
    TEST_ASSERT_TRUE(dst.pass_alert_enabled);
    TEST_ASSERT_EQUAL_UINT8(45, dst.pass_alert_min);
}

// The cycle list is one table (core/cycle_list.h, owner 2026-12-03). The order lists ids; entries it doesn't
// list follow in the table's order, so an order saved before v0.3.3 ("0,1,2,3,4,5,6") gets the new ones.
void test_cycle_order() {
    uint8_t o[cycle_list::COUNT];
    TEST_ASSERT_TRUE(parse_cycle_order("0,1,2,3,4,5,6", o));
    const uint8_t old_order[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(old_order, o, cycle_list::COUNT);
    TEST_ASSERT_TRUE(parse_cycle_order("", o));  // the table's order
    for (size_t i = 0; i < cycle_list::COUNT; i++) TEST_ASSERT_EQUAL_UINT8(cycle_list::ENTRIES[i].id, o[i]);
    TEST_ASSERT_TRUE(parse_cycle_order("14,6,12", o));
    const uint8_t moved[] = {14, 6, 12, 0, 1, 7, 8, 2, 9, 10, 11, 3, 4, 5, 13, 15, 16};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(moved, o, cycle_list::COUNT);
    const char* bad[] = {"0,0,1", "17,1", "17", "0, 1", "0,1,", ",0", "a,1", "0123", "99", "1,,2"};
    for (const char* b : bad) TEST_ASSERT_FALSE_MESSAGE(parse_cycle_order(b, o), b);
    TEST_ASSERT_FALSE(parse_cycle_order(nullptr, o));

    Config prev = base(), c = base();
    strcpy(prev.cycle_order, "2,0,1,3,4,5,6");
    strcpy(c.cycle_order, "garbage");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("2,0,1,3,4,5,6", c.cycle_order);  // invalid: keep the previous
    strcpy(prev.cycle_order, "also bad");
    strcpy(c.cycle_order, "17");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING(CYCLE_ORDER_DEFAULT, c.cycle_order);  // both invalid: the default

    Config src = base(), dst = base();
    strcpy(src.cycle_order, "16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0");  // the longest order fits the setting
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Mask);
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0", dst.cycle_order);
    // every entry can be chosen: the mask keeps all table bits
    c = base();
    c.cycle_screens = 0xFFFFFFFF;
    sanitize(c, base());
    TEST_ASSERT_EQUAL_HEX32(cycle_list::ALL_BITS, c.cycle_screens);
}

// The table itself: ids unique and below 32 (the 32-bit setting), every id from 0 to COUNT-1 present.
void test_cycle_list_table() {
    uint32_t seen = 0;
    for (const auto& e : cycle_list::ENTRIES) {
        TEST_ASSERT_TRUE(e.id < 32);
        TEST_ASSERT_FALSE(seen & (1u << e.id));
        seen |= 1u << e.id;
        TEST_ASSERT_NOT_NULL(e.name);
    }
    TEST_ASSERT_EQUAL_HEX32(cycle_list::ALL_BITS, seen);
    TEST_ASSERT_EQUAL_HEX32(1u << 3, cycle_list::bit_of(cycle_list::Target::Dx));
    TEST_ASSERT_EQUAL_HEX32(1ul << 16, cycle_list::bit_of(cycle_list::Target::Gps));  // past the old 16-bit mask
}

void test_cycle_next_follows_the_order() {
    uint8_t order[cycle_list::COUNT];
    TEST_ASSERT_TRUE(parse_cycle_order("2,0,1", order));
    TEST_ASSERT_EQUAL_INT(0, cycle_next(order, 0x7F, -1));  // first: position 0 (screen 2)
    TEST_ASSERT_EQUAL_INT(1, cycle_next(order, 0x7F, 0));
    TEST_ASSERT_EQUAL_INT(0, cycle_next(order, 0x7F, (int)cycle_list::COUNT - 1));  // wraps
    // Only screens 0 and 2 chosen: positions 0 (screen 2) and 1 (screen 0) alternate.
    TEST_ASSERT_EQUAL_INT(1, cycle_next(order, 0x05, 0));
    TEST_ASSERT_EQUAL_INT(0, cycle_next(order, 0x05, 1));
    TEST_ASSERT_EQUAL_INT(-1, cycle_next(order, 0x00, 0));  // nothing chosen
}

void test_secret_tails_and_clear() {
    Config c = base();
    strcpy(c.wifi_password, "secret4f");
    strcpy(c.aprs_passcode, "12345");  // short: no tail
    strcpy(c.openweather_api_key, "0123456789abcdef");
    JsonDocument doc;
    to_json(c, doc.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_EQUAL_STRING("", doc["password"].as<const char*>());
    TEST_ASSERT_TRUE(doc["password_set"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("4f", doc["password_tail"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING("ef", doc["apikey_tail"].as<const char*>());
    TEST_ASSERT_TRUE(doc["aprs_pass_set"].as<bool>());
    TEST_ASSERT_TRUE(doc["aprs_pass_tail"].isNull());
    TEST_ASSERT_TRUE(doc["hamalert_pass_tail"].isNull());  // unset

    JsonDocument full;
    to_json(c, full.to<JsonObject>(), Secrets::Include);  // profiles on the device: no tails
    TEST_ASSERT_TRUE(full["password_tail"].isNull());

    JsonDocument in;
    in["apikey_clear"] = true;
    from_json(c, in.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("", c.openweather_api_key);
    TEST_ASSERT_EQUAL_STRING("secret4f", c.wifi_password);  // others untouched

    JsonDocument in2;
    in2["password_clear"] = true;
    in2["password"] = "newpass99";  // a new value wins over clear
    from_json(c, in2.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("newpass99", c.wifi_password);
}

// Display units (issue #25): stored metric-first; 0 = metric everywhere.
void test_units_round_trip_json() {
    Config src = base(), dst = base();
    src.unit_temp = TEMP_F;
    src.unit_pres = PRES_INHG;
    src.unit_wind = WIND_MPH;
    src.unit_dist = DIST_MI;
    src.clock_12h = true;
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_EQUAL_INT(1, doc["unit_temp"].as<int>());
    TEST_ASSERT_EQUAL_INT(2, doc["unit_wind"].as<int>());
    TEST_ASSERT_TRUE(doc["clock_12h"].as<bool>());
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_UINT8(TEMP_F, dst.unit_temp);
    TEST_ASSERT_EQUAL_UINT8(PRES_INHG, dst.unit_pres);
    TEST_ASSERT_EQUAL_UINT8(WIND_MPH, dst.unit_wind);
    TEST_ASSERT_EQUAL_UINT8(DIST_MI, dst.unit_dist);
    TEST_ASSERT_TRUE(dst.clock_12h);
}

void test_units_bad_values_reset_to_metric() {
    Config prev = base(), c = base();
    prev.unit_wind = WIND_KN;
    c.unit_temp = 7;
    c.unit_pres = 3;
    c.unit_wind = 9;
    c.unit_dist = 5;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_UINT8(TEMP_C, c.unit_temp);
    TEST_ASSERT_EQUAL_UINT8(PRES_HPA, c.unit_pres);
    TEST_ASSERT_EQUAL_UINT8(WIND_MPS, c.unit_wind);
    TEST_ASSERT_EQUAL_UINT8(DIST_KM, c.unit_dist);
}

void test_units_missing_keys_keep_live() {
    Config c = base();
    c.unit_temp = TEMP_F;
    c.unit_wind = WIND_KN;
    c.clock_12h = true;
    JsonDocument doc;
    doc["callsign"] = "VU2XYZ";  // an old profile: no unit keys
    from_json(c, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_UINT8(TEMP_F, c.unit_temp);
    TEST_ASSERT_EQUAL_UINT8(WIND_KN, c.unit_wind);
    TEST_ASSERT_TRUE(c.clock_12h);
}

void test_display_units_key_changes_with_each_setting() {
    Config c = base();
    const uint8_t metric = display_units_key(c);
    c.unit_temp = TEMP_F;
    const uint8_t k1 = display_units_key(c);
    c = base();
    c.unit_pres = PRES_INHG;
    const uint8_t k2 = display_units_key(c);
    c = base();
    c.unit_wind = WIND_KN;
    const uint8_t k3 = display_units_key(c);
    c = base();
    c.unit_dist = DIST_MI;
    const uint8_t k4 = display_units_key(c);
    c = base();
    c.clock_12h = true;
    const uint8_t k5 = display_units_key(c);
    const uint8_t keys[] = {metric, k1, k2, k3, k4, k5};
    for (int i = 0; i < 6; i++)
        for (int j = i + 1; j < 6; j++) TEST_ASSERT_NOT_EQUAL(keys[i], keys[j]);
    c = base();
    c.unit_wind = WIND_KMH;
    const uint8_t a = display_units_key(c);
    c.unit_wind = WIND_MPH;
    TEST_ASSERT_NOT_EQUAL(a, display_units_key(c));
}

// The APRS-IS login carries the call, passcode, position filter and watch list: a change to any of them
// logs in again (review 2026-12-03: a new watch list waited for the next reconnect, maybe days).
// A new weather service, key or position fetches the weather at once; other settings don't (v0.3.5).
void test_weather_key() {
    Config a = base();
    const uint32_t k = weather_key(a);
    a.theme_id = 3;
    a.brightness = 50;
    TEST_ASSERT_EQUAL_UINT32(k, weather_key(a));
    Config b = base();
    b.wx_source = WX_OPENWEATHER;
    TEST_ASSERT_NOT_EQUAL(k, weather_key(b));
    b = base();
    strcpy(b.openweather_api_key, "abc");
    TEST_ASSERT_NOT_EQUAL(k, weather_key(b));
    b = base();
    b.latlon_set = !b.latlon_set;
    TEST_ASSERT_NOT_EQUAL(k, weather_key(b));
    b = base();
    strcpy(b.grid, "JO01");
    TEST_ASSERT_NOT_EQUAL(k, weather_key(b));
}

// OpenWeather without a key uses Open-Meteo (owner 2026-12-08: the weather stayed empty), with a key OpenWeather.
void test_weather_source_in_use() {
    Config c = base();
    c.wx_source = WX_OPEN_METEO;
    TEST_ASSERT_EQUAL_UINT8(WX_OPEN_METEO, wx_source_in_use(c));
    TEST_ASSERT_FALSE(wx_key_missing(c));
    c.wx_source = WX_OPENWEATHER;
    c.openweather_api_key[0] = 0;
    TEST_ASSERT_EQUAL_UINT8(WX_OPEN_METEO, wx_source_in_use(c));
    TEST_ASSERT_TRUE(wx_key_missing(c));
    strcpy(c.openweather_api_key, "abc");
    TEST_ASSERT_EQUAL_UINT8(WX_OPENWEATHER, wx_source_in_use(c));
    TEST_ASSERT_FALSE(wx_key_missing(c));
}

void test_aprs_login_key() {
    Config a = base();
    const uint32_t k = aprs_login_key(a);
    a.brightness = 10;
    a.theme_id = 2;
    TEST_ASSERT_EQUAL_UINT32(k, aprs_login_key(a));  // other settings: same login
    Config b = a;
    strcpy(b.aprs_watch, "W1AW");
    TEST_ASSERT_NOT_EQUAL(k, aprs_login_key(b));
    b = a;
    b.lat += 0.5f;
    TEST_ASSERT_NOT_EQUAL(k, aprs_login_key(b));
    b = a;
    strcpy(b.grid, "JN58");
    TEST_ASSERT_NOT_EQUAL(k, aprs_login_key(b));
    b = a;
    b.aprs_ssid = (int8_t)(a.aprs_ssid + 1);
    TEST_ASSERT_NOT_EQUAL(k, aprs_login_key(b));
    b = a;
    strcpy(b.aprs_passcode, "12345");
    TEST_ASSERT_NOT_EQUAL(k, aprs_login_key(b));
    b = a;
    strcpy(b.callsign, "VU2XYZ");
    TEST_ASSERT_NOT_EQUAL(k, aprs_login_key(b));
    b = a;
    b.latlon_set = !a.latlon_set;
    TEST_ASSERT_NOT_EQUAL(k, aprs_login_key(b));
}

// v0.3.7: the device name on the network (qrpickle.local, the router's list): DNS label rules, lowercase.
void test_host_name() {
    char s[40];  // longer than the field, so a 33-character name reaches the check uncut
    strcpy(s, "QRPickle");
    TEST_ASSERT_TRUE(normalize_host_name(s, sizeof(s)));
    TEST_ASSERT_EQUAL_STRING("qrpickle", s);
    strcpy(s, "shack-cyd2");
    TEST_ASSERT_TRUE(normalize_host_name(s, sizeof(s)));
    for (const char* bad : {"", "-cyd", "cyd-", "my cyd", "cyd_2", "qrpickle.local", "café",
                            "abcdefghijabcdefghijabcdefghijabc"}) {  // the last: 33 characters
        strncpy(s, bad, sizeof(s) - 1);
        s[sizeof(s) - 1] = 0;
        TEST_ASSERT_FALSE_MESSAGE(normalize_host_name(s, sizeof(s)), bad);
    }
    strcpy(s, "abcdefghijabcdefghijabcdefghijab");  // 32: the most
    TEST_ASSERT_TRUE(normalize_host_name(s, sizeof(s)));

    Config prev = base(), c = base();
    strcpy(prev.host_name, "shack");
    strcpy(c.host_name, "bad name");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("shack", c.host_name);  // invalid -> previous
    prev.host_name[0] = 0;
    strcpy(c.host_name, "");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("qrpickle", c.host_name);  // nothing valid -> the default

    Config src = base(), dst = base();
    strcpy(src.host_name, "shack");
    JsonDocument doc;
    to_json(src, doc.to<JsonObject>(), Secrets::Include);
    from_json(dst, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("shack", dst.host_name);

    Config a = base(), b = base();  // a new name is learnt by the router on joining: restart like WiFi
    strcpy(a.host_name, "qrpickle");
    b = a;
    TEST_ASSERT_FALSE(wifi_changed(a, b));
    strcpy(b.host_name, "shack");
    TEST_ASSERT_TRUE(wifi_changed(a, b));
}

// New WiFi details only take effect when the board restarts (the first-setup hotspot never
// reconnects by itself), so a save that changes them restarts the board.
void test_wifi_changed() {
    Config a = base(), b = base();
    strcpy(a.wifi_ssid, "home");
    strcpy(a.wifi_password, "secret12");
    b = a;
    TEST_ASSERT_FALSE(wifi_changed(a, b));
    b.brightness = 10;
    strcpy(b.callsign, "VU2XYZ");  // other settings: no restart
    TEST_ASSERT_FALSE(wifi_changed(a, b));
    strcpy(b.wifi_ssid, "field");
    TEST_ASSERT_TRUE(wifi_changed(a, b));
    b = a;
    strcpy(b.wifi_password, "secret13");
    TEST_ASSERT_TRUE(wifi_changed(a, b));
    Config empty = base();
    empty.wifi_ssid[0] = '\0';  // first setup: hotspot, no network yet
    TEST_ASSERT_TRUE(wifi_changed(empty, a));
}

// v0.3.2: the board setting is "auto", a board id from boards/boards.toml, or "<id>!" (the user
// accepted the "screen reports a different chip" warning). Anything else falls back to "auto".
void test_board_setting_valid_values_kept() {
    Config prev = base(), c = base();
    strcpy(c.board, "auto");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("auto", c.board);
    strcpy(c.board, "2432S028R-2USB");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("2432S028R-2USB", c.board);
    strcpy(c.board, "3248S035R!");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("3248S035R!", c.board);
}

void test_board_setting_unknown_becomes_auto() {
    Config prev = base(), c = base();
    strcpy(c.board, "nope");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("auto", c.board);
    strcpy(c.board, "nope!");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("auto", c.board);
    strcpy(c.board, "");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("auto", c.board);
    strcpy(c.board, "auto!");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("auto", c.board);
    memset(c.board, 'x', sizeof(c.board));
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("auto", c.board);
}

// Station altitude (v0.3.5): whole metres, entered or not; out-of-range values keep the previous one.
void test_altitude_validation() {
    Config prev = base(), c = base();
    prev.altitude_m = 920;
    prev.altitude_set = true;
    c.altitude_m = 9500;
    c.altitude_set = true;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_INT16(920, c.altitude_m);
    c.altitude_m = -501;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_INT16(920, c.altitude_m);
    c.altitude_m = -430;  // the Dead Sea shore
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_INT16(-430, c.altitude_m);
    c.altitude_m = 8848;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_INT16(8848, c.altitude_m);
    // No altitude yet and an out-of-range one sent (e.g. feet): still none, not "entered, 0 m" (review 2026-12-03).
    prev.altitude_m = 0;
    prev.altitude_set = false;
    c.altitude_m = 12000;
    c.altitude_set = true;
    sanitize(c, prev);
    TEST_ASSERT_FALSE(c.altitude_set);
    TEST_ASSERT_EQUAL_INT16(0, c.altitude_m);
}

void test_altitude_json() {
    Config c = base();
    c.altitude_m = -12;
    c.altitude_set = true;
    JsonDocument doc;
    to_json(c, doc.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_EQUAL_INT(-12, doc["alt_m"].as<int>());
    TEST_ASSERT_TRUE(doc["alt_set"].as<bool>());
    Config d = base();
    from_json(d, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_INT16(-12, d.altitude_m);
    TEST_ASSERT_TRUE(d.altitude_set);
    JsonDocument in;
    in["alt_m"] = 40000;  // clamped to int16 by the table, then sanitize() rejects it
    in["alt_set"] = false;
    from_json(d, in.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_INT16(32767, d.altitude_m);
    TEST_ASSERT_FALSE(d.altitude_set);
    JsonDocument dec;  // a profile or API call with decimals: rounded, not ignored
    dec["alt_m"] = 914.6;
    from_json(d, dec.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_INT16(915, d.altitude_m);
}

// Weather source and automatic time zone (v0.3.5): new installs get Open-Meteo and the automatic zone; an
// update keeps what the device did (OpenWeather when a key was entered, the manual offset).
void test_weather_source_and_tz_defaults_on_update() {
    Config c = base();
    c.openweather_api_key[0] = '\0';
    c.wx_source = WX_OPEN_METEO;
    c.tz_auto = true;  // the factory values (reset_to_defaults)
    apply_update_defaults(c, false, false, false);  // first start: they stay
    TEST_ASSERT_EQUAL_UINT8(WX_OPEN_METEO, c.wx_source);
    TEST_ASSERT_TRUE(c.tz_auto);
    c = base();
    strcpy(c.openweather_api_key, "test-openweather-key");
    apply_update_defaults(c, true, false, false);  // update from v0.3.4 with a key
    TEST_ASSERT_EQUAL_UINT8(WX_OPENWEATHER, c.wx_source);
    TEST_ASSERT_FALSE(c.tz_auto);
    c = base();
    c.openweather_api_key[0] = '\0';
    apply_update_defaults(c, true, false, false);  // update without a key: nothing worked before
    TEST_ASSERT_EQUAL_UINT8(WX_OPEN_METEO, c.wx_source);
    TEST_ASSERT_FALSE(c.tz_auto);
    c = base();
    strcpy(c.openweather_api_key, "test-openweather-key");
    c.wx_source = WX_OPEN_METEO;
    c.tz_auto = true;
    apply_update_defaults(c, true, true, true);  // already saved: kept
    TEST_ASSERT_EQUAL_UINT8(WX_OPEN_METEO, c.wx_source);
    TEST_ASSERT_TRUE(c.tz_auto);
}

void test_weather_source_validation_and_json() {
    Config prev = base(), c = base();
    prev.wx_source = WX_OPENWEATHER;
    c.wx_source = 7;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_UINT8(WX_OPENWEATHER, c.wx_source);
    c.wx_source = WX_OPEN_METEO;
    c.tz_auto = true;
    JsonDocument doc;
    to_json(c, doc.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_EQUAL_INT(WX_OPEN_METEO, doc["wx_src"].as<int>());
    TEST_ASSERT_TRUE(doc["tz_auto"].as<bool>());
    Config d = base();
    d.wx_source = WX_OPENWEATHER;
    d.tz_auto = false;
    from_json(d, doc.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_UINT8(WX_OPEN_METEO, d.wx_source);
    TEST_ASSERT_TRUE(d.tz_auto);
}

// Several WiFi networks (v0.3.5): network 1 stays ssid/password (USB setup, older profiles); wifi_list holds
// all of them in order. A password left empty keeps the one saved in the slot the entry came from.
void test_wifi_list_json() {
    Config c = base();
    strcpy(c.wifi_ssid, "Home");
    strcpy(c.wifi_password, "homepass1");
    strcpy(c.wifi_more_ssid[0], "Phone");
    strcpy(c.wifi_more_password[0], "phonepass");
    JsonDocument out;
    to_json(c, out.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_EQUAL_size_t(2, out["wifi_list"].size());
    TEST_ASSERT_EQUAL_STRING("Phone", out["wifi_list"][1]["ssid"]);
    TEST_ASSERT_EQUAL_STRING("", out["wifi_list"][1]["password"]);  // masked
    TEST_ASSERT_TRUE(out["wifi_list"][1]["password_set"].as<bool>());
    // Reordered (Phone first), Club added, passwords not retyped.
    JsonDocument in;
    JsonArray l = in["wifi_list"].to<JsonArray>();
    JsonObject a = l.add<JsonObject>();
    a["ssid"] = "Phone";
    a["password"] = "";
    a["from"] = 1;
    JsonObject b = l.add<JsonObject>();
    b["ssid"] = "Home";
    b["password"] = "";
    b["from"] = 0;
    JsonObject d = l.add<JsonObject>();
    d["ssid"] = "Club";
    d["password"] = "clubpass";
    from_json(c, in.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("Phone", c.wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("phonepass", c.wifi_password);
    TEST_ASSERT_EQUAL_STRING("Home", c.wifi_more_ssid[0]);
    TEST_ASSERT_EQUAL_STRING("homepass1", c.wifi_more_password[0]);
    TEST_ASSERT_EQUAL_STRING("Club", c.wifi_more_ssid[1]);
    TEST_ASSERT_EQUAL_STRING("clubpass", c.wifi_more_password[1]);
    TEST_ASSERT_EQUAL_STRING("", c.wifi_more_ssid[2]);
    // Removing one: the list is what remains.
    JsonDocument in2;
    JsonObject only = in2["wifi_list"].to<JsonArray>().add<JsonObject>();
    only["ssid"] = "Club";
    only["password"] = "";
    only["from"] = 2;
    from_json(c, in2.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("Club", c.wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("clubpass", c.wifi_password);
    TEST_ASSERT_EQUAL_STRING("", c.wifi_more_ssid[0]);
    TEST_ASSERT_EQUAL_STRING("", c.wifi_more_password[0]);
    // An older client sends network 1 only: the others stay.
    strcpy(c.wifi_more_ssid[0], "Phone");
    strcpy(c.wifi_more_password[0], "phonepass");
    JsonDocument old;
    old["ssid"] = "Home2";
    old["password"] = "newpass12";
    from_json(c, old.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("Home2", c.wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("Phone", c.wifi_more_ssid[0]);
    // A backup or profile from another device (its "from" slots mean nothing here): passwords by SSID, an
    // unknown network stays open-or-empty (review 2026-12-03: Phone got Home's password).
    Config other = base();
    strcpy(other.wifi_ssid, "Home");
    strcpy(other.wifi_password, "homepass1");
    JsonDocument rb;
    JsonArray rl = rb["wifi_list"].to<JsonArray>();
    JsonObject r1 = rl.add<JsonObject>();
    r1["ssid"] = "Phone";
    r1["password"] = "";
    r1["from"] = 0;
    JsonObject r2 = rl.add<JsonObject>();
    r2["ssid"] = "Home";
    r2["password"] = "";
    r2["from"] = 1;
    from_json(other, rb.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("Phone", other.wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("", other.wifi_password);
    TEST_ASSERT_EQUAL_STRING("Home", other.wifi_more_ssid[0]);
    TEST_ASSERT_EQUAL_STRING("homepass1", other.wifi_more_password[0]);
    // The web console also sends network 1 as ssid/password (for older firmware); with wifi_list they are
    // ignored, or a reorder would pair the new first name with the old first password.
    Config both = base();
    strcpy(both.wifi_ssid, "Home");
    strcpy(both.wifi_password, "homepass1");
    strcpy(both.wifi_more_ssid[0], "Phone");
    strcpy(both.wifi_more_password[0], "phonepass");
    JsonDocument bd;
    bd["ssid"] = "Phone";
    bd["password"] = "";
    JsonArray bl = bd["wifi_list"].to<JsonArray>();
    JsonObject b1 = bl.add<JsonObject>();
    b1["ssid"] = "Phone";
    b1["password"] = "";
    JsonObject b2 = bl.add<JsonObject>();
    b2["ssid"] = "Home";
    b2["password"] = "";
    from_json(both, bd.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("Phone", both.wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("phonepass", both.wifi_password);
    TEST_ASSERT_EQUAL_STRING("homepass1", both.wifi_more_password[0]);
    // The same name twice (two routers): each keeps its own password while it stays in place.
    Config dup = base();
    strcpy(dup.wifi_ssid, "Home");
    strcpy(dup.wifi_password, "oldrouter1");
    strcpy(dup.wifi_more_ssid[0], "Home");
    strcpy(dup.wifi_more_password[0], "newrouter1");
    JsonDocument dd;
    JsonArray dl = dd["wifi_list"].to<JsonArray>();
    JsonObject d1 = dl.add<JsonObject>();
    d1["ssid"] = "Home";
    d1["password"] = "";
    JsonObject d2 = dl.add<JsonObject>();
    d2["ssid"] = "Home";
    d2["password"] = "";
    from_json(dup, dd.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("oldrouter1", dup.wifi_password);
    TEST_ASSERT_EQUAL_STRING("newrouter1", dup.wifi_more_password[0]);
    // A backup never holds the passwords.
    clear_secrets(c);
    TEST_ASSERT_EQUAL_STRING("", c.wifi_more_password[0]);
    TEST_ASSERT_EQUAL_STRING("Phone", c.wifi_more_ssid[0]);
}

// Gaps close (network 1 cleared on the CYD or over USB while others are saved): the CYD would otherwise open its
// setup hotspot with networks saved (review 2026-12-03).
void test_wifi_list_has_no_gaps() {
    Config prev = base(), c = base();
    c.wifi_ssid[0] = '\0';
    c.wifi_password[0] = '\0';
    strcpy(c.wifi_more_ssid[1], "Club");
    strcpy(c.wifi_more_password[1], "clubpass");
    memset(c.wifi_more_ssid[3], 'x', sizeof(c.wifi_more_ssid[3]));  // unterminated
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("Club", c.wifi_ssid);
    TEST_ASSERT_EQUAL_STRING("clubpass", c.wifi_password);
    TEST_ASSERT_EQUAL_size_t(sizeof(c.wifi_more_ssid[3]) - 1, strlen(c.wifi_more_ssid[0]));  // moved up, cut
    TEST_ASSERT_EQUAL_STRING("", c.wifi_more_ssid[1]);
    TEST_ASSERT_EQUAL_STRING("", c.wifi_more_password[1]);
}

void test_wifi_changed_covers_every_network() {
    Config a = base(), b = base();
    TEST_ASSERT_FALSE(wifi_changed(a, b));
    strcpy(b.wifi_more_ssid[3], "Club");
    TEST_ASSERT_TRUE(wifi_changed(a, b));
    b = base();
    strcpy(b.wifi_more_password[0], "x");
    TEST_ASSERT_TRUE(wifi_changed(a, b));
}

// PSKReporter (v0.3.5): the window is 15, 30 or 60 minutes.
void test_psk_settings() {
    Config prev = base(), c = base();
    prev.psk_window = 30;
    c.psk_window = 45;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_UINT8(30, c.psk_window);
    c.psk_window = 15;
    c.psk_enabled = false;
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_UINT8(15, c.psk_window);
    JsonDocument doc;
    to_json(c, doc.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_FALSE(doc["psk_en"].as<bool>());
    TEST_ASSERT_EQUAL_INT(15, doc["psk_win"].as<int>());
}

void test_board_setting_not_in_json() {
    Config c = base();
    strcpy(c.board, "3248S035R!");
    JsonDocument a, b;
    to_json(c, a.to<JsonObject>(), Secrets::Include);
    to_json(c, b.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_TRUE(a["board"].isNull());  // not in profiles or backups
    TEST_ASSERT_TRUE(b["board"].isNull());  // not in /api/config (it has /api/board)
    JsonDocument in;
    in["board"] = "2432S028R";
    from_json(c, in.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("3248S035R!", c.board);  // a profile can't change it
}

// Touch calibration belongs to this CYD's screen, like the board: never in profiles, backups or /api/config.
void test_touch_cal_not_in_json() {
    Config c = base();
    strcpy(c.touch_cal, "2432S028R-2USB 3800 300 200 3790 1");
    JsonDocument a, b;
    to_json(c, a.to<JsonObject>(), Secrets::Include);
    to_json(c, b.to<JsonObject>(), Secrets::Mask);
    TEST_ASSERT_TRUE(a["touch_cal"].isNull());
    TEST_ASSERT_TRUE(b["touch_cal"].isNull());
    JsonDocument in;
    in["touch_cal"] = "2432S028R-2USB 1 2 3 4 0";
    from_json(c, in.as<JsonObjectConst>());
    TEST_ASSERT_EQUAL_STRING("2432S028R-2USB 3800 300 200 3790 1", c.touch_cal);
}

void test_touch_cal_terminated_by_sanitize() {
    Config c = base(), prev = base();
    memset(c.touch_cal, 'x', sizeof(c.touch_cal));
    sanitize(c, prev);
    TEST_ASSERT_EQUAL(sizeof(c.touch_cal) - 1, strlen(c.touch_cal));
}

// The old default fallback DX server (dxc.w6bgr.com) no longer exists (2026-12-02): devices that still
// hold it get the new default; a server the user typed stays as it is.
void test_dead_dx_fallback_replaced() {
    Config c = base();
    strcpy(c.dx_url_primary, "dxspider.co.uk");
    c.dx_port_primary = 7300;
    strcpy(c.dx_url_secondary, "dxc.w6bgr.com");
    c.dx_port_secondary = 7373;
    TEST_ASSERT_TRUE(replace_dead_dx_servers(c));
    TEST_ASSERT_EQUAL_STRING("gb7djk.dxcluster.net", c.dx_url_secondary);
    TEST_ASSERT_EQUAL(7300, c.dx_port_secondary);
    TEST_ASSERT_EQUAL_STRING("dxspider.co.uk", c.dx_url_primary);
    TEST_ASSERT_FALSE(replace_dead_dx_servers(c));  // nothing left to change

    strcpy(c.dx_url_primary, "DXC.W6BGR.COM");  // typed as primary, any case
    TEST_ASSERT_TRUE(replace_dead_dx_servers(c));
    TEST_ASSERT_EQUAL_STRING("gb7djk.dxcluster.net", c.dx_url_primary);

    Config old = base(), prev = base();  // an old profile or backup, applied through sanitize()
    strcpy(old.dx_url_secondary, "dxc.w6bgr.com");
    old.dx_port_secondary = 7373;
    sanitize(old, prev);
    TEST_ASSERT_EQUAL_STRING("gb7djk.dxcluster.net", old.dx_url_secondary);
    TEST_ASSERT_EQUAL(7300, old.dx_port_secondary);

    strcpy(c.dx_url_secondary, "dxc.ve7cc.net");  // the user's own choice
    c.dx_port_secondary = 23;
    TEST_ASSERT_FALSE(replace_dead_dx_servers(c));
    TEST_ASSERT_EQUAL_STRING("dxc.ve7cc.net", c.dx_url_secondary);
    TEST_ASSERT_EQUAL(23, c.dx_port_secondary);
}

// APRS watch list (owner 2026-12-03): callsigns only, upper case, at most 10, joined by commas.
void test_watch_list_normalized() {
    char s[110];
    strcpy(s, " vu2abc-9; VU3XYZ  vu2abc-9 ,bad call!, TOOLONGCALL1, W1AW-99, -9 ");
    normalize_watch_list(s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("VU2ABC-9,VU3XYZ,W1AW-99", s);  // "bad" (no digit), "call!", too long, lone -9 dropped
    strcpy(s, "w1a,w1b,w1c,w1d,w1e,w1f,w1g,w1h,w1i,w1j,w1k,w1l");
    normalize_watch_list(s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("W1A,W1B,W1C,W1D,W1E,W1F,W1G,W1H,W1I,W1J", s);  // at most 10
    // Nothing that would widen the APRS-IS buddy filter (review 2026-12-03): "/" splits the filter, and a
    // short entry with the filter's "*" would match every call starting with it.
    strcpy(s, "w, k1, 1, /, vu2abc/p, abc, 123, k1a-, k1a-123, k1a");
    normalize_watch_list(s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("K1A", s);
    strcpy(s, "");
    normalize_watch_list(s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("", s);
    Config c = base(), prev = base();
    strcpy(c.aprs_watch, "w1aw, k1abc-7");
    sanitize(c, prev);
    TEST_ASSERT_EQUAL_STRING("W1AW,K1ABC-7", c.aprs_watch);
}

void test_board_changed() {
    Config a = base(), b = base();
    strcpy(a.board, "auto");
    strcpy(b.board, "auto");
    TEST_ASSERT_FALSE(board_changed(a, b));
    strcpy(b.board, "2432S028R-2USB");
    TEST_ASSERT_TRUE(board_changed(a, b));
}

// Set up over USB sends "board" with the other settings: applied explicitly (not via config_json).
void test_setup_board_key_not_in_profile() {
    Config c = base();
    TEST_ASSERT_TRUE(apply_board_setting(c, "2432S028R-2USB"));
    TEST_ASSERT_EQUAL_STRING("2432S028R-2USB", c.board);
    TEST_ASSERT_FALSE(apply_board_setting(c, "<script>"));
    TEST_ASSERT_EQUAL_STRING("2432S028R-2USB", c.board);  // unchanged on a bad value
    TEST_ASSERT_FALSE(apply_board_setting(c, nullptr));
    JsonDocument out;
    to_json(c, out.to<JsonObject>(), Secrets::Include);
    TEST_ASSERT_TRUE(out["board"].isNull());  // still never in a profile
}

// Backups with secrets (v0.3.7): every secret of a Config in one small JSON object and back.
static Config with_all_secrets() {
    Config c = full();
    strcpy(c.wifi_password, "wifipass1");
    strcpy(c.openweather_api_key, "0123456789abcdef");
    strcpy(c.aprs_passcode, "12345");
    strcpy(c.hamalert_password, "hpw");
    for (size_t i = 0; i < WIFI_MORE; i++) snprintf(c.wifi_more_password[i], sizeof(c.wifi_more_password[i]), "more%u", (unsigned)i);
    strcpy(c.admin_password, "admin-pass");
    return c;
}

void test_secrets_round_trip() {
    const Config src = with_all_secrets();
    JsonDocument doc;
    secrets_to_json(src, doc.to<JsonObject>(), true);
    TEST_ASSERT_TRUE(doc["callsign"].isNull());  // secrets only
    TEST_ASSERT_EQUAL(WIFI_MORE, doc["wifi_list"].as<JsonArrayConst>().size());
    Config dst = full();
    clear_secrets(dst);
    dst.admin_password[0] = '\0';
    secrets_from_json(doc.as<JsonObjectConst>(), dst, true);
    TEST_ASSERT_EQUAL_STRING("wifipass1", dst.wifi_password);
    TEST_ASSERT_EQUAL_STRING("0123456789abcdef", dst.openweather_api_key);
    TEST_ASSERT_EQUAL_STRING("12345", dst.aprs_passcode);
    TEST_ASSERT_EQUAL_STRING("hpw", dst.hamalert_password);
    for (size_t i = 0; i < WIFI_MORE; i++) TEST_ASSERT_EQUAL_STRING(src.wifi_more_password[i], dst.wifi_more_password[i]);
    TEST_ASSERT_EQUAL_STRING("admin-pass", dst.admin_password);
}

void test_secrets_without_admin() {
    const Config src = with_all_secrets();
    JsonDocument doc;
    secrets_to_json(src, doc.to<JsonObject>(), false);
    TEST_ASSERT_TRUE(doc["admin_password"].isNull());
    Config dst = full();
    strcpy(dst.admin_password, "keep-this1");
    doc["admin_password"] = "ignored-pw";
    secrets_from_json(doc.as<JsonObjectConst>(), dst, false);
    TEST_ASSERT_EQUAL_STRING("keep-this1", dst.admin_password);
}

void test_secrets_missing_key_keeps_value() {
    Config dst = with_all_secrets();
    JsonDocument doc;
    doc["apikey"] = "";  // present and empty: cleared
    secrets_from_json(doc.as<JsonObjectConst>(), dst, true);
    TEST_ASSERT_EQUAL_STRING("", dst.openweather_api_key);
    TEST_ASSERT_EQUAL_STRING("wifipass1", dst.wifi_password);  // missing: kept
    TEST_ASSERT_EQUAL_STRING("more0", dst.wifi_more_password[0]);
    TEST_ASSERT_EQUAL_STRING("admin-pass", dst.admin_password);
}


// The profile cap (v0.4, owner 2026-12-10): layout B's 192 KB files partition holds the web console, two logos and
// this many profiles (one 4 KB block each; measured budget in services/profile_cap.h).
// v0.4: the satellite feed waits 30 s after a user write and stops when one comes (fs_priority.h).
static void test_fs_priority() {
    using namespace services::fs_priority;
    TEST_ASSERT_FALSE(busy_at(0, 5000));  // nothing written yet
    TEST_ASSERT_TRUE(busy_at(1000, 1000));
    TEST_ASSERT_TRUE(busy_at(1000, 1000 + GRACE_MS - 1));
    TEST_ASSERT_FALSE(busy_at(1000, 1000 + GRACE_MS));
    TEST_ASSERT_TRUE(busy_at(0xFFFFF000u, 0x00000100u));  // across millis() wrapping
    touch(0);  // millis() 0 still counts as a write
    TEST_ASSERT_TRUE(busy(10));
    touch(50000);
    TEST_ASSERT_TRUE(busy(60000));
    TEST_ASSERT_FALSE(busy(50000 + GRACE_MS));
}

static void test_profile_cap() {
    using services::profile_cap::MAX_PROFILES;
    using services::profile_cap::may_save;
    TEST_ASSERT_EQUAL_size_t(6, MAX_PROFILES);
    TEST_ASSERT_TRUE(may_save(0, false));
    TEST_ASSERT_TRUE(may_save(MAX_PROFILES - 1, false));  // the last free place
    TEST_ASSERT_FALSE(may_save(MAX_PROFILES, false));  // full: no new profile
    TEST_ASSERT_TRUE(may_save(MAX_PROFILES, true));  // an existing one can always be updated
    TEST_ASSERT_FALSE(may_save(MAX_PROFILES + 3, false));  // more than the cap (from before it): still no new one
    TEST_ASSERT_TRUE(may_save(MAX_PROFILES + 3, true));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_valid_config_is_normalised_not_reverted);
    RUN_TEST(test_invalid_fields_revert_or_clamp);
    RUN_TEST(test_admin_password_rules);
    RUN_TEST(test_unterminated_strings_are_terminated);
    RUN_TEST(test_profile_names);
    RUN_TEST(test_json_round_trip_with_secrets);
    RUN_TEST(test_position_source_json_compatibility);
    RUN_TEST(test_power_stepup_json);
    RUN_TEST(test_json_masked_secrets_are_kept_on_input);
    RUN_TEST(test_json_missing_wrong_type_and_range);
    RUN_TEST(test_clear_secrets);
    RUN_TEST(test_solar_url);
    RUN_TEST(test_location_marker_and_band_groups);
    RUN_TEST(test_screen_cycling_settings);
    RUN_TEST(test_satellite_settings);
    RUN_TEST(test_cycle_order);
    RUN_TEST(test_cycle_list_table);
    RUN_TEST(test_cycle_next_follows_the_order);
    RUN_TEST(test_secret_tails_and_clear);
    RUN_TEST(test_units_round_trip_json);
    RUN_TEST(test_units_bad_values_reset_to_metric);
    RUN_TEST(test_units_missing_keys_keep_live);
    RUN_TEST(test_display_units_key_changes_with_each_setting);
    RUN_TEST(test_wifi_changed);
    RUN_TEST(test_host_name);
    RUN_TEST(test_aprs_login_key);
    RUN_TEST(test_weather_key);
    RUN_TEST(test_weather_source_in_use);
    RUN_TEST(test_board_setting_valid_values_kept);
    RUN_TEST(test_board_setting_unknown_becomes_auto);
    RUN_TEST(test_altitude_validation);
    RUN_TEST(test_altitude_json);
    RUN_TEST(test_weather_source_and_tz_defaults_on_update);
    RUN_TEST(test_weather_source_validation_and_json);
    RUN_TEST(test_wifi_list_json);
    RUN_TEST(test_wifi_list_has_no_gaps);
    RUN_TEST(test_wifi_changed_covers_every_network);
    RUN_TEST(test_psk_settings);
    RUN_TEST(test_board_setting_not_in_json);
    RUN_TEST(test_touch_cal_not_in_json);
    RUN_TEST(test_dead_dx_fallback_replaced);
    RUN_TEST(test_watch_list_normalized);
    RUN_TEST(test_touch_cal_terminated_by_sanitize);
    RUN_TEST(test_board_changed);
    RUN_TEST(test_setup_board_key_not_in_profile);
    RUN_TEST(test_secrets_round_trip);
    RUN_TEST(test_secrets_without_admin);
    RUN_TEST(test_secrets_missing_key_keeps_value);
    RUN_TEST(test_profile_cap);
    RUN_TEST(test_fs_priority);
    return UNITY_END();
}
