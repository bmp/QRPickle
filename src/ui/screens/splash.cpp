#include "splash.h"
#include "../layout.h"
#include "../theme.h"
#include "../../hw/sensor.h"
#include "../../hw/inventory.h"
#include "../../hw/board.h"
#include "../../hw/boards_gen.h"
#include "../../services/wifi_manager.h"
#include "../../config/config.h"
#include "../../core/metadata.h" 
#include "../fonts.h"
#include <WiFi.h>
#include <LittleFS.h>
#include "../../core/logo_file.h"
#ifdef QRP_SCREEN_TOOLS
#include "../../core/screen_tools.h"
#endif
#include <Arduino.h>
#include "../../core/edition_gen.h"
#include <stdio.h>
#include <string.h>

// The built-in left logo is the Bangalore Amateur Radio Club's, used with the club's permission to the owner only
// (assets/img/SOURCES.md): forks and resellers build with -DQRP_NO_CLUB_LOGO, which leaves it out of the firmware
// (an uploaded left logo still shows).
#if !defined(QRP_NO_CLUB_LOGO) && QRP_HAS(CLUB_LOGO)  // the edition option, or the forks' flag
LV_IMAGE_DECLARE(logo_splash_left_50x50);
#define CLUB_LOGO (&logo_splash_left_50x50)
#else
#define CLUB_LOGO nullptr
#endif
LV_IMAGE_DECLARE(logo_splash_right_30x60);

namespace ui {

    static void (*splash_complete_callback)() = nullptr;
    static lv_obj_t* lbl_wifi_status = nullptr;
    static int wifi_attempts = 0;
    static constexpr int MAX_WIFI_ATTEMPTS = 20;

    static void splash_timer_cb(lv_timer_t* timer) {
#ifdef QRP_SCREEN_TOOLS
        if (screen_tools::splash_held()) return;  // being photographed (tools/device_screens.py)
#endif
        wifi_attempts++;
        Serial.printf("[Splash] Verifying Wi-Fi Link... Attempt %d/%d\n", wifi_attempts, MAX_WIFI_ATTEMPTS);

        if (WiFi.isConnected() || wifi_manager_is_connected()) {
            Serial.println("[Splash] Wi-Fi Connection Authenticated! Launching Dashboard...");
            if (splash_complete_callback) splash_complete_callback();
            return;
        }

        if (wifi_attempts >= MAX_WIFI_ATTEMPTS) {
            Serial.println("[Splash] Wi-Fi initialization timed out. Launching Offline Mode...");
            if (splash_complete_callback) splash_complete_callback();
            return;
        }

        char buf[64];
        snprintf(buf, sizeof(buf), "Connecting to Network... [%d/%d]", wifi_attempts, MAX_WIFI_ATTEMPTS);
        if (lbl_wifi_status) lv_label_set_text(lbl_wifi_status, buf);
    }

    // A custom logo (web console, /logos/<side>.bin) when present and valid, else the built-in one (none: hidden).
    static void set_logo(lv_obj_t* img, const char* side, const lv_image_dsc_t* builtin) {
        static char path[2][24];
        const int slot = side[0] == 'l' ? 0 : 1;
        char fs_path[20];
        snprintf(fs_path, sizeof(fs_path), "/logos/%s.bin", side);
        File f = LittleFS.exists(fs_path) ? LittleFS.open(fs_path, "r") : File();  // no error log when absent
        if (f) {
            uint8_t hdr[core::logo::HEADER_BYTES];
            const size_t n = f.read(hdr, sizeof(hdr));
            const size_t size = f.size();
            f.close();
            if (core::logo::header_valid(hdr, n, size)) {
                snprintf(path[slot], sizeof(path[slot]), "L:%s", fs_path);  // LVGL keeps the pointer
                lv_image_set_src(img, path[slot]);
                return;
            }
        }
        if (builtin) lv_image_set_src(img, builtin);
        else lv_obj_set_hidden(img, true);
    }

