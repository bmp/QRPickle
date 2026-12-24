#pragma once
// The v0.4 GPS's NMEA text (its TX into the board's gps_rx pin, 9600 baud): lines checked by their checksum,
// whether it has a fix, how many satellites it uses, and the position (RMC, GGA). Host-safe (test/test_parsers, test/fuzz/fuzz_nmea.cpp):
// hw/gps reads the UART and feeds these; nothing here touches a pin.
#include <stddef.h>
#include <stdint.h>
#include "../core/utc_time.h"

namespace hw {
    namespace nmea {

        constexpr size_t SENTENCE_MAX = 82;  // NMEA 0183: at most 82 characters from '$' to the line end
        // Every system's satellites together (GPS + GLONASS here: 22 indoors, over 30 outdoors with more systems).
        constexpr uint8_t MAX_SATELLITES_IN_VIEW = 32;
        constexpr uint8_t MAX_GSV_SYSTEMS = 6;  // GP, GL, GA, GB/BD, GQ, GI
        constexpr uint32_t GSV_FRESH_MS = 10000;  // satellite data older than this does not count

        struct Satellite {
            uint8_t id = 0;
            int8_t elevation = -1;
            uint16_t azimuth = 0;
            uint8_t snr = 0;
            bool has_snr = false;
            uint16_t talker = 0;  // the GSV line's two-letter system ("GP" GPS, "GL" GLONASS): IDs repeat across systems
        };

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

        // A decimal field ("123.45") as an integer scaled by 10^`decimals` (123.45, 1 -> 1234; extra digits cut).
        // False when empty or not a plain number. No sscanf (the firmware keeps it out: flash).
        inline bool fixed(const char* f, size_t len, int decimals, int32_t& out) {
            if (!len) return false;
            size_t i = 0;
            bool neg = false;
            if (f[0] == '-') {
                neg = true;
                i = 1;
            }
            int64_t v = 0;
            int frac = -1, digits = 0;  // -1: before the point
            for (; i < len; i++) {
                if (f[i] == '.' && frac < 0) {
                    frac = 0;
                    continue;
                }
                if (f[i] < '0' || f[i] > '9') return false;
                if (frac >= decimals) continue;
                if (++digits > 12) return false;
                v = v * 10 + (f[i] - '0');
                if (frac >= 0) frac++;
            }
            if (!digits) return false;
            for (int k = frac < 0 ? 0 : frac; k < decimals; k++) v *= 10;
            if (v > INT32_MAX) return false;  // a long field: "not given", not a wrapped number
            out = (int32_t)(neg ? -v : v);
            return true;
        }

        // "ddmm.mmmm" (latitude, 2 degree digits) or "dddmm.mmmm" (longitude, 3) and N/S or E/W -> millionths of a
        // degree, south and west negative. False when empty or out of range.
        inline bool coord(const char* f, size_t len, const char* hemi, size_t hlen, int deg_digits, int32_t& out_e6) {
            if (len < (size_t)deg_digits + 2 || hlen != 1) return false;
            int32_t deg = 0, min_e5 = 0;
            if (!fixed(f, (size_t)deg_digits, 0, deg) || !fixed(f + deg_digits, len - (size_t)deg_digits, 5, min_e5)) return false;
            if (min_e5 < 0 || min_e5 >= 6000000 || deg < 0) return false;
            const int64_t e6 = (int64_t)deg * 1000000 + ((int64_t)min_e5 + 3) / 6;  // minutes x 10^5 / 60 = degrees x 10^6, rounded
            const char h = hemi[0];
            const int32_t limit = deg_digits == 2 ? 90000000 : 180000000;
            if (e6 > limit) return false;
            if (h == 'S' || h == 'W') out_e6 = (int32_t)-e6;
            else if (h == 'N' || h == 'E') out_e6 = (int32_t)e6;
            else return false;
            return true;
        }

