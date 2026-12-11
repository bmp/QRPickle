// The web console's screen data (src/services/web_data_json.h): page ids, and the bounded JSON writer the main loop
// builds each page's answer with (text from the air escaped, a row that doesn't fit dropped whole).
#include <unity.h>
#include <string.h>
#include "../../src/services/web_data_json.h"

using namespace web_data;

void setUp() {}
void tearDown() {}

static void test_page_ids_round_trip() {
    for (uint8_t i = 0; i < (uint8_t)Page::COUNT; i++) {
        Page p;
        TEST_ASSERT_TRUE(page_from(page_id((Page)i), p));
        TEST_ASSERT_EQUAL((int)i, (int)p);
    }
    Page p;
    TEST_ASSERT_TRUE(page_from("spots", p));
    TEST_ASSERT_EQUAL((int)Page::Spots, (int)p);
    TEST_ASSERT_FALSE(page_from("", p));
    TEST_ASSERT_FALSE(page_from("Spots", p));
    TEST_ASSERT_FALSE(page_from("spots2", p));
    TEST_ASSERT_FALSE(page_from(nullptr, p));
}

static void test_string_escaping() {
    char b[128];
    JsonBuf j;
    jb_init(j, b, sizeof b);
    TEST_ASSERT_TRUE(jb_str(j,
                            "a\"b\\c\nd\x01"
                            "e/"));
    TEST_ASSERT_EQUAL_STRING("\"a\\\"b\\\\c\\nd\\u0001e/\"", b);
}

static void test_bad_utf8_replaced() {
    char b[64];
    JsonBuf j;
    jb_init(j, b, sizeof b);
    // A lone continuation byte, a cut 2-byte sequence at the end, then a good "é".
    TEST_ASSERT_TRUE(jb_str(j, "x\x80y\xC3"));
    TEST_ASSERT_EQUAL_STRING("\"x\xEF\xBF\xBDy\xEF\xBF\xBD\"", b);
    jb_init(j, b, sizeof b);
    TEST_ASSERT_TRUE(jb_str(j, "caf\xC3\xA9"));
    TEST_ASSERT_EQUAL_STRING("\"caf\xC3\xA9\"", b);
}

static void test_null_string_is_empty() {
    char b[16];
    JsonBuf j;
    jb_init(j, b, sizeof b);
    TEST_ASSERT_TRUE(jb_str(j, nullptr));
    TEST_ASSERT_EQUAL_STRING("\"\"", b);
}

static void test_numbers() {
    char b[64];
    JsonBuf j;
    jb_init(j, b, sizeof b);
    jb_int(j, -42);
    jb_raw(j, ",");
    jb_num(j, 14074.0, 1);
    jb_raw(j, ",");
    jb_num(j, 0.0 / 0.0, 1);  // NaN: JSON has none, null instead
    TEST_ASSERT_EQUAL_STRING("-42,14074.0,null", b);
}

static void test_row_that_does_not_fit_is_rewound() {
    char b[24];
    JsonBuf j;
    jb_init(j, b, sizeof b);
    jb_raw(j, "[");
    const size_t m = jb_mark(j);
    TEST_ASSERT_TRUE(jb_str(j, "abc"));
    const size_t m2 = jb_mark(j);
    TEST_ASSERT_FALSE(jb_str(j, ",a long text that cannot fit"));
    TEST_ASSERT_TRUE(j.full);
    jb_rewind(j, m2);
    TEST_ASSERT_EQUAL_STRING("[\"abc\"", b);
    jb_rewind(j, m);
    TEST_ASSERT_EQUAL_STRING("[", b);
    TEST_ASSERT_TRUE(j.full);  // stays set: the page says "more"
}

