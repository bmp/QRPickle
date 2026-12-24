#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../core/edition_gen.h"
#include "gps_motion.h"
#include "gps_trips.h"

namespace services {
    namespace gps_trace {

        constexpr size_t RECENT_MAX = 8;
        constexpr const char* PATH = "/qrpickle/gps_trace.csv";
        constexpr const char* PREVIOUS_PATH = "/qrpickle/gps_trace.1.csv";

        enum class State : uint8_t { Waiting,
                                     WaitingMovement,
                                     Recording,
                                     Ignored,
                                     NoFix,
                                     NoSlot,
                                     NoCard,
                                     Busy,
                                     LowMemory,
                                     WriteFailed };

        struct Point {
            uint64_t elapsed_s = 0;
            uint32_t utc = 0;
            int32_t lat_e6 = 0, lon_e6 = 0;
            int32_t speed_kn10 = -1, course10 = -1;
        };

        struct Snapshot {
            State state = State::Waiting;
            gps_motion::State motion = gps_motion::State::Unknown;
            uint32_t writes = 0, failures = 0;
            uint64_t last_write_elapsed_s = 0;
            uint8_t recent_count = 0;
            Point recent[RECENT_MAX] = {};
        };

        enum class ReadResult : uint8_t { Ok,
                                          NoCard,
                                          Busy,
                                          LowMemory };
    }  // namespace gps_trace
}  // namespace services

#if QRP_HAS(GPS)
namespace services {
    namespace gps_trace {
        void update();  // main loop; movement and write-rate limits are in gps_motion.h
        Snapshot snapshot();
        gps_motion::State motion();  // any task: moving or still, without the snapshot's ~300 B copy
        const char* state_name(State state);
        const char* motion_name(gps_motion::State state);
        // Main loop only (the GPS screen): both trace files, the previous one first, line by line into b (then
        // b.finish()) or p. Busy while a download holds the network or another task has the card (gps_trips.h).
        ReadResult read_trips(gps_trips::Builder& b);
        ReadResult read_trip_points(gps_trips::Picker& p);
        uint32_t last_read_ms();  // how long the latest of the two took (/api/gps/traces read_ms)
#if defined(QRP_SCREEN_TOOLS) && QRP_HAS(SD)
        void set_demo(bool on);  // screenshot build: made-up trips instead of the card (/api/debug/demo_trace)
#endif
    }  // namespace gps_trace
}  // namespace services
#else
namespace services {
    namespace gps_trace {
        inline void update() {}
        inline Snapshot snapshot() { return {}; }
        inline gps_motion::State motion() { return gps_motion::State::Unknown; }
        inline const char* state_name(State) { return "not in this edition"; }
        inline const char* motion_name(gps_motion::State) { return "unknown"; }
        inline ReadResult read_trips(gps_trips::Builder&) { return ReadResult::NoCard; }
        inline ReadResult read_trip_points(gps_trips::Picker&) { return ReadResult::NoCard; }
        inline uint32_t last_read_ms() { return 0; }
    }
}
#endif
