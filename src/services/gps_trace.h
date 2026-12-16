#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../core/edition_gen.h"
#include "gps_motion.h"
#if QRP_HAS(GPS)

namespace services {
    namespace gps_trace {

        constexpr size_t RECENT_MAX = 8;
        constexpr const char* PATH = "/qrpickle/gps_trace.csv";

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

        void update();  // main loop; movement and write-rate limits are in gps_motion.h
        Snapshot snapshot();
        const char* state_name(State state);
        const char* motion_name(gps_motion::State state);
    }  // namespace gps_trace
}  // namespace services
#else
namespace services {
    namespace gps_trace {
        constexpr size_t RECENT_MAX = 8;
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
        constexpr const char* PATH = "/qrpickle/gps_trace.csv";
        inline void update() {}
        inline Snapshot snapshot() { return {}; }
        inline const char* state_name(State) { return "not in this edition"; }
        inline const char* motion_name(gps_motion::State) { return "unknown"; }
    }
}
#endif
