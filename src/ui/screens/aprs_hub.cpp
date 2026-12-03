#include "../../services/aprs_row_text.h"
#include "../sort_order.h"
#include "aprs_hub.h"
#include "../layout.h"
#include "../theme.h"
#include "../corner.h"
#include "../privacy.h"
#include "../fonts.h"
#include "../ui.h"
#include "../status_bar.h"
#include "../../services/aprs_manager.h"
#include "../../services/aprs_watch.h"
#include "../../core/geo.h"
#include "../../core/units.h"
#include "../../config/config.h"
#include <cstdio>
#include <cstring>
#include <Arduino.h>

namespace ui {

    static lv_obj_t* scr = nullptr;
    static lv_obj_t* tabview = nullptr;
    static lv_obj_t* list_container = nullptr;
    static lv_obj_t* msg_container = nullptr;
    
    static int active_type_idx = 0; 
    static const char* FILTER_TYPES[] = {"TYPE: ALL", "PORTABLE", "RUNNER", "RADIOS", "FIXED"};
    static SortOrder sort_order = SortOrder::Closest;  // the list as before: closest first
    static bool force_ui_refresh = false;
    static bool force_msg_refresh = false;

    static lv_obj_t* lbl_b_status = nullptr;
    static lv_obj_t* lbl_b_txcount = nullptr;
    static lv_obj_t* lbl_b_last = nullptr;
    static lv_obj_t* lbl_b_next = nullptr;
    static lv_obj_t* lbl_b_loc = nullptr;
    static lv_obj_t* lbl_b_sym = nullptr;
    static lv_obj_t* lbl_b_payload = nullptr;

    static lv_obj_t* btn_hdr_type = nullptr;
    static lv_obj_t* btn_hdr_dist = nullptr;
    static lv_obj_t* lbl_comment = nullptr;
    static lv_timer_t* ui_timer = nullptr;

    // One label per row (services::aprs_row_text lines the columns up in the monospace font; the
    // header sits on the same 6 px grid): four labels per row made this the heaviest page (44 KB of
    // the LVGL pool, 2026-11-06).
    struct AprsRow {
        lv_obj_t* base;
        lv_obj_t* l_line;
        uint8_t station;  // index into AprsManager::get_stations() (the list is ordered, maybe filtered)
    };
    static constexpr int ROWS = 15;  // rows on the page (the list holds more stations)
    static AprsRow* rows = nullptr;

    static void row_click(lv_event_t* e) {
        const int row = (intptr_t)lv_event_get_user_data(e);
        if (!rows || row < 0 || row >= ROWS || !lbl_comment) return;
        services::AprsManager::Lock lock;  // the APRS task writes the list
        const auto* st = services::AprsManager::get_stations();
        const size_t idx = rows[row].station;
        if (st && idx < services::AprsManager::get_station_count()) {
            char b[96];
            snprintf(b, sizeof(b), "CMT: %s", st[idx].comment[0] ? st[idx].comment : "(No comment info)");
            lv_label_set_text(lbl_comment, b);
        }
    }

    // The type filter of the header (TYPE: ALL, PORTABLE, RUNNER, RADIOS, FIXED). RADIOS matches the stored
    // "Radios/APRS" (it compared with "Radios" before v0.3.3 and so never matched).
    static bool keep_type(const services::AprsStation& s) {
        switch (active_type_idx) {
            case 1:  return strcmp(s.type, "Portable") == 0;
            case 2:  return strcmp(s.type, "Runner") == 0;
            case 3:  return strncmp(s.type, "Radios", 6) == 0;
            case 4:  return strcmp(s.type, "Fixed Base") == 0;
            default: return true;
        }
    }

