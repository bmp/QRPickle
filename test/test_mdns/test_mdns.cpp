// The small mDNS responder's packets (src/services/mdns_proto.h): which queries ask for qrpickle.local, and the
// answer's bytes (A record, NSEC, the legacy unicast form).
#include <unity.h>
#include <string.h>
#include <vector>
#include <string>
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

static const uint8_t MYIP[4] = {192, 168, 0, 4};
static bool asks(const uint8_t* p, size_t n) { return parse_query(p, n, "qrpickle", MYIP).what != 0; }

void test_a_query_for_our_name() {
    const Bytes q = query({"qrpickle", "local"}, TYPE_A);
    TEST_ASSERT_TRUE(asks(q.data(), q.size()));
}

void test_case_unicast_bit_aaaa_and_any() {
    Bytes q = query({"QRPickle", "LOCAL"}, TYPE_A, 0x8001);  // QU bit (avahi, Windows)
    TEST_ASSERT_TRUE(asks(q.data(), q.size()));
    q = query({"qrpickle", "local"}, TYPE_AAAA);
    TEST_ASSERT_TRUE(asks(q.data(), q.size()));
    q = query({"qrpickle", "local"}, TYPE_ANY);
    TEST_ASSERT_TRUE(asks(q.data(), q.size()));
}

void test_other_names_types_and_classes_are_ignored() {
    Bytes q = query({"printer", "local"}, TYPE_A);
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
    q = query({"qrpickle2", "local"}, TYPE_A);
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
    q = query({"qrpickle", "local", "extra"}, TYPE_A);
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
    q = query({"qrpickle"}, TYPE_A);
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
    q = query({"qrpickle", "lan"}, TYPE_A);
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
    q = query({"qrpickle", "local"}, 16);  // TXT
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
    q = query({"qrpickle", "local"}, TYPE_A, 3);  // CHAOS
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
}

void test_responses_and_other_opcodes_are_ignored() {
    Bytes q = query({"qrpickle", "local"}, TYPE_A);
    q[2] = 0x84;  // a response (another device's answer)
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
    q[2] = 0x28;  // opcode 5 (update)
    TEST_ASSERT_FALSE(asks(q.data(), q.size()));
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
    TEST_ASSERT_TRUE(asks(b.data(), b.size()));
}

void test_malformed_packets_are_safe() {
    const Bytes q = query({"qrpickle", "local"}, TYPE_A);
    for (size_t n = 0; n < q.size(); n++)  // every truncation
        TEST_ASSERT_FALSE(asks(q.data(), n));
    Bytes loop = header(0, 0, 1);
    add16(loop, 0xC00C);  // a pointer to itself
    add16(loop, TYPE_A);
    add16(loop, 1);
    TEST_ASSERT_FALSE(asks(loop.data(), loop.size()));
    Bytes far = header(0, 0, 1);
    add16(far, 0xC0FF);  // beyond the packet
    add16(far, TYPE_A);
    add16(far, 1);
    TEST_ASSERT_FALSE(asks(far.data(), far.size()));
    Bytes big = header(0, 0, 1);
    big.push_back(60);  // label longer than the packet
    big.push_back('q');
    TEST_ASSERT_FALSE(asks(big.data(), big.size()));
    TEST_ASSERT_FALSE(asks(nullptr, 40));
}

void test_query_id_is_kept() {
    const Bytes q = query({"qrpickle", "local"}, TYPE_A, 1, 0xBEEF);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, parse_query(q.data(), q.size(), "qrpickle", MYIP).id);
}

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)rd16(p) << 16 | rd16(p + 2); }

// ---- v0.3.7 review: discoverable (DNS-SD), reverse lookup, probing and conflicts ----------------------

