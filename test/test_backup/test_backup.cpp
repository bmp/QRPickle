// The encrypted backup's envelope (src/services/backup_format.h): base64, writing and reading the
// "secrets" object, and the checks on every field a tampered or foreign file could get wrong.
#include <unity.h>
#include <string.h>
#include <string>
#include <ArduinoJson.h>
#include "../../src/services/backup_format.h"
#include "../../src/services/backup_format.cpp"

using namespace services::backup;

void setUp() {}
void tearDown() {}

static std::string b64(const char* s) {
    char out[64];
    const size_t n = b64_encode((const uint8_t*)s, strlen(s), out, sizeof(out));
    return std::string(out, n);
}

void test_b64_known() {  // RFC 4648 section 10
    TEST_ASSERT_EQUAL_STRING("", b64("").c_str());
    TEST_ASSERT_EQUAL_STRING("Zg==", b64("f").c_str());
    TEST_ASSERT_EQUAL_STRING("Zm8=", b64("fo").c_str());
    TEST_ASSERT_EQUAL_STRING("Zm9v", b64("foo").c_str());
    TEST_ASSERT_EQUAL_STRING("Zm9vYg==", b64("foob").c_str());
    uint8_t back[8];
    TEST_ASSERT_EQUAL(4, b64_decode("Zm9vYg==", back, sizeof(back)));
    TEST_ASSERT_EQUAL_MEMORY("foob", back, 4);
    TEST_ASSERT_EQUAL(SIZE_MAX, b64_decode("Zm9v!g==", back, sizeof(back)));  // not base64
    TEST_ASSERT_EQUAL(SIZE_MAX, b64_decode("Zm9vYmFy", back, 4));  // too long for the buffer
}

static Envelope sample(size_t ct_len) {
    Envelope e{};
    e.iter = 20000;
    for (size_t i = 0; i < SALT; i++) e.salt[i] = (uint8_t)i;
    for (size_t i = 0; i < IV; i++) e.iv[i] = (uint8_t)(0xA0 + i);
    e.ct = (uint8_t*)malloc(ct_len);
    for (size_t i = 0; i < ct_len; i++) e.ct[i] = (uint8_t)(i * 7);
    e.ct_len = ct_len;
    return e;
}

void test_envelope_round_trip() {
    Envelope e = sample(40);
    JsonDocument doc;
    write_envelope(e, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL(1, doc["v"].as<int>());
    TEST_ASSERT_EQUAL_STRING("pbkdf2-sha256", doc["kdf"].as<const char*>());
    Envelope back{};
    TEST_ASSERT_EQUAL((int)Parse::Ok, (int)parse_envelope(doc.as<JsonObjectConst>(), back));
    TEST_ASSERT_EQUAL(e.iter, back.iter);
    TEST_ASSERT_EQUAL_MEMORY(e.salt, back.salt, SALT);
    TEST_ASSERT_EQUAL_MEMORY(e.iv, back.iv, IV);
    TEST_ASSERT_EQUAL(e.ct_len, back.ct_len);
    TEST_ASSERT_EQUAL_MEMORY(e.ct, back.ct, e.ct_len);
    free_envelope(e);
    free_envelope(back);
    TEST_ASSERT_NULL(back.ct);
}

void test_missing_secrets_is_missing() {
    JsonDocument doc;
    doc.to<JsonObject>();
    Envelope e{};
    TEST_ASSERT_EQUAL((int)Parse::Missing, (int)parse_envelope(doc.as<JsonObjectConst>(), e));
    TEST_ASSERT_NULL(e.ct);
}

// Writes a valid envelope, applies one change, and expects `want`.
static void expect_after(void (*change)(JsonObject), Parse want) {
    Envelope e = sample(32);
    JsonDocument doc;
    write_envelope(e, doc.to<JsonObject>());
    free_envelope(e);
    change(doc.as<JsonObject>());
    Envelope back{};
    TEST_ASSERT_EQUAL((int)want, (int)parse_envelope(doc.as<JsonObjectConst>(), back));
    if (want != Parse::Ok) TEST_ASSERT_NULL(back.ct);
    free_envelope(back);
}

void test_bad_fields() {
    expect_after([](JsonObject o) { o["salt"] = "AAECAwQFBgcICQoLDA0O"; }, Parse::BadField);  // 15 bytes
    expect_after([](JsonObject o) { o["iv"] = "not*base64!!"; }, Parse::BadField);
    expect_after([](JsonObject o) { o["ct"] = "AAECAwQFBgcICQoLDA0O"; }, Parse::BadField);  // shorter than the tag
    expect_after([](JsonObject o) { o["iter"] = 9999; }, Parse::BadField);
    expect_after([](JsonObject o) { o["iter"] = 40001; }, Parse::BadField);  // ~4 s on the CYD is the most it may block
    expect_after([](JsonObject o) { o["kdf"] = "argon2"; }, Parse::BadField);
    expect_after([](JsonObject o) { o["v"] = 2; }, Parse::BadField);
    expect_after([](JsonObject o) { o.remove("iv"); }, Parse::BadField);
}

void test_too_big() {
    Envelope e = sample(MAX_PLAIN + TAG + 1);
    JsonDocument doc;
    write_envelope(e, doc.to<JsonObject>());
    free_envelope(e);
    Envelope back{};
    TEST_ASSERT_EQUAL((int)Parse::TooBig, (int)parse_envelope(doc.as<JsonObjectConst>(), back));
    TEST_ASSERT_NULL(back.ct);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_b64_known);
    RUN_TEST(test_envelope_round_trip);
    RUN_TEST(test_missing_secrets_is_missing);
    RUN_TEST(test_bad_fields);
    RUN_TEST(test_too_big);
    return UNITY_END();
}
