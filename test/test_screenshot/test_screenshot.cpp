// Screenshots to the SD card (src/ui/screenshot_bmp.h): the BMP header and the file numbering.
#include <unity.h>
#include <string.h>
#include "../../src/ui/screenshot_bmp.h"

using namespace ui::screenshot;

void setUp() {}
void tearDown() {}

static uint32_t u32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

void test_bmp_header() {
    uint8_t h[66];
    bmp_header(h, 320, 240);
    TEST_ASSERT_EQUAL_UINT8('B', h[0]);
    TEST_ASSERT_EQUAL_UINT8('M', h[1]);
    TEST_ASSERT_EQUAL_UINT32(66 + 320 * 240 * 2, u32(h + 2));  // file size
    TEST_ASSERT_EQUAL_UINT32(66, u32(h + 10));  // pixels start after the header
    TEST_ASSERT_EQUAL_UINT32(40, u32(h + 14));
    TEST_ASSERT_EQUAL_UINT32(320, u32(h + 18));
    TEST_ASSERT_EQUAL_INT32(-240, (int32_t)u32(h + 22));  // top-down
    TEST_ASSERT_EQUAL_UINT8(16, h[28]);  // bits per pixel
    TEST_ASSERT_EQUAL_UINT32(3, u32(h + 30));  // BI_BITFIELDS
    TEST_ASSERT_EQUAL_HEX32(0xF800, u32(h + 54));  // RGB565 masks
    TEST_ASSERT_EQUAL_HEX32(0x07E0, u32(h + 58));
    TEST_ASSERT_EQUAL_HEX32(0x001F, u32(h + 62));
}

void test_next_number() {
    const char* none[] = {"notes.txt"};
    TEST_ASSERT_EQUAL_INT(1, next_number(none, 1));
    TEST_ASSERT_EQUAL_INT(1, next_number(nullptr, 0));
    const char* some[] = {"SCR0003.BMP", "/qrpickle/scr0012.bmp", "SCR12.BMP", "SCR0007.BMPX", "IMG0099.BMP"};
    TEST_ASSERT_EQUAL_INT(13, next_number(some, 5));
    const char* full[] = {"SCR9999.BMP"};
    TEST_ASSERT_EQUAL_INT(-1, next_number(full, 1));
    TEST_ASSERT_EQUAL_INT(12, file_number("SCR0012.BMP"));
    TEST_ASSERT_EQUAL_INT(-1, file_number("SCR001A.BMP"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_bmp_header);
    RUN_TEST(test_next_number);
    return UNITY_END();
}
