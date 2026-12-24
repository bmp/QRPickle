#pragma once
// v0.4's GPS (NEO-M8N): its TX reaches the board list's gps.rx pin (the 2-USB CYD: IO35 on P3, through R3).
// Receive only, 9600 baud, on UART2. Listened to from boot (owner rule 2026-12-04: a safe probe: an input-only
// pin, nothing driven, the board list's pin-conflict check); "found" means checked NMEA lines arrive. Parsing:
// gps_nmea.h (host-tested). begin() and update() on the main loop; the getters from any task.
#include "gps_nmea.h"
#include <stdint.h>

namespace hw {
    namespace gps {
        void begin();  // setup(): starts UART2 on gps.rx when the edition and the board have a GPS
        void update();  // main loop: reads what arrived (non-blocking)

        struct Status {
            nmea::State state = nmea::State::Off;  // Off when this edition or board has none
            bool fix = false;  // usable and HDOP within nmea::FIX_MAX_HDOP10: APRS beacons, SD traces, movement
            bool position_usable = false;  // the receiver's own fresh fix (nmea::position_quality_ok): display, lookups
            uint8_t sats = 0;  // satellites in use (the last GGA); 0 before one
            bool have_gga = false;
            uint32_t gga_age_ms = 0;
            uint8_t satellites_in_view = 0;
            bool have_gsv = false;
            uint32_t gsv_age_ms = 0;
            uint32_t good = 0, bad = 0;  // checked lines, and lines that failed the check
            bool have_position = false;  // coordinates from the last valid RMC; may be stale when fix is false
            int32_t lat_e6 = 0, lon_e6 = 0;  // millionths of a degree; south and west are negative
            uint32_t position_age_ms = 0;  // since that RMC; saturated at UINT32_MAX, 0 when no position
            bool utc_valid = false;  // latest RMC has valid status and fresh UTC/date fields
            bool have_utc = false;
            uint32_t utc_epoch = 0;
            uint32_t utc_age_ms = 0;
            uint32_t utc_seq = 0;
            int32_t speed_kn10 = -1, course10 = -1;  // tenths of a knot / degree; -1: not given
            uint8_t quality = 0;  // latest GGA fix quality
            int32_t hdop10 = -1;  // latest GGA HDOP in tenths; -1: not given
            bool have_alt = false;
            int32_t alt_dm = 0;  // latest parsed GGA altitude in tenths of a metre
        };
        Status status();  // any task; position and fix fields are a consistent snapshot

        // The satellites in view, every system (the GPS page, /api/status). Apart from Status, which every
        // position lookup copies on small task stacks.
        struct Sky {
            uint8_t records = 0;
            nmea::Satellite satellite[nmea::MAX_SATELLITES_IN_VIEW] = {};
        };
        void sky(Sky& out);  // any task; by reference, so no copy lands on a small stack

        // "off", "listening", "no data", "searching", "fix" (/api/status, /api/board).
        const char* state_name(nmea::State s);
#ifdef QRP_GPS_RAW
        // Test builds only (never release): the last complete lines ('$' to the line end, at most SENTENCE_MAX, each
        // ended with '\n'), oldest first, checksum not checked; noise and over-long lines aren't kept. Returns the length.
        size_t copy_raw(char* out, size_t cap);
#endif
    }  // namespace gps
}  // namespace hw
