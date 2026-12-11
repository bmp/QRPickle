#include "../../core/web_files.h"
#include "cloud_ota.h"
#include "../layout.h"
#include "../theme.h"
#include "../page_parts.h"
#include "../corner.h"
#include "../fonts.h"
#include "../msg_box.h"
#include "../../services/cloud_ota.h"
#include "../../core/metadata.h"
#include <Arduino.h>
#include "../../core/edition_gen.h"
#if QRP_HAS(CLOUD_OTA)

namespace ui {

    static lv_obj_t* page_container = nullptr;
    static lv_obj_t* notes_label = nullptr;
    static lv_obj_t* flash_btn = nullptr;
    static lv_obj_t* btn_lbl = nullptr;

    static void flash_confirm_cb(lv_event_t* e) {
        lv_obj_t* m = msg_box::open("Install update", "Download and install the new firmware? The CYD restarts when it is done.");
        msg_box::button(m, "Install", msg_box::Button::Primary, [](lv_event_t* e) {
            msg_box::close_cb(e);

            // 1. Give interactive feedback on screen right away
            lv_label_set_text(notes_label, "Installing the update. Keep the CYD powered: it restarts when it is done.");
            lv_label_set_text(btn_lbl, "Installing...");
            lv_obj_add_state(flash_btn, LV_STATE_DISABLED);
            lv_obj_set_style_bg_color(flash_btn, theme_color(COLOR_PENDING), 0);  // flashing in progress

            // 2. Safely launch background execution thread
            services::cloud_ota::execute_firmware_flash();
        });
        msg_box::button(m, "Cancel", msg_box::Button::Neutral, msg_box::close_cb);
    }

    static parts::Footer footer;

    static void update_footer(lv_timer_t*) {
        if (!footer.left) return;
        char left[48];
        const uint32_t age = services::cloud_ota::last_check_age_s();
        if (age == 0 && !services::cloud_ota::last_check_ok()) strlcpy(left, "not checked yet", sizeof(left));  // 0: never
        else if (age < 120) strlcpy(left, "checked just now", sizeof(left));
        else if (age < 7200) snprintf(left, sizeof(left), "checked %lu min ago", (unsigned long)(age / 60));
        else snprintf(left, sizeof(left), "checked %lu h ago", (unsigned long)(age / 3600));
        parts::footer_set(footer, left, "", !services::cloud_ota::last_check_ok());
    }

    void draw_cloud_ota_page(lv_obj_t* parent) {
        page_container = lv_obj_create(parent);
        lv_obj_set_size(page_container, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_color(page_container, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(page_container, 0, 0);
        lv_obj_set_style_pad_all(page_container, 0, 0);
        lv_obj_set_scrollable(page_container, false);

        auto info = services::cloud_ota::get_release_info();

        // Label/value boxes (page_parts.h, approved mockup 2026-12-04).
        constexpr int X = 8, GAP = 6, W2 = (SCREEN_W - 2 * X - GAP) / 2, H = 36, Y0 = 6;
        lv_obj_t* local_v = parts::value_box(page_container, X, Y0, W2, H, "THIS CYD");
        lv_label_set_text(local_v, meta::FW_VERSION);
        lv_obj_t* remote_v = parts::value_box(page_container, X + W2 + GAP, Y0, W2, H, "LATEST");
        lv_label_set_text(remote_v, info.latest_version[0] ? info.latest_version : "--");
        if (info.update_available) lv_obj_set_style_text_color(remote_v, theme_color(COLOR_STATUS_WARN), 0);
        lv_obj_t* header = lv_obj_get_parent(local_v);

        // Changelog Container
        lv_obj_t* notes_area = lv_obj_create(page_container);
        lv_obj_set_size(notes_area, SCREEN_W - 2 * X, 80);
        lv_obj_set_pos(notes_area, X, Y0 + H + 6);
        (void)header;
        lv_obj_set_style_bg_color(notes_area, theme_color(COLOR_BG_DEEP), 0);
        lv_obj_set_style_border_color(notes_area, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(notes_area, 1, 0);
        
        // Explicitly hidden scrollbar trackers
        lv_obj_set_scrollbar_mode(notes_area, LV_SCROLLBAR_MODE_OFF);

        // Web console files older (or newer) than the firmware: Cloud OTA updates only the firmware (v0.3.5).
        char wf_text[96];
        lv_obj_t* wf_label = nullptr;
        if (web_files::warning(web_files::state(), web_files::version(), meta::FW_VERSION, wf_text, sizeof(wf_text))) {
            wf_label = lv_label_create(notes_area);
            lv_obj_set_width(wf_label, 280);
            lv_label_set_long_mode(wf_label, LV_LABEL_LONG_WRAP);
            lv_label_set_text(wf_label, wf_text);
            lv_obj_set_style_text_font(wf_label, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(wf_label, theme_color(COLOR_STATUS_WARN), 0);
        }

        notes_label = lv_label_create(notes_area);
        if (wf_label) lv_obj_align_to(notes_label, wf_label, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 4);
        lv_obj_set_width(notes_label, 280);
        lv_label_set_text(notes_label, info.update_available ? info.release_notes : "Up to date.");
        lv_obj_set_style_text_font(notes_label, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(notes_label, theme_color(COLOR_TEXT_MAIN), 0);
        lv_label_set_long_mode(notes_label, LV_LABEL_LONG_WRAP);

        // Flash Button
        flash_btn = lv_button_create(page_container);
        lv_obj_set_size(flash_btn, 180, 32);
        lv_obj_set_pos(flash_btn, (SCREEN_W - 180) / 2, Y0 + H + 6 + 80 + 8);

        // Check now: the refresh button at the corner's fixed spot
        refresh_button_create(page_container, [](lv_event_t*) {
            services::cloud_ota::force_update_check();
            lv_obj_t* p = lv_obj_get_parent(page_container);
            lv_obj_delete(page_container);
            draw_cloud_ota_page(p);
        });
        lv_obj_set_style_bg_color(flash_btn, theme_color(COLOR_ACCENT_PRIMARY), 0);
        
        btn_lbl = lv_label_create(flash_btn);
        lv_label_set_text(btn_lbl, "Install update");
        lv_obj_set_style_text_font(btn_lbl, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(btn_lbl, theme_color(COLOR_TEXT_ON_ACCENT), 0);
        lv_obj_center(btn_lbl);

        if (!info.update_available) {
            lv_obj_add_state(flash_btn, LV_STATE_DISABLED);
            lv_obj_set_style_bg_color(flash_btn, theme_color(COLOR_TEXT_MUTED), 0);
        }

        lv_obj_add_event_cb(flash_btn, flash_confirm_cb, LV_EVENT_CLICKED, NULL);

        // Footer: when GitHub was last asked (page_parts.h), kept current (a refresh tap checks in the background).
        footer = parts::footer_create(page_container, true);
        update_footer(nullptr);
        lv_timer_t* t = lv_timer_create(update_footer, 2000, nullptr);
        lv_obj_add_event_cb(
            page_container,
            [](lv_event_t* e) {
                lv_timer_delete(static_cast<lv_timer_t*>(lv_event_get_user_data(e)));
                footer = {};
            },
            LV_EVENT_DELETE, t);
    }

} // namespace ui
#endif  // QRP_HAS(CLOUD_OTA)
