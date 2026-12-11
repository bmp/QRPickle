// The APRS radar (v0.4, owner-approved design A, docs/private/specs/2026-12-10-cyd-aprs-radar-design.md): the
// radar at the left, the nearest stations as 34 px rows at the right; a tap on a row, or on the radar near a dot
// (radar_model.h REACH_PX), shows that station's details where the list was. The scope is one object drawn in
// LV_EVENT_DRAW_POST (as the world map), so no per-dot objects. The picked station is kept by callsign and
// looked up again on every refresh (before, a tap read the list by index, which could have re-sorted).
#include "aprs_radar.h"
#include "../layout.h"
#include "../theme.h"
#include "../corner.h"
#include "../privacy.h"
#include "../fonts.h"
#include "../radar_model.h"
#include "../ui.h"
#include "../../services/aprs_manager.h"
#include "../../services/freshness.h"
#include "../../config/config.h"
#include "../../core/geo.h"
#include "../../core/units.h"
#include <cstdio>
#include <cstring>
#include <Arduino.h>
#include "../../core/edition_gen.h"
#if QRP_HAS(APRS)

namespace ui {

    namespace {
        namespace rm = radar;

        constexpr int MAXN = 30;  // AprsManager keeps up to 30 stations
        constexpr int SCOPE = 208, SCOPE_R = 100, DOT_R = 3;  // radius leaves room for a dot at the edge
        constexpr int PANEL_X = 214, PANEL_W = SCREEN_W - PANEL_X - 1, ROW_H = 34;
        constexpr int PANEL_H = SCREEN_H - CORNER_H - 2;  // ends above home's corner box

        struct Row {
            lv_obj_t* btn;
            lv_obj_t* call;
            lv_obj_t* info;
        };

        // The page's state in one struct (UI guide): widgets, then what the timer rebuilds from the station list
        // (under its lock). Reset to Page{} on every open.
        struct Page {
            lv_obj_t* scr = nullptr;
            lv_obj_t* scope = nullptr;
            lv_obj_t* list_box = nullptr;
            lv_obj_t* detail_box = nullptr;
            Row rows[rm::PAGE] = {};
            lv_obj_t* lbl_empty = nullptr;
            lv_obj_t* btn_more = nullptr;
            lv_obj_t* lbl_more = nullptr;
            lv_obj_t* lbl_range = nullptr;
            lv_obj_t* lbl_d_call = nullptr;
            lv_obj_t* lbl_d_text = nullptr;
            lv_timer_t* ui_timer = nullptr;
            char picked[16] = "";  // the picked station's callsign, "" = the list
            int range_idx = 0;
            bool range_by_user = false;
            int page = 0;
            size_t pt_n = 0;
            rm::Point pts[MAXN] = {};
            uint8_t pt_dim[MAXN] = {};
            int8_t pt_num[MAXN] = {};  // 1-5: the dot's list row on the page shown, 0: none
            int pt_picked = -1;  // the picked station's dot, -1 = none or outside the range
            bool drawn_picking = false;  // the scope was last drawn with a station picked
            char pt_call[MAXN][16] = {};
            char row_call[rm::PAGE][16] = {};
            char press_call[16] = "";  // the station under the finger at the press (a re-sort before release can't swap it)
        };
        Page g;

        bool hide(lv_obj_t* o, bool h) {
            if (o) lv_obj_set_hidden(o, h);
            return h;
        }

        // Only when the text changes: the timer runs every 300 ms, and a set label redraws.
        void set_text(lv_obj_t* l, const char* t) {
            if (l && strcmp(lv_label_get_text(l), t) != 0) lv_label_set_text(l, t);
        }

        void pick(const char* call) {
            strlcpy(g.picked, call ? call : "", sizeof(g.picked));
            hide(g.list_box, g.picked[0] != 0);
            hide(g.detail_box, g.picked[0] == 0);
        }

        void dot(lv_layer_t* layer, int x, int y, int r, lv_color_t c, lv_opa_t opa) {
            lv_draw_rect_dsc_t d;
            lv_draw_rect_dsc_init(&d);
            d.bg_color = c;
            d.bg_opa = opa;
            d.radius = LV_RADIUS_CIRCLE;
            const lv_area_t a = {x - r, y - r, x + r, y + r};
            lv_draw_rect(layer, &d, &a);
        }

