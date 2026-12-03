// Touch calibration screen; see touch_cal.h. The taps are read raw (touch_read_raw) while LVGL sees no
// presses (touch_set_capture), so a cross never presses anything. The check step maps with the new values
// (touch_set_trial) and LVGL sees presses again, so Save / Redo / Cancel work with them.
#include "touch_cal.h"
#include "../layout.h"
#include "../theme.h"
#include "../fonts.h"
#include "../msg_box.h"
#include "../sidebar.h"
#include "../../services/display_manager.h"
#include "../../hw/board.h"
#include "../../hw/board_rules.h"
#include "../../hw/touch.h"
#include "../../hw/touch_cal.h"
#include "../../config/config.h"
#include <Arduino.h>
#include <math.h>
#include <stdio.h>

namespace ui {
    namespace {
        constexpr uint32_t kCrossTimeoutMs = 30000;  // steps 1-4
        constexpr uint32_t kCheckTimeoutMs = 20000;  // check tap and buttons
        constexpr int kGoodPx = 8;  // a check tap this close counts as good
        constexpr int kSaveMaxPx = 24;  // further off, Save is disabled: Redo or Cancel (review 2026-12-03)
        constexpr int kMaxSamples = 24;
        constexpr int kSkipSamples = 2;  // the first readings of a press are often off

        enum Step { CROSS0 = 0,
                    CROSS3 = 3,
                    CHECK = 4,
                    CHOOSE = 5 };

        struct State {
            lv_obj_t* scr = nullptr;
            lv_obj_t* cross_h = nullptr;
            lv_obj_t* cross_v = nullptr;
            lv_obj_t* circle = nullptr;
            lv_obj_t* title = nullptr;
            lv_obj_t* hint = nullptr;
            lv_obj_t* note = nullptr;
            lv_obj_t* result = nullptr;
            lv_obj_t* buttons = nullptr;
            lv_obj_t* save = nullptr;
            lv_timer_t* timer = nullptr;
            int step = CROSS0;
            hw::tcal::Point target[4];  // panel pixels
            hw::tcal::Point raw[4];
            int16_t sx[kMaxSamples], sy[kMaxSamples];
            int n = 0;
            int skipped = 0;
            bool down = false;
            bool wake_press = false;  // the press that woke the screen: not a tap
            int up_reads = 0;
            uint32_t last_touch = 0;
            hw::tcal::TouchCal cal{};
            LocalPage back = PAGE_SETTINGS;
            bool first_start = false;
            void (*done)() = nullptr;
            bool leaving = false;
            bool hold = false;  // screenshot build: no timeouts while the tool captures
        };
        State st;

        int16_t median(int16_t* v, int n) {
            for (int i = 1; i < n; i++) {
                const int16_t x = v[i];
                int j = i - 1;
                while (j >= 0 && v[j] > x) {
                    v[j + 1] = v[j];
                    j--;
                }
                v[j + 1] = x;
            }
            return v[n / 2];
        }

        void set_title() {
            char buf[64];
            const char* what = st.first_start ? "First start: calibrate touch" : "Touch calibration";
            snprintf(buf, sizeof(buf), "%s  (%d of 4)", what, st.step + 1);
            lv_label_set_text(st.title, buf);
        }

        void show_cross() {
            const hw::BoardDef& b = hw::board::active();
            const int x = st.target[st.step].x - b.ui_x, y = st.target[st.step].y - b.ui_y;  // UI coordinates
            lv_obj_set_pos(st.cross_h, x - 10, y);
            lv_obj_set_pos(st.cross_v, x, y - 10);
            lv_obj_set_hidden(st.cross_h, false);
            lv_obj_set_hidden(st.cross_v, false);
            set_title();
        }

        void leave_async(void*) {
            touch_set_trial(nullptr);
            touch_set_capture(false);
            void (*done)() = st.done;
            st.done = nullptr;
            ui_navigate_local(st.back);
            if (done) done();
        }

        void leave() {
            if (st.leaving) return;
            st.leaving = true;
            if (st.timer) lv_timer_pause(st.timer);
            if (lv_async_call(leave_async, nullptr) != LV_RESULT_OK) {  // no memory for it: again on a later tick
                st.leaving = false;
                if (st.timer) lv_timer_resume(st.timer);
            }
        }

