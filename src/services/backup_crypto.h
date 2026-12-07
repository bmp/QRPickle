#pragma once
// Backups with secrets (v0.3.7): sealing and opening the "secrets" envelope on the CYD with mbedTLS
// (PBKDF2-HMAC-SHA256, AES-256-GCM; format in backup_format.h, the browser's twin in
// web-installer/backup-crypto.js). Nothing here keeps memory between calls.
#include "backup_format.h"

namespace services {
    namespace backup {

        // PBKDF2 iterations for new backups: about 100 us each on the CYD, so 20k is ~2 s, during which the web
        // console answers nothing else (async_tcp is busy). Files carry their own count (at most ITER_MAX).
        constexpr uint32_t ITER = 20000;  // 1,992 ms on the CYD (2026-12-07); 10k took 997 ms

        bool derive_key(const char* passphrase, const uint8_t salt[SALT], uint32_t iter, uint8_t key[KEY]);

        // Encrypts plain (n bytes, at most MAX_PLAIN) with a random IV; out.ct is malloc'd (free_envelope).
        bool seal(const uint8_t key[KEY], uint32_t iter, const uint8_t salt[SALT], const char* plain, size_t n, Envelope& out);

        enum class Open : uint8_t { Ok,
                                    WrongKey,  // the tag didn't match: wrong passphrase or a changed file
                                    NoMemory };
        // Decrypts into a malloc'd, NUL-terminated buffer (*plain_out); the caller zeroizes and frees it.
        Open open(const uint8_t key[KEY], const Envelope& in, char** plain_out, size_t* n_out);

        // The CYD's own 32-byte key for the filesystem upload's kept secrets: NVS qrp_backup/devkey, made on
        // first use, never sent out.
        bool device_key(uint8_t key[KEY]);

        void random_bytes(uint8_t* out, size_t n);
        void wipe(void* p, size_t n);

    }
}
