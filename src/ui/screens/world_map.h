#pragma once
#include <lvgl.h>
#include "../../core/edition_gen.h"
#if QRP_HAS(MAP)

namespace ui {
    // World map (v0.3.6, mockup approved 2026-12-03): tabs GREYLINE / ISS / PSK.
    void draw_world_map_page(lv_obj_t* parent);
    void world_map_open_tab(int tab);  // before opening the page: 0 GREYLINE, 1 ISS, 2 PSK
    // Whether the map shows the PSK list (it keeps the list and its downloads like the PSK screen).
    bool world_map_shows_psk(bool map_open);
}  // namespace ui
#else  // an edition without it: callers compile, nothing runs
namespace ui {
    inline void world_map_open_tab(int) {}
    inline bool world_map_shows_psk(bool) { return false; }
}  // namespace ui
#endif  // QRP_HAS(MAP)