        void restart(const char* why) {
            touch_set_trial(nullptr);
            touch_set_capture(true);
            st.step = CROSS0;
            st.n = st.skipped = 0;
            st.down = false;
            st.last_touch = millis();
            lv_display_trigger_activity(lv_display_get_default());  // the sleep timeout starts again
            lv_obj_set_hidden(st.circle, true);
            lv_obj_set_hidden(st.buttons, true);
            lv_obj_set_hidden(st.result, why == nullptr);
            if (why) {
                lv_label_set_text(st.result, why);
                lv_obj_set_style_text_color(st.result, theme_color(COLOR_STATUS_WARN), 0);
            }
            lv_label_set_text(st.hint, "Tap the centre of the cross with a stylus\nor fingernail");
            lv_label_set_text_fmt(st.note, "No touch for %u s: cancelled, nothing changes", (unsigned)(kCrossTimeoutMs / 1000));
            show_cross();
        }

        void start_check() {
            lv_obj_set_hidden(st.cross_h, true);
            lv_obj_set_hidden(st.cross_v, true);
            lv_obj_set_hidden(st.result, true);
            lv_obj_set_hidden(st.circle, false);
            lv_label_set_text(st.title, "Tap the circle to check");
            lv_label_set_text(st.hint, "");
            lv_label_set_text_fmt(st.note, "Not saved after %u s without a touch", (unsigned)(kCheckTimeoutMs / 1000));
            touch_set_trial(&st.cal);  // the circle tap and the buttons use the new values
            st.step = CHECK;
            st.last_touch = millis();
        }

        // A finished press at the raw point (rx, ry).
        void on_tap(int16_t rx, int16_t ry) {
            if (st.step <= CROSS3) {
                st.raw[st.step] = hw::tcal::Point{rx, ry};
                if (st.step < CROSS3) {
                    st.step++;
                    show_cross();
                    return;
                }
                const hw::BoardDef& b = hw::board::active();
                const hw::tcal::Result r = hw::tcal::solve(st.raw, st.target, b.width, b.height, &st.cal);
                if (r != hw::tcal::Result::Ok) {
                    restart(r == hw::tcal::Result::TooClose ? "The taps were too close together. Again from the first cross."
                                                            : "The taps didn't line up. Again from the first cross.");
                    return;
                }
                start_check();
                return;
            }
            if (st.step == CHECK) {
                const hw::BoardDef& b = hw::board::active();
                int px, py, ux = 0, uy = 0;
                hw::tcal::apply(st.cal, rx, ry, b.width, b.height, &px, &py);
                if (!hw::rules::map_touch(b, px, py, &ux, &uy)) {
                    ux = px - b.ui_x;
                    uy = py - b.ui_y;
                }
                const int dx = ux - SCREEN_W / 2, dy = uy - SCREEN_H / 2;
                const int off = (int)lroundf(sqrtf((float)(dx * dx + dy * dy)));
                char buf[48];
                snprintf(buf, sizeof(buf), off <= kGoodPx ? "Off by %d px - good" : "Off by %d px - try Redo", off);
                lv_label_set_text(st.result, buf);
                lv_obj_set_style_text_color(st.result, theme_color(off <= kGoodPx ? COLOR_STATUS_OK : COLOR_STATUS_WARN), 0);
                lv_obj_set_hidden(st.result, false);
                // Far off, a tap aimed at Redo could land on Save and store values that make touch unusable.
                if (off > kSaveMaxPx) lv_obj_add_state(st.save, LV_STATE_DISABLED);
                else lv_obj_remove_state(st.save, LV_STATE_DISABLED);
                lv_obj_set_hidden(st.buttons, false);
                st.step = CHOOSE;
                touch_set_capture(false);  // LVGL presses again, mapped with the new values
                st.last_touch = millis();
            }
        }

