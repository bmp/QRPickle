#pragma once
// One small reader for flat JSON objects (a POTA spot, a HamAlert spot): the value of a top-level key as
// text, without a JSON library (ArduinoJson for the HamAlert spot alone cost about 9 KB of flash,
// 2026-12-03). Strings lose their quotes and escapes (\uXXXX becomes UTF-8); numbers and true/false are
// copied as written; null counts as missing. Host-safe (test/test_parsers).
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace json_field {

    namespace detail {
        inline int hex(char c) {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        }
        inline bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
    }  // namespace detail

    // False when the key is missing, its value is null or cut off; out is then "".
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
                for (v++; *v && *v != '"'; v++) {
                    char c = *v;
                    if (c == '\\') {
                        v++;
                        if (!*v) break;
                        if (*v == 'u') {  // \uXXXX (Basic Multilingual Plane) as UTF-8
                            int cp = 0;
                            for (int i = 1; i <= 4; i++) {
                                const int h = detail::hex(v[i]);
                                if (h < 0) return out[0] = '\0', false;
                                cp = cp * 16 + h;
                            }
                            v += 4;
                            uint8_t b[3];
                            size_t m = 0;
                            if (cp < 0x80) b[m++] = (uint8_t)cp;
                            else if (cp < 0x800) b[m++] = (uint8_t)(0xC0 | (cp >> 6)), b[m++] = (uint8_t)(0x80 | (cp & 0x3F));
                            else b[m++] = (uint8_t)(0xE0 | (cp >> 12)), b[m++] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F)),
                                 b[m++] = (uint8_t)(0x80 | (cp & 0x3F));
                            if (n + m < len) {
                                memcpy(out + n, b, m);
                                n += m;
                            }
                            continue;
                        }
                        c = (*v == 'n' || *v == 't' || *v == 'r') ? ' ' : *v;  // \" \\ \/ and line breaks
                    }
                    if (n + 1 < len) out[n++] = c;
                }
                if (*v != '"') return out[0] = '\0', false;  // cut off
                out[n] = '\0';
                return true;
            }
            while (*v && *v != ',' && *v != '}' && !detail::space(*v)) {
                if (n + 1 < len) out[n++] = *v;
                v++;
            }
            out[n] = '\0';
            if (n == 0 || strcmp(out, "null") == 0) return out[0] = '\0', false;
            return true;
        }
        return false;
    }

}  // namespace json_field
