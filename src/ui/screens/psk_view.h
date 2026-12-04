#pragma once
#include <lvgl.h>

namespace ui {
    // PSKReporter "who hears me" (v0.3.5, mockup approved 2026-12-03): who decoded the station's signal.
    void draw_psk_page(lv_obj_t* parent);
}  // namespace ui
