// The GPS's NMEA bytes (hw/gps_nmea.h): the line reader fed byte by byte, each finished line into the tracker,
// and the checksum, field and type checks on the raw input.
#include "fuzz_util.h"
#include "hw/gps_nmea.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Str in(d, n);
    hw::nmea::checksum_ok(in.s, n);
    const char* f;
    size_t len;
    hw::nmea::field(in.s, n, 7, f, len);
    hw::nmea::is_type(in.s, n, "GGA");
    hw::nmea::LineReader r;
    hw::nmea::Tracker t;
    for (size_t i = 0; i < n; i++)
        if (r.feed(in.s[i])) t.line(r.buf, r.n, (uint64_t)i * 100);  // 100 ms a byte: reaches GSV_FRESH_MS
    hw::nmea::state(t, true, (uint32_t)n, 0);
    return 0;
}
