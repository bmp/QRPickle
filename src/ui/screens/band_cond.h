#pragma once
#include <lvgl.h>

namespace ui {
    /**
     * @brief Creates a full-screen, high-density Space Weather evaluation panel interface.
     * @param parent The target view container pointer.
     */
    void draw_band_cond_page(lv_obj_t* parent);
    // The tab the page opens on next (0 BANDS, 1 SOLAR, 2 VHF, 3 GUIDE): screen cycling.
    void band_cond_open_tab(int tab);
}