#pragma once
// The smallest mDNS responder's packets (RFC 6762): answer "<host>.local" with our IPv4 address, nothing else
// (no services, no probing). Host-tested: test/test_mdns. The full ESP-IDF mDNS component cost ~35 KB of flash,
// ~2 KB of static RAM, a task and 7-16 KB off the download lows (docs/MEMORY.md, "Planning"); this answers the
// one question browsers ask, from lwIP's own thread (services/mdns_lite.cpp).
#include <stddef.h>
#include <stdint.h>

namespace services {
    namespace mdns {

        constexpr uint16_t PORT = 5353;
        constexpr uint16_t TYPE_A = 1, TYPE_AAAA = 28, TYPE_NSEC = 47, TYPE_ANY = 255;
        constexpr uint32_t TTL = 120;  // RFC 6762 10: host address records
        constexpr uint32_t LEGACY_TTL = 10;  // 6.7: answers to a one-shot (non-5353) query

        struct Asked {
            bool yes = false;  // a question for <host>.local, type A, AAAA or ANY, class IN
            uint16_t id = 0;  // the query's id (repeated in a legacy unicast answer)
            uint16_t qtype = TYPE_A;  // the type asked (repeated in a legacy unicast answer, RFC 6762 6.7)
        };

        namespace detail {
            inline char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

            inline bool label_is(const uint8_t* p, uint8_t len, const char* want, size_t want_len) {
                if (len != want_len) return false;
                for (size_t i = 0; i < len; i++)
                    if (lower((char)p[i]) != lower(want[i])) return false;
                return true;
            }

            // Reads the name at *pos (labels, following compression pointers); sets *pos past it. matched: the
            // name is exactly <host>.local. False on a malformed name.
            inline bool read_name(const uint8_t* p, size_t n, size_t* pos, const char* host, size_t host_len,
                                  bool* matched) {
                size_t at = *pos, end = 0;
                int label = 0, hops = 0;
                bool ok = true;
                for (;;) {
                    if (at >= n) return false;
                    const uint8_t len = p[at];
                    if ((len & 0xC0) == 0xC0) {  // pointer
                        if (at + 1 >= n || ++hops > 8) return false;
                        if (!end) end = at + 2;
                        at = ((size_t)(len & 0x3F) << 8) | p[at + 1];
                        continue;
                    }
                    if (len & 0xC0) return false;  // reserved label types
                    if (len == 0) {
                        if (!end) end = at + 1;
                        break;
                    }
                    if (at + 1 + len > n) return false;
                    if (label == 0) ok = ok && label_is(p + at + 1, len, host, host_len);
                    else if (label == 1) ok = ok && label_is(p + at + 1, len, "local", 5);
                    label++;
                    at += 1 + len;
                }
                *pos = end;
                *matched = ok && label == 2;
                return true;
            }

            inline bool put(uint8_t* out, size_t cap, size_t* at, const void* src, size_t len) {
                if (*at + len > cap) return false;
                const uint8_t* s = static_cast<const uint8_t*>(src);
                for (size_t i = 0; i < len; i++) out[(*at)++] = s[i];
                return true;
            }
            inline bool put16(uint8_t* out, size_t cap, size_t* at, uint16_t v) {
                const uint8_t b[2] = {(uint8_t)(v >> 8), (uint8_t)v};
                return put(out, cap, at, b, 2);
            }
            inline bool put32(uint8_t* out, size_t cap, size_t* at, uint32_t v) {
                return put16(out, cap, at, (uint16_t)(v >> 16)) && put16(out, cap, at, (uint16_t)v);
            }
            inline size_t strlen_(const char* s) {
                size_t n = 0;
                while (s[n]) n++;
                return n;
            }
        }  // namespace detail

