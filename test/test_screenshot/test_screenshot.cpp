// Screenshots to the SD card (src/ui/screenshot_bmp.h): the BMP header and the file names; the web console's
// screenshot stream (src/ui/web_shot_stream.h): which part of the BMP a request for bytes gets.
#include <unity.h>
#include <string.h>
#include "../../src/ui/screenshot_bmp.h"
#include "../../src/ui/web_shot_stream.h"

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

void test_file_name() {
    char n[48];
    struct tm t = {};
    t.tm_year = 2026 - 1900;
    t.tm_mon = 11;
    t.tm_mday = 4;
    t.tm_hour = 20;
    t.tm_min = 9;
    t.tm_sec = 23;
    TEST_ASSERT_TRUE(file_name(n, sizeof(n), &t, "v0.3.6", 0, 0));
    TEST_ASSERT_EQUAL_STRING("qrpickle-20261204T200923-v0.3.6.bmp", n);
    TEST_ASSERT_TRUE(file_name(n, sizeof(n), &t, "v0.3.6", 2, 0));  // a second one in the same second
    TEST_ASSERT_EQUAL_STRING("qrpickle-20261204T200923-2-v0.3.6.bmp", n);
    // No clock yet: seconds since start instead of the date.
    TEST_ASSERT_TRUE(file_name(n, sizeof(n), nullptr, "v0.3.6", 0, 754));
    TEST_ASSERT_EQUAL_STRING("qrpickle-noclock-754s-v0.3.6.bmp", n);
    TEST_ASSERT_FALSE(file_name(n, 20, &t, "v0.3.6", 0, 0));  // doesn't fit
}

void test_is_screenshot() {
    TEST_ASSERT_TRUE(is_screenshot("qrpickle-20261204T200923-v0.3.6.bmp"));
    TEST_ASSERT_TRUE(is_screenshot("/qrpickle/screenshots/qrpickle-noclock-754s-v0.3.6.bmp"));
    TEST_ASSERT_TRUE(is_screenshot("QRPICKLE-20261204T200923-2-V0.3.6.BMP"));  // FAT may report upper case
    TEST_ASSERT_FALSE(is_screenshot("notes.txt"));
    TEST_ASSERT_FALSE(is_screenshot("qrpickle-.bmp"));
    TEST_ASSERT_FALSE(is_screenshot("qrpickle-a b.bmp"));  // web names: letters, digits, '-', '.', '_' only
    TEST_ASSERT_FALSE(is_screenshot("qrpickle-x/../y.bmp"));
    TEST_ASSERT_FALSE(is_screenshot(nullptr));
}

void test_order() {
    // Oldest first: no-clock names (before the clock was set) first, by seconds; then by time; a "-2" after its
    // plain name (review 2026-12-04: plain strcasecmp put noclock last and "-2" first).
    TEST_ASSERT_TRUE(older("qrpickle-noclock-99s-v0.3.6.bmp", "qrpickle-noclock-754s-v0.3.6.bmp"));
    TEST_ASSERT_TRUE(older("qrpickle-noclock-754s-v0.3.6.bmp", "qrpickle-20261204T200923-v0.3.6.bmp"));
    TEST_ASSERT_TRUE(older("qrpickle-20261204T200923-v0.3.6.bmp", "qrpickle-20261204T200923-2-v0.3.6.bmp"));
    TEST_ASSERT_TRUE(older("qrpickle-20261204T200923-2-v0.3.6.bmp", "qrpickle-20261204T200924-v0.3.6.bmp"));
    TEST_ASSERT_FALSE(older("qrpickle-20261204T200924-v0.3.6.bmp", "qrpickle-20261204T200923-v0.3.6.bmp"));
    TEST_ASSERT_FALSE(older("qrpickle-20261204T200923-v0.3.6.bmp", "qrpickle-20261204T200923-v0.3.6.bmp"));
}

void test_stream_pieces() {
    namespace ws = ui::web_shot;
    TEST_ASSERT_EQUAL(HEADER + 320u * 240u * 2u, ws::TOTAL);
    TEST_ASSERT_EQUAL(240 / ws::ROWS, ws::BANDS);
    TEST_ASSERT_EQUAL(320u * ws::ROWS * 2u, ws::BAND_BYTES);
    // The header first, cut where the pixels start.
    ws::Piece p = ws::piece(0, 4000);
    TEST_ASSERT_EQUAL(ws::HEADER_PART, p.band);
    TEST_ASSERT_EQUAL(0, p.offset);
    TEST_ASSERT_EQUAL(HEADER, p.len);
    p = ws::piece(10, 5);
    TEST_ASSERT_EQUAL(ws::HEADER_PART, p.band);
    TEST_ASSERT_EQUAL(10, p.offset);
    TEST_ASSERT_EQUAL(5, p.len);
    // Pixels: band 0 from the header's end; a piece never crosses into the next band.
    p = ws::piece(HEADER, 4000);
    TEST_ASSERT_EQUAL(0, p.band);
    TEST_ASSERT_EQUAL(0, p.offset);
    TEST_ASSERT_EQUAL(ws::BAND_BYTES, p.len);
    p = ws::piece(HEADER + ws::BAND_BYTES - 100, 4000);
    TEST_ASSERT_EQUAL(0, p.band);
    TEST_ASSERT_EQUAL(ws::BAND_BYTES - 100, p.offset);
    TEST_ASSERT_EQUAL(100, p.len);
    p = ws::piece(HEADER + ws::BAND_BYTES, 1000);
    TEST_ASSERT_EQUAL(1, p.band);
    TEST_ASSERT_EQUAL(0, p.offset);
    TEST_ASSERT_EQUAL(1000, p.len);
    // The last band ends at the file's end; then nothing.
    p = ws::piece(ws::TOTAL - 1, 4000);
    TEST_ASSERT_EQUAL(ws::BANDS - 1, p.band);
    TEST_ASSERT_EQUAL(ws::BAND_BYTES - 1, p.offset);
    TEST_ASSERT_EQUAL(1, p.len);
    p = ws::piece(ws::TOTAL, 4000);
    TEST_ASSERT_EQUAL(ws::END_PART, p.band);
    TEST_ASSERT_EQUAL(0, p.len);
    TEST_ASSERT_EQUAL(0, ws::piece(HEADER, 0).len);  // no room: nothing
    // Whether a piece finishes its band (the band's buffer can take the next one).
    TEST_ASSERT_TRUE(ws::ends_band(ws::piece(HEADER + ws::BAND_BYTES - 100, 4000)));
    TEST_ASSERT_FALSE(ws::ends_band(ws::piece(HEADER, 1000)));
    TEST_ASSERT_FALSE(ws::ends_band(ws::piece(0, 4000)));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_bmp_header);
    RUN_TEST(test_file_name);
    RUN_TEST(test_is_screenshot);
    RUN_TEST(test_order);
    RUN_TEST(test_stream_pieces);
    return UNITY_END();
}
