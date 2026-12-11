#pragma once
#include <lvgl.h>

namespace ui {

    struct StatusBarCallbacks {
        void (*on_menu)();
        void (*on_settings)();
        void (*on_network)();
        void (*on_storm)();  // the thunderstorm row (silence the LED, open Weather)
        void (*on_update)();  // the update row (open Cloud OTA)
    };

    // Generates the top diagnostics panel inside the parent screen instance
    lv_obj_t* status_bar_create(lv_obj_t* parent, StatusBarCallbacks cb);
    // The menu button: a child of the screen, not of the bar, at the bar's top-left, so full-screen pages (the
    // APRS radar) can keep it while the bar is hidden. ui.cpp shows and hides it with the bar.
    lv_obj_t* status_bar_menu_button();

    // Thread-safe text setters to change screen names dynamically
    void status_bar_set_title(const char* title);
    // A message in the title's place for ms, then the page's title again (e.g. "Screenshot saved"); on a full-screen page a bar of the same style shows it on the top layer.
    void status_bar_flash(const char* text, uint32_t ms);
    void status_bar_set_clock(const char* hhmm);
    void status_bar_set_wifi(bool connected);
    void status_bar_set_update_available(bool available);  // Cloud OTA found a newer firmware: the panel's update row
    void status_bar_refresh_theme();
    // The status button (one button instead of the icons, owner 2026-12-08) shows WiFi and an amber dot when something
    // wants a look; its Status panel lists these. Screen cycling: 0 off, 1 running, 2/3 paused (ui::cycle::State).
    void status_bar_set_cycle(int state);
    // Thunderstorm alert (owner 2026-12-03): the dot until the LED was silenced; a row in the panel.
    void status_bar_set_storm(bool shown, bool silenced);
    // The web console's files don't match the firmware (v0.4): the dot and a row in the panel.
    void status_bar_set_web_files_stale(bool stale);
    // A v0.4 image on layout A's table (image_marker::on_wrong_layout): the dot and a row in the panel.
    void status_bar_set_old_layout(bool old);

}  // namespace ui
