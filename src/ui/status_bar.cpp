#include "status_bar.h"
#include "screen_cycle.h"
#include "layout.h"
#include "theme.h"
#include "fonts.h"
#include "msg_box.h"
#include "status_panel.h"
#include "status_facts.h"
#include <lvgl.h>
#include <string.h>

namespace ui {

    static lv_obj_t* bg_panel = nullptr;
    static lv_obj_t* btn_menu = nullptr;
    static lv_obj_t* lbl_title = nullptr;
    static char page_title[48] = "Dashboard";  // the page's title (a flashed message gives way to it)
    static lv_timer_t* flash_timer = nullptr;
    // One status button instead of a row of icons (owner 2026-12-08, v0.4): its glyph and colour say WiFi (the
    // battery joins with the INA219), an amber dot says "look inside"; a tap opens the Status panel (status_panel.h).
    static lv_obj_t* btn_status = nullptr;
    static lv_obj_t* lbl_status = nullptr;
    static lv_obj_t* dot_status = nullptr;
    static lv_obj_t* lbl_clock = nullptr;
    static status::Facts facts{};
    static StatusBarCallbacks callbacks;

    static void refresh_status_button() {
        if (!lbl_status) return;
        lv_obj_set_style_text_color(lbl_status, theme_color(facts.wifi ? COLOR_BAND_GOOD : COLOR_TEXT_MUTED), 0);
        lv_obj_set_hidden(dot_status, !status::attention(facts));
    }

    // The title ends 4 px before the status button, in dots when longer.
    static void layout_title() {
        if (!lbl_title || !btn_status) return;
        lv_obj_update_layout(bg_panel);
        lv_area_t title, icon;
        lv_obj_get_coords(lbl_title, &title);
        lv_obj_get_coords(btn_status, &icon);
        lv_obj_set_width(lbl_title, LV_MAX(icon.x1 - 4 - title.x1, 40));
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
        lv_obj_set_style_shadow_width(btn_menu, 0, 0);  // out of the bar, nothing clips the theme's shadow
        lv_obj_add_event_cb(btn_menu, [](lv_event_t*) { if(callbacks.on_menu) callbacks.on_menu(); }, LV_EVENT_CLICKED, NULL);

        lv_obj_t* lbl_menu = lv_label_create(btn_menu);
        lv_label_set_text(lbl_menu, LV_SYMBOL_LIST);
        lv_obj_center(lbl_menu);

        lbl_title = lv_label_create(bg_panel);
        lv_obj_set_style_text_font(lbl_title, &font_atkinson_14, 0);
        lv_label_set_long_mode(lbl_title, LV_LABEL_LONG_DOT);  // width: layout_title()
        lv_label_set_text(lbl_title, "Dashboard");
        lv_obj_align(lbl_title, LV_ALIGN_LEFT_MID, 20, 0);

        lbl_clock = lv_label_create(bg_panel);
        lv_obj_set_style_text_font(lbl_clock, &font_jetbrains_14, 0);
        lv_label_set_text(lbl_clock, "--:--");
        lv_obj_align(lbl_clock, LV_ALIGN_RIGHT_MID, 4, 0);

        btn_status = lv_btn_create(bg_panel);
        lv_obj_set_size(btn_status, 28, 24);
        lv_obj_align(btn_status, LV_ALIGN_RIGHT_MID, -35, 0);
        lv_obj_set_style_radius(btn_status, 0, 0);
        lv_obj_set_style_shadow_width(btn_status, 0, 0);
        lv_obj_add_event_cb(
            btn_status,
            [](lv_event_t*) {
                status::Facts current = status::device_facts();
                current.cycle = facts.cycle;
                status_panel_open(current, callbacks);
            },
            LV_EVENT_CLICKED, NULL);
        lbl_status = lv_label_create(btn_status);
        lv_label_set_text(lbl_status, LV_SYMBOL_WIFI);
        lv_obj_center(lbl_status);
        dot_status = lv_obj_create(btn_status);  // the "look inside" dot, top right
        lv_obj_set_size(dot_status, 6, 6);
        lv_obj_set_style_radius(dot_status, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(dot_status, 0, 0);
        lv_obj_align(dot_status, LV_ALIGN_TOP_RIGHT, 2, -3);
        lv_obj_set_clickable(dot_status, false);
        lv_obj_set_hidden(dot_status, true);
        layout_title();

        status_bar_refresh_theme();
        // Out of the bar, same place on the screen (the bar is 320 wide at the top, so its coordinates are the
        // screen's): full-screen pages hide the bar but may keep the menu button (owner 2026-12-10).
        lv_obj_update_layout(bg_panel);
        lv_area_t a;
        lv_obj_get_coords(btn_menu, &a);
        lv_obj_set_parent(btn_menu, parent);
        lv_obj_set_align(btn_menu, LV_ALIGN_TOP_LEFT);
        lv_obj_set_pos(btn_menu, a.x1, a.y1);
        return bg_panel;
    }

    void status_bar_flash(const char* text, uint32_t ms) {
        if (!lbl_title) return;
        if (bg_panel && lv_obj_is_hidden(bg_panel)) {
            // A full-screen page (radar, APRS messages): the same bar, briefly, on the top layer.
            lv_obj_t* bar = lv_obj_create(lv_layer_top());
            lv_obj_set_size(bar, SCREEN_W, STATUS_BAR_H);
            lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 0);
            lv_obj_set_style_radius(bar, 0, 0);
            lv_obj_set_style_border_width(bar, 0, 0);
            lv_obj_set_style_bg_color(bar, theme_color(COLOR_BG_PANEL), 0);  // as status_bar_refresh_theme()
            lv_obj_set_scrollable(bar, false);
            lv_obj_set_clickable(bar, false);  // taps go through to the page (review 2026-12-04)
            lv_obj_t* l = lv_label_create(bar);
            lv_obj_set_style_text_font(l, &font_atkinson_14, 0);
            lv_obj_set_style_text_color(l, theme_color(COLOR_TEXT_MAIN), 0);
            lv_label_set_text(l, text);
            lv_obj_align(l, LV_ALIGN_LEFT_MID, 20, 0);
            lv_obj_delete_delayed(bar, ms);
            return;
        }
        lv_label_set_text(lbl_title, text);
        if (flash_timer) lv_timer_delete(flash_timer);
        flash_timer = lv_timer_create(
            [](lv_timer_t* t) {
                if (lbl_title) lv_label_set_text(lbl_title, page_title);
                lv_timer_delete(t);
                flash_timer = nullptr;
            },
            ms, nullptr);
    }

