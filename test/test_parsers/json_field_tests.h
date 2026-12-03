#pragma once
// core/json_field.h: the one small reader for flat JSON objects (POTA and HamAlert spots).
#include <unity.h>
#include <string.h>
#include "../../src/core/json_field.h"

// A real POTA spot (api.pota.app, 2026-12-02), as the API sends it.
static const char* const POTA_SPOT =
    "{\"spotId\": 62083666, \"activator\": \"N8MAS\", \"frequency\": \"28074\", \"mode\": \"FT8\", \"reference\": "
    "\"US-1943\", \"parkName\": null, \"spotTime\": \"2026-12-02T19:24:50\", \"spotter\": \"NG7M-#\", \"comments\": "
    "\"RBN -12 dB via NG7M-#\", \"source\": \"RBN\", \"invalid\": null, \"name\": \"Cowan Lake State Park\", "
    "\"locationDesc\": \"US-OH\", \"grid4\": \"EM89\", \"grid6\": \"EM89bj\", \"latitude\": 39.3816, \"longitude\": "
    "-83.9004, \"count\": 13, \"expire\": 1800}";

inline void test_json_field_reads_strings_numbers_and_null() {
    char out[40];
    TEST_ASSERT_TRUE(json_field::get(POTA_SPOT, "frequency", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("28074", out);
    TEST_ASSERT_TRUE(json_field::get(POTA_SPOT, "name", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("Cowan Lake State Park", out);
    TEST_ASSERT_TRUE(json_field::get(POTA_SPOT, "latitude", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("39.3816", out);
    TEST_ASSERT_TRUE(json_field::get(POTA_SPOT, "longitude", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("-83.9004", out);
    TEST_ASSERT_TRUE(json_field::get(POTA_SPOT, "expire", out, sizeof(out)));  // last, before the brace
    TEST_ASSERT_EQUAL_STRING("1800", out);
    TEST_ASSERT_FALSE(json_field::get(POTA_SPOT, "parkName", out, sizeof(out)));  // null: no text
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(json_field::get(POTA_SPOT, "missing", out, sizeof(out)));
    TEST_ASSERT_FALSE(json_field::get(POTA_SPOT, "grid", out, sizeof(out)));  // only whole key names
}

inline void test_json_field_escapes_and_limits() {
    char out[12];
    TEST_ASSERT_TRUE(json_field::get("{\"c\":\"say \\\"hi\\\" \\\\ ok\"}", "c", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("say \"hi\" \\ ", out);  // cut to 11 characters
    char wide[16];
    TEST_ASSERT_TRUE(json_field::get("{\"n\":\"Caf\\u00e9 Pi\\u00f1a\"}", "n", wide, sizeof(wide)));
    TEST_ASSERT_EQUAL_STRING(
        "Caf\xC3\xA9 Pi\xC3\xB1"
        "a",
        wide);  // UTF-8
    // Characters outside the Basic Multilingual Plane come as two escapes: one 4-byte UTF-8 letter.
    TEST_ASSERT_TRUE(json_field::get("{\"n\":\"ok \\ud83d\\ude00\"}", "n", wide, sizeof(wide)));
    TEST_ASSERT_EQUAL_STRING("ok \xF0\x9F\x98\x80", wide);
    TEST_ASSERT_FALSE(json_field::get("{\"n\":\"bad \\ud83d x\"}", "n", wide, sizeof(wide)));  // half a pair
    // A letter that doesn't fit ends the text there: no later letters after a gap ("Pia" for "Pina").
    char four[5];
    TEST_ASSERT_TRUE(json_field::get("{\"n\":\"Pi\\u00f1a\"}", "n", four, sizeof(four)));
    TEST_ASSERT_EQUAL_STRING("Pi\xC3\xB1", four);
    char three[4];
    TEST_ASSERT_TRUE(json_field::get("{\"n\":\"Pi\\u00f1a\"}", "n", three, sizeof(three)));
    TEST_ASSERT_EQUAL_STRING("Pi", three);
    TEST_ASSERT_TRUE(json_field::get(
        "{\"n\":\"Pi\xC3\xB1"
        "a\"}",
        "n", three, sizeof(three)));  // raw UTF-8 too
    TEST_ASSERT_EQUAL_STRING("Pi", three);
    TEST_ASSERT_TRUE(json_field::get("{\"a\":true,\"b\":-1.5e3}", "b", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("-1.5e3", out);
    TEST_ASSERT_FALSE(json_field::get("{\"a\":\"open", "a", out, sizeof(out)));  // cut off: no value
    // A number at the very end of the text was cut off too ("-8" of "-83.9004"; review 2026-12-03).
    TEST_ASSERT_FALSE(json_field::get("{\"cq\":1", "cq", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_TRUE(json_field::get("{\"cq\":1}", "cq", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("1", out);
    TEST_ASSERT_FALSE(json_field::get("", "a", out, sizeof(out)));
    TEST_ASSERT_FALSE(json_field::get(nullptr, "a", out, sizeof(out)));
}
