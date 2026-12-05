#pragma once
#include <lvgl.h>

namespace ui {

    struct StatusBarCallbacks {
        void (*on_menu)();
        void (*on_settings)();
        void (*on_network)();
        void (*on_storm)();  // the thunderstorm icon (silence the LED, open Weather)
    };

    // Generates the top diagnostics panel inside the parent screen instance
    lv_obj_t* status_bar_create(lv_obj_t* parent, StatusBarCallbacks cb);

    // Thread-safe text setters to change screen names dynamically
    void status_bar_set_title(const char* title);
    // A message in the title's place for ms, then the page's title again (e.g. "Screenshot saved"); on a full-screen page a bar of the same style shows it on the top layer.
    void status_bar_flash(const char* text, uint32_t ms);
    void status_bar_set_clock(const char* hhmm);
    void status_bar_set_wifi(bool connected);
    void status_bar_set_update_available(bool available);
    void status_bar_refresh_theme();
    // Screen-cycling icon: 0 off (hidden), 1 running, 2/3 paused (ui::cycle::State).
    void status_bar_set_cycle(int state);
    // Thunderstorm alert (owner 2026-12-03): amber lightning next to WiFi; muted when the LED was silenced.
    void status_bar_set_storm(bool shown, bool silenced);

}  // namespace ui