        // What the GPS reports, from the checked lines seen so far.
        struct Tracker {
            uint32_t good = 0, bad = 0;  // checked lines, and lines that failed the check (noise, a loose wire)
            uint64_t last_good_ms = 0;  // monotonic milliseconds; 0 = none yet
            bool fix = false;  // the last RMC said A (valid)
            uint8_t sats = 0;  // the last GGA's satellites in use
            uint64_t gga_ms = 0;
            uint8_t satellites_in_view = 0, satellite_records = 0;
            bool have_gsv = false;
            uint64_t gsv_ms = 0;
            uint8_t gsv_total_messages = 0, gsv_next_message = 0;
            uint16_t gsv_talker = 0;  // the system whose group is arriving
            struct GsvSystem {
                uint16_t talker = 0;
                uint8_t in_view = 0;
                uint64_t ms = 0;  // when its latest group started
            } gsv_system[MAX_GSV_SYSTEMS] = {};
            Satellite satellite[MAX_SATELLITES_IN_VIEW] = {};
            // The position, from the last valid RMC (lat/lon, speed, course) and GGA (quality, HDOP, altitude).
            bool have_pos = false;  // lat/lon from a valid RMC (kept, as the last known, when the fix goes)
            int32_t lat_e6 = 0, lon_e6 = 0;  // millionths of a degree, south and west negative
            uint64_t pos_ms = 0;  // monotonic milliseconds when that RMC came
            bool utc_valid = false;  // the latest RMC said A and carried a valid UTC time/date
            uint32_t utc_epoch = 0;  // UTC seconds from RMC; independent of the location-quality gate
            uint64_t utc_ms = 0;
            uint32_t utc_seq = 0;  // increments only for a valid RMC UTC/date sample
            int32_t speed_kn10 = -1, course10 = -1;  // tenths of a knot / degree; -1: not given
            uint8_t quality = 0;  // GGA fix quality: 0 none, 1 GPS, 2 DGPS/SBAS, 6 estimated
            int32_t hdop10 = -1;  // tenths; -1: not given
            bool have_alt = false;
            int32_t alt_dm = 0;  // altitude above mean sea level, tenths of a metre

            bool line(const char* s, size_t n, uint64_t now_ms) {
                if (!checksum_ok(s, n)) {
                    if (n) bad++;
                    return false;
                }
                good++;
                last_good_ms = now_ms ? now_ms : 1;
                const char* f;
                size_t len;
                if (is_type(s, n, "TXT") && field(s, n, 4, f, len) &&
                    ((len >= 3 && f[0] == 'H' && f[1] == 'W' && f[2] == ' ') ||
                     (len >= 5 && f[0] == 'F' && f[1] == 'W' && f[2] == 'V' && f[3] == 'E' && f[4] == 'R')))
                    return true;
                if (is_type(s, n, "RMC") && field(s, n, 2, f, len)) {
                    fix = len == 1 && f[0] == 'A';
                    utc_valid = false;
                    if (fix) {
                        uint32_t epoch;
                        if (rmc_utc(s, n, epoch)) {
                            utc_valid = true;
                            utc_epoch = epoch;
                            utc_ms = now_ms ? now_ms : 1;
                            ++utc_seq;
                        }
                        rmc(s, n, now_ms);
                    }
                }
                if (is_type(s, n, "GGA")) gga(s, n, now_ms);
                if (is_type(s, n, "GSV")) gsv(s, n, now_ms);
                return false;
            }

        private:
            bool rmc_utc(const char* s, size_t n, uint32_t& epoch) const {
                const char *time, *date;
                size_t time_len, date_len;
                return field(s, n, 1, time, time_len) && field(s, n, 9, date, date_len) &&
                       core::utc_time::parse_rmc(time, time_len, date, date_len, epoch);
            }

