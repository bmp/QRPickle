#pragma once
// Backups with secrets (v0.3.7): the "secrets" object of a backup file (host-safe; test/test_backup).
//   {"v":1,"kdf":"pbkdf2-sha256","iter":N,"salt":b64(16 B),"iv":b64(12 B),"ct":b64(ciphertext + 16 B tag)}
// The key is PBKDF2-HMAC-SHA256(passphrase, salt, iter), 32 bytes; AES-256-GCM, no AAD. The web console
// seals it on the CYD (backup_crypto.h), the website's USB page in the browser (web-installer/backup-crypto.js).
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>

namespace services {
    namespace backup {

        constexpr size_t SALT = 16, IV = 12, TAG = 16, KEY = 32;
        // The plain secrets JSON: ~0.5 KB for settings or a profile with all 5 networks and every key, so about 8
        // such profiles (more with fewer secrets). One limit for every path: the CYD (413), the browser (seal).
        constexpr size_t MAX_PLAIN = 4096;
        // ITER_MAX: ~4 s on the CYD, during which the web console answers nothing else (PBKDF2 runs in async_tcp, which
        // has no watchdog; the main loop's is 30 s). A file asking for more is refused, so it can't hold the CYD longer.
        constexpr uint32_t ITER_MIN = 10000, ITER_MAX = 40000;

        struct Envelope {
            uint32_t iter;
            uint8_t salt[SALT];
            uint8_t iv[IV];
            uint8_t* ct;  // ciphertext followed by the tag; malloc'd by parse_envelope (free_envelope)
            size_t ct_len;
        };

        enum class Parse : uint8_t { Ok,
                                     Missing,  // no envelope at all (a backup without secrets)
                                     BadField,  // a field missing, of the wrong size or kind
                                     TooBig };  // more than MAX_PLAIN + TAG bytes of ciphertext

        Parse parse_envelope(JsonObjectConst in, Envelope& out);
        void free_envelope(Envelope& e);
        void write_envelope(const Envelope& e, JsonObject out);

        // Standard base64 with padding. encode returns the characters written (without a NUL; 0 if cap is
        // too small); decode the bytes written, or SIZE_MAX for bad input or a too-small buffer.
        size_t b64_encode(const uint8_t* in, size_t n, char* out, size_t cap);
        size_t b64_decode(const char* in, uint8_t* out, size_t cap);

    }
}
