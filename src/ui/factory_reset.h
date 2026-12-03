#pragma once
// Factory reset by holding BOOT (owner 2026-12-02/03, countdown approved): after 1 s held, a dialog
// counts down 5 s ("Release BOOT to cancel"); then the settings (NVS), profiles and uploaded logos are
// erased and the board restarts as new. The firmware, the web console files, the update state and the
// satellite feed stay. Rules: hw/boot_hold.h. Main loop only (LVGL).
namespace ui {
    namespace factory_reset {
        void init();  // after the UI shell exists
        void update();  // every main-loop pass
#ifdef QRP_SCREEN_TOOLS
        void debug_show(int seconds_left);  // screenshot build: the dialog only, nothing erased
#endif
    }  // namespace factory_reset
}  // namespace ui
