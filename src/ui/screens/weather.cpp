#include "weather.h"
#include "../privacy.h"
#include "../corner.h"
#include "../../services/aprs_manager.h"
#include "../../services/fresh_registry.h"
#include "../../services/wx_nearby_text.h"
#include "../../services/storm_alert.h"
#include "../../core/geo.h"
#include "../fresh_text.h"
#include "../layout.h"
#include "../status_bar.h"
#include "../theme.h"
#include "../corner.h"
#include "../fonts.h"
#include "../../hw/sensor.h"
#include "../../services/weather_manager.h"
#include "../../config/config.h"
#include "../../core/units.h"
#include "../../core/local_time.h"
#include <lvgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

namespace ui {

    static lv_obj_t* scr = nullptr;
    static lv_obj_t* tabview = nullptr;
    static lv_timer_t* wx_timer = nullptr;
    // NEARBY tab (owner 2026-12-03): the table's header (2 lines), its rows and the footer note.
    static lv_obj_t* lbl_nb_head = nullptr;
    static lv_obj_t* lbl_nb_rows = nullptr;
    static lv_obj_t* lbl_nb_note = nullptr;
    static int open_tab = -1;  // weather_open_tab()

    void weather_update_data();

    // Local time of a UTC time in the chosen clock ("06:14" / "6:14 AM").
    static void format_local_time(uint32_t utc_ts, char* buf, size_t sz) {
        const config::Config& c = config::get();
        struct tm t{};
        const bool ok = units::utc_to_local(utc_ts, local_time::offset_min(), &t);
        units::fmt_clock(buf, sz, c.clock_12h, ok ? t.tm_hour : -1, t.tm_min, 0, false);
    }

