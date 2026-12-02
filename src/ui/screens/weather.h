#pragma once
#include <lvgl.h>

namespace ui {
    void draw_weather_page(lv_obj_t* parent);
    // The tab the next Weather page opens on (0 LOCAL, 1 ONLINE, 2 FORECAST, 3 NEARBY), once.
    void weather_open_tab(int tab);
}