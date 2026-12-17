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

// Laid out like Satellites (docs/UI_GUIDE.md "GPS screen"): tabs, a muted header line, striped 15 px rows
// in JetBrains 10 (at most ~50 characters), the footer with the state on the left and the position's age.
namespace ui {
    namespace {
        enum Tab : uint8_t { STATUS,
                             SATELLITES,
                             TRACES,
                             TAB_COUNT };
        constexpr int TAB_H = parts::TAB_H, FOOT_H = parts::FOOTER_H;
        constexpr int BODY_Y = TAB_H, BODY_H = CONTENT_H - TAB_H - FOOT_H;
        constexpr int ROWS = 10, ROW_H = 15, ROW_Y = 15, LINE = 56;
        static Tab active_tab = STATUS;

        struct Screen {
            lv_obj_t* root = nullptr;
            lv_obj_t* tabs[TAB_COUNT] = {};
            lv_obj_t* tab_text[TAB_COUNT] = {};
            lv_obj_t* hdr = nullptr;
            lv_obj_t* row[ROWS] = {};
            parts::Footer footer{};
            lv_timer_t* timer = nullptr;
        };
        static Screen s;

        static void set_text(lv_obj_t* l, const char* t) {
            if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t);
        }

        static void fill_status(char rows[ROWS][LINE], const hw::gps::Status& gps,
                                const services::location_source::Location& loc) {
            const auto& c = config::get();
            const char* receiver = gps.fix               ? "full fix"
                                   : gps.position_usable ? "usable fix"
                                                         : hw::gps::state_name(gps.state);
            snprintf(rows[0], LINE, "Receiver  %s, %u satellites used", receiver, gps.sats);
            if (gps.have_position)
                snprintf(rows[1], LINE, "%s  %.5f, %.5f", gps.position_usable ? "Position" : "Last pos",
                         gps.lat_e6 / 1000000.0, gps.lon_e6 / 1000000.0);
            else
                snprintf(rows[1], LINE, "Position  none since the CYD started");
            snprintf(rows[2], LINE, "Grid      %s", loc.grid);
            snprintf(rows[3], LINE, "From      %s", services::location_source::kind_name(loc.kind));
            char speed[16] = "--", alt[16] = "--", hdop[8] = "--", course[12] = "--";
            if (gps.position_usable && gps.speed_kn10 >= 0)
                units::fmt_wind(speed, sizeof(speed), c.unit_wind, gps.speed_kn10 * 0.0514444f, 1);
            if (gps.position_usable && gps.course10 >= 0) snprintf(course, sizeof(course), "%d deg", (int)((gps.course10 + 5) / 10));
            if (gps.have_alt) snprintf(alt, sizeof(alt), "%ld m", (long)((gps.alt_dm + (gps.alt_dm < 0 ? -5 : 5)) / 10));
            if (gps.hdop10 >= 0) snprintf(hdop, sizeof(hdop), "%.1f", gps.hdop10 / 10.0);
            snprintf(rows[4], LINE, "Speed     %-10s Course %s", speed, course);
            snprintf(rows[5], LINE, "Altitude  %-10s HDOP %s", alt, hdop);  // m, like the Location setting
            if (gps.have_utc) {
                const time_t t = (time_t)gps.utc_epoch;
                struct tm u;
                gmtime_r(&t, &u);
                snprintf(rows[6], LINE, "GPS time  %02d:%02d:%02d UTC%s", u.tm_hour, u.tm_min, u.tm_sec,
                         gps.utc_valid ? "" : ", not current");
            } else {
                snprintf(rows[6], LINE, "GPS time  not received yet");
            }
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
                snprintf(rows[i], LINE, "%4u   %4s deg   %4u deg   %4s", sat.id, el, sat.azimuth, snr);
            }
            return shown;
        }

        static int fill_traces(char rows[ROWS][LINE], const services::gps_trace::Snapshot& trace) {
            if (!trace.recent_count) {
                snprintf(rows[0], LINE, "No points written since the CYD started.");
                snprintf(rows[1], LINE, "Points are written while you move.");
                return 2;
            }
            const bool h12 = config::get().clock_12h;
            int n = 0;
            for (int i = trace.recent_count - 1; i >= 0 && n < ROWS; i--, n++) {  // newest first
                const auto& p = trace.recent[i];
                char when[16] = "--", speed[16] = "--";
                struct tm t;
                if (p.utc && units::utc_to_local(p.utc, local_time::offset_min(), &t))
                    units::fmt_clock(when, sizeof(when), h12, t.tm_hour, t.tm_min, t.tm_sec, true);
                if (p.speed_kn10 >= 0)
                    units::fmt_wind(speed, sizeof(speed), config::get().unit_wind, p.speed_kn10 * 0.0514444f, 0);
                snprintf(rows[n], LINE, "%-11s %9.5f %10.5f  %s", when, p.lat_e6 / 1000000.0, p.lon_e6 / 1000000.0, speed);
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
                fill_status(rows, gps, loc);
                const bool fresh = gps.position_usable && gps.have_position &&
                                   gps.position_age_ms <= services::location_source::GPS_FRESH_MS;
                snprintf(left, sizeof(left), "%s", config::get().gps_ignored ? "GPS ignored in software" : fresh           ? "Usable GPS position"
                                                                                                       : gps.have_position ? "Last GPS position"
                                                                                                                           : "No GPS position");
            } else if (active_tab == SATELLITES) {
                hdr = " SAT   HEIGHT    DIRECTION  SIGNAL dB";  // columns of fill_satellites()
                fill_satellites(rows, gps);
                snprintf(left, sizeof(left), "%u in view, %u used", gps.satellites_in_view, gps.sats);
            } else {
                hdr = "TIME        LATITUDE  LONGITUDE  SPEED";  // columns of fill_traces()
                fill_traces(rows, trace);
                snprintf(left, sizeof(left), "SD trace: %s", services::gps_trace::state_name(trace.state));
            }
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
            lv_obj_set_style_text_font(l, &font_jetbrains_10, 0);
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

        lv_obj_t* body = lv_obj_create(s.root);
        lv_obj_set_size(body, SCREEN_W, BODY_H);
        lv_obj_set_pos(body, 0, BODY_Y);
        lv_obj_set_style_bg_opa(body, 0, 0);
        lv_obj_set_style_border_width(body, 0, 0);
        lv_obj_set_style_radius(body, 0, 0);
        lv_obj_set_style_pad_all(body, 0, 0);
        lv_obj_set_scrollable(body, false);
        s.hdr = text(body, COLOR_TEXT_MUTED, 1);
        for (int i = 0; i < ROWS; i++) {
            s.row[i] = text(body, COLOR_TEXT_MAIN, ROW_Y + i * ROW_H);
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
