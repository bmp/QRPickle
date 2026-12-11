// The firmware image marker (v0.4): an upload is refused before anything is written when it isn't a QRPickle
// image for this flash layout; another edition or an older version is allowed (the web console confirms).
// Host test of src/core/image_marker.h.
#include <unity.h>
#include <string.h>
#include "../../src/core/image_marker.h"

using namespace image_marker;

void setUp() {}
void tearDown() {}

static constexpr uint32_t SLOT_B = 0x1E0000, SLOT_A = 0x1C0000;

// An image head with `m` at the marker's offset (the rest: 0xE9 image header and filler).
static void image_with(uint8_t* img, size_t n, const Marker& m) {
    memset(img, 0xAA, n);
    img[0] = 0xE9;
    memcpy(img + OFFSET, &m, sizeof(m));
}

void test_reads_marker_from_head() {
    uint8_t img[512];
    image_with(img, sizeof(img), make("standard", "v0.4.0", SLOT_B));
    Marker m;
    TEST_ASSERT_TRUE(read(img, sizeof(img), m));
    TEST_ASSERT_EQUAL_STRING("standard", m.edition);
    TEST_ASSERT_EQUAL_STRING("v0.4.0", m.version);
    TEST_ASSERT_EQUAL_UINT32(SLOT_B, m.slot_size);
}

void test_short_head_is_no_marker() {
    uint8_t img[512];
    image_with(img, sizeof(img), make("standard", "v0.4.0", SLOT_B));
    Marker m;
    TEST_ASSERT_FALSE(read(img, OFFSET + sizeof(Marker) - 1, m));
    TEST_ASSERT_TRUE(read(img, OFFSET + sizeof(Marker), m));
    TEST_ASSERT_FALSE(read(nullptr, 512, m));
}

void test_littlefs_image_is_no_marker() {
    // A littlefs.bin starts with its superblock (revision count, then "littlefs" at offset 8), not 0xE9.
    uint8_t img[512];
    memset(img, 0xFF, sizeof(img));
    memcpy(img + 8, "littlefs", 8);
    Marker m;
    TEST_ASSERT_FALSE(read(img, sizeof(img), m));
    TEST_ASSERT_EQUAL(Verdict::NoMarker, check(make("standard", "v0.4.0", SLOT_B), img, sizeof(img)));
}

void test_unterminated_strings_are_no_marker() {
    uint8_t img[512];
    Marker bad = make("standard", "v0.4.0", SLOT_B);
    memset(bad.edition, 'x', sizeof(bad.edition));
    image_with(img, sizeof(img), bad);
    Marker m;
    TEST_ASSERT_FALSE(read(img, sizeof(img), m));
}

void test_v03_image_has_no_marker() {
    // A v0.3 image is a valid ESP32 image (0xE9) without the marker: refused on layout B.
    uint8_t img[512];
    memset(img, 0, sizeof(img));
    img[0] = 0xE9;
    TEST_ASSERT_EQUAL(Verdict::NoMarker, check(make("standard", "v0.4.0", SLOT_B), img, sizeof(img)));
}

void test_layout_a_image_is_refused() {
    uint8_t img[512];
    image_with(img, sizeof(img), make("standard", "v0.4.0", SLOT_A));
    const Verdict v = check(make("standard", "v0.4.0", SLOT_B), img, sizeof(img));
    TEST_ASSERT_EQUAL(Verdict::WrongLayout, v);
    TEST_ASSERT_FALSE(allowed(v));
}

void test_other_edition() {
    uint8_t img[512];
    image_with(img, sizeof(img), make("lite", "v0.4.0", SLOT_B));
    const Verdict v = check(make("standard", "v0.4.0", SLOT_B), img, sizeof(img));
    TEST_ASSERT_EQUAL(Verdict::OtherEdition, v);
    TEST_ASSERT_TRUE(allowed(v));
}

void test_older_version() {
    uint8_t img[512];
    image_with(img, sizeof(img), make("standard", "v0.4.0", SLOT_B));
    const Verdict v = check(make("standard", "v0.4.1", SLOT_B), img, sizeof(img));
    TEST_ASSERT_EQUAL(Verdict::Older, v);
    TEST_ASSERT_TRUE(allowed(v));
}

void test_same_and_newer_are_ok() {
    uint8_t img[512];
    image_with(img, sizeof(img), make("standard", "v0.4.1", SLOT_B));
    TEST_ASSERT_EQUAL(Verdict::Ok, check(make("standard", "v0.4.1", SLOT_B), img, sizeof(img)));
    TEST_ASSERT_EQUAL(Verdict::Ok, check(make("standard", "v0.4.0", SLOT_B), img, sizeof(img)));
}

void test_reasons_name_the_way_out() {
    TEST_ASSERT_NOT_NULL(strstr(reason(Verdict::NoMarker), "USB"));
    TEST_ASSERT_NOT_NULL(strstr(reason(Verdict::WrongLayout), "USB"));
}

void test_make_truncates_and_terminates() {
    const Marker m = make("averyverylongeditionname", "v10.20.30-rc1-extra", SLOT_B);
    TEST_ASSERT_EQUAL_UINT(sizeof(m.edition) - 1, strlen(m.edition));
    TEST_ASSERT_EQUAL_UINT(sizeof(m.version) - 1, strlen(m.version));
}

