#pragma once
// PSKReporter (v0.3.5): real lines of a reply (2026-12-03, a station on 15 m FT8).
#include <unity.h>
#include "../../src/services/psk_parse.h"

static void test_psk_report_line() {
    services::psk::Report r;
    TEST_ASSERT_TRUE(services::psk::parse_line(
        R"(  <receptionReport receiverCallsign="EA8DHH" receiverLocator="IL18vl" senderCallsign="IZ3XAN" senderLocator="JN55TC" frequency="21074658" flowStartSeconds="1796318009" mode="FT8" isSender="1" receiverRegion="Canary Islands" receiverDXCC="Canary Islands" receiverDXCCCode="EA8" sNR="-20" />)",
        r));
    TEST_ASSERT_EQUAL_STRING("EA8DHH", r.call);
    TEST_ASSERT_EQUAL_STRING("IL18vl", r.grid);
    TEST_ASSERT_EQUAL_UINT32(21074658u, r.freq_hz);
    TEST_ASSERT_EQUAL_STRING("15m", services::psk::band(r.freq_hz));
    TEST_ASSERT_EQUAL_STRING("FT8", r.mode);
    TEST_ASSERT_TRUE(r.has_snr);
    TEST_ASSERT_EQUAL_INT8(-20, r.snr);
    TEST_ASSERT_EQUAL_UINT32(1796318009u, r.t);
    TEST_ASSERT_EQUAL_STRING("EA8", r.dxcc);
    // An 8-character locator is cut to 6; a region with an entity doesn't disturb the rest.
    TEST_ASSERT_TRUE(services::psk::parse_line(
        R"(  <receptionReport receiverCallsign="PI4DX" receiverLocator="JO21aj13" senderCallsign="IZ3XAN" senderLocator="JN55TC" frequency="21074559" flowStartSeconds="1796317827" mode="FT8" isSender="1" receiverRegion="Provincia di Forl&#236;-Cesena, Emilia-Romagna" receiverDXCC="Netherlands" receiverDXCCCode="PA" sNR="-10" />)",
        r));
    TEST_ASSERT_EQUAL_STRING("JO21aj", r.grid);
    TEST_ASSERT_EQUAL_STRING("PA", r.dxcc);
    TEST_ASSERT_EQUAL_INT8(-10, r.snr);
}

static void test_psk_other_lines_and_missing_fields() {
    services::psk::Report r;
    TEST_ASSERT_FALSE(services::psk::parse_line("  <lastSequenceNumber value=\"75526170645\"/>", r));
    TEST_ASSERT_FALSE(services::psk::parse_line("<receptionReports >", r));
    TEST_ASSERT_FALSE(services::psk::parse_line(nullptr, r));
    TEST_ASSERT_FALSE(services::psk::parse_line(R"(<receptionReport receiverLocator="IL18vl" flowStartSeconds="1796318009" />)", r));
    // No SNR, no locator (some receivers send neither); a cut-off line (no closing quote) gives no time.
    TEST_ASSERT_TRUE(services::psk::parse_line(R"(<receptionReport receiverCallsign="K1ABC" frequency="14074000" flowStartSeconds="1796318009" mode="FT4" />)", r));
    TEST_ASSERT_FALSE(r.has_snr);
    TEST_ASSERT_EQUAL_STRING("", r.grid);
    TEST_ASSERT_FALSE(services::psk::parse_line(R"(<receptionReport receiverCallsign="K1ABC" flowStartSeconds="17963)", r));
    // "mode" must not match inside another attribute's name.
    TEST_ASSERT_TRUE(services::psk::parse_line(R"(<receptionReport receiverCallsign="K1ABC" xmode="X" flowStartSeconds="1" mode="JS8" />)", r));
    TEST_ASSERT_EQUAL_STRING("JS8", r.mode);
    TEST_ASSERT_EQUAL_STRING("", services::psk::band(13000000));
    TEST_ASSERT_EQUAL_STRING("2m", services::psk::band(144174000));
}

// The reply is complete only when its closing tag arrives (review 2026-12-10): a reset ends the connection early,
// and a proxy may close it without TLS's close message.
static void test_psk_reply_end() {
    TEST_ASSERT_TRUE(services::psk::is_reply_end("</receptionReports>"));
    TEST_ASSERT_TRUE(services::psk::is_reply_end("</receptionReports>\r"));
    TEST_ASSERT_TRUE(services::psk::is_reply_end("  </receptionReports>  "));
    // An empty reply may close its root at once.
    TEST_ASSERT_TRUE(services::psk::is_reply_end("<receptionReports currentSeconds=\"1796318009\"/>"));
    TEST_ASSERT_TRUE(services::psk::is_reply_end("<receptionReports />\r"));
    TEST_ASSERT_FALSE(services::psk::is_reply_end("<receptionReports >"));  // the opening tag
    TEST_ASSERT_FALSE(services::psk::is_reply_end("<receptionReports currentSeconds=\"1796318009\">"));
    // A report ends with "/>" too.
    TEST_ASSERT_FALSE(services::psk::is_reply_end(
        R"(  <receptionReport receiverCallsign="EA8DHH" receiverLocator="IL18vl" flowStartSeconds="1796318009" mode="FT8" />)"));
    TEST_ASSERT_FALSE(services::psk::is_reply_end("  <lastSequenceNumber value=\"75526170645\"/>"));
    TEST_ASSERT_FALSE(services::psk::is_reply_end("</receptionRepor"));  // cut off
    TEST_ASSERT_FALSE(services::psk::is_reply_end(""));
    TEST_ASSERT_FALSE(services::psk::is_reply_end(nullptr));
    // XML allows a space before the closing tag's '>' (the opening tag has one: "<receptionReports >").
    TEST_ASSERT_TRUE(services::psk::is_reply_end("</receptionReports >"));
    TEST_ASSERT_TRUE(services::psk::is_reply_end("</receptionReports\t>\r"));
    TEST_ASSERT_FALSE(services::psk::is_reply_end("</receptionReportsX>"));  // another name
    TEST_ASSERT_FALSE(services::psk::is_reply_end("<receptionReportsX/>"));
    // The root closes at its own '>', not at the line's end: a child on the same line doesn't end the reply.
    TEST_ASSERT_FALSE(services::psk::is_reply_end("<receptionReports currentSeconds=\"1\"><lastSequenceNumber value=\"7\"/>"));
    // A report sharing the closing tag's line: the reply ends there (the reader parses the report first).
    TEST_ASSERT_TRUE(services::psk::is_reply_end(R"(<receptionReport receiverCallsign="K1ABC" flowStartSeconds="1" /></receptionReports>)"));
}

static void test_psk_countries() {
    char seen[4][6];
    size_t n = 0;
    for (const char* c : {"EA8", "PA", "EA8", "", "I", "DL", "G"}) n = services::psk::count_country(seen, n, 4, c);
    TEST_ASSERT_EQUAL_size_t(4, n);  // EA8, PA, I, DL (G past the limit)
}
