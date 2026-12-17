// Setup over USB: the line protocol (services/setup_serial_proto). Page -> board lines start
// with "QRPSETUP "; the board answers READY, ACK or ERR and hands over the JSON on APPLY.
#include <unity.h>
#include <string.h>
#include "../../src/services/setup_serial_proto.h"

using namespace services::setup_proto;

void setUp() {}
void tearDown() {}

static void expect_reply(const Result& r, const char* text) {
    TEST_ASSERT_EQUAL_INT((int)Act::Reply, (int)r.act);
    TEST_ASSERT_EQUAL_STRING(text, r.reply);
}

void test_hello_gets_ready() {
    Proto p;
    expect_reply(p.line("QRPSETUP HELLO", 0), "QRPSETUP READY");
}

void test_chunks_in_order_give_the_json() {
    Proto p;
    expect_reply(p.line("QRPSETUP BEGIN 10", 0), "QRPSETUP ACK BEGIN");
    expect_reply(p.line("QRPSETUP DATA 0 {\"a\":", 10), "QRPSETUP ACK 0");
    expect_reply(p.line("QRPSETUP DATA 1 \"bc\"}", 20), "QRPSETUP ACK 1");
    const Result r = p.line("QRPSETUP APPLY", 30);
    TEST_ASSERT_EQUAL_INT((int)Act::Apply, (int)r.act);
    TEST_ASSERT_EQUAL_size_t(10, r.json_len);
    TEST_ASSERT_EQUAL_MEMORY("{\"a\":\"bc\"}", r.json, 10);
    TEST_ASSERT_EQUAL_INT('\0', r.json[10]);  // terminated for deserializeJson
    p.done();
    expect_reply(p.line("QRPSETUP BEGIN 2", 40), "QRPSETUP ACK BEGIN");  // a new transfer works
}

void test_data_spaces_are_kept() {
    Proto p;
    p.line("QRPSETUP BEGIN 8", 0);
    p.line("QRPSETUP DATA 0 {\"a\": ", 0);  // the text is everything after "<seq> ", spaces too
    p.line("QRPSETUP DATA 1 1}", 0);
    expect_reply(p.line("QRPSETUP DATA 2 ", 0), "QRPSETUP ACK 2");  // an empty chunk adds nothing
    const Result r = p.line("QRPSETUP APPLY", 0);
    TEST_ASSERT_EQUAL_INT((int)Act::Apply, (int)r.act);
    TEST_ASSERT_EQUAL_MEMORY("{\"a\": 1}", r.json, 8);
}

void test_order_errors() {
    Proto p;
    expect_reply(p.line("QRPSETUP DATA 0 x", 0), "QRPSETUP ERR seq");  // no BEGIN
    expect_reply(p.line("QRPSETUP APPLY", 0), "QRPSETUP ERR seq");
    p.line("QRPSETUP BEGIN 4", 0);
    expect_reply(p.line("QRPSETUP DATA 1 ab", 0), "QRPSETUP ERR seq");  // skipped 0
    expect_reply(p.line("QRPSETUP DATA 0 ab", 0), "QRPSETUP ERR seq");  // the transfer was reset
}

void test_length_errors() {
    Proto p;
    expect_reply(p.line("QRPSETUP BEGIN 2000", 0), "QRPSETUP ERR length");
    expect_reply(p.line("QRPSETUP BEGIN 0", 0), "QRPSETUP ERR length");
    p.line("QRPSETUP BEGIN 3", 0);
    expect_reply(p.line("QRPSETUP DATA 0 abcd", 0), "QRPSETUP ERR length");  // more than announced
    p.line("QRPSETUP BEGIN 5", 0);
    p.line("QRPSETUP DATA 0 abc", 0);
    expect_reply(p.line("QRPSETUP APPLY", 0), "QRPSETUP ERR length");  // fewer than announced
    char big[200] = "QRPSETUP DATA 0 ";
    memset(big + strlen(big), 'x', 161);
    p.line("QRPSETUP BEGIN 500", 0);
    expect_reply(p.line(big, 0), "QRPSETUP ERR length");  // a chunk over 160 B
}

