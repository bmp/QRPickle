#pragma once
// The home button's tap / hold logic (host-tested: test/test_home_hold). A tap goes home; holding it for
// HOLD_MS takes a screenshot. A resistive panel loses contact for a moment during a firm press (the owner's
// test, 2026-12-05: a firm hold went home), so a release starts a GRACE period: a new press within it continues
// the same hold, and the tap is decided only when the grace has passed.
#include <stdint.h>

namespace ui {

    class HoldTracker {
    public:
        enum class Action : uint8_t { None,
                                      Tap,
                                      Screenshot };
        static constexpr uint32_t HOLD_MS = 2000, GRACE_MS = 250;

        // shots false: an edition without screenshots (docs/features.toml SD); a hold of any length is a tap.
        explicit HoldTracker(bool shots = true) : shots(shots) {}

        void press(uint32_t now) {
            const bool continues = active && !pressed && now - released_at <= GRACE_MS;
            if (!continues) {
                hold_start = now;
                fired = false;
            }
            active = pressed = true;
            pending_tap = false;
        }

        // lost: LVGL's PRESS_LOST (an input reset or a wait-for-release; sliding off the button still sends
        // RELEASED with LVGL's press lock): never a tap, but a quick return continues.
        void release(uint32_t now, bool lost) {
            if (!pressed) return;
            pressed = false;
            released_at = now;
            // After the screenshot the hold stays active through the grace, so a contact drop while the finger is
            // still down continues it (no tap, no second screenshot; review 2026-12-05).
            pending_tap = !fired && !lost;
        }

        // Another object was pressed after the release: the home tap must not override it (review 2026-12-05).
        void cancel_tap() { pending_tap = false; }

        // Call often (every LVGL event and a timer); returns what to do now.
        Action poll(uint32_t now) {
            if (shots && pressed && !fired && now - hold_start >= HOLD_MS) {
                fired = true;
                return Action::Screenshot;
            }
            if (active && !pressed && now - released_at > GRACE_MS) {
                active = false;
                if (pending_tap && !fired) {
                    pending_tap = false;
                    return Action::Tap;
                }
            }
            return Action::None;
        }

    private:
        uint32_t hold_start = 0, released_at = 0;
        bool shots;
        bool active = false, pressed = false, fired = false, pending_tap = false;
    };

}  // namespace ui
