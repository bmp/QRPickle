#include "page_parts.h"
#include "fonts.h"
#include "theme.h"
#include <initializer_list>

namespace ui {
    namespace parts {

        void tab_style(lv_obj_t* btn, lv_obj_t* label, bool selected) {
            if (label)
                lv_obj_set_style_text_color(label, theme_color(selected ? COLOR_ACCENT_PRIMARY : COLOR_TEXT_MUTED), 0);
            if (!btn) return;
            lv_obj_set_style_border_side(btn, LV_BORDER_SIDE_BOTTOM, 0);
            lv_obj_set_style_border_color(btn, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_obj_set_style_border_width(btn, selected ? 2 : 0, 0);
        }

        namespace {
            // Shared styles for tabview tabs (review 2026-12-04: local properties in nine states cost ~0.8 KB of
            // LVGL's pool per tab). Rebuilt with the current theme each time a page builds its tabs.
            lv_style_t tab_off, tab_on;
            bool tab_styles_init = false;

            void tab_styles() {
                if (!tab_styles_init) {
                    lv_style_init(&tab_off);
                    lv_style_init(&tab_on);
                    tab_styles_init = true;
                }
                lv_style_reset(&tab_off);
                lv_style_reset(&tab_on);
                for (lv_style_t* st : {&tab_off, &tab_on}) {
                    const bool on = st == &tab_on;
                    lv_style_set_bg_opa(st, LV_OPA_TRANSP);
                    lv_style_set_shadow_width(st, 0);
                    lv_style_set_outline_width(st, 0);
                    lv_style_set_radius(st, 0);
                    lv_style_set_translate_y(st, 0);  // the default theme nudges a pressed button
                    lv_style_set_pad_ver(st, 0);
                    lv_style_set_text_color(st, theme_color(on ? COLOR_ACCENT_PRIMARY : COLOR_TEXT_MUTED));
                    lv_style_set_border_side(st, LV_BORDER_SIDE_BOTTOM);
                    lv_style_set_border_color(st, theme_color(COLOR_ACCENT_PRIMARY));
                    lv_style_set_border_width(st, on ? 2 : 0);
                }
            }
        }  // namespace

        void tabview_style(lv_obj_t* tabview) {
            lv_obj_t* bar = lv_tabview_get_tab_bar(tabview);
            lv_obj_set_style_bg_color(bar, theme_color(COLOR_BG_PANEL), 0);
            lv_obj_set_style_text_font(bar, &font_atkinson_14, 0);
            tab_styles();
            // In LVGL 9 the bar's tabs are buttons (its children): LV_PART_ITEMS styles don't reach them, and the
            // default theme fills the checked one in blue. Every state a tab passes through after a tap (focused,
            // pressed) gets the same look, also together with CHECKED (LVGL picks the most specific state).
            const uint32_t n = lv_obj_get_child_count(bar);
            for (uint32_t i = 0; i < n; i++) {
                lv_obj_t* b = lv_obj_get_child(bar, (int32_t)i);
                for (lv_state_t st : {(lv_state_t)LV_STATE_DEFAULT, (lv_state_t)LV_STATE_PRESSED,
                                      (lv_state_t)LV_STATE_FOCUSED, (lv_state_t)LV_STATE_FOCUS_KEY})
                    lv_obj_add_style(b, &tab_off, st);
                for (lv_state_t st : {(lv_state_t)LV_STATE_CHECKED, (lv_state_t)(LV_STATE_CHECKED | LV_STATE_PRESSED),
                                      (lv_state_t)(LV_STATE_CHECKED | LV_STATE_FOCUSED),
                                      (lv_state_t)(LV_STATE_CHECKED | LV_STATE_FOCUS_KEY),
                                      (lv_state_t)(LV_STATE_CHECKED | LV_STATE_FOCUSED | LV_STATE_PRESSED)})
                    lv_obj_add_style(b, &tab_on, st);
            }
        }

        void header_button_style(lv_obj_t* b) {
            lv_obj_set_height(b, HEADER_BTN_H);
            lv_obj_set_style_pad_hor(b, 2, 0);  // "FREQ: ALL" in 58 px, over its column
            lv_obj_set_style_pad_ver(b, 0, 0);
            lv_obj_set_style_radius(b, 3, 0);
            lv_obj_set_style_shadow_width(b, 0, 0);
            lv_obj_set_style_bg_color(b, theme_color(COLOR_BG_APP), 0);
            lv_obj_set_style_bg_color(b, theme_color(COLOR_BG_BUTTON), LV_STATE_PRESSED);
            lv_obj_set_style_border_color(b, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(b, 1, 0);
            if (lv_obj_get_child_count(b)) {
                lv_obj_t* l = lv_obj_get_child(b, 0);
                lv_obj_set_style_text_font(l, &font_jetbrains_10, 0);
                lv_obj_set_style_text_color(l, theme_color(COLOR_TEXT_MAIN), 0);
                lv_obj_center(l);
            }
        }

        lv_obj_t* header_button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, void* user_data) {
            lv_obj_t* b = lv_button_create(parent);
            lv_obj_t* l = lv_label_create(b);
            lv_label_set_text(l, text);
            header_button_style(b);
            lv_obj_set_width(b, LV_SIZE_CONTENT);
            if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user_data);
            return b;
        }

