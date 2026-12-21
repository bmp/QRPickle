#include "status_panel.h"
#include "ui.h"
#include "msg_box.h"
#include "theme.h"
#include "fonts.h"
#include "layout.h"
#include "privacy.h"
#include "screen_cycle.h"
#include "../config/config.h"
#include "../services/display_manager.h"
#include "../services/power_save.h"
#include "../core/web_files.h"
#include <WiFi.h>
#include <stdio.h>

namespace ui {

    static StatusBarCallbacks callbacks;
    static lv_obj_t* panel = nullptr;  // one at a time
    static lv_obj_t* cycle_value = nullptr;
    static lv_obj_t* cycle_action = nullptr;

    static constexpr int ROW_H = 32, ICON_W = 26, BTN_H = 24;

    // The owner's choice, not the 2-minute pause every touch makes (opening this panel is a touch).
    static void cycle_text(char* buf, size_t len, const char** action) {
        if (cycle::paused_by_user()) {
            snprintf(buf, len, "%s", "paused");
            *action = "Resume";
        } else {
            snprintf(buf, len, "on, every %u s", (unsigned)config::get().cycle_seconds);
            *action = "Pause";
        }
    }

    // Closes the panel (after this event) and runs `go`: a row's or the footer's way on.
    // Only once: a second tap before LVGL deletes the panel would delete the freed overlay again.
    static bool closing = false;
    static void close_then(void (*go)()) {
        if (closing) return;
        if (panel) {
            closing = true;
            lv_msgbox_close_async(panel);
        }
        if (go) go();
    }

    // One row: an icon, a muted key over a value, and on the right an optional button.
    static lv_obj_t* add_row(lv_obj_t* parent, const char* icon, ThemeToken icon_col, const char* key, const char* value,
                             ThemeToken value_col, const char* action, lv_event_cb_t cb, lv_obj_t** action_label = nullptr) {
        lv_obj_t* row = lv_obj_create(parent);
        lv_obj_set_size(row, lv_pct(100), ROW_H);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_set_style_bg_opa(row, 0, 0);
        lv_obj_set_style_radius(row, 0, 0);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(row, theme_color(COLOR_BORDER), 0);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, false);

        lv_obj_t* i = lv_label_create(row);
        lv_label_set_text(i, icon);
        lv_obj_set_style_text_color(i, theme_color(icon_col), 0);
        lv_obj_align(i, LV_ALIGN_LEFT_MID, 2, 0);

