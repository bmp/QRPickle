#pragma once
// The v0.4 GPS's NMEA text (its TX into the board's gps_rx pin, 9600 baud): lines checked by their checksum,
// whether it has a fix and how many satellites it uses. Host-safe (test/test_parsers, test/fuzz/fuzz_nmea.cpp):
// hw/gps reads the UART and feeds these; nothing here touches a pin.
#include <stddef.h>
#include <stdint.h>

namespace hw {
    namespace nmea {

        constexpr size_t SENTENCE_MAX = 82;  // NMEA 0183: at most 82 characters from '$' to the line end

        inline int hex_digit(char c) {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return -1;
        }

        // "$...*HH": the XOR of everything between '$' and '*' equals HH. Line end already cut off.
        inline bool checksum_ok(const char* s, size_t n) {
            if (!s || n < 9 || n > SENTENCE_MAX || s[0] != '$' || s[n - 3] != '*') return false;  // "$GPxxx*HH" at least
            uint8_t x = 0;
            for (size_t i = 1; i < n - 3; i++) {
                const unsigned char c = (unsigned char)s[i];
                if (c < 0x20 || c > 0x7E || c == '$' || c == '*') return false;
                x ^= c;
            }
            const int hi = hex_digit(s[n - 2]), lo = hex_digit(s[n - 1]);
            return hi >= 0 && lo >= 0 && x == (uint8_t)(hi << 4 | lo);
        }

        // Field `k` (0 = the "$GxRMC" tag) of a checked line: start and length; false past the last field.
        inline bool field(const char* s, size_t n, int k, const char*& out, size_t& len) {
            size_t i = 0;
            if (n >= 3 && s[n - 3] == '*') n -= 3;  // the checksum isn't a field
            for (int f = 0; f < k; f++) {
                while (i < n && s[i] != ',') i++;
                if (i >= n) return false;
                i++;
            }
            size_t j = i;
            while (j < n && s[j] != ',') j++;
            out = s + i;
            len = j - i;
            return true;
        }

        // The sentence type after the two-letter talker ("$GNRMC" -> "RMC"; GP, GN, GL, GA, BD all count).
        inline bool is_type(const char* s, size_t n, const char* type) {
            if (n < 6) return false;
            for (int i = 0; i < 3; i++)
                if (s[3 + i] != type[i]) return false;
            return n == 6 || s[6] == ',';
        }

        // What the GPS reports, from the checked lines seen so far.
        struct Tracker {
            uint32_t good = 0, bad = 0;  // checked lines, and lines that failed the check (noise, a loose wire)
            uint32_t last_good_ms = 0;  // when the last good line came (0 = none yet)
            bool fix = false;  // the last RMC said A (valid)
            uint8_t sats = 0;  // the last GGA's satellites in use

            void line(const char* s, size_t n, uint32_t now_ms) {
                if (!checksum_ok(s, n)) {
                    if (n) bad++;
                    return;
                }
                good++;
                last_good_ms = now_ms ? now_ms : 1;
                const char* f;
                size_t len;
                if (is_type(s, n, "RMC") && field(s, n, 2, f, len)) fix = len == 1 && f[0] == 'A';
                if (is_type(s, n, "GGA") && field(s, n, 7, f, len)) {
                    unsigned v = 0;
                    for (size_t i = 0; i < len && i < 2; i++) {
                        if (f[i] < '0' || f[i] > '9') return;
                        v = v * 10 + (unsigned)(f[i] - '0');
                    }
                    if (len <= 2) sats = (uint8_t)v;
                }
            }
        };

        // Shown on the System screen, /api/status and the board report.
        enum class State : uint8_t { Off,  // this edition or board has no GPS: nothing listened to
                                     Listening,  // nothing yet, still within the first QUIET_MS
                                     NoData,  // no good line for QUIET_MS: not fitted, or its TX wire is off
                                     Searching,  // lines arrive, no fix
                                     Fix };
        constexpr uint32_t QUIET_MS = 5000;  // the GPS sends every second: 5 s without a good line means none

        inline State state(const Tracker& t, bool listening, uint32_t now_ms, uint32_t started_ms) {
            if (!listening) return State::Off;
            if (!t.last_good_ms) return now_ms - started_ms < QUIET_MS ? State::Listening : State::NoData;
            if (now_ms - t.last_good_ms >= QUIET_MS) return State::NoData;
            return t.fix ? State::Fix : State::Searching;
        }

        // Builds lines from the UART's bytes: '$' starts one, CR or LF ends it; an over-long line is dropped.
        struct LineReader {
            char buf[SENTENCE_MAX + 1] = {};
            size_t n = 0;
            bool skipping = false, ready = false;

            // True when `c` finished a line: it is in buf[0..n), NUL-terminated, until the next feed().
            bool feed(char c) {
                if (ready) {
                    ready = false;
                    n = 0;
                }
                if (c == '$') {
                    buf[0] = c;
                    n = 1;
                    skipping = false;
                    return false;
                }
                if (c == '\r' || c == '\n') {
                    ready = n > 0 && !skipping;
                    if (ready) buf[n] = '\0';
                    else n = 0;
                    skipping = false;
                    return ready;
                }
                if (n == 0 || skipping) return false;
                if (n >= SENTENCE_MAX) {
                    skipping = true;
                    n = 0;
                    return false;
                }
                buf[n++] = c;
                return false;
            }
        };

    }  // namespace nmea
}  // namespace hw
