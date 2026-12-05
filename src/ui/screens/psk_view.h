#pragma once
#include <lvgl.h>
#include <stddef.h>

namespace ui {
    // PSKReporter "who hears me" (v0.3.5, mockup approved 2026-12-03): who decoded the station's signal.
    void draw_psk_page(lv_obj_t* parent);
    // Why there are no rows (n: rows held), or nullptr when there is nothing to explain: off, no callsign,
    // asking, refused, unreachable, waiting, nobody heard you. Shared by the PSK screen and the map's PSK tab.
    const char* psk_state_text(char* buf, size_t len, size_t n);
}  // namespace ui
