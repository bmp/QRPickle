#include "home_button.h"
#include "theme.h"
#include "corner.h"
#include "screenshot.h"

namespace ui {

    // A tap goes home; holding it for 2 s takes a screenshot to the SD card instead (owner 2026-12-04: the
    // home button is in the same corner on every page, full-screen ones included).
    static uint32_t press_ms = 0;
    static bool long_fired = false;

    static void event(lv_event_t* e) {
        const lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_PRESSED) {
            press_ms = lv_tick_get();
            long_fired = false;
        } else if (code == LV_EVENT_PRESSING && !long_fired && lv_tick_elaps(press_ms) >= SCREENSHOT_HOLD_MS) {
            long_fired = true;
            screenshot::request();
        } else if (code == LV_EVENT_CLICKED && !long_fired) {
            auto fn = (void (*)())lv_event_get_user_data(e);
            if (fn) fn();
        }
    }

    lv_obj_t* home_button_create(lv_obj_t* parent, void (*on_tap)()) {
        // Generate a simple clickable text element utilizing built-in vector graphics icons
        lv_obj_t* btn = lv_label_create(parent);
        lv_label_set_text(btn, LV_SYMBOL_HOME);
        lv_obj_set_style_text_color(btn, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_align(btn, LV_ALIGN_BOTTOM_RIGHT, -8, -3);  // the corner (corner.h), level with refresh
        lv_obj_set_clickable(btn, true);
        lv_obj_add_event_cb(btn, event, LV_EVENT_ALL, (void*)on_tap);

        return btn;
    }

}  // namespace ui
