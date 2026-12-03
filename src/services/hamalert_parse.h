#pragma once
#include <stddef.h>

// HamAlert telnet spot lines ("DX de <spotter>: <freq> <call> <rest>"). Host-safe: unit-tested in
// test/test_parsers. Replaces an sscanf call (scanf adds ~10 KB to the firmware).
namespace services {
    namespace hamalert {

        struct SpotFields {
            char spotter[16];
            char freq[16];
            char call[16];
            char rest[80];  // comment and time, e.g. "FT8 -12 dB 1712Z"; may be empty
        };

        // Splits a spot line. Returns how many fields were read, like the sscanf it replaces
        // ("DX de %15[^:]: %15s %15s %79[^\r\n]"): 3 or 4 for a spot, fewer otherwise.
        int split_spot(const char* line, SpotFields& out);

        // A spot in JSON (after `set/json`; owner 2026-12-03). type: SOTA, POTA, WWFF or DXCC; info: the
        // reference and name, or the country; cq: the DX station's CQ zone, 0 if none (for "~" distances).
        struct JsonSpot {
            char call[16];
            char freq[12];  // MHz as sent, e.g. "14.062"
            char mode[12];
            char time[8];
            char type[8];
            char info[36];
            int cq;
        };
        // False for anything that isn't a complete JSON object with a callsign.
        bool parse_json_spot(const char* json, JsonSpot& out);

    }  // namespace hamalert
}  // namespace services