        void ring(lv_layer_t* layer, int x, int y, int r, lv_color_t c, lv_opa_t opa) {
            lv_draw_rect_dsc_t d;
            lv_draw_rect_dsc_init(&d);
            d.bg_opa = LV_OPA_TRANSP;
            d.border_color = c;
            d.border_width = 1;
            d.border_opa = opa;
            d.radius = LV_RADIUS_CIRCLE;
            const lv_area_t a = {x - r, y - r, x + r, y + r};
            lv_draw_rect(layer, &d, &a);
        }

        // Over the g.scope's panel colour: the inner rings, you, the stations, the numbers, the g.picked one.
        void draw_scope(lv_event_t* e) {
            lv_layer_t* layer = lv_event_get_layer(e);
            lv_area_t a;
            lv_obj_get_coords(g.scope, &a);
            const int cx = a.x1 + SCOPE / 2, cy = a.y1 + SCOPE / 2;
            const lv_color_t border = theme_color(COLOR_BORDER);
            ring(layer, cx, cy, SCOPE_R * 2 / 3, border, LV_OPA_COVER);
            ring(layer, cx, cy, SCOPE_R / 3, border, LV_OPA_COVER);
            const lv_color_t c = theme_color(COLOR_ACCENT_PRIMARY);
            const bool picking = g.picked[0] != 0;  // details shown, even if its dot is beyond the range
            ring(layer, cx, cy, SCOPE_R, border, LV_OPA_COVER);  // the range's edge
            if (g.pt_picked >= 0) {
                lv_draw_line_dsc_t l;
                lv_draw_line_dsc_init(&l);
                l.color = theme_color(COLOR_TEXT_MAIN);
                l.width = 1;
                l.p1.x = cx;
                l.p1.y = cy;
                l.p2.x = cx + g.pts[g.pt_picked].x;
                l.p2.y = cy + g.pts[g.pt_picked].y;
                lv_draw_line(layer, &l);
            }
            static const char* const NUM[rm::PAGE] = {"1", "2", "3", "4", "5"};
            lv_draw_label_dsc_t t;
            lv_draw_label_dsc_init(&t);
            t.font = &font_jetbrains_10;
            for (size_t i = 0; i < g.pt_n; i++) {
                const bool faded = g.pt_dim[i] || (picking && (int)i != g.pt_picked);
                const int x = cx + g.pts[i].x, y = cy + g.pts[i].y;
                dot(layer, x, y, DOT_R, c, faded ? LV_OPA_40 : LV_OPA_COVER);
                if (g.pt_num[i] && !picking) {
                    t.text = NUM[g.pt_num[i] - 1];
                    t.color = c;
                    const lv_area_t ta = {x + 4, y - 12, x + 12, y};
                    lv_draw_label(layer, &t, &ta);
                }
            }
            if (g.pt_picked >= 0) ring(layer, cx + g.pts[g.pt_picked].x, cy + g.pts[g.pt_picked].y, 6, theme_color(COLOR_TEXT_MAIN), LV_OPA_COVER);
            dot(layer, cx, cy, 3, theme_color(COLOR_STATUS_WARN), LV_OPA_COVER);  // you
        }

        void row_text(const services::AprsStation& s, uint32_t now, uint8_t du, char* out, size_t n) {
            char dist[16], age[16];
            if (privacy::HIDE_POSITIONS) snprintf(dist, sizeof(dist), "--");
            else if (units::dist_in(du, s.distance_km) >= 100.0f)  // "1234km": the row fits 16 characters
                snprintf(dist, sizeof(dist), "%.0f%s", units::dist_in(du, s.distance_km), units::dist_unit(du));
            else units::fmt_dist(dist, sizeof(dist), du, s.distance_km);
            rm::short_age(age, sizeof(age), (now - s.last_seen_millis) / 1000);
            if (privacy::HIDE_POSITIONS) snprintf(out, n, "%s %s", dist, age);
            else snprintf(out, n, "%s %s %s", dist, geo::compass16(s.bearing_deg), age);
        }