        lv_obj_t* k = lv_label_create(row);
        lv_obj_set_style_text_font(k, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(k, theme_color(COLOR_TEXT_MUTED), 0);
        lv_label_set_text(k, key);
        lv_obj_set_pos(k, ICON_W, 1);

        int value_w = 230;
        if (action) {
            lv_obj_t* b = lv_button_create(row);
            lv_obj_set_height(b, BTN_H);
            lv_obj_set_style_pad_hor(b, 8, 0);
            lv_obj_set_style_pad_ver(b, 0, 0);
            lv_obj_set_style_radius(b, 4, 0);
            lv_obj_set_style_shadow_width(b, 0, 0);
            lv_obj_set_style_bg_color(b, theme_color(COLOR_BG_BUTTON), 0);  // neutral button (UI_GUIDE "Themes")
            lv_obj_set_style_border_color(b, theme_color(COLOR_BORDER), 0);
            lv_obj_set_style_border_width(b, 1, 0);
            lv_obj_align(b, LV_ALIGN_RIGHT_MID, 0, 0);
            lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
            lv_obj_t* bl = lv_label_create(b);
            lv_obj_set_style_text_font(bl, &font_atkinson_14, 0);
            lv_obj_set_style_text_color(bl, theme_color(COLOR_TEXT_MAIN), 0);
            lv_label_set_text(bl, action);
            lv_obj_center(bl);
            if (action_label) *action_label = bl;
            lv_obj_update_layout(b);
            value_w = 254 - ICON_W - lv_obj_get_width(b) - 6;
        }

        lv_obj_t* v = lv_label_create(row);
        lv_obj_set_style_text_font(v, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(v, theme_color(value_col), 0);
        lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
        lv_obj_set_width(v, value_w);
        lv_label_set_text(v, value);
        lv_obj_set_pos(v, ICON_W, 13);
        return v;
    }

    // The power save picker (owner 2026-12-21): a table, one row per limit and one column per level; a column's head
    // picks it. Every cell comes from power_policy.h. 316 px wide, above the home corner.
    static bool power_closing = false;  // a second tap before LVGL deletes the box would delete it twice
    static lv_obj_t* power_box = nullptr;
    static void power_pick(lv_event_t* e) {
        using services::power::Level;
        if (power_closing || !power_box) return;
        power_closing = true;
        const Level l = static_cast<Level>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
        config::mutable_get().power_level = l;
        config::save();
        services::power_save::owner_picked();  // also when it's the same level: the owner overrides the step-up
        lv_msgbox_close_async(power_box);
    }

    static void power_close(lv_event_t*) {  // guarded like power_pick: a pick's close may already be on its way
        if (power_closing || !power_box) return;
        power_closing = true;
        lv_msgbox_close_async(power_box);
    }

    static lv_obj_t* power_head(lv_obj_t* parent, const char* text, int x, int w, msg_box::Button kind, lv_event_cb_t cb,
                                void* data) {
        lv_obj_t* b = lv_button_create(parent);
        lv_obj_set_size(b, w, 24);
        lv_obj_set_pos(b, x, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_set_style_radius(b, 4, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        msg_box::style_button(b, kind);
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, data);
        lv_obj_t* t = lv_label_create(b);
        lv_obj_set_style_text_font(t, &font_atkinson_14, 0);
        lv_label_set_text(t, text);
        lv_obj_center(t);
        return b;
    }

    // One label per column, its cells one per line: a label each would be ~57 objects, enough to run LVGL's pool
    // out over Weather or Settings (review 2026-12-21).
    static void power_column(lv_obj_t* parent, const char* text, int x, int y, int w, int row_h, ThemeToken colour) {
        lv_obj_t* c = lv_label_create(parent);
        lv_obj_set_style_text_font(c, &font_atkinson_14, 0);
        lv_obj_set_style_text_line_space(c, row_h - lv_font_get_line_height(&font_atkinson_14), 0);
        lv_obj_set_style_text_color(c, theme_color(colour), 0);
        lv_label_set_long_mode(c, LV_LABEL_LONG_CLIP);
        lv_obj_set_width(c, w);
        lv_label_set_text(c, text);
        lv_obj_set_pos(c, x, y);
    }

    static void power_picker() {
        using namespace services::power;
        // The box's inside is SCREEN_W - 4 - 2 x 4 padding - 2 x 1 border = 306 px; the content's own padding is 0.
        constexpr int LABEL_W = 66, COL_W = 60, HEAD_H = 28, ROW_H = 16;
        static_assert(LABEL_W + 4 * COL_W <= SCREEN_W - 14, "the table fits the box");
        static const char* const NAMES[] = {"Off", "Saver", "Max", "Rover"};  // by stored value
        const auto& cfg = config::get();
        ui_hide_page(true);  // the Status panel showed it again on closing: no page redraw under the dimming (ui.h)
        power_box = msg_box::open(nullptr, nullptr);
        power_closing = false;
        lv_obj_set_width(power_box, SCREEN_W - 4);
        lv_obj_set_style_pad_all(power_box, 4, 0);
        lv_obj_align(power_box, LV_ALIGN_TOP_MID, 0, 2);
        lv_obj_add_event_cb(
            power_box,
            [](lv_event_t*) {
                power_box = nullptr;
                ui_hide_page(false);
            },
            LV_EVENT_DELETE, nullptr);
        lv_obj_t* content = lv_msgbox_get_content(power_box);
        lv_obj_set_style_pad_all(content, 0, 0);
        lv_obj_remove_flag(content, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t* t = lv_obj_create(content);
        lv_obj_remove_style_all(t);
        lv_obj_set_size(t, LABEL_W + 4 * COL_W, HEAD_H + ROWS * ROW_H + 26);  // + the note, 2 lines

        power_head(t, "Close", 0, LABEL_W - 6, msg_box::Button::Neutral, power_close, nullptr);
        char col[ROWS * 12];
        size_t at = 0;
        for (int r = 0; r < ROWS; r++)
            at += snprintf(col + at, sizeof(col) - at, "%s%s", r ? "\n" : "", row_label(static_cast<Row>(r)));
        power_column(t, col, 0, HEAD_H, LABEL_W, ROW_H, COLOR_TEXT_MUTED);
        for (int c = 0; c < 4; c++) {
            const Level l = PICKER[c];
            power_head(t, NAMES[l], LABEL_W + c * COL_W, COL_W - 2,
                       l == cfg.power_level ? msg_box::Button::Primary : msg_box::Button::Neutral, power_pick,
                       reinterpret_cast<void*>(static_cast<uintptr_t>(l)));
            char cell[12];
            at = 0;
            for (int r = 0; r < ROWS; r++) {
                cell_text(l, static_cast<Row>(r), cfg.power_stepup, cell, sizeof(cell));
                at += snprintf(col + at, sizeof(col) - at, "%s%s", r ? "\n" : "", cell);
            }
            power_column(t, col, LABEL_W + c * COL_W + 4, HEAD_H, COL_W - 4, ROW_H, COLOR_TEXT_MAIN);
        }
        char note[80];
        static_assert(SAVER_BELOW == 30 && MAX_BELOW == 15, "the note says 30 % and 15 %");
        snprintf(note, sizeof(note), "* while moving%s", cfg.power_stepup ? "\nLow batt.: under 15 % (Off goes to Saver under 30 %)" : "");
        lv_obj_t* n = lv_label_create(t);
        lv_obj_set_style_text_font(n, &font_atkinson_10, 0);
        lv_obj_set_style_text_color(n, theme_color(COLOR_TEXT_MUTED), 0);
        lv_label_set_text(n, note);
        lv_obj_set_pos(n, 0, HEAD_H + ROWS * ROW_H + 1);
    }

    void status_panel_open(const status::Facts& f, const StatusBarCallbacks& cb) {
        if (panel) return;
        callbacks = cb;
        ui_hide_page(true);  // only the background is redrawn under the dimming (ui.h)
        panel = msg_box::open(nullptr, nullptr);
        if (status::row_count(f) > 5) {  // tall: above the home button's corner (it is above every dialog)
            lv_obj_set_height(panel, SCREEN_H - 40);
            lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 6);
        }
        lv_obj_add_event_cb(
            panel,
            [](lv_event_t*) {
                panel = cycle_value = cycle_action = nullptr;
                closing = false;
                if (!power_box) ui_hide_page(false);  // the power table opened over it keeps the page hidden
            },
            LV_EVENT_DELETE, nullptr);
        lv_obj_t* content = lv_msgbox_get_content(panel);
        lv_obj_set_style_pad_row(content, 0, 0);
        if (status::row_count(f) > 5) {
            lv_obj_set_scroll_dir(content, LV_DIR_VER);
            lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_AUTO);
        }

        char buf[64];
        if (f.old_layout) {  // first: updates and web files can't be fixed until then; the fix is a USB install
            add_row(content, LV_SYMBOL_UPLOAD, COLOR_STATUS_WARN, "FLASH LAYOUT", "old (v0.3): install over USB once",
                    COLOR_STATUS_WARN, nullptr, nullptr);
        }
        if (f.wifi)  // "sleeps": modem sleep, from Rover or Max (power save)
            snprintf(buf, sizeof(buf), "%s   %d dBm%s", privacy::ssid(WiFi.SSID().c_str()), (int)WiFi.RSSI(),
                     WiFi.getSleep() != WIFI_PS_NONE ? "   sleeps" : "");
        else snprintf(buf, sizeof(buf), "%s", "not connected");
        add_row(content, LV_SYMBOL_WIFI, f.wifi ? COLOR_STATUS_OK : COLOR_STATUS_WARN, "WI-FI", buf,
                f.wifi ? COLOR_TEXT_MAIN : COLOR_STATUS_WARN, "Network >",
                [](lv_event_t*) { close_then(callbacks.on_network); });

        snprintf(buf, sizeof(buf), "%s%s", f.time_source ? f.time_source : "none",
                 f.time_holdover ? " (holdover)" : "");
        add_row(content, "", COLOR_TEXT_MAIN, "TIME SOURCE", buf, COLOR_TEXT_MAIN, nullptr, nullptr);

        {  // always, also without a battery monitor (owner 2026-12-17); amber when the battery stepped it up
            static const char* const LEVEL[] = {"off", "Saver", "Max", "Rover", "GPS only"};
            snprintf(buf, sizeof(buf), "%s%s", LEVEL[f.power < 5 ? f.power : 0], f.power_auto ? " (battery low)" : "");
            add_row(content, "", COLOR_TEXT_MAIN, "POWER SAVE", buf, f.power_auto ? COLOR_STATUS_WARN : COLOR_TEXT_MAIN,
                    "Change >", [](lv_event_t*) { close_then(power_picker); });
        }

        if (f.storm) {
            add_row(content, LV_SYMBOL_CHARGE, f.storm_silenced ? COLOR_TEXT_MUTED : COLOR_STATUS_WARN, "THUNDERSTORM",
                    f.storm_silenced ? "nearby (LED silenced)" : "nearby", f.storm_silenced ? COLOR_TEXT_MAIN : COLOR_STATUS_WARN,
                    "Weather >", [](lv_event_t*) { close_then(callbacks.on_storm); });
        }
        if (f.update) {
            add_row(content, LV_SYMBOL_UPLOAD, COLOR_ACCENT_PRIMARY, "UPDATE", "a newer firmware is available",
                    COLOR_ACCENT_PRIMARY, "Cloud OTA >", [](lv_event_t*) { close_then(callbacks.on_update); });
        }
        if (f.web_files_stale) {  // the fix is an upload in the web console or over USB: no button
            add_row(content, LV_SYMBOL_UPLOAD, COLOR_STATUS_WARN, "WEB FILES",
                    web_files::state() == web_files::State::NoFiles ? "missing: write littlefs.bin"
                                                                    : "older than the firmware: update littlefs.bin",
                    COLOR_STATUS_WARN, nullptr, nullptr);
        }
        if (f.cycle) {
            const char* action = "";
            cycle_text(buf, sizeof(buf), &action);
            cycle_value = add_row(
                content, LV_SYMBOL_LOOP, COLOR_TEXT_MAIN, "SCREEN CYCLING", buf, COLOR_TEXT_MAIN, action,
                [](lv_event_t*) {
                    cycle::toggle_pause();
                    if (!cycle::paused_by_user()) return close_then(nullptr);  // Resume: back to the cycling page
                    char b[48];
                    const char* a = "";
                    cycle_text(b, sizeof(b), &a);
                    if (cycle_value) lv_label_set_text(cycle_value, b);
                    if (cycle_action) lv_label_set_text(cycle_action, a);
                },
                &cycle_action);
        }

        msg_box::button(panel, "Sleep", msg_box::Button::Alert,
                        [](lv_event_t*) { close_then([]() { services::display_manager::sleep(); }); });
        msg_box::button(panel, "Settings", msg_box::Button::Neutral,
                        [](lv_event_t*) { close_then(callbacks.on_settings); });
        msg_box::button(panel, "Close", msg_box::Button::Neutral, [](lv_event_t*) { close_then(nullptr); });
    }

}  // namespace ui