// Reads one record set back: the names (dotted, lower case), types and the section counts.
struct Rec {
    std::string name;
    uint16_t type, cls;
    uint32_t ttl;
    std::string rdata_name;  // PTR / SRV target, decoded
    uint16_t srv_port;
    Bytes rdata;
};
struct Parsed {
    uint16_t id, flags, qd, an, ns, ar;
    std::vector<Rec> recs;  // answers, then authority, then additional
    std::vector<std::pair<std::string, uint16_t>> qs;
};
static Parsed parse(const uint8_t* p, size_t n) {
    Parsed r{};
    r.id = rd16(p);
    r.flags = rd16(p + 2);
    r.qd = rd16(p + 4);
    r.an = rd16(p + 6);
    r.ns = rd16(p + 8);
    r.ar = rd16(p + 10);
    size_t pos = 12;
    char nm[160];
    for (int i = 0; i < r.qd; i++) {
        TEST_ASSERT_TRUE(detail::decode_name(p, n, &pos, nm, sizeof(nm)));
        r.qs.push_back({nm, rd16(p + pos)});
        pos += 4;
    }
    for (int i = 0; i < r.an + r.ns + r.ar; i++) {
        Rec x{};
        TEST_ASSERT_TRUE(detail::decode_name(p, n, &pos, nm, sizeof(nm)));
        x.name = nm;
        x.type = rd16(p + pos);
        x.cls = rd16(p + pos + 2);
        x.ttl = rd32(p + pos + 4);
        const uint16_t len = rd16(p + pos + 8);
        pos += 10;
        TEST_ASSERT_TRUE(pos + len <= n);
        x.rdata.assign(p + pos, p + pos + len);
        size_t rp = pos;
        if (x.type == 12) {
            TEST_ASSERT_TRUE(detail::decode_name(p, n, &rp, nm, sizeof(nm)));
            x.rdata_name = nm;
        }
        if (x.type == 33) {
            x.srv_port = rd16(p + pos + 4);
            rp = pos + 6;
            TEST_ASSERT_TRUE(detail::decode_name(p, n, &rp, nm, sizeof(nm)));
            x.rdata_name = nm;
        }
        pos += len;
        r.recs.push_back(x);
    }
    TEST_ASSERT_EQUAL(n, pos);  // nothing left over
    return r;
}
static const Rec* find(const Parsed& r, const char* name, uint16_t type) {
    for (const Rec& x : r.recs)
        if (x.name == name && x.type == type) return &x;
    return nullptr;
}
void test_host_answer_bytes() {
    uint8_t out[200];
    const size_t n = build_response(out, sizeof(out), "qrpickle", MYIP, ASK_HOST);
    const Parsed r = parse(out, n);
    TEST_ASSERT_EQUAL(0, r.id);
    TEST_ASSERT_EQUAL_HEX16(0x8400, r.flags);
    TEST_ASSERT_EQUAL(0, r.qd);
    TEST_ASSERT_EQUAL(1, r.an);
    TEST_ASSERT_EQUAL(1, r.ar);  // NSEC: no other address types
    const Rec* a = find(r, "qrpickle.local", TYPE_A);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_EQUAL_HEX16(0x8001, a->cls);  // IN + cache flush
    TEST_ASSERT_EQUAL(TTL, a->ttl);
    TEST_ASSERT_EQUAL(0, memcmp(a->rdata.data(), MYIP, 4));
    const Rec* ns = find(r, "qrpickle.local", TYPE_NSEC);
    TEST_ASSERT_NOT_NULL(ns);
    TEST_ASSERT_EQUAL(0, memcmp(ns->rdata.data() + ns->rdata.size() - 3, "\x00\x01\x40", 3));
    TEST_ASSERT_FALSE(asks(out, n));  // our own answer is a response: never answered again
}

void test_legacy_answer_repeats_the_asked_type() {
    // RFC 6762 6.7: the question as asked. A one-shot AAAA query echoed as A doesn't match the resolver's question
    // and is dropped (review 2026-12-06).
    const Bytes q = query({"qrpickle", "local"}, TYPE_AAAA, 1, 0x0102);
    const Query k = parse_query(q.data(), q.size(), "qrpickle", MYIP);
    TEST_ASSERT_EQUAL(TYPE_AAAA, k.qtype);
    uint8_t out[200];
    const size_t n = build_response(out, sizeof(out), "qrpickle", MYIP, k.what, true, k);
    const Parsed r = parse(out, n);
    TEST_ASSERT_EQUAL_HEX16(0x0102, r.id);
    TEST_ASSERT_EQUAL(TYPE_AAAA, r.qs[0].second);
    const Rec* a = find(r, "qrpickle.local", TYPE_A);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_EQUAL_HEX16(0x0001, a->cls);  // no cache flush
    TEST_ASSERT_EQUAL(LEGACY_TTL, a->ttl);
}

void test_answer_too_small_or_bad_name() {
    uint8_t out[128];
    TEST_ASSERT_EQUAL(0, build_response(out, 40, "qrpickle", MYIP, ASK_HOST));
    TEST_ASSERT_EQUAL(0, build_response(out, sizeof(out), "", MYIP, ASK_HOST));
    TEST_ASSERT_EQUAL(0, build_response(out, sizeof(out), "qrpickle", MYIP, 0));
    char long_name[70];
    memset(long_name, 'a', 64);
    long_name[64] = 0;
    TEST_ASSERT_EQUAL(0, build_response(out, sizeof(out), long_name, MYIP, ASK_HOST));
}