            void rmc(const char* s, size_t n, uint64_t now_ms) {
                const char *la, *ns, *lo, *ew, *f;
                size_t lal, nsl, lol, ewl, len;
                int32_t lat, lon;
                if (!field(s, n, 3, la, lal) || !field(s, n, 4, ns, nsl) || !field(s, n, 5, lo, lol) || !field(s, n, 6, ew, ewl)) return;
                if (!coord(la, lal, ns, nsl, 2, lat) || !coord(lo, lol, ew, ewl, 3, lon)) return;
                lat_e6 = lat;
                lon_e6 = lon;
                have_pos = true;
                pos_ms = now_ms ? now_ms : 1;
                int32_t v;
                speed_kn10 = field(s, n, 7, f, len) && fixed(f, len, 1, v) && v >= 0 ? v : -1;
                course10 = field(s, n, 8, f, len) && fixed(f, len, 1, v) && v >= 0 && v < 3600 ? v : -1;
            }
            void gga(const char* s, size_t n, uint64_t now_ms) {
                const char* f;
                size_t len;
                int32_t v;
                gga_ms = now_ms ? now_ms : 1;
                quality = field(s, n, 6, f, len) && len == 1 && f[0] >= '0' && f[0] <= '8' ? (uint8_t)(f[0] - '0') : 0;
                sats = field(s, n, 7, f, len) && len <= 2 && fixed(f, len, 0, v) && v >= 0 ? (uint8_t)v : 0;
                hdop10 = field(s, n, 8, f, len) && fixed(f, len, 1, v) && v >= 0 ? v : -1;
                if (quality && field(s, n, 9, f, len) && fixed(f, len, 1, v) && v > -10000 && v < 100000) {
                    alt_dm = v;
                    have_alt = true;
                }
            }
            // The receiver sends one GSV group per system each second ($GPGSV 1..4 for GPS, then $GLGSV 1..2 for
            // GLONASS). A group replaces only its own system's satellites; a system silent for GSV_FRESH_MS is dropped.
            void gsv(const char* s, size_t n, uint64_t now_ms) {
                const char *f, *total_field, *count_field;
                size_t len, total_len, count_len;
                int32_t total_msgs, message, total_sats;
                if (!field(s, n, 1, total_field, total_len) || !fixed(total_field, total_len, 0, total_msgs) ||
                    !field(s, n, 2, count_field, count_len) || !fixed(count_field, count_len, 0, message) ||
                    !field(s, n, 3, f, len) || !fixed(f, len, 0, total_sats) || total_msgs < 1 ||
                    total_msgs > 9 || message < 1 || message > total_msgs || total_sats < 0 || total_sats > 99)
                    return;
                const uint16_t talker = (uint16_t)((uint8_t)s[1] << 8 | (uint8_t)s[2]);
                const uint64_t ms = now_ms ? now_ms : 1;
                if (message == 1) {
                    GsvSystem* sys = nullptr;
                    for (auto& g : gsv_system) {
                        if (g.talker && ms - g.ms > GSV_FRESH_MS) drop_system(g);  // stopped sending
                        if (g.talker == talker) sys = &g;
                    }
                    if (!sys)
                        for (auto& g : gsv_system)
                            if (!g.talker) {
                                sys = &g;
                                break;
                            }
                    if (!sys) return;  // more systems than slots: ignored
                    drop_system(*sys);
                    sys->talker = talker;
                    sys->in_view = (uint8_t)total_sats;
                    sys->ms = ms;
                    have_gsv = true;
                    gsv_talker = talker;
                    gsv_total_messages = (uint8_t)total_msgs;
                    gsv_next_message = 1;
                    count_in_view();
                }
                if (message != gsv_next_message || talker != gsv_talker) return;
                gsv_ms = ms;
                // Up to 4 satellites per line; the last line carries the rest. NMEA 4.10 adds a signal ID after them,
                // which must not be read as a satellite.
                const int32_t left = total_sats - (message - 1) * 4;
                const int blocks = left < 0 ? 0 : (left > 4 ? 4 : (int)left);
                for (int i = 0; i < blocks; i++) {
                    const int base = 4 + i * 4;
                    int32_t id, el, az, snr;
                    size_t id_len, el_len, az_len, snr_len;
                    const char *id_f, *el_f, *az_f, *snr_f;
                    if (!field(s, n, base, id_f, id_len) || !id_len) break;
                    if (!fixed(id_f, id_len, 0, id) || id < 1 || id > 255) continue;
                    if (satellite_records >= MAX_SATELLITES_IN_VIEW) continue;
                    Satellite& sat = satellite[satellite_records++];
                    sat.id = (uint8_t)id;
                    sat.talker = talker;
                    sat.elevation = field(s, n, base + 1, el_f, el_len) && fixed(el_f, el_len, 0, el) &&
                                            el >= 0 && el <= 90
                                        ? (int8_t)el
                                        : -1;
                    sat.azimuth = field(s, n, base + 2, az_f, az_len) && fixed(az_f, az_len, 0, az) &&
                                          az >= 0 && az < 360
                                      ? (uint16_t)az
                                      : 0;
                    sat.has_snr = field(s, n, base + 3, snr_f, snr_len) && fixed(snr_f, snr_len, 0, snr) &&
                                  snr >= 0 && snr <= 99;
                    sat.snr = sat.has_snr ? (uint8_t)snr : 0;
                }
                gsv_next_message = message == gsv_total_messages ? 0 : (uint8_t)(message + 1);
            }
            // Removes one system's satellites from the list, keeping the others in order.
            void drop_system(GsvSystem& g) {
                uint8_t k = 0;
                for (uint8_t i = 0; i < satellite_records; i++)
                    if (satellite[i].talker != g.talker) satellite[k++] = satellite[i];
                satellite_records = k;
                g = GsvSystem{};
                count_in_view();
            }
            void count_in_view() {
                unsigned total = 0;
                for (const auto& g : gsv_system) total += g.in_view;
                satellites_in_view = total > 255 ? 255 : (uint8_t)total;
            }
        };