        void detail_text(const services::AprsStation& s, uint32_t now, uint8_t du) {
            char dist[16], age[16], buf[200];
            services::age_text(age, sizeof(age), (now - s.last_seen_millis) / 1000);
            if (privacy::HIDE_POSITIONS) snprintf(buf, sizeof(buf), "-- --");
            else {
                units::fmt_dist(dist, sizeof(dist), du, s.distance_km);
                snprintf(buf, sizeof(buf), "%s %s %d\xC2\xB0", dist, geo::compass16(s.bearing_deg), s.bearing_deg);
            }
            size_t k = strlen(buf);
            k += snprintf(buf + k, sizeof(buf) - k, "\n%s\n%s", s.type, age);
            if (k < sizeof(buf) && s.course_speed[0]) k += snprintf(buf + k, sizeof(buf) - k, "\n%s", s.course_speed);
            char cmt[sizeof(s.comment)];
            strlcpy(cmt, s.comment, sizeof(cmt));
            rm::printable(cmt);  // tabs and telemetry bytes would draw as empty boxes
            if (k < sizeof(buf)) snprintf(buf + k, sizeof(buf) - k, "\n\n%s", cmt[0] ? cmt : "(no comment)");
            set_text(g.lbl_d_call, s.callsign);
            set_text(g.lbl_d_text, buf);
        }

        void update(lv_timer_t*) {
            if (!g.scr) return;
            uint32_t now = 0;
            const uint8_t du = config::get().unit_dist;
            uint8_t order[MAXN];
            size_t n_order = 0, n_heard = 0;
            bool picked_found = false;
            rm::Point new_pts[MAXN] = {};
            uint8_t new_dim[MAXN] = {};
            int8_t new_num[MAXN] = {};
            size_t new_n = 0;
            int new_picked = -1;
            char buf[48];
            {
                services::AprsManager::Lock lock;  // the APRS task writes the list
                now = millis();  // after the lock: a station stamped while we waited is never "in the future"
                const auto* st = services::AprsManager::get_stations();
                const size_t c = st ? services::AprsManager::get_station_count() : 0;
                const size_t m = c < (size_t)MAXN ? c : (size_t)MAXN;
                float dist[MAXN];
                for (size_t i = 0; i < m; i++) dist[i] = st[i].distance_km;
                n_order = rm::order_by_distance(dist, m, order, MAXN);
                n_heard = n_order;
                if (privacy::HIDE_POSITIONS) g.range_idx = 2;  // screenshots: not the real range either
                else if (!g.range_by_user) g.range_idx = rm::auto_range(dist, m);
                const float range = rm::RANGES_KM[g.range_idx];

                const int pages = (int)((n_order + rm::PAGE - 1) / rm::PAGE);
                if (g.page >= pages) g.page = 0;
                for (int k = 0; k < rm::PAGE; k++) {
                    const size_t oi = (size_t)(g.page * rm::PAGE + k);
                    if (oi < n_order) {
                        const auto& s = st[order[oi]];
                        strlcpy(g.row_call[k], s.callsign, sizeof(g.row_call[k]));
                        snprintf(buf, sizeof(buf), "%d %s", k + 1, s.callsign);
                        set_text(g.rows[k].call, buf);
                        row_text(s, now, du, buf, sizeof(buf));
                        set_text(g.rows[k].info, buf);
                        hide(g.rows[k].btn, false);
                    } else {
                        g.row_call[k][0] = 0;
                        hide(g.rows[k].btn, true);
                    }
                }
                for (size_t oi = 0; oi < n_order; oi++) {
                    const auto& s = st[order[oi]];
                    float d = s.distance_km;
                    int b = s.bearing_deg;
                    if (privacy::HIDE_POSITIONS) rm::fake_position(oi, range, d, b);  // screenshots: made up
                    rm::Point p;
                    if (!rm::to_screen(d, b, range, SCOPE_R, p)) continue;
                    new_pts[new_n] = p;
                    new_dim[new_n] = rm::stale(now, s.last_seen_millis);
                    const int row = (int)oi - g.page * rm::PAGE;
                    new_num[new_n] = (row >= 0 && row < rm::PAGE) ? (int8_t)(row + 1) : 0;
                    strlcpy(g.pt_call[new_n], s.callsign, sizeof(g.pt_call[0]));
                    if (g.picked[0] && !strcmp(g.picked, s.callsign)) new_picked = (int)new_n;
                    new_n++;
                }
                if (g.picked[0]) {
                    for (size_t oi = 0; oi < n_order; oi++) {
                        if (!strcmp(g.picked, st[order[oi]].callsign)) {
                            detail_text(st[order[oi]], now, du);
                            picked_found = true;
                            break;
                        }
                    }
                }
                services::AprsManager::clear_dirty();
            }
            if (g.picked[0] && !picked_found) pick(nullptr);  // dropped from the list: back to it, never another one
            if (!g.picked[0]) new_picked = -1;

            hide(g.lbl_empty, n_heard != 0);
            snprintf(buf, sizeof(buf), n_heard > (size_t)rm::PAGE ? "%u " LV_SYMBOL_DOWN : "%u", (unsigned)n_heard);
            set_text(g.lbl_more, buf);
            snprintf(buf, sizeof(buf), "%.0f%s", units::dist_in(du, rm::RANGES_KM[g.range_idx]), units::dist_unit(du));  // "100km": 33 px
            set_text(g.lbl_range, buf);

            const bool picking = g.picked[0] != 0;
            const bool same = picking == g.drawn_picking && new_n == g.pt_n && new_picked == g.pt_picked && !memcmp(new_pts, g.pts, new_n * sizeof(g.pts[0])) &&
                              !memcmp(new_dim, g.pt_dim, new_n) && !memcmp(new_num, g.pt_num, new_n);
            if (!same) {
                memcpy(g.pts, new_pts, new_n * sizeof(g.pts[0]));
                memcpy(g.pt_dim, new_dim, new_n);
                memcpy(g.pt_num, new_num, new_n);
                g.pt_n = new_n;
                g.pt_picked = new_picked;
                g.drawn_picking = picking;
                lv_obj_invalidate(g.scope);
            }
        }

