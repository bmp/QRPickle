#include "hamalert_view.h"
#include "../layout.h"
#include "../theme.h"
#include "../page_parts.h"
#include "../fonts.h"
#include "../ui.h"
#include "../../services/hamalert_manager.h"
#include "../sort_order.h"
#include "../corner.h"
#include "../../config/config.h"
#include "../../core/units.h"
#include <cstdio>
#include <cstring>
#include <Arduino.h>
#include "../../core/edition_gen.h"
#if QRP_HAS(HAMALERT)

namespace ui {

    static lv_obj_t* scroll_box = nullptr;
    static lv_obj_t* lbl_count = nullptr;  // "ALERTS (n)" in the header bar
    static parts::Footer footer;  // page_parts.h
    static lv_obj_t* btn_sort = nullptr;
    static lv_timer_t* refresh_timer = nullptr;
    static SortOrder sort_order = SortOrder::Newest;  // kept while the CYD runs
    static bool resort = false;  // the SORT button was tapped

    static void update_hamalert_ui_cb(lv_timer_t* t) {
        // Force an initial render path draw step even if the dirty bits aren't set yet
        bool initial_draw = (t == nullptr);
        if (!scroll_box) return;
        // The footer follows the connection on every tick (page_parts.h).
        static int8_t shown_conn = -1;
        const bool conn = services::HamAlertManager::is_connected();
        if (footer.left && (initial_draw || shown_conn != (int8_t)conn)) {
            shown_conn = (int8_t)conn;
            parts::footer_set(footer, conn ? "hamalert.org, connected" : "hamalert.org, connecting...", conn ? "live" : "",
                              !conn);
        }
        if (!initial_draw && !resort && !services::HamAlertManager::is_dirty()) return;
        resort = false;

        services::HamAlertMessage alerts[10];  // a copy (~1 KB, loop stack): the HamAlert task changes the list
        const size_t count = services::HamAlertManager::copy_messages(alerts, 10);

        lv_obj_clean(scroll_box);
        if (lbl_count) lv_label_set_text_fmt(lbl_count, "ALERTS (%u)", (unsigned)count);

        if (count == 0) {
            lv_obj_t* empty_lbl = lv_label_create(scroll_box);
            lv_label_set_text(empty_lbl, "No alerts yet. Alerts you set up on\nhamalert.org show here as they come in.");
            lv_obj_set_style_text_font(empty_lbl, &font_atkinson_14, 0);
            lv_obj_set_style_text_color(empty_lbl, theme_color(COLOR_TEXT_MUTED), 0);
            lv_obj_set_style_text_align(empty_lbl, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_width(empty_lbl, SCREEN_W - 16);
            lv_obj_align(empty_lbl, LV_ALIGN_CENTER, 0, 30);
            return;
        }

        // Newest first; FAR orders them by distance (from the CQ zone, so always "~"; unknown last).
        const services::HamAlertMessage* order[10];
        size_t n = 0;
        for (int i = (int)count - 1; i >= 0 && n < 10; i--) order[n++] = &alerts[i];
        if (sort_order == SortOrder::Closest) {
            order_closest_first(order, n, [](const services::HamAlertMessage* m) { return m->dist_km; });
        }
        const uint8_t dist_unit = config::get().unit_dist;
        for (size_t k = 0; k < n; k++) {
            const services::HamAlertMessage& a = *order[k];
            lv_obj_t* card = lv_obj_create(scroll_box);
            lv_obj_set_size(card, 292, 48); // Shrunk slightly to avoid scrolling collision bars
            lv_obj_set_style_bg_color(card, theme_color(COLOR_BG_PANEL), 0);
            lv_obj_set_style_border_color(card, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(card, 1, 0);
            lv_obj_set_style_radius(card, 4, 0);
            lv_obj_set_style_pad_all(card, 3, 0);
            lv_obj_set_scrollable(card, false);

            lv_color_t badge_bg = theme_color(COLOR_TEXT_MUTED);
            if (strcmp(a.type, "SOTA") == 0) badge_bg = theme_color(COLOR_BAND_GOOD);
            else if (strcmp(a.type, "POTA") == 0) badge_bg = theme_color(COLOR_ACCENT_PRIMARY);
            else if (strcmp(a.type, "DXCC") == 0) badge_bg = theme_color(COLOR_BAND_FAIR);

            lv_obj_t* badge = lv_obj_create(card);
            lv_obj_set_size(badge, 42, 18);
            lv_obj_align(badge, LV_ALIGN_TOP_LEFT, 2, 2);
            lv_obj_set_style_bg_color(badge, badge_bg, 0);
            lv_obj_set_style_border_width(badge, 0, 0);
            lv_obj_set_style_radius(badge, 2, 0);
            lv_obj_set_scrollable(badge, false);

            lv_obj_t* lbl_b = lv_label_create(badge);
            lv_label_set_text(lbl_b, a.type);
            lv_obj_set_style_text_font(lbl_b, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(lbl_b, theme_color(COLOR_TEXT_ON_ACCENT), 0);
            lv_obj_center(lbl_b);

            lv_obj_t* l_main = lv_label_create(card);
            char main_buf[64];
            snprintf(main_buf, sizeof(main_buf), "%s  -  %s MHz  [%s]",
                     a.time, a.freq, a.mode);
            lv_label_set_text(l_main, main_buf);
            lv_obj_set_style_text_font(l_main, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(l_main, theme_color(COLOR_TEXT_MUTED), 0);
            lv_obj_align(l_main, LV_ALIGN_TOP_LEFT, 52, 4);

            // Second line: call and reference, then the distance at the right (the name is cut to fit).
            lv_obj_t* l_dist = nullptr;
            if (a.dist_km >= 0) {
                char dist_buf[16];
                snprintf(dist_buf, sizeof(dist_buf), "~%ld %s", lroundf(units::dist_in(dist_unit, (float)a.dist_km)),
                         units::dist_unit(dist_unit));
                l_dist = lv_label_create(card);
                lv_label_set_text(l_dist, dist_buf);
                lv_obj_set_style_text_font(l_dist, &font_jetbrains_14, 0);
                lv_obj_set_style_text_color(l_dist, theme_color(COLOR_TEXT_MUTED), 0);
                lv_obj_align(l_dist, LV_ALIGN_BOTTOM_RIGHT, -4, -2);
            }
            lv_obj_t* l_sub = lv_label_create(card);
            char sub_buf[64];
            snprintf(sub_buf, sizeof(sub_buf), "%s  ->  %s", a.callsign, a.info);
            lv_label_set_text(l_sub, sub_buf);
            lv_obj_set_style_text_font(l_sub, &font_jetbrains_14, 0);
            lv_obj_set_style_text_color(l_sub, theme_color(COLOR_TEXT_MAIN), 0);
            if (l_dist) {
                lv_obj_update_layout(l_dist);
                lv_obj_set_width(l_sub, 292 - 6 - 8 - 8 - lv_obj_get_width(l_dist));
                lv_label_set_long_mode(l_sub, LV_LABEL_LONG_DOT);
            }
            lv_obj_align(l_sub, LV_ALIGN_BOTTOM_LEFT, 4, -2);
        }
    }

    void draw_hamalert_page(lv_obj_t* parent) {

        // Header bar like the DX page: the count and the SORT button (owner 2026-12-03).
        lv_obj_t* head = lv_obj_create(parent);
        constexpr int HEAD_H = 20;  // page_parts.h
        lv_obj_set_size(head, SCREEN_W, HEAD_H);
        lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_bg_color(head, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_side(head, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_color(head, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(head, 1, 0);
        lv_obj_set_style_radius(head, 0, 0);
        lv_obj_set_style_pad_all(head, 0, 0);
        lv_obj_set_scrollable(head, false);
        lbl_count = lv_label_create(head);
        lv_label_set_text(lbl_count, "ALERTS (0)");
        lv_obj_set_style_text_font(lbl_count, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_count, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(lbl_count, LV_ALIGN_LEFT_MID, 6, 0);
        btn_sort = lv_button_create(head);
        lv_obj_set_size(btn_sort, 58, 20);
        lv_obj_align(btn_sort, LV_ALIGN_RIGHT_MID, -6, 0);
        lv_obj_set_style_bg_color(btn_sort, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_color(btn_sort, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(btn_sort, 1, 0);
        lv_obj_set_style_radius(btn_sort, 3, 0);
        lv_obj_set_style_pad_all(btn_sort, 0, 0);
        lv_obj_add_event_cb(
            btn_sort,
            [](lv_event_t*) {
                sort_order = next_sort(sort_order);
                lv_label_set_text(lv_obj_get_child(btn_sort, 0), sort_label(sort_order));
                resort = true;
            },
            LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lbl_sort = lv_label_create(btn_sort);
        lv_label_set_text(lbl_sort, sort_label(sort_order));
        parts::header_button_style(btn_sort);

        // The list ends above the bottom-right corner box (corner.h: nothing of a page under home).
        scroll_box = lv_obj_create(parent);
        lv_obj_set_size(scroll_box, SCREEN_W, parts::FOOTER_Y - HEAD_H);
        lv_obj_align(scroll_box, LV_ALIGN_TOP_MID, 0, HEAD_H);
        footer = parts::footer_create(parent, false);
        lv_obj_set_style_bg_color(scroll_box, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(scroll_box, 0, 0);
        lv_obj_set_style_pad_all(scroll_box, 4, 0);
        lv_obj_set_flex_flow(scroll_box, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(scroll_box, 6, 0);
        lv_obj_set_scrollable(scroll_box, true);

        lv_obj_add_event_cb(scroll_box, [](lv_event_t*){
            if (refresh_timer) { lv_timer_delete(refresh_timer); refresh_timer = nullptr; }
            scroll_box = lbl_count = btn_sort = nullptr;
            footer = {};
        }, LV_EVENT_DELETE, nullptr);

        services::HamAlertManager::start(); 
        
        refresh_timer = lv_timer_create(update_hamalert_ui_cb, 500, nullptr);
        update_hamalert_ui_cb(nullptr); // Force explicit synchronous first draw pass right now
    }
}  // namespace ui
#endif  // QRP_HAS(HAMALERT)
