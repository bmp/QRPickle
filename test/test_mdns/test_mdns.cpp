// The small mDNS responder's packets (src/services/mdns_proto.h): which queries ask for qrpickle.local, and the
// answer's bytes (A record, NSEC, the legacy unicast form).
#include <unity.h>
#include <string.h>
#include <vector>
#include "../../src/services/mdns_proto.h"

using namespace services::mdns;

void setUp() {}
void tearDown() {}

using Bytes = std::vector<uint8_t>;

static void add_name(Bytes& b, std::initializer_list<const char*> labels) {
    for (const char* l : labels) {
        b.push_back((uint8_t)strlen(l));
        b.insert(b.end(), l, l + strlen(l));
    }
    b.push_back(0);
}
static void add16(Bytes& b, uint16_t v) {
    b.push_back((uint8_t)(v >> 8));
    b.push_back((uint8_t)v);
}
static Bytes header(uint16_t id, uint16_t flags, uint16_t qd) {
    Bytes b;
    add16(b, id);
    add16(b, flags);
    add16(b, qd);
    add16(b, 0);
    add16(b, 0);
    add16(b, 0);
    return b;
}
static Bytes query(std::initializer_list<const char*> name, uint16_t type, uint16_t cls = 1, uint16_t id = 0) {
    Bytes b = header(id, 0, 1);
    add_name(b, name);
    add16(b, type);
    add16(b, cls);
    return b;
}

void test_a_query_for_our_name() {
    const Bytes q = query({"qrpickle", "local"}, TYPE_A);
    TEST_ASSERT_TRUE(asks_for(q.data(), q.size(), "qrpickle").yes);
}

void test_case_unicast_bit_aaaa_and_any() {
    Bytes q = query({"QRPickle", "LOCAL"}, TYPE_A, 0x8001);  // QU bit (avahi, Windows)
    TEST_ASSERT_TRUE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q = query({"qrpickle", "local"}, TYPE_AAAA);
    TEST_ASSERT_TRUE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q = query({"qrpickle", "local"}, TYPE_ANY);
    TEST_ASSERT_TRUE(asks_for(q.data(), q.size(), "qrpickle").yes);
}

void test_other_names_types_and_classes_are_ignored() {
    Bytes q = query({"printer", "local"}, TYPE_A);
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q = query({"qrpickle2", "local"}, TYPE_A);
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q = query({"qrpickle", "local", "extra"}, TYPE_A);
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q = query({"qrpickle"}, TYPE_A);
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q = query({"qrpickle", "lan"}, TYPE_A);
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q = query({"qrpickle", "local"}, 16);  // TXT
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q = query({"qrpickle", "local"}, TYPE_A, 3);  // CHAOS
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
}

void test_responses_and_other_opcodes_are_ignored() {
    Bytes q = query({"qrpickle", "local"}, TYPE_A);
    q[2] = 0x84;  // a response (another device's answer)
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
    q[2] = 0x28;  // opcode 5 (update)
    TEST_ASSERT_FALSE(asks_for(q.data(), q.size(), "qrpickle").yes);
}

void test_second_question_with_a_compressed_name() {
    // Questions: printer.local A, then qrpickle.local AAAA with "local" as a pointer to the first name's label.
    Bytes b = header(0, 0, 2);
    add_name(b, {"printer", "local"});
    add16(b, TYPE_A);
    add16(b, 1);
    const uint16_t local_at = 12 + 1 + 7;  // offset of "\5local"
    b.push_back(8);
    b.insert(b.end(), "qrpickle", "qrpickle" + 8);
    add16(b, (uint16_t)(0xC000 | local_at));
    add16(b, TYPE_AAAA);
    add16(b, 1);
    TEST_ASSERT_TRUE(asks_for(b.data(), b.size(), "qrpickle").yes);
}

void test_malformed_packets_are_safe() {
    const Bytes q = query({"qrpickle", "local"}, TYPE_A);
    for (size_t n = 0; n < q.size(); n++)  // every truncation
        TEST_ASSERT_FALSE(asks_for(q.data(), n, "qrpickle").yes);
    Bytes loop = header(0, 0, 1);
    add16(loop, 0xC00C);  // a pointer to itself
    add16(loop, TYPE_A);
    add16(loop, 1);
    TEST_ASSERT_FALSE(asks_for(loop.data(), loop.size(), "qrpickle").yes);
    Bytes far = header(0, 0, 1);
    add16(far, 0xC0FF);  // beyond the packet
    add16(far, TYPE_A);
    add16(far, 1);
    TEST_ASSERT_FALSE(asks_for(far.data(), far.size(), "qrpickle").yes);
    Bytes big = header(0, 0, 1);
    big.push_back(60);  // label longer than the packet
    big.push_back('q');
    TEST_ASSERT_FALSE(asks_for(big.data(), big.size(), "qrpickle").yes);
    TEST_ASSERT_FALSE(asks_for(nullptr, 40, "qrpickle").yes);
}

void test_query_id_is_kept() {
    const Bytes q = query({"qrpickle", "local"}, TYPE_A, 1, 0xBEEF);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, asks_for(q.data(), q.size(), "qrpickle").id);
}

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)rd16(p) << 16 | rd16(p + 2); }