void test_other_lines_are_ignored() {
    Proto p;
    TEST_ASSERT_EQUAL_INT((int)Act::None, (int)p.line("[Wi-Fi] Disconnected", 0).act);
    TEST_ASSERT_EQUAL_INT((int)Act::None, (int)p.line("QRPSETUPX HELLO", 0).act);
    TEST_ASSERT_EQUAL_INT((int)Act::None, (int)p.line("", 0).act);
    TEST_ASSERT_EQUAL_INT((int)Act::None, (int)p.line(nullptr, 0).act);
    expect_reply(p.line("QRPSETUP NOPE", 0), "QRPSETUP ERR command");
}

void test_timeout_frees_the_transfer() {
    Proto p;
    p.line("QRPSETUP BEGIN 10", 1000);
    p.line("QRPSETUP DATA 0 abc", 5000);
    TEST_ASSERT_EQUAL_INT((int)Act::None, (int)p.tick(14000).act);  // 9 s since the last line
    expect_reply(p.tick(15100), "QRPSETUP ERR timeout");
    TEST_ASSERT_EQUAL_INT((int)Act::None, (int)p.tick(30000).act);  // reported once
    expect_reply(p.line("QRPSETUP DATA 1 de", 31000), "QRPSETUP ERR seq");
}

// v0.3.2: the page asks what the board detected (Set up over USB shows it and fills the report).
void test_info_command() {
    Proto p;
    const Result r = p.line("QRPSETUP INFO", 0);
    TEST_ASSERT_EQUAL_INT((int)Act::Info, (int)r.act);
    // Not in the middle of a transfer: the JSON would be lost.
    expect_reply(p.line("QRPSETUP BEGIN 10", 10), "QRPSETUP ACK BEGIN");
    expect_reply(p.line("QRPSETUP INFO", 20), "QRPSETUP ERR seq");
}

// v0.3.4 board check (owner 2026-12-03): the page drives the backlight, the test pattern in one of four
// orientations, the touch readout and saves the orientation. Values out of range are refused, not clamped.
static void expect_test(const Result& r, Test kind, int value) {
    TEST_ASSERT_EQUAL_INT((int)Act::Test, (int)r.act);
    TEST_ASSERT_EQUAL_INT((int)kind, (int)r.test);
    TEST_ASSERT_EQUAL_INT(value, r.value);
}

void test_board_check_commands() {
    Proto p;
    expect_test(p.line("QRPSETUP TEST BL 0", 0), Test::Backlight, 0);
    expect_test(p.line("QRPSETUP TEST BL 255", 0), Test::Backlight, 255);
    expect_test(p.line("QRPSETUP TEST PATTERN 3", 0), Test::Pattern, 3);
    expect_test(p.line("QRPSETUP TEST PATTERN OFF", 0), Test::Pattern, -1);
    expect_test(p.line("QRPSETUP TEST TOUCH ON", 0), Test::Touch, 1);
    expect_test(p.line("QRPSETUP TEST TOUCH OFF", 0), Test::Touch, 0);
    expect_test(p.line("QRPSETUP TEST ORIENT 2", 0), Test::SaveOrient, 2);
    expect_test(p.line("QRPSETUP TEST COLOURS 1", 0), Test::Colours, 1);
    expect_test(p.line("QRPSETUP TEST COLOURS OFF", 0), Test::Colours, -1);
    expect_test(p.line("QRPSETUP TEST COLOURFIX 3", 0), Test::SaveColours, 3);
    expect_test(p.line("QRPSETUP TEST LED R", 0), Test::Led, 0);
    expect_test(p.line("QRPSETUP TEST LED G", 0), Test::Led, 1);
    expect_test(p.line("QRPSETUP TEST LED B", 0), Test::Led, 2);
    expect_test(p.line("QRPSETUP TEST LED OFF", 0), Test::Led, -1);
    expect_test(p.line("QRPSETUP TEST TOUCHCAL", 0), Test::TouchCal, 1);
    expect_test(p.line("QRPSETUP TEST TOUCHRESET", 0), Test::TouchCal, 0);
    const char* bad[] = {"QRPSETUP TEST BL 256", "QRPSETUP TEST BL -1", "QRPSETUP TEST BL", "QRPSETUP TEST BL 9x",
                         "QRPSETUP TEST PATTERN 4", "QRPSETUP TEST PATTERN", "QRPSETUP TEST TOUCH MAYBE",
                         "QRPSETUP TEST ORIENT 7", "QRPSETUP TEST", "QRPSETUP TEST LED 1", "QRPSETUP TEST LED W", "QRPSETUP TEST TOUCHCAL 1",
                         "QRPSETUP TEST COLOURS 4", "QRPSETUP TEST COLOURFIX", "QRPSETUP TEST COLOURFIX 9"};
    for (const char* b : bad) expect_reply(p.line(b, 0), "QRPSETUP ERR command");
    // not in the middle of a settings transfer
    expect_reply(p.line("QRPSETUP BEGIN 10", 10), "QRPSETUP ACK BEGIN");
    expect_reply(p.line("QRPSETUP TEST BL 10", 20), "QRPSETUP ERR seq");
}