        // The press decides which station: the list may re-sort (300 ms timer) before the finger lifts.
        void scope_pressed(lv_event_t*) {
            lv_point_t p;
            lv_indev_get_point(lv_indev_active(), &p);
            lv_area_t a;
            lv_obj_get_coords(g.scope, &a);
            const int i = rm::nearest(g.pts, g.pt_n, p.x - (a.x1 + SCOPE / 2), p.y - (a.y1 + SCOPE / 2), rm::REACH_PX);
            strlcpy(g.press_call, i >= 0 ? g.pt_call[i] : "", sizeof(g.press_call));
        }

        void scope_clicked(lv_event_t*) {
            if (g.press_call[0]) pick(g.press_call);
            else if (g.picked[0]) pick(nullptr);  // a tap anywhere else goes back
            else return;
            update(nullptr);
        }

        lv_obj_t* button(lv_obj_t* parent, int x, int y, int w, int h) {
            lv_obj_t* b = lv_button_create(parent);
            lv_obj_set_pos(b, x, y);
            lv_obj_set_size(b, w, h);
            lv_obj_set_style_bg_color(b, theme_color(COLOR_BG_PANEL), 0);
            lv_obj_set_style_border_color(b, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(b, 1, 0);
            lv_obj_set_style_radius(b, 3, 0);
            lv_obj_set_style_shadow_width(b, 0, 0);
            lv_obj_set_style_pad_all(b, 2, 0);
            return b;
        }

        lv_obj_t* label(lv_obj_t* parent, const lv_font_t* f, ThemeToken color, const char* text) {
            lv_obj_t* l = lv_label_create(parent);
            lv_obj_set_style_text_font(l, f, 0);
            lv_obj_set_style_text_color(l, theme_color(color), 0);
            lv_label_set_text(l, text);
            return l;
        }

        lv_obj_t* box(lv_obj_t* parent) {
            lv_obj_t* o = lv_obj_create(parent);
            lv_obj_set_pos(o, 0, 0);
            lv_obj_set_size(o, PANEL_W, PANEL_H);
            lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(o, 0, 0);
            lv_obj_set_style_pad_all(o, 0, 0);
            lv_obj_set_scrollable(o, false);
            return o;
        }

        void row_pressed(lv_event_t* e) {
            const int k = (int)(intptr_t)lv_event_get_user_data(e);
            strlcpy(g.press_call, g.row_call[k], sizeof(g.press_call));
        }

        void row_clicked(lv_event_t*) {
            if (!g.press_call[0]) return;
            pick(g.press_call);
            update(nullptr);
        }

        void more_clicked(lv_event_t*) {
            g.page++;  // update() wraps to the first g.page after the last
            update(nullptr);
        }

        void range_clicked(lv_event_t* e) {
            g.range_idx = rm::step_range(g.range_idx, (int)(intptr_t)lv_event_get_user_data(e));
            g.range_by_user = true;
            update(nullptr);
        }

        void back_clicked(lv_event_t*) {
            if (!g.picked[0]) return;  // the list already
            pick(nullptr);
            update(nullptr);
        }

        void aprs_clicked(lv_event_t*) { ui_navigate_local(PAGE_APRS); }  // back to the APRS screens

        void screen_deleted(lv_event_t*) {
            if (g.ui_timer) {
                lv_timer_delete(g.ui_timer);
                g.ui_timer = nullptr;
            }
            g.scr = g.scope = g.list_box = g.detail_box = g.lbl_empty = g.btn_more = g.lbl_more = g.lbl_range = nullptr;
            g.lbl_d_call = g.lbl_d_text = nullptr;
            for (auto& r : g.rows) r = Row{nullptr, nullptr, nullptr};
        }
    }  // namespace