static void test_room_keeps_space_for_the_end() {
    char b[16];
    JsonBuf j;
    jb_init(j, b, sizeof b);
    j.reserve = 4;  // "]}" and the NUL always fit
    jb_raw(j, "{\"r\":[");
    TEST_ASSERT_FALSE(jb_str(j, "123456"));  // 6 + 8 = 14 > 16 - 4
    jb_rewind(j, 6);
    TEST_ASSERT_TRUE(jb_end(j, "]}"));
    TEST_ASSERT_EQUAL_STRING("{\"r\":[]}", b);
}

// The row lists of every page (spots, forecast, PSK, ...): owner report 2026-12-11, the Spots page got
// "Expected double-quoted property name": the list's own "[" was missing once a row was written.
static void rows_of(JsonBuf& j, char* b, size_t n, int count) {
    jb_init(j, b, n);
    JsonRows r{j};
    for (int i = 0; i < count; i++) r.end(r.begin() && jb_int(j, i + 1));
    r.close();
}

static void test_rows_make_a_list_of_lists() {
    char b[32];
    JsonBuf j;
    rows_of(j, b, sizeof b, 0);
    TEST_ASSERT_EQUAL_STRING("[]", b);
    rows_of(j, b, sizeof b, 1);
    TEST_ASSERT_EQUAL_STRING("[[1]]", b);
    rows_of(j, b, sizeof b, 3);
    TEST_ASSERT_EQUAL_STRING("[[1],[2],[3]]", b);
}

static void test_rows_that_do_not_fit_leave_a_valid_list() {
    char b[8];  // room for 7: "[[1],[2" doesn't close
    JsonBuf j;
    rows_of(j, b, sizeof b, 3);
    TEST_ASSERT_EQUAL_STRING("[[1]]", b);
    TEST_ASSERT_TRUE(j.full);
    char c[3];  // not even the first row: an empty list
    rows_of(j, c, sizeof c, 1);
    TEST_ASSERT_EQUAL_STRING("[]", c);
}

// Review 2026-12-11: a page with two lists ("passes" then "events"). When the first fills the buffer, the second
// list's key doesn't fit; the second list must then write nothing (not "[]" after a missing key).
static void test_list_after_a_full_list_is_left_out() {
    char b[16];
    JsonBuf j;
    jb_init(j, b, sizeof b);
    j.reserve = 3;  // room for "]" and "}"
    jb_raw(j, "{\"a\":");
    JsonRows a{j};
    for (int i = 0; i < 9; i++) a.end(a.begin() && jb_int(j, i));
    a.close();
    TEST_ASSERT_TRUE(j.full);
    jb_raw(j, ",\"e\":");
    JsonRows e{j};
    e.end(e.begin() && jb_int(j, 7));
    e.close();
    jb_end(j, "}");
    TEST_ASSERT_EQUAL_STRING("{\"a\":[[0]]}", b);
}

// Once something didn't fit, nothing after it is written either: a short key can't land after a long value that
// was left out.
static void test_nothing_is_written_after_the_buffer_is_full() {
    char b[8];
    JsonBuf j;
    jb_init(j, b, sizeof b);
    jb_raw(j, "[1");
    TEST_ASSERT_FALSE(jb_raw(j, ",123456"));
    TEST_ASSERT_FALSE(jb_raw(j, ",2"));
    TEST_ASSERT_TRUE(jb_end(j, "]"));
    TEST_ASSERT_EQUAL_STRING("[1]", b);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_page_ids_round_trip);
    RUN_TEST(test_string_escaping);
    RUN_TEST(test_bad_utf8_replaced);
    RUN_TEST(test_null_string_is_empty);
    RUN_TEST(test_numbers);
    RUN_TEST(test_row_that_does_not_fit_is_rewound);
    RUN_TEST(test_room_keeps_space_for_the_end);
    RUN_TEST(test_rows_make_a_list_of_lists);
    RUN_TEST(test_rows_that_do_not_fit_leave_a_valid_list);
    RUN_TEST(test_list_after_a_full_list_is_left_out);
    RUN_TEST(test_nothing_is_written_after_the_buffer_is_full);
    return UNITY_END();
}