    // The splash page (title, logos, version, diagnostics, status line); returns the status label.
    static lv_obj_t* build_splash(lv_obj_t* page) {
        // 1. Build Fullscreen Splash Layer Base
        lv_obj_set_size(page, SCREEN_W, SCREEN_H);
        lv_obj_set_style_bg_color(page, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(page, 0, 0);
        lv_obj_set_style_pad_all(page, 0, 0);
        lv_obj_set_scrollable(page, false);

        // 2. Main Firmware Identifier Logo Text
        lv_obj_t* lbl_logo = lv_label_create(page);
        lv_obj_set_style_text_font(lbl_logo, &font_jetbrains_24, 0);
        lv_obj_set_style_text_color(lbl_logo, theme_color(COLOR_ACCENT_PRIMARY), 0);
        lv_label_set_text(lbl_logo, meta::FW_NAME); 
        lv_obj_align(lbl_logo, LV_ALIGN_TOP_MID, 0, 25);

        // 3. Left logo: centred where the built-in 50 x 50 logo is centred
        lv_obj_t* img_left = lv_image_create(page);
        set_logo(img_left, "left", CLUB_LOGO);
        lv_obj_align_to(img_left, lbl_logo, LV_ALIGN_OUT_LEFT_MID, -36 - 25 + (int)lv_image_get_src_width(img_left) / 2, 0);

        // 4. Right logo: centred where the built-in 30 x 60 logo is centred
        lv_obj_t* img_right = lv_image_create(page);
        set_logo(img_right, "right", &logo_splash_right_30x60);
        // The built-in amateur radio symbol is alpha only (scripts/img_to_c.py, ALPHA_ONLY): drawn in the accent
        // colour; an uploaded logo keeps its own colours.
        if (lv_image_get_src(img_right) == &logo_splash_right_30x60) {
            lv_obj_set_style_image_recolor(img_right, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_obj_set_style_image_recolor_opa(img_right, LV_OPA_COVER, 0);
        }
        lv_obj_align_to(img_right, lbl_logo, LV_ALIGN_OUT_RIGHT_MID, 42 + 15 - (int)lv_image_get_src_width(img_right) / 2, 0);

        // 5. Metadata Release Parameters
        lv_obj_t* lbl_meta = lv_label_create(page);
        lv_obj_set_style_text_font(lbl_meta, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(lbl_meta, theme_color(COLOR_TEXT_MUTED), 0);

        char meta_buf[64];
        snprintf(meta_buf, sizeof(meta_buf), "%s | %s", meta::FW_VERSION, meta::AUTHOR_CALL);
        lv_label_set_text(lbl_meta, meta_buf);
        lv_obj_align(lbl_meta, LV_ALIGN_TOP_MID, 0, 58);

        // 6. What this CYD has (hw/inventory.h; owner 2026-12-03): real checks in two columns, missing parts
        // in amber. Rows: [BOARD, TOUCH], [SCREEN, SENSOR], [LIGHT, PANEL], [FILES, HEAP], then STATION/WIFI/WEATHER.
        // The board suggestion (v0.3.6, owner 2026-12-03): only when the screen didn't answer its ID read, the
        // same-size boards whose screens can't be read either, in amber under the box. Two lines of Atkinson 10
        // need 22 px, so the box shrinks to its rows (5 x 21 - 8 + 16) and moves up 6 px.
        char hint[136] = "";  // the first line (< 80) and "\nor check " + CHECK_PAGE
        const hw::inventory::Info inv = hw::inventory::snapshot();
        int8_t alt[2];
        size_t n_alt = hw::board::unread_alternatives(alt, 2);  // 0 when the screen answered or was chosen
        for (; n_alt; n_alt--) {  // two names when they fit on the line, else one
            char first[80];
            snprintf(first, sizeof(first), "Screen unread: wrong picture? Try %s%s%s", hw::BOARDS[alt[0]].id,
                     n_alt > 1 ? " or " : "", n_alt > 1 ? hw::BOARDS[alt[1]].id : "");
            lv_point_t size;
            lv_text_get_size(&size, first, &font_atkinson_10, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (n_alt > 1 && size.x > 310) continue;
            snprintf(hint, sizeof(hint), "%s\nor check %s", first, meta::CHECK_PAGE);
            break;
        }
        lv_obj_t* diag_box = lv_obj_create(page);
        lv_obj_set_size(diag_box, 300, hint[0] ? 113 : 125);  // 47 characters of JetBrains 10 inside
        lv_obj_align(diag_box, LV_ALIGN_CENTER, 0, hint[0] ? 20 : 26);
        lv_obj_set_style_bg_color(diag_box, theme_color(COLOR_BG_BAR), 0);
        lv_obj_set_style_border_color(diag_box, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(diag_box, 1, 0);
        lv_obj_set_style_radius(diag_box, 4, 0);
        lv_obj_set_style_pad_all(diag_box, 8, 0);
        lv_obj_set_scrollable(diag_box, false);

        hw::inventory::Cell cell[hw::inventory::CELLS];
        const size_t n_cells = hw::inventory::cells(inv, cell);
        // {cell, row, x of the key, x of the value}; 6 px per character
        static const struct {
            uint8_t row;
            uint8_t key_x, value_x;
        } place[hw::inventory::CELLS] = {
            {0, 0, 42}, {0, 144, 186}, {1, 0, 42}, {1, 144, 186}, {2, 0, 42}, {2, 144, 186}, {3, 0, 42}, {3, 144, 186}, {4, 0, 48}, {4, 96, 126}, {4, 174, 222}};  // "not set" values end 6 px before the next key
        for (size_t i = 0; i < n_cells; i++) {
            const int y = place[i].row * 21;
            lv_obj_t* k = lv_label_create(diag_box);
            lv_obj_set_style_text_font(k, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(k, theme_color(COLOR_TEXT_MUTED), 0);
            lv_label_set_text(k, cell[i].key);
            lv_obj_set_pos(k, place[i].key_x, y);
            lv_obj_t* v = lv_label_create(diag_box);
            lv_obj_set_style_text_font(v, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(v, theme_color(cell[i].missing ? COLOR_STATUS_WARN : COLOR_TEXT_MAIN), 0);
            lv_label_set_text(v, cell[i].value);
            lv_obj_set_pos(v, place[i].value_x, y);
        }

        if (hint[0]) {
            lv_obj_t* h = lv_label_create(page);
            lv_obj_set_style_text_font(h, &font_atkinson_10, 0);
            lv_obj_set_style_text_color(h, theme_color(COLOR_STATUS_WARN), 0);
            lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
            lv_label_set_text(h, hint);
            lv_obj_align(h, LV_ALIGN_BOTTOM_MID, 0, -19);  // 2 lines ending just above the status line
        }

        // 7. Network Handshaking Dynamic Output Status Line
        lv_obj_t* status = lv_label_create(page);
        // Dropped the text size to 10 to clean up layout hierarchy
        lv_obj_set_style_text_font(status, &font_atkinson_10, 0);
        lv_obj_set_style_text_color(status, theme_color(COLOR_INFO), 0);
        lv_label_set_text(status, "Connecting to Network... [0/20]");
        // Tucked tightly against the bottom bezel to make room for the expanded window
        lv_obj_align(status, LV_ALIGN_BOTTOM_MID, 0, -6);
        return status;
    }

    void draw_splash_screen(lv_obj_t* parent, void (*on_complete)()) {
        splash_complete_callback = on_complete;
        wifi_attempts = 0;
        lv_obj_t* page = lv_obj_create(parent);
        lbl_wifi_status = build_splash(page);

        // 8. Spawn Asynchronous Network Interrogation Timer
        lv_timer_t* splash_timer = lv_timer_create(splash_timer_cb, 1000, nullptr);

        // 9. Clean memory cleanup hook tied directly to page destruction
        lv_obj_add_event_cb(page, [](lv_event_t* e) {
            lv_timer_t* t = (lv_timer_t*)lv_event_get_user_data(e);
            if (t) {
                lv_timer_delete(t);
                Serial.println("[Splash] Background polling timer disposed cleanly.");
            }
        }, LV_EVENT_DELETE, splash_timer);
    }

    // ---- Preview (web console, Splash Logos: "Preview on the device") ---------------------------
    static lv_obj_t* preview_page = nullptr;
    static lv_timer_t* preview_timer = nullptr;  // one-shot: LVGL deletes it after it fires

    bool splash_preview_active() { return preview_page != nullptr; }

    bool splash_preview_show(uint32_t ms) {
        if (preview_page) return false;
        // On the top layer, over the current page, which stays as it is underneath.
        preview_page = lv_obj_create(lv_layer_top());
        lv_obj_t* status = build_splash(preview_page);
        lv_label_set_text_fmt(status, "Preview: closes in %u s, or tap to close", (unsigned)(ms / 1000));
        lv_obj_set_clickable(preview_page, true);
        lv_obj_add_event_cb(preview_page, [](lv_event_t*) { lv_obj_delete_async(preview_page); }, LV_EVENT_CLICKED, nullptr);
        preview_timer = lv_timer_create([](lv_timer_t*) {
            preview_timer = nullptr;  // deleted by LVGL after this call (repeat count 1)
            if (preview_page) lv_obj_delete_async(preview_page);
        },
                                        ms, nullptr);
        lv_timer_set_repeat_count(preview_timer, 1);
        lv_obj_add_event_cb(preview_page, [](lv_event_t*) {
            // Closed by a tap: the timer is still pending. Deleting a timer that already fired
            // corrupted the LVGL pool (panic in lv_tlsf, 2026-11-06).
            if (preview_timer) lv_timer_delete(preview_timer);
            preview_timer = nullptr;
            preview_page = nullptr; }, LV_EVENT_DELETE, nullptr);
        return true;
    }

} // namespace ui