#pragma once
// A small mDNS responder's packets (RFC 6762/6763): "<host>.local" with our IPv4 address, the reverse lookup,
// the web console as an _http._tcp service (DNS-SD), and probing for a name nobody else uses (v0.3.7 review).
// Host-tested: test/test_mdns. The full ESP-IDF mDNS component cost ~35 KB of flash,
// ~2 KB of static RAM, a task and 7-16 KB off the download lows (docs/MEMORY.md, "Planning"); this answers the
// one question browsers ask, from lwIP's own thread (services/mdns_lite.cpp).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace services {
    namespace mdns {

        constexpr uint16_t PORT = 5353;
        constexpr uint16_t TYPE_A = 1, TYPE_PTR = 12, TYPE_TXT = 16, TYPE_AAAA = 28, TYPE_SRV = 33, TYPE_NSEC = 47,
                           TYPE_ANY = 255;
        constexpr uint32_t TTL = 120;  // RFC 6762 10: host address records (A, SRV, reverse PTR, NSEC)
        constexpr uint32_t SHARED_TTL = 4500;  // the others (service PTRs, TXT)
        constexpr uint16_t HTTP_PORT = 80;
        // What a query asks about (bits).
        enum : uint8_t { ASK_HOST = 1,
                         ASK_REVERSE = 2,
                         ASK_SERVICES = 4,
                         ASK_HTTP = 8,
                         ASK_INSTANCE = 16 };
        constexpr uint32_t LEGACY_TTL = 10;  // 6.7: answers to a one-shot (non-5353) query

        namespace detail {
            inline char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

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

        // ---- v0.3.7 review: reverse lookup, DNS-SD, probing --------------------------------------------------

        namespace detail {
            // The name at *pos as lower-case dotted text (following compression pointers); sets *pos past it.
            inline bool decode_name(const uint8_t* p, size_t n, size_t* pos, char* out, size_t cap) {
                size_t at = *pos, end = 0, o = 0;
                int hops = 0;
                if (!cap) return false;
                for (;;) {
                    if (at >= n) return false;
                    const uint8_t len = p[at];
                    if ((len & 0xC0) == 0xC0) {
                        if (at + 1 >= n || ++hops > 8) return false;
                        if (!end) end = at + 2;
                        at = ((size_t)(len & 0x3F) << 8) | p[at + 1];
                        continue;
                    }
                    if (len & 0xC0) return false;
                    if (len == 0) {
                        if (!end) end = at + 1;
                        break;
                    }
                    if (at + 1 + len > n || o + len + 2 > cap) return false;
                    if (o) out[o++] = '.';
                    for (uint8_t i = 0; i < len; i++) out[o++] = lower((char)p[at + 1 + i]);
                    at += 1 + len;
                }
                out[o] = 0;
                *pos = end;
                return true;
            }

            struct Writer {
                uint8_t* out;
                size_t cap, at = 0;
                bool ok = true;
                // Name compression (RFC 1035 4.1.4): every name suffix written so far and where; a later name
                // ending the same way points there. The texts are the build's own strings (alive meanwhile).
                struct Seen {
                    const char* text;
                    uint16_t at;
                };
                Seen seen[24] = {};
                uint8_t n_seen = 0;
                void bytes(const void* src, size_t len) { ok = ok && put(out, cap, &at, src, len); }
                void u16(uint16_t v) { ok = ok && put16(out, cap, &at, v); }
                void u32(uint32_t v) { ok = ok && put32(out, cap, &at, v); }
                void name(const char* dotted) {  // labels, compressed against what was written before
                    while (ok && *dotted) {
                        for (uint8_t i = 0; i < n_seen; i++)
                            if (!strcmp(seen[i].text, dotted)) {
                                u16((uint16_t)(0xC000 | seen[i].at));
                                return;
                            }
                        if (n_seen < sizeof(seen) / sizeof(seen[0]) && at < 0x3FFF) seen[n_seen++] = {dotted, (uint16_t)at};
                        const char* dot = strchr(dotted, '.');
                        const size_t len = dot ? (size_t)(dot - dotted) : strlen_(dotted);
                        if (len == 0 || len > 63) {
                            ok = false;
                            return;
                        }
                        const uint8_t l = (uint8_t)len;
                        bytes(&l, 1);
                        bytes(dotted, len);
                        dotted += len + (dot ? 1 : 0);
                    }
                    const uint8_t zero = 0;
                    bytes(&zero, 1);
                }
                size_t begin_rdata() {
                    const size_t m = at;
                    u16(0);
                    return m;
                }
                void end_rdata(size_t m) {
                    if (!ok) return;
                    const size_t len = at - m - 2;
                    out[m] = (uint8_t)(len >> 8);
                    out[m + 1] = (uint8_t)len;
                }
            };

            struct Names {  // every name we answer to, lower case
                char host[72], instance[84], reverse[32];
                Names(const char* h, const uint8_t ip[4]) {
                    snprintf(host, sizeof(host), "%s.local", h);
                    snprintf(instance, sizeof(instance), "%s._http._tcp.local", h);
                    snprintf(reverse, sizeof(reverse), "%u.%u.%u.%u.in-addr.arpa", ip[3], ip[2], ip[1], ip[0]);
                }
            };
            constexpr const char* SERVICES = "_services._dns-sd._udp.local";
            constexpr const char* HTTP = "_http._tcp.local";
        }  // namespace detail

        struct Query {
            uint8_t what = 0;  // ASK_* bits for every question we can answer
            uint16_t id = 0;  // the query's id
            uint8_t first = 0;  // the first such question's ASK_* bit and type (repeated in a legacy answer)
            uint16_t qtype = 0;
        };

        // Which of our names this query asks about. Responses, other names and other types: what = 0.
        inline Query parse_query(const uint8_t* p, size_t n, const char* host, const uint8_t ip[4]) {
            Query q;
            if (!p || n < 12 || !host || !ip) return q;
            const uint16_t flags = (uint16_t)(p[2] << 8 | p[3]);
            if ((flags & 0x8000) || ((flags >> 11) & 0xF)) return q;  // responses; standard queries only
            const detail::Names names(host, ip);
            const uint16_t qd = (uint16_t)(p[4] << 8 | p[5]);
            size_t pos = 12;
            char nm[160];
            for (uint16_t i = 0; i < qd; i++) {
                if (!detail::decode_name(p, n, &pos, nm, sizeof(nm)) || pos + 4 > n) break;
                const uint16_t type = (uint16_t)(p[pos] << 8 | p[pos + 1]);
                const uint16_t cls = (uint16_t)((p[pos + 2] << 8 | p[pos + 3]) & 0x7FFF);
                pos += 4;
                if (cls != 1 && cls != 255) continue;
                const bool any = type == TYPE_ANY;
                uint8_t bit = 0;
                if (!strcmp(nm, names.host) && (any || type == TYPE_A || type == TYPE_AAAA)) bit = ASK_HOST;
                else if (!strcmp(nm, names.reverse) && (any || type == TYPE_PTR)) bit = ASK_REVERSE;
                else if (!strcmp(nm, detail::SERVICES) && (any || type == TYPE_PTR)) bit = ASK_SERVICES;
                else if (!strcmp(nm, detail::HTTP) && (any || type == TYPE_PTR)) bit = ASK_HTTP;
                else if (!strcmp(nm, names.instance) && (any || type == TYPE_SRV || type == TYPE_TXT)) bit = ASK_INSTANCE;
                if (!bit) continue;
                if (!q.what) {
                    q.first = bit;
                    q.qtype = type;
                    q.id = (uint16_t)(p[0] << 8 | p[1]);
                }
                q.what |= bit;
            }
            return q;
        }

        // The answer to what (ASK_* bits): those records as answers, what they lead to (SRV, TXT, A, NSEC) as
        // additional records, each once. All bits together: the announcement after (re)connecting. legacy: a
        // one-shot query (port not 5353): its id and first question repeated, TTL 10, no cache-flush bits (6.7).
        inline size_t build_response(uint8_t* out, size_t cap, const char* host, const uint8_t ip[4], uint8_t what,
                                     bool legacy = false, const Query& q = Query{}) {
            using namespace detail;
            if (!out || !host || !ip || !what || !host[0] || strlen_(host) > 63) return 0;
            const Names names(host, ip);
            enum : uint8_t { R_A = 1,
                             R_NSEC = 2,
                             R_REV = 4,
                             R_SVC = 8,
                             R_PTR = 16,
                             R_SRV = 32,
                             R_TXT = 64 };
            uint8_t ans = 0, add = 0;
            if (what & ASK_HOST) ans |= R_A;
            if (what & ASK_REVERSE) ans |= R_REV;
            if (what & ASK_SERVICES) ans |= R_SVC;
            if (what & ASK_HTTP) ans |= R_PTR, add |= R_SRV | R_TXT | R_A;
            if (what & ASK_INSTANCE) ans |= R_SRV | R_TXT, add |= R_A;
            if ((ans | add) & R_A) add |= R_NSEC;
            add &= (uint8_t)~ans;
            auto count = [](uint8_t b) {
                int c = 0;
                for (; b; b &= (uint8_t)(b - 1)) c++;
                return c;
            };
            Writer w{out, cap};
            w.u16(legacy ? q.id : 0);
            w.u16(0x8400);
            w.u16(legacy ? 1 : 0);
            w.u16((uint16_t)count(ans));
            w.u16(0);
            w.u16((uint16_t)count(add));
            if (legacy) {
                const char* qn = q.first == ASK_HOST ? names.host : q.first == ASK_REVERSE ? names.reverse
                                                                : q.first == ASK_SERVICES  ? SERVICES
                                                                : q.first == ASK_HTTP      ? HTTP
                                                                                           : names.instance;
                w.name(qn);
                w.u16(q.qtype);
                w.u16(1);
            }
            const uint16_t unique = legacy ? 0x0001 : 0x8001, shared = 0x0001;
            auto rr = [&](const char* name, uint16_t type, uint16_t cls, uint32_t ttl) {
                w.name(name);
                w.u16(type);
                w.u16(cls);
                w.u32(legacy ? LEGACY_TTL : ttl);
            };
            for (int section = 0; section < 2; section++) {
                const uint8_t set = section ? add : ans;
                if (set & R_A) {
                    rr(names.host, TYPE_A, unique, TTL);
                    w.u16(4);
                    w.bytes(ip, 4);
                }
                if (set & R_REV) {
                    rr(names.reverse, TYPE_PTR, unique, TTL);
                    const size_t m = w.begin_rdata();
                    w.name(names.host);
                    w.end_rdata(m);
                }
                if (set & R_SVC) {
                    rr(SERVICES, TYPE_PTR, shared, SHARED_TTL);
                    const size_t m = w.begin_rdata();
                    w.name(HTTP);
                    w.end_rdata(m);
                }
                if (set & R_PTR) {
                    rr(HTTP, TYPE_PTR, shared, SHARED_TTL);
                    const size_t m = w.begin_rdata();
                    w.name(names.instance);
                    w.end_rdata(m);
                }
                if (set & R_SRV) {
                    rr(names.instance, TYPE_SRV, unique, TTL);
                    const size_t m = w.begin_rdata();
                    w.u16(0);  // priority
                    w.u16(0);  // weight
                    w.u16(HTTP_PORT);
                    w.name(names.host);
                    w.end_rdata(m);
                }
                if (set & R_TXT) {
                    rr(names.instance, TYPE_TXT, unique, SHARED_TTL);
                    const uint8_t txt[7] = {6, 'p', 'a', 't', 'h', '=', '/'};
                    w.u16(sizeof(txt));
                    w.bytes(txt, sizeof(txt));
                }
                if (set & R_NSEC) {  // the host has an A record and nothing else (no IPv6)
                    rr(names.host, TYPE_NSEC, unique, TTL);
                    const size_t m = w.begin_rdata();
                    w.name(names.host);
                    const uint8_t bitmap[3] = {0, 1, 0x40};
                    w.bytes(bitmap, 3);
                    w.end_rdata(m);
                }
            }
            return w.ok ? w.at : 0;
        }

        // A probe for host (RFC 6762 8.1): "does anyone use <host>.local?", asking for a unicast answer, with the
        // record we would claim in the authority section (8.2).
        inline size_t build_probe(uint8_t* out, size_t cap, const char* host, const uint8_t ip[4]) {
            using namespace detail;
            if (!out || !host || !ip || !host[0]) return 0;
            const Names names(host, ip);
            Writer w{out, cap};
            w.u16(0);
            w.u16(0);
            w.u16(1);
            w.u16(0);
            w.u16(1);
            w.u16(0);
            w.name(names.host);
            w.u16(TYPE_ANY);
            w.u16(0x8001);  // IN, unicast answer wanted
            w.name(names.host);
            w.u16(TYPE_A);
            w.u16(0x0001);
            w.u32(TTL);
            w.u16(4);
            w.bytes(ip, 4);
            return w.ok ? w.at : 0;
        }

        // A response in which another device claims <host>.local with an address other than ours (a conflict:
        // RFC 6762 9). Our own answers coming back carry our address and don't count.
        inline bool claims_host(const uint8_t* p, size_t n, const char* host, const uint8_t ip[4]) {
            if (!p || n < 12 || !host || !ip) return false;
            if (!(p[2] & 0x80)) return false;  // queries don't claim
            char want[72], nm[160];
            snprintf(want, sizeof(want), "%s.local", host);
            const uint16_t qd = (uint16_t)(p[4] << 8 | p[5]);
            const int recs = (p[6] << 8 | p[7]) + (p[8] << 8 | p[9]) + (p[10] << 8 | p[11]);
            size_t pos = 12;
            for (uint16_t i = 0; i < qd; i++) {
                if (!detail::decode_name(p, n, &pos, nm, sizeof(nm)) || pos + 4 > n) return false;
                pos += 4;
            }
            for (int i = 0; i < recs; i++) {
                if (!detail::decode_name(p, n, &pos, nm, sizeof(nm)) || pos + 10 > n) return false;
                const uint16_t type = (uint16_t)(p[pos] << 8 | p[pos + 1]);
                const uint16_t cls = (uint16_t)((p[pos + 2] << 8 | p[pos + 3]) & 0x7FFF);
                const uint32_t ttl = (uint32_t)p[pos + 4] << 24 | (uint32_t)p[pos + 5] << 16 | (uint32_t)p[pos + 6] << 8 | p[pos + 7];
                const uint16_t len = (uint16_t)(p[pos + 8] << 8 | p[pos + 9]);
                pos += 10;
                if (pos + len > n) return false;
                // A goodbye (TTL 0) gives the name up; other classes aren't addresses (review 2026-12-06).
                if (type == TYPE_A && cls == 1 && ttl && len == 4 && !strcmp(nm, want) && memcmp(p + pos, ip, 4) != 0)
                    return true;
                pos += len;
            }
            return false;
        }

        // Another device probing for the same name at the same time (RFC 6762 8.2): its proposed A record (in the
        // probe's authority section) sorts after ours, so we lose: wait a second and probe again. Our own probe
        // coming back (the same record) doesn't count.
        inline bool loses_tiebreak(const uint8_t* p, size_t n, const char* host, const uint8_t ip[4]) {
            if (!p || n < 12 || !host || !ip || (p[2] & 0x80)) return false;  // probes are queries
            char want[72], nm[160];
            snprintf(want, sizeof(want), "%s.local", host);
            const uint16_t qd = (uint16_t)(p[4] << 8 | p[5]);
            const int an = p[6] << 8 | p[7], ns = p[8] << 8 | p[9];
            size_t pos = 12;
            for (uint16_t i = 0; i < qd; i++) {
                if (!detail::decode_name(p, n, &pos, nm, sizeof(nm)) || pos + 4 > n) return false;
                pos += 4;
            }
            for (int i = 0; i < an + ns; i++) {
                if (!detail::decode_name(p, n, &pos, nm, sizeof(nm)) || pos + 10 > n) return false;
                const uint16_t type = (uint16_t)(p[pos] << 8 | p[pos + 1]);
                const uint16_t cls = (uint16_t)((p[pos + 2] << 8 | p[pos + 3]) & 0x7FFF);
                const uint16_t len = (uint16_t)(p[pos + 8] << 8 | p[pos + 9]);
                pos += 10;
                if (pos + len > n) return false;
                if (i >= an && type == TYPE_A && cls == 1 && len == 4 && !strcmp(nm, want))
                    return memcmp(p + pos, ip, 4) > 0;
                pos += len;
            }
            return false;
        }

        // The name to try after a conflict (owner 2026-12-06): base-<tag>, tag = the CYD's own address (the last
        // two MAC bytes, "3f2a"), so each CYD keeps the same name on every boot whatever the boot order; only if
        // that is taken too, base-<tag>-2, -3. base is shortened to keep a 32-character label (no "-" at the cut).
        inline void next_name(const char* base, const char* tag, unsigned attempt, char* out, size_t cap) {
            char suffix[24];
            if (attempt <= 1) snprintf(suffix, sizeof(suffix), "-%s", tag);
            else snprintf(suffix, sizeof(suffix), "-%s-%u", tag, attempt);
            size_t keep = detail::strlen_(base);
            const size_t sl = detail::strlen_(suffix);
            if (keep + sl > 32) keep = sl < 32 ? 32 - sl : 0;
            while (keep && base[keep - 1] == '-') keep--;
            snprintf(out, cap, "%.*s%s", (int)keep, base, suffix);
        }

    }  // namespace mdns
}  // namespace services
