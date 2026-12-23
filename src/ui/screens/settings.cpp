#include "settings.h"
#include "../layout.h"
#include "../keyboard.h"
#include "../status_bar.h"
#include "../sidebar.h"
#include "../corner.h"
#include "../ui.h"
#include "../theme.h"
#include "../privacy.h"
#include "../fonts.h"
#include "../../core/local_time.h"
#include "../../config/config.h"
#include "../../config/config_validation.h"
#include "../../services/aprs_manager.h"
#include "../../hw/display.h"
#include "../../hw/touch.h"
#include "../../hw/board.h"
#include "../../hw/addons.h"
#include "touch_cal.h"
#include "../../services/display_manager.h"
#include "../../services/power_policy.h"
#include "../../services/profile_manager.h"
#include "../../core/edition_gen.h"
#include <Arduino.h>
#include <string.h>
#include <vector>
#include "../../services/ota_manager.h"

namespace ui {

    static lv_obj_t* scr = nullptr;
    static lv_obj_t* form = nullptr;
    static SettingsCallbacks callbacks{};

    static lv_obj_t* ta_call = nullptr;
    static lv_obj_t* ta_grid = nullptr;
    static lv_obj_t* ta_ssid = nullptr;
    static lv_obj_t* ta_pw = nullptr;
    static lv_obj_t* lbl_pw_masked = nullptr;
    static lv_obj_t* btn_pw_eye = nullptr;
    static lv_obj_t* lbl_tz = nullptr;
    static lv_obj_t* slider_bright = nullptr;
    static lv_obj_t* btn_save = nullptr;
    static lv_obj_t* btn_theme = nullptr;
    static lv_obj_t* lbl_theme = nullptr;

    static lv_obj_t* btn_minus = nullptr;
    static lv_obj_t* btn_plus = nullptr;

    static lv_obj_t* cb_auto_bright = nullptr;
    static lv_obj_t* cb_aprs = nullptr;  // APRS on/off
    static lv_obj_t* cb_cycle = nullptr;  // screen cycling on/off
    static lv_obj_t* cb_pass = nullptr;  // LED satellite pass alerts on/off
    static lv_obj_t* lbl_power = nullptr;  // power save level, tap to change (Off, Saver, Max)
    static lv_obj_t* cb_stepup = nullptr;  // raise the level on a low battery
    static uint8_t pending_power = 0;
    static uint8_t power_at_open = 0;  // the Status panel's picker may change the level while this page is open:
    static bool stepup_at_open = true;  // Save writes these two only when changed here
    static const char* power_name(uint8_t l) {
        static const char* const NAMES[] = {"Off", "Saver", "Max", "Rover"};  // services::power::Level
        return l <= services::power::STORED_MAX ? NAMES[l] : "Off";
    }
    static bool pending_auto_brightness = false;
    
    // Layout bindings for timeout modifier row
    static lv_obj_t* btn_timeout_minus = nullptr;
    static lv_obj_t* btn_timeout_plus = nullptr;
    static lv_obj_t* lbl_timeout = nullptr;

    static lv_obj_t* btn_exit = nullptr;
    static lv_obj_t* btn_calibrate = nullptr;  // resistive touch only
    static lv_obj_t* btn_reboot = nullptr;
    static bool pw_visible = false;

    static lv_obj_t* btn_profile = nullptr;
    static lv_obj_t* lbl_profile = nullptr;
    static std::vector<String> profile_list;
    static int current_profile_idx = -1;

    static int8_t pending_tz_offset_hh = 0;
    static uint8_t pending_theme_id = 0;
    static uint8_t pending_timeout_min = 5; 
    static char pending_owm_api_key[41] = "";

    static void auto_bright_changed(lv_event_t* e) {
        lv_obj_t* cb = (lv_obj_t*)lv_event_get_target(e);
        pending_auto_brightness = lv_obj_has_state(cb, LV_STATE_CHECKED);

        if (pending_auto_brightness) {
            lv_obj_add_state(slider_bright, LV_STATE_DISABLED);
            services::display_manager::force_ldr_sample(); // Kickstart the sensor right away
        } else {
            lv_obj_remove_state(slider_bright, LV_STATE_DISABLED);
            // Snap back to slider position when reverting to manual
            services::display_manager::set_brightness((uint8_t)lv_slider_get_value(slider_bright));
        }
    }

