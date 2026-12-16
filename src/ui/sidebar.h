#pragma once
#include <lvgl.h>

namespace ui {

    enum DestScreen {
        DEST_DASHBOARD,
        DEST_SETTINGS,
        DEST_NETWORK,
        DEST_SPOTS,
        DEST_XOTA,
        DEST_PROP,
        DEST_WEATHER,
        DEST_APRS,
        DEST_HAMALERT,
        DEST_CLOUD_OTA,
        DEST_SATELLITES,
        DEST_PSK,
        DEST_MAP,
        DEST_GPS,
        DEST_SYSTEM
    };

    // The menu's name for a screen: also the screen's title in the status bar (owner 2026-12-04: one name).
    const char* menu_label(DestScreen dest);

    struct SidebarCallbacks {
        void (*on_select)(DestScreen);
    };

    // Structural interface routines to control menu visibility state transitions
    void sidebar_init(lv_obj_t* parent, SidebarCallbacks cb);
    void sidebar_show();
    void sidebar_hide();
    bool sidebar_is_visible();
    void sidebar_toggle();
    void sidebar_rebuild();

}  // namespace ui
