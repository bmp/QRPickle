// The System screen's box texts (host test of src/ui/system_text.h, v0.3.8).
#include <unity.h>
#include <string.h>
#include "../../src/ui/system_text.h"
#include "../../src/ui/wx_glyph.h"

using namespace ui::system_text;

void setUp() {}
void tearDown() {}

void test_uptime() {
    char b[24];
    uptime(b, sizeof(b), 40);
    TEST_ASSERT_EQUAL_STRING("40 s", b);
    uptime(b, sizeof(b), 15 * 60 + 59);
    TEST_ASSERT_EQUAL_STRING("15 min", b);
    uptime(b, sizeof(b), 2 * 3600 + 14 * 60);
    TEST_ASSERT_EQUAL_STRING("2 h 14 min", b);
    uptime(b, sizeof(b), 3 * 86400 + 4 * 3600 + 59);
    TEST_ASSERT_EQUAL_STRING("3 d 4 h", b);
}

void test_reset_reason() {
    Tone t;
    TEST_ASSERT_EQUAL_STRING("power on", reset_reason(1, t));
    TEST_ASSERT_TRUE(t == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("update / restart", reset_reason(3, t));
    TEST_ASSERT_TRUE(t == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("crash", reset_reason(4, t));
    TEST_ASSERT_TRUE(t == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("watchdog", reset_reason(6, t));
    TEST_ASSERT_TRUE(t == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("low voltage", reset_reason(9, t));
    TEST_ASSERT_TRUE(t == Tone::Warn);
}

void test_sd_card() {
    char b[24];
    TEST_ASSERT_TRUE(sd_card(b, sizeof(b), false, false, 0, 0) == Tone::Muted);
    TEST_ASSERT_EQUAL_STRING("no slot", b);
    TEST_ASSERT_TRUE(sd_card(b, sizeof(b), true, false, 0, 0) == Tone::Muted);
    TEST_ASSERT_EQUAL_STRING("no card", b);
    TEST_ASSERT_TRUE(sd_card(b, sizeof(b), true, true, 15185, 15180) == Tone::Main);  // the owner's card
    TEST_ASSERT_EQUAL_STRING("15.2 GB, 0 % used", b);
    sd_card(b, sizeof(b), true, true, 8000, 2000);
    TEST_ASSERT_EQUAL_STRING("8.0 GB, 75 % used", b);
}

void test_weather() {
    char b[32];
    TEST_ASSERT_TRUE(weather(b, sizeof(b), "Open-Meteo", false) == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("Open-Meteo", b);
    TEST_ASSERT_TRUE(weather(b, sizeof(b), "Open-Meteo", true) == Tone::Warn);  // OpenWeather chosen, no key
    TEST_ASSERT_EQUAL_STRING("no key: Open-Meteo", b);
}

void test_files() {
    char b[32];
    TEST_ASSERT_TRUE(files(b, sizeof(b), "v0.3.8", true) == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("web console v0.3.8", b);
    TEST_ASSERT_TRUE(files(b, sizeof(b), "v0.3.7", false) == Tone::Warn);
    TEST_ASSERT_TRUE(files(b, sizeof(b), "", false) == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("web console before v0.3.5", b);
    TEST_ASSERT_TRUE(files(b, sizeof(b), nullptr, false) == Tone::Warn);
}

// The Weather screen's condition glyphs (wx_glyph.h): every OpenWeather code, day and night, and the UTF-8 form.
void test_wx_glyph() {
    using ui::wx_glyph::code_point;
    TEST_ASSERT_EQUAL_HEX16(0xf00d, code_point("01d"));
    TEST_ASSERT_EQUAL_HEX16(0xf02e, code_point("01n"));
    TEST_ASSERT_EQUAL_HEX16(0xf041, code_point("03d"));
    TEST_ASSERT_EQUAL_HEX16(0xf041, code_point("03n"));
    TEST_ASSERT_EQUAL_HEX16(0xf013, code_point("04n"));
    TEST_ASSERT_EQUAL_HEX16(0xf010, code_point("11d"));
    TEST_ASSERT_EQUAL_HEX16(0xf04a, code_point("50n"));
    TEST_ASSERT_EQUAL_HEX16(0xf041, code_point(""));  // missing: a cloud
    TEST_ASSERT_EQUAL_HEX16(0xf041, code_point("77d"));  // unknown
    TEST_ASSERT_EQUAL_HEX16(0xf041, code_point(nullptr));
    // Every code maps to one of the 16 glyphs scripts/build_fonts.sh puts in the font (WX_GLYPHS).
    const uint16_t in_font[] = {0xf00d, 0xf02e, 0xf002, 0xf086, 0xf041, 0xf013, 0xf009, 0xf029,
                                0xf008, 0xf028, 0xf010, 0xf02d, 0xf00a, 0xf02a, 0xf003, 0xf04a};
    const char* codes[] = {"01", "02", "03", "04", "09", "10", "11", "13", "50"};
    for (const char* c : codes)
        for (char dn : "dn") {
            if (!dn) break;
            char icon[4] = {c[0], c[1], dn, 0};
            bool found = false;
            for (uint16_t g : in_font) found |= g == code_point(icon);
            TEST_ASSERT_TRUE_MESSAGE(found, icon);
        }
    char b[4];
    ui::wx_glyph::utf8("01d", b);  // U+F00D
    TEST_ASSERT_EQUAL_STRING("\xEF\x80\x8D", b);
}

void test_battery() {
    char b[32];
    TEST_ASSERT_TRUE(battery(b, sizeof(b), false, false, 0, 0) == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("not fitted", b);
    TEST_ASSERT_TRUE(battery(b, sizeof(b), true, false, 0, 0) == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("no reading", b);
    TEST_ASSERT_TRUE(battery(b, sizeof(b), true, false, 0, 0, true) == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("not connected", b);
    TEST_ASSERT_TRUE(battery(b, sizeof(b), true, true, 3.918f, -210.4f) == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("3.92 V  -210 mA", b);
    TEST_ASSERT_TRUE(battery(b, sizeof(b), true, true, 4.2f, 455.6f) == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("4.20 V  456 mA", b);
}

void test_clock_source_and_holdover() {
    char b[40];
    TEST_ASSERT_TRUE(clock(b, sizeof(b), false, false, false, "none", false, nullptr) == Tone::Muted);
    TEST_ASSERT_EQUAL_STRING("not in this edition", b);
    TEST_ASSERT_TRUE(clock(b, sizeof(b), true, false, false, "none", false, nullptr) == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("no RTC / no time", b);
    TEST_ASSERT_TRUE(clock(b, sizeof(b), true, true, false, "none", false, nullptr) == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("RTC found, no time", b);
    TEST_ASSERT_TRUE(clock(b, sizeof(b), true, false, true, "GPS", true, "12:34:56 UTC") == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("GPS held 12:34:56", b);
    clock(b, sizeof(b), true, true, true, "NTP", true, "12:34:56 UTC");
    TEST_ASSERT_EQUAL_STRING("NTP held 12:34:56", b);
    TEST_ASSERT_TRUE(clock(b, sizeof(b), true, true, true, "NTP", false, "12:34:56 UTC") == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("NTP 12:34:56 UTC", b);
}

void test_gps() {
    using hw::nmea::State;
    char b[40];
    TEST_ASSERT_TRUE(gps(b, sizeof(b), false, State::Off, 0) == Tone::Muted);
    TEST_ASSERT_EQUAL_STRING("not in this edition", b);
    TEST_ASSERT_TRUE(gps(b, sizeof(b), true, State::Off, 0) == Tone::Muted);
    TEST_ASSERT_EQUAL_STRING("not on this board", b);
    TEST_ASSERT_TRUE(gps(b, sizeof(b), true, State::Listening, 0) == Tone::Muted);
    TEST_ASSERT_EQUAL_STRING("listening", b);
    TEST_ASSERT_TRUE(gps(b, sizeof(b), true, State::NoData, 5) == Tone::Warn);
    TEST_ASSERT_EQUAL_STRING("no data", b);
    TEST_ASSERT_TRUE(gps(b, sizeof(b), true, State::Searching, 3) == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("searching, 3 sats", b);
    TEST_ASSERT_TRUE(gps(b, sizeof(b), true, State::Fix, 12) == Tone::Main);
    TEST_ASSERT_EQUAL_STRING("fix, 12 sats", b);
}


int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_uptime);
    RUN_TEST(test_reset_reason);
    RUN_TEST(test_sd_card);
    RUN_TEST(test_weather);
    RUN_TEST(test_files);
    RUN_TEST(test_wx_glyph);
    RUN_TEST(test_battery);
    RUN_TEST(test_clock_source_and_holdover);
    RUN_TEST(test_gps);
    return UNITY_END();
}
