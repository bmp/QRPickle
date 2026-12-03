#include "board_check.h"
#include "theme.h"
#include "fonts.h"
#include "layout.h"
#include "../hw/display.h"
#include "../services/display_manager.h"
#include <Arduino.h>
#include <lvgl.h>

namespace ui {
    namespace board_check {
        namespace {
            constexpr uint32_t PATTERN_MS = 120000;
            lv_obj_t* scr = nullptr;
            lv_obj_t* note = nullptr;
            uint32_t until = 0;

            lv_obj_t* text(lv_obj_t* parent, const char* t, const lv_font_t* f, lv_align_t a, int x, int y) {
                lv_obj_t* l = lv_label_create(parent);
                lv_obj_set_style_text_font(l, f, 0);
                lv_obj_set_style_text_color(l, theme_color(COLOR_TEXT_MAIN), 0);
                lv_label_set_text(l, t);
                lv_obj_align(l, a, x, y);
                return l;
            }

            void build() {
                scr = lv_obj_create(lv_layer_top());
                lv_obj_remove_style_all(scr);
                lv_obj_set_size(scr, SCREEN_W, SCREEN_H);
                lv_obj_set_style_bg_color(scr, theme_color(COLOR_BG_APP), 0);
                lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
                lv_obj_set_style_border_color(scr, theme_color(COLOR_ACCENT_PRIMARY), 0);
                lv_obj_set_style_border_width(scr, 2, 0);
                lv_obj_t* top = text(scr, "TOP", &font_jetbrains_24, LV_ALIGN_TOP_MID, 0, 8);
                lv_obj_set_style_text_color(top, theme_color(COLOR_ACCENT_PRIMARY), 0);
                text(scr, LV_SYMBOL_UPLOAD, &font_atkinson_14, LV_ALIGN_TOP_MID, 0, 42);
                text(scr, "1", &font_jetbrains_24, LV_ALIGN_TOP_LEFT, 10, 6);
                text(scr, "2", &font_jetbrains_24, LV_ALIGN_TOP_RIGHT, -10, 6);
                text(scr, "3", &font_jetbrains_24, LV_ALIGN_BOTTOM_RIGHT, -10, -6);
                text(scr, "4", &font_jetbrains_24, LV_ALIGN_BOTTOM_LEFT, 10, -6);
                note = text(scr, "", &font_atkinson_14, LV_ALIGN_CENTER, 0, 10);
                lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_add_event_cb(scr, [](lv_event_t*) { scr = note = nullptr; }, LV_EVENT_DELETE, nullptr);
            }

            lv_obj_t* squares = nullptr;  // the colour test's page (on the top layer, like the pattern)

            void close() {
                if (scr) lv_obj_delete(scr);
                if (squares) lv_obj_delete(squares);
                until = 0;
                display_set_orientation(display_saved_orientation());
                display_set_colours(display_saved_colours());
            }

            // Five squares in true colours (not the theme's), each named under it.
            void build_squares() {
                squares = lv_obj_create(lv_layer_top());
                lv_obj_remove_style_all(squares);
                lv_obj_set_size(squares, SCREEN_W, SCREEN_H);
                lv_obj_set_style_bg_color(squares, lv_color_hex(0x808080), 0);  // mid grey: black and white both show
                lv_obj_set_style_bg_opa(squares, LV_OPA_COVER, 0);
                static const struct {
                    uint32_t rgb;
                    const char* name;
                } SQ[] = {{0xFF0000, "RED"}, {0x00FF00, "GREEN"}, {0x0000FF, "BLUE"}, {0xFFFFFF, "WHITE"}, {0x000000, "BLACK"}};
                for (int i = 0; i < 5; i++) {
                    lv_obj_t* q = lv_obj_create(squares);
                    lv_obj_remove_style_all(q);
                    lv_obj_set_size(q, 52, 80);
                    lv_obj_set_pos(q, 10 + i * 61, 40);
                    lv_obj_set_style_bg_color(q, lv_color_hex(SQ[i].rgb), 0);
                    lv_obj_set_style_bg_opa(q, LV_OPA_COVER, 0);
                    lv_obj_t* l = lv_label_create(squares);
                    lv_obj_set_style_text_font(l, &font_jetbrains_14, 0);
                    lv_obj_set_style_text_color(l, lv_color_hex(0x000000), 0);
                    lv_label_set_text(l, SQ[i].name);
                    lv_obj_set_width(l, 61);
                    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
                    lv_obj_set_pos(l, 6 + i * 61, 128);
                }
                note = lv_label_create(squares);
                lv_obj_set_style_text_font(note, &font_atkinson_14, 0);
                lv_obj_set_style_text_color(note, lv_color_hex(0x000000), 0);
                lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_align(note, LV_ALIGN_BOTTOM_MID, 0, -20);
                lv_obj_add_event_cb(squares, [](lv_event_t*) { squares = note = nullptr; }, LV_EVENT_DELETE, nullptr);
            }
        }  // namespace

        void pattern(int n) {
            if (n < 0 || n > 3) {
                close();
                return;
            }
            if (services::display_manager::is_sleeping()) services::display_manager::wake();
            if (squares) lv_obj_delete(squares);  // one test page at a time
            if (!scr) build();
            lv_label_set_text_fmt(note, "Board check: orientation %d of 4\nCan you read TOP? Is 1 top left?", n + 1);
            display_set_orientation((uint8_t)n);
            until = (millis() + PATTERN_MS) | 1;
            Serial.printf("[Check] Test pattern, orientation %d\n", n);
        }

        bool save_orientation(int n) {
            if (n < 0 || n > 3 || !display_save_orientation((uint8_t)n)) return false;
            if (scr) lv_obj_delete(scr);
            until = 0;
            display_set_orientation((uint8_t)n);
            Serial.printf("[Check] Orientation %d saved for this board\n", n);
            return true;
        }

        void colours(int c) {
            if (c < 0 || c > 3) {
                close();
                return;
            }
            if (services::display_manager::is_sleeping()) services::display_manager::wake();
            if (scr) lv_obj_delete(scr);  // one test page at a time
            display_set_orientation(display_saved_orientation());
            if (!squares) build_squares();
            lv_label_set_text_fmt(note, "Board check: colours %d of 4\nDoes each square match its name?", c + 1);
            display_set_colours((uint8_t)c);
            until = (millis() + PATTERN_MS) | 1;
            Serial.printf("[Check] Colour squares, colours %d\n", c);
        }

        bool save_colours(int c) {
            if (c < 0 || c > 3 || !display_save_colours((uint8_t)c)) return false;
            if (squares) lv_obj_delete(squares);
            until = 0;
            display_set_colours((uint8_t)c);
            Serial.printf("[Check] Colours %d saved for this board\n", c);
            return true;
        }

        void update() {
            if (until && (int32_t)(millis() - until) >= 0) close();  // nobody pressed "Looks right"
        }
    }  // namespace board_check
}  // namespace ui
