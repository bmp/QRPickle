#include "gps.h"
#include "../../config/config.h"
#include "../../core/local_time.h"
#include "../../core/units.h"
#include "../../hw/gps.h"
#include "../../services/gps_trace.h"
#include "../../services/location_source.h"
#include "../band_badge.h"
#include "../fonts.h"
#include "../layout.h"
#include "../page_parts.h"
#include "../theme.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

// Laid out like Weather (docs/UI_GUIDE.md "GPS screen"): STATUS in value boxes; SATELLITES and TRACES as a
// header and striped 20 px rows in JetBrains 14 (at most ~36 characters); the footer: state left, age right.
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

        struct Screen {
            lv_obj_t* root = nullptr;
            lv_obj_t* tabs[TAB_COUNT] = {};
            lv_obj_t* tab_text[TAB_COUNT] = {};
            lv_obj_t* cards = nullptr;  // STATUS
            lv_obj_t* box[BOXES] = {};
            lv_obj_t* list = nullptr;  // SATELLITES, TRACES
            lv_obj_t* hdr = nullptr;
            lv_obj_t* row[ROWS] = {};
            parts::Footer footer{};
            lv_timer_t* timer = nullptr;
        };
        static Screen s;

        static void set_text(lv_obj_t* l, const char* t) {
            if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t);
        }

        static void fill_status(const hw::gps::Status& gps, const services::location_source::Location& loc) {
            const auto& c = config::get();
            char v[LINE];
            set_text(s.box[RECEIVER], gps.fix               ? "Full fix"
                                      : gps.position_usable ? "Usable fix"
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

        static int fill_satellites(char rows[ROWS][LINE], const hw::gps::Status& gps) {
            if (!gps.have_gsv || !gps.satellite_records) {
                snprintf(rows[0], LINE, "No satellites heard yet.");
                return 1;
            }
            uint8_t order[hw::nmea::MAX_SATELLITES_IN_VIEW];  // strongest first; the shared list isn't sorted
            const uint8_t n = gps.satellite_records;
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

        static int fill_traces(char rows[ROWS][LINE], const services::gps_trace::Snapshot& trace) {
            if (!trace.recent_count) {
                snprintf(rows[0], LINE, "No points since the CYD started.");
                snprintf(rows[1], LINE, "Points are written as you move.");
                return 2;
            }
            const bool h12 = config::get().clock_12h;
            int n = 0;
            for (int i = trace.recent_count - 1; i >= 0 && n < ROWS; i--, n++) {  // newest first
                const auto& p = trace.recent[i];
                char when[16] = "--", speed[16] = "--";
                struct tm t;
                if (p.utc && units::utc_to_local(p.utc, local_time::offset_min(), &t))
                    units::fmt_clock(when, sizeof(when), h12, t.tm_hour, t.tm_min, t.tm_sec, false);
                if (p.speed_kn10 >= 0)
                    units::fmt_wind(speed, sizeof(speed), config::get().unit_wind, p.speed_kn10 * 0.0514444f, 0);
                snprintf(rows[n], LINE, "%-8s %8.4f %9.4f %s", when, p.lat_e6 / 1000000.0, p.lon_e6 / 1000000.0, speed);
            }
            return n;
        }

        static void refresh() {
            if (!s.root) return;
            const auto gps = hw::gps::status();
            const auto loc = services::location_source::resolve(config::get(), gps);
            const auto trace = services::gps_trace::snapshot();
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
            } else if (active_tab == SATELLITES) {
                hdr = " SAT  HEIGHT   DIRECTION  SIGNAL";  // columns of fill_satellites()
                fill_satellites(rows, gps);
                snprintf(left, sizeof(left), "%u in view, %u used", gps.satellites_in_view, gps.sats);
            } else {
                hdr = "TIME     LATITUDE LONGITUDE SPEED";  // columns of fill_traces()
                fill_traces(rows, trace);
                snprintf(left, sizeof(left), "SD trace: %s", services::gps_trace::state_name(trace.state));
            }
            if (active_tab == STATUS) lv_obj_remove_flag(s.cards, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(s.cards, LV_OBJ_FLAG_HIDDEN);
            if (active_tab == STATUS) lv_obj_add_flag(s.list, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_remove_flag(s.list, LV_OBJ_FLAG_HIDDEN);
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
        s.footer = parts::footer_create(s.root, false);
        show_tab(active_tab);
        s.timer = lv_timer_create([](lv_timer_t*) { refresh(); }, 2000, nullptr);
        lv_obj_add_event_cb(
            s.root,
            [](lv_event_t*) {
                if (s.timer) lv_timer_delete(s.timer);
                s = Screen{};
            },
            LV_EVENT_DELETE, nullptr);
    }
}  // namespace ui