        // Is this packet a query asking for <host>.local (A, AAAA or ANY)? Responses and other names: no.
        inline Asked asks_for(const uint8_t* p, size_t n, const char* host) {
            Asked a;
            if (!p || n < 12 || !host) return a;
            const uint16_t flags = (uint16_t)(p[2] << 8 | p[3]);
            if (flags & 0x8000) return a;  // a response
            if ((flags >> 11) & 0xF) return a;  // opcode: standard queries only
            const uint16_t qd = (uint16_t)(p[4] << 8 | p[5]);
            const size_t host_len = detail::strlen_(host);
            size_t pos = 12;
            for (uint16_t q = 0; q < qd; q++) {
                bool matched = false;
                if (!detail::read_name(p, n, &pos, host, host_len, &matched) || pos + 4 > n) return a;
                const uint16_t type = (uint16_t)(p[pos] << 8 | p[pos + 1]);
                const uint16_t cls = (uint16_t)((p[pos + 2] << 8 | p[pos + 3]) & 0x7FFF);  // top bit: unicast wanted
                pos += 4;
                if (matched && cls == 1 && (type == TYPE_A || type == TYPE_AAAA || type == TYPE_ANY)) {
                    a.yes = true;
                    a.id = (uint16_t)(p[0] << 8 | p[1]);
                    a.qtype = type;
                    return a;
                }
            }
            return a;
        }

        // The answer: <host>.local A <ip>, plus an NSEC record saying it has no other address types (so a
        // client asking for IPv6 stops waiting; RFC 6762 6.1). legacy: the query came from a port other than
        // 5353 (a one-shot resolver): repeat its id and question (qtype as asked), short TTL, no cache-flush bit
        // (6.7). Returns the length, 0 if out is too small.
        inline size_t build_answer(uint8_t* out, size_t cap, const char* host, const uint8_t ip[4], bool legacy = false,
                                   uint16_t id = 0, uint16_t qtype = TYPE_A) {
            using namespace detail;
            if (!out || !host || !ip) return 0;
            const size_t host_len = strlen_(host);
            if (host_len == 0 || host_len > 63) return 0;
            size_t at = 0;
            const uint16_t cls = legacy ? 0x0001 : 0x8001;  // IN, cache-flush unless legacy
            const uint32_t ttl = legacy ? LEGACY_TTL : TTL;
            bool ok = put16(out, cap, &at, legacy ? id : 0) && put16(out, cap, &at, 0x8400)  // response, authoritative
                      && put16(out, cap, &at, legacy ? 1 : 0) && put16(out, cap, &at, 1)  // questions, answers
                      && put16(out, cap, &at, 0) && put16(out, cap, &at, 1);  // authority, additional
            // The name once, at offset 12; later records point to it (0xC00C).
            const uint8_t hl = (uint8_t)host_len, local[7] = {5, 'l', 'o', 'c', 'a', 'l', 0};
            ok = ok && put(out, cap, &at, &hl, 1) && put(out, cap, &at, host, host_len) && put(out, cap, &at, local, 7);
            if (legacy) ok = ok && put16(out, cap, &at, qtype) && put16(out, cap, &at, 1) && put16(out, cap, &at, 0xC00C);
            ok = ok && put16(out, cap, &at, TYPE_A) && put16(out, cap, &at, cls) && put32(out, cap, &at, ttl) &&
                 put16(out, cap, &at, 4) && put(out, cap, &at, ip, 4);
            // NSEC: next name = the same name, type bitmap window 0, 1 byte, bit for type 1 (A).
            const uint8_t bitmap[3] = {0, 1, 0x40};
            ok = ok && put16(out, cap, &at, 0xC00C) && put16(out, cap, &at, TYPE_NSEC) && put16(out, cap, &at, cls) &&
                 put32(out, cap, &at, ttl) && put16(out, cap, &at, 2 + 3) && put16(out, cap, &at, 0xC00C) &&
                 put(out, cap, &at, bitmap, 3);
            return ok ? at : 0;
        }

    }  // namespace mdns
}  // namespace services