void test_answer_bytes() {
    const uint8_t ip[4] = {192, 168, 0, 4};
    uint8_t out[128];
    const size_t n = build_answer(out, sizeof(out), "qrpickle", ip);
    // header 12 + name 16 + A (10 + 4) + NSEC (2 + 10 + 2 + 3)
    TEST_ASSERT_EQUAL(12 + 16 + 14 + 17, n);
    TEST_ASSERT_EQUAL_HEX16(0, rd16(out));  // id 0
    TEST_ASSERT_EQUAL_HEX16(0x8400, rd16(out + 2));
    TEST_ASSERT_EQUAL(0, rd16(out + 4));  // no question
    TEST_ASSERT_EQUAL(1, rd16(out + 6));  // one answer
    TEST_ASSERT_EQUAL(1, rd16(out + 10));  // one additional (NSEC)
    TEST_ASSERT_EQUAL(0, memcmp(out + 12, "\x08qrpickle\x05local\x00", 16));
    const uint8_t* a = out + 28;
    TEST_ASSERT_EQUAL(TYPE_A, rd16(a));
    TEST_ASSERT_EQUAL_HEX16(0x8001, rd16(a + 2));  // IN + cache flush
    TEST_ASSERT_EQUAL(TTL, rd32(a + 4));
    TEST_ASSERT_EQUAL(4, rd16(a + 8));
    TEST_ASSERT_EQUAL(0, memcmp(a + 10, ip, 4));
    const uint8_t* ns = a + 14;
    TEST_ASSERT_EQUAL_HEX16(0xC00C, rd16(ns));
    TEST_ASSERT_EQUAL(TYPE_NSEC, rd16(ns + 2));
    TEST_ASSERT_EQUAL(5, rd16(ns + 10));
    TEST_ASSERT_EQUAL_HEX16(0xC00C, rd16(ns + 12));
    TEST_ASSERT_EQUAL(0, memcmp(ns + 14, "\x00\x01\x40", 3));
    // Our own answer is a response: never answered again (another responder's loop).
    TEST_ASSERT_FALSE(asks_for(out, n, "qrpickle").yes);
}

void test_legacy_answer_repeats_id_and_question() {
    const uint8_t ip[4] = {10, 0, 0, 7};
    uint8_t out[128];
    const size_t n = build_answer(out, sizeof(out), "qrpickle", ip, true, 0x1234);
    TEST_ASSERT_EQUAL(12 + 16 + 4 + 2 + 14 + 17, n);
    TEST_ASSERT_EQUAL_HEX16(0x1234, rd16(out));
    TEST_ASSERT_EQUAL(1, rd16(out + 4));  // the question
    TEST_ASSERT_EQUAL(TYPE_A, rd16(out + 28));
    TEST_ASSERT_EQUAL(1, rd16(out + 30));
    const uint8_t* a = out + 32;
    TEST_ASSERT_EQUAL_HEX16(0xC00C, rd16(a));
    TEST_ASSERT_EQUAL(TYPE_A, rd16(a + 2));
    TEST_ASSERT_EQUAL_HEX16(0x0001, rd16(a + 4));  // no cache flush
    TEST_ASSERT_EQUAL(LEGACY_TTL, rd32(a + 6));
    TEST_ASSERT_EQUAL(0, memcmp(a + 12, ip, 4));
}

void test_legacy_answer_repeats_the_asked_type() {
    // RFC 6762 6.7: the question as asked. A one-shot AAAA query echoed as A doesn't match the resolver's question
    // and is dropped (review 2026-12-06).
    const Bytes q = query({"qrpickle", "local"}, TYPE_AAAA, 1, 0x0102);
    const Asked a = asks_for(q.data(), q.size(), "qrpickle");
    TEST_ASSERT_EQUAL(TYPE_AAAA, a.qtype);
    const uint8_t ip[4] = {10, 0, 0, 7};
    uint8_t out[128];
    const size_t n = build_answer(out, sizeof(out), "qrpickle", ip, true, a.id, a.qtype);
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL(TYPE_AAAA, rd16(out + 28));  // question type
    TEST_ASSERT_EQUAL(TYPE_A, rd16(out + 34));  // the answer stays our A record
}

void test_answer_too_small_or_bad_name() {
    const uint8_t ip[4] = {1, 2, 3, 4};
    uint8_t out[128];
    TEST_ASSERT_EQUAL(0, build_answer(out, 40, "qrpickle", ip));
    TEST_ASSERT_EQUAL(0, build_answer(out, sizeof(out), "", ip));
    char long_name[70];
    memset(long_name, 'a', 64);
    long_name[64] = 0;
    TEST_ASSERT_EQUAL(0, build_answer(out, sizeof(out), long_name, ip));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_query_for_our_name);
    RUN_TEST(test_case_unicast_bit_aaaa_and_any);
    RUN_TEST(test_other_names_types_and_classes_are_ignored);
    RUN_TEST(test_responses_and_other_opcodes_are_ignored);
    RUN_TEST(test_second_question_with_a_compressed_name);
    RUN_TEST(test_malformed_packets_are_safe);
    RUN_TEST(test_query_id_is_kept);
    RUN_TEST(test_answer_bytes);
    RUN_TEST(test_legacy_answer_repeats_id_and_question);
    RUN_TEST(test_legacy_answer_repeats_the_asked_type);
    RUN_TEST(test_answer_too_small_or_bad_name);
    return UNITY_END();
}