void test_query_kinds() {
    struct {
        std::initializer_list<const char*> name;
        uint16_t type;
        uint8_t what;
    } cases[] = {
        {{"qrpickle", "local"}, TYPE_A, ASK_HOST},
        {{"4", "0", "168", "192", "in-addr", "arpa"}, TYPE_PTR, ASK_REVERSE},
        {{"_services", "_dns-sd", "_udp", "local"}, TYPE_PTR, ASK_SERVICES},
        {{"_http", "_tcp", "local"}, TYPE_PTR, ASK_HTTP},
        {{"qrpickle", "_http", "_tcp", "local"}, TYPE_SRV, ASK_INSTANCE},
        {{"QRPickle", "_HTTP", "_tcp", "local"}, TYPE_TXT, ASK_INSTANCE},
        {{"5", "0", "168", "192", "in-addr", "arpa"}, TYPE_PTR, 0},  // another address
        {{"_ipp", "_tcp", "local"}, TYPE_PTR, 0},  // another service
        {{"_http", "_tcp", "local"}, TYPE_A, 0},  // wrong type for that name
    };
    for (auto& c : cases) {
        const Bytes q = query(c.name, c.type);
        TEST_ASSERT_EQUAL(c.what, parse_query(q.data(), q.size(), "qrpickle", MYIP).what);
    }
}

void test_http_answer_is_a_complete_service() {
    uint8_t out[400];
    const size_t n = build_response(out, sizeof(out), "qrpickle", MYIP, ASK_HTTP);
    TEST_ASSERT_TRUE(n > 0);
    const Parsed r = parse(out, n);
    TEST_ASSERT_EQUAL_HEX16(0x8400, r.flags);
    TEST_ASSERT_EQUAL(1, r.an);  // the PTR answers; SRV, TXT and A come as additional records
    const Rec* ptr = find(r, "_http._tcp.local", TYPE_PTR);
    TEST_ASSERT_NOT_NULL(ptr);
    TEST_ASSERT_EQUAL_STRING("qrpickle._http._tcp.local", ptr->rdata_name.c_str());
    TEST_ASSERT_EQUAL_HEX16(0x0001, ptr->cls);  // shared record: no cache-flush bit
    const Rec* srv = find(r, "qrpickle._http._tcp.local", TYPE_SRV);
    TEST_ASSERT_NOT_NULL(srv);
    TEST_ASSERT_EQUAL(80, srv->srv_port);
    TEST_ASSERT_EQUAL_STRING("qrpickle.local", srv->rdata_name.c_str());
    TEST_ASSERT_EQUAL_HEX16(0x8001, srv->cls);
    const Rec* txt = find(r, "qrpickle._http._tcp.local", TYPE_TXT);
    TEST_ASSERT_NOT_NULL(txt);
    TEST_ASSERT_EQUAL(7, txt->rdata.size());  // one string "path=/"
    TEST_ASSERT_EQUAL(0, memcmp(txt->rdata.data(), "\x06path=/", 7));
    const Rec* a = find(r, "qrpickle.local", TYPE_A);
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_EQUAL(0, memcmp(a->rdata.data(), MYIP, 4));
}

void test_reverse_and_services_answers() {
    uint8_t out[400];
    size_t n = build_response(out, sizeof(out), "qrpickle", MYIP, ASK_REVERSE);
    Parsed r = parse(out, n);
    const Rec* rev = find(r, "4.0.168.192.in-addr.arpa", TYPE_PTR);
    TEST_ASSERT_NOT_NULL(rev);
    TEST_ASSERT_EQUAL_STRING("qrpickle.local", rev->rdata_name.c_str());
    n = build_response(out, sizeof(out), "qrpickle", MYIP, ASK_SERVICES);
    r = parse(out, n);
    const Rec* svc = find(r, "_services._dns-sd._udp.local", TYPE_PTR);
    TEST_ASSERT_NOT_NULL(svc);
    TEST_ASSERT_EQUAL_STRING("_http._tcp.local", svc->rdata_name.c_str());
}

void test_announcement_has_every_record_once() {
    uint8_t out[400];
    const size_t n = build_response(out, sizeof(out), "shack-2", MYIP, ASK_HOST | ASK_REVERSE | ASK_HTTP | ASK_INSTANCE);
    const Parsed r = parse(out, n);
    int a = 0;
    for (const Rec& x : r.recs) a += x.type == TYPE_A;
    TEST_ASSERT_EQUAL(1, a);  // the A record isn't repeated as additional
    TEST_ASSERT_NOT_NULL(find(r, "shack-2.local", TYPE_A));
    TEST_ASSERT_NOT_NULL(find(r, "shack-2._http._tcp.local", TYPE_SRV));
    TEST_ASSERT_NOT_NULL(find(r, "4.0.168.192.in-addr.arpa", TYPE_PTR));
}

