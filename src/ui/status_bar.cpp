#include "status_bar.h"
#include "screen_cycle.h"
#include "layout.h"
#include "theme.h"
#include "fonts.h"
#include "../services/display_manager.h" 
#include <lvgl.h>
#include <string.h>

namespace ui {

    static lv_obj_t* bg_panel = nullptr;
    static lv_obj_t* btn_menu = nullptr;
    static lv_obj_t* lbl_title = nullptr;
    static lv_obj_t* btn_wifi = nullptr;
    static lv_obj_t* lbl_wifi = nullptr;
    static lv_obj_t* btn_sleep = nullptr; 
    static lv_obj_t* lbl_sleep = nullptr; 
    static lv_obj_t* btn_settings = nullptr;
    static lv_obj_t* lbl_clock = nullptr;
    static lv_obj_t* lbl_update = nullptr;
    static lv_obj_t* btn_cycle = nullptr;
    static lv_obj_t* lbl_cycle = nullptr;
    static lv_obj_t* btn_storm = nullptr;
    static lv_obj_t* lbl_storm = nullptr;

    // The icons from the right, after the clock: settings, WiFi, storm, sleep, cycling, update; hidden ones
    // take no place (v0.3.3: fixed offsets left gaps, and the storm icon had to sit next to WiFi).
    static void layout_icons() {
        lv_obj_t* order[] = {btn_settings, btn_wifi, btn_storm, btn_sleep, btn_cycle, lbl_update};
        int x = -35;
        for (lv_obj_t* o : order) {
            if (!o || lv_obj_is_hidden(o)) continue;
            lv_obj_align(o, LV_ALIGN_RIGHT_MID, x, 0);
            x -= 24;
        }
    }
    static int cycle_state = 0;
    static StatusBarCallbacks callbacks;

    static void show_sleep_modal() {
        lv_obj_t * mbox = lv_msgbox_create(NULL);
        lv_msgbox_add_title(mbox, "Power Management");
        lv_msgbox_add_text(mbox, "Enter display sleep mode?");
        
        lv_obj_t * btn_ok = lv_msgbox_add_footer_button(mbox, "Sleep");
        lv_obj_t * btn_cancel = lv_msgbox_add_footer_button(mbox, "Cancel");

        // Apply active theme colors
        lv_color_t bg_col = theme_color(COLOR_BG_PANEL);
        lv_color_t text_col = theme_color(COLOR_TEXT_MAIN);
        lv_color_t border_col = theme_color(COLOR_BORDER);
        lv_color_t alert_col = theme_color(COLOR_BAND_POOR);

        // Style the main modal dialog box
        lv_obj_set_style_bg_color(mbox, bg_col, 0);
        lv_obj_set_style_border_color(mbox, border_col, 0);
        lv_obj_set_style_border_width(mbox, 1, 0);
        lv_obj_set_style_text_color(mbox, text_col, 0);

        // Darken the background screen overlay behind the dialog box
        lv_obj_t * obj_bg = lv_obj_get_parent(mbox);
        if (obj_bg) {
            lv_obj_set_style_bg_color(obj_bg, lv_color_hex(0x000000), 0);  // dimming overlay: black in every theme
            lv_obj_set_style_bg_opa(obj_bg, 180, 0);
        }

        // Style the action buttons
        if (btn_ok) {
            lv_obj_set_style_bg_color(btn_ok, alert_col, 0); // Red "Sleep" button
            lv_obj_set_style_text_color(btn_ok, theme_color(COLOR_TEXT_ON_ALERT), 0);
        }
        if (btn_cancel) {
            lv_obj_set_style_bg_color(btn_cancel, border_col, 0); // Neutral "Cancel" button
            lv_obj_set_style_text_color(btn_cancel, text_col, 0);
        }
        
        lv_obj_add_event_cb(btn_ok, [](lv_event_t * e) {
            lv_obj_t * m = (lv_obj_t *)lv_event_get_user_data(e);
            lv_msgbox_close(m);
            services::display_manager::sleep();
        }, LV_EVENT_CLICKED, mbox);
        
        lv_obj_add_event_cb(btn_cancel, [](lv_event_t * e) {
            lv_obj_t * m = (lv_obj_t *)lv_event_get_user_data(e);
            lv_msgbox_close(m);
        }, LV_EVENT_CLICKED, mbox);
    }

