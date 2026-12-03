#pragma once
// The station's UTC offset in use (v0.3.5): the time zone the weather service reports for the station's
// position (summer time included) when Settings say "automatic", else the manual offset. The rule itself is
// units::offset_min() (host-tested); this keeps the latest reported zone. Every local time goes through
// offset_min() (clock, satellites, band badge, weather).
#include <stddef.h>
#include <stdint.h>

namespace local_time {

    // From a weather reply (main loop): offset in seconds and the zone's name, e.g. "Asia/Kolkata" ("" = none).
    void set_auto(int32_t offset_s, const char* tz_name);
    // The station moved or the weather service changed: the reported zone no longer applies (main loop).
    void forget_auto();
    // Whether a zone has arrived since start-up, its offset and name (any task).
    bool auto_known();
    int32_t auto_offset_s();
    void auto_name(char* out, size_t n);
    // The offset in use now, in minutes (config tz_auto + the reported zone, else tz_offset_hh).
    int16_t offset_min();

}  // namespace local_time