    // The TRAFFIC footer when nothing is tapped: the newest watched station heard in the last hour, else the
    // connection state (watch list, owner 2026-12-03). Distances are hidden in screenshot builds.
    static void traffic_footer(int shown) {
        if (!lbl_comment) return;
        if (!services::AprsManager::is_connected()) {
            lv_label_set_text(lbl_comment, "OFFLINE: Establishing APRS-IS TCP/IP socket...");
            return;
        }
        char call[16];
        uint32_t heard = 0;
        float dist = 0;
        int brg = 0;
        if (services::AprsManager::last_watched(call, sizeof(call), heard, dist, brg) && millis() - heard < 3600000UL) {
            const unsigned mins = (unsigned)((millis() - heard) / 60000);
            char b[64];
            if (privacy::HIDE_POSITIONS) {
                snprintf(b, sizeof(b), "%s heard %um ago", call, mins);
            } else {
                const uint8_t unit = config::get().unit_dist;
                snprintf(b, sizeof(b), "%s heard %um ago, %ld %s %s", call, mins, lroundf(units::dist_in(unit, dist)),
                         units::dist_unit(unit), geo::compass16(brg));
            }
            lv_label_set_text(lbl_comment, b);
        } else if (shown == 0) {
            lv_label_set_text(lbl_comment, "WAITING: No stations tracked. Awaiting beacons.");
        } else {
            lv_label_set_text(lbl_comment, "COMMENT: Tap a station row for details.");
        }
    }

    static void toggle_type_filter_cb(lv_event_t* e) {
        active_type_idx = (active_type_idx + 1) % 5;
        lv_label_set_text(lv_obj_get_child(btn_hdr_type, 0), FILTER_TYPES[active_type_idx]);
        force_ui_refresh = true; 
    }

    static void toggle_dist_sort_cb(lv_event_t* e) {
        sort_order = next_sort(sort_order);
        lv_label_set_text(lv_obj_get_child(btn_hdr_dist, 0), sort_label(sort_order));
        force_ui_refresh = true;  // the page orders its rows; the shared list isn't sorted any more
    }

    static void force_tx_click_cb(lv_event_t* e) {
        services::AprsManager::trigger_manual_beacon();
    }

