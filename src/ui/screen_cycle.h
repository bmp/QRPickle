#pragma once
#include <stdint.h>

// Screen cycling (docs/UI_GUIDE.md): shows the screens chosen in the settings one after another.
// - A touch pauses it on the current screen; it resumes after RESUME_AFTER_MS without a touch.
// - The Status panel's Pause holds it until Resume; Resume runs it at once (until the next touch).
// - It waits while the backlight sleeps, Settings or the menu is open.
// Runs on the main loop (LVGL timer), like every UI module.
namespace ui {
    namespace cycle {

        // What can cycle: core/cycle_list.h (the one list; the settings and the web console use it too).
        constexpr uint32_t RESUME_AFTER_MS = 120000;

        enum class State : uint8_t { OFF,
                                     RUNNING,
                                     PAUSED_TOUCH,
                                     PAUSED_USER };

        void init();  // after the UI shell exists
        State state();
        void toggle_pause();  // the Status panel's Pause / Resume (Resume runs at once, until the next touch)
        bool paused_by_user();  // Pause tapped (stays until Resume)

    }  // namespace cycle
}  // namespace ui
