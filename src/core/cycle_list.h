#pragma once
// The screens and tabs screen cycling can show: the one list (owner 2026-12-03: it was hand-copied in the
// settings, screen_cycle.cpp and the web console, and HamAlert, the APRS list, Satellites and new tabs were
// missing). screen_cycle.cpp shows an entry; config validates the setting against it; the web console gets
// it from GET /api/cycle_list. A screen an edition leaves out: built(). A new screen or tab: ask the owner
// whether it cycles, then add it here only.
// ids are stored (setting bits and order): never renumber; new entries get the next id. Host-safe.
#include <stddef.h>
#include <stdint.h>
#include "edition_gen.h"

namespace cycle_list {

    enum class Target : uint8_t { Dashboard,
                                  Band,
                                  Weather,
                                  Dx,
                                  Pota,
                                  Sota,
                                  AprsRadar,
                                  HamAlert,
                                  Aprs,
                                  Satellites,
                                  Psk,
                                  Gps };

    struct Entry {
        uint8_t id;
        Target target;
        int8_t tab;  // the tab to open, -1 = the page as it opens
        const char* name;  // in the web console
    };

    // In the web console's default order. ids 0-6: the screens cycling had before v0.3.3.
    constexpr Entry ENTRIES[] = {
        {0, Target::Dashboard, -1, "Dashboard"},
        {1, Target::Band, 0, "Band Conditions: BANDS"},
        {7, Target::Band, 1, "Band Conditions: SOLAR"},
        {8, Target::Band, 2, "Band Conditions: VHF"},
        {2, Target::Weather, 0, "Weather: LOCAL"},
        {9, Target::Weather, 1, "Weather: ONLINE"},
        {10, Target::Weather, 2, "Weather: FORECAST"},
        {11, Target::Weather, 3, "Weather: NEARBY"},
        {3, Target::Dx, -1, "DX Cluster"},
        {4, Target::Pota, -1, "POTA"},
        {5, Target::Sota, -1, "SOTA"},
        {12, Target::HamAlert, -1, "HamAlert"},
        {13, Target::Aprs, -1, "APRS stations"},
        {6, Target::AprsRadar, -1, "APRS Radar"},
        {14, Target::Satellites, -1, "Satellites"},
        {15, Target::Psk, -1, "PSK"},  // v0.3.5
        {16, Target::Gps, -1, "GPS"},  // v0.4 Portable; ids from 16 need the 32-bit setting (v0.4.x)
    };
    constexpr size_t COUNT = sizeof(ENTRIES) / sizeof(ENTRIES[0]);
    static_assert(COUNT <= 31, "a 32-bit mask; the web console's 1 << id turns negative at id 31");

    inline const Entry* find(uint8_t id) {
        for (const Entry& e : ENTRIES)
            if (e.id == id) return &e;
        return nullptr;
    }

    // The mask bit of the first entry showing `t` (the lists that cycling keeps: DX, POTA, SOTA).
    inline uint32_t bit_of(Target t) {
        for (const Entry& e : ENTRIES)
            if (e.target == t) return 1ul << e.id;
        return 0;
    }

    constexpr uint32_t ALL_BITS = (uint32_t)((1ull << COUNT) - 1);

    // Whether this edition has the screen (docs/features.toml). An entry that isn't built stays in the table, so
    // its tick and place in the order are kept for an edition that has it; cycling skips it and the web console
    // hides it (GET /api/cycle_list "built").
    constexpr bool built(Target t) {
        switch (t) {
            case Target::Band:       return QRP_HAS(BANDS);
            case Target::Weather:    return QRP_HAS(WEATHER);
            case Target::Dx:         return QRP_HAS(DX);
            case Target::Pota:
            case Target::Sota:       return QRP_HAS(XOTA);
            case Target::HamAlert:   return QRP_HAS(HAMALERT);
            case Target::Aprs:
            case Target::AprsRadar:  return QRP_HAS(APRS);
            case Target::Satellites: return QRP_HAS(SATELLITES);
            case Target::Psk:        return QRP_HAS(PSK);
            case Target::Gps:        return QRP_HAS(GPS);
            default:                 return true;  // the Dashboard
        }
    }

    // The mask bits of the entries this edition has.
    constexpr uint32_t built_bits() {
        uint32_t m = 0;
        for (const Entry& e : ENTRIES)
            if (built(e.target)) m |= 1ul << e.id;
        return m;
    }

}  // namespace cycle_list
