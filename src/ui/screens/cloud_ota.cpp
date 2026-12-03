#include "../../core/web_files.h"
#include "cloud_ota.h"
#include "../layout.h"
#include "../theme.h"
#include "../corner.h"
#include "../fonts.h"
#include "../msg_box.h"
#include "../../services/cloud_ota.h"
#include "../../core/metadata.h"
#include <Arduino.h>

namespace ui {

    static lv_obj_t* page_container = nullptr;
    static lv_obj_t* notes_label = nullptr;
    static lv_obj_t* flash_btn = nullptr;
    static lv_obj_t* btn_lbl = nullptr;

    static void flash_confirm_cb(lv_event_t* e) {
        lv_obj_t* m = msg_box::open("System Upgrade", "Halt telemetry and flash firmware from GitHub?");
        msg_box::button(m, "Flash", msg_box::Button::Primary, [](lv_event_t* e) {
            msg_box::close_cb(e);

            // 1. Give interactive feedback on screen right away
            lv_label_set_text(notes_label, "[UPGRADING] Deallocating processes and opening secure connection pipeline to GitHub CDN channels. Please observe console monitor telemetry. Do NOT remove input power lines.");
            lv_label_set_text(btn_lbl, "FLASHING SUB-SYSTEM ACTIVE...");
            lv_obj_add_state(flash_btn, LV_STATE_DISABLED);
            lv_obj_set_style_bg_color(flash_btn, theme_color(COLOR_PENDING), 0);  // flashing in progress

            // 2. Safely launch background execution thread
            services::cloud_ota::execute_firmware_flash();
        });
        msg_box::button(m, "Cancel", msg_box::Button::Neutral, msg_box::close_cb);
    }

    void draw_cloud_ota_page(lv_obj_t* parent) {
        page_container = lv_obj_create(parent);
        lv_obj_set_size(page_container, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_color(page_container, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(page_container, 0, 0);
        lv_obj_set_style_pad_all(page_container, 8, 0);
        lv_obj_set_scrollable(page_container, false);

        auto info = services::cloud_ota::get_release_info();

        // Version Comparison Header
        lv_obj_t* header = lv_obj_create(page_container);
        lv_obj_set_size(header, 304, 45);
        lv_obj_set_style_bg_color(header, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_color(header, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(header, 1, 0);
        lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 0);

        // Balanced fonts to font_jetbrains_14 for both targets layout symmetry
        lv_obj_t* local_lbl = lv_label_create(header);
        lv_label_set_text_fmt(local_lbl, "Local: %s", meta::FW_VERSION);
        lv_obj_set_style_text_font(local_lbl, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(local_lbl, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(local_lbl, LV_ALIGN_LEFT_MID, 10, 0);


        // Balanced fonts to font_jetbrains_14 layout symmetry
        lv_obj_t* remote_lbl = lv_label_create(header);
        lv_label_set_text_fmt(remote_lbl, "GitHub: %s", info.latest_version);
        lv_obj_set_style_text_font(remote_lbl, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(remote_lbl, info.update_available ? theme_color(COLOR_BAND_POOR) : theme_color(COLOR_BAND_GOOD), 0);
        lv_obj_align(remote_lbl, LV_ALIGN_RIGHT_MID, -10, 0);

        // Changelog Container
        lv_obj_t* notes_area = lv_obj_create(page_container);
        lv_obj_set_size(notes_area, 304, 90);
        lv_obj_align_to(notes_area, header, LV_ALIGN_OUT_BOTTOM_MID, 0, 8);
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
        lv_label_set_text(notes_label, info.update_available ? info.release_notes : "System is currently up to date with repository head.");
        lv_obj_set_style_text_font(notes_label, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(notes_label, theme_color(COLOR_TEXT_MAIN), 0);
        lv_label_set_long_mode(notes_label, LV_LABEL_LONG_WRAP);

        // Flash Button
        flash_btn = lv_button_create(page_container);
        lv_obj_set_size(flash_btn, 236, 40);
        lv_obj_align(flash_btn, LV_ALIGN_BOTTOM_LEFT, 8, -5);  // ends before the corner (corner.h)

        // Check now: the refresh button at the corner's fixed spot
        refresh_button_create(page_container, [](lv_event_t*) {
            services::cloud_ota::force_update_check();
            lv_obj_t* p = lv_obj_get_parent(page_container);
            lv_obj_delete(page_container);
            draw_cloud_ota_page(p);
        });
        lv_obj_set_style_bg_color(flash_btn, theme_color(COLOR_ACCENT_PRIMARY), 0);
        
        btn_lbl = lv_label_create(flash_btn);
        lv_label_set_text(btn_lbl, "INITIATE FIRMWARE FLASH");
        lv_obj_set_style_text_font(btn_lbl, &font_atkinson_14, 0);
        lv_obj_set_style_text_color(btn_lbl, theme_color(COLOR_TEXT_ON_ACCENT), 0);
        lv_obj_center(btn_lbl);

        if (!info.update_available) {
            lv_obj_add_state(flash_btn, LV_STATE_DISABLED);
            lv_obj_set_style_bg_color(flash_btn, theme_color(COLOR_TEXT_MUTED), 0);
        }

        lv_obj_add_event_cb(flash_btn, flash_confirm_cb, LV_EVENT_CLICKED, NULL);
    }

} // namespace ui