// v0.3.7 backups over USB: EXPORT streams the board's backup; PUT <kind> [name] <bytes>, DATA lines, COMMIT
// writes one part (settings, secrets, a profile, a logo). Up to MAX_PUT bytes, so a logo's base64 fits.
void test_export_command() {
    Proto p;
    TEST_ASSERT_EQUAL_INT((int)Act::Export, (int)p.line("QRPSETUP EXPORT", 0).act);
    expect_reply(p.line("QRPSETUP PUT SETTINGS 10", 10), "QRPSETUP ACK PUT");
    expect_reply(p.line("QRPSETUP EXPORT", 20), "QRPSETUP ERR seq");  // not mid-transfer
}

void test_put_settings_flow() {
    Proto p;
    expect_reply(p.line("QRPSETUP PUT SETTINGS 10", 0), "QRPSETUP ACK PUT");
    expect_reply(p.line("QRPSETUP DATA 0 {\"a\":", 10), "QRPSETUP ACK 0");
    expect_reply(p.line("QRPSETUP DATA 1 \"bc\"}", 20), "QRPSETUP ACK 1");
    expect_reply(p.line("QRPSETUP APPLY", 25), "QRPSETUP ERR seq");  // a PUT ends with COMMIT
    expect_reply(p.line("QRPSETUP PUT SETTINGS 10", 26), "QRPSETUP ACK PUT");
    p.line("QRPSETUP DATA 0 {\"a\":\"bc\"}", 27);
    const Result r = p.line("QRPSETUP COMMIT", 30);
    TEST_ASSERT_EQUAL_INT((int)Act::Put, (int)r.act);
    TEST_ASSERT_EQUAL_INT((int)Kind::Settings, (int)r.kind);
    TEST_ASSERT_EQUAL_size_t(10, r.json_len);
    TEST_ASSERT_EQUAL_MEMORY("{\"a\":\"bc\"}", r.json, 10);
    TEST_ASSERT_EQUAL_INT('\0', r.json[10]);
    p.done();
    // COMMIT after a settings BEGIN, or with nothing announced: refused
    p.line("QRPSETUP BEGIN 2", 40);
    p.line("QRPSETUP DATA 0 {}", 41);
    expect_reply(p.line("QRPSETUP COMMIT", 42), "QRPSETUP ERR seq");
    expect_reply(p.line("QRPSETUP COMMIT", 43), "QRPSETUP ERR seq");
    // the other kinds
    p.line("QRPSETUP PUT PROFILE Field_Ops 2", 60);
    p.line("QRPSETUP DATA 0 {}", 61);
    const Result pr = p.line("QRPSETUP COMMIT", 62);
    TEST_ASSERT_EQUAL_INT((int)Kind::Profile, (int)pr.kind);
    TEST_ASSERT_EQUAL_STRING("Field_Ops", pr.name);
    p.done();
}

void test_put_too_big() {
    Proto p;
    expect_reply(p.line("QRPSETUP PUT SETTINGS 16385", 0), "QRPSETUP ERR length");
    expect_reply(p.line("QRPSETUP PUT SETTINGS 0", 0), "QRPSETUP ERR length");
    expect_reply(p.line("QRPSETUP PUT SETTINGS 16384", 0), "QRPSETUP ACK PUT");
    p.done();
}

