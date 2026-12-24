#pragma once
#include "../core/geo.h"
#include <stdint.h>

namespace services {
    namespace gps_motion {

        enum class State : uint8_t { Unknown,
                                     Still,
                                     Moving };
        constexpr int32_t MOVING_KN10 = 15;  // 1.5 kn
        constexpr int32_t STILL_KN10 = 5;  // 0.5 kn; between thresholds retains the prior state
        constexpr uint8_t MOVING_CONFIRM_SAMPLES = 3;
        constexpr uint8_t STILL_CONFIRM_SAMPLES = 3;
        constexpr float MOVING_CONFIRM_DISTANCE_M = 30.0f;
        constexpr uint64_t MOVING_CONFIRM_WINDOW_S = 60;
        constexpr float MIN_SPEED_DISPLACEMENT_RATIO = 0.5f;
        constexpr float MAX_SPEED_DISPLACEMENT_RATIO = 2.5f;
        constexpr float SPEED_DISPLACEMENT_TOLERANCE_MPS = 1.0f;

        // Two satellites beyond the four a fix needs. With 4-5 under a weak sky the receiver reports speed and position
        // jumps that agree with each other, so the checks above pass a box that never moved (docs/DEBUGGING.md, GPS data).
        constexpr uint8_t MOTION_MIN_SATELLITES = 6;
        inline bool motion_fix_ok(bool fix, uint8_t sats_used) { return fix && sats_used >= MOTION_MIN_SATELLITES; }

        constexpr uint32_t TRACE_INTERVAL_S = 30;
        constexpr float TRACE_DISTANCE_M = 35.0f;

        struct Tracker {
            State state = State::Unknown;
            uint8_t moving_samples = 0, still_samples = 0;
            bool have_anchor = false;
            uint64_t anchor_s = 0;
            int32_t anchor_lat_e6 = 0, anchor_lon_e6 = 0;

            void reset() {
                state = State::Unknown;
                moving_samples = still_samples = 0;
                have_anchor = false;
                anchor_s = 0;
                anchor_lat_e6 = anchor_lon_e6 = 0;
            }

            State update(bool reliable_fix, uint64_t now_s, int32_t lat_e6, int32_t lon_e6, int32_t speed_kn10) {
                if (!reliable_fix || speed_kn10 < 0) {
                    reset();
                    return state;
                }

                if (!have_anchor || now_s < anchor_s ||
                    (state != State::Moving && now_s - anchor_s > MOVING_CONFIRM_WINDOW_S)) {
                    set_anchor(now_s, lat_e6, lon_e6);
                    state = State::Still;
                    moving_samples = still_samples = 0;
                    return state;
                }

                if (state == State::Moving) {
                    if (speed_kn10 <= STILL_KN10) {
                        if (still_samples < STILL_CONFIRM_SAMPLES) still_samples++;
                        if (still_samples >= STILL_CONFIRM_SAMPLES) {
                            state = State::Still;
                            moving_samples = still_samples = 0;
                            set_anchor(now_s, lat_e6, lon_e6);
                        }
                    } else {
                        still_samples = 0;
                        if (now_s - anchor_s > MOVING_CONFIRM_WINDOW_S) {
                            const float distance_m = distance_from_anchor(lat_e6, lon_e6);
                            if (distance_m >= MOVING_CONFIRM_DISTANCE_M &&
                                speed_consistent(distance_m, now_s - anchor_s, speed_kn10)) {
                                set_anchor(now_s, lat_e6, lon_e6);
                            } else {
                                state = State::Still;
                                moving_samples = 0;
                                set_anchor(now_s, lat_e6, lon_e6);
                            }
                        }
                    }
                    return state;
                }

                if (speed_kn10 < MOVING_KN10) {
                    state = State::Still;
                    moving_samples = 0;
                    set_anchor(now_s, lat_e6, lon_e6);
                    return state;
                }

                if (moving_samples < MOVING_CONFIRM_SAMPLES) moving_samples++;
                const float distance_m = distance_from_anchor(lat_e6, lon_e6);
                const uint64_t elapsed_s = now_s - anchor_s;
                if (moving_samples >= MOVING_CONFIRM_SAMPLES && distance_m >= MOVING_CONFIRM_DISTANCE_M && elapsed_s) {
                    if (speed_consistent(distance_m, elapsed_s, speed_kn10)) state = State::Moving;
                }
                return state;
            }

        private:
            float distance_from_anchor(int32_t lat_e6, int32_t lon_e6) const {
                return geo::distance_km(anchor_lat_e6 / 1000000.0f, anchor_lon_e6 / 1000000.0f,
                                        lat_e6 / 1000000.0f, lon_e6 / 1000000.0f) *
                       1000.0f;
            }

            static bool speed_consistent(float distance_m, uint64_t elapsed_s, int32_t speed_kn10) {
                if (!elapsed_s) return false;
                const float measured_speed_mps = distance_m / elapsed_s;
                const float reported_speed_mps = speed_kn10 * 0.0514444f;
                return measured_speed_mps >= reported_speed_mps * MIN_SPEED_DISPLACEMENT_RATIO &&
                       measured_speed_mps <= reported_speed_mps * MAX_SPEED_DISPLACEMENT_RATIO +
                                                 SPEED_DISPLACEMENT_TOLERANCE_MPS;
            }

            void set_anchor(uint64_t now_s, int32_t lat_e6, int32_t lon_e6) {
                have_anchor = true;
                anchor_s = now_s;
                anchor_lat_e6 = lat_e6;
                anchor_lon_e6 = lon_e6;
            }
        };

        inline bool trace_due(State motion, bool reliable_fix, int32_t speed_kn10, bool have_last, bool attempted,
                              uint64_t now_s, uint64_t last_attempt_s, float distance_m) {
            if (motion != State::Moving || !reliable_fix || speed_kn10 < MOVING_KN10) return false;
            if (attempted && (now_s < last_attempt_s || now_s - last_attempt_s < TRACE_INTERVAL_S)) return false;
            return !have_last || distance_m >= TRACE_DISTANCE_M;
        }
    }  // namespace gps_motion
}  // namespace services
