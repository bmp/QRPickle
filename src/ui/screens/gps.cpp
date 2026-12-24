#include "gps.h"
#include "../../config/config.h"
#include "../../core/geo.h"
#include "../../core/local_time.h"
#include "../../core/units.h"
#include "../../hw/gps.h"
#include "../../services/gps_trace.h"
#include "../../services/location_source.h"
#include "../../services/net_lock.h"
#include "../band_badge.h"
#include "../fonts.h"
#include "../layout.h"
#include "../page_parts.h"
#include "../radar_model.h"
#include "../sidebar.h"
#include "../status_bar.h"
#include "../theme.h"
#include <new>
#include <stdio.h>
#include <string.h>
#include <time.h>

// Laid out like Weather (docs/UI_GUIDE.md "GPS screen"): STATUS in value boxes; SATELLITES as a header and
// striped 20 px rows in JetBrains 14 (at most ~36 characters); the footer: state left, age right. TRACES lists the
// trips on the SD card (gps_trips.h) and draws the one tapped, in the box's DRAW_POST as the APRS radar does.
namespace ui {
    namespace {
        enum Tab : uint8_t { STATUS,
                             SATELLITES,
                             TRACES,
                             TAB_COUNT };
        constexpr int TAB_H = parts::TAB_H, FOOT_H = parts::FOOTER_H;
        constexpr int BODY_Y = TAB_H, BODY_H = CONTENT_H - TAB_H - FOOT_H;
        constexpr int ROWS = 7, ROW_H = parts::ROW_H, ROW_Y = 18, LINE = 56;
        enum Box : uint8_t { RECEIVER,
                             SATS,
                             POSITION,
                             GRID,
                             FROM,
                             SPEED,
                             COURSE,
                             ALTITUDE,
                             BOXES };
        static Tab active_tab = STATUS;
        namespace trips = services::gps_trips;
        constexpr int TRIP_ROW_H = 36, TRIP_ROW_STEP = 40, TRIP_ROW_Y = 8;
        constexpr int TRIP_SLOTS = 5;  // row objects, reused as the list scrolls (~770 B of LVGL's pool each)
        constexpr int PLOT_X = 2, PLOT_Y = 3, PLOT_W = 196, PLOT_H = 192;  // the trip's box, in the page root
        constexpr int ROUTE_X = 14, ROUTE_Y = 7, ROUTE_W = 172, ROUTE_H = 158;  // the route's area in the box
        constexpr int BAR_MAX_PX = 90;
        constexpr uint32_t TRACE_RETRY_MS = 5000;  // the card busy (a download) or memory short
        struct TripPoints {  // heap, while a trip is shown
            trips::Row row[trips::TRIP_DRAW_MAX];
            radar::Point xy[trips::TRIP_DRAW_MAX];  // in the box
        };

        struct Screen {
            lv_obj_t* root = nullptr;
            lv_obj_t* tabs[TAB_COUNT] = {};
            lv_obj_t* tab_text[TAB_COUNT] = {};
            lv_obj_t* cards = nullptr;  // STATUS
            lv_obj_t* box[BOXES] = {};
            lv_obj_t* list = nullptr;  // SATELLITES, TRACES
            lv_obj_t* hdr = nullptr;
            lv_obj_t* row[ROWS] = {};
            lv_obj_t* trip_list = nullptr;  // TRACES: one row per trip, newest first, scrolls
            lv_obj_t* trip_spacer = nullptr;  // as tall as every row: the list scrolls over it
            lv_obj_t* slot[TRIP_SLOTS] = {};
            lv_obj_t* slot_text[TRIP_SLOTS][2] = {};
            int slot_trip[TRIP_SLOTS] = {};  // index into trip[] shown by each slot
            int first_shown = -1;
            lv_obj_t* view = nullptr;  // a trip, over the whole page
            lv_obj_t* plot = nullptr;
            lv_obj_t* stat[4] = {};
            parts::Footer footer{};
            lv_timer_t* timer = nullptr;
            trips::Trip* trip = nullptr;  // heap, TRIPS_MAX, oldest first
            size_t trip_n = 0;
            TripPoints* pts = nullptr;
            size_t pt_n = 0;
            int picked = -1;
            int bar_px = 0;
            char bar_text[16] = "";
            uint32_t retry_at = 0;  // lv_tick when to read the card again; 0: no retry
            int retry_trip = -1;  // the trip to open then (a busy card when it was tapped); -1: the list
            char list_msg[LINE] = "";  // the list's footer, back after a trip opened
            bool list_warn = false;
            char trace_msg[LINE] = "";
            bool trace_warn = false;
        };
        static Screen s;

        static void set_text(lv_obj_t* l, const char* t) {
            if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t);
        }

