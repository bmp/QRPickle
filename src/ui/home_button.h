#pragma once
#include <lvgl.h>

namespace ui {

    constexpr uint32_t SCREENSHOT_HOLD_MS = 2000;
    // The home icon in the bottom-right corner (corner.h): a tap calls on_tap; holding it SCREENSHOT_HOLD_MS
    // takes a screenshot to the SD card (ui/screenshot.h) and doesn't go home.
    lv_obj_t* home_button_create(lv_obj_t* parent, void (*on_tap)());

}  // namespace ui
