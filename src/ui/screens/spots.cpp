#include "spots.h"
#include "../layout.h"
#include "../theme.h"
#include "../page_parts.h"
#include "../corner.h"
#include "../fonts.h"
#include "../sort_order.h"
#include "../../config/config.h"
#include "../../services/dx_manager.h"
#include "../../services/dx_status_text.h"
#include <Arduino.h>
#include <lvgl.h>
#include <cstdio>
#include <cstring>
#include "../../core/edition_gen.h"
#if QRP_HAS(DX)

namespace ui {

    static lv_obj_t* scr = nullptr;
    static lv_obj_t* btn_freq = nullptr;
    static lv_obj_t* btn_mode = nullptr;
    static lv_obj_t* btn_sort = nullptr;
    static SortOrder sort_order = SortOrder::Newest;  // kept while the CYD runs, like the filters
    static lv_obj_t* list_container = nullptr;
    static lv_obj_t* lbl_comment = nullptr;  // the footer's left text: the status line, or a tapped spot's comment
    static parts::Footer footer;
    static lv_obj_t* status_dot = nullptr;
    static lv_timer_t* ui_timer = nullptr;
    static bool filters_changed = false;  // set by the FREQ/MODE buttons

    static int active_band_idx = 0; 
    static const char* BANDS[] = {"ALL", "160m", "80m", "40m", "20m", "15m", "10m", "6m"};
    
    static int active_mode_idx = 0; 
    static const char* MODES[] = {"ALL", "CW", "SSB", "FT8", "FT4"};

    // One label per row (services::dx_row_text lines up the columns in the monospace font): five
    // labels per row made this the page with the highest LVGL pool use.
    struct RowWidgets {
        lv_obj_t* base_row;
        lv_obj_t* lbl;
    };
    static RowWidgets row_pool[20];
    static const services::DxSpot* displayed_spots[20]; 

    static bool match_band(float freq, int band_idx) {
        if (band_idx == 0) return true;
        float mhz = (freq > 1000.0f) ? (freq / 1000.0f) : freq;
        switch (band_idx) {
            case 1: return (mhz >= 1.8f && mhz <= 2.0f);
            case 2: return (mhz >= 3.5f && mhz <= 4.0f);
            case 3: return (mhz >= 7.0f && mhz <= 7.3f);
            case 4: return (mhz >= 14.0f && mhz <= 14.35f);
            case 5: return (mhz >= 21.0f && mhz <= 21.45f);
            case 6: return (mhz >= 28.0f && mhz <= 29.7f);
            case 7: return (mhz >= 50.0f && mhz <= 54.0f);
            default: return false;
        }
    }

    static bool match_mode(const char* spot_mode, int mode_idx) {
        if (mode_idx == 0) return true;
        return strcasecmp(spot_mode, MODES[mode_idx]) == 0;
    }

    static void row_clicked_cb(lv_event_t* e) {
        intptr_t index = (intptr_t)lv_event_get_user_data(e);
        if (displayed_spots[index] && lbl_comment) {
            char buf[64];
            snprintf(buf, sizeof(buf), "COMMENT: %s", displayed_spots[index]->comment);
            lv_label_set_text(lbl_comment, buf);
        }
    }

    static void filter_freq_cb(lv_event_t* e) {
        filters_changed = true;
        active_band_idx = (active_band_idx + 1) % (sizeof(BANDS) / sizeof(BANDS[0]));
        char buf[16];
        snprintf(buf, sizeof(buf), "FREQ: %s", BANDS[active_band_idx]);
        parts::header_button_text(btn_freq, buf);
        services::DxManager::update(); // force check instantly
    }

    static void filter_mode_cb(lv_event_t* e) {
        filters_changed = true;
        active_mode_idx = (active_mode_idx + 1) % (sizeof(MODES) / sizeof(MODES[0]));
        char buf[16];
        snprintf(buf, sizeof(buf), "MODE: %s", MODES[active_mode_idx]);
        parts::header_button_text(btn_mode, buf);
        services::DxManager::update(); 
    }

    static void sort_cb(lv_event_t*) {
        filters_changed = true;
        sort_order = next_sort(sort_order);
        parts::header_button_text(btn_sort, sort_label(sort_order));
        services::DxManager::update();
    }