        static void fill_status(const hw::gps::Status& gps, const services::location_source::Location& loc) {
            const auto& c = config::get();
            char v[LINE];
            set_text(s.box[RECEIVER], gps.fix               ? "Fix"
                                      : gps.position_usable ? "Fix, HDOP high"  // not used for the beacon or traces
                                                            : hw::gps::state_name(gps.state));
            if (gps.hdop10 >= 0) snprintf(v, sizeof(v), "%u used, HDOP %.1f", gps.sats, gps.hdop10 / 10.0);
            else snprintf(v, sizeof(v), "%u used", gps.sats);
            set_text(s.box[SATS], v);
            if (gps.have_position)
                snprintf(v, sizeof(v), "%.5f, %.5f%s", gps.lat_e6 / 1000000.0, gps.lon_e6 / 1000000.0,
                         gps.position_usable ? "" : " (last)");
            else
                snprintf(v, sizeof(v), "None since the CYD started");
            set_text(s.box[POSITION], v);
            set_text(s.box[GRID], loc.grid);
            set_text(s.box[FROM], services::location_source::kind_name(loc.kind));
            strcpy(v, "--");
            if (gps.position_usable && gps.speed_kn10 >= 0)
                units::fmt_wind(v, sizeof(v), c.unit_wind, gps.speed_kn10 * 0.0514444f, 1);
            set_text(s.box[SPEED], v);
            strcpy(v, "--");
            if (gps.position_usable && gps.course10 >= 0) snprintf(v, sizeof(v), "%d deg", (int)((gps.course10 + 5) / 10));
            set_text(s.box[COURSE], v);
            strcpy(v, "--");
            if (gps.have_alt) snprintf(v, sizeof(v), "%ld m", (long)((gps.alt_dm + (gps.alt_dm < 0 ? -5 : 5)) / 10));
            set_text(s.box[ALTITUDE], v);  // m, like the Location setting
        }

        static int fill_satellites(char rows[ROWS][LINE], const hw::gps::Status& status) {
            static hw::gps::Sky gps;  // static: the LVGL timer runs on the main loop's stack
            hw::gps::sky(gps);
            if (!status.have_gsv || !gps.records) {
                snprintf(rows[0], LINE, "No satellites heard yet.");
                return 1;
            }
            uint8_t order[hw::nmea::MAX_SATELLITES_IN_VIEW];  // strongest first; the shared list isn't sorted
            const uint8_t n = gps.records;
            for (uint8_t i = 0; i < n; i++) order[i] = i;
            for (uint8_t i = 1; i < n; i++)
                for (uint8_t j = i; j > 0; j--) {
                    const auto& a = gps.satellite[order[j]];
                    const auto& b = gps.satellite[order[j - 1]];
                    if ((a.has_snr ? a.snr : -1) <= (b.has_snr ? b.snr : -1)) break;
                    const uint8_t t = order[j];
                    order[j] = order[j - 1];
                    order[j - 1] = t;
                }
            const int shown = n < ROWS ? n : ROWS;
            for (int i = 0; i < shown; i++) {
                const auto& sat = gps.satellite[order[i]];
                char el[6] = "--", snr[6] = "--";
                if (sat.elevation >= 0) snprintf(el, sizeof(el), "%d", (int)sat.elevation);
                if (sat.has_snr) snprintf(snr, sizeof(snr), "%u", sat.snr);
                snprintf(rows[i], LINE, "%4u  %4s deg  %4u deg  %4s", sat.id, el, sat.azimuth, snr);
            }
            return shown;
        }