    void status_bar_set_title(const char* title) {
        strlcpy(page_title, title ? title : "", sizeof(page_title));
        if (flash_timer) return;  // a message shows: the page's title follows when it ends
        if (lbl_title) lv_label_set_text(lbl_title, title);
    }

    void status_bar_set_wifi(bool connected) {
        if (facts.wifi == connected && lbl_status) return;
        facts.wifi = connected;
        refresh_status_button();
    }

    void status_bar_set_clock(const char* time_str) {
        if (lbl_clock) lv_label_set_text(lbl_clock, time_str);
    }

    void status_bar_set_update_available(bool available) {
        if (facts.update == available && lbl_status) return;  // called every second: redraw only on a change
        facts.update = available;
        refresh_status_button();
    }

    void status_bar_set_web_files_stale(bool stale) {
        if (facts.web_files_stale == stale && lbl_status) return;
        facts.web_files_stale = stale;
        refresh_status_button();
    }

    void status_bar_set_old_layout(bool old) {
        if (facts.old_layout == old && lbl_status) return;
        facts.old_layout = old;
        refresh_status_button();
    }

    void status_bar_set_storm(bool shown, bool silenced) {
        if (facts.storm == shown && facts.storm_silenced == silenced && lbl_status) return;
        facts.storm = shown;
        facts.storm_silenced = silenced;
        refresh_status_button();
    }

    void status_bar_refresh_theme() {
        if (!bg_panel) return;

        lv_color_t bg_col = theme_color(COLOR_BG_PANEL);
        lv_color_t border_col = theme_color(COLOR_BORDER);
        lv_color_t text_col = theme_color(COLOR_TEXT_MAIN);

        lv_obj_set_style_bg_color(bg_panel, bg_col, 0);
        lv_obj_set_style_border_color(bg_panel, border_col, 0);

        if (btn_menu) lv_obj_set_style_bg_color(btn_menu, bg_col, 0);
        if (btn_status) lv_obj_set_style_bg_color(btn_status, bg_col, 0);
        if (dot_status) lv_obj_set_style_bg_color(dot_status, theme_color(COLOR_STATUS_WARN), 0);
        refresh_status_button();

        if (lbl_title) lv_obj_set_style_text_color(lbl_title, text_col, 0);
        if (lbl_clock) lv_obj_set_style_text_color(lbl_clock, text_col, 0);

        lv_obj_t* lbl_menu = lv_obj_get_child(btn_menu, 0);
        if (lbl_menu) lv_obj_set_style_text_color(lbl_menu, text_col, 0);
    }

    lv_obj_t* status_bar_menu_button() { return btn_menu; }

    void status_bar_set_cycle(int state) {
        if (facts.cycle == (uint8_t)state && lbl_status) return;
        facts.cycle = (uint8_t)state;
        refresh_status_button();
    }

} // namespace ui