    static void update_spots_ui() {
        if (!scr) return;

        // 1. Stream data from the network ring buffer continuously
        services::DxManager::update();

        // 2. Refresh top system status connection indicators
        auto current_status = services::DxManager::get_status();

        // A lost link (cluster restart, silence timeout, lost WiFi) used to stay down until the page
        // was opened again: while the page is open, reconnect every 30 s (docs/DATA_FLOW.md).
        static uint32_t disconnected_since = 0;
        if (current_status != services::DX_STATUS_DISCONNECTED) {
            disconnected_since = 0;
        } else if (!disconnected_since) {
            disconnected_since = millis() | 1;
        } else if (millis() - disconnected_since > 30000) {
            disconnected_since = 0;
            services::DxManager::start();
        }
        if (status_dot) {
            if (current_status == services::DX_STATUS_CONNECTED) {
                lv_obj_set_style_bg_color(status_dot, theme_color(COLOR_STATUS_OK), 0);
            } else if (current_status == services::DX_STATUS_DISCONNECTED) {
                lv_obj_set_style_bg_color(status_dot, theme_color(COLOR_STATUS_ERROR), 0);
            } else {
                lv_obj_set_style_bg_color(status_dot, theme_color(COLOR_STATUS_WARN), 0);
            }
        }

        // The status line follows the connection on every tick (it used to change only with new
        // spots, so after a restart the page said nothing while it waited).
        static services::DxStatus last_status = services::DX_STATUS_DISCONNECTED;
        static size_t last_total = SIZE_MAX, last_shown = SIZE_MAX;
        static size_t shown = 0;

        const bool redraw = services::DxManager::is_dirty() || filters_changed;
        if (redraw) {
            filters_changed = false;
            const services::DxSpot* raw_spots = services::DxManager::get_spots();
            const size_t total_raw = raw_spots ? services::DxManager::get_spot_count() : 0;
            memset(displayed_spots, 0, sizeof(displayed_spots));

            // Every match (newest first), then CLOSE orders them by distance; 20 rows are shown.
            const services::DxSpot* matches[50];
            size_t found = 0;
            for (size_t i = 0; i < total_raw && found < 50; i++) {
                if (match_band(raw_spots[i].freq, active_band_idx) && match_mode(raw_spots[i].mode, active_mode_idx)) {
                    matches[found++] = &raw_spots[i];
                }
            }
            const bool close = sort_order == SortOrder::Closest;
            if (close) order_closest_first(matches, found, [](const services::DxSpot* s) { return s->dist_km; });
            const size_t match_count = found < 20 ? found : 20;
            const uint8_t dist_unit = config::get().unit_dist;

            // Suspend rendering frames during mass layout updates for smoother performance
            lv_obj_set_hidden(list_container, true);
            for (size_t i = 0; i < match_count; i++) {
                displayed_spots[i] = matches[i];
                char line[80];
                services::dx_row_text(*matches[i], close, dist_unit, line, sizeof(line));
                lv_label_set_text(row_pool[i].lbl, line);
                lv_obj_set_hidden(row_pool[i].base_row, false);
            }
            for (size_t i = match_count; i < 20; i++) {
                if (row_pool[i].base_row) lv_obj_set_hidden(row_pool[i].base_row, true);
            }
            lv_obj_set_hidden(list_container, false);
            shown = match_count;
            services::DxManager::clear_dirty();
        }

        const size_t total = services::DxManager::get_spots() ? services::DxManager::get_spot_count() : 0;
        if (lbl_comment && (redraw || current_status != last_status || total != last_total || shown != last_shown)) {
            lv_label_set_text(lbl_comment, services::dx_status_line(current_status, total, shown,
                                                                    sort_order == SortOrder::Closest,
                                                                    services::DxManager::no_locations()));
            parts::footer_set(footer, nullptr, current_status == services::DX_STATUS_CONNECTED ? "live" : "",
                              current_status == services::DX_STATUS_DISCONNECTED);
            last_status = current_status;
            last_total = total;
            last_shown = shown;
        }
    }

