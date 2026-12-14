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
            nmea::State state;  // Off when this edition or board has none
            uint8_t sats;  // satellites in use (the last GGA); 0 before one
            uint32_t good, bad;  // checked lines, and lines that failed the check
        };
        Status status();  // any task

        // "off", "listening", "no data", "searching", "fix" (/api/status, /api/board).
        const char* state_name(nmea::State s);
    }  // namespace gps
}  // namespace hw