    void draw_aprs_radar_page(lv_obj_t* parent) {
        g = Page{};

        g.scr = lv_obj_create(parent);
        lv_obj_set_size(g.scr, SCREEN_W, SCREEN_H);
        lv_obj_set_style_bg_color(g.scr, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(g.scr, 0, 0);
        lv_obj_set_style_pad_all(g.scr, 0, 0);
        lv_obj_set_scrollable(g.scr, false);

        g.scope = lv_obj_create(g.scr);
        lv_obj_set_size(g.scope, SCOPE, SCOPE);
        lv_obj_set_pos(g.scope, 3, (SCREEN_H - SCOPE) / 2);
        lv_obj_set_style_bg_color(g.scope, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_color(g.scope, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(g.scope, 1, 0);
        lv_obj_set_style_radius(g.scope, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_all(g.scope, 0, 0);
        lv_obj_set_scrollable(g.scope, false);
        lv_obj_add_event_cb(g.scope, draw_scope, LV_EVENT_DRAW_POST, nullptr);
        lv_obj_add_event_cb(g.scope, scope_pressed, LV_EVENT_PRESSED, nullptr);
        lv_obj_add_event_cb(g.scope, scope_clicked, LV_EVENT_CLICKED, nullptr);
        // Taps up to 16 px outside the scope still count, so a dot at its edge has most of the 24 px reach
        // (REACH_PX). The panel, created later, wins where they overlap; home's box (x >= 256) is far away.
        lv_obj_set_ext_click_area(g.scope, 16);
        const char* const NESW[4] = {"N", "E", "S", "W"};
        const lv_align_t AL[4] = {LV_ALIGN_TOP_MID, LV_ALIGN_RIGHT_MID, LV_ALIGN_BOTTOM_MID, LV_ALIGN_LEFT_MID};
        const int DX[4] = {0, -2, 0, 2}, DY[4] = {1, 0, -1, 0};
        for (int i = 0; i < 4; i++) {
            lv_obj_t* l = label(g.scope, &font_jetbrains_10, COLOR_TEXT_MUTED, NESW[i]);
            lv_obj_align(l, AL[i], DX[i], DY[i]);
        }

        lv_obj_t* panel = lv_obj_create(g.scr);
        lv_obj_set_pos(panel, PANEL_X, 0);
        lv_obj_set_size(panel, PANEL_W, PANEL_H);
        lv_obj_set_style_bg_opa(panel, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(panel, 0, 0);
        lv_obj_set_style_pad_all(panel, 0, 0);
        lv_obj_set_scrollable(panel, false);

        // The list (owner 2026-12-10, layout 2): one top row "-" [range / N heard, tap: next 5] "+", then 5 plain
        // rows (a divider, no boxes), 34 px each; nothing near home's corner.
        g.list_box = box(panel);
        constexpr int SIDE = 34, MID = PANEL_W - 2 * SIDE - 2;
        lv_obj_t* minus = button(g.list_box, 0, 0, SIDE, ROW_H);
        lv_obj_center(label(minus, &font_jetbrains_14, COLOR_TEXT_MAIN, "-"));
        lv_obj_t* plus = button(g.list_box, PANEL_W - SIDE, 0, SIDE, ROW_H);
        lv_obj_center(label(plus, &font_jetbrains_14, COLOR_TEXT_MAIN, "+"));
        lv_obj_add_event_cb(minus, range_clicked, LV_EVENT_CLICKED, (void*)(intptr_t)-1);
        lv_obj_add_event_cb(plus, range_clicked, LV_EVENT_CLICKED, (void*)(intptr_t)1);
        g.btn_more = button(g.list_box, SIDE + 1, 0, MID, ROW_H);
        lv_obj_set_style_pad_all(g.btn_more, 1, 0);
        g.lbl_range = label(g.btn_more, &font_jetbrains_10, COLOR_TEXT_MAIN, "");
        lv_obj_align(g.lbl_range, LV_ALIGN_TOP_MID, 0, 1);
        g.lbl_more = label(g.btn_more, &font_jetbrains_10, COLOR_TEXT_MUTED, "");
        lv_obj_align(g.lbl_more, LV_ALIGN_BOTTOM_MID, 0, -1);
        lv_obj_add_event_cb(g.btn_more, more_clicked, LV_EVENT_CLICKED, nullptr);

        const int y_rows = ROW_H + 1;
        for (int k = 0; k < rm::PAGE; k++) {
            lv_obj_t* b = lv_button_create(g.list_box);
            lv_obj_set_pos(b, 0, y_rows + k * ROW_H);
            lv_obj_set_size(b, PANEL_W, ROW_H);
            lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
            lv_obj_set_style_bg_color(b, theme_color(COLOR_ACCENT_PRIMARY), LV_STATE_PRESSED);
            lv_obj_set_style_bg_opa(b, LV_OPA_30, LV_STATE_PRESSED);
            lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
            lv_obj_set_style_border_color(b, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(b, 1, 0);
            lv_obj_set_style_radius(b, 0, 0);
            lv_obj_set_style_shadow_width(b, 0, 0);
            lv_obj_set_style_pad_all(b, 2, 0);
            g.rows[k].btn = b;
            g.rows[k].call = label(b, &font_jetbrains_10, COLOR_TEXT_MAIN, "");
            lv_obj_align(g.rows[k].call, LV_ALIGN_TOP_LEFT, 0, 0);
            g.rows[k].info = label(b, &font_jetbrains_10, COLOR_TEXT_MUTED, "");
            lv_obj_align(g.rows[k].info, LV_ALIGN_BOTTOM_LEFT, 0, 0);
            lv_obj_add_event_cb(b, row_pressed, LV_EVENT_PRESSED, (void*)(intptr_t)k);
            lv_obj_add_event_cb(b, row_clicked, LV_EVENT_CLICKED, nullptr);
            hide(b, true);
        }
        g.lbl_empty = label(g.list_box, &font_jetbrains_10, COLOR_TEXT_MUTED, "No stations yet");
        lv_obj_set_pos(g.lbl_empty, 2, y_rows + 10);

        // The details, in the list's place: "< list", the call, then distance, type, age, course, comment.
        g.detail_box = box(panel);
        lv_obj_set_clickable(g.detail_box, true);  // a tap on it goes back too
        lv_obj_add_event_cb(g.detail_box, back_clicked, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* back = button(g.detail_box, 0, 0, PANEL_W, ROW_H);
        lv_obj_center(label(back, &font_jetbrains_10, COLOR_TEXT_MAIN, LV_SYMBOL_LEFT " list"));
        lv_obj_add_event_cb(back, back_clicked, LV_EVENT_CLICKED, nullptr);
        g.lbl_d_call = label(g.detail_box, &font_atkinson_14, COLOR_ACCENT_PRIMARY, "");
        lv_obj_set_pos(g.lbl_d_call, 2, ROW_H + 4);
        g.lbl_d_text = label(g.detail_box, &font_jetbrains_10, COLOR_TEXT_MAIN, "");
        lv_obj_set_pos(g.lbl_d_text, 2, ROW_H + 24);
        lv_obj_set_size(g.lbl_d_text, PANEL_W - 4, SCREEN_H - ROW_H - 2 - (ROW_H + 24));  // ends above "< APRS"
        lv_label_set_long_mode(g.lbl_d_text, LV_LABEL_LONG_DOT);
        hide(g.detail_box, true);

        // Home: the shell's home button in its corner box, below the panel (UI guide).
        // "< APRS" left of home's corner box, back to the APRS screens (owner 2026-12-10). The menu button is the
        // shell's own (ui.cpp shows it over this page).
        lv_obj_t* aprs = button(g.scr, PANEL_X, SCREEN_H - ROW_H, CORNER_X - 4 - PANEL_X, ROW_H);
        lv_obj_set_style_pad_hor(aprs, 0, 0);  // the label is ~36 px: the full width inside the border
        lv_obj_center(label(aprs, &font_jetbrains_10, COLOR_TEXT_MAIN, LV_SYMBOL_LEFT " APRS"));
        lv_obj_add_event_cb(aprs, aprs_clicked, LV_EVENT_CLICKED, nullptr);

        lv_obj_add_event_cb(g.scr, screen_deleted, LV_EVENT_DELETE, nullptr);
        lv_obj_add_event_cb(g.scr, back_clicked, LV_EVENT_CLICKED, nullptr);  // a tap anywhere else goes back

        update(nullptr);
        g.ui_timer = lv_timer_create(update, 300, nullptr);
    }
}  // namespace ui
#endif  // QRP_HAS(APRS)