        // Shown on the System screen, /api/status and the board report.
        enum class State : uint8_t { Off,  // this edition or board has no GPS: nothing listened to
                                     Listening,  // nothing yet, still within the first QUIET_MS
                                     NoData,  // no good line for QUIET_MS: not fitted, or its TX wire is off
                                     Searching,  // lines arrive, no fix
                                     Fix };
        constexpr uint32_t QUIET_MS = 5000;  // the GPS sends every second: 5 s without a good line means none
        // The fix rules (owner 2026-12-24): trust the receiver's own fix, like other GPS projects; the receiver
        // already weighs signal strength. Transmitted and logged positions also need a moderate DOP.
        constexpr uint8_t POSITION_MIN_SATELLITES = 4;
        constexpr int32_t FIX_MAX_HDOP10 = 50;  // tenths: HDOP 5.0, roughly 15-25 m

        // A usable position (display, grid square, lookups): the receiver says fix (RMC "A", GGA quality 1 GPS or
        // 2 SBAS-corrected), both lines fresh, and at least POSITION_MIN_SATELLITES in use.
        inline bool position_quality_ok(bool rmc_valid, bool have_position, uint32_t position_age_ms, bool have_gga,
                                        uint32_t gga_age_ms, uint8_t quality, uint8_t satellites_used) {
            if (!rmc_valid || !have_position || position_age_ms > QUIET_MS || !have_gga || gga_age_ms > QUIET_MS)
                return false;
            return (quality == 1 || quality == 2) && satellites_used >= POSITION_MIN_SATELLITES;
        }

        // The strict fix (the APRS beacon, SD traces, movement): a usable position with HDOP at most FIX_MAX_HDOP10.
        inline bool fix_quality_ok(bool rmc_valid, bool have_position, uint32_t position_age_ms, bool have_gga,
                                   uint32_t gga_age_ms, uint8_t quality, uint8_t satellites_used, int32_t hdop10) {
            return position_quality_ok(rmc_valid, have_position, position_age_ms, have_gga, gga_age_ms, quality,
                                       satellites_used) &&
                   hdop10 >= 0 && hdop10 <= FIX_MAX_HDOP10;
        }

        // From the two values it needs, so callers on small task stacks don't copy a Tracker.
        inline State state(uint64_t last_good_ms, bool fix, bool listening, uint64_t now_ms, uint64_t started_ms) {
            if (!listening) return State::Off;
            if (!last_good_ms) return now_ms - started_ms < QUIET_MS ? State::Listening : State::NoData;
            if (now_ms - last_good_ms >= QUIET_MS) return State::NoData;
            return fix ? State::Fix : State::Searching;
        }
        inline State state(const Tracker& t, bool listening, uint64_t now_ms, uint64_t started_ms) {
            return state(t.last_good_ms, t.fix, listening, now_ms, started_ms);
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
