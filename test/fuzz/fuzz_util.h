// Fuzz helpers (scripts/fuzz.sh): copies of the input in buffers of exactly its size, so AddressSanitizer
// catches any read past the end, and a cursor that splits one input into several values.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace fuzz {
    // The input as a C string: a malloc'd copy of exactly size + 1 bytes (no hidden slack).
    struct Str {
        char* s;
        Str(const uint8_t* d, size_t n) : s((char*)malloc(n + 1)) {
            memcpy(s, d, n);
            s[n] = 0;
        }
        ~Str() { free(s); }
        Str(const Str&) = delete;
        Str& operator=(const Str&) = delete;
    };
    // The input split at '\n' (or the end): next() returns each piece as its own exact-size C string.
    struct Lines {
        const uint8_t* d;
        size_t n, at = 0;
        Lines(const uint8_t* data, size_t size) : d(data), n(size) {}
        bool more() const { return at < n; }
        char* next() {  // caller frees
            size_t e = at;
            while (e < n && d[e] != '\n') e++;
            char* s = (char*)malloc(e - at + 1);
            memcpy(s, d + at, e - at);
            s[e - at] = 0;
            at = e < n ? e + 1 : e;
            return s;
        }
    };
}  // namespace fuzz
