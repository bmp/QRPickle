#pragma once
// HamAlert telnet spots in JSON (set/json; owner 2026-12-03). Field names from HamAlert's published spot
// examples (docs/TASKS.md v0.3.3: confirm on the first real spot); numbers may come as text.
#include <unity.h>
#include <string.h>
#include "../../src/services/hamalert_parse.h"

inline void test_hamalert_json_sota_spot() {
    services::hamalert::JsonSpot s;
    const char* j =
        "{\"fullCallsign\":\"W4ABC/P\",\"callsign\":\"W4ABC\",\"frequency\":\"14.0620\",\"band\":\"20m\","
        "\"mode\":\"cw\",\"time\":\"15:53\",\"dxcc\":291,\"entity\":\"United States of America\",\"cq\":\"4\","
        "\"continent\":\"NA\",\"summitRef\":\"W4C/CM-148\",\"summitName\":\"Mount Mitchell\",\"source\":\"sotawatch\"}";
    TEST_ASSERT_TRUE(services::hamalert::parse_json_spot(j, s));
    TEST_ASSERT_EQUAL_STRING("W4ABC/P", s.call);
    TEST_ASSERT_EQUAL_STRING("14.0620", s.freq);
    TEST_ASSERT_EQUAL_STRING("CW", s.mode);
    TEST_ASSERT_EQUAL_STRING("15:53", s.time);
    TEST_ASSERT_EQUAL_STRING("SOTA", s.type);
    TEST_ASSERT_EQUAL_STRING("W4C/CM-148 Mount Mitchell", s.info);
    TEST_ASSERT_EQUAL(4, s.cq);
}

inline void test_hamalert_json_dx_and_pota() {
    services::hamalert::JsonSpot s;
    // dxcc as text, cq as a number, no reference: a DX spot named by its country
    TEST_ASSERT_TRUE(services::hamalert::parse_json_spot(
        "{\"callsign\":\"VK9DX\",\"frequency\":3.505,\"mode\":\"cw\",\"time\":\"18:02\",\"dxcc\":\"147\","
        "\"entity\":\"Lord Howe Island\",\"cq\":30,\"comment\":\"up 1\",\"source\":\"cluster\"}",
        s));
    TEST_ASSERT_EQUAL_STRING("VK9DX", s.call);
    TEST_ASSERT_EQUAL_STRING("3.505", s.freq);
    TEST_ASSERT_EQUAL_STRING("DXCC", s.type);
    TEST_ASSERT_EQUAL_STRING("Lord Howe Island", s.info);
    TEST_ASSERT_EQUAL(30, s.cq);
    // POTA from the source
    TEST_ASSERT_TRUE(services::hamalert::parse_json_spot(
        "{\"callsign\":\"K4ABC\",\"frequency\":\"14.285\",\"mode\":\"ssb\",\"time\":\"19:04\",\"cq\":\"5\","
        "\"source\":\"pota\",\"comment\":\"US-1234 Shenandoah\"}",
        s));
    TEST_ASSERT_EQUAL_STRING("POTA", s.type);
    TEST_ASSERT_EQUAL_STRING("US-1234 Shenandoah", s.info);
    TEST_ASSERT_EQUAL_STRING("SSB", s.mode);
    // HamAlert's published POTA samples carry the park in wwffRef/wwffName with source "pota": POTA, not
    // WWFF (review 2026-12-03; confirm on a real alert).
    TEST_ASSERT_TRUE(services::hamalert::parse_json_spot(
        "{\"fullCallsign\":\"K4ABC\",\"callsign\":\"K4ABC\",\"frequency\":\"14.285\",\"mode\":\"ssb\","
        "\"wwffRef\":\"US-2838\",\"wwffName\":\"Pisgah National Forest\",\"source\":\"pota\"}",
        s));
    TEST_ASSERT_EQUAL_STRING("POTA", s.type);
    TEST_ASSERT_EQUAL_STRING("US-2838 Pisgah National Forest", s.info);
    TEST_ASSERT_TRUE(services::hamalert::parse_json_spot(
        "{\"callsign\":\"DL1ABC\",\"wwffRef\":\"DLFF-0001\",\"wwffName\":\"Nationalpark\",\"source\":\"wwff\"}", s));
    TEST_ASSERT_EQUAL_STRING("WWFF", s.type);
    TEST_ASSERT_EQUAL_STRING("DLFF-0001 Nationalpark", s.info);
}

inline void test_hamalert_json_rejects_junk() {
    services::hamalert::JsonSpot s;
    TEST_ASSERT_FALSE(services::hamalert::parse_json_spot("", s));
    TEST_ASSERT_FALSE(services::hamalert::parse_json_spot("DX de W1AW: 14025.0 K1ABC CW 1200Z", s));
    TEST_ASSERT_FALSE(services::hamalert::parse_json_spot("{\"callsign\":\"K1A\"", s));  // cut off
    TEST_ASSERT_FALSE(services::hamalert::parse_json_spot("{\"frequency\":\"14.0\"}", s));  // no callsign
    TEST_ASSERT_TRUE(services::hamalert::parse_json_spot("{\"fullCallsign\":\"\",\"callsign\":\"K1A\"}", s));
    TEST_ASSERT_EQUAL_STRING("K1A", s.call);  // an empty fullCallsign falls back to callsign
    TEST_ASSERT_FALSE(services::hamalert::parse_json_spot("{\"fullCallsign\":\"\",\"callsign\":\"\"}", s));
    TEST_ASSERT_TRUE(services::hamalert::parse_json_spot("{\"callsign\":\"K1A\",\"cq\":\"x\"}", s));
    TEST_ASSERT_EQUAL(0, s.cq);  // not a zone
    TEST_ASSERT_EQUAL_STRING("DXCC", s.type);
    TEST_ASSERT_EQUAL_STRING("", s.freq);
}