    void draw_spots_page(lv_obj_t* parent) {
        scr = lv_obj_create(parent);
        lv_obj_set_size(scr, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_color(scr, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(scr, 0, 0);
        lv_obj_set_style_pad_all(scr, 0, 0);
        lv_obj_set_scrollable(scr, false);

        // Shifted overlay position completely clear of text layout bounds
        status_dot = lv_obj_create(lv_layer_top());
        lv_obj_set_size(status_dot, 6, 6);
        lv_obj_set_pos(status_dot, 118, 9); 
        lv_obj_set_style_radius(status_dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(status_dot, 0, 0);
        lv_obj_set_style_bg_color(status_dot, theme_color(COLOR_STATUS_ERROR), 0);

        // Page parts (UI guide): a 20 px header with the filter and sort buttons, striped 20 px rows, the footer.
        constexpr int HEAD_H = 20;
        lv_obj_t* header_bar = lv_obj_create(scr);
        lv_obj_set_size(header_bar, SCREEN_W, HEAD_H);
        lv_obj_align(header_bar, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_bg_color(header_bar, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_side(header_bar, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_color(header_bar, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(header_bar, 1, 0);
        lv_obj_set_style_pad_all(header_bar, 0, 0);
        lv_obj_set_scrollable(header_bar, false);

        lv_obj_t* l_call = lv_label_create(header_bar);
        lv_label_set_text(l_call, "CALL");
        lv_obj_set_style_text_font(l_call, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(l_call, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(l_call, LV_ALIGN_LEFT_MID, 6, 0);

        // The filters last between visits: the buttons show them (they always said ALL; review 2026-12-03).
        char lbl[16];
        snprintf(lbl, sizeof(lbl), "FREQ: %s", BANDS[active_band_idx]);
        btn_freq = parts::header_button(header_bar, lbl, filter_freq_cb);
        lv_obj_set_width(btn_freq, 58);  // fixed: the label changes with the filter
        lv_obj_align(btn_freq, LV_ALIGN_LEFT_MID, 62, 0);  // over the frequency column
        snprintf(lbl, sizeof(lbl), "MODE: %s", MODES[active_mode_idx]);
        btn_mode = parts::header_button(header_bar, lbl, filter_mode_cb);
        lv_obj_set_width(btn_mode, 58);
        lv_obj_align(btn_mode, LV_ALIGN_LEFT_MID, 124, 0);  // over the mode column
        // NEW shows the spotter in this column, CLOSE the distance (owner 2026-12-03).
        btn_sort = parts::header_button(header_bar, sort_label(sort_order), sort_cb);
        lv_obj_set_width(btn_sort, 58);
        lv_obj_align(btn_sort, LV_ALIGN_LEFT_MID, 186, 0);  // over the spotter column

        footer = parts::footer_create(scr, false);
        lbl_comment = footer.left;

        list_container = lv_obj_create(scr);
        lv_obj_set_size(list_container, SCREEN_W, parts::FOOTER_Y - HEAD_H);
        lv_obj_align(list_container, LV_ALIGN_TOP_MID, 0, HEAD_H);
        lv_obj_set_style_bg_opa(list_container, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(list_container, 0, 0);
        lv_obj_set_style_pad_all(list_container, 0, 0);
        lv_obj_set_flex_flow(list_container, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(list_container, 0, 0);
        lv_obj_set_scrollable(list_container, true);

        for (int i = 0; i < 20; i++) {
            lv_obj_t* row = lv_obj_create(list_container);
            lv_obj_set_size(row, SCREEN_W, parts::ROW_H);
            lv_obj_set_style_bg_color(row, parts::row_bg(i), 0);
            lv_obj_set_style_border_width(row, 0, 0);
            lv_obj_set_style_radius(row, 0, 0);
            lv_obj_set_style_pad_all(row, 0, 0);
            lv_obj_set_scrollable(row, false);
            lv_obj_set_clickable(row, true);
            lv_obj_set_hidden(row, true);

            lv_obj_add_event_cb(row, row_clicked_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
            row_pool[i].base_row = row;

            row_pool[i].lbl = lv_label_create(row);
            lv_obj_set_style_text_font(row_pool[i].lbl, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(row_pool[i].lbl, theme_color(COLOR_TEXT_MAIN), 0);
            lv_obj_set_width(row_pool[i].lbl, SCREEN_W - 6);
            lv_label_set_long_mode(row_pool[i].lbl, LV_LABEL_LONG_CLIP);
            lv_obj_align(row_pool[i].lbl, LV_ALIGN_LEFT_MID, 6, 0);
        }

        lv_obj_add_event_cb(scr, [](lv_event_t* e) {
            if (ui_timer) { lv_timer_delete(ui_timer); ui_timer = nullptr; }
            if (status_dot) { lv_obj_delete(status_dot); status_dot = nullptr; }

            // Closed whenever the page goes, cycling too: the connection and its list stay out of the heap that
            // downloads need (owner 2026-12-05; a cycling visit logs in again and asks for the last 30 spots).
            services::DxManager::stop();

            scr = list_container = lbl_comment = btn_freq = btn_mode = btn_sort = nullptr;
            footer = {};
            for(int i = 0; i < 20; i++) row_pool[i].base_row = nullptr;
        }, LV_EVENT_DELETE, NULL);

        services::DxManager::start();

        ui_timer = lv_timer_create([](lv_timer_t* t){ update_spots_ui(); }, 250, NULL);
        update_spots_ui();
    }

} // namespace ui
#endif  // QRP_HAS(DX)
