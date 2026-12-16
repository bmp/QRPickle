#pragma once

namespace ui {
    enum LocalPage {
        PAGE_DASHBOARD,
        PAGE_WEATHER,
        PAGE_NETWORK,
        PAGE_SETTINGS,
        PAGE_SPOTS,
        PAGE_XOTA,
        PAGE_APRS,
        PAGE_APRS_RADAR,
        PAGE_APRS_MSG,
        PAGE_BAND_COND,
        PAGE_HAMALERT,
        PAGE_CLOUD_OTA,
        PAGE_SATELLITES,  // appended: the screenshot tool and /api/debug/screen use these numbers
        PAGE_PSK,  // v0.3.5
        PAGE_MAP,  // v0.3.6
        PAGE_SYSTEM,  // v0.3.8: parts and settings (menu only, not in cycling)
        PAGE_GPS,  // v0.4: live fix, satellites and SD movement traces
        PAGE_TOUCH_CAL  // full screen; opened by ui::touch_cal_open()
    };

    void ui_init();
    void ui_navigate_local(LocalPage page);
    // After a theme change: recolours the shell built at boot (screen background, status bar, home
    // button, menu); without it they keep the boot theme until a restart. Pages are redrawn on open.
    void ui_refresh_theme();
    // A new theme from the web console or a profile: the shell as above, and the page in view rebuilt in it
    // (its widgets keep the colours they were made with). Not Settings or a full-screen page (touch calibration).
    void ui_theme_changed();
    LocalPage ui_active_page();
    // Hides the page area while a dialog covers it (the Status panel): LVGL then redraws only the background
    // under the dimming, not the page. Its objects stay (tab, scroll), so no pool is freed, but no redraw needs
    // pool on top either (Band Conditions + the panel ran LVGL's pool out, 2026-12-08).
    void ui_hide_page(bool hide);
    void display_update();

}  // namespace ui
