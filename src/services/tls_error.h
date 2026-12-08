#pragma once
// A TLS error as mbedTLS's code ("TLS -0x2700"). The firmware is built without mbedTLS's error texts
// (CONFIG_MBEDTLS_ERROR_STRINGS=n, platformio.ini: -16 KB of flash, no heap difference); every code and its
// meaning: docs/DEBUGGING.md, "TLS error codes" (generated from mbedTLS's headers by scripts/gen_tls_errors.py).
// Host-tested (test/test_parsers).
#include <stddef.h>
#include <stdio.h>

namespace services {

    // code: what NetworkClientSecure::lastError() returns (negative; 0 = none).
    inline void tls_error_text(int code, char* out, size_t n) {
        if (!out || !n) return;
        if (code == 0) snprintf(out, n, "none");
        // Not mbedTLS's: Arduino's ssl_client returns a bare -1 when the socket, the connect or the handshake's
        // wait fails or times out (start_ssl_client), the most common failure (review 2026-12-06).
        else if (code == -1) snprintf(out, n, "TLS -0x0001 (connect failed or timed out)");
        else if (code < 0) snprintf(out, n, "TLS -0x%04X", (unsigned)-code);
        else snprintf(out, n, "TLS 0x%04X", (unsigned)code);
    }

}  // namespace services