        void tick(lv_timer_t*) {
            if (st.leaving || st.hold) return;
            const uint32_t now = millis();
            if (st.step == CHOOSE) {
                // LVGL sees the presses now: its own inactivity clock.
                if (lv_display_get_inactive_time(lv_display_get_default()) > kCheckTimeoutMs &&
                    now - st.last_touch > kCheckTimeoutMs) {
                    leave();  // nothing saved
                }
                return;
            }
            int16_t rx, ry;
            if (touch_read_raw(rx, ry)) {
                lv_display_trigger_activity(lv_display_get_default());  // no sleep while tapping
                st.last_touch = now;
                if (services::display_manager::is_sleeping()) {  // LVGL sees no presses now: wake here, and
                    services::display_manager::wake();  // this press only wakes (it can't be aimed in the dark)
                    st.down = true;
                    st.wake_press = true;
                    return;
                }
                st.up_reads = 0;
                if (!st.down) {
                    st.down = true;
                    st.n = st.skipped = 0;
                }
                if (st.skipped < kSkipSamples) st.skipped++;
                else if (st.n < kMaxSamples) {
                    st.sx[st.n] = rx;
                    st.sy[st.n] = ry;
                    st.n++;
                }
                return;
            }
            if (st.down && ++st.up_reads >= 2) {  // released (two quiet reads)
                st.down = false;
                if (st.wake_press) st.wake_press = false;
                else if (st.n >= 3) on_tap(median(st.sx, st.n), median(st.sy, st.n));
                return;
            }
            const uint32_t limit = st.step == CHECK ? kCheckTimeoutMs : kCrossTimeoutMs;
            if (!st.down && now - st.last_touch > limit) leave();  // nothing saved
        }

        lv_obj_t* make_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color) {
            lv_obj_t* l = lv_label_create(parent);
            lv_obj_set_style_text_font(l, font, 0);
            lv_obj_set_style_text_color(l, color, 0);
            lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
            lv_label_set_text(l, "");
            return l;
        }