void test_legacy_response_echoes_the_question() {
    const Bytes q = query({"qrpickle", "_http", "_tcp", "local"}, TYPE_SRV, 1, 0x7777);
    const Query k = parse_query(q.data(), q.size(), "qrpickle", MYIP);
    uint8_t out[400];
    const size_t n = build_response(out, sizeof(out), "qrpickle", MYIP, k.what, true, k);
    const Parsed r = parse(out, n);
    TEST_ASSERT_EQUAL_HEX16(0x7777, r.id);
    TEST_ASSERT_EQUAL(1, r.qd);
    TEST_ASSERT_EQUAL_STRING("qrpickle._http._tcp.local", r.qs[0].first.c_str());
    TEST_ASSERT_EQUAL(TYPE_SRV, r.qs[0].second);
    for (const Rec& x : r.recs) {
        TEST_ASSERT_EQUAL(LEGACY_TTL, x.ttl);
        TEST_ASSERT_FALSE(x.cls & 0x8000);
    }
}

void test_probe_and_conflict() {
    uint8_t out[200];
    const size_t n = build_probe(out, sizeof(out), "qrpickle", MYIP);
    const Parsed r = parse(out, n);
    TEST_ASSERT_EQUAL_HEX16(0, r.flags);  // a query
    TEST_ASSERT_EQUAL_STRING("qrpickle.local", r.qs[0].first.c_str());
    TEST_ASSERT_EQUAL(TYPE_ANY, r.qs[0].second);
    TEST_ASSERT_EQUAL(1, r.ns);  // the proposed record in the authority section (RFC 6762 8.2)
    // Another device answering for our name with its own address: a conflict.
    uint8_t theirs[200];
    const uint8_t other[4] = {192, 168, 0, 9};
    size_t m = build_response(theirs, sizeof(theirs), "qrpickle", other, ASK_HOST);
    TEST_ASSERT_TRUE(claims_host(theirs, m, "qrpickle", MYIP));
    // Our own answer coming back, another name, or a query: no conflict.
    m = build_response(theirs, sizeof(theirs), "qrpickle", MYIP, ASK_HOST);
    TEST_ASSERT_FALSE(claims_host(theirs, m, "qrpickle", MYIP));
    m = build_response(theirs, sizeof(theirs), "printer", other, ASK_HOST);
    TEST_ASSERT_FALSE(claims_host(theirs, m, "qrpickle", MYIP));
    TEST_ASSERT_FALSE(claims_host(out, n, "qrpickle", MYIP));
    for (size_t k = 0; k < m; k++) claims_host(theirs, k, "qrpickle", MYIP);  // truncations: no crash
}

