#include "msg_box.h"
#include "theme.h"

namespace ui {
    namespace msg_box {
        namespace {
            lv_obj_t* open_tops[6];  // the dialogs' overlays and tracked objects (more never open at once)
            lv_obj_t* answer_top = nullptr;  // must_answer(): one at a time (the board notices come one after another)

            void forget(lv_event_t* e) {
                lv_obj_t* top = (lv_obj_t*)lv_event_get_current_target(e);
                for (lv_obj_t*& t : open_tops)
                    if (t == top) t = nullptr;
            }
        }  // namespace

        void must_answer(lv_obj_t* box) {
            answer_top = lv_obj_get_parent(box);
            lv_obj_add_event_cb(
                answer_top, [](lv_event_t* e) {
                    if (answer_top == lv_event_get_current_target(e)) answer_top = nullptr;
                },
                LV_EVENT_DELETE, nullptr);
        }

        bool answer_pending() { return answer_top != nullptr; }

        void track(lv_obj_t* top) {
            if (!top) return;
            for (lv_obj_t*& t : open_tops) {
                if (!t) {
                    t = top;
                    lv_obj_add_event_cb(top, forget, LV_EVENT_DELETE, nullptr);
                    return;
                }
            }
        }

        lv_obj_t* open(const char* title, const char* text) {
            lv_obj_t* m = lv_msgbox_create(NULL);
            if (title) lv_msgbox_add_title(m, title);
            if (text) lv_msgbox_add_text(m, text);
            lv_obj_set_width(m, 290);
            lv_obj_set_style_bg_color(m, theme_color(COLOR_BG_PANEL), 0);
            lv_obj_set_style_border_color(m, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(m, 1, 0);
            lv_obj_set_style_text_color(m, theme_color(COLOR_TEXT_MAIN), 0);
            // The default theme clips the children at the rounded corners, which draws the whole box through an
            // 8 KB layer from LVGL's pool: ~9 KB more while it draws, enough to run the pool out over Band
            // Conditions or Settings (2026-12-08, the Status panel; found with the crash record).
            lv_obj_set_style_clip_corner(m, false, 0);
            if (lv_obj_t* bg = lv_obj_get_parent(m)) {  // the overlay lv_msgbox_create() puts on the top layer
                lv_obj_set_style_bg_color(bg, lv_color_hex(0x000000), 0);
                lv_obj_set_style_bg_opa(bg, 180, 0);
                track(bg);
            }
            return m;
        }

        lv_obj_t* button(lv_obj_t* box, const char* text, Button kind, lv_event_cb_t cb, void* data) {
            lv_obj_t* b = lv_msgbox_add_footer_button(box, text);
            style_button(b, kind);
            lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data ? data : box);
            return b;
        }

        void style_button(lv_obj_t* b, Button kind) {
            // Neutral: the guide's neutral-button token with a 1 px border (UI_GUIDE "Themes"). It was the border
            // colour, which E-Ink uses for text too: blank buttons there (found in the v0.4 theme mockups, 2026-12-08).
            const ThemeToken bg = kind == Button::Primary ? COLOR_ACCENT_PRIMARY : kind == Button::Alert ? COLOR_BAND_POOR
                                                                                                         : COLOR_BG_BUTTON;
            const ThemeToken fg = kind == Button::Primary ? COLOR_TEXT_ON_ACCENT
                                  : kind == Button::Alert ? COLOR_TEXT_ON_ALERT
                                                          : COLOR_TEXT_MAIN;
            lv_obj_set_style_bg_color(b, theme_color(bg), 0);
            lv_obj_set_style_text_color(b, theme_color(fg), 0);
            if (kind == Button::Neutral) {
                lv_obj_set_style_border_color(b, theme_color(COLOR_BORDER), 0);
                lv_obj_set_style_border_width(b, 1, 0);
            }
        }

        void close_cb(lv_event_t* e) { lv_msgbox_close((lv_obj_t*)lv_event_get_user_data(e)); }

        void close_after(lv_obj_t* box, uint32_t ms) {
            lv_obj_t* top = lv_obj_get_parent(box);
            if (!top) return;
            lv_timer_t* t = lv_timer_create([](lv_timer_t* tm) {
                lv_obj_t* overlay = (lv_obj_t*)lv_timer_get_user_data(tm);
                lv_timer_set_user_data(tm, nullptr);  // so the delete handler below leaves this timer alone
                lv_obj_delete(overlay);
            },
                                            ms, top);
            lv_timer_set_repeat_count(t, 1);  // LVGL deletes it after it runs
            lv_obj_add_event_cb(top, [](lv_event_t* e) {
                lv_timer_t* tm = (lv_timer_t*)lv_event_get_user_data(e);
                if (lv_timer_get_user_data(tm)) lv_timer_delete(tm);  // closed before the time: cancel it
            },
                                LV_EVENT_DELETE, t);
        }

        void close_all() {
            for (lv_obj_t*& t : open_tops) {
                if (!t) continue;
                lv_obj_t* top = t;
                t = nullptr;
                lv_obj_delete(top);  // a dialog's overlay holds the dialog (what lv_msgbox_close deletes)
            }
        }
    }  // namespace msg_box
}  // namespace ui
