// The web console's screen data (src/services/web_data_json.h): page ids, and the bounded JSON writer the main loop
// builds each page's answer with (text from the air escaped, a row that doesn't fit dropped whole).
#include <unity.h>
#include <string.h>
#include "../../src/services/web_data_json.h"
#include "../../src/services/web_slots.h"
#include "../../src/hw/sensor_history.h"

using namespace web_data;

// The Weather page's 12 h of sensor readings (src/hw/sensor_history.h).
void test_sensor_history_ring() {
    using namespace sensor_history;
    static Ring r;
    TEST_ASSERT_TRUE(r.due(0));
    r.add(1000, 25.34f, 57.06f, 913.25f);
    TEST_ASSERT_EQUAL(1, r.count);
    TEST_ASSERT_EQUAL_INT16(253, r.at(0).t10);
    TEST_ASSERT_EQUAL_UINT16(571, r.at(0).h10);
    TEST_ASSERT_EQUAL_UINT16(9133, r.at(0).p10);
    TEST_ASSERT_FALSE(r.due(1000 + STEP_MS - 1));
    TEST_ASSERT_TRUE(r.due(1000 + STEP_MS));
    r.add(1000 + STEP_MS + 9000, -3.26f, 101.0f, 1000.0f);  // read 9 s after the step: kept on the grid
    TEST_ASSERT_EQUAL_UINT32(1000 + STEP_MS, r.last_ms);
    TEST_ASSERT_EQUAL_INT16(-33, r.at(1).t10);  // rounded away from zero
    TEST_ASSERT_EQUAL_UINT16(1000, r.at(1).h10);  // clamped to 100 %
    // Three steps without a reading: two empty slots, then the reading.
    r.add(1000 + 4 * STEP_MS, 20.0f, 50.0f, 900.0f);
    TEST_ASSERT_EQUAL(5, r.count);
    TEST_ASSERT_EQUAL_INT16(NONE, r.at(2).t10);
    TEST_ASSERT_EQUAL_INT16(NONE, r.at(3).t10);
    TEST_ASSERT_EQUAL_INT16(200, r.at(4).t10);
    // A full ring and more: the oldest drop out, the newest is last.
    for (int i = 0; i < N + 10; i++) r.add(1000 + (5 + i) * STEP_MS, (float)i / 10.0f, 40.0f, 910.0f);
    TEST_ASSERT_EQUAL(N, r.count);
    TEST_ASSERT_EQUAL_INT16(10, r.at(0).t10);
    TEST_ASSERT_EQUAL_INT16(N + 9, r.at(N - 1).t10);
    // A gap longer than the ring: one full ring of empty slots at most, then the reading.
    r.add(r.last_ms + 500 * STEP_MS, 30.0f, 40.0f, 910.0f);
    TEST_ASSERT_EQUAL_INT16(NONE, r.at(0).t10);
    TEST_ASSERT_EQUAL_INT16(300, r.at(N - 1).t10);
    // millis() wraps: still one step later.
    Ring w;
    w.add(0xFFFFFFFFUL - 1000, 1.0f, 1.0f, 1.0f);
    TEST_ASSERT_FALSE(w.due(100));
    TEST_ASSERT_TRUE(w.due(STEP_MS));
}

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

// At most N requests at once (each costs 10-25 KB of heap until it is sent; six at once ran the CYD out of memory,
// 2026-12-11). A slot frees when its request ends; one held past STALE_MS frees itself (a lost callback can't lock
// the console out), and that request's late end can't free the slot's next holder.
void test_slots_cap_requests() {
    web_slots::Slots<3> s;
    const int a = s.take(0), b = s.take(1), c = s.take(2);
    TEST_ASSERT_TRUE(a >= 0 && b >= 0 && c >= 0);
    TEST_ASSERT_EQUAL_INT(-1, s.take(3));
    TEST_ASSERT_EQUAL_INT(3, s.busy(3));
    s.give(b);
    TEST_ASSERT_EQUAL_INT(2, s.busy(4));
    TEST_ASSERT_TRUE(s.take(4) >= 0);
    TEST_ASSERT_EQUAL_INT(-1, s.take(5));
}