    static void settings_refresh_theme() {
        if (!scr || !form) return;

        lv_color_t bg_app = theme_color(COLOR_BG_APP);
        lv_color_t bg_panel = theme_color(COLOR_BG_PANEL);
        lv_color_t txt_main = theme_color(COLOR_TEXT_MAIN);
        lv_color_t txt_muted = theme_color(COLOR_TEXT_MUTED);
        lv_color_t accent = theme_color(COLOR_ACCENT_PRIMARY);
        lv_color_t border = theme_color(COLOR_BORDER);

        lv_obj_set_style_bg_color(scr, bg_app, 0);
        lv_obj_set_style_bg_color(form, bg_app, 0);

        // Safely map scrollbar tracking colors using valid standard selectors
        lv_obj_set_style_bg_color(form, border, LV_PART_SCROLLBAR);
        lv_obj_set_style_bg_color(form, accent, (lv_style_selector_t)LV_PART_SCROLLBAR | LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(form, LV_OPA_COVER, LV_PART_SCROLLBAR);

        if (ta_call) { lv_obj_set_style_bg_color(ta_call, bg_panel, 0); lv_obj_set_style_text_color(ta_call, txt_main, 0); lv_obj_set_style_border_color(ta_call, border, 0); }
        if (ta_grid) { lv_obj_set_style_bg_color(ta_grid, bg_panel, 0); lv_obj_set_style_text_color(ta_grid, txt_main, 0); lv_obj_set_style_border_color(ta_grid, border, 0); }
        if (ta_ssid) { lv_obj_set_style_bg_color(ta_ssid, bg_panel, 0); lv_obj_set_style_text_color(ta_ssid, txt_main, 0); lv_obj_set_style_border_color(ta_ssid, border, 0); }
        if (ta_pw)   { lv_obj_set_style_bg_color(ta_pw, bg_panel, 0);   lv_obj_set_style_text_color(ta_pw, txt_main, 0);   lv_obj_set_style_border_color(ta_pw, border, 0); }

        if (lbl_pw_masked) lv_obj_set_style_text_color(lbl_pw_masked, txt_muted, 0);
        if (btn_pw_eye)    lv_obj_set_style_text_color(btn_pw_eye, accent, 0);
        if (lbl_tz)        lv_obj_set_style_text_color(lbl_tz, txt_main, 0);
        if (lbl_timeout)   lv_obj_set_style_text_color(lbl_timeout, txt_main, 0);

        if (btn_theme)     { lv_obj_set_style_bg_color(btn_theme, bg_panel, 0); lv_obj_set_style_border_color(btn_theme, border, 0); }
        if (lbl_theme)     lv_obj_set_style_text_color(lbl_theme, txt_main, 0);

        if (btn_profile)   { lv_obj_set_style_bg_color(btn_profile, bg_panel, 0); lv_obj_set_style_border_color(btn_profile, border, 0); }
        if (lbl_profile)   lv_obj_set_style_text_color(lbl_profile, txt_main, 0);

        for (lv_obj_t* cb : {cb_auto_bright, cb_aprs, cb_cycle, cb_pass}) {
            if (!cb) continue;
            lv_obj_set_style_text_color(cb, txt_main, 0);
            lv_obj_set_style_bg_color(cb, bg_panel, LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(cb, accent, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
            // LVGL's defaults (a blue box, a white tick) don't follow the theme: E-Ink Dark showed a blank box.
            lv_obj_set_style_border_color(cb, border, LV_PART_INDICATOR);
            lv_obj_set_style_border_color(cb, accent, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
            lv_obj_set_style_text_color(cb, theme_color(COLOR_TEXT_ON_ACCENT),
                                        (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
        }

        if (slider_bright) {
            lv_obj_set_style_bg_color(slider_bright, bg_panel, LV_PART_MAIN);
            lv_obj_set_style_bg_color(slider_bright, accent, LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(slider_bright, txt_muted, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_DISABLED);
            lv_obj_set_style_bg_color(slider_bright, txt_main, LV_PART_KNOB);
            lv_obj_set_style_bg_color(slider_bright, txt_muted, (lv_style_selector_t)LV_PART_KNOB | LV_STATE_DISABLED);
        }

        auto style_btn_row = [&](lv_obj_t* b) {
            if (!b) return;
            lv_obj_set_style_bg_color(b, bg_panel, 0);
            lv_obj_set_style_border_color(b, border, 0);
            lv_obj_set_style_border_width(b, 1, 0);
            lv_obj_t* lbl = lv_obj_get_child(b, 0);
            if (lbl) lv_obj_set_style_text_color(lbl, txt_main, 0);
        };

        style_btn_row(btn_minus);
        style_btn_row(btn_plus);
        style_btn_row(btn_timeout_minus);
        style_btn_row(btn_timeout_plus);
        style_btn_row(btn_exit);
        style_btn_row(btn_calibrate);

        if (btn_reboot) {
            lv_obj_set_style_bg_color(btn_reboot, theme_color(COLOR_BAND_POOR), 0);
            lv_obj_t* lbl = lv_obj_get_child(btn_reboot, 0);
            if (lbl) lv_obj_set_style_text_color(lbl, bg_app, 0);
        }

        if (btn_save) {
            lv_obj_t* label = lv_obj_get_child(btn_save, 0);
            if (strcmp(lv_label_get_text(label), "SAVE") == 0) {
                lv_obj_set_style_bg_color(btn_save, accent, 0);
                lv_obj_set_style_text_color(label, bg_app, 0);
            }
        }

        uint32_t child_count = lv_obj_get_child_count(form);
        for (uint32_t i = 0; i < child_count; i++) {
            lv_obj_t* child = lv_obj_get_child(form, i);
            if (lv_obj_get_class(child) == &lv_label_class) {
                lv_obj_set_style_text_color(child, txt_muted, 0);
            }
        }
    }

    static void render_tz(int8_t hh) {
        char buf[12];
        if (config::get().tz_auto) {
            // Automatic (web console): the offset in use, from the weather service once it has reported one
            // (+5.5, +5.75 for Nepal); -/+ are disabled and the row says "(Auto)".
            const int m = local_time::offset_min(), a = abs(m);
            if (a % 60 == 0) snprintf(buf, sizeof(buf), "%c%d", m < 0 ? '-' : '+', a / 60);
            else if (a % 30 == 0) snprintf(buf, sizeof(buf), "%c%d.5", m < 0 ? '-' : '+', a / 60);
            else snprintf(buf, sizeof(buf), "%c%d.%02d", m < 0 ? '-' : '+', a / 60, (a % 60) * 100 / 60);
        } else {
            int whole = hh / 2;
            int half = abs(hh % 2) * 5;
            snprintf(buf, sizeof(buf), "%+d.%d", whole, half);
        }
        if (lbl_tz) lv_label_set_text(lbl_tz, buf);
    }

    static void render_timeout() {
        if (!lbl_timeout) return;
        if (pending_timeout_min == 0) {
            lv_label_set_text(lbl_timeout, "Never");
        } else {
            lv_label_set_text_fmt(lbl_timeout, "%d min", pending_timeout_min);
        }
    }

    static void theme_clicked(lv_event_t* e) {
        pending_theme_id = (pending_theme_id + 1) % THEME_COUNT;
        if (lbl_theme) {
            lv_label_set_text(lbl_theme, theme_get_name(pending_theme_id));
        }
    }

    static void profile_clicked(lv_event_t* e) {
        if (profile_list.empty()) return;

        current_profile_idx = (current_profile_idx + 1) % profile_list.size();
        String name = profile_list[current_profile_idx];

        if (lbl_profile) {
            String clean_name = name;
            clean_name.replace("_", " ");
            lv_label_set_text(lbl_profile, clean_name.c_str());
        }

        config::Config p_data;
        if (services::profile_manager::read_profile(name.c_str(), p_data, services::profile_manager::Secrets::LiveFallback)) {
            if (ta_call) lv_textarea_set_text(ta_call, p_data.callsign);
            if (ta_grid) lv_textarea_set_text(ta_grid, p_data.grid);
            if (ta_ssid) lv_textarea_set_text(ta_ssid, p_data.wifi_ssid);
            if (ta_pw)   lv_textarea_set_text(ta_pw, p_data.wifi_password);
            if (slider_bright) lv_slider_set_value(slider_bright, p_data.brightness, LV_ANIM_OFF);
            if (cb_auto_bright) {
                if (p_data.auto_brightness) lv_obj_add_state(cb_auto_bright, LV_STATE_CHECKED);
                else lv_obj_remove_state(cb_auto_bright, LV_STATE_CHECKED);
            }
            if (cb_aprs) lv_obj_set_state(cb_aprs, LV_STATE_CHECKED, p_data.aprs_enabled);
            if (cb_cycle) lv_obj_set_state(cb_cycle, LV_STATE_CHECKED, p_data.cycle_enabled);
            if (cb_pass) lv_obj_set_state(cb_pass, LV_STATE_CHECKED, p_data.pass_alert_enabled);
            if (cb_stepup) lv_obj_set_state(cb_stepup, LV_STATE_CHECKED, p_data.power_stepup);
            pending_power = p_data.power_level;
            if (lbl_power) lv_label_set_text(lbl_power, power_name(pending_power));

            pending_theme_id = p_data.theme_id;
            if (lbl_theme) lv_label_set_text(lbl_theme, theme_get_name(pending_theme_id));

            pending_tz_offset_hh = p_data.tz_offset_hh;
            render_tz(pending_tz_offset_hh);
            
            pending_timeout_min = p_data.screen_timeout_min;
            render_timeout();

            strncpy(pending_owm_api_key, p_data.openweather_api_key, sizeof(pending_owm_api_key) - 1);
        }
    }

    static void show_pw(bool visible) {
        pw_visible = visible;
        lv_label_set_text(btn_pw_eye, visible ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
        if (visible) {
            lv_obj_set_hidden(ta_pw, false);
            lv_obj_set_hidden(lbl_pw_masked, true);
        } else {
            lv_obj_set_hidden(ta_pw, true);
            lv_obj_set_hidden(lbl_pw_masked, false);
        }
    }

    static void open_kb_for(lv_obj_t* target, KeyboardMode mode) {
        static lv_obj_t* current_target = nullptr;
        current_target = target;

        KeyboardCallbacks kcb;
        kcb.on_accept = [](const char* t) {
            if (current_target) lv_textarea_set_text(current_target, t);
        };
        kcb.on_cancel = []{};

        keyboard_show(mode, lv_textarea_get_text(target), kcb);
    }

    static void tz_minus(lv_event_t*) {
        pending_tz_offset_hh = config::clamp_tz_hh((int)pending_tz_offset_hh - 1);
        render_tz(pending_tz_offset_hh);
    }

    static void tz_plus(lv_event_t*) {
        pending_tz_offset_hh = config::clamp_tz_hh((int)pending_tz_offset_hh + 1);
        render_tz(pending_tz_offset_hh);
    }

    static void timeout_minus(lv_event_t*) {
        if (pending_timeout_min > 0) pending_timeout_min--;
        render_timeout();
    }

    static void timeout_plus(lv_event_t*) {
        if (pending_timeout_min < 120) pending_timeout_min++;
        render_timeout();
    }

    static void bright_changed(lv_event_t* e) {
        lv_obj_t* slider = (lv_obj_t*)lv_event_get_target(e);
        uint8_t current_val = (uint8_t)lv_slider_get_value(slider);
        services::display_manager::set_brightness(current_val);
    }

    static void save_clicked(lv_event_t*) {
        // A chosen profile is applied in full (macros, DX servers, ...), then the form on top.
        bool profile_wifi = false;  // the profile's WiFi differs: restart below, like the form's
        const bool applied =
            current_profile_idx >= 0 &&
            services::profile_manager::apply_profile_to_live(profile_list[current_profile_idx].c_str(), &profile_wifi);
        const auto& c = config::get();
        bool modified = applied;
        bool new_auto_bright = lv_obj_has_state(cb_auto_bright, LV_STATE_CHECKED);
        const bool new_aprs = lv_obj_has_state(cb_aprs, LV_STATE_CHECKED);
        const bool new_cycle = lv_obj_has_state(cb_cycle, LV_STATE_CHECKED);
        const bool new_pass_alert = lv_obj_has_state(cb_pass, LV_STATE_CHECKED);
        const bool new_stepup = lv_obj_has_state(cb_stepup, LV_STATE_CHECKED);

        const char* new_call = lv_textarea_get_text(ta_call);
        const char* new_grid = lv_textarea_get_text(ta_grid);
        const char* new_ssid = lv_textarea_get_text(ta_ssid);
        const char* new_pass = lv_textarea_get_text(ta_pw);
        uint8_t new_bright = (uint8_t)lv_slider_get_value(slider_bright);

        if (!modified && (strcmp(c.callsign, new_call) != 0 ||
                          strcmp(c.grid, new_grid) != 0 ||
                          strcmp(c.wifi_ssid, new_ssid) != 0 ||
                          strcmp(c.wifi_password, new_pass) != 0 ||
                          strcmp(c.openweather_api_key, pending_owm_api_key) != 0 ||
                          c.tz_offset_hh != pending_tz_offset_hh ||
                          c.brightness != new_bright ||
                          c.auto_brightness != new_auto_bright ||
                          c.aprs_enabled != new_aprs ||
                          c.cycle_enabled != new_cycle ||
                          c.pass_alert_enabled != new_pass_alert ||
                          pending_power != power_at_open ||
                          new_stepup != stepup_at_open ||
                          c.theme_id != pending_theme_id ||
                          c.screen_timeout_min != pending_timeout_min)) {
            modified = true;
        }

        lv_obj_t* lbl = lv_obj_get_child(btn_save, 0);
        // New WiFi details take effect only after a restart (as config::wifi_changed() for the web
        // console); compared here without a sizeof(config::Config) copy on the stack.
        const bool wifi_new =
            profile_wifi || strcmp(c.wifi_ssid, new_ssid) != 0 || strcmp(c.wifi_password, new_pass) != 0;

        if (modified) {
            auto& mc = config::mutable_get();

            strncpy(mc.callsign, new_call, sizeof(mc.callsign) - 1);
            config::normalize_callsign(mc.callsign, sizeof(mc.callsign));

            strncpy(mc.grid, new_grid, sizeof(mc.grid) - 1);
            config::normalize_grid(mc.grid, sizeof(mc.grid));

            strncpy(mc.wifi_ssid, new_ssid, sizeof(mc.wifi_ssid) - 1);
            strncpy(mc.wifi_password, new_pass, sizeof(mc.wifi_password) - 1);
            strncpy(mc.openweather_api_key, pending_owm_api_key, sizeof(mc.openweather_api_key) - 1);

            mc.tz_offset_hh = pending_tz_offset_hh;
            mc.brightness = new_bright;
            mc.auto_brightness = new_auto_bright;
            const bool aprs_changed = mc.aprs_enabled != new_aprs;
            mc.aprs_enabled = new_aprs;
            mc.cycle_enabled = new_cycle;  // ui/screen_cycle.cpp follows the setting
            mc.pass_alert_enabled = new_pass_alert;  // space_manager follows it within 5 s
            if (pending_power != power_at_open) mc.power_level = pending_power;  // power_save: the owner's pick
            if (new_stepup != stepup_at_open) mc.power_stepup = new_stepup;
            power_at_open = mc.power_level;
            stepup_at_open = mc.power_stepup;
            mc.theme_id = pending_theme_id;
            mc.screen_timeout_min = pending_timeout_min; 

            config::save();
            if (aprs_changed) {
                if (new_aprs) services::AprsManager::start();
                else services::AprsManager::stop();
            }

            ui_refresh_theme();
            settings_refresh_theme();

            lv_label_set_text(lbl, wifi_new ? "SAVED - RESTARTING" : "SAVED!");
            lv_obj_set_style_bg_color(btn_save, theme_color(COLOR_SUCCESS), 0);
            lv_obj_set_style_text_color(lbl, theme_color(COLOR_TEXT_ON_SUCCESS), 0);
            if (wifi_new) {
                Serial.println("[Wi-Fi] New network settings saved: restarting to join");
                lv_timer_t* t = lv_timer_create([](lv_timer_t*) { services::ota_manager::restart_requested(); }, 1500, nullptr);
                lv_timer_set_repeat_count(t, 1);
            }
        } else {
            lv_label_set_text(lbl, "NO CHANGES");
        }
    }

    static void power_clicked(lv_event_t*) {
        {  // the next level in the picker's order: Off, Saver, Rover, Max
            using services::power::PICKER;
            const size_t n = sizeof(PICKER) / sizeof(PICKER[0]);
            size_t i = 0;
            while (i < n && PICKER[i] != pending_power) i++;
            pending_power = PICKER[(i + 1) % n];
        }
        lv_label_set_text(lbl_power, power_name(pending_power));
    }

    // Leaving deletes this page: not from inside its own button's event, so after it (lv_async_call).
    static void exit_clicked(lv_event_t*) {
        lv_async_call([](void*) { if (callbacks.on_exit) callbacks.on_exit(); }, nullptr);
    }
    static void reboot_clicked(lv_event_t*) { if (callbacks.on_reboot) callbacks.on_reboot(); }

    static lv_obj_t* touch_row = nullptr;  // the Touch row (screenshot build scrolls to it)

#ifdef QRP_SCREEN_TOOLS
    void settings_debug_show_touch() {
        if (scr && touch_row) lv_obj_scroll_to_view(touch_row, LV_ANIM_OFF);
    }
#endif

    static lv_obj_t* make_label(lv_obj_t* parent, const char* text) {
        lv_obj_t* l = lv_label_create(parent);
        lv_label_set_text(l, text);
        return l;
    }

    lv_obj_t* settings_create(SettingsCallbacks cb) {
        callbacks = cb;
        const auto& c = config::get();

        pending_tz_offset_hh = c.tz_offset_hh;
        pending_theme_id = c.theme_id;
        pending_timeout_min = c.screen_timeout_min;

        profile_list = services::profile_manager::get_profile_list();
        current_profile_idx = -1;

        scr = lv_obj_create(lv_screen_active());
        lv_obj_set_size(scr, SCREEN_W, CONTENT_H);
        lv_obj_align(scr, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_border_width(scr, 0, 0);
        lv_obj_set_style_pad_all(scr, 0, 0);
        lv_obj_set_scrollable(scr, false);

        status_bar_set_title(menu_label(DEST_SETTINGS));

        form = lv_obj_create(scr);
        lv_obj_set_size(form, SCREEN_W, CONTENT_H);
        lv_obj_align(form, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_border_width(form, 0, 0);
        lv_obj_set_style_pad_all(form, 8, 0);
        lv_obj_set_style_pad_bottom(form, CORNER_H + 8, 0);  // the last row scrolls clear of the home corner
        lv_obj_set_flex_flow(form, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scroll_dir(form, LV_DIR_VER);

        // Standard, stable LVGL 9 scrollbar thickness configuration
        lv_obj_set_scrollbar_mode(form, LV_SCROLLBAR_MODE_ON);
        lv_obj_set_style_width(form, 6, LV_PART_SCROLLBAR); 
        lv_obj_set_style_radius(form, 3, LV_PART_SCROLLBAR);
        lv_obj_set_style_pad_right(form, 2, LV_PART_SCROLLBAR);

        make_label(form, "Callsign");
        ta_call = lv_textarea_create(form);
        lv_textarea_set_one_line(ta_call, true);
        lv_textarea_set_max_length(ta_call, 11);
        lv_textarea_set_text(ta_call, c.callsign);
        lv_obj_set_width(ta_call, 250); // Trimmed to open a 50px vertical swipe-to-scroll lane
        lv_obj_add_event_cb(ta_call, [](lv_event_t* e){ open_kb_for((lv_obj_t*)lv_event_get_target(e), KB_CALLSIGN); }, LV_EVENT_FOCUSED, NULL);

        make_label(form, "Grid Square");
        ta_grid = lv_textarea_create(form);
        lv_textarea_set_one_line(ta_grid, true);
        lv_textarea_set_max_length(ta_grid, 6);
        lv_textarea_set_text(ta_grid, c.grid);
        lv_obj_set_width(ta_grid, 250); // Swipe lane clearance
        lv_obj_add_event_cb(ta_grid, [](lv_event_t* e){ open_kb_for((lv_obj_t*)lv_event_get_target(e), KB_GRID); }, LV_EVENT_FOCUSED, NULL);

        make_label(form, "WiFi SSID");
        ta_ssid = lv_textarea_create(form);
        lv_textarea_set_one_line(ta_ssid, true);
        lv_textarea_set_text(ta_ssid, c.wifi_ssid);
        if (privacy::SCREENSHOT_BUILD) lv_textarea_set_password_mode(ta_ssid, true);  // dots, same contents
        lv_obj_set_width(ta_ssid, 250); // Swipe lane clearance
        lv_obj_add_event_cb(ta_ssid, [](lv_event_t* e){ open_kb_for((lv_obj_t*)lv_event_get_target(e), KB_TEXT); }, LV_EVENT_FOCUSED, NULL);

        {
            lv_obj_t* row = lv_obj_create(form);
            lv_obj_set_size(row, 250, 44); // Contained row width to support swipe track
            lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(row, 0, 0);
            lv_obj_set_style_pad_all(row, 0, 0);
            make_label(row, "WiFi Password");

            ta_pw = lv_textarea_create(row);
            lv_textarea_set_one_line(ta_pw, true);
            lv_textarea_set_text(ta_pw, c.wifi_password);
            lv_obj_set_size(ta_pw, 210, 26); 
            lv_obj_align(ta_pw, LV_ALIGN_BOTTOM_LEFT, 0, 0);
            lv_obj_set_hidden(ta_pw, true);
            lv_obj_add_event_cb(ta_pw, [](lv_event_t* e){ open_kb_for((lv_obj_t*)lv_event_get_target(e), KB_TEXT); }, LV_EVENT_FOCUSED, NULL);

            lbl_pw_masked = lv_label_create(row);
            lv_obj_set_style_text_font(lbl_pw_masked, &font_jetbrains_14, 0);
            lv_label_set_text(lbl_pw_masked, "********");
            lv_obj_align(lbl_pw_masked, LV_ALIGN_BOTTOM_LEFT, 4, -4);

            btn_pw_eye = lv_label_create(row);
            lv_label_set_text(btn_pw_eye, LV_SYMBOL_EYE_OPEN);
            lv_obj_align(btn_pw_eye, LV_ALIGN_BOTTOM_RIGHT, -4, -4);
            lv_obj_set_clickable(btn_pw_eye, true);
            lv_obj_add_event_cb(btn_pw_eye, [](lv_event_t*){ show_pw(!pw_visible); }, LV_EVENT_CLICKED, NULL);
        }

        {
            lv_obj_t* row = lv_obj_create(form);
            lv_obj_set_size(row, 270, 44); // Truncated to safe width limits
            lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(row, 0, 0);
            lv_obj_set_style_pad_all(row, 0, 0);
            const bool tz_auto = config::get().tz_auto;
            make_label(row, tz_auto ? "UTC Offset (Auto)" : "UTC Offset (Hours)");

            btn_minus = lv_button_create(row);
            lv_obj_set_size(btn_minus, 36, 26);
            lv_obj_align(btn_minus, LV_ALIGN_BOTTOM_LEFT, 130, 0);
            lv_obj_add_event_cb(btn_minus, tz_minus, LV_EVENT_CLICKED, NULL);
            lv_obj_t* mlbl = lv_label_create(btn_minus); lv_label_set_text(mlbl, "-"); lv_obj_center(mlbl);
            lv_obj_set_style_text_font(mlbl, &font_atkinson_14, 0);

            lbl_tz = lv_label_create(row);
            render_tz(pending_tz_offset_hh);
            lv_obj_align(lbl_tz, LV_ALIGN_BOTTOM_LEFT, 180, -4);
            lv_obj_set_style_text_font(lbl_tz, &font_jetbrains_14, 0);

            btn_plus = lv_button_create(row);
            lv_obj_set_size(btn_plus, 36, 26);
            lv_obj_align(btn_plus, LV_ALIGN_BOTTOM_LEFT, 230, 0);
            lv_obj_add_event_cb(btn_plus, tz_plus, LV_EVENT_CLICKED, NULL);
            lv_obj_t* plbl = lv_label_create(btn_plus); lv_label_set_text(plbl, "+"); lv_obj_center(plbl);
            lv_obj_set_style_text_font(plbl, &font_atkinson_14, 0);
            if (tz_auto) {  // set in the web console: the station's time zone
                for (lv_obj_t* b : {btn_minus, btn_plus}) {
                    lv_obj_add_state(b, LV_STATE_DISABLED);
                    lv_obj_set_style_opa(b, LV_OPA_40, LV_STATE_DISABLED);
                }
            }
        }

        {
            lv_obj_t* row = lv_obj_create(form);
            lv_obj_set_size(row, 270, 44); // Truncated to safe width limits
            lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(row, 0, 0);
            lv_obj_set_style_pad_all(row, 0, 0);
            make_label(row, "Screen Sleep Timer");

            btn_timeout_minus = lv_button_create(row);
            lv_obj_set_size(btn_timeout_minus, 36, 26);
            lv_obj_align(btn_timeout_minus, LV_ALIGN_BOTTOM_LEFT, 130, 0);
            lv_obj_add_event_cb(btn_timeout_minus, timeout_minus, LV_EVENT_CLICKED, NULL);
            lv_obj_t* mlbl = lv_label_create(btn_timeout_minus); lv_label_set_text(mlbl, "-"); lv_obj_center(mlbl);
            lv_obj_set_style_text_font(mlbl, &font_atkinson_14, 0);

            lbl_timeout = lv_label_create(row);
            render_timeout();
            lv_obj_align(lbl_timeout, LV_ALIGN_BOTTOM_LEFT, 175, -4);
            lv_obj_set_style_text_font(lbl_timeout, &font_jetbrains_14, 0);

            btn_timeout_plus = lv_button_create(row);
            lv_obj_set_size(btn_timeout_plus, 36, 26);
            lv_obj_align(btn_timeout_plus, LV_ALIGN_BOTTOM_LEFT, 230, 0);
            lv_obj_add_event_cb(btn_timeout_plus, timeout_plus, LV_EVENT_CLICKED, NULL);
            lv_obj_t* plbl = lv_label_create(btn_timeout_plus); lv_label_set_text(plbl, "+"); lv_obj_center(plbl);
            lv_obj_set_style_text_font(plbl, &font_atkinson_14, 0);
        }

        // Power save: the level (the Status panel's picker sets the same setting) and the low-battery step-up.
        {
            pending_power = power_at_open = c.power_level;
            stepup_at_open = c.power_stepup;
            lv_obj_t* row = lv_obj_create(form);
            lv_obj_set_size(row, 270, 44);
            lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(row, 0, 0);
            lv_obj_set_style_pad_all(row, 0, 0);
            make_label(row, "Power Save");
            lv_obj_t* btn = lv_button_create(row);
            lv_obj_set_size(btn, 136, 26);
            lv_obj_align(btn, LV_ALIGN_BOTTOM_LEFT, 130, 0);
            lv_obj_add_event_cb(btn, power_clicked, LV_EVENT_CLICKED, NULL);
            lbl_power = lv_label_create(btn);
            lv_label_set_text(lbl_power, power_name(pending_power));
            lv_obj_set_style_text_font(lbl_power, &font_atkinson_14, 0);
            lv_obj_center(lbl_power);

            cb_stepup = lv_checkbox_create(form);
            lv_checkbox_set_text(cb_stepup, " Raise it on a low battery");
            lv_obj_set_style_text_font(cb_stepup, &font_atkinson_14, 0);
            lv_obj_set_state(cb_stepup, LV_STATE_CHECKED, c.power_stepup);
            if (!hw::addons::ina219_address()) {  // hw/inventory: no battery monitor, the step-up can't work
                lv_checkbox_set_text(cb_stepup, " Low-battery raise: no battery monitor");
                lv_obj_add_state(cb_stepup, LV_STATE_DISABLED);
            }
        }

        // Without a light sensor auto brightness can't work (display_manager ignores it): off here, so the slider
        // works even when a profile from another board turned it on (review 2026-12-03: both were locked).
        pending_auto_brightness = c.auto_brightness && hw::board::active().ldr_gpio >= 0;

        // Container row for label and checkbox
        lv_obj_t* br_row = lv_obj_create(form);
        lv_obj_set_size(br_row, 250, 24);
        lv_obj_set_style_bg_opa(br_row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(br_row, 0, 0);
        lv_obj_set_style_pad_all(br_row, 0, 0);

        make_label(br_row, "Brightness");

        cb_auto_bright = lv_checkbox_create(br_row);
        lv_checkbox_set_text(cb_auto_bright, " Auto");
        lv_obj_set_style_text_font(cb_auto_bright, &font_atkinson_14, 0);
        lv_obj_align(cb_auto_bright, LV_ALIGN_RIGHT_MID, 0, 0);
        if (pending_auto_brightness) lv_obj_add_state(cb_auto_bright, LV_STATE_CHECKED);
        lv_obj_add_event_cb(cb_auto_bright, auto_bright_changed, LV_EVENT_VALUE_CHANGED, NULL);
        if (hw::board::active().ldr_gpio < 0) {  // hw/inventory: this board has no light sensor
            lv_checkbox_set_text(cb_auto_bright, " no light sensor");
            lv_obj_add_state(cb_auto_bright, LV_STATE_DISABLED);
        }

        slider_bright = lv_slider_create(form);
        lv_slider_set_range(slider_bright, 10, 255);
        lv_slider_set_value(slider_bright, c.brightness, LV_ANIM_OFF);
        lv_obj_set_width(slider_bright, 250);
        if (pending_auto_brightness) lv_obj_add_state(slider_bright, LV_STATE_DISABLED);
        lv_obj_add_event_cb(slider_bright, bright_changed, LV_EVENT_VALUE_CHANGED, NULL);

        // Touch calibration (resistive boards); opens its own full screen and comes back here.
        {
            lv_obj_t* row = lv_obj_create(form);
            touch_row = row;
            lv_obj_set_size(row, 250, 44);
            lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(row, 0, 0);
            lv_obj_set_style_pad_all(row, 0, 0);
            make_label(row, "Touch");
            lv_obj_t* state = lv_label_create(row);
            lv_obj_set_style_text_font(state, &font_atkinson_14, 0);
            lv_obj_set_style_text_color(state, theme_color(COLOR_TEXT_MUTED), 0);
            if (touch_resistive()) {
                lv_obj_t* btn = btn_calibrate = lv_button_create(row);
                lv_obj_set_size(btn, 100, 26);
                lv_obj_align(btn, LV_ALIGN_BOTTOM_LEFT, 0, 0);
                lv_obj_add_event_cb(btn, [](lv_event_t*) {
                    lv_async_call([](void*) { ui::touch_cal_open(ui::PAGE_SETTINGS); }, nullptr);  // deletes this page
                },
                                    LV_EVENT_CLICKED, NULL);
                lv_obj_t* bl = lv_label_create(btn);
                lv_label_set_text(bl, "Calibrate");
                lv_obj_set_style_text_font(bl, &font_atkinson_14, 0);
                lv_obj_center(bl);
                lv_label_set_text(state, touch_calibrated() ? "calibrated" : "board values");
                lv_obj_align(state, LV_ALIGN_BOTTOM_LEFT, 112, -4);
            } else {
                lv_label_set_text(state, touch_available() ? "not needed (capacitive)" : "no touch chip");
                lv_obj_align(state, LV_ALIGN_BOTTOM_LEFT, 0, -4);
            }
        }

        // Services: switched in the field without the web console.
        lv_obj_t* svc_row = lv_obj_create(form);
        lv_obj_set_size(svc_row, 250, 52);
        lv_obj_set_style_bg_opa(svc_row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(svc_row, 0, 0);
        lv_obj_set_style_pad_all(svc_row, 0, 0);
        cb_aprs = lv_checkbox_create(svc_row);
        lv_checkbox_set_text(cb_aprs, " APRS");
        lv_obj_set_style_text_font(cb_aprs, &font_atkinson_14, 0);
        lv_obj_align(cb_aprs, LV_ALIGN_TOP_LEFT, 0, 2);
        lv_obj_set_state(cb_aprs, LV_STATE_CHECKED, c.aprs_enabled);
        cb_cycle = lv_checkbox_create(svc_row);
        lv_checkbox_set_text(cb_cycle, " Cycle screens");
        lv_obj_set_style_text_font(cb_cycle, &font_atkinson_14, 0);
        lv_obj_align(cb_cycle, LV_ALIGN_TOP_RIGHT, 0, 2);
        lv_obj_set_state(cb_cycle, LV_STATE_CHECKED, c.cycle_enabled);
        cb_pass = lv_checkbox_create(svc_row);
        lv_checkbox_set_text(cb_pass, " Satellite pass alerts (LED)");
        lv_obj_set_style_text_font(cb_pass, &font_atkinson_14, 0);
        lv_obj_align(cb_pass, LV_ALIGN_BOTTOM_LEFT, 0, -2);
        lv_obj_set_state(cb_pass, LV_STATE_CHECKED, c.pass_alert_enabled);
        // What this edition leaves out (docs/features.toml) is hidden; the box keeps the setting, so Save keeps it.
        lv_obj_set_hidden(cb_aprs, !QRP_HAS(APRS));
        lv_obj_set_hidden(cb_pass, !QRP_HAS(SATELLITES));

        make_label(form, "UI Theme");
        btn_theme = lv_btn_create(form);
        lv_obj_set_width(btn_theme, 250); // Unified width
        lv_obj_set_height(btn_theme, 30);
        lv_obj_set_style_border_width(btn_theme, 1, 0);
        lv_obj_set_style_radius(btn_theme, 4, 0);
        lv_obj_add_event_cb(btn_theme, theme_clicked, LV_EVENT_CLICKED, NULL);

        lbl_theme = lv_label_create(btn_theme);
        lv_label_set_text(lbl_theme, theme_get_name(pending_theme_id));
        lv_obj_set_style_text_font(lbl_theme, &font_atkinson_14, 0);
        lv_obj_center(lbl_theme);

        lv_obj_t* lbl_profile_title = make_label(form, "Staged Deployment Profile");
        lv_obj_set_hidden(lbl_profile_title, !QRP_HAS(PROFILES));
        btn_profile = lv_btn_create(form);
        lv_obj_set_hidden(btn_profile, !QRP_HAS(PROFILES));
        lv_obj_set_width(btn_profile, 250); // Unified width
        lv_obj_set_height(btn_profile, 30);
        lv_obj_set_style_border_width(btn_profile, 1, 0);
        lv_obj_set_style_radius(btn_profile, 4, 0);
        lv_obj_add_event_cb(btn_profile, profile_clicked, LV_EVENT_CLICKED, NULL);

        lbl_profile = lv_label_create(btn_profile);
        lv_label_set_text(lbl_profile, profile_list.empty() ? "No Profiles Found on FS" : "Tap to Cycle Stored Profiles...");
        lv_obj_set_style_text_font(lbl_profile, &font_atkinson_14, 0);
        lv_obj_center(lbl_profile);

        lv_obj_t* spacer = lv_obj_create(form);
        lv_obj_set_size(spacer, 250, 10);
        lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(spacer, 0, 0);

        {
            lv_obj_t* row = lv_obj_create(form);
            lv_obj_set_size(row, 280, 44); // Leaves clear 40px right swipe space for bottom row
            lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(row, 0, 0);
            lv_obj_set_style_pad_all(row, 0, 0);

            btn_save = lv_button_create(row);
            lv_obj_set_size(btn_save, 85, 34); // Scaled slightly to safely fit inside the 280px boundary
            lv_obj_align(btn_save, LV_ALIGN_LEFT_MID, 0, 0);
            lv_obj_add_event_cb(btn_save, save_clicked, LV_EVENT_CLICKED, NULL);
            lv_obj_t* slbl = lv_label_create(btn_save); lv_label_set_text(slbl, "SAVE"); lv_obj_center(slbl);
            lv_obj_set_style_text_font(slbl, &font_atkinson_14, 0);

            btn_exit = lv_button_create(row);
            lv_obj_set_size(btn_exit, 85, 34);
            lv_obj_align(btn_exit, LV_ALIGN_CENTER, 0, 0);
            lv_obj_add_event_cb(btn_exit, exit_clicked, LV_EVENT_CLICKED, NULL);
            lv_obj_t* elbl = lv_label_create(btn_exit); lv_label_set_text(elbl, "EXIT"); lv_obj_center(elbl);
            lv_obj_set_style_text_font(elbl, &font_atkinson_14, 0);

            btn_reboot = lv_button_create(row);
            lv_obj_set_size(btn_reboot, 85, 34);
            lv_obj_align(btn_reboot, LV_ALIGN_RIGHT_MID, 0, 0);
            lv_obj_add_event_cb(btn_reboot, reboot_clicked, LV_EVENT_CLICKED, NULL);
            lv_obj_t* rlbl = lv_label_create(btn_reboot); lv_label_set_text(rlbl, "REBOOT"); lv_obj_center(rlbl);
            lv_obj_set_style_text_font(rlbl, &font_atkinson_14, 0);
        }

        settings_refresh_theme();
        return scr;
    }

    bool settings_is_open() { return scr != nullptr; }

    void settings_set_hidden(bool hide) {
        if (scr) lv_obj_set_hidden(scr, hide);
    }

    void settings_destroy() {
        if (scr) {
            // At once, not async: the next page is built right after, and Settings and that page together ran
            // LVGL's pool out (2026-12-03). Callers inside this page's own events go through lv_async_call.
            lv_obj_delete(scr);

            scr = nullptr;
            form = nullptr;
            touch_row = nullptr;
            btn_minus = nullptr;
            btn_plus = nullptr;
            btn_timeout_minus = nullptr;
            cb_aprs = nullptr;
            cb_cycle = nullptr;
            cb_pass = nullptr;
            btn_timeout_plus = nullptr;
            lbl_timeout = nullptr;
            btn_exit = nullptr;
            btn_calibrate = nullptr;
            btn_reboot = nullptr;
            btn_profile = nullptr;
            lbl_profile = nullptr;
        }
    }

}  // namespace ui
