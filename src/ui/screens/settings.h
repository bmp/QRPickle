#pragma once
#include <lvgl.h>

namespace ui {

    struct SettingsCallbacks {
        void (*on_exit)();  // Code execution block to run on exit
        void (*on_reboot)();  // Code execution block to run a hardware restart
    };

    // Generates the settings scrollable form view, populating fields directly from NVS parameters
    lv_obj_t* settings_create(SettingsCallbacks cb);

    // Safe teardown routine to clean settings allocations from memory
    void settings_destroy();

    // Whether the form exists (ui_navigate_local: opening Settings again over itself built a second copy, review
    // 2026-12-08), and hiding it under the Status panel (ui_hide_page: Settings is its own screen, not in the page
    // container, and kept redrawing under the panel).
    bool settings_is_open();
    void settings_set_hidden(bool hide);

#ifdef QRP_SCREEN_TOOLS
    // Screenshot build: scroll the open Settings form to the Touch row.
    void settings_debug_show_touch();
#endif

}  // namespace ui