void test_stale_slot_frees_itself() {
    web_slots::Slots<1> s;
    const int old = s.take(1000);
    TEST_ASSERT_EQUAL_INT(-1, s.take(1000 + web_slots::STALE_MS - 1));
    const int now = s.take(1000 + web_slots::STALE_MS);
    TEST_ASSERT_TRUE(now >= 0);
    s.give(old);  // the stale request ends late: the new holder keeps its slot
    TEST_ASSERT_EQUAL_INT(-1, s.take(1000 + web_slots::STALE_MS + 1));
    s.give(now);
    TEST_ASSERT_TRUE(s.take(1000 + web_slots::STALE_MS + 2) >= 0);
}

void test_give_twice_or_unknown_is_harmless() {
    web_slots::Slots<2> s;
    const int a = s.take(0);
    s.give(a);
    s.give(a);
    s.give(-1);
    s.give(12345);
    TEST_ASSERT_EQUAL_INT(0, s.busy(1));
    TEST_ASSERT_TRUE(s.take(1) >= 0 && s.take(1) >= 0);
    TEST_ASSERT_EQUAL_INT(-1, s.take(1));
}

void test_millis_wrap() {
    web_slots::Slots<1> s;
    const uint32_t t = 0xFFFFFFF0u;
    s.take(t);
    TEST_ASSERT_EQUAL_INT(-1, s.take(t + 100));  // wrapped past 0: not stale
    TEST_ASSERT_TRUE(s.take(t + web_slots::STALE_MS) >= 0);
}

// Large responses (~25 KB of heap each while they are sent: three app.js at once left 5 KB) go one at a time.
void test_large_responses() {
    TEST_ASSERT_TRUE(web_slots::large("/app.js"));
    TEST_ASSERT_TRUE(web_slots::large("/api/logos/get"));
    TEST_ASSERT_TRUE(web_slots::large("/api/sd/file"));
    TEST_ASSERT_FALSE(web_slots::large("/boards.json"));  // 1-3 KB: v0.3.9's console loads them with app.js
    TEST_ASSERT_FALSE(web_slots::large("/board_report.js"));
    TEST_ASSERT_FALSE(web_slots::large("/"));
    TEST_ASSERT_FALSE(web_slots::large("/api/status"));
    TEST_ASSERT_FALSE(web_slots::large("/api/sd/list"));
    TEST_ASSERT_FALSE(web_slots::large("/api/screenshot"));  // one at a time by itself (web_shot)
    TEST_ASSERT_FALSE(web_slots::large(nullptr));
}

// The cap counts the API and large files; small static files (v0.3.9's console loads five at once) pass freely.
void test_counted_requests() {
    TEST_ASSERT_TRUE(web_slots::counted("/api/status"));
    TEST_ASSERT_TRUE(web_slots::counted("/api/screenshot"));
    TEST_ASSERT_TRUE(web_slots::counted("/app.js"));
    TEST_ASSERT_FALSE(web_slots::counted("/"));
    TEST_ASSERT_FALSE(web_slots::counted("/style.css"));
    TEST_ASSERT_FALSE(web_slots::counted("/busy_retry.js"));
    TEST_ASSERT_FALSE(web_slots::counted("/board_report.js"));
    TEST_ASSERT_FALSE(web_slots::counted(nullptr));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_page_ids_round_trip);
    RUN_TEST(test_slots_cap_requests);
    RUN_TEST(test_stale_slot_frees_itself);
    RUN_TEST(test_give_twice_or_unknown_is_harmless);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_large_responses);
    RUN_TEST(test_counted_requests);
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
    RUN_TEST(test_sensor_history_ring);
    return UNITY_END();
}