    lv_obj_t* status_bar_create(lv_obj_t* parent, StatusBarCallbacks cb) {
        callbacks = cb;

        bg_panel = lv_obj_create(parent);
        lv_obj_set_size(bg_panel, SCREEN_W, STATUS_BAR_H);
        lv_obj_align(bg_panel, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_radius(bg_panel, 0, 0);
        lv_obj_set_style_border_width(bg_panel, 0, 0);
        lv_obj_set_scrollable(bg_panel, false);

        btn_menu = lv_btn_create(bg_panel);
        lv_obj_set_size(btn_menu, 24, 24);
        lv_obj_align(btn_menu, LV_ALIGN_LEFT_MID, -10, 0);
        lv_obj_set_style_radius(btn_menu, 0, 0);
        lv_obj_add_event_cb(btn_menu, [](lv_event_t*) { if(callbacks.on_menu) callbacks.on_menu(); }, LV_EVENT_CLICKED, NULL);

        lv_obj_t* lbl_menu = lv_label_create(btn_menu);
        lv_label_set_text(lbl_menu, LV_SYMBOL_LIST);
        lv_obj_center(lbl_menu);

        lbl_title = lv_label_create(bg_panel);
        lv_obj_set_style_text_font(lbl_title, &font_atkinson_14, 0);
        lv_label_set_text(lbl_title, "Dashboard");
        lv_obj_align(lbl_title, LV_ALIGN_LEFT_MID, 20, 0);

        lbl_clock = lv_label_create(bg_panel);
        lv_obj_set_style_text_font(lbl_clock, &font_jetbrains_14, 0);
        lv_label_set_text(lbl_clock, "--:--");
        lv_obj_align(lbl_clock, LV_ALIGN_RIGHT_MID, 4, 0);

        btn_settings = lv_btn_create(bg_panel);
        lv_obj_set_size(btn_settings, 24, 24);
        lv_obj_align(btn_settings, LV_ALIGN_RIGHT_MID, -35, 0);
        lv_obj_set_style_radius(btn_settings, 0, 0);
        lv_obj_add_event_cb(btn_settings, [](lv_event_t*) { if(callbacks.on_settings) callbacks.on_settings(); }, LV_EVENT_CLICKED, NULL);

        lv_obj_t* lbl_set = lv_label_create(btn_settings);
        lv_label_set_text(lbl_set, LV_SYMBOL_SETTINGS);
        lv_obj_center(lbl_set);

        btn_wifi = lv_btn_create(bg_panel);
        lv_obj_set_size(btn_wifi, 24, 24);
        lv_obj_align(btn_wifi, LV_ALIGN_RIGHT_MID, -59, 0);
        lv_obj_set_style_radius(btn_wifi, 0, 0);
        lv_obj_add_event_cb(btn_wifi, [](lv_event_t*) { if(callbacks.on_network) callbacks.on_network(); }, LV_EVENT_CLICKED, NULL);

        lbl_wifi = lv_label_create(btn_wifi);
        lv_label_set_text(lbl_wifi, LV_SYMBOL_WIFI);
        lv_obj_center(lbl_wifi);

        btn_sleep = lv_btn_create(bg_panel);
        lv_obj_set_size(btn_sleep, 24, 24);
        lv_obj_align(btn_sleep, LV_ALIGN_RIGHT_MID, -83, 0);
        lv_obj_set_style_radius(btn_sleep, 0, 0);
        lv_obj_add_event_cb(btn_sleep, [](lv_event_t*) { show_sleep_modal(); }, LV_EVENT_CLICKED, NULL);

        lbl_sleep = lv_label_create(btn_sleep);
        // Replaced Power symbol with the Eye-Closed symbol for sleep/privacy mode
        lv_label_set_text(lbl_sleep, LV_SYMBOL_EYE_CLOSE);
        lv_obj_center(lbl_sleep);

        // Screen cycling: next to the sleep and WiFi icons; tap pauses/resumes (ui/screen_cycle.h).
        btn_cycle = lv_btn_create(bg_panel);
        lv_obj_set_size(btn_cycle, 24, 24);
        lv_obj_align(btn_cycle, LV_ALIGN_RIGHT_MID, -107, 0);
        lv_obj_set_style_radius(btn_cycle, 0, 0);
        lv_obj_add_event_cb(btn_cycle, [](lv_event_t*) { cycle::toggle_pause(); }, LV_EVENT_CLICKED, NULL);
        lbl_cycle = lv_label_create(btn_cycle);
        lv_label_set_text(lbl_cycle, LV_SYMBOL_LOOP);
        lv_obj_center(lbl_cycle);
        lv_obj_set_hidden(btn_cycle, true);

        lbl_update = lv_label_create(bg_panel);
        lv_label_set_text(lbl_update, LV_SYMBOL_UPLOAD); // Visual up-arrow indicator
        lv_obj_set_style_text_color(lbl_update, theme_color(COLOR_ACCENT_PRIMARY), 0);
        lv_obj_set_hidden(lbl_update, true);  // Hidden by default

        // Thunderstorm: hidden until the weather says so (services/storm_alert.h).
        btn_storm = lv_btn_create(bg_panel);
        lv_obj_set_size(btn_storm, 24, 24);
        lv_obj_set_style_radius(btn_storm, 0, 0);
        lv_obj_add_event_cb(btn_storm, [](lv_event_t*) { if (callbacks.on_storm) callbacks.on_storm(); }, LV_EVENT_CLICKED, NULL);
        lbl_storm = lv_label_create(btn_storm);
        lv_label_set_text(lbl_storm, LV_SYMBOL_CHARGE);
        lv_obj_center(lbl_storm);
        lv_obj_set_hidden(btn_storm, true);
        layout_icons();

        status_bar_refresh_theme();
        return bg_panel;
    }

    void status_bar_set_title(const char* title) {
        if (lbl_title) lv_label_set_text(lbl_title, title);
    }

    void status_bar_set_wifi(bool connected) {
        if (lbl_wifi) {
            lv_color_t color = connected ? theme_color(COLOR_BAND_GOOD) : theme_color(COLOR_TEXT_MUTED);
            lv_obj_set_style_text_color(lbl_wifi, color, 0);
        }
    }

    void status_bar_set_clock(const char* time_str) {
        if (lbl_clock) lv_label_set_text(lbl_clock, time_str);
    }

    void status_bar_set_update_available(bool available) {
        if (lbl_update && lv_obj_is_hidden(lbl_update) == available) {
            lv_obj_set_hidden(lbl_update, !available);
            layout_icons();
        }
    }

    void status_bar_set_storm(bool shown, bool silenced) {
        if (!btn_storm) return;
        lv_obj_set_style_text_color(lbl_storm, theme_color(silenced ? COLOR_TEXT_MUTED : COLOR_STATUS_WARN), 0);
        if (lv_obj_is_hidden(btn_storm) == shown) {
            lv_obj_set_hidden(btn_storm, !shown);
            layout_icons();
        }
    }

    void status_bar_refresh_theme() {
        if (!bg_panel) return;

        lv_color_t bg_col = theme_color(COLOR_BG_PANEL);
        lv_color_t border_col = theme_color(COLOR_BORDER);
        lv_color_t text_col = theme_color(COLOR_TEXT_MAIN);

        lv_obj_set_style_bg_color(bg_panel, bg_col, 0);
        lv_obj_set_style_border_color(bg_panel, border_col, 0);

        if (btn_menu) lv_obj_set_style_bg_color(btn_menu, bg_col, 0);
        if (btn_settings) lv_obj_set_style_bg_color(btn_settings, bg_col, 0);
        if (btn_wifi) lv_obj_set_style_bg_color(btn_wifi, bg_col, 0);
        if (btn_sleep) lv_obj_set_style_bg_color(btn_sleep, bg_col, 0);
        if (btn_cycle) lv_obj_set_style_bg_color(btn_cycle, bg_col, 0);
        if (btn_storm) lv_obj_set_style_bg_color(btn_storm, bg_col, 0);
        status_bar_set_cycle(cycle_state);

        if (lbl_title) lv_obj_set_style_text_color(lbl_title, text_col, 0);
        if (lbl_clock) lv_obj_set_style_text_color(lbl_clock, text_col, 0);

        lv_obj_t* lbl_menu = lv_obj_get_child(btn_menu, 0);
        if (lbl_menu) lv_obj_set_style_text_color(lbl_menu, text_col, 0);

        lv_obj_t* lbl_set = lv_obj_get_child(btn_settings, 0);
        if (lbl_set) lv_obj_set_style_text_color(lbl_set, text_col, 0);
        
        if (lbl_sleep) lv_obj_set_style_text_color(lbl_sleep, text_col, 0); 
    }

    void status_bar_set_cycle(int state) {
        cycle_state = state;
        if (!btn_cycle) return;
        if (lv_obj_is_hidden(btn_cycle) != (state == 0)) {
            lv_obj_set_hidden(btn_cycle, state == 0);
            layout_icons();
        }
        // Running: accent colour; paused (touch or tap): muted.
        lv_obj_set_style_text_color(lbl_cycle, theme_color(state == 1 ? COLOR_ACCENT_PRIMARY : COLOR_TEXT_MUTED), 0);
    }

} // namespace ui