void test_put_bad_kind() {
    Proto p;
    const char* bad[] = {"QRPSETUP PUT", "QRPSETUP PUT WIFI 10", "QRPSETUP PUT SETTINGS", "QRPSETUP PUT SETTINGS x",
                         "QRPSETUP PUT settings 10", "QRPSETUP PUT SETTINGS 10 11",
                         "QRPSETUP PUT SECRETS 10"};  // the secrets go with the settings (one staged change)
    for (const char* b : bad) expect_reply(p.line(b, 0), "QRPSETUP ERR command");
}

void test_put_profile_bad_name() {
    Proto p;
    expect_reply(p.line("QRPSETUP PUT PROFILE 10", 0), "QRPSETUP ERR name");  // no name
    expect_reply(p.line("QRPSETUP PUT PROFILE ABCDEFGHIJKLMNOPQRSTUVWXY 10", 0), "QRPSETUP ERR name");  // 25 characters
    expect_reply(p.line("QRPSETUP PUT PROFILE ABCDEFGHIJKLMNOPQRSTUVWX 10", 0), "QRPSETUP ACK PUT");  // 24
    p.done();
}

void test_put_logo_side() {
    Proto p;
    expect_reply(p.line("QRPSETUP PUT LOGO left 10", 0), "QRPSETUP ACK PUT");
    p.done();
    expect_reply(p.line("QRPSETUP PUT LOGO right 2", 0), "QRPSETUP ACK PUT");
    p.line("QRPSETUP DATA 0 QQ", 1);
    const Result r = p.line("QRPSETUP COMMIT", 2);
    TEST_ASSERT_EQUAL_INT((int)Kind::Logo, (int)r.kind);
    TEST_ASSERT_EQUAL_STRING("right", r.name);
    p.done();
    expect_reply(p.line("QRPSETUP PUT LOGO middle 10", 0), "QRPSETUP ERR name");
    expect_reply(p.line("QRPSETUP PUT LOGO 10", 0), "QRPSETUP ERR name");
}

// The export's END line carries the CRC-32 (IEEE, as zlib and the page's check) of the JSON text.
void test_crc32() {
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc32(0, "123456789", 9));
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc32(crc32(0, "1234", 4), "56789", 5));  // in pieces
    TEST_ASSERT_EQUAL_HEX32(0u, crc32(0, "", 0));
}

// A download holds the memory: PUT is refused before its buffer is allocated (the page asks again).
void test_put_busy() {
    Proto p;
    expect_reply(p.line("QRPSETUP PUT LOGO left 14000", 0, true), "QRPSETUP ERR busy");
    expect_reply(p.line("QRPSETUP DATA 0 abc", 1), "QRPSETUP ERR seq");  // nothing was started
    expect_reply(p.line("QRPSETUP PUT LOGO left 10", 2, false), "QRPSETUP ACK PUT");
    p.done();
    expect_reply(p.line("QRPSETUP HELLO", 3, true), "QRPSETUP READY");  // other lines aren't affected
}

void test_put_timeout() {
    Proto p;
    p.line("QRPSETUP PUT PROFILE Home 10", 1000);
    p.line("QRPSETUP DATA 0 abc", 2000);
    expect_reply(p.tick(12100), "QRPSETUP ERR timeout");
    expect_reply(p.line("QRPSETUP COMMIT", 13000), "QRPSETUP ERR seq");  // the transfer is gone
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_hello_gets_ready);
    RUN_TEST(test_chunks_in_order_give_the_json);
    RUN_TEST(test_data_spaces_are_kept);
    RUN_TEST(test_order_errors);
    RUN_TEST(test_length_errors);
    RUN_TEST(test_other_lines_are_ignored);
    RUN_TEST(test_timeout_frees_the_transfer);
    RUN_TEST(test_info_command);
    RUN_TEST(test_board_check_commands);
    RUN_TEST(test_export_command);
    RUN_TEST(test_put_settings_flow);
    RUN_TEST(test_put_too_big);
    RUN_TEST(test_put_bad_kind);
    RUN_TEST(test_put_profile_bad_name);
    RUN_TEST(test_put_logo_side);
    RUN_TEST(test_put_timeout);
    RUN_TEST(test_put_busy);
    RUN_TEST(test_crc32);
    return UNITY_END();
}
