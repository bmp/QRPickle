#pragma once
// The parts every page shares (docs/UI_GUIDE.md, "Page parts"; owner-approved mockups 2026-12-04): one tab bar,
// one header-button style, striped rows and one footer. Theme colours only; pages never restyle these.
#include <lvgl.h>
#include "layout.h"
#include "corner.h"

namespace ui {
    namespace parts {

        constexpr int TAB_H = 24;  // tab bar
        constexpr int HEADER_BTN_H = 18;  // sort / filter buttons in a table header
        constexpr int ROW_H = 20;  // one table row in JetBrains 10
        constexpr int FOOTER_H = 20;  // footer strip above the bottom edge
        constexpr int FOOTER_Y = CONTENT_H - FOOTER_H;  // in a page root of SCREEN_W x CONTENT_H

        // Selected tab: accent text and a 2 px accent underline; never filled. For a tab button made by the
        // page (band_cond, satellites, xota, world_map) and for LVGL tabview bars (weather, APRS).
        void tab_style(lv_obj_t* btn, lv_obj_t* label, bool selected);
        void tabview_style(lv_obj_t* tabview);  // restyles the tabview's own bar (LVGL's default theme is blue)

        // A sort / filter button in a table header ("NEW", "FREQ: ALL"): 18 px, 1 px border, JetBrains 10.
        lv_obj_t* header_button(lv_obj_t* parent, const char* text, lv_event_cb_t cb, void* user_data = nullptr);
        void header_button_text(lv_obj_t* btn, const char* text);
        // The same look for a header button a page sized to its column itself (its label is child 0).
        void header_button_style(lv_obj_t* btn);

        // Row i's background: alternate rows in the panel colour (COLOR_BG_PANEL), the others the page's.
        lv_color_t row_bg(int i);

        // A label/value box (Weather's cards, Network, Cloud OTA): panel colour, 1 px border, radius 4; the title
        // in JetBrains 10 muted at the top left, the value (returned) in Atkinson 14 below it, cut with dots.
        lv_obj_t* value_box(lv_obj_t* parent, int x, int y, int w, int h, const char* title);

        // The footer: a 1 px line, the left text (what / where, state) and the right text (the age), which ends
        // before the refresh button when the page has one, else before the corner. Both clip, never overlap.
        struct Footer {
            lv_obj_t* left;
            lv_obj_t* right;
            int16_t right_end;  // where the right text ends (before the refresh button or the corner)
        };
        // y: the line's position in page_root (a tab page inside a tabview is TAB_H shorter than CONTENT_H).
        Footer footer_create(lv_obj_t* page_root, bool has_refresh, int y = FOOTER_Y);
        void footer_set(const Footer& f, const char* left, const char* right, bool warn = false);

    }  // namespace parts
}  // namespace ui