        lv_obj_t* make_bar(lv_obj_t* parent, int w, int h) {
            lv_obj_t* o = lv_obj_create(parent);
            lv_obj_remove_style_all(o);
            lv_obj_set_size(o, w, h);
            lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(o, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_obj_set_hidden(o, true);
            return o;
        }

        lv_obj_t* make_button(lv_obj_t* parent, const char* text, bool primary, lv_event_cb_t cb) {
            lv_obj_t* btn = lv_button_create(parent);
            lv_obj_set_size(btn, 80, 30);
            lv_obj_set_style_radius(btn, 3, 0);
            lv_obj_set_style_border_width(btn, 1, 0);
            lv_obj_set_style_border_color(btn, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_bg_color(btn, theme_color(primary ? COLOR_ACCENT_PRIMARY : COLOR_BG_BUTTON), 0);
            lv_obj_set_style_opa(btn, LV_OPA_40, LV_STATE_DISABLED);  // faded, label included
            lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
            lv_obj_t* l = lv_label_create(btn);
            lv_label_set_text(l, text);
            lv_obj_set_style_text_font(l, &font_atkinson_14, 0);
            lv_obj_set_style_text_color(l, theme_color(primary ? COLOR_TEXT_ON_ACCENT : COLOR_TEXT_MAIN), 0);
            lv_obj_center(l);
            return btn;
        }

        void on_save(lv_event_t*) {
            if (st.step != CHOOSE || st.leaving || lv_obj_has_state(st.save, LV_STATE_DISABLED)) return;
            auto& c = config::mutable_get();
            if (hw::tcal::format(hw::board::active().id, st.cal, c.touch_cal, sizeof(c.touch_cal))) {
                config::save();
                touch_reload_cal();
                Serial.println("[Touch] calibration saved");
            }
            leave();
        }
        void on_redo(lv_event_t*) {
            if (st.step == CHOOSE && !st.leaving) restart(nullptr);
        }
        void on_cancel(lv_event_t*) {
            if (st.step == CHOOSE) leave();
        }
    }  // namespace

    void touch_cal_open(LocalPage back, bool first_start, void (*done)()) {
        // Nothing may cover the crosses or the buttons: close the dialogs and the menu (the web console can
        // start calibration with a dialog open; review 2026-12-03).
        msg_box::close_all();
        sidebar_hide();
        st.back = back;
        st.first_start = first_start;
        st.done = done;
        ui_navigate_local(PAGE_TOUCH_CAL);
    }

    void draw_touch_cal_page(lv_obj_t* parent) {
        const hw::BoardDef& b = hw::board::active();
        st.leaving = false;
        hw::tcal::targets(b.ui_x, b.ui_y, SCREEN_W, SCREEN_H, st.target);

        st.scr = lv_obj_create(parent);
        lv_obj_set_size(st.scr, SCREEN_W, SCREEN_H);
        lv_obj_set_style_bg_color(st.scr, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(st.scr, 0, 0);
        lv_obj_set_style_pad_all(st.scr, 0, 0);
        lv_obj_set_scrollable(st.scr, false);

        st.title = make_label(st.scr, &font_atkinson_14, theme_color(COLOR_TEXT_MAIN));
        lv_obj_align(st.title, LV_ALIGN_CENTER, 0, -40);
        st.hint = make_label(st.scr, &font_atkinson_14, theme_color(COLOR_TEXT_MAIN));
        lv_obj_align(st.hint, LV_ALIGN_CENTER, 0, -8);
        st.result = make_label(st.scr, &font_atkinson_14, theme_color(COLOR_STATUS_WARN));
        lv_obj_set_width(st.result, SCREEN_W - 60);
        lv_label_set_long_mode(st.result, LV_LABEL_LONG_WRAP);
        lv_obj_align(st.result, LV_ALIGN_CENTER, 0, 26);
        lv_obj_set_hidden(st.result, true);
        st.note = make_label(st.scr, &font_atkinson_10, theme_color(COLOR_TEXT_MUTED));
        lv_obj_align(st.note, LV_ALIGN_BOTTOM_MID, 0, -6);

        st.cross_h = make_bar(st.scr, 21, 1);
        st.cross_v = make_bar(st.scr, 1, 21);

        st.circle = lv_obj_create(st.scr);
        lv_obj_remove_style_all(st.circle);
        lv_obj_set_size(st.circle, 21, 21);
        lv_obj_set_style_radius(st.circle, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(st.circle, 2, 0);
        lv_obj_set_style_border_color(st.circle, theme_color(COLOR_ACCENT_PRIMARY), 0);
        lv_obj_set_pos(st.circle, SCREEN_W / 2 - 10, SCREEN_H / 2 - 10);
        lv_obj_set_hidden(st.circle, true);

        st.buttons = lv_obj_create(st.scr);
        lv_obj_remove_style_all(st.buttons);
        lv_obj_set_size(st.buttons, SCREEN_W - 40, 34);
        lv_obj_align(st.buttons, LV_ALIGN_BOTTOM_MID, 0, -24);
        lv_obj_set_flex_flow(st.buttons, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(st.buttons, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        st.save = make_button(st.buttons, "Save", true, on_save);
        make_button(st.buttons, "Redo", false, on_redo);
        make_button(st.buttons, "Cancel", false, on_cancel);
        lv_obj_set_hidden(st.buttons, true);

        lv_obj_add_event_cb(
            st.scr,
            [](lv_event_t*) {
                if (st.timer) {
                    lv_timer_delete(st.timer);
                    st.timer = nullptr;
                }
                touch_set_trial(nullptr);
                touch_set_capture(false);
                st.scr = st.cross_h = st.cross_v = st.circle = st.title = st.hint = st.note = st.result = st.buttons =
                    st.save = nullptr;
                st.hold = false;
            },
            LV_EVENT_DELETE, nullptr);

        restart(nullptr);
        st.timer = lv_timer_create(tick, 20, nullptr);
    }

#ifdef QRP_SCREEN_TOOLS
    void touch_cal_debug(bool check_step) {
        touch_cal_open(PAGE_DASHBOARD);
        st.hold = true;
        if (!check_step) return;
        // Taps exactly on the crosses under the values in use, then a check tap 3 px right of the circle.
        const hw::BoardDef& b = hw::board::active();
        const hw::tcal::TouchCal c = touch_active_cal();
        for (int i = 0; i < 4; i++) {
            const hw::tcal::Point r = hw::tcal::raw_for(c, st.target[i].x, st.target[i].y, b.width, b.height);
            on_tap(r.x, r.y);
        }
        const hw::tcal::Point r = hw::tcal::raw_for(c, b.ui_x + SCREEN_W / 2 + 3, b.ui_y + SCREEN_H / 2, b.width, b.height);
        on_tap(r.x, r.y);
    }
#endif
}  // namespace ui
