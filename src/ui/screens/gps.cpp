#include "gps.h"
#include "../../config/config.h"
#include "../../core/utc_time.h"
#include "../../hw/gps.h"
#include "../../services/gps_motion.h"
#include "../../services/gps_trace.h"
#include "../../services/location_source.h"
#include "../fonts.h"
#include "../layout.h"
#include "../page_parts.h"
#include "../theme.h"
#include <stdio.h>
#include <string.h>

namespace ui {
    namespace {
        enum Tab : uint8_t { STATUS,
                             SATELLITES,
                             TRACES,
                             TAB_COUNT };
        constexpr int TAB_H = parts::TAB_H, FOOT_H = parts::FOOTER_H;
        constexpr int BODY_Y = TAB_H, BODY_H = CONTENT_H - TAB_H - FOOT_H;
        static Tab active_tab = STATUS;

        struct Screen {
            lv_obj_t* root = nullptr;
            lv_obj_t* tabs[TAB_COUNT] = {};
            lv_obj_t* tab_text[TAB_COUNT] = {};
            lv_obj_t* body = nullptr;
            lv_obj_t* content = nullptr;
            parts::Footer footer{};
            lv_timer_t* timer = nullptr;
        };
        static Screen s;

        static void refresh() {
            if (!s.content) return;
            char text[1000] = {};
            const auto gps = hw::gps::status();
            const auto location = services::location_source::resolve(config::get(), gps);
            const auto trace = services::gps_trace::snapshot();
            char utc[24] = "--";
            if (gps.have_utc) core::utc_time::format_iso8601(gps.utc_epoch, utc, sizeof(utc));
            if (active_tab == STATUS) {
                if (location.kind == services::location_source::Kind::GpsLive) {
                    const char* fix_state = gps.fix ? hw::gps::state_name(gps.state) : "usable; trace gate not met";
                    char speed[20], course[20], hdop[16], altitude[20];
                    if (gps.speed_kn10 < 0) snprintf(speed, sizeof(speed), "--");
                    else snprintf(speed, sizeof(speed), "%.1f kn", gps.speed_kn10 / 10.0);
                    if (gps.course10 < 0) snprintf(course, sizeof(course), "--");
                    else snprintf(course, sizeof(course), "%.1f deg", gps.course10 / 10.0);
                    if (gps.hdop10 < 0) snprintf(hdop, sizeof(hdop), "--");
                    else snprintf(hdop, sizeof(hdop), "%.1f", gps.hdop10 / 10.0);
                    if (!gps.have_alt) snprintf(altitude, sizeof(altitude), "--");
                    else snprintf(altitude, sizeof(altitude), "%.1f m", gps.alt_dm / 10.0);
                    snprintf(text, sizeof(text),
                             "GPS  NEO-M8N\n%s / %u satellites in use\n"
                             "Usable position: %.6f, %.6f\nGrid: %s\nPosition from: %s\n"
                             "Age: %.1f s\nGPS UTC: %s%s\nSpeed: %s  Course: %s\n"
                             "Quality: %u  HDOP: %s  Altitude: %s",
                             fix_state, gps.sats,
                             location.lat, location.lon,
                             location.grid, services::location_source::kind_name(location.kind),
                             gps.position_age_ms / 1000.0,
                             utc, gps.utc_valid ? "" : " (last valid)",
                             speed, course, gps.quality, hdop, altitude);
                } else {
                    if (gps.have_position) {
                        char last_utc[48];
                        if (gps.have_utc)
                            snprintf(last_utc, sizeof(last_utc), "Last GPS UTC: %s / age %.1f s", utc,
                                     gps.utc_age_ms / 1000.0);
                        else
                            snprintf(last_utc, sizeof(last_utc), "%s", "No valid GPS UTC received");
                        snprintf(text, sizeof(text),
                                 "GPS  NEO-M8N\nReceiver: %s / %u satellites in use\n"
                                 "Last GPS position: %.6f, %.6f / age %.1f s\n"
                                 "%s\n"
                                 "Selected position: %s\nResolved grid: %s",
                                 hw::gps::state_name(gps.state), gps.sats,
                                 gps.lat_e6 / 1000000.0, gps.lon_e6 / 1000000.0, gps.position_age_ms / 1000.0,
                                 last_utc,
                                 services::location_source::kind_name(location.kind), location.grid);
                    } else {
                        snprintf(text, sizeof(text),
                                 "GPS  NEO-M8N\nReceiver: %s / %u satellites in use\n"
                                 "No GPS position received this boot.\nLast GPS UTC: %s\n"
                                 "Selected position: %s\nResolved grid: %s",
                                 hw::gps::state_name(gps.state), gps.sats,
                                 gps.have_utc ? utc : "--",
                                 services::location_source::kind_name(location.kind), location.grid);
                    }
                }
            } else if (active_tab == SATELLITES) {
                if (!gps.have_gsv || !gps.satellite_records) {
                    snprintf(text, sizeof(text),
                             "No satellite-view data yet.\n"
                             "GGA satellites in use: %u\n"
                             "GSV view: %s",
                             gps.sats, gps.have_gsv ? "waiting for entries" : "not received");
                } else {
                    int used = snprintf(text, sizeof(text), "In view: %u / listed: %u / GSV age: %.1f s\n",
                                        gps.satellites_in_view, gps.satellite_records, gps.gsv_age_ms / 1000.0);
                    for (uint8_t i = 0; i < gps.satellite_records && used > 0 && (size_t)used < sizeof(text); i++) {
                        const auto& sat = gps.satellite[i];
                        char elevation[8], snr[8];
                        if (sat.elevation < 0) snprintf(elevation, sizeof(elevation), "--");
                        else snprintf(elevation, sizeof(elevation), "%d", (int)sat.elevation);
                        if (sat.has_snr) snprintf(snr, sizeof(snr), "%u", sat.snr);
                        else snprintf(snr, sizeof(snr), "--");
                        used += snprintf(text + used, sizeof(text) - (size_t)used,
                                         "SV %u  El %s  Az %u  C/N0 %s dB-Hz\n", sat.id, elevation, sat.azimuth, snr);
                    }
                }
            } else {
                int used = snprintf(text, sizeof(text),
                                    "SD trace: %s\nFile: %s\n"
                                    "Movement: %s / successful writes: %lu\n"
                                    "One CSV point per 30 s minimum and %.0f m movement; file rotates at 64 KB.\n",
                                    services::gps_trace::state_name(trace.state), services::gps_trace::PATH,
                                    services::gps_trace::motion_name(trace.motion), (unsigned long)trace.writes,
                                    services::gps_motion::TRACE_DISTANCE_M);
                for (uint8_t i = 0; i < trace.recent_count && used > 0 && (size_t)used < sizeof(text); i++) {
                    const auto& p = trace.recent[i];
                    used += snprintf(text + used, sizeof(text) - (size_t)used,
                                     "%llu s  %.5f, %.5f\n", (unsigned long long)p.elapsed_s,
                                     p.lat_e6 / 1000000.0, p.lon_e6 / 1000000.0);
                }
                if (!trace.recent_count && used > 0 && (size_t)used < sizeof(text))
                    snprintf(text + used, sizeof(text) - (size_t)used, "No trace points written this boot.");
            }
            if (strcmp(lv_label_get_text(s.content), text)) lv_label_set_text(s.content, text);
            const bool fresh =
                gps.position_usable && gps.have_position && gps.position_age_ms <= services::location_source::GPS_FRESH_MS;
            const char* state = config::get().gps_ignored ? "GPS ignored in software"
                                : fresh                   ? "usable GPS position"
                                : gps.have_position       ? "last GPS position"
                                                          : "no GPS fix";
            parts::footer_set(s.footer, state, services::gps_trace::motion_name(trace.motion), !fresh || config::get().gps_ignored);
        }

