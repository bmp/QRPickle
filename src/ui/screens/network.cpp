#include "../../services/wifi_manager.h"
#include "../../services/mdns_lite.h"
#include "../board_notice.h"
#include "network.h"
#include "../layout.h"
#include "../fonts.h"
#include "../ui.h"
#include "../theme.h"
#include "../page_parts.h"
#include "../privacy.h"
#include "../../config/config.h"
#include <WiFi.h>
#include <stdio.h>

namespace ui {

    // Label/value boxes (page_parts.h, approved mockup 2026-12-04).
    static lv_obj_t* lbl_stats = nullptr;  // STATUS
    static lv_obj_t* v_signal = nullptr;
    static lv_obj_t* v_net = nullptr;
    static lv_obj_t* v_ip = nullptr;
    static parts::Footer footer;
    static lv_obj_t* lbl_login = nullptr;  // the address to open (owner's mockup 2026-12-06)
    static lv_obj_t* lbl_login_title = nullptr;  // "OPEN  (admin / ********)": the login in the box's title
    static lv_obj_t* lbl_eye = nullptr;
    static uint32_t reveal_until_ms = 0;  // admin password shown until then (0 = masked)
    constexpr uint32_t REVEAL_MS = 10000;

    static void network_timer_cb(lv_timer_t* timer) {
        if (!lbl_stats) return;

        char buf[96];
        const bool up = WiFi.isConnected();
        lv_label_set_text(lbl_stats, up ? "Connected" : "Not connected");
        lv_obj_set_style_text_color(lbl_stats, theme_color(up ? COLOR_STATUS_OK : COLOR_STATUS_WARN), 0);
        if (up) {
            char which[24] = "";  // several saved networks (v0.3.5): which one this is
            if (wifi_manager_saved_networks() > 1)
                snprintf(which, sizeof(which), " (%d of %d)", wifi_manager_network_number(), wifi_manager_saved_networks());
            snprintf(buf, sizeof(buf), "%s%s", privacy::ssid(WiFi.SSID().c_str()), which);
            lv_label_set_text(v_net, buf);
            lv_label_set_text(v_ip, privacy::ip(WiFi.localIP().toString().c_str()));
            snprintf(buf, sizeof(buf), "%d dBm", WiFi.RSSI());
            lv_label_set_text(v_signal, buf);
        } else {
            lv_label_set_text(v_net, "--");
            lv_label_set_text(v_ip, "--");
            lv_label_set_text(v_signal, "--");
        }
        snprintf(buf, sizeof(buf), "MAC %s", privacy::mac(WiFi.macAddress().c_str()));
        parts::footer_set(footer, buf, "");

        // What to open: http://<name>.local (the name in use: the Device name, or <name>-<mac> after a
        // conflict); before it is confirmed the station's address, on the setup hotspot its own.
        char name[40];
        services::mdns_lite::name(name, sizeof(name));
        if (up && name[0]) snprintf(buf, sizeof(buf), "http://%s.local", privacy::host(name));
        else if (up) snprintf(buf, sizeof(buf), "http://%s", privacy::ip(WiFi.localIP().toString().c_str()));
        else if (WiFi.getMode() & WIFI_MODE_AP) snprintf(buf, sizeof(buf), "http://%s", WiFi.softAPIP().toString().c_str());
        else snprintf(buf, sizeof(buf), "--");
        lv_label_set_text(lbl_login, buf);

        // The admin password stays masked; the eye button shows it for 10 s (screenshot builds: never).
        if (reveal_until_ms && (int32_t)(millis() - reveal_until_ms) >= 0) reveal_until_ms = 0;
        const bool shown = reveal_until_ms && !privacy::SCREENSHOT_BUILD;
        snprintf(buf, sizeof(buf), "OPEN  (admin / %s)", shown ? config::get().admin_password : privacy::MASK);
        lv_label_set_text(lbl_login_title, buf);
        lv_label_set_text(lbl_eye, shown ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
    }

    static void btn_eye_cb(lv_event_t*) {
        reveal_until_ms = reveal_until_ms ? 0 : millis() + REVEAL_MS;
        network_timer_cb(nullptr);
    }

    static lv_obj_t* btn_recon = nullptr;
    static lv_obj_t* btn_scan = nullptr;
    static lv_obj_t* lbl_radio = nullptr;

    // RF quiet (owner 2026-11-12, mockup approved): Reconnect and Scan are greyed out while the radio is off.
    static void radio_buttons_show() {
        const bool off = wifi_manager_radio_off();
        if (lbl_radio) {
            lv_label_set_text(lbl_radio, off ? "Wi-Fi on" : "Wi-Fi off");
            lv_obj_t* b = lv_obj_get_parent(lbl_radio);  // the first-setup hotspot (nothing saved) stays on
            if (!off && wifi_manager_saved_networks() == 0) lv_obj_add_state(b, LV_STATE_DISABLED);
        }
        for (lv_obj_t* b : {btn_recon, btn_scan}) {
            if (!b) continue;
            if (off) lv_obj_add_state(b, LV_STATE_DISABLED);
            else lv_obj_remove_state(b, LV_STATE_DISABLED);
            lv_obj_set_style_opa(b, off ? LV_OPA_40 : LV_OPA_COVER, 0);
        }
    }

    static void btn_radio_cb(lv_event_t*) {
        wifi_manager_set_radio(wifi_manager_radio_off());
        radio_buttons_show();
        network_timer_cb(nullptr);
    }

    static void btn_reconnect_cb(lv_event_t* e) {
        WiFi.disconnect();
        WiFi.reconnect();
    }

    static void network_list_btn_cb(lv_event_t* e) {
        lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
        lv_obj_t* modal = (lv_obj_t*)lv_event_get_user_data(e);

        lv_obj_t* label = lv_obj_get_child(btn, 0);  // "<wifi>  SSID (RSSI dBm)"
        if (label) {
            char extracted_ssid[64];
            const char* text = lv_label_get_text(label);
            const char* gap = strstr(text, "  ");  // after the WiFi symbol
            strncpy(extracted_ssid, gap ? gap + 2 : text, sizeof(extracted_ssid) - 1);
            extracted_ssid[sizeof(extracted_ssid) - 1] = '\0';

            char* split = strstr(extracted_ssid, " (");
            if (split) *split = '\0';

            strncpy(config::mutable_get().wifi_ssid, extracted_ssid, sizeof(config::mutable_get().wifi_ssid) - 1);
            config::mutable_get().wifi_ssid[sizeof(config::mutable_get().wifi_ssid) - 1] = '\0';

            if (modal) lv_obj_del(modal);

            ui_navigate_local(PAGE_SETTINGS);
        }
    }

    static void btn_scan_cb(lv_event_t* e) {
        // Inside the Network page, so it goes with the page (home, menu, cycling): on the screen itself it stayed
        // after the page went, and every scan added another list until LVGL's pool ran out (2026-12-08, found
        // with the crash record: lv_draw_add_task failed).
        lv_obj_t* page = lv_obj_get_parent((lv_obj_t*)lv_event_get_target(e));
        lv_obj_t* modal = lv_obj_create(page);
        lv_obj_set_size(modal, 280, 200);
        lv_obj_center(modal);

        // THEMED: Scanning Modal Layout Box
        lv_obj_set_style_bg_color(modal, theme_color(COLOR_BG_BAR), 0);
        lv_obj_set_style_border_color(modal, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(modal, 1, 0);

        lv_obj_t* lbl_loading = lv_label_create(modal);
        lv_label_set_text(lbl_loading, "Scanning RF... (Standby)");
        lv_obj_set_style_text_font(lbl_loading, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(lbl_loading, theme_color(COLOR_TEXT_MAIN), 0); // THEMED
        lv_obj_align(lbl_loading, LV_ALIGN_CENTER, 0, 0);

        lv_refr_now(nullptr);

        int n = WiFi.scanNetworks();
        lv_obj_del(lbl_loading);

        // A scrolling flex column (lv_list is deprecated in LVGL 9.6). Each entry is a button with one label,
        // "<wifi>  SSID (RSSI dBm)" (child 0), that the click handler reads.
        lv_obj_t* list = lv_obj_create(modal);
        lv_obj_set_size(list, 260, 140);
        lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(list, 4, 0);
        lv_obj_set_style_pad_row(list, 2, 0);

        // THEMED: Scanning inner list container background
        lv_obj_set_style_bg_color(list, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_color(list, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(list, 1, 0);

        if (n <= 0) {
            lv_obj_t* txt = lv_label_create(list);
            lv_label_set_text(txt, n < 0 ? "Busy scanning: try again in a few seconds" : "No Access Points Found");
            lv_obj_set_style_text_color(txt, theme_color(COLOR_TEXT_MUTED), 0); // THEMED
        } else {
            // The strongest MAX_ROWS only: every row costs LVGL pool (a button and two labels with their own
            // styles), and a crowded band ran the pool out while drawing the list (2026-12-08: lv_draw_add_task
            // failed, the board restarted; found with the crash record).
            // One shared style for the rows instead of six local properties each (they come from the same pool).
            static lv_style_t row_style, row_pressed;
            static bool styles_ready = false;
            if (!styles_ready) {
                lv_style_init(&row_style);
                lv_style_init(&row_pressed);
                styles_ready = true;
            }
            // Set again each time (the theme may have changed); setting a property replaces it, nothing grows.
            lv_style_set_width(&row_style, lv_pct(100));
            lv_style_set_bg_color(&row_style, theme_color(COLOR_BG_PANEL));
            lv_style_set_text_color(&row_style, theme_color(COLOR_TEXT_MAIN));
            lv_style_set_shadow_width(&row_style, 0);
            lv_style_set_radius(&row_style, 0);
            lv_style_set_bg_color(&row_pressed, theme_color(COLOR_BG_BAR));
            constexpr int MAX_ROWS = 10;
            int order[MAX_ROWS];
            int shown = 0;
            for (int i = 0; i < n; ++i) {  // insertion into the top MAX_ROWS by signal
                const int32_t r = WiFi.RSSI(i);
                int at = shown;
                while (at > 0 && WiFi.RSSI(order[at - 1]) < r) at--;
                if (at >= MAX_ROWS) continue;
                for (int k = (shown < MAX_ROWS ? shown : MAX_ROWS - 1); k > at; k--) order[k] = order[k - 1];
                order[at] = i;
                if (shown < MAX_ROWS) shown++;
            }
            for (int j = 0; j < shown; ++j) {
                const int i = order[j];
                char buf[64];
                // Screenshot builds hide the neighbours' network names.
                char demo[24];
                snprintf(demo, sizeof(demo), "Network %d", i + 1);
                snprintf(buf, sizeof(buf), "%s (%d dBm)", privacy::SCREENSHOT_BUILD ? demo : WiFi.SSID(i).c_str(),
                         (int)WiFi.RSSI(i));

                lv_obj_t* list_btn = lv_button_create(list);
                lv_obj_add_style(list_btn, &row_style, 0);
                lv_obj_add_style(list_btn, &row_pressed, LV_STATE_PRESSED);
                lv_obj_t* name = lv_label_create(list_btn);  // "<wifi>  SSID (RSSI dBm)": the click handler reads it
                char row[80];
                snprintf(row, sizeof(row), LV_SYMBOL_WIFI "  %s", buf);
                lv_label_set_text(name, row);
                lv_obj_add_event_cb(list_btn, network_list_btn_cb, LV_EVENT_CLICKED, modal);
            }
            if (n > shown) {
                char more[40];
                snprintf(more, sizeof(more), "%d weaker networks not shown", n - shown);
                lv_obj_t* txt = lv_label_create(list);
                lv_label_set_text(txt, more);
                lv_obj_set_style_text_color(txt, theme_color(COLOR_TEXT_MUTED), 0);
            }
        }
        WiFi.scanDelete();  // the results' heap: the rows hold their own text

        lv_obj_t* btn_close = lv_btn_create(modal);
        lv_obj_align(btn_close, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(btn_close, theme_color(COLOR_BG_PANEL), 0); // THEMED
        lv_obj_set_style_border_color(btn_close, theme_color(COLOR_BORDER), 0); // THEMED
        lv_obj_set_style_border_width(btn_close, 1, 0);

        lv_obj_t* lbl_close = lv_label_create(btn_close);
        lv_label_set_text(lbl_close, "Close");
        lv_obj_set_style_text_color(lbl_close, theme_color(COLOR_TEXT_MAIN), 0); // THEMED

        lv_obj_add_event_cb(btn_close, [](lv_event_t* ev) {
            lv_obj_t* target = (lv_obj_t*)lv_event_get_target(ev);
            lv_obj_t* modal_parent = (lv_obj_t*)lv_obj_get_parent(target);
            lv_obj_del(modal_parent);
        }, LV_EVENT_CLICKED, nullptr);
    }

    void draw_network_page(lv_obj_t* parent) {
        lv_obj_t* page = lv_obj_create(parent);
        lv_obj_set_size(page, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_opa(page, 0, 0);
        lv_obj_set_style_border_width(page, 0, 0);
        lv_obj_set_style_pad_all(page, 0, 0);  // boxes at their own positions
        lv_obj_set_scrollable(page, false);

        // Boxes from y 22: the untested-board line (board_notice) uses the band above.
        constexpr int X = 8, GAP = 6, W2 = (SCREEN_W - 2 * X - GAP) / 2, H = 36, Y0 = 22;
        lbl_stats = parts::value_box(page, X, Y0, W2, H, "STATUS");
        v_signal = parts::value_box(page, X + W2 + GAP, Y0, W2, H, "SIGNAL");
        v_net = parts::value_box(page, X, Y0 + H + 4, W2, H, "NETWORK");
        v_ip = parts::value_box(page, X + W2 + GAP, Y0 + H + 4, W2, H, "IP ADDRESS");

        // Web login with an eye button (tap to reveal the password for 10 s).
        reveal_until_ms = 0;
        constexpr int EYE_W = 36;
        lbl_login = parts::value_box(page, X, Y0 + 2 * (H + 4), SCREEN_W - 2 * X - EYE_W - GAP, H, "OPEN");
        lbl_login_title = lv_obj_get_child(lv_obj_get_parent(lbl_login), 0);  // value_box: the title is child 0
        lv_obj_t* btn_eye = lv_button_create(page);
        lv_obj_set_size(btn_eye, EYE_W, H);
        lv_obj_set_pos(btn_eye, SCREEN_W - X - EYE_W, Y0 + 2 * (H + 4));
        lv_obj_set_style_bg_color(btn_eye, theme_color(COLOR_BG_BAR), 0);
        lv_obj_set_style_border_color(btn_eye, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(btn_eye, 1, 0);
        lv_obj_add_event_cb(btn_eye, btn_eye_cb, LV_EVENT_CLICKED, nullptr);
        lbl_eye = lv_label_create(btn_eye);
        lv_obj_set_style_text_color(lbl_eye, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_center(lbl_eye);
        footer = parts::footer_create(page, false);

        network_timer_cb(nullptr);

        // Untested boards only: a "Board" line with [Report] (a tested board's screen stays as before).
        board_notice::add_network_line(page, 2);  // the free band above the stats

        // Reconnect, Wi-Fi off, Scan (short labels: three fit in 320 px)
        btn_recon = lv_btn_create(page);
        lv_obj_align(btn_recon, LV_ALIGN_BOTTOM_LEFT, 8, -(parts::FOOTER_H + 6));
        lv_obj_set_style_bg_color(btn_recon, theme_color(COLOR_BG_BAR), 0); // THEMED
        lv_obj_set_style_border_color(btn_recon, theme_color(COLOR_BORDER), 0); // THEMED
        lv_obj_set_style_border_width(btn_recon, 1, 0);

        lv_obj_t* lbl_recon = lv_label_create(btn_recon);
        lv_label_set_text(lbl_recon, LV_SYMBOL_REFRESH " Reconnect");
        lv_obj_set_style_text_font(lbl_recon, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(lbl_recon, theme_color(COLOR_TEXT_MAIN), 0); // THEMED
        lv_obj_add_event_cb(btn_recon, btn_reconnect_cb, LV_EVENT_CLICKED, nullptr);

        lv_obj_t* btn_radio = lv_btn_create(page);
        lv_obj_align(btn_radio, LV_ALIGN_BOTTOM_MID, 0, -(parts::FOOTER_H + 6));
        lv_obj_set_style_bg_color(btn_radio, theme_color(COLOR_BG_BAR), 0);
        lv_obj_set_style_border_color(btn_radio, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(btn_radio, 1, 0);
        lbl_radio = lv_label_create(btn_radio);
        lv_obj_set_style_text_font(lbl_radio, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(lbl_radio, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_add_event_cb(btn_radio, btn_radio_cb, LV_EVENT_CLICKED, nullptr);

        btn_scan = lv_btn_create(page);
        lv_obj_align(btn_scan, LV_ALIGN_BOTTOM_RIGHT, -8, -(parts::FOOTER_H + 6));
        lv_obj_set_style_bg_color(btn_scan, theme_color(COLOR_BG_BAR), 0); // THEMED
        lv_obj_set_style_border_color(btn_scan, theme_color(COLOR_BORDER), 0); // THEMED
        lv_obj_set_style_border_width(btn_scan, 1, 0);

        lv_obj_t* lbl_scan = lv_label_create(btn_scan);
        lv_label_set_text(lbl_scan, LV_SYMBOL_WIFI " Scan");
        lv_obj_set_style_text_font(lbl_scan, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(lbl_scan, theme_color(COLOR_TEXT_MAIN), 0); // THEMED
        lv_obj_add_event_cb(btn_scan, btn_scan_cb, LV_EVENT_CLICKED, nullptr);

        radio_buttons_show();
        lv_timer_t* n_timer = lv_timer_create(network_timer_cb, 1000, page);  // 1 s: the reveal times out
        lv_obj_add_event_cb(page, [](lv_event_t* e) {
            lv_timer_t* t = (lv_timer_t*)lv_event_get_user_data(e);
            if (t) lv_timer_delete(t);
            lbl_stats = v_signal = v_net = v_ip = nullptr;
            footer = {};
            lbl_login = lbl_login_title = nullptr;
            lbl_eye = nullptr;
            btn_recon = btn_scan = lbl_radio = nullptr;
            reveal_until_ms = 0;
        }, LV_EVENT_DELETE, n_timer);
    }

} // namespace ui
