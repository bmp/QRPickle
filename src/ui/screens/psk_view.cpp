#include "psk_view.h"
#include "../layout.h"
#include "../theme.h"
#include "../fonts.h"
#include "../corner.h"
#include "../privacy.h"
#include "../fresh_text.h"
#include "../sort_order.h"
#include "../../services/psk_manager.h"
#include "../../config/config.h"
#include "../../core/units.h"
#include <Arduino.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace ui {

    // Rows like the DX list (spots.cpp): one monospaced label per row, columns at fixed characters, the SORT
    // button over the distance column. Mockup: "HEARD YOU (60 min): 23 reports, 14 countries", columns
    // CALL BAND MODE SNR [SORT] AGE, footer "pskreporter.info, ...".
    static constexpr int SUMMARY_H = 18, HEAD_H = 24, FOOT_H = 24, ROW_H = 21, ROWS = 20;
    static constexpr int COL_DIST = 26, COL_DIST_W = 10;  // characters (the row format below)

    static lv_obj_t* lbl_summary = nullptr;
    static lv_obj_t* list_box = nullptr;
    static lv_obj_t* lbl_empty = nullptr;
    static lv_obj_t* lbl_footer = nullptr;
    static lv_obj_t* btn_sort = nullptr;
    static lv_obj_t* row_lbl[ROWS] = {};
    static lv_timer_t* timer = nullptr;
    static SortOrder sort_order = SortOrder::Newest;  // kept while the CYD runs
    static bool redraw = true;
    static uint32_t last_draw_ms = 0;

    const char* psk_state_text(char* empty_buf, size_t len, size_t n) {
        const config::Config& cfg = config::get();
        const uint32_t wait_min = (services::PskManager::next_fetch_s() + 59) / 60;
        const char* empty = nullptr;
        if (!cfg.psk_enabled) empty = "PSKReporter is off (web console, Advanced)";
        else if (!cfg.callsign[0]) empty = "Set your callsign first (web console)";
        else if (n == 0) {
            if (services::PskManager::is_fetching()) empty = "Asking PSKReporter...";
            else if (services::PskManager::refused()) {
                snprintf(empty_buf, len, "PSKReporter is busy (too many requests); next try in %u min", (unsigned)wait_min);
                empty = empty_buf;
            } else if (!services::PskManager::has_result() && services::PskManager::last_failed() &&
                       services::fresh::age_s(services::fresh::PSK) == UINT32_MAX) {
                snprintf(empty_buf, len, "Couldn't reach PSKReporter; next try in %u min", (unsigned)wait_min);
                empty = empty_buf;
            } else if (!services::PskManager::has_result()) {  // nothing yet, or the list was freed: when
                snprintf(empty_buf, len, "Next update from PSKReporter in %u min", (unsigned)wait_min);
                empty = empty_buf;
            } else {
                snprintf(empty_buf, len, "Nobody reported hearing %s in the last %u min", cfg.callsign,
                         (unsigned)cfg.psk_window);
                empty = empty_buf;
            }
        }
        return empty;
    }

    static void age_text(char* out, size_t n, uint32_t t) {
        const time_t now = time(nullptr);
        if (now < 1700000000 || !t) {
            snprintf(out, n, "--");
            return;
        }
        const long m = (long)(now - (time_t)t) / 60;
        if (m < 1) snprintf(out, n, "now");
        else if (m < 100) snprintf(out, n, "%ldm", m);
        else snprintf(out, n, "%ldh", m / 60);
    }

    static void draw_rows() {
        const auto& cfg = config::get();
        // The copy on the heap: this runs on the loop task, whose stack had 1.3 KB left (mem.stack_free.loop).
        constexpr size_t MAX = services::PskManager::MAX_ROWS;
        services::PskRow* rows = static_cast<services::PskRow*>(malloc(MAX * sizeof(services::PskRow)));
        if (!rows) {  // no memory now: the next tick tries again
            redraw = true;
            return;
        }
        size_t n = services::PskManager::copy_rows(rows, MAX);
        unsigned reports = services::PskManager::report_count(), countries = services::PskManager::country_count();
        if (privacy::SCREENSHOT_BUILD && n == 0) {  // screenshots: made-up stations when nobody heard the board
            const services::PskRow demo[] = {
                {"K1ABC", "20m", "FT8", -12, true, 12850, 0},
                {"G4XYZ", "20m", "FT8", -18, true, 7480, 0},
                {"JA1ZZZ", "15m", "FT8", -7, true, 6620, 0},
                {"VK2ABC", "15m", "FT4", -15, true, 9870, 0},
                {"ZS6XYZ", "40m", "FT8", -21, true, 7350, 0},
                {"PY2ABC", "20m", "WSPR", -24, true, 14400, 0},
            };
            const uint32_t now = (uint32_t)time(nullptr);
            n = sizeof(demo) / sizeof(demo[0]);
            for (size_t i = 0; i < n; i++) {
                rows[i] = demo[i];
                rows[i].t = now - 120 - (uint32_t)i * 300;
            }
            reports = countries = (unsigned)n;
        }

        char buf[96];
        snprintf(buf, sizeof(buf), "HEARD YOU (%u min): %u%s reports, %u countries", (unsigned)cfg.psk_window, reports,
                 services::PskManager::count_capped() ? "+" : "", countries);
        lv_label_set_text(lbl_summary, buf);

        // Why the list is empty, if it is.
        char empty_buf[96];
        const char* empty = psk_state_text(empty_buf, sizeof(empty_buf), n);
        lv_obj_set_hidden(lbl_empty, empty == nullptr);
        if (empty) lv_label_set_text(lbl_empty, empty);

        const services::PskRow* order[MAX];
        for (size_t i = 0; i < n; i++) order[i] = &rows[i];  // newest first
        if (sort_order == SortOrder::Closest)
            order_closest_first(order, n, [](const services::PskRow* r) { return r->dist_km; });

        for (int i = 0; i < ROWS; i++) {
            lv_obj_t* row = lv_obj_get_parent(row_lbl[i]);
            if ((size_t)i >= n) {
                lv_obj_set_hidden(row, true);
                continue;
            }
            const services::PskRow& r = *order[i];
            char snr[6] = "", dist[12] = "--", age[8];
            if (r.has_snr) snprintf(snr, sizeof(snr), "%+d", r.snr);
            if (r.dist_km >= 0 && !privacy::SCREENSHOT_BUILD)  // screenshots hide where the station is
                snprintf(dist, sizeof(dist), "%ld %s", lroundf(units::dist_in(cfg.unit_dist, (float)r.dist_km)),
                         units::dist_unit(cfg.unit_dist));
            age_text(age, sizeof(age), r.t);
            // CALL(11) BAND(5) MODE(5) SNR(4) | DIST(10) | AGE
            snprintf(buf, sizeof(buf), "%-10.10s %-4.4s %-4.4s %3.3s  %-9.9s %s", r.call, r.band[0] ? r.band : "--",
                     r.mode, snr, dist, age);
            lv_label_set_text(row_lbl[i], buf);
            lv_obj_set_hidden(row, false);
        }

        char a[40];
        const bool stale = fresh_text(a, sizeof(a), services::fresh::PSK);
        snprintf(buf, sizeof(buf), "pskreporter.info, %s", a);
        lv_label_set_text(lbl_footer, buf);
        lv_obj_set_style_text_color(lbl_footer, theme_color(stale ? COLOR_STATUS_WARN : COLOR_TEXT_MUTED), 0);
        free(rows);
    }

    static void tick(lv_timer_t*) {
        if (!list_box) return;
        services::PskManager::fetch_if_due();  // at most every 5 min (the manager keeps the spacing)
        const uint32_t now = millis();
        if (redraw || services::PskManager::is_dirty() || now - last_draw_ms > 30000) {  // ages move on
            redraw = false;
            services::PskManager::clear_dirty();
            last_draw_ms = now;
            draw_rows();
        }
    }

    static lv_obj_t* bar(lv_obj_t* parent, int h, int y, bool bottom_border) {
        lv_obj_t* b = lv_obj_create(parent);
        lv_obj_set_size(b, SCREEN_W, h);
        lv_obj_set_pos(b, 0, y);
        lv_obj_set_style_bg_color(b, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_side(b, bottom_border ? LV_BORDER_SIDE_BOTTOM : LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_color(b, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_radius(b, 0, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_set_scrollable(b, false);
        return b;
    }

    static lv_obj_t* small_label(lv_obj_t* parent, const char* text, lv_color_t color) {
        lv_obj_t* l = lv_label_create(parent);
        lv_label_set_text(l, text);
        lv_obj_set_style_text_font(l, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(l, color, 0);
        return l;
    }

    void draw_psk_page(lv_obj_t* parent) {
        const int cw = lv_font_get_glyph_width(&font_jetbrains_10, '0', '0');  // monospaced: one column

        lv_obj_t* top = bar(parent, SUMMARY_H, 0, true);
        lbl_summary = small_label(top, "HEARD YOU", theme_color(COLOR_TEXT_MAIN));
        lv_obj_align(lbl_summary, LV_ALIGN_LEFT_MID, 6, 0);

        lv_obj_t* head = bar(parent, HEAD_H, SUMMARY_H, true);
        lv_obj_t* cols = small_label(head, "CALL       BAND MODE SNR", theme_color(COLOR_TEXT_MUTED));
        lv_obj_align(cols, LV_ALIGN_LEFT_MID, 6, 0);
        lv_obj_t* age = small_label(head, "AGE", theme_color(COLOR_TEXT_MUTED));
        lv_obj_align(age, LV_ALIGN_LEFT_MID, 6 + cw * (COL_DIST + COL_DIST_W), 0);
        btn_sort = lv_button_create(head);
        lv_obj_set_size(btn_sort, cw * (COL_DIST_W - 1), 20);
        lv_obj_align(btn_sort, LV_ALIGN_LEFT_MID, 6 + cw * COL_DIST - 2, 0);
        lv_obj_set_style_bg_color(btn_sort, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_color(btn_sort, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(btn_sort, 1, 0);
        lv_obj_set_style_radius(btn_sort, 3, 0);
        lv_obj_set_style_pad_all(btn_sort, 0, 0);
        lv_obj_t* lbl_sort = small_label(btn_sort, sort_label(sort_order), theme_color(COLOR_TEXT_MAIN));
        lv_obj_center(lbl_sort);
        lv_obj_add_event_cb(
            btn_sort,
            [](lv_event_t*) {
                sort_order = next_sort(sort_order);
                lv_label_set_text(lv_obj_get_child(btn_sort, 0), sort_label(sort_order));
                redraw = true;
            },
            LV_EVENT_CLICKED, nullptr);

        const int list_y = SUMMARY_H + HEAD_H;
        list_box = lv_obj_create(parent);
        lv_obj_set_size(list_box, SCREEN_W, CONTENT_H - list_y - FOOT_H);
        lv_obj_set_pos(list_box, 0, list_y);
        lv_obj_set_style_bg_opa(list_box, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(list_box, 0, 0);
        lv_obj_set_style_pad_all(list_box, 0, 0);
        lv_obj_set_flex_flow(list_box, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(list_box, 1, 0);
        lv_obj_set_scrollable(list_box, true);
        for (int i = 0; i < ROWS; i++) {
            lv_obj_t* row = lv_obj_create(list_box);
            lv_obj_set_size(row, SCREEN_W, ROW_H);
            lv_obj_set_style_bg_color(row, theme_color(i % 2 == 0 ? COLOR_BG_PANEL : COLOR_BG_APP), 0);
            lv_obj_set_style_border_width(row, 0, 0);
            lv_obj_set_style_radius(row, 0, 0);
            lv_obj_set_style_pad_all(row, 0, 0);
            lv_obj_set_scrollable(row, false);
            lv_obj_set_hidden(row, true);
            row_lbl[i] = small_label(row, "", theme_color(COLOR_TEXT_MAIN));
            lv_obj_set_width(row_lbl[i], SCREEN_W - 6);
            lv_label_set_long_mode(row_lbl[i], LV_LABEL_LONG_CLIP);
            lv_obj_align(row_lbl[i], LV_ALIGN_LEFT_MID, 6, 0);
        }
        lbl_empty = lv_label_create(parent);
        lv_obj_set_style_text_font(lbl_empty, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_empty, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_set_width(lbl_empty, SCREEN_W - 24);
        lv_label_set_long_mode(lbl_empty, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(lbl_empty, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(lbl_empty, LV_ALIGN_TOP_MID, 0, list_y + 40);

        lv_obj_t* foot = bar(parent, FOOT_H, CONTENT_H - FOOT_H, false);
        lbl_footer = small_label(foot, "pskreporter.info", theme_color(COLOR_TEXT_MUTED));
        lv_obj_set_size(lbl_footer, CONTENT_RIGHT - 8, 12);  // one line, before the corner (corner.h)
        lv_label_set_long_mode(lbl_footer, LV_LABEL_LONG_DOT);
        lv_obj_align(lbl_footer, LV_ALIGN_LEFT_MID, 8, 0);

        lv_obj_add_event_cb(
            list_box,
            [](lv_event_t*) {
                if (timer) {
                    lv_timer_delete(timer);
                    timer = nullptr;
                }
                list_box = lbl_summary = lbl_empty = lbl_footer = btn_sort = nullptr;
                for (auto& l : row_lbl) l = nullptr;
            },
            LV_EVENT_DELETE, nullptr);

        redraw = true;
        timer = lv_timer_create(tick, 1000, nullptr);
        tick(nullptr);
    }

}  // namespace ui
