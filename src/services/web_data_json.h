#pragma once
// The web console's screen pages (v0.4 phase 2): their ids in /api/screen?id=, and the bounded JSON writer the main
// loop builds each page's answer with (web_data.cpp). Text from the air (cluster comments, APRS, HamAlert) is escaped
// and bad UTF-8 replaced, so the answer is always valid JSON; a row that doesn't fit is rewound whole and `full` set.
// Host-safe (test/test_web_data).
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace web_data {

    enum class Page : uint8_t { Spots,
                                Weather,
                                Bands,
                                Psk,
                                Sats,
                                Aprs,
                                COUNT };

    inline const char* page_id(Page p) {
        static const char* const IDS[] = {"spots", "weather", "bands", "psk", "sats", "aprs"};
        return (uint8_t)p < (uint8_t)Page::COUNT ? IDS[(uint8_t)p] : "";
    }

    inline bool page_from(const char* id, Page& out) {
        if (!id) return false;
        for (uint8_t i = 0; i < (uint8_t)Page::COUNT; i++)
            if (!strcmp(id, page_id((Page)i))) {
                out = (Page)i;
                return true;
            }
        return false;
    }

    // Writes into a caller's buffer, always NUL-terminated. `reserve` bytes stay free for jb_end's closing text.
    // Once something doesn't fit, nothing more is written (but jb_end): a later short key can't follow a missing
    // value.
    struct JsonBuf {
        char* p = nullptr;
        size_t cap = 0, len = 0, reserve = 0;
        bool full = false;  // something didn't fit (the page says "more")
    };

    inline void jb_init(JsonBuf& j, char* buf, size_t cap) {
        j.p = buf;
        j.cap = cap;
        j.len = 0;
        j.reserve = 0;
        j.full = false;
        if (cap) buf[0] = '\0';
    }

    inline size_t jb_mark(const JsonBuf& j) { return j.len; }

    inline void jb_rewind(JsonBuf& j, size_t mark) {
        if (mark > j.len) return;
        j.len = mark;
        if (j.cap) j.p[j.len] = '\0';
    }

    // Room for n more bytes before the reserve (and the NUL).
    inline bool jb_room(const JsonBuf& j, size_t n) { return j.cap > j.reserve && j.len + n + 1 <= j.cap - j.reserve; }

    inline bool jb_put(JsonBuf& j, const char* s, size_t n) {
        if (j.full || !jb_room(j, n)) {
            j.full = true;
            return false;
        }
        memcpy(j.p + j.len, s, n);
        j.len += n;
        j.p[j.len] = '\0';
        return true;
    }

    inline bool jb_raw(JsonBuf& j, const char* s) { return s ? jb_put(j, s, strlen(s)) : true; }

    // The closing text: may use the reserve.
    inline bool jb_end(JsonBuf& j, const char* s) {
        const size_t keep = j.reserve;
        const bool was_full = j.full;
        j.reserve = 0;
        j.full = false;
        const bool ok = jb_raw(j, s);
        j.reserve = keep;
        j.full = was_full || !ok;
        return ok;
    }

    // Length of a valid UTF-8 sequence at s (1-4), 0 when it isn't one.
    inline size_t utf8_len(const unsigned char* s) {
        const unsigned char c = s[0];
        size_t n;
        if (c < 0x80) return 1;
        if (c >= 0xC2 && c <= 0xDF) n = 2;
        else if (c >= 0xE0 && c <= 0xEF) n = 3;
        else if (c >= 0xF0 && c <= 0xF4) n = 4;
        else return 0;
        for (size_t i = 1; i < n; i++)
            if ((s[i] & 0xC0) != 0x80) return 0;
        return n;
    }

    // A quoted, escaped string; null writes "". Whole or nothing (the caller rewinds the row).
    inline bool jb_str(JsonBuf& j, const char* s) {
        const size_t start = j.len;
        bool ok = jb_put(j, "\"", 1);
        const unsigned char* u = (const unsigned char*)(s ? s : "");
        while (ok && *u) {
            const unsigned char c = *u;
            char esc[8];
            if (c == '"' || c == '\\') {
                esc[0] = '\\';
                esc[1] = (char)c;
                ok = jb_put(j, esc, 2);
                u++;
            } else if (c == '\n') {
                ok = jb_put(j, "\\n", 2);
                u++;
            } else if (c < 0x20 || c == 0x7F) {
                snprintf(esc, sizeof esc, "\\u%04x", c);
                ok = jb_put(j, esc, 6);
                u++;
            } else {
                const size_t n = utf8_len(u);
                if (n) {
                    ok = jb_put(j, (const char*)u, n);
                    u += n;
                } else {
                    ok = jb_put(j, "\xEF\xBF\xBD", 3);  // U+FFFD
                    u++;
                }
            }
        }
        if (ok) ok = jb_put(j, "\"", 1);
        if (!ok) jb_rewind(j, start);
        return ok;
    }

    inline bool jb_int(JsonBuf& j, long v) {
        char t[24];
        const int n = snprintf(t, sizeof t, "%ld", v);
        return jb_put(j, t, (size_t)n);
    }

    // NaN and infinity have no JSON form: null.
    inline bool jb_num(JsonBuf& j, double v, int decimals) {
        if (!isfinite(v)) return jb_raw(j, "null");
        char t[32];
        const int n = snprintf(t, sizeof t, "%.*f", decimals, v);
        return n > 0 && (size_t)n < sizeof t ? jb_put(j, t, (size_t)n) : jb_raw(j, "null");
    }

    // A list of rows, each a JSON array: "[[...],[...]]". begin() opens a row (and the list before the first);
    // end(false) rewinds a row that didn't fit, so the list stays valid; close() ends the list ("[]" when empty) and
    // may use the reserve, like jb_end. A list started after the buffer was full (its key wasn't written either)
    // writes nothing, close() included.
    struct JsonRows {
        explicit JsonRows(JsonBuf& b) : j(b), skip(b.full) {}
        JsonBuf& j;
        bool skip;
        bool first = true;
        size_t mark = 0;
        bool begin() {
            mark = jb_mark(j);
            return jb_raw(j, first ? "[[" : ",[");
        }
        bool end(bool ok) {
            ok = ok && jb_raw(j, "]");
            if (!ok) jb_rewind(j, mark);
            else first = false;
            return ok;
        }
        bool close() { return !skip && jb_end(j, first ? "[]" : "]"); }
    };
}  // namespace web_data