    // --- Core Grid Card Generator ---
    // Added font parameter so we can shrink the text for tighter boxes
    static lv_obj_t* create_grid_card(lv_obj_t* parent, const char* title, lv_obj_t** out_val, const lv_font_t* val_font, lv_obj_t** out_unit = nullptr) {
        lv_obj_t* card = lv_obj_create(parent);
        lv_obj_set_style_bg_color(card, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_color(card, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_radius(card, 4, 0);
        lv_obj_set_style_pad_all(card, 4, 0);
        lv_obj_set_scrollable(card, false);

        lv_obj_t* lbl_title = lv_label_create(card);
        lv_label_set_text(lbl_title, title);
        lv_obj_set_style_text_font(lbl_title, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_title, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(lbl_title, LV_ALIGN_TOP_LEFT, 2, 2);

        lv_obj_t* lbl_val = lv_label_create(card);
        lv_label_set_text(lbl_val, "--");
        lv_obj_set_style_text_font(lbl_val, val_font, 0);
        lv_obj_set_style_text_color(lbl_val, theme_color(COLOR_TEXT_MAIN), 0);
        
        // Slightly offset center if a unit is attached
        if (out_unit) {
            lv_obj_align(lbl_val, LV_ALIGN_BOTTOM_MID, -10, -2);
        } else {
            lv_obj_align(lbl_val, LV_ALIGN_BOTTOM_MID, 0, -2);
        }

        if (out_unit) {
            lv_obj_t* lbl_u = lv_label_create(card);
            lv_label_set_text(lbl_u, "");
            lv_obj_set_style_text_font(lbl_u, &font_jetbrains_14, 0); // Always use 14pt for units (contains degree symbol)
            lv_obj_set_style_text_color(lbl_u, theme_color(COLOR_TEXT_MUTED), 0);
            
            // If the font is large (24pt), attach superscript style, otherwise inline it
            if (val_font == &font_jetbrains_24) {
                lv_obj_align_to(lbl_u, lbl_val, LV_ALIGN_OUT_RIGHT_TOP, 2, 2);
            } else {
                lv_obj_align_to(lbl_u, lbl_val, LV_ALIGN_OUT_RIGHT_BOTTOM, 4, 0);
            }
            *out_unit = lbl_u;
        }

        if (out_val) *out_val = lbl_val;
        return card;
    }

    // --- Tab 1 Layout (1B - Grid) ---
    static lv_obj_t* lbl_loc_temp = nullptr; static lv_obj_t* lbl_unit_temp = nullptr;
    static lv_obj_t* lbl_loc_hum  = nullptr; static lv_obj_t* lbl_unit_hum  = nullptr;
    static lv_obj_t* lbl_loc_pres = nullptr; static lv_obj_t* lbl_unit_pres = nullptr;
    static lv_obj_t* lbl_loc_dew  = nullptr; static lv_obj_t* lbl_unit_dew  = nullptr;
    static lv_obj_t* lbl_loc_alt = nullptr;
    static lv_obj_t* lbl_no_sensor = nullptr;  // LOCAL without a BME280 (hw/inventory; owner 2026-12-03)
    // The layout each unit setting was last applied with (-1: not yet), so labels move only
    // when the setting changes, not on every 250 ms refresh.
    static int8_t pres_inhg_applied = -1;
    static int8_t fc_12h_applied = -1;

    static void build_tab_sensors(lv_obj_t* parent) {
        lv_obj_set_style_pad_all(parent, 4, 0);

        int card_w = (SCREEN_W - 12) / 2;
        int card_h = 76; 

        lv_obj_t* c1 = create_grid_card(parent, "TEMPERATURE", &lbl_loc_temp, &font_jetbrains_24, &lbl_unit_temp);
        lv_obj_set_size(c1, card_w, card_h); lv_obj_align(c1, LV_ALIGN_TOP_LEFT, 2, 0);

        lv_obj_t* c2 = create_grid_card(parent, "HUMIDITY", &lbl_loc_hum, &font_jetbrains_24, &lbl_unit_hum);
        lv_obj_set_size(c2, card_w, card_h); lv_obj_align(c2, LV_ALIGN_TOP_RIGHT, -2, 0);

        lv_obj_t* c3 = create_grid_card(parent, "PRESSURE", &lbl_loc_pres, &font_jetbrains_24, &lbl_unit_pres);
        lv_obj_set_size(c3, card_w, card_h); lv_obj_align(c3, LV_ALIGN_TOP_LEFT, 2, 80);

        lv_obj_t* c4 = create_grid_card(parent, "DEW POINT", &lbl_loc_dew, &font_jetbrains_24, &lbl_unit_dew);
        lv_obj_set_size(c4, card_w, card_h); lv_obj_align(c4, LV_ALIGN_TOP_RIGHT, -2, 80);

        lv_obj_t* alt_bar = lv_obj_create(parent);
        lv_obj_set_size(alt_bar, CONTENT_RIGHT - 4, 24);  // ends before the corner (corner.h)
        lv_obj_align(alt_bar, LV_ALIGN_BOTTOM_LEFT, 4, -2);
        lv_obj_set_style_bg_color(alt_bar, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_color(alt_bar, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(alt_bar, 1, 0);
        lv_obj_set_scrollable(alt_bar, false);

        lbl_no_sensor = lv_label_create(parent);  // shown instead of the tiles when no sensor answered
        lv_obj_set_width(lbl_no_sensor, CONTENT_RIGHT - 12);
        lv_label_set_long_mode(lbl_no_sensor, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(lbl_no_sensor, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(lbl_no_sensor, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_set_style_text_align(lbl_no_sensor, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(lbl_no_sensor, "No sensor fitted (BME280 on CN1, see Hardware)");
        lv_obj_align(lbl_no_sensor, LV_ALIGN_CENTER, 0, -10);
        lv_obj_set_hidden(lbl_no_sensor, true);

        lbl_loc_alt = lv_label_create(alt_bar);
        lv_label_set_text(lbl_loc_alt, "EST. ALTITUDE: -- m / -- ft"); 
        lv_obj_set_style_text_font(lbl_loc_alt, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_loc_alt, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_center(lbl_loc_alt);
    }

    // --- Tab 2 Layout (2B - Matrix) ---
    static lv_obj_t* img_cur_icon = nullptr;
    static lv_obj_t* lbl_cur_temp = nullptr; static lv_obj_t* lbl_cur_tunit = nullptr;
    static lv_obj_t* lbl_cur_desc = nullptr;
    static lv_obj_t* lbl_cur_loc = nullptr;

    // The description line ends where the temperature's unit ends (+6 px), the location line below it where the
    // digits end, whatever their width
    // ("9°C" or "-40°F"; review 2026-12-03: a fixed 180 px ran into it). Returns the width set.
    static int32_t fit_text_stack() {
        if (!lbl_cur_desc || !lbl_cur_loc || !lbl_cur_tunit) return 180;
        lv_obj_update_layout(lbl_cur_tunit);
        lv_area_t unit, temp, stack;
        lv_obj_get_coords(lbl_cur_tunit, &unit);
        lv_obj_get_coords(lbl_cur_temp, &temp);
        lv_obj_get_coords(lv_obj_get_parent(lbl_cur_desc), &stack);
        const int32_t w = LV_CLAMP(60, stack.x2 - unit.x2 - 6, 180);
        // The location line sits below the raised unit: it only has to clear the digits.
        const int32_t w_loc = LV_CLAMP(60, stack.x2 - temp.x2 - 6, 180);
        if (lv_obj_get_width(lbl_cur_desc) != w) lv_obj_set_width(lbl_cur_desc, w);
        if (lv_obj_get_width(lbl_cur_loc) != w_loc) lv_obj_set_width(lbl_cur_loc, w_loc);
        return w;
    }

    static lv_obj_t* lbl_cur_sr = nullptr;   static lv_obj_t* lbl_cur_ss = nullptr;
    static lv_obj_t* lbl_cur_wind = nullptr; static lv_obj_t* lbl_cur_cloud = nullptr;
    static lv_obj_t* lbl_cur_vis = nullptr;  static lv_obj_t* lbl_cur_pres = nullptr;

    static void build_tab_current(lv_obj_t* parent) {
        lv_obj_set_style_pad_all(parent, 2, 0);

        lv_obj_t* top_deck = lv_obj_create(parent);
        lv_obj_set_size(top_deck, lv_pct(100), 50); 
        lv_obj_align(top_deck, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_bg_color(top_deck, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_width(top_deck, 0, 0);
        lv_obj_set_scrollable(top_deck, false);

        // Icon and Temp moved further to the right
        img_cur_icon = lv_image_create(top_deck);
        lv_obj_set_size(img_cur_icon, 36, 36);  // one 4 KB LittleFS block per icon (png_to_bin_lvgl9.py)
        lv_obj_align(img_cur_icon, LV_ALIGN_LEFT_MID, 27, 0);  // same centre as the earlier 40 x 40

        lbl_cur_temp = lv_label_create(top_deck);
        lv_obj_set_style_text_font(lbl_cur_temp, &font_jetbrains_24, 0);
        lv_obj_set_style_text_color(lbl_cur_temp, theme_color(COLOR_TEXT_MAIN), 0); 
        lv_label_set_text(lbl_cur_temp, "--");
        lv_obj_align(lbl_cur_temp, LV_ALIGN_LEFT_MID, 75, 0); 

        // Superscript degree utilizing the robust 14pt font
        lbl_cur_tunit = lv_label_create(top_deck);
        lv_label_set_text(lbl_cur_tunit, units::temp_unit(config::get().unit_temp));
        lv_obj_set_style_text_font(lbl_cur_tunit, &font_jetbrains_14, 0);
        lv_obj_set_style_text_color(lbl_cur_tunit, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_align_to(lbl_cur_tunit, lbl_cur_temp, LV_ALIGN_OUT_RIGHT_TOP, 2, 2);

        lv_obj_t* text_stack = lv_obj_create(top_deck);
        lv_obj_set_size(text_stack, 180, 46);
        lv_obj_align(text_stack, LV_ALIGN_RIGHT_MID, 0, 0); 
        lv_obj_set_style_bg_opa(text_stack, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(text_stack, 0, 0);
        lv_obj_set_style_pad_all(text_stack, 0, 0);
        lv_obj_set_flex_flow(text_stack, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(text_stack, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
        lv_obj_set_scrollable(text_stack, false);

        lbl_cur_desc = lv_label_create(text_stack);
        lv_obj_set_style_text_font(lbl_cur_desc, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(lbl_cur_desc, theme_color(COLOR_ACCENT_PRIMARY), 0);
        // Long descriptions ("thunderstorm with heavy rain") end in dots before the temperature (fit_text_stack).
        lv_obj_set_size(lbl_cur_desc, 180, lv_font_get_line_height(&font_atkinson_14));  // one line: dots, no wrap
        lv_obj_set_style_text_align(lbl_cur_desc, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(lbl_cur_desc, LV_LABEL_LONG_DOT);
        lv_label_set_text(lbl_cur_desc, "Connecting...");

        lbl_cur_loc = lv_label_create(text_stack);
        lv_obj_set_style_text_font(lbl_cur_loc, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_cur_loc, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_set_size(lbl_cur_loc, 180, lv_font_get_line_height(&font_jetbrains_10));  // one line: dots, no wrap
        lv_obj_set_style_text_align(lbl_cur_loc, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(lbl_cur_loc, LV_LABEL_LONG_DOT);
        lv_label_set_text(lbl_cur_loc, "---");

        int q_w = (SCREEN_W - 12) / 2;
        int q_h = 42;

        // Grid Values now use 14pt so they fit beautifully inside the boxes
        lv_obj_t* q1 = create_grid_card(parent, "SUNRISE", &lbl_cur_sr, &font_jetbrains_14);
        lv_obj_set_size(q1, q_w, q_h); lv_obj_align(q1, LV_ALIGN_TOP_LEFT, 2, 54);

        lv_obj_t* q2 = create_grid_card(parent, "SUNSET", &lbl_cur_ss, &font_jetbrains_14);
        lv_obj_set_size(q2, q_w, q_h); lv_obj_align(q2, LV_ALIGN_TOP_RIGHT, -2, 54);

        lv_obj_t* q3 = create_grid_card(parent, "WIND", &lbl_cur_wind, &font_jetbrains_14); 
        lv_obj_set_size(q3, q_w, q_h); lv_obj_align(q3, LV_ALIGN_TOP_LEFT, 2, 100);

        lv_obj_t* q4 = create_grid_card(parent, "CLOUD COVER", &lbl_cur_cloud, &font_jetbrains_14);
        lv_obj_set_size(q4, q_w, q_h); lv_obj_align(q4, LV_ALIGN_TOP_RIGHT, -2, 100);

        lv_obj_t* q5 = create_grid_card(parent, "VISIBILITY", &lbl_cur_vis, &font_jetbrains_14);
        lv_obj_set_size(q5, q_w, q_h); lv_obj_align(q5, LV_ALIGN_TOP_LEFT, 2, 146);

        lv_obj_t* q6 = create_grid_card(parent, "PRESSURE", &lbl_cur_pres, &font_jetbrains_14);
        lv_obj_set_size(q6, q_w - (SCREEN_W - CONTENT_RIGHT), q_h);  // ends before the corner (corner.h)
        lv_obj_align(q6, LV_ALIGN_TOP_LEFT, SCREEN_W - 2 - q_w, 146);
    }

    // --- Tab 3 Layout (3A - Fast Zebra List) ---
    static lv_obj_t* forecast_scroll_container = nullptr;
    
    struct DynForecastRow {
        lv_obj_t* base_row = nullptr;
        lv_obj_t* lbl_time;
        lv_obj_t* lbl_temp;
        lv_obj_t* lbl_rain;
        lv_obj_t* lbl_wind;
    };
    static DynForecastRow dyn_rows[8];

    static void build_tab_forecast(lv_obj_t* parent) {
        lv_obj_set_style_pad_all(parent, 2, 0);

        forecast_scroll_container = lv_obj_create(parent);
        lv_obj_set_size(forecast_scroll_container, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_opa(forecast_scroll_container, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(forecast_scroll_container, 0, 0);
        lv_obj_set_style_pad_all(forecast_scroll_container, 2, 0);
        lv_obj_set_flex_flow(forecast_scroll_container, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(forecast_scroll_container, 4, 0);
        lv_obj_set_scrollable(forecast_scroll_container, true);

        for (int i = 0; i < 8; i++) {
            lv_obj_t* row = lv_obj_create(forecast_scroll_container);
            lv_obj_set_size(row, lv_pct(100), 34);
            lv_obj_set_style_bg_color(row, i % 2 == 0 ? theme_color(COLOR_BG_PANEL) : theme_color(COLOR_BG_SUNKEN), 0);
            lv_obj_set_style_border_color(row, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(row, 1, 0);
            lv_obj_set_style_radius(row, 6, 0); 
            lv_obj_set_style_pad_all(row, 0, 0);
            lv_obj_set_scrollable(row, false);
            lv_obj_set_hidden(row, true);
            dyn_rows[i].base_row = row;

            dyn_rows[i].lbl_time = lv_label_create(row);
            lv_obj_set_style_text_font(dyn_rows[i].lbl_time, &font_jetbrains_14, 0);
            lv_obj_set_style_text_color(dyn_rows[i].lbl_time, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_obj_align(dyn_rows[i].lbl_time, LV_ALIGN_LEFT_MID, 10, 0);

            dyn_rows[i].lbl_temp = lv_label_create(row);
            lv_obj_set_style_text_font(dyn_rows[i].lbl_temp, &font_jetbrains_14, 0);
            lv_obj_set_style_text_color(dyn_rows[i].lbl_temp, theme_color(COLOR_TEXT_MAIN), 0);  // was unset: dark grey
            lv_obj_align(dyn_rows[i].lbl_temp, LV_ALIGN_LEFT_MID, 75, 0); // Temp position

            dyn_rows[i].lbl_rain = lv_label_create(row);
            lv_obj_set_style_text_font(dyn_rows[i].lbl_rain, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(dyn_rows[i].lbl_rain, theme_color(COLOR_TEXT_MUTED), 0);
            lv_obj_align(dyn_rows[i].lbl_rain, LV_ALIGN_LEFT_MID, 135, 0); // Shifted Left

            dyn_rows[i].lbl_wind = lv_label_create(row);
            lv_obj_set_style_text_font(dyn_rows[i].lbl_wind, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(dyn_rows[i].lbl_wind, theme_color(COLOR_TEXT_MUTED), 0);
            lv_obj_align(dyn_rows[i].lbl_wind, LV_ALIGN_LEFT_MID, 215, 0); // Shifted Left & anchored left
        }
    }

    // "now", "4m", "2h": compact ages for the NEARBY table.
    static void short_age(uint32_t age_s, char* out, size_t len) {
        if (age_s == UINT32_MAX) snprintf(out, len, "--");
        else if (age_s < 60) snprintf(out, len, "now");
        else if (age_s < 3600) snprintf(out, len, "%um", (unsigned)(age_s / 60));
        else snprintf(out, len, "%uh", (unsigned)(age_s / 3600));
    }

    // Laid out like the list screens (DX, POTA, APRS; owner 2026-12-03, approved mockup): a header bar with
    // the column titles, rows in alternating colours, a footer bar.
    static constexpr int NB_ROWS = 6;  // sensor, online, 4 APRS stations
    static lv_obj_t* nb_row[NB_ROWS] = {};
    static lv_obj_t* nb_row_lbl[NB_ROWS] = {};

    static lv_obj_t* nb_bar(lv_obj_t* parent, int h, lv_border_side_t side) {
        lv_obj_t* o = lv_obj_create(parent);
        lv_obj_set_size(o, SCREEN_W, h);
        lv_obj_set_style_bg_color(o, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_side(o, side, 0);
        lv_obj_set_style_border_color(o, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(o, 1, 0);
        lv_obj_set_style_radius(o, 0, 0);
        lv_obj_set_style_pad_all(o, 0, 0);
        lv_obj_set_scrollable(o, false);
        return o;
    }

    static void build_tab_nearby(lv_obj_t* tab) {
        lv_obj_set_style_pad_all(tab, 0, 0);
        lv_obj_set_scrollable(tab, false);
        lv_obj_t* head = nb_bar(tab, 30, LV_BORDER_SIDE_BOTTOM);
        lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 0);
        lbl_nb_head = lv_label_create(head);
        lv_obj_set_style_text_font(lbl_nb_head, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_nb_head, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(lbl_nb_head, LV_ALIGN_LEFT_MID, 6, 0);
        lv_label_set_text(lbl_nb_head, "");

        for (int i = 0; i < NB_ROWS; i++) {
            lv_obj_t* r = lv_obj_create(tab);
            lv_obj_set_size(r, SCREEN_W, 21);
            lv_obj_set_pos(r, 0, 31 + i * 22);
            lv_obj_set_style_bg_color(r, theme_color(i % 2 == 0 ? COLOR_BG_PANEL : COLOR_BG_APP), 0);
            lv_obj_set_style_border_width(r, 0, 0);
            lv_obj_set_style_radius(r, 0, 0);
            lv_obj_set_style_pad_all(r, 0, 0);
            lv_obj_set_scrollable(r, false);
            lv_obj_set_hidden(r, true);
            nb_row[i] = r;
            nb_row_lbl[i] = lv_label_create(r);
            lv_obj_set_style_text_font(nb_row_lbl[i], &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(nb_row_lbl[i], theme_color(COLOR_TEXT_MAIN), 0);
            lv_obj_set_width(nb_row_lbl[i], SCREEN_W - 6);
            lv_label_set_long_mode(nb_row_lbl[i], LV_LABEL_LONG_CLIP);
            lv_obj_align(nb_row_lbl[i], LV_ALIGN_LEFT_MID, 6, 0);
        }

        lv_obj_t* foot = nb_bar(tab, 24, LV_BORDER_SIDE_TOP);
        lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, 0);
        lbl_nb_note = lv_label_create(foot);  // ends before the corner (corner.h)
        lv_obj_set_style_text_font(lbl_nb_note, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_nb_note, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_set_size(lbl_nb_note, CONTENT_RIGHT - 8, 12);
        lv_label_set_long_mode(lbl_nb_note, LV_LABEL_LONG_DOT);
        lv_obj_align(lbl_nb_note, LV_ALIGN_LEFT_MID, 8, 0);
        lv_label_set_text(lbl_nb_note, "Pressure at sea level");
        lbl_nb_rows = nb_row_lbl[0];  // "built" marker for update_nearby()
    }

    // The table: the sensor, the online weather, then the nearest APRS weather stations.
    static void update_nearby() {
        if (!lbl_nb_rows) return;
        const config::Config& c = config::get();
        char l1[64], l2[64];
        services::wx_nearby_header(c.unit_temp, c.unit_pres, c.unit_wind, c.unit_dist, l1, sizeof(l1), l2, sizeof(l2));
        char head[132];
        snprintf(head, sizeof(head), "%s\n%s", l1, l2);
        lv_label_set_text(lbl_nb_head, head);

        char row[64], age[12];  // the longest age, "4294967295h", fits
        int n = 0;
        auto add = [&](const char* line) {
            if (n >= NB_ROWS) return;
            lv_label_set_text(nb_row_lbl[n], line);
            lv_obj_set_hidden(nb_row[n], false);
            n++;
        };

        if (sensor_is_online()) {  // no row without a sensor (hw/inventory)
            services::aprs::Weather s{};
            s.has_temp = s.has_hum = true;
            s.temp_c = sensor_get_temp();
            s.humidity = (int)lroundf(sensor_get_humidity());
            // Sea-level pressure from the station's altitude (Altitude setting), like the APRS and online reports.
            float alt_m;
            if (services::weather_manager::station_altitude_m(alt_m)) {
                s.press_hpa = units::sea_level_hpa(sensor_get_pressure(), alt_m, s.temp_c);
                s.has_press = !isnan(s.press_hpa) && s.press_hpa > 100.0f;
            }
            services::wx_nearby_row("Sensor", s, "now", -1, c.unit_temp, c.unit_pres, c.unit_wind, c.unit_dist, row, sizeof(row));
            add(row);
        }

        const auto& cur = services::weather_manager::get_current();
        services::aprs::Weather o{};
        if (cur.valid) {
            o.has_temp = o.has_hum = o.has_press = o.has_wind = true;
            o.temp_c = cur.temp;
            o.humidity = cur.humidity;
            o.press_hpa = cur.pressure;  // OpenWeather's pressure is at sea level
            o.wind_ms = cur.wind_speed;
            o.wind_dir = cur.wind_deg;
        }
        short_age(cur.valid ? services::fresh::age_s(services::fresh::WEATHER) : UINT32_MAX, age, sizeof(age));
        services::wx_nearby_row("Online", o, age, -1, c.unit_temp, c.unit_pres, c.unit_wind, c.unit_dist, row, sizeof(row));
        add(row);

        if (!c.aprs_enabled) {
            add("Switch APRS on to compare nearby stations");
        } else {
            services::AprsWeatherReport wx[4];
            const size_t k = services::AprsManager::weather_reports(wx, 4);
            if (k == 0) add("No APRS weather station heard yet");
            for (size_t i = 0; i < k; i++) {
                char from[12];
                if (privacy::HIDE_POSITIONS) snprintf(from, sizeof(from), "APRS %u", (unsigned)(i + 1));  // screenshots
                short_age((millis() - wx[i].heard_millis) / 1000, age, sizeof(age));
                services::wx_nearby_row(privacy::HIDE_POSITIONS ? from : wx[i].callsign, wx[i].wx, age,
                                        privacy::HIDE_POSITIONS ? -1 : (int)lroundf(wx[i].distance_km), c.unit_temp,
                                        c.unit_pres, c.unit_wind, c.unit_dist, row, sizeof(row));
                add(row);
            }
        }
        for (int i = n; i < NB_ROWS; i++) lv_obj_set_hidden(nb_row[i], true);
    }

    void weather_open_tab(int tab) { open_tab = tab; }

    // Only the tab on screen has its widgets: all four together reached 41.8 of LVGL's 44.7 KB and a tab
    // switch ran the pool out (2026-12-03, the owner's CYD restarted). Its labels' pointers go with it.
    static lv_obj_t* tabs[4] = {};
    static int built_tab = -1;

    static void forget_tab(int i) {
        if (i == 0) {
            lbl_loc_temp = lbl_unit_temp = lbl_loc_hum = lbl_unit_hum = lbl_loc_pres = lbl_unit_pres = nullptr;
            lbl_loc_dew = lbl_unit_dew = lbl_loc_alt = lbl_no_sensor = nullptr;
            pres_inhg_applied = -1;
        } else if (i == 1) {
            img_cur_icon = lbl_cur_temp = lbl_cur_tunit = lbl_cur_desc = lbl_cur_loc = nullptr;
            lbl_cur_sr = lbl_cur_ss = lbl_cur_wind = lbl_cur_cloud = lbl_cur_vis = lbl_cur_pres = nullptr;
        } else if (i == 2) {
            forecast_scroll_container = nullptr;
            for (int r = 0; r < 8; r++) dyn_rows[r].base_row = nullptr;
            fc_12h_applied = -1;
        } else {
            lbl_nb_head = lbl_nb_rows = lbl_nb_note = nullptr;
            for (int r = 0; r < NB_ROWS; r++) nb_row[r] = nb_row_lbl[r] = nullptr;
        }
    }

    static void show_tab_content(int i) {
        if (i < 0 || i > 3 || i == built_tab) return;
        if (built_tab >= 0) {
            lv_obj_clean(tabs[built_tab]);
            forget_tab(built_tab);
        }
        built_tab = i;
        if (i == 0) build_tab_sensors(tabs[0]);
        else if (i == 1) build_tab_current(tabs[1]);
        else if (i == 2) build_tab_forecast(tabs[2]);
        else build_tab_nearby(tabs[3]);
        weather_update_data();  // fill it now, not on the next tick
        if (i == 3) update_nearby();  // its own 2 s pace would leave it empty until then
    }

    void draw_weather_page(lv_obj_t* parent) {
        scr = lv_obj_create(parent);
        lv_obj_set_size(scr, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_color(scr, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(scr, 0, 0);
        lv_obj_set_style_pad_all(scr, 0, 0);
        lv_obj_set_scrollable(scr, false);

        tabview = lv_tabview_create(scr);
        lv_tabview_set_tab_bar_position(tabview, LV_DIR_TOP);
        lv_tabview_set_tab_bar_size(tabview, 24);

        // Force all tabview backgrounds to match the theme color seamlessly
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

        lv_obj_t* t1 = lv_tabview_add_tab(tabview, "LOCAL");
        lv_obj_t* t2 = lv_tabview_add_tab(tabview, "ONLINE");  // was OPENWEATHER: four tabs of 80 px (v0.3.3)
        lv_obj_t* t3 = lv_tabview_add_tab(tabview, "FORECAST");
        lv_obj_t* t4 = lv_tabview_add_tab(tabview, "NEARBY");

        // Force the page containers to also be seamless
        lv_obj_set_style_bg_color(t1, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_bg_color(t2, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_bg_color(t3, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_bg_color(t4, theme_color(COLOR_BG_APP), 0);

        tabs[0] = t1;
        tabs[1] = t2;
        tabs[2] = t3;
        tabs[3] = t4;
        built_tab = -1;
        if (open_tab >= 0) {  // e.g. the thunderstorm icon opens ONLINE
            lv_tabview_set_active(tabview, (uint32_t)open_tab, LV_ANIM_OFF);
            open_tab = -1;
        }
        show_tab_content((int)lv_tabview_get_tab_active(tabview));
        lv_obj_add_event_cb(tabview, [](lv_event_t*) { show_tab_content((int)lv_tabview_get_tab_active(tabview)); }, LV_EVENT_VALUE_CHANGED, NULL);

        lv_obj_add_event_cb(scr, [](lv_event_t* e) {
            if (wx_timer) { lv_timer_delete(wx_timer); wx_timer = nullptr; }
            scr = nullptr;
            for (int i = 0; i < 4; i++) forget_tab(i);
            built_tab = -1;
        }, LV_EVENT_DELETE, NULL);

        wx_timer = lv_timer_create([](lv_timer_t* t){ weather_update_data(); }, 250, NULL);
        // weather_update_data();
    }

    void weather_update_data() {
        if (!scr) return;
        char buf[64];

        // NEARBY: every 2 s while it is the open tab.
        static uint32_t nearby_at = 0;
        if (tabview && lv_tabview_get_tab_active(tabview) == 3 && millis() - nearby_at > 2000) {
            nearby_at = millis();
            update_nearby();
        }

        // 1. Tab 1: Local Calculations. Readings are metric; units:: converts for display (#25).
        const config::Config& cfg = config::get();
        float t = sensor_get_temp(); float h = sensor_get_humidity(); float p = sensor_get_pressure();

        const bool online = sensor_is_online();  // review 5.1: show "--" instead of a fake 0
        if (lbl_no_sensor && lv_obj_is_hidden(lbl_no_sensor) == !online) {  // the tiles or the message
            lv_obj_set_hidden(lbl_no_sensor, online);
            for (lv_obj_t* l : {lbl_loc_temp, lbl_loc_hum, lbl_loc_pres, lbl_loc_dew, lbl_loc_alt}) {
                if (l) lv_obj_set_hidden(lv_obj_get_parent(l), !online);
            }
        }
        if (lbl_loc_temp) {
            units::fmt_temp(buf, sizeof(buf), cfg.unit_temp, online ? t : NAN, 1);
            lv_label_set_text(lbl_loc_temp, buf);
        }
        if (lbl_loc_hum)  { if (online) snprintf(buf, sizeof(buf), "%.0f %%", h); else snprintf(buf, sizeof(buf), "-- %%");  lv_label_set_text(lbl_loc_hum, buf);  lv_label_set_text(lbl_unit_hum, "%"); }
        if (lbl_loc_pres) {
            units::fmt_pres(buf, sizeof(buf), cfg.unit_pres, online ? p : NAN);
            lv_label_set_text(lbl_loc_pres, buf);
            lv_label_set_text(lbl_unit_pres, units::pres_unit(cfg.unit_pres));
            // "29.92 inHg" is 144 px of the card's 146: centred, without the unit offset.
            const int8_t inhg = cfg.unit_pres == config::PRES_INHG ? 1 : 0;
            if (inhg != pres_inhg_applied) {
                lv_obj_align(lbl_loc_pres, LV_ALIGN_BOTTOM_MID, inhg ? 0 : -10, -2);
                pres_inhg_applied = inhg;
            }
        }
        if (lbl_loc_dew) {
            units::fmt_temp(buf, sizeof(buf), cfg.unit_temp, online ? t - ((100.0f - h) / 5.0f) : NAN, 1);
            lv_label_set_text(lbl_loc_dew, buf);
        }

        if (lbl_loc_alt) {
            float alt_m;
            if (services::weather_manager::station_altitude_m(alt_m)) {  // the Altitude setting
                snprintf(buf, sizeof(buf), "ALTITUDE: %.0f m / %.0f ft", alt_m, alt_m * 3.28084f);
                lv_label_set_text(lbl_loc_alt, buf);
            } else if (p > 100.0f) {  // estimated from the pressure against the standard 1013.25 hPa
                alt_m = 44330.0f * (1.0f - powf((p / 1013.25f), 0.1903f));
                snprintf(buf, sizeof(buf), "EST. ALTITUDE: %.0f m / %.0f ft", alt_m, alt_m * 3.28084f);
                lv_label_set_text(lbl_loc_alt, buf);
            }
        }

        // 2. Tab 2: Live Regional
        const auto& cur = services::weather_manager::get_current();
        int32_t desc_w = 180;  // the room right of the temperature (fit_text_stack)
        if (cur.valid) {
            if (lbl_cur_temp) {
                // The number and its superscript unit are two labels: re-place the unit when the
                // number's width changes ("9" / "104").
                units::fmt_temp(buf, sizeof(buf), cfg.unit_temp, cur.temp, 0);
                const char* unit = units::temp_unit(cfg.unit_temp);
                buf[strlen(buf) - strlen(unit)] = '\0';
                if (strcmp(lv_label_get_text(lbl_cur_temp), buf) != 0 || strcmp(lv_label_get_text(lbl_cur_tunit), unit) != 0) {
                    lv_label_set_text(lbl_cur_temp, buf);
                    lv_label_set_text(lbl_cur_tunit, unit);
                    lv_obj_update_layout(lbl_cur_temp);
                    lv_obj_align_to(lbl_cur_tunit, lbl_cur_temp, LV_ALIGN_OUT_RIGHT_TOP, 2, 2);
                }
                desc_w = fit_text_stack();
            }
            if (lbl_cur_desc) {
                // A thunderstorm alert replaces the description (owner 2026-12-03; the page has no free footer).
                const auto storm = services::storm_alert::state();
                if (storm == services::storm::State::None) {
                    lv_label_set_text(lbl_cur_desc, cur.description);
                    lv_obj_set_style_text_color(lbl_cur_desc, theme_color(COLOR_ACCENT_PRIMARY), 0);
                } else {
                    char st[40] = "THUNDERSTORM now";
                    if (storm == services::storm::State::Soon) {
                        char hhmm[12];
                        format_local_time(services::storm_alert::expected_utc(), hhmm, sizeof(hhmm));
                        if (char* sp = strchr(hhmm, ' ')) *sp = '\0';  // no AM/PM (within 3 h; as the status bar)
                        snprintf(st, sizeof(st), "THUNDERSTORM by %s", hhmm);
                        lv_point_t size;
                        lv_text_get_size(&size, st, &font_atkinson_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                        if (size.x > desc_w) {
                            snprintf(st, sizeof(st), "STORM by %s", hhmm);  // a wide temperature ("104°F"): keep the time
                        }
                    }
                    lv_label_set_text(lbl_cur_desc, st);
                    lv_obj_set_style_text_color(lbl_cur_desc, theme_color(COLOR_STATUS_WARN), 0);
                }
            }
            if (lbl_cur_loc) {
                char age[32], line[sizeof(cur.location) + sizeof(age) + 24];
                const bool stale = fresh_text(age, sizeof(age), services::fresh::WEATHER);
                if (!cur.location[0])  // Open-Meteo: no place name; its name is the credit its licence asks for
                    snprintf(line, sizeof(line), "%s, %s", services::weather_manager::source_name(), age);
                else
                    snprintf(line, sizeof(line), "%s - %s", cur.location, age);
                lv_label_set_text(lbl_cur_loc, line);
                lv_obj_set_style_text_color(lbl_cur_loc, theme_color(stale ? COLOR_STATUS_WARN : COLOR_TEXT_MUTED), 0);
            }

            if (lbl_cur_sr) { format_local_time(cur.sunrise, buf, sizeof(buf)); lv_label_set_text(lbl_cur_sr, buf); }
            if (lbl_cur_ss) { format_local_time(cur.sunset, buf, sizeof(buf)); lv_label_set_text(lbl_cur_ss, buf); }

            if (lbl_cur_wind) {
                const size_t n = units::fmt_wind(buf, sizeof(buf), cfg.unit_wind, cur.wind_speed, 1);
                snprintf(buf + n, sizeof(buf) - n, " %s", geo::compass16(cur.wind_deg));
                lv_label_set_text(lbl_cur_wind, buf);
            }
            if (lbl_cur_cloud) { snprintf(buf, sizeof(buf), "%d%%", cur.clouds); lv_label_set_text(lbl_cur_cloud, buf); }
            if (lbl_cur_vis) {
                units::fmt_dist(buf, sizeof(buf), cfg.unit_dist, (float)cur.visibility / 1000.0f);
                lv_label_set_text(lbl_cur_vis, buf);
            }
            if (lbl_cur_pres) {
                // This card ends before the corner (76 px inside): "29.92 in", the US Weather
                // Service's short form, instead of "29.92 inHg" (84 px).
                const size_t n = units::fmt_pres(buf, sizeof(buf), cfg.unit_pres, cur.pressure);
                if (cfg.unit_pres == config::PRES_INHG && n > 2) buf[n - 2] = '\0';
                lv_label_set_text(lbl_cur_pres, buf);
            }

            if (img_cur_icon && lv_image_get_src(img_cur_icon) == nullptr) {
                snprintf(buf, sizeof(buf), "L:/img/%s_36x36.bin", cur.icon);
                lv_image_set_src(img_cur_icon, buf);
            }
        }

        // 3. Tab 3: Forecast List 
        const auto& fore = services::weather_manager::get_forecast();
        uint8_t enabled_mask = config::get().forecast_slots;

        // "11:30 PM" is 67 px from x 10: the temperatures move right in 12-hour mode.
        const int8_t h12 = cfg.clock_12h ? 1 : 0;
        const bool move_temps = h12 != fc_12h_applied;
        if (fore.valid && forecast_scroll_container) {
            for (int i = 0; i < 8; i++) {
                bool is_enabled = (enabled_mask & (1 << i));
                if (dyn_rows[i].base_row) {
                    if (move_temps) lv_obj_align(dyn_rows[i].lbl_temp, LV_ALIGN_LEFT_MID, h12 ? 85 : 75, 0);
                    if (!is_enabled) {
                        lv_obj_set_hidden(dyn_rows[i].base_row, true);
                        continue;
                    }
                    lv_obj_set_hidden(dyn_rows[i].base_row, false);

                    units::fmt_temp(buf, sizeof(buf), cfg.unit_temp, fore.blocks[i].temp, 0);
                    lv_label_set_text(dyn_rows[i].lbl_temp, buf);

                    snprintf(buf, sizeof(buf), "%s %d%%", LV_SYMBOL_TINT, fore.blocks[i].pop);
                    lv_label_set_text(dyn_rows[i].lbl_rain, buf);

                    buf[0] = '~';
                    buf[1] = ' ';
                    units::fmt_wind(buf + 2, sizeof(buf) - 2, cfg.unit_wind, fore.blocks[i].wind_speed, 0);
                    lv_label_set_text(dyn_rows[i].lbl_wind, buf);

                    format_local_time(fore.blocks[i].dt, buf, sizeof(buf));
                    lv_label_set_text(dyn_rows[i].lbl_time, buf);
                }
            }
            fc_12h_applied = h12;  // every row (hidden ones too) was moved above
        }
    }

} // namespace ui
