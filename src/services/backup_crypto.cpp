#include "backup_crypto.h"
#include <Preferences.h>
#include <esp_random.h>
#include <mbedtls/gcm.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/platform_util.h>
#include <stdlib.h>
#include <string.h>

namespace services {
    namespace backup {

        void random_bytes(uint8_t* out, size_t n) { esp_fill_random(out, n); }

        void wipe(void* p, size_t n) {
            if (p) mbedtls_platform_zeroize(p, n);
        }

        bool derive_key(const char* passphrase, const uint8_t salt[SALT], uint32_t iter, uint8_t key[KEY]) {
            return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, (const unsigned char*)passphrase, strlen(passphrase),
                                                 salt, SALT, iter, KEY, key) == 0;
        }

        bool seal(const uint8_t key[KEY], uint32_t iter, const uint8_t salt[SALT], const char* plain, size_t n, Envelope& out) {
            out.ct = nullptr;
            out.ct_len = 0;
            if (n > MAX_PLAIN) return false;
            out.iter = iter;
            memcpy(out.salt, salt, SALT);
            random_bytes(out.iv, IV);
            out.ct = (uint8_t*)malloc(n + TAG);
            if (!out.ct) return false;
            mbedtls_gcm_context gcm;
            mbedtls_gcm_init(&gcm);
            const bool ok = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, KEY * 8) == 0 &&
                            mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, n, out.iv, IV, nullptr, 0,
                                                      (const unsigned char*)plain, out.ct, TAG, out.ct + n) == 0;
            mbedtls_gcm_free(&gcm);
            if (!ok) {
                free_envelope(out);
                return false;
            }
            out.ct_len = n + TAG;
            return true;
        }

        Open open(const uint8_t key[KEY], const Envelope& in, char** plain_out, size_t* n_out) {
            *plain_out = nullptr;
            *n_out = 0;
            const size_t n = in.ct_len - TAG;  // parse_envelope guarantees ct_len > TAG
            char* plain = (char*)malloc(n + 1);
            if (!plain) return Open::NoMemory;
            mbedtls_gcm_context gcm;
            mbedtls_gcm_init(&gcm);
            const bool ok = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, KEY * 8) == 0 &&
                            mbedtls_gcm_auth_decrypt(&gcm, n, in.iv, IV, nullptr, 0, in.ct + n, TAG, in.ct,
                                                     (unsigned char*)plain) == 0;
            mbedtls_gcm_free(&gcm);
            if (!ok) {
                wipe(plain, n);
                free(plain);
                return Open::WrongKey;
            }
            plain[n] = '\0';
            *plain_out = plain;
            *n_out = n;
            return Open::Ok;
        }

        bool device_key(uint8_t key[KEY]) {
            Preferences p;
            if (!p.begin("qrp_backup", false)) return false;
            bool ok = p.getBytesLength("devkey") == KEY && p.getBytes("devkey", key, KEY) == KEY;
            if (!ok) {
                random_bytes(key, KEY);
                ok = p.putBytes("devkey", key, KEY) == KEY;
            }
            p.end();
            return ok;
        }

    }
}