        static void show_tab(Tab tab) {
            active_tab = tab;
            for (int i = 0; i < TAB_COUNT; i++) parts::tab_style(s.tabs[i], s.tab_text[i], i == tab);
            refresh();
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

        s.body = lv_obj_create(s.root);
        lv_obj_set_size(s.body, SCREEN_W, BODY_H);
        lv_obj_set_pos(s.body, 0, BODY_Y);
        lv_obj_set_style_bg_opa(s.body, 0, 0);
        lv_obj_set_style_border_width(s.body, 0, 0);
        lv_obj_set_style_pad_all(s.body, 8, 0);
        lv_obj_set_scroll_dir(s.body, LV_DIR_VER);
        s.content = lv_label_create(s.body);
        lv_obj_set_width(s.content, SCREEN_W - 16);
        lv_label_set_long_mode(s.content, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_font(s.content, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(s.content, theme_color(COLOR_TEXT_MAIN), 0);
        s.footer = parts::footer_create(s.root, false);
        show_tab(active_tab);
        s.timer = lv_timer_create([](lv_timer_t*) { refresh(); }, 2000, nullptr);
        lv_obj_add_event_cb(s.root, [](lv_event_t* e) {
            if (s.timer) lv_timer_delete(s.timer);
            s = Screen{}; }, LV_EVENT_DELETE, nullptr);
    }
}  // namespace ui
