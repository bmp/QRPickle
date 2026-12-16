#pragma once
#include <stdint.h>

namespace services {
    namespace gps_motion {

        enum class State : uint8_t { Unknown,
                                     Still,
                                     Moving };
        constexpr int32_t MOVING_KN10 = 15;  // 1.5 kn
        constexpr int32_t STILL_KN10 = 5;  // 0.5 kn; between thresholds retains the prior state

        inline State update(State previous, bool fresh_fix, int32_t speed_kn10) {
            if (!fresh_fix || speed_kn10 < 0) return State::Unknown;
            if (previous == State::Moving) return speed_kn10 <= STILL_KN10 ? State::Still : State::Moving;
            return speed_kn10 >= MOVING_KN10 ? State::Moving : State::Still;
        }

        constexpr uint32_t TRACE_INTERVAL_S = 30;
        constexpr float TRACE_DISTANCE_M = 25.0f;

        inline bool trace_due(bool have_last, bool attempted, uint64_t now_s, uint64_t last_attempt_s, float distance_m) {
            if (attempted && (now_s < last_attempt_s || now_s - last_attempt_s < TRACE_INTERVAL_S)) return false;
            return !have_last || distance_m >= TRACE_DISTANCE_M;
        }
    }  // namespace gps_motion
}  // namespace services