    static void update_hub_ui(lv_timer_t* t) {
        if(!scr || !rows) return;

        // Redraw also when the distance unit changes (web console).
        static uint8_t drawn_units = 0xFF;
        const uint8_t units_key = config::display_units_key(config::get());
        // Every 30 s too, so the footer's "heard 2m ago" stays right.
        static uint32_t last_draw = 0;
        if (services::AprsManager::is_dirty() || force_ui_refresh || units_key != drawn_units ||
            millis() - last_draw > 30000) {
            drawn_units = units_key;
            force_ui_refresh = false;
            last_draw = millis();

            if (list_container && !lv_obj_is_hidden(list_container)) {
                lv_obj_set_hidden(list_container, true);
                int vis = 0;
                {
                    services::AprsManager::Lock lock;  // the APRS task writes the list
                    services::AprsManager::clear_dirty();  // before reading: a change from now on marks it again
                    const auto* st = services::AprsManager::get_stations();
                    const size_t c = st ? services::AprsManager::get_station_count() : 0;
                    const char* watch = config::get().aprs_watch;
                    // Watched stations first (newest first), then closest or newest first (services/aprs_watch.h).
                    uint8_t order[ROWS];
                    const size_t n = services::aprs_watch::order(
                        st, c, sort_order == SortOrder::Closest,
                        [watch](const services::AprsStation& s) { return services::aprs_watch::matches(watch, s.callsign); },
                        keep_type, order, ROWS);
                    for (size_t k = 0; k < n; k++) {
                        const services::AprsStation& s = st[order[k]];
                        const bool watched = services::aprs_watch::matches(watch, s.callsign);
                        // First character: "*" for a watched station, else a space (the label starts 6 px left
                        // of the old place, so the columns stay under the header).
                        char line[64];
                        line[0] = watched ? '*' : ' ';
                        services::aprs_row_text(s.callsign, s.type, s.distance_km, s.bearing_deg, privacy::HIDE_POSITIONS,
                                                config::get().unit_dist, line + 1, sizeof(line) - 1);
                        lv_label_set_text(rows[vis].l_line, line);
                        lv_obj_set_style_text_color(rows[vis].l_line,
                                                    theme_color(watched ? COLOR_ACCENT_PRIMARY : COLOR_TEXT_MAIN), 0);
                        rows[vis].station = order[k];
                        lv_obj_set_hidden(rows[vis].base, false);
                        vis++;
                    }
                }
                for (int i = vis; i < ROWS; i++) lv_obj_set_hidden(rows[i].base, true);
                lv_obj_set_hidden(list_container, false);

                if (lv_tabview_get_tab_active(tabview) == 0) traffic_footer(vis);
            } else {
                services::AprsManager::clear_dirty();
            }
        }

        if (services::AprsManager::is_msg_dirty() || force_msg_refresh) {
            force_msg_refresh = false;

            if (msg_container) {
                lv_obj_clean(msg_container);
                services::AprsMessage msgs[10];  // a copy (800 B, loop stack): the list changes in other tasks
                const size_t m_count = services::AprsManager::copy_messages(msgs, 10);

                if (m_count == 0) {
                    lv_obj_t* m_empty = lv_label_create(msg_container);
                    lv_label_set_text(m_empty, "Inbox empty. Listening for incoming messages...");
                    lv_obj_set_style_text_font(m_empty, &font_jetbrains_10, 0);
                    lv_obj_set_style_text_color(m_empty, theme_color(COLOR_TEXT_MUTED), 0);
                } else {
                    for(size_t i=0; i<m_count; i++) {
                        lv_obj_t* m_row = lv_obj_create(msg_container);
                        lv_obj_set_size(m_row, 310, 24);
                        lv_obj_set_style_bg_color(m_row, theme_color(COLOR_BG_PANEL), 0);
                        lv_obj_set_style_border_width(m_row, 0, 0);
                        lv_obj_set_style_pad_all(m_row, 2, 0);

                        lv_obj_t* lbl = lv_label_create(m_row);
                        lv_label_set_long_mode(lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
                        lv_obj_set_width(lbl, 300);
                        lv_obj_set_style_text_font(lbl, &font_jetbrains_10, 0);

                        char m_buf[96];
                        snprintf(m_buf, sizeof(m_buf), "%.15s: %.63s", msgs[i].from, msgs[i].text);  // from[16], text[64]
                        lv_label_set_text(lbl, m_buf);
                    }
                }
            }
        }

        if (lbl_b_status && tabview && lv_tabview_get_tab_active(tabview) == 2) {
            auto& cfg = config::get();
            bool is_conn = services::AprsManager::is_connected();
            lv_label_set_text(lbl_b_status, is_conn ? "APRS-IS: CONNECTED" : "APRS-IS: RECONNECTING");
            lv_obj_set_style_text_color(lbl_b_status, is_conn ? theme_color(COLOR_STATUS_OK) : theme_color(COLOR_STATUS_ERROR), 0);

            char s_buf[128];  // "PAYLOAD: <call>-<ssid>>APRS: <payload up to 95>"
            snprintf(s_buf, sizeof(s_buf), "BEACONS SENT: %u", (unsigned)services::AprsManager::get_tx_count());
            lv_label_set_text(lbl_b_txcount, s_buf);

            uint32_t last = services::AprsManager::get_last_tx_time();
            if (last == 0) {
                lv_label_set_text(lbl_b_last, "LAST TX: Never transmitted yet.");
                lv_label_set_text(lbl_b_next, "NEXT TX: Awaiting radio handshake...");
            } else {
                uint32_t elapsed_sec = (millis() - last) / 1000;
                snprintf(s_buf, sizeof(s_buf), "LAST TX: %u mins %u secs ago", (unsigned)(elapsed_sec / 60), (unsigned)(elapsed_sec % 60));
                lv_label_set_text(lbl_b_last, s_buf);

                int remaining = (30 * 60) - elapsed_sec; if(remaining < 0) remaining = 0;
                snprintf(s_buf, sizeof(s_buf), "NEXT TX: scheduled in %d mins %d secs", remaining / 60, remaining % 60);
                lv_label_set_text(lbl_b_next, s_buf);
            }

            snprintf(s_buf, sizeof(s_buf), "LOCATION: %.4f N / %.4f E [Grid: %s]", cfg.lat, cfg.lon, cfg.grid);
            if (privacy::HIDE_POSITIONS) snprintf(s_buf, sizeof(s_buf), "LOCATION: (hidden) [Grid: %s]", cfg.grid);
            lv_label_set_text(lbl_b_loc, s_buf);

            const char* human_sym = "Observer";
            if (strcmp(cfg.aprs_icon, "/[") == 0) human_sym = "Runner / Tactical Observer";
            else if (strcmp(cfg.aprs_icon, "/-") == 0) human_sym = "House / Fixed Base Station";
            else if (strcmp(cfg.aprs_icon, "I&") == 0) human_sym = "Internet Gateway (IGate)";
            else if (strcmp(cfg.aprs_icon, "\\Y") == 0) human_sym = "APRS/Radios Handheld Matrix";
            else if (strcmp(cfg.aprs_icon, "/;") == 0) human_sym = "Portable Operation Tent";
            else if (strcmp(cfg.aprs_icon, "\\F") == 0) human_sym = "Field Day Operations";
            else if (strcmp(cfg.aprs_icon, "\\;") == 0) human_sym = "Park/Picnic Station Vector";
            snprintf(s_buf, sizeof(s_buf), "MAP ICON: %s (%s)", human_sym, cfg.aprs_icon);
            lv_label_set_text(lbl_b_sym, s_buf);

            char p_buf[96]; services::AprsManager::get_current_payload(p_buf, sizeof(p_buf));
            if (privacy::HIDE_POSITIONS) snprintf(p_buf, sizeof(p_buf), "(position hidden)");  // screenshot builds
            snprintf(s_buf, sizeof(s_buf), "PAYLOAD: %s-%d>APRS: %s", cfg.callsign, (int)cfg.aprs_ssid, p_buf);
            lv_label_set_text(lbl_b_payload, s_buf);
        }
    }

    void draw_aprs_hub_page(lv_obj_t* parent) {
        if (!rows) {
            rows = (AprsRow*)calloc(ROWS, sizeof(AprsRow));
            if (!rows) return;
        }

        status_bar_set_title("APRS-IS Hub");

        scr = lv_obj_create(parent);
        lv_obj_set_size(scr, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_color(scr, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(scr, 0, 0);
        lv_obj_set_style_pad_all(scr, 0, 0);
        lv_obj_set_scrollable(scr, false);

        lv_obj_t* foot = lv_obj_create(scr);
        lv_obj_set_size(foot, SCREEN_W, 36);
        lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(foot, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_side(foot, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_color(foot, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(foot, 1, 0);
        lv_obj_set_style_pad_all(foot, 0, 0);
        lv_obj_set_scrollable(foot, false);

        lbl_comment = lv_label_create(foot);
        lv_label_set_text(lbl_comment, "COMMENT: Tap a station row for details.");
        lv_obj_set_style_text_font(lbl_comment, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_comment, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(lbl_comment, LV_ALIGN_TOP_LEFT, 6, 2);
        lv_obj_set_size(lbl_comment, CONTENT_RIGHT - 6, 12);  // one line, before the corner (corner.h)
        lv_label_set_long_mode(lbl_comment, LV_LABEL_LONG_DOT);

        lv_obj_t* btn_radar = lv_button_create(foot);
        lv_obj_set_size(btn_radar, 36, 16);
        lv_obj_align(btn_radar, LV_ALIGN_BOTTOM_LEFT, 6, -2);
        lv_obj_set_style_bg_color(btn_radar, theme_color(COLOR_ACCENT_PRIMARY), 0);
        lv_obj_set_style_radius(btn_radar, 3, 0);
        lv_obj_set_style_pad_all(btn_radar, 0, 0);
        lv_obj_add_event_cb(btn_radar, [](lv_event_t*){
            ui_navigate_local(PAGE_APRS_RADAR); 
        }, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lbl_br = lv_label_create(btn_radar);
        lv_label_set_text(lbl_br, LV_SYMBOL_GPS);
        lv_obj_set_style_text_font(lbl_br, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_br, theme_color(COLOR_TEXT_ON_ACCENT), 0);
        lv_obj_center(lbl_br);

        tabview = lv_tabview_create(scr);
        lv_tabview_set_tab_bar_position(tabview, LV_DIR_TOP);
        lv_tabview_set_tab_bar_size(tabview, 24);
        lv_obj_set_size(tabview, SCREEN_W, 180);
        lv_obj_align(tabview, LV_ALIGN_TOP_MID, 0, 0);

        lv_obj_set_style_bg_color(tabview, theme_color(COLOR_BG_APP), 0);
        lv_obj_t* tab_cont = lv_tabview_get_content(tabview);
        if (tab_cont) lv_obj_set_style_bg_color(tab_cont, theme_color(COLOR_BG_APP), 0);

        lv_obj_t* tab_btns = lv_tabview_get_tab_bar(tabview);
        lv_obj_set_style_bg_color(tab_btns, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_text_font(tab_btns, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(tab_btns, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_set_style_text_color(tab_btns, theme_color(COLOR_ACCENT_PRIMARY), (lv_style_selector_t)LV_PART_ITEMS | LV_STATE_CHECKED);
        lv_obj_set_style_border_color(tab_btns, theme_color(COLOR_ACCENT_PRIMARY), (lv_style_selector_t)LV_PART_ITEMS | LV_STATE_CHECKED);
        lv_obj_set_style_border_width(tab_btns, 2, (lv_style_selector_t)LV_PART_ITEMS | LV_STATE_CHECKED);
        lv_obj_set_style_border_side(tab_btns, LV_BORDER_SIDE_BOTTOM, (lv_style_selector_t)LV_PART_ITEMS | LV_STATE_CHECKED);

        lv_obj_t* t1 = lv_tabview_add_tab(tabview, "TRAFFIC");
        lv_obj_t* t2 = lv_tabview_add_tab(tabview, "MESSAGES");
        lv_obj_t* t3 = lv_tabview_add_tab(tabview, "MY BEACON");

        lv_obj_set_style_bg_color(t1, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_pad_all(t1, 0, 0);
        lv_obj_set_scrollable(t1, false);
        lv_obj_set_style_bg_color(t2, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_pad_all(t2, 4, 0);
        lv_obj_set_scrollable(t2, false);
        lv_obj_set_style_bg_color(t3, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_pad_all(t3, 4, 0);
        lv_obj_set_scrollable(t3, false);

        lv_obj_t* head = lv_obj_create(t1);
        lv_obj_set_size(head, SCREEN_W, 22);
        lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_bg_color(head, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_side(head, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_color(head, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(head, 1, 0);
        lv_obj_set_style_pad_all(head, 0, 0);
        lv_obj_set_scrollable(head, false);

        lv_obj_t* hl1 = lv_label_create(head); lv_label_set_text(hl1, "CALL"); lv_obj_set_style_text_font(hl1, &font_jetbrains_10, 0); lv_obj_set_style_text_color(hl1, theme_color(COLOR_TEXT_MUTED), 0); lv_obj_align(hl1, LV_ALIGN_LEFT_MID, 6, 0);

        btn_hdr_type = lv_button_create(head);
        lv_obj_set_size(btn_hdr_type, 78, 18);
        lv_obj_align(btn_hdr_type, LV_ALIGN_LEFT_MID, 64, 0);  // over the type column (x 66, after the 9-character call)
        lv_obj_set_style_bg_color(btn_hdr_type, theme_color(COLOR_BG_APP), 0); lv_obj_set_style_border_color(btn_hdr_type, theme_color(COLOR_BORDER), 0); lv_obj_set_style_border_width(btn_hdr_type, 1, 0); lv_obj_set_style_radius(btn_hdr_type, 3, 0); lv_obj_set_style_pad_all(btn_hdr_type, 0, 0);
        lv_obj_add_event_cb(btn_hdr_type, toggle_type_filter_cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lbl_ht = lv_label_create(btn_hdr_type); lv_label_set_text(lbl_ht, FILTER_TYPES[active_type_idx]); lv_obj_set_style_text_font(lbl_ht, &font_jetbrains_10, 0); lv_obj_set_style_text_color(lbl_ht, theme_color(COLOR_TEXT_MAIN), 0); lv_obj_center(lbl_ht);

        btn_hdr_dist = lv_button_create(head);
        lv_obj_set_size(btn_hdr_dist, 72, 18);
        lv_obj_align(btn_hdr_dist, LV_ALIGN_LEFT_MID, 142, 0);
        lv_obj_set_style_bg_color(btn_hdr_dist, theme_color(COLOR_BG_APP), 0); lv_obj_set_style_border_color(btn_hdr_dist, theme_color(COLOR_BORDER), 0); lv_obj_set_style_border_width(btn_hdr_dist, 1, 0); lv_obj_set_style_radius(btn_hdr_dist, 3, 0); lv_obj_set_style_pad_all(btn_hdr_dist, 0, 0);
        lv_obj_add_event_cb(btn_hdr_dist, toggle_dist_sort_cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lbl_hd = lv_label_create(btn_hdr_dist);
        lv_label_set_text(lbl_hd, sort_label(sort_order));
        lv_obj_set_style_text_font(lbl_hd, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_hd, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_center(lbl_hd);

        lv_obj_t* hl4 = lv_label_create(head);
        lv_label_set_text(hl4, "BRG / AZM");
        lv_obj_set_style_text_font(hl4, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(hl4, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(hl4, LV_ALIGN_LEFT_MID, 222, 0);

        list_container = lv_obj_create(t1);
        lv_obj_set_size(list_container, SCREEN_W, 142);
        lv_obj_align(list_container, LV_ALIGN_TOP_MID, 0, 22);
        lv_obj_set_style_bg_opa(list_container, 0, 0);
        lv_obj_set_style_border_width(list_container, 0, 0);
        lv_obj_set_style_pad_all(list_container, 0, 0);
        lv_obj_set_flex_flow(list_container, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(list_container, true);
        lv_obj_set_hidden(list_container, true);

        for (int i = 0; i < ROWS; i++) {
            lv_obj_t* r = lv_obj_create(list_container);
            lv_obj_set_size(r, SCREEN_W, 21);
            lv_obj_set_style_bg_color(r, (i % 2 == 0) ? theme_color(COLOR_BG_PANEL) : theme_color(COLOR_BG_APP), 0);
            lv_obj_set_style_border_width(r, 0, 0);
            lv_obj_set_style_radius(r, 0, 0);
            lv_obj_set_style_pad_all(r, 0, 0);
            lv_obj_set_scrollable(r, false);
            lv_obj_set_clickable(r, true);
            lv_obj_set_hidden(r, true);
            lv_obj_add_event_cb(r, row_click, LV_EVENT_CLICKED, (void*)(intptr_t)i);
            
            rows[i].base = r;
            rows[i].l_line = lv_label_create(r);
            lv_obj_set_style_text_font(rows[i].l_line, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(rows[i].l_line, theme_color(COLOR_TEXT_MAIN), 0);
            lv_obj_align(rows[i].l_line, LV_ALIGN_LEFT_MID, 0, 0);  // first character: watch marker
        }
        lv_obj_set_hidden(list_container, false);

        msg_container = lv_obj_create(t2);
        lv_obj_set_size(msg_container, 312, 124); 
        lv_obj_align(msg_container, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_bg_opa(msg_container, 0, 0);
        lv_obj_set_style_border_width(msg_container, 0, 0);
        lv_obj_set_style_pad_all(msg_container, 2, 0);
        lv_obj_set_flex_flow(msg_container, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(msg_container, 4, 0);
        lv_obj_set_scrollable(msg_container, true);

        lv_obj_t* btn_compose = lv_button_create(t2);
        lv_obj_set_size(btn_compose, 312, 24);
        lv_obj_align(btn_compose, LV_ALIGN_BOTTOM_MID, 0, 0); 
        lv_obj_set_style_bg_color(btn_compose, theme_color(COLOR_ACCENT_PRIMARY), 0);
        lv_obj_set_style_radius(btn_compose, 3, 0);
        lv_obj_add_event_cb(btn_compose, [](lv_event_t*){
            ui_navigate_local(PAGE_APRS_MSG); 
        }, LV_EVENT_CLICKED, nullptr);

        lv_obj_t* lbl_compose = lv_label_create(btn_compose);
        lv_label_set_text(lbl_compose, "COMPOSE NEW MESSAGE");
        lv_obj_set_style_text_font(lbl_compose, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_compose, theme_color(COLOR_TEXT_ON_ACCENT), 0);
        lv_obj_center(lbl_compose);

        lv_obj_t* b_card = lv_obj_create(t3);
        lv_obj_set_size(b_card, 312, 130);
        lv_obj_align(b_card, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_bg_color(b_card, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_color(b_card, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(b_card, 1, 0);
        lv_obj_set_style_pad_all(b_card, 4, 0);
        lv_obj_set_scrollable(b_card, false);

        lbl_b_status = lv_label_create(b_card);  lv_obj_set_style_text_font(lbl_b_status, &font_jetbrains_10, 0); lv_obj_align(lbl_b_status, LV_ALIGN_TOP_LEFT, 2, 2);
        lbl_b_txcount = lv_label_create(b_card); lv_obj_set_style_text_font(lbl_b_txcount, &font_jetbrains_10, 0); lv_obj_set_style_text_color(lbl_b_txcount, theme_color(COLOR_TEXT_MAIN), 0); lv_obj_align(lbl_b_txcount, LV_ALIGN_TOP_RIGHT, -2, 2);
        lbl_b_last = lv_label_create(b_card);   lv_obj_set_style_text_font(lbl_b_last, &font_jetbrains_10, 0); lv_obj_set_style_text_color(lbl_b_last, theme_color(COLOR_TEXT_MAIN), 0); lv_obj_align(lbl_b_last, LV_ALIGN_TOP_LEFT, 2, 16);
        lbl_b_next = lv_label_create(b_card);   lv_obj_set_style_text_font(lbl_b_next, &font_jetbrains_10, 0); lv_obj_set_style_text_color(lbl_b_next, theme_color(COLOR_TEXT_MUTED), 0); lv_obj_align(lbl_b_next, LV_ALIGN_TOP_LEFT, 2, 30);
        lbl_b_loc = lv_label_create(b_card);    lv_obj_set_style_text_font(lbl_b_loc, &font_jetbrains_10, 0); lv_obj_set_style_text_color(lbl_b_loc, theme_color(COLOR_TEXT_MAIN), 0); lv_obj_align(lbl_b_loc, LV_ALIGN_TOP_LEFT, 2, 48);
        lbl_b_sym = lv_label_create(b_card);    lv_obj_set_style_text_font(lbl_b_sym, &font_jetbrains_10, 0); lv_obj_set_style_text_color(lbl_b_sym, theme_color(COLOR_TEXT_MAIN), 0); lv_obj_align(lbl_b_sym, LV_ALIGN_TOP_LEFT, 2, 62);
        
        lbl_b_payload = lv_label_create(b_card);
        lv_label_set_long_mode(lbl_b_payload, LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_obj_set_width(lbl_b_payload, 295);
        lv_obj_set_style_text_font(lbl_b_payload, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_b_payload, theme_color(COLOR_ACCENT_PRIMARY), 0);
        lv_obj_align(lbl_b_payload, LV_ALIGN_TOP_LEFT, 2, 84);

        lv_obj_t* btn_tx = lv_button_create(t3);
        lv_obj_set_size(btn_tx, 120, 20);
        lv_obj_align(btn_tx, LV_ALIGN_TOP_LEFT, 4, 114); 
        lv_obj_set_style_bg_color(btn_tx, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_color(btn_tx, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(btn_tx, 1, 0);
        lv_obj_set_style_radius(btn_tx, 3, 0);
        lv_obj_add_event_cb(btn_tx, force_tx_click_cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lbl_btx = lv_label_create(btn_tx);
        lv_label_set_text(lbl_btx, "FORCE BEACON NOW");
        lv_obj_set_style_text_font(lbl_btx, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_btx, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_center(lbl_btx);

        lv_obj_add_event_cb(scr, [](lv_event_t*){
            if(ui_timer) { lv_timer_delete(ui_timer); ui_timer = nullptr; }
            scr = list_container = msg_container = lbl_comment = tabview = btn_hdr_type = btn_hdr_dist = nullptr;
            lbl_b_status = lbl_b_txcount = lbl_b_last = lbl_b_next = lbl_b_loc = lbl_b_sym = lbl_b_payload = nullptr;
            if (rows) { free(rows); rows = nullptr; }
        }, LV_EVENT_DELETE, NULL);

        force_ui_refresh = true;
        force_msg_refresh = true;

        ui_timer = lv_timer_create(update_hub_ui, 300, NULL);
    }
}