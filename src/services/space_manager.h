#pragma once
#include <stdint.h>
#include "space_parse.h"
#include "../core/edition_gen.h"
#if QRP_HAS(SATELLITES)

// Satellites, SSTV and ARISS contacts (docs/TASKS.md v0.2.5). Downloads the space feed built by
// .github/workflows/space-feed.yml (or config::space_url) every 6 hours into LittleFS (/space.json),
// computes the earliest passes over the station in the next 24 hours with SGP4 in a background task,
// and drives the LED pass alert. Only names, passes and events stay in RAM (~3 KB): orbits and
// frequencies are read from the file when needed (TLS needs the heap; docs/MEMORY.md).
// The CYD sends no location anywhere: the feed is the same for everyone.
namespace services {

    struct SpaceView {
        uint32_t version;  // bumped when the data or the passes change
        bool has_feed;
        uint32_t fetched_utc;  // last successful download (0 = never)
        uint32_t failed_utc;  // last download failed at (0 = it succeeded)
        uint32_t generated_utc;  // when the feed was built (also for a cached feed after a reboot)
        uint8_t sat_count, event_count, pass_count;
        bool computing;  // passes being computed
        uint32_t passes_utc;  // passes computed at (0 = not yet)
    };

    class SpaceManager {
    public:
        static void init();  // early at boot: allocates the records once
        static void update();  // main loop: schedules downloads and pass runs, LED alert
        static bool refresh_now();  // screen button; false while busy or within 15 min of the last try
        // A download or pass run is using the feed file: a filesystem image must not be written now (fs_priority.h).
        static bool files_busy();
        static const SpaceView& view();

        // The records, for screens on the main loop. Hold lock() while reading them (they are
        // replaced by background tasks); never wait on it from the main loop (timeout 0).
        static bool lock(uint32_t timeout_ms = 0);
        static void unlock();
        static const space::SatInfo* sats();
        static const space::Event* events();
        static const space::Pass* passes();
        // The ISS ground track for the world map (v0.3.6): TRACK_N points TRACK_STEP_S apart from
        // iss_track_start() (UTC; 0 = none yet), worked out with each pass run (every 30 min). Under lock().
        static constexpr int TRACK_N = 121, TRACK_STEP_S = 60;
        struct TrackPoint {
            int16_t lat10, lon10;  // tenths of a degree
        };
        static const TrackPoint* iss_track();
        static uint32_t iss_track_start();
        // A geostationary satellite has no passes: its elevation now (degrees), else -128.
        static int8_t geo_elevation(uint8_t sat_index);

        // The full record (frequencies, TLE) of satellite i from the cached feed. Reads LittleFS
        // (~13 KB scanned): call on a user action, not every frame. Don't hold lock() while calling.
        static bool load_sat(uint8_t sat_index, space::Sat& out);

        // Range rate (km/s, negative while coming closer) of `sat` from the station at each UTC time in t,
        // for Doppler (owner 2026-12-03). SGP4 on the caller's task, a few ms; false if the orbit doesn't load.
        static bool range_rates(const space::Sat& sat, const uint32_t* t, size_t n, float* out);
        // The same from the satellite's name and orbit lines (the pass detail keeps only those).
        static bool range_rates(const char* name, const char* tle1, const char* tle2, const uint32_t* t, size_t n,
                                float* out);
    };

}  // namespace services
#else  // an edition without it: callers compile, nothing runs
namespace services {
    struct SpaceView {
        uint32_t version;
        bool has_feed;
        uint32_t fetched_utc;
        uint32_t failed_utc;
        uint32_t generated_utc;
        uint8_t sat_count, event_count, pass_count;
        bool computing;
        uint32_t passes_utc;
    };
    struct SpaceManager {
        static void init() {}
        static void update() {}
        static bool refresh_now() { return false; }
        static bool files_busy() { return false; }
        static const SpaceView& view() {
            static const SpaceView none{};
            return none;
        }
        static bool lock(uint32_t = 0) { return false; }
        static void unlock() {}
        static const space::SatInfo* sats() { return nullptr; }
        static const space::Event* events() { return nullptr; }
        static const space::Pass* passes() { return nullptr; }
        static constexpr int TRACK_N = 121, TRACK_STEP_S = 60;
        struct TrackPoint {
            int16_t lat10, lon10;
        };
        static const TrackPoint* iss_track() { return nullptr; }
        static uint32_t iss_track_start() { return 0; }
        static int8_t geo_elevation(uint8_t) { return -128; }
        static bool load_sat(uint8_t, space::Sat&) { return false; }
        static bool range_rates(const space::Sat&, const uint32_t*, size_t, float*) { return false; }
        static bool range_rates(const char*, const char*, const char*, const uint32_t*, size_t, float*) { return false; }
    };
}  // namespace services
#endif  // QRP_HAS(SATELLITES)