// After a conflict (owner 2026-12-06): a name from the CYD's own address (the last two MAC bytes), the same on
// every boot whatever the boot order; only if that is taken too, -2, -3 after it.
void test_next_name() {
    char s[40];
    next_name("qrpickle", "3f2a", 1, s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("qrpickle-3f2a", s);
    next_name("qrpickle", "3f2a", 2, s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("qrpickle-3f2a-2", s);
    next_name("abcdefghijabcdefghijabcdefghijab", "3f2a", 1, s, sizeof(s));  // 32: shortened to keep within 32
    TEST_ASSERT_EQUAL_STRING("abcdefghijabcdefghijabcdefg-3f2a", s);
    TEST_ASSERT_EQUAL(32, (int)strlen(s));
    next_name("abcdefghijabcdefghijabcdefghijab", "3f2a", 12, s, sizeof(s));
    TEST_ASSERT_EQUAL_STRING("abcdefghijabcdefghijabcd-3f2a-12", s);
    next_name("abcdefghijabcdefghijabcdef-shack", "3f2a", 1, s, sizeof(s));  // no "--" where it was cut
    TEST_ASSERT_EQUAL_STRING("abcdefghijabcdefghijabcdef-3f2a", s);
}

// Review 2026-12-06: names up to 32 characters plus "-NN", the longest address: every packet must still be built
// (a 10-character name made the announcement too big for its buffer, and nothing was sent).
void test_long_names_fit() {
    const char* name = "abcdefghijabcdefghijabcd-3f2a-99";  // 32 characters, the longest a conflict makes
    const uint8_t ip[4] = {192, 168, 100, 123};
    uint8_t out[400];  // mdns_lite's out_buf
    const size_t all = build_response(out, sizeof(out), name, ip, ASK_HOST | ASK_REVERSE | ASK_HTTP | ASK_INSTANCE);
    TEST_ASSERT_TRUE(all > 0);
    const Parsed r = parse(out, all);  // compressed names read back right
    TEST_ASSERT_NOT_NULL(find(r, "abcdefghijabcdefghijabcd-3f2a-99._http._tcp.local", TYPE_SRV));
    const Rec* srv = find(r, "abcdefghijabcdefghijabcd-3f2a-99._http._tcp.local", TYPE_SRV);
    TEST_ASSERT_EQUAL_STRING("abcdefghijabcdefghijabcd-3f2a-99.local", srv->rdata_name.c_str());
    TEST_ASSERT_TRUE(build_response(out, sizeof(out), name, ip, ASK_HTTP) > 0);
    TEST_ASSERT_TRUE(build_probe(out, sizeof(out), name, ip) > 0);
    const Query q{ASK_INSTANCE, 1, ASK_INSTANCE, TYPE_SRV};
    TEST_ASSERT_TRUE(build_response(out, sizeof(out), name, ip, ASK_INSTANCE, true, q) > 0);
    // Compression keeps the default name's announcement small.
    TEST_ASSERT_TRUE(build_response(out, sizeof(out), "qrpickle", MYIP, ASK_HOST | ASK_REVERSE | ASK_HTTP | ASK_INSTANCE) < 220);
}

// Goodbye records (TTL 0) and other classes are no claim (review 2026-12-06).
void test_goodbye_is_no_conflict() {
    uint8_t theirs[200];
    const uint8_t other[4] = {192, 168, 0, 9};
    const size_t m = build_response(theirs, sizeof(theirs), "qrpickle", other, ASK_HOST);
    TEST_ASSERT_TRUE(claims_host(theirs, m, "qrpickle", MYIP));
    Bytes g(theirs, theirs + m);
    // The A record is the first answer: its TTL follows the name "\x08qrpickle\x05local\x00" (16) + type + class.
    const size_t ttl_at = 12 + 16 + 4;
    g[ttl_at] = g[ttl_at + 1] = g[ttl_at + 2] = g[ttl_at + 3] = 0;
    TEST_ASSERT_FALSE(claims_host(g.data(), g.size(), "qrpickle", MYIP));
    Bytes c(theirs, theirs + m);
    c[12 + 16 + 2] = 0x80, c[12 + 16 + 3] = 0x03;  // class CHAOS
    TEST_ASSERT_FALSE(claims_host(c.data(), c.size(), "qrpickle", MYIP));
}

// Two devices probing the same name at once (RFC 6762 8.2): the one whose record sorts later wins; the other
// waits a second and probes again.
void test_simultaneous_probe_tiebreak() {
    uint8_t probe[200];
    const uint8_t lower_ip[4] = {192, 168, 0, 3}, higher_ip[4] = {192, 168, 0, 9};
    size_t n = build_probe(probe, sizeof(probe), "qrpickle", higher_ip);
    TEST_ASSERT_TRUE(loses_tiebreak(probe, n, "qrpickle", lower_ip));  // theirs (.9) is later: we lose
    n = build_probe(probe, sizeof(probe), "qrpickle", lower_ip);
    TEST_ASSERT_FALSE(loses_tiebreak(probe, n, "qrpickle", higher_ip));  // ours is later: keep going
    TEST_ASSERT_FALSE(loses_tiebreak(probe, n, "qrpickle", lower_ip));  // our own probe coming back
    n = build_probe(probe, sizeof(probe), "printer", higher_ip);
    TEST_ASSERT_FALSE(loses_tiebreak(probe, n, "qrpickle", lower_ip));  // another name
    for (size_t k = 0; k < n; k++) loses_tiebreak(probe, k, "printer", lower_ip);  // truncations: no crash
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
    RUN_TEST(test_host_answer_bytes);
    RUN_TEST(test_legacy_answer_repeats_the_asked_type);
    RUN_TEST(test_answer_too_small_or_bad_name);
    RUN_TEST(test_query_kinds);
    RUN_TEST(test_http_answer_is_a_complete_service);
    RUN_TEST(test_reverse_and_services_answers);
    RUN_TEST(test_announcement_has_every_record_once);
    RUN_TEST(test_legacy_response_echoes_the_question);
    RUN_TEST(test_probe_and_conflict);
    RUN_TEST(test_next_name);
    RUN_TEST(test_long_names_fit);
    RUN_TEST(test_goodbye_is_no_conflict);
    RUN_TEST(test_simultaneous_probe_tiebreak);
    return UNITY_END();
}
