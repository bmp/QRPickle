// Auto-brightness curve (host test of src/services/auto_brightness.h), with the owner's readings (2026-12-08).
#include <unity.h>
#include "../../src/services/auto_brightness.h"

using services::auto_brightness::level;

void setUp() {}
void tearDown() {}

void test_measured_rooms() {
    TEST_ASSERT_EQUAL_UINT8(255, level(0));  // tubelight
    const uint8_t bulb = level(50);  // small bulb: 18-65; the owner wants about 120
    TEST_ASSERT_TRUE(bulb >= 115 && bulb <= 125);
    TEST_ASSERT_EQUAL_UINT8(35, level(1845));  // lights off: 1845-1940, all the dimmest level
    TEST_ASSERT_EQUAL_UINT8(35, level(1940));
}

void test_more_light_is_never_dimmer() {
    uint8_t prev = level(0);
    for (int raw = 1; raw <= 4095; raw++) {
        const uint8_t l = level(raw);
        TEST_ASSERT_TRUE(l <= prev);
        prev = l;
    }
}

void test_limits() {
    TEST_ASSERT_EQUAL_UINT8(255, level(-5));
    TEST_ASSERT_EQUAL_UINT8(35, level(1800));
    TEST_ASSERT_EQUAL_UINT8(35, level(4095));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_measured_rooms);
    RUN_TEST(test_more_light_is_never_dimmer);
    RUN_TEST(test_limits);
    return UNITY_END();
}