        // "09:12" (local), "Today 09:12", "Yesterday 17:40", "13 Dec 06:10".
        static void fmt_hm(char* out, size_t n, uint32_t utc, bool tight = false) {
            struct tm t;
            if (!units::utc_to_local(utc, local_time::offset_min(), &t)) {
                snprintf(out, n, "--");
                return;
            }
            units::fmt_clock(out, n, config::get().clock_12h, t.tm_hour, t.tm_min, 0, false);
            char* sp = tight ? strchr(out, ' ') : nullptr;  // "12:30PM MK82tw" fits the trip view's column
            if (sp) memmove(sp, sp + 1, strlen(sp));
        }
        static void fmt_start(char* out, size_t n, uint32_t utc) {
            static const char* const MON[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
            char hm[12];
            fmt_hm(hm, sizeof(hm), utc);
            struct tm t, now;
            const int16_t off = local_time::offset_min();
            if (!units::utc_to_local(utc, off, &t)) {
                snprintf(out, n, "--");
                return;
            }
            const uint32_t now_utc = (uint32_t)time(nullptr);
            const bool have_now = units::utc_to_local(now_utc, off, &now);
            struct tm yest;
            const bool have_yest = have_now && units::utc_to_local(now_utc - 86400, off, &yest);
            if (have_now && t.tm_year == now.tm_year && t.tm_yday == now.tm_yday) snprintf(out, n, "Today %s", hm);
            else if (have_yest && t.tm_year == yest.tm_year && t.tm_yday == yest.tm_yday) snprintf(out, n, "Yesterday %s", hm);
            else snprintf(out, n, "%d %s %s", t.tm_mday, MON[t.tm_mon % 12], hm);
        }
        static void fmt_len(char* out, size_t n, uint32_t sec) {
            if (sec >= 3600) snprintf(out, n, "%u h %02u", (unsigned)(sec / 3600), (unsigned)(sec % 3600 / 60));
            else snprintf(out, n, "%u min", (unsigned)(sec < 60 ? 1 : (sec + 30) / 60));
        }

        static void open_trip(size_t i);

        // Places the slots over the rows in view and fills them (newest trip first).
        static void place_rows() {
            const int first = lv_obj_get_scroll_y(s.trip_list) < TRIP_ROW_Y ? 0 : (lv_obj_get_scroll_y(s.trip_list) - TRIP_ROW_Y) / TRIP_ROW_STEP;
            if (first == s.first_shown) return;
            s.first_shown = first;
            const auto& c = config::get();
            for (int k = 0; k < TRIP_SLOTS; k++) {
                const int pos = first + k;
                lv_obj_set_hidden(s.slot[k], pos >= (int)s.trip_n);
                if (pos >= (int)s.trip_n) continue;
                const int i = (int)s.trip_n - 1 - pos;
                s.slot_trip[k] = i;
                lv_obj_set_y(s.slot[k], TRIP_ROW_Y + pos * TRIP_ROW_STEP);
                const auto& t = s.trip[i];
                char when[24], dist[16], len[16], right[40];
                fmt_start(when, sizeof(when), t.start_utc);
                units::fmt_dist(dist, sizeof(dist), c.unit_dist, t.km);
                fmt_len(len, sizeof(len), t.end_utc - t.start_utc);
                snprintf(right, sizeof(right), "%s  %s  " LV_SYMBOL_RIGHT, dist, len);
                set_text(s.slot_text[k][0], when);
                set_text(s.slot_text[k][1], right);
            }
        }

        static void trip_rows() {
            lv_obj_set_height(s.trip_spacer, TRIP_ROW_Y + (int)s.trip_n * TRIP_ROW_STEP);
            lv_obj_scroll_to_y(s.trip_list, 0, LV_ANIM_OFF);
            s.first_shown = -1;
            place_rows();
        }

        // Reads the card (both trace files) into the trip list; a busy card or short memory tries again later.
        static void load_trips() {
            using R = services::gps_trace::ReadResult;
            s.retry_at = 0;
            s.retry_trip = -1;
            // Kept until the page closes; not allocated while a download's TLS buffers are in the heap (MEMORY.md).
            if (!s.trip && !services::net_lock_busy()) s.trip = new (std::nothrow) trips::Trip[trips::TRIPS_MAX];
            trips::Builder b{s.trip, s.trip ? trips::TRIPS_MAX : 0};
            const R res = !s.trip ? (services::net_lock_busy() ? R::Busy : R::LowMemory) : services::gps_trace::read_trips(b);
            if (res == R::Busy || res == R::LowMemory) {  // nothing was written: the list read before stays
                snprintf(s.trace_msg, sizeof(s.trace_msg), "%s, trying again", res == R::Busy ? "SD card busy" : "Memory short");
                s.trace_warn = true;
                s.retry_at = lv_tick_get() + TRACE_RETRY_MS;
                return;
            }
            s.trip_n = res == R::Ok ? b.count : 0;
            s.trace_warn = res != R::Ok || !s.trip_n;
            if (res == R::NoCard) snprintf(s.trace_msg, sizeof(s.trace_msg), "No SD card");
            else if (!s.trip_n)
                snprintf(s.trace_msg, sizeof(s.trace_msg), "%s", config::get().gps_ignored ? "No trips: GPS ignored in software" : "No trips yet: a trip starts when you move");
            else if (b.older_dropped) snprintf(s.trace_msg, sizeof(s.trace_msg), "The newest %u trips on the SD card", (unsigned)s.trip_n);
            else snprintf(s.trace_msg, sizeof(s.trace_msg), "%u trip%s on the SD card, newest first", (unsigned)s.trip_n, s.trip_n == 1 ? "" : "s");
            memcpy(s.list_msg, s.trace_msg, sizeof(s.list_msg));
            s.list_warn = s.trace_warn;
            trip_rows();
        }

        static void close_trip() {
            delete s.pts;
            s.pts = nullptr;
            s.pt_n = 0;
            s.picked = -1;
            lv_obj_set_hidden(s.view, true);
            status_bar_set_title(menu_label(DEST_GPS));
        }

        // The tapped trip's points (thinned), placed in the box; its numbers on the right.
        static void open_trip(size_t i) {
            if (i >= s.trip_n || s.pts) return;
            const auto t = s.trip[i];
            if (!services::net_lock_busy()) s.pts = new (std::nothrow) TripPoints;
            if (!s.pts) {
                snprintf(s.trace_msg, sizeof(s.trace_msg), "%s, opening it when free", services::net_lock_busy() ? "SD card busy" : "Memory short");
                s.trace_warn = true;
                s.retry_trip = (int)i;
                s.retry_at = lv_tick_get() + TRACE_RETRY_MS;
                parts::footer_set(s.footer, s.trace_msg, "", true);
                return;
            }
            trips::Picker p{t.first_row, t.points, s.pts->row, trips::TRIP_DRAW_MAX};
            const auto res = services::gps_trace::read_trip_points(p);
            using R = services::gps_trace::ReadResult;
            if (res != R::Ok || p.n < 2 || s.pts->row[0].utc != t.start_utc) {
                delete s.pts;  // the card busy or gone, or the trace moved on (a new file) since the list was read
                s.pts = nullptr;
                const bool busy = res == R::Busy || res == R::LowMemory;
                snprintf(s.trace_msg, sizeof(s.trace_msg), "%s", busy ? "SD card busy, opening it when free" : res == R::Ok ? "The trace changed: reading it again"
                                                                                                                            : "SD card not readable: try again");
                s.trace_warn = true;
                parts::footer_set(s.footer, s.trace_msg, "", true);
                s.retry_trip = busy ? (int)i : -1;  // the trip again, or (trace changed) the list
                if (busy) s.retry_at = lv_tick_get() + TRACE_RETRY_MS;
                else if (res == R::Ok) s.retry_at = lv_tick_get();  // re-read on the next tick: this row is the event's target
                return;
            }
            s.pt_n = p.n;
            s.picked = -1;
            s.retry_at = 0;
            s.retry_trip = -1;
            memcpy(s.trace_msg, s.list_msg, sizeof(s.trace_msg));  // the list's footer again, for "< TRACES"
            s.trace_warn = s.list_warn;
            const auto f = trips::fit(s.pts->row, s.pt_n, ROUTE_W, ROUTE_H);
            float far_px = 0, far_km = 0;
            for (size_t k = 0; k < s.pt_n; k++) {
                int16_t x, y;
                f.place(s.pts->row[k], x, y);
                s.pts->xy[k] = {(int16_t)(x + ROUTE_X), (int16_t)(y + ROUTE_Y)};
                const float px = hypotf(s.pts->xy[k].x - s.pts->xy[0].x, s.pts->xy[k].y - s.pts->xy[0].y);
                if (px > far_px) {
                    far_px = px;
                    const auto &a = s.pts->row[0], &b = s.pts->row[k];
                    far_km = geo::distance_km(a.lat_e6 / 1e6f, a.lon_e6 / 1e6f, b.lat_e6 / 1e6f, b.lon_e6 / 1e6f);
                }
            }
            const auto& c = config::get();
            s.bar_px = 0;  // a round distance in the user's unit, at most BAR_MAX_PX long
            if (far_px > 0 && far_km > 0) {
                static const float STEP[] = {0.05f, 0.1f, 0.2f, 0.5f, 1, 2, 5, 10, 20, 50, 100, 200, 500};
                const float px_per_unit = far_px / units::dist_in(c.unit_dist, far_km);
                for (float st : STEP)
                    if (st * px_per_unit <= BAR_MAX_PX) {
                        s.bar_px = (int)lroundf(st * px_per_unit);
                        snprintf(s.bar_text, sizeof(s.bar_text), "%g %s", st, units::dist_unit(c.unit_dist));
                    }
            }
            char v[LINE], a[24], b[16];
            units::fmt_dist(a, sizeof(a), c.unit_dist, t.km);
            fmt_len(b, sizeof(b), t.end_utc - t.start_utc);
            snprintf(v, sizeof(v), "%s %s", a, b);
            set_text(s.stat[0], v);
            fmt_hm(a, sizeof(a), t.start_utc, true);
            snprintf(v, sizeof(v), "%s %s", a, t.from_grid);
            set_text(s.stat[1], v);
            fmt_hm(a, sizeof(a), t.end_utc, true);
            snprintf(v, sizeof(v), "%s %s", a, t.to_grid);
            set_text(s.stat[2], v);
            strcpy(v, "--");
            if (t.top_kn10 >= 0) units::fmt_wind(v, sizeof(v), c.unit_wind, t.top_kn10 * 0.0514444f, 0);
            set_text(s.stat[3], v);
            fmt_start(a, sizeof(a), t.start_utc);
            snprintf(v, sizeof(v), "GPS: %s", a);
            status_bar_set_title(v);
            lv_obj_set_hidden(s.view, false);
            lv_obj_invalidate(s.plot);
        }

        static void plot_dot(lv_layer_t* layer, int x, int y, int r, lv_color_t c, int ring_w) {
            lv_draw_rect_dsc_t d;
            lv_draw_rect_dsc_init(&d);
            d.radius = LV_RADIUS_CIRCLE;
            if (ring_w) {
                d.bg_opa = LV_OPA_TRANSP;
                d.border_color = c;
                d.border_width = ring_w;
            } else {
                d.bg_color = c;
                d.border_color = theme_color(COLOR_BG_DEEP);  // stands out from the route under it
                d.border_width = 2;
            }
            const lv_area_t a = {x - r, y - r, x + r, y + r};
            lv_draw_rect(layer, &d, &a);
        }

        static void draw_plot(lv_event_t* e) {
            if (!s.pts || s.pt_n < 2) return;
            lv_layer_t* layer = lv_event_get_layer(e);
            lv_area_t a;
            lv_obj_get_coords(s.plot, &a);
            const auto* xy = s.pts->xy;
            lv_draw_label_dsc_t t;
            lv_draw_label_dsc_init(&t);
            t.font = &font_atkinson_10;
            t.color = theme_color(COLOR_TEXT_MUTED);
            t.align = LV_TEXT_ALIGN_CENTER;
            t.text = "N";
            const lv_area_t na = {a.x1 + PLOT_W / 2 - 8, a.y1 + 3, a.x1 + PLOT_W / 2 + 8, a.y1 + 16};
            lv_draw_label(layer, &t, &na);
            if (s.bar_px) {
                lv_draw_rect_dsc_t r;
                lv_draw_rect_dsc_init(&r);
                r.bg_color = theme_color(COLOR_TEXT_MAIN);
                const lv_area_t ba = {a.x1 + 8, a.y1 + 181, a.x1 + 8 + s.bar_px - 1, a.y1 + 183};
                lv_draw_rect(layer, &r, &ba);
                t.font = &font_jetbrains_10;
                t.color = theme_color(COLOR_TEXT_MAIN);
                t.align = LV_TEXT_ALIGN_LEFT;
                t.text = s.bar_text;
                const lv_area_t ta = {ba.x2 + 4, a.y1 + 175, a.x1 + PLOT_W - 4, a.y1 + 188};
                lv_draw_label(layer, &t, &ta);
            }
            lv_draw_line_dsc_t l;
            lv_draw_line_dsc_init(&l);
            l.color = theme_color(COLOR_ACCENT_PRIMARY);
            l.width = 3;
            l.round_start = 1;
            l.round_end = 1;
            for (size_t k = 1; k < s.pt_n; k++) {
                l.p1.x = a.x1 + xy[k - 1].x;
                l.p1.y = a.y1 + xy[k - 1].y;
                l.p2.x = a.x1 + xy[k].x;
                l.p2.y = a.y1 + xy[k].y;
                lv_draw_line(layer, &l);
            }
            plot_dot(layer, a.x1 + xy[0].x, a.y1 + xy[0].y, 6, theme_color(COLOR_STATUS_OK), 0);
            plot_dot(layer, a.x1 + xy[s.pt_n - 1].x, a.y1 + xy[s.pt_n - 1].y, 6, theme_color(COLOR_STATUS_WARN), 0);
            if (s.picked < 0 || (size_t)s.picked >= s.pt_n) return;
            const int px = a.x1 + xy[s.picked].x, py = a.y1 + xy[s.picked].y;
            plot_dot(layer, px, py, 7, theme_color(COLOR_TEXT_MAIN), 2);
            const auto& row = s.pts->row[s.picked];
            char hm[12], sp[16] = "--", text[32];
            fmt_hm(hm, sizeof(hm), row.utc);
            if (row.speed_kn10 >= 0) units::fmt_wind(sp, sizeof(sp), config::get().unit_wind, row.speed_kn10 * 0.0514444f, 0);
            snprintf(text, sizeof(text), "%s %s", hm, sp);
            constexpr int TW = 96, TH = 20;  // beside the point, inside the box
            int bx = px + 10 + TW <= a.x1 + PLOT_W - 2 ? px + 10 : px - 10 - TW;
            if (bx < a.x1 + 2) bx = a.x1 + 2;
            const int by = py - 28 >= a.y1 + 2 ? py - 28 : py + 8;
            lv_draw_rect_dsc_t r;
            lv_draw_rect_dsc_init(&r);
            r.bg_color = theme_color(COLOR_BG_PANEL);
            r.border_color = theme_color(COLOR_BORDER);
            r.border_width = 1;
            r.radius = 3;
            const lv_area_t ra = {bx, by, bx + TW - 1, by + TH - 1};
            lv_draw_rect(layer, &r, &ra);
            t.font = &font_jetbrains_10;
            t.color = theme_color(COLOR_TEXT_MAIN);
            t.align = LV_TEXT_ALIGN_CENTER;
            t.text = text;
            t.text_local = 1;  // drawn after this returns: LVGL copies it
            const lv_area_t ta = {bx, by + 4, bx + TW - 1, by + TH - 2};
            lv_draw_label(layer, &t, &ta);
        }

        // The point nearest the tap within the radar's reach, or none (a tap elsewhere clears the label).
        static void plot_pressed(lv_event_t*) {
            if (!s.pts) return;
            lv_point_t p;
            lv_indev_get_point(lv_indev_active(), &p);
            lv_area_t a;
            lv_obj_get_coords(s.plot, &a);
            s.picked = radar::nearest(s.pts->xy, s.pt_n, p.x - a.x1, p.y - a.y1, radar::REACH_PX);
            lv_obj_invalidate(s.plot);
        }

        static void refresh() {
            if (!s.root) return;
            if (active_tab == TRACES) {  // before the buffers below: the card read runs under this frame
                if (s.retry_at && (int32_t)(lv_tick_get() - s.retry_at) >= 0 && !s.pts) {
                    if (s.retry_trip >= 0) {
                        const int i = s.retry_trip;
                        s.retry_at = 0;
                        s.retry_trip = -1;
                        open_trip((size_t)i);
                    } else {
                        load_trips();
                    }
                }
                lv_obj_set_hidden(s.cards, true);
                lv_obj_set_hidden(s.list, true);
                lv_obj_set_hidden(s.trip_list, false);
                parts::footer_set(s.footer, s.trace_msg, "", s.trace_warn);
                return;
            }
            const auto gps = hw::gps::status();
            const auto loc = services::location_source::resolve_shown(config::get(), gps);
            char rows[ROWS][LINE] = {};
            char left[LINE] = "";
            const char* hdr = "";
            if (active_tab == STATUS) {
                fill_status(gps, loc);
                const bool fresh = gps.position_usable && gps.have_position &&
                                   gps.position_age_ms <= services::location_source::GPS_FRESH_MS;
                snprintf(left, sizeof(left), "%s", config::get().gps_ignored ? "GPS ignored in software" : fresh           ? "Usable GPS position"
                                                                                                       : gps.have_position ? "Last GPS position"
                                                                                                                           : "No GPS position");
            } else {
                hdr = " SAT  HEIGHT   DIRECTION  SIGNAL";  // columns of fill_satellites()
                fill_satellites(rows, gps);
                snprintf(left, sizeof(left), "%u in view, %u used", gps.satellites_in_view, gps.sats);
            }
            lv_obj_set_hidden(s.trip_list, true);
            lv_obj_set_hidden(s.cards, active_tab != STATUS);
            lv_obj_set_hidden(s.list, active_tab == STATUS);
            set_text(s.hdr, hdr);
            for (int i = 0; i < ROWS; i++) set_text(s.row[i], rows[i]);
            char age[16] = "";
            if (gps.have_position) band_age_text(age, sizeof(age), gps.position_age_ms / 1000);
            const bool warn = config::get().gps_ignored || !gps.position_usable;
            parts::footer_set(s.footer, left, age, warn);
        }

        static void show_tab(Tab tab) {
            active_tab = tab;
            for (int i = 0; i < TAB_COUNT; i++) parts::tab_style(s.tabs[i], s.tab_text[i], i == tab);
            s.retry_at = 0;
            s.retry_trip = -1;
            if (tab == TRACES) load_trips();  // the card is read only here and on "< TRACES"
            refresh();
        }

        static lv_obj_t* text(lv_obj_t* parent, ThemeToken color, int y) {
            lv_obj_t* l = lv_label_create(parent);
            lv_obj_set_style_text_font(l, &font_jetbrains_14, 0);
            lv_obj_set_style_text_color(l, theme_color(color), 0);
            lv_obj_set_pos(l, 0, y);
            lv_obj_set_style_pad_left(l, 6, 0);
            lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
            lv_label_set_text(l, "");
            return l;
        }
    }  // namespace

