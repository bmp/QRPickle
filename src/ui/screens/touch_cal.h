#pragma once
#include <lvgl.h>
#include "../ui.h"

// Touch calibration (resistive XPT2046 boards), full screen: four crosses, a check tap, then Save /
// Redo / Cancel (docs/UI_GUIDE.md "Touch calibration"). Nothing changes unless Save is tapped; without a
// touch for a while (kCrossTimeoutMs, kCheckTimeoutMs in touch_cal.cpp) it leaves the old values in place.
namespace ui {
    // Opens the screen; afterwards it returns to `back`, then calls `done` when given (first start).
    void touch_cal_open(LocalPage back, bool first_start = false, void (*done)() = nullptr);
    // Builds the page; ui_navigate_local(PAGE_TOUCH_CAL) calls it.
    void draw_touch_cal_page(lv_obj_t* parent);
#ifdef QRP_SCREEN_TOOLS
    // Screenshot build: open at the crosses, or at the check step with sample taps (no timeouts).
    void touch_cal_debug(bool check_step);
#endif
}  // namespace ui