void test_head_collects_across_chunks() {
    static uint8_t img[Head::NEED + 100];
    for (size_t i = 0; i < sizeof(img); i++) img[i] = (uint8_t)(i * 7);
    Head h;
    TEST_ASSERT_FALSE(h.full());
    TEST_ASSERT_EQUAL_UINT(100, h.take(img, 100));
    TEST_ASSERT_FALSE(h.full());
    // The next chunk is longer than what is missing: only the missing part is taken.
    TEST_ASSERT_EQUAL_UINT(Head::NEED - 100, h.take(img + 100, Head::NEED));
    TEST_ASSERT_TRUE(h.full());
    TEST_ASSERT_EQUAL_MEMORY(img, h.buf, Head::NEED);
    TEST_ASSERT_EQUAL_UINT(0, h.take(img, 10));  // full: nothing more
}

void test_head_reset() {
    static const uint8_t one[1] = {0xE9};
    Head h;
    h.take(one, 1);
    h.reset();
    TEST_ASSERT_EQUAL_UINT(0, h.n);
}

void test_unattended_takes_only_ok() {
    // Cloud OTA has nobody to ask: another edition or an older version is refused there.
    TEST_ASSERT_TRUE(allowed(Verdict::Ok, false));
    TEST_ASSERT_FALSE(allowed(Verdict::OtherEdition, false));
    TEST_ASSERT_FALSE(allowed(Verdict::Older, false));
    TEST_ASSERT_FALSE(allowed(Verdict::NoMarker, false));
    TEST_ASSERT_TRUE(allowed(Verdict::OtherEdition, true));
}

// A littlefs.bin (web files): its superblock names the file system's size; it must be this partition's.
static void fs_head(uint8_t* b, uint32_t block_size, uint32_t blocks) {
    static const uint8_t first[32] = {0x01, 0x00, 0x00, 0x00, 0xf0, 0x0f, 0xff, 0xf7, 'l', 'i', 't', 't', 'l', 'e', 'f', 's',
                                      0x2f, 0xe0, 0x00, 0x10, 0x01, 0x00, 0x02, 0x00};
    memcpy(b, first, 32);
    memcpy(b + 24, &block_size, 4);
    memcpy(b + 28, &blocks, 4);
}

void test_fs_image_of_this_partition_fits() {
    uint8_t b[32];
    fs_head(b, 0x1000, 0x30);  // layout B: 192 KiB
    TEST_ASSERT_NULL(image_marker::fs_refusal(b, sizeof(b), 0x30000));
}

void test_fs_image_of_layout_a_is_refused() {
    uint8_t b[32];
    fs_head(b, 0x1000, 0x70);  // v0.3's 448 KiB littlefs.bin: would overwrite and break the file system
    TEST_ASSERT_NOT_NULL(image_marker::fs_refusal(b, sizeof(b), 0x30000));
}

void test_fs_refuses_other_files() {
    uint8_t b[64] = {0xE9};  // a firmware.bin
    TEST_ASSERT_NOT_NULL(image_marker::fs_refusal(b, sizeof(b), 0x30000));
    fs_head(b, 0x1000, 0x30);
    TEST_ASSERT_NOT_NULL(image_marker::fs_refusal(b, 20, 0x30000));  // too short to tell
    fs_head(b, 0x800, 0x60);  // same bytes, another block size: not what the firmware mounts
    TEST_ASSERT_NOT_NULL(image_marker::fs_refusal(b, sizeof(b), 0x30000));
}

// A v0.4 image that runs from a slot of another size (layout A's 0x1C0000, after a v0.3 web upload) is on the
// wrong table: the CYD says "install over USB once". An unknown running slot (0) isn't flagged.
void test_runs_on_the_layout_it_was_built_for() {
    TEST_ASSERT_FALSE(image_marker::wrong_layout(0x1E0000, 0x1E0000));
    TEST_ASSERT_TRUE(image_marker::wrong_layout(0x1C0000, 0x1E0000));
    TEST_ASSERT_FALSE(image_marker::wrong_layout(0, 0x1E0000));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_reads_marker_from_head);
    RUN_TEST(test_short_head_is_no_marker);
    RUN_TEST(test_littlefs_image_is_no_marker);
    RUN_TEST(test_unterminated_strings_are_no_marker);
    RUN_TEST(test_v03_image_has_no_marker);
    RUN_TEST(test_layout_a_image_is_refused);
    RUN_TEST(test_other_edition);
    RUN_TEST(test_older_version);
    RUN_TEST(test_same_and_newer_are_ok);
    RUN_TEST(test_reasons_name_the_way_out);
    RUN_TEST(test_make_truncates_and_terminates);
    RUN_TEST(test_head_collects_across_chunks);
    RUN_TEST(test_head_reset);
    RUN_TEST(test_unattended_takes_only_ok);
    RUN_TEST(test_fs_image_of_this_partition_fits);
    RUN_TEST(test_fs_image_of_layout_a_is_refused);
    RUN_TEST(test_fs_refuses_other_files);
    RUN_TEST(test_runs_on_the_layout_it_was_built_for);
    return UNITY_END();
}
