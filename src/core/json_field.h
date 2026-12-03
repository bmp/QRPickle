#pragma once
// One small reader for flat JSON objects (a POTA spot, a HamAlert spot): the value of a top-level key as
// text, without a JSON library (ArduinoJson for the HamAlert spot alone cost about 9 KB of flash,
// 2026-12-03). Strings lose their quotes and escapes (\uXXXX becomes UTF-8); numbers and true/false are
// copied as written; null counts as missing. Host-safe (test/test_parsers).
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "utf8_trim.h"

namespace json_field {

    namespace detail {
        inline int hex(char c) {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        }
        inline bool hex4(const char* p, uint32_t& cp) {
            cp = 0;
            for (int i = 0; i < 4; i++) {
                const int h = hex(p[i]);
                if (h < 0) return false;
                cp = cp * 16 + (uint32_t)h;
            }
            return true;
        }
        inline size_t utf8(uint32_t cp, uint8_t* b) {
            if (cp < 0x80) return b[0] = (uint8_t)cp, 1;
            if (cp < 0x800) return b[0] = (uint8_t)(0xC0 | (cp >> 6)), b[1] = (uint8_t)(0x80 | (cp & 0x3F)), 2;
            if (cp < 0x10000) {
                b[0] = (uint8_t)(0xE0 | (cp >> 12)), b[1] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F));
                return b[2] = (uint8_t)(0x80 | (cp & 0x3F)), 3;
            }
            b[0] = (uint8_t)(0xF0 | (cp >> 18)), b[1] = (uint8_t)(0x80 | ((cp >> 12) & 0x3F));
            return b[2] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F)), b[3] = (uint8_t)(0x80 | (cp & 0x3F)), 4;
        }
        inline bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
    }  // namespace detail

    // False when the key is missing, its value is null or cut off; out is then "". A value longer than out
    // ends at the last whole letter that fits.
    inline bool get(const char* json, const char* key, char* out, size_t len) {
        if (!out || !len) return false;
        out[0] = '\0';
        if (!json || !key) return false;
        const size_t klen = strlen(key);
        for (const char* p = strchr(json, '"'); p; p = strchr(p + 1, '"')) {
            if (strncmp(p + 1, key, klen) != 0 || p[1 + klen] != '"') continue;
            const char* v = p + 2 + klen;
            while (detail::space(*v)) v++;
            if (*v != ':') continue;  // the same text as a value, not a key
            v++;
            while (detail::space(*v)) v++;
            size_t n = 0;
            if (*v == '"') {
                bool full = false;  // a letter didn't fit: nothing after it either
                for (v++; *v && *v != '"'; v++) {
                    char c = *v;
                    if (c == '\\') {
                        v++;
                        if (!*v) break;
                        if (*v == 'u') {  // \uXXXX, or a pair of them beyond the Basic Multilingual Plane
                            uint32_t cp, lo;
                            if (!detail::hex4(v + 1, cp)) return out[0] = '\0', false;
                            v += 4;
                            if (cp >= 0xD800 && cp <= 0xDBFF) {
                                if (v[1] != '\\' || v[2] != 'u' || !detail::hex4(v + 3, lo) || lo < 0xDC00 || lo > 0xDFFF)
                                    return out[0] = '\0', false;
                                v += 6;
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                                return out[0] = '\0', false;  // half a pair
                            }
                            if (cp < 0x20) cp = ' ';  // control characters (and \u0000) as spaces
                            uint8_t b[4];
                            const size_t m = detail::utf8(cp, b);
                            if (!full && n + m < len) memcpy(out + n, b, m), n += m;
                            else full = true;
                            continue;
                        }
                        c = (*v == 'n' || *v == 't' || *v == 'r') ? ' ' : *v;  // \" \\ \/ and line breaks
                    }
                    if (!full && n + 1 < len) out[n++] = c;
                    else full = true;
                }
                if (*v != '"') return out[0] = '\0', false;  // cut off
                out[n] = '\0';
                if (full) utf8_trim_partial(out);  // raw UTF-8 may end inside a letter
                return true;
            }
            while (*v && *v != ',' && *v != '}' && !detail::space(*v)) {
                if (n + 1 < len) out[n++] = *v;
                v++;
            }
            out[n] = '\0';
            if (!*v) return out[0] = '\0', false;  // the text ends inside the value: cut off
            if (n == 0 || strcmp(out, "null") == 0) return out[0] = '\0', false;
            return true;
        }
        return false;
    }

}  // namespace json_field
