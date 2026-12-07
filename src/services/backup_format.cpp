#include "backup_format.h"
#include <stdlib.h>
#include <string.h>

namespace services {
    namespace backup {

        namespace {
            const char ALPHABET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

            int value_of(char c) {
                if (c >= 'A' && c <= 'Z') return c - 'A';
                if (c >= 'a' && c <= 'z') return c - 'a' + 26;
                if (c >= '0' && c <= '9') return c - '0' + 52;
                if (c == '+') return 62;
                if (c == '/') return 63;
                return -1;
            }

            // Decodes `in` into exactly `size` bytes, or fails.
            bool decode_exact(JsonVariantConst v, uint8_t* out, size_t size) {
                return v.is<const char*>() && b64_decode(v.as<const char*>(), out, size) == size;
            }
        }

        size_t b64_encode(const uint8_t* in, size_t n, char* out, size_t cap) {
            const size_t need = (n + 2) / 3 * 4;
            if (need > cap) return 0;
            size_t o = 0;
            for (size_t i = 0; i < n; i += 3) {
                const uint32_t b = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
                out[o++] = ALPHABET[b >> 18 & 63];
                out[o++] = ALPHABET[b >> 12 & 63];
                out[o++] = i + 1 < n ? ALPHABET[b >> 6 & 63] : '=';
                out[o++] = i + 2 < n ? ALPHABET[b & 63] : '=';
            }
            return o;
        }

        size_t b64_decode(const char* in, uint8_t* out, size_t cap) {
            const size_t len = strlen(in);
            if (len % 4) return SIZE_MAX;
            size_t o = 0;
            for (size_t i = 0; i < len; i += 4) {
                int v[4];
                for (int k = 0; k < 4; k++) {
                    const char c = in[i + k];
                    // Padding only in the last group's last two places.
                    if (c == '=' && i + 4 == len && k >= 2 && (k == 3 || in[i + 3] == '=')) v[k] = -2;
                    else if ((v[k] = value_of(c)) < 0) return SIZE_MAX;
                }
                const size_t bytes = v[2] == -2 ? 1 : (v[3] == -2 ? 2 : 3);
                if (o + bytes > cap) return SIZE_MAX;
                const uint32_t b = (uint32_t)v[0] << 18 | (uint32_t)v[1] << 12 | (uint32_t)(v[2] < 0 ? 0 : v[2]) << 6 | (uint32_t)(v[3] < 0 ? 0 : v[3]);
                out[o++] = (uint8_t)(b >> 16);
                if (bytes > 1) out[o++] = (uint8_t)(b >> 8);
                if (bytes > 2) out[o++] = (uint8_t)b;
            }
            return o;
        }

        Parse parse_envelope(JsonObjectConst in, Envelope& out) {
            out.ct = nullptr;
            out.ct_len = 0;
            if (in.isNull() || in.size() == 0) return Parse::Missing;
            if (in["v"].as<int>() != 1 || !in["kdf"].is<const char*>() || strcmp(in["kdf"].as<const char*>(), "pbkdf2-sha256") != 0) return Parse::BadField;
            if (!in["iter"].is<uint32_t>()) return Parse::BadField;
            out.iter = in["iter"].as<uint32_t>();
            if (out.iter < ITER_MIN || out.iter > ITER_MAX) return Parse::BadField;
            if (!decode_exact(in["salt"], out.salt, SALT) || !decode_exact(in["iv"], out.iv, IV)) return Parse::BadField;
            if (!in["ct"].is<const char*>()) return Parse::BadField;
            const char* ct = in["ct"].as<const char*>();
            const size_t max = (strlen(ct) / 4) * 3;
            if (max > MAX_PLAIN + TAG + 2) return Parse::TooBig;  // +2: padding of the last group
            out.ct = (uint8_t*)malloc(max ? max : 1);
            if (!out.ct) return Parse::TooBig;
            const size_t n = b64_decode(ct, out.ct, max);
            if (n == SIZE_MAX || n <= TAG || n > MAX_PLAIN + TAG) {
                const Parse p = (n != SIZE_MAX && n > MAX_PLAIN + TAG) ? Parse::TooBig : Parse::BadField;
                free_envelope(out);
                return p;
            }
            out.ct_len = n;
            return Parse::Ok;
        }

        void free_envelope(Envelope& e) {
            free(e.ct);
            e.ct = nullptr;
            e.ct_len = 0;
        }

        void write_envelope(const Envelope& e, JsonObject out) {
            char salt[(SALT + 2) / 3 * 4 + 1], iv[(IV + 2) / 3 * 4 + 1];
            salt[b64_encode(e.salt, SALT, salt, sizeof(salt) - 1)] = '\0';
            iv[b64_encode(e.iv, IV, iv, sizeof(iv) - 1)] = '\0';
            out["v"] = 1;
            out["kdf"] = "pbkdf2-sha256";
            out["iter"] = e.iter;
            out["salt"] = salt;
            out["iv"] = iv;
            const size_t cap = (e.ct_len + 2) / 3 * 4 + 1;
            char* ct = (char*)malloc(cap);
            if (!ct) return;  // the caller sees no "ct" and fails the backup
            ct[b64_encode(e.ct, e.ct_len, ct, cap - 1)] = '\0';
            out["ct"] = ct;  // ArduinoJson copies it
            free(ct);
        }

    }
}
