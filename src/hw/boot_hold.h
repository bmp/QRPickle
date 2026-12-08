#pragma once
// Factory reset by holding BOOT (owner 2026-12-02/03): when a held button counts, host-tested
// (test/test_boards). The main loop feeds it the button and the time; ui/factory_reset.cpp shows the
// countdown and erases.
#include <stdint.h>

namespace hw {
    namespace boot_hold {

        constexpr uint32_t SHOW_AFTER_MS = 1000;  // a shorter press does nothing
        constexpr uint32_t COUNTDOWN_MS = 5000;  // "Factory reset in N s. Release BOOT to cancel."
        constexpr uint32_t MAX_GAP_MS = 500;  // checks further apart than this: count from the start

        enum class Phase : uint8_t { Idle,
                                     Held,  // pressed, not long enough to show anything
                                     Countdown,
                                     Erase };

        struct State {
            Phase phase;
            uint8_t seconds_left;  // during the countdown, 5..1
        };

        class Tracker {
        public:
            // pressed: the button now; now_ms: millis().
            State update(bool pressed, uint32_t now_ms) {
                const bool gap = now_ms - last_ms_ > MAX_GAP_MS;
                last_ms_ = now_ms;
                if (!pressed) {
                    armed_ = true;  // seen released: a USB adapter holding the pin since boot can't trigger it
                    held_ = false;
                    return {Phase::Idle, 0};
                }
                if (!armed_) return {Phase::Idle, 0};
                if (!held_ || gap) {  // a busy loop can't skip the countdown: start again
                    held_ = true;
                    since_ms_ = now_ms;
                }
                const uint32_t t = now_ms - since_ms_;
                if (t < SHOW_AFTER_MS) return {Phase::Held, 0};
                if (t >= SHOW_AFTER_MS + COUNTDOWN_MS) return {Phase::Erase, 0};
                const uint32_t left = SHOW_AFTER_MS + COUNTDOWN_MS - t;
                return {Phase::Countdown, (uint8_t)((left + 999) / 1000)};
            }

        private:
            bool armed_ = false, held_ = false;
            uint32_t since_ms_ = 0, last_ms_ = 0;
        };

    }  // namespace boot_hold
}  // namespace hw
