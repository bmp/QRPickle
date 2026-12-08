#pragma once
#include <lvgl.h>

namespace ui {
    // The System screen (owner 2026-12-08, v0.3.8; mockups docs/private/mockups/v04-battery/v038-system-*.png):
    // one box per part and setting (hw/inventory, ui/system_text.h), scrolling; from the menu, not in cycling.
    void draw_system_page(lv_obj_t* parent);
}