        void header_button_text(lv_obj_t* btn, const char* text) {
            if (btn && lv_obj_get_child_count(btn)) lv_label_set_text(lv_obj_get_child(btn, 0), text);
        }

        // The panel colour: the sunken one is too close to the page colour in the dark themes (review 2026-12-04).
        lv_color_t row_bg(int i) { return theme_color(i % 2 ? COLOR_BG_APP : COLOR_BG_PANEL); }

        lv_obj_t* value_box(lv_obj_t* parent, int x, int y, int w, int h, const char* title) {
            lv_obj_t* box = lv_obj_create(parent);
            lv_obj_set_size(box, w, h);
            lv_obj_set_pos(box, x, y);
            lv_obj_set_style_bg_color(box, theme_color(COLOR_BG_PANEL), 0);
            lv_obj_set_style_border_color(box, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(box, 1, 0);
            lv_obj_set_style_radius(box, 4, 0);
            lv_obj_set_style_pad_all(box, 4, 0);
            lv_obj_set_scrollable(box, false);
            lv_obj_t* t = lv_label_create(box);
            lv_obj_set_style_text_font(t, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(t, theme_color(COLOR_TEXT_MUTED), 0);
            lv_label_set_text(t, title);
            lv_obj_align(t, LV_ALIGN_TOP_LEFT, 2, 0);
            lv_obj_t* v = lv_label_create(box);
            lv_obj_set_style_text_font(v, &font_atkinson_14, 0);
            lv_obj_set_style_text_color(v, theme_color(COLOR_TEXT_MAIN), 0);
            lv_obj_set_width(v, w - 14);
            lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
            lv_label_set_text(v, "--");
            lv_obj_align(v, LV_ALIGN_BOTTOM_LEFT, 2, 0);
            return v;
        }

        Footer footer_create(lv_obj_t* root, bool has_refresh, int y) {
            lv_obj_t* line = lv_obj_create(root);
            lv_obj_set_size(line, lv_pct(100), 1);  // a tab page inside a tabview is narrower than the screen
            lv_obj_set_pos(line, 0, y);
            lv_obj_set_style_bg_color(line, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(line, 0, 0);
            lv_obj_set_style_radius(line, 0, 0);
            lv_obj_set_style_pad_all(line, 0, 0);
            // Both texts end before the corner box (corner.h), refresh button or not (review 2026-12-04).
            (void)has_refresh;
            const int right_end = CONTENT_RIGHT;
            Footer f{};
            f.right_end = (int16_t)right_end;
            for (lv_obj_t** p : {&f.left, &f.right}) {
                *p = lv_label_create(root);
                lv_obj_set_style_text_font(*p, &font_jetbrains_10, 0);
                lv_obj_set_style_text_color(*p, theme_color(COLOR_TEXT_MUTED), 0);
                lv_label_set_long_mode(*p, LV_LABEL_LONG_DOT);
                lv_label_set_text(*p, "");
            }
            lv_obj_set_size(f.left, right_end - 6, 13);
            lv_obj_set_pos(f.left, 6, y + 4);
            lv_obj_set_size(f.right, 0, 13);  // sized to its text by footer_set()
            lv_obj_set_pos(f.right, right_end, y + 4);
            lv_obj_set_style_text_align(f.right, LV_TEXT_ALIGN_RIGHT, 0);
            return f;
        }

        void footer_set(const Footer& f, const char* left, const char* right, bool warn) {
            if (f.left && left) lv_label_set_text(f.left, left);
            if (f.right && right) {
                // The right text takes what it needs; the left gets the rest (a tapped DX comment, review 2026-12-04).
                lv_label_set_text(f.right, right);
                lv_point_t sz;
                lv_text_get_size(&sz, right, &font_jetbrains_10, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                const int w = right[0] ? sz.x + 1 : 0;
                lv_obj_set_width(f.right, w);
                lv_obj_set_x(f.right, f.right_end - w);
                lv_obj_set_width(f.left, f.right_end - 6 - (w ? w + 8 : 0));
            }
            if (f.left) lv_obj_set_style_text_color(f.left, theme_color(warn ? COLOR_STATUS_WARN : COLOR_TEXT_MUTED), 0);
        }

    }  // namespace parts
}  // namespace ui
