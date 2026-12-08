// The System screen's box texts (host test of src/ui/system_text.h, v0.3.8).
#include <unity.h>
#include <string.h>
#include "../../src/ui/system_text.h"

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

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_uptime);
    RUN_TEST(test_reset_reason);
    RUN_TEST(test_sd_card);
    RUN_TEST(test_weather);
    RUN_TEST(test_files);
    return UNITY_END();
}
