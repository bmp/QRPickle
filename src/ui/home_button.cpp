#include "home_button.h"
#include "theme.h"
#include "corner.h"
#include "screenshot.h"
#include "home_hold.h"
#include "../core/edition_gen.h"

namespace ui {

    // A tap goes home; holding it for 2 s takes a screenshot to the SD card instead (owner 2026-12-04: the
    // home button is in the same corner on every page, full-screen ones included). The logic, with the grace
    // for a resistive panel's contact drops during a firm hold, is home_hold.h (host-tested).
    static HoldTracker hold(QRP_HAS(SD) != 0);  // without SD card screenshots a hold is a tap
    static void (*tap_fn)() = nullptr;
    static lv_timer_t* hold_timer = nullptr;
    static lv_obj_t* home_obj = nullptr;
    static uint32_t released_ms = 0;

    static void act(HoldTracker::Action a) {
        if (a == HoldTracker::Action::Screenshot) screenshot::request();
        else if (a == HoldTracker::Action::Tap && tap_fn && home_obj && !lv_obj_is_hidden(home_obj)) tap_fn();
    }

    static void poll_timer(lv_timer_t*) {
        // Any input after the home release (the menu, another button): that tap wins (review 2026-12-05).
        if (lv_display_get_inactive_time(nullptr) + 20 < lv_tick_elaps(released_ms)) hold.cancel_tap();
        act(hold.poll(lv_tick_get()));
    }

    static void event(lv_event_t* e) {
        const lv_event_code_t code = lv_event_get_code(e);
        const uint32_t now = lv_tick_get();
        if (code == LV_EVENT_PRESSED) hold.press(now);
        else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
            hold.release(now, code == LV_EVENT_PRESS_LOST);
            released_ms = now;
        } else if (code != LV_EVENT_PRESSING) return;
        act(hold.poll(now));
    }

    lv_obj_t* home_button_create(lv_obj_t* parent, void (*on_tap)()) {
        // Generate a simple clickable text element utilizing built-in vector graphics icons
        lv_obj_t* btn = lv_label_create(parent);
        lv_label_set_text(btn, LV_SYMBOL_HOME);
        lv_obj_set_style_text_color(btn, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_align(btn, LV_ALIGN_BOTTOM_RIGHT, -8, -3);  // the corner (corner.h), level with refresh
        lv_obj_set_clickable(btn, true);
        lv_obj_set_ext_click_area(btn, 5);  // a firm press drifts off the small glyph (5: clear of refresh at x 262-288)
        tap_fn = on_tap;
        home_obj = btn;
        lv_obj_add_event_cb(btn, event, LV_EVENT_ALL, nullptr);
        // The tap is decided after the grace period, when no event comes: poll from a timer too.
        if (!hold_timer) hold_timer = lv_timer_create(poll_timer, 50, nullptr);

        return btn;
    }

}  // namespace ui