    void draw_gps_page(lv_obj_t* parent) {
        s = Screen{};
        s.root = lv_obj_create(parent);
        lv_obj_set_size(s.root, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_color(s.root, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(s.root, 0, 0);
        lv_obj_set_style_radius(s.root, 0, 0);
        lv_obj_set_style_pad_all(s.root, 0, 0);
        lv_obj_set_scrollable(s.root, false);

        static const char* const names[TAB_COUNT] = {"STATUS", "SATELLITES", "TRACES"};
        lv_obj_t* bar = lv_obj_create(s.root);
        lv_obj_set_size(bar, SCREEN_W, TAB_H);
        lv_obj_set_style_bg_color(bar, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_width(bar, 0, 0);
        lv_obj_set_style_pad_all(bar, 0, 0);
        for (int i = 0; i < TAB_COUNT; i++) {
            lv_obj_t* b = lv_button_create(bar);
            lv_obj_set_size(b, SCREEN_W / TAB_COUNT, TAB_H);
            lv_obj_set_pos(b, i * SCREEN_W / TAB_COUNT, 0);
            lv_obj_set_style_radius(b, 0, 0);
            lv_obj_set_style_shadow_width(b, 0, 0);
            lv_obj_set_style_bg_color(b, theme_color(COLOR_BG_PANEL), 0);
            lv_obj_set_style_border_side(b, LV_BORDER_SIDE_BOTTOM, 0);
            lv_obj_set_style_border_color(b, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_obj_add_event_cb(b, [](lv_event_t* e) { show_tab((Tab)(intptr_t)lv_event_get_user_data(e)); }, LV_EVENT_CLICKED, (void*)(intptr_t)i);
            s.tabs[i] = b;
            s.tab_text[i] = lv_label_create(b);
            lv_label_set_text(s.tab_text[i], names[i]);
            lv_obj_set_style_text_font(s.tab_text[i], &font_atkinson_14, 0);
            lv_obj_center(s.tab_text[i]);
        }

        const auto panel = [](lv_obj_t* parent) {
            lv_obj_t* o = lv_obj_create(parent);
            lv_obj_set_size(o, SCREEN_W, BODY_H);
            lv_obj_set_pos(o, 0, BODY_Y);
            lv_obj_set_style_bg_opa(o, 0, 0);
            lv_obj_set_style_border_width(o, 0, 0);
            lv_obj_set_style_radius(o, 0, 0);
            lv_obj_set_style_pad_all(o, 0, 0);
            lv_obj_set_scrollable(o, false);
            return o;
        };
        // STATUS: four rows of boxes, 168 px, so the last row ends above the corner's band (UI_GUIDE "corner").
        s.cards = panel(s.root);
        constexpr int G = 4, X = 4, H = 39, W2 = (SCREEN_W - 2 * X - G) / 2, W3 = (SCREEN_W - 2 * X - 2 * G) / 3;
        static const char* const titles[BOXES] = {"RECEIVER", "SATELLITES", "POSITION", "GRID",
                                                  "FROM", "SPEED", "COURSE", "ALTITUDE"};
        const int y[4] = {G, G + (H + G), G + 2 * (H + G), G + 3 * (H + G)};
        s.box[RECEIVER] = parts::value_box(s.cards, X, y[0], W2, H, titles[RECEIVER]);
        s.box[SATS] = parts::value_box(s.cards, X + W2 + G, y[0], W2, H, titles[SATS]);
        s.box[POSITION] = parts::value_box(s.cards, X, y[1], SCREEN_W - 2 * X, H, titles[POSITION]);
        s.box[GRID] = parts::value_box(s.cards, X, y[2], W3, H, titles[GRID]);
        s.box[FROM] = parts::value_box(s.cards, X + W3 + G, y[2], 2 * W3 + G, H, titles[FROM]);
        for (int i = 0; i < 3; i++) s.box[SPEED + i] = parts::value_box(s.cards, X + i * (W3 + G), y[3], W3, H, titles[SPEED + i]);

        s.list = panel(s.root);
        s.hdr = text(s.list, COLOR_TEXT_MUTED, 0);
        for (int i = 0; i < ROWS; i++) {
            s.row[i] = text(s.list, COLOR_TEXT_MAIN, ROW_Y + i * ROW_H);
            lv_obj_set_size(s.row[i], SCREEN_W, ROW_H);
            lv_obj_set_style_bg_color(s.row[i], parts::row_bg(i), 0);
            lv_obj_set_style_bg_opa(s.row[i], LV_OPA_COVER, 0);
        }
        s.trip_list = panel(s.root);
        lv_obj_set_scrollable(s.trip_list, true);
        lv_obj_set_scroll_dir(s.trip_list, LV_DIR_VER);
        lv_obj_set_style_pad_bottom(s.trip_list, TRIP_ROW_Y, 0);
        lv_obj_add_event_cb(s.trip_list, [](lv_event_t*) { place_rows(); }, LV_EVENT_SCROLL, nullptr);
        s.trip_spacer = lv_obj_create(s.trip_list);
        lv_obj_set_size(s.trip_spacer, 1, 0);
        lv_obj_set_style_bg_opa(s.trip_spacer, 0, 0);
        lv_obj_set_style_border_width(s.trip_spacer, 0, 0);
        lv_obj_set_clickable(s.trip_spacer, false);
        for (int k = 0; k < TRIP_SLOTS; k++) {
            lv_obj_t* r = lv_obj_create(s.trip_list);
            lv_obj_set_pos(r, 6, TRIP_ROW_Y);
            lv_obj_set_size(r, SCREEN_W - 12, TRIP_ROW_H);
            lv_obj_set_style_bg_color(r, theme_color(COLOR_BG_PANEL), 0);
            lv_obj_set_style_border_color(r, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(r, 1, 0);
            lv_obj_set_style_radius(r, 5, 0);
            lv_obj_set_style_pad_all(r, 0, 0);
            lv_obj_set_scrollable(r, false);
            lv_obj_set_hidden(r, true);
            lv_obj_add_event_cb(r, [](lv_event_t* e) { open_trip((size_t)s.slot_trip[(intptr_t)lv_event_get_user_data(e)]); }, LV_EVENT_CLICKED, (void*)(intptr_t)k);
            s.slot[k] = r;
            lv_obj_t* l = lv_label_create(r);
            lv_obj_set_style_text_font(l, &font_atkinson_14, 0);
            lv_obj_set_style_text_color(l, theme_color(COLOR_TEXT_MAIN), 0);
            lv_label_set_text(l, "");
            lv_obj_align(l, LV_ALIGN_LEFT_MID, 8, 0);
            s.slot_text[k][0] = l;
            l = lv_label_create(r);
            lv_obj_set_style_text_font(l, &font_jetbrains_14, 0);
            lv_obj_set_style_text_color(l, theme_color(COLOR_TEXT_MUTED), 0);
            lv_label_set_text(l, "");
            lv_obj_align(l, LV_ALIGN_RIGHT_MID, -8, 0);
            s.slot_text[k][1] = l;
        }
        s.footer = parts::footer_create(s.root, false);

        // A trip, over the tabs and the footer (as the mockup): the route on the left, its numbers on the right.
        s.view = lv_obj_create(s.root);
        lv_obj_set_size(s.view, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_color(s.view, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(s.view, 0, 0);
        lv_obj_set_style_radius(s.view, 0, 0);
        lv_obj_set_style_pad_all(s.view, 0, 0);
        lv_obj_set_scrollable(s.view, false);
        lv_obj_set_hidden(s.view, true);
        s.plot = lv_obj_create(s.view);
        lv_obj_set_pos(s.plot, PLOT_X, PLOT_Y);
        lv_obj_set_size(s.plot, PLOT_W, PLOT_H);
        lv_obj_set_style_bg_color(s.plot, theme_color(COLOR_BG_DEEP), 0);
        lv_obj_set_style_border_color(s.plot, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(s.plot, 1, 0);
        lv_obj_set_style_radius(s.plot, 4, 0);
        lv_obj_set_style_pad_all(s.plot, 0, 0);
        lv_obj_set_scrollable(s.plot, false);
        lv_obj_add_event_cb(s.plot, draw_plot, LV_EVENT_DRAW_POST, nullptr);
        lv_obj_add_event_cb(s.plot, plot_pressed, LV_EVENT_PRESSED, nullptr);
        static const char* const keys[4] = {"DISTANCE", "FROM", "TO", "TOP SPEED"};
        for (int i = 0; i < 4; i++) {
            lv_obj_t* k = text(s.view, COLOR_TEXT_MUTED, 9 + i * 36);
            lv_obj_set_style_text_font(k, &font_jetbrains_10, 0);
            lv_obj_set_style_pad_left(k, 0, 0);
            lv_obj_set_x(k, 206);
            lv_label_set_text(k, keys[i]);
            s.stat[i] = text(s.view, COLOR_TEXT_MAIN, 21 + i * 36);
            lv_obj_set_style_text_font(s.stat[i], &font_atkinson_14, 0);
            lv_obj_set_style_pad_left(s.stat[i], 0, 0);
            lv_obj_set_x(s.stat[i], 206);
            lv_obj_set_width(s.stat[i], SCREEN_W - 206 - 2);
        }
        lv_obj_t* back = lv_button_create(s.view);
        lv_obj_set_pos(back, 206, 160);  // clear of the home corner
        lv_obj_set_size(back, 84, 34);
        lv_obj_set_style_bg_color(back, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_color(back, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(back, 1, 0);
        lv_obj_set_style_radius(back, 4, 0);
        lv_obj_set_style_shadow_width(back, 0, 0);
        lv_obj_add_event_cb(
            back, [](lv_event_t*) {
                close_trip();  // the list is still in RAM; refresh() re-reads only if a retry is pending
                refresh();
            },
            LV_EVENT_CLICKED, nullptr);
        lv_obj_t* bl = lv_label_create(back);
        lv_label_set_text(bl, LV_SYMBOL_LEFT " TRACES");
        lv_obj_set_style_text_font(bl, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(bl, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_center(bl);

        show_tab(active_tab);
        s.timer = lv_timer_create([](lv_timer_t*) { refresh(); }, 2000, nullptr);
        lv_obj_add_event_cb(
            s.root,
            [](lv_event_t*) {
                if (s.timer) lv_timer_delete(s.timer);
                delete[] s.trip;
                delete s.pts;
                s = Screen{};
            },
            LV_EVENT_DELETE, nullptr);
    }
}  // namespace ui
