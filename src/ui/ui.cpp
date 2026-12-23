#include "../core/edition_gen.h"
#include "page_built.h"
#include "board_notice.h"
#include "ui.h"
#include "msg_box.h"
#include "layout.h"
#include "status_facts.h"
#include "status_bar.h"
#include "screen_cycle.h"
#include "sidebar.h"
#include "home_button.h"
#include "keyboard.h"
#include "../core/mem_stats.h"
#include "theme.h"
#include "screens/dashboard.h" 
#include "screens/settings.h"
#include "screens/weather.h"
#include "screens/splash.h"
#include "screens/network.h"
#include "screens/spots.h"
#include "screens/xota.h"
#include "screens/aprs_hub.h" 
#include "screens/aprs_radar.h" 
#include "screens/aprs_msg.h"
#include "screens/band_cond.h"
#include "screens/hamalert_view.h"
#include "screens/cloud_ota.h"
#include "screens/satellites.h"
#include "screens/psk_view.h"
#include "screens/world_map.h"
#include "screens/system.h"
#include "screens/gps.h"
#include "../core/mem_stats.h"

static_assert(mem_stats::PAGES == ui::PAGE_TOUCH_CAL + 1, "mem_stats::PAGES: one per ui::LocalPage");
#include "screens/touch_cal.h"
#include "../services/hamalert_manager.h"
#include "../services/aprs_manager.h"
#include "../services/prop_manager.h"
#include "../services/cloud_ota.h"
#include "../services/storm_alert.h"
#include "../hw/led_rgb.h" // RGB LED controller inclusion
#include "fonts.h"
#include "../config/config.h"
#include "../hw/sensor.h"
#include "../core/timekeeper.h"
#include "../core/units.h"
#include "../services/wifi_manager.h"
#include <lvgl.h>
#include <WiFi.h>
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include "../services/ota_manager.h"

namespace ui {

    void ui_init();
    void ui_navigate_local(LocalPage page);
    static void global_ui_timer_cb(lv_timer_t* timer);
    static void sidebar_selection_cb(DestScreen dest);
    static void open_settings_screen();
    static bool full_screen(LocalPage p);
    static void show_menu_button(bool shown);
    void display_update();

    static lv_obj_t* view_container = nullptr;
    static lv_obj_t* status_bar_obj = nullptr;
    static lv_timer_t* global_timer = nullptr;
    static LocalPage active_page = PAGE_DASHBOARD;
    static lv_obj_t* global_home_btn = nullptr; 

    static void global_ui_timer_cb(lv_timer_t* timer) {
        struct tm local{};
        char clock[12];
        const bool synced = timekeeper_get_local_tm(&local);
        units::fmt_clock(clock, sizeof(clock), config::get().clock_12h, synced ? local.tm_hour : -1, local.tm_min, 0,
                         false);
        // 12-hour: "2:05" without AM/PM, like a phone's status bar; "2:05 PM" is 59 px and would
        // cover the settings icon (the clock tile and the other screens show AM/PM).
        if (char* space = strchr(clock, ' ')) *space = '\0';
        status_bar_set_clock(clock);

        const status::Facts f = status::device_facts();  // the web console's status strip reads the same
        status_bar_set_wifi(f.wifi);
        status_bar_set_storm(f.storm, f.storm_silenced);
        status_bar_set_update_available(f.update);  // was never set before v0.4
        status_bar_set_web_files_stale(f.web_files_stale);
        status_bar_set_old_layout(f.old_layout);
    }

    static void sidebar_selection_cb(DestScreen dest) {
        if (active_page == PAGE_SETTINGS) {
            settings_destroy(); 
        }

        if (dest == DEST_DASHBOARD) {
            ui_navigate_local(PAGE_DASHBOARD);
        } else if (dest == DEST_WEATHER) {
            ui_navigate_local(PAGE_WEATHER);
        } else if (dest == DEST_NETWORK) {
            ui_navigate_local(PAGE_NETWORK);
        } else if (dest == DEST_SETTINGS) {
            ui_navigate_local(PAGE_SETTINGS);
        } else if (dest == DEST_SPOTS) { 
            ui_navigate_local(PAGE_SPOTS);
        } else if (dest == DEST_XOTA) { 
            ui_navigate_local(PAGE_XOTA);
        } else if (dest == DEST_APRS) {
            ui_navigate_local(PAGE_APRS); 
        } else if (dest == DEST_PROP) {
            ui_navigate_local(PAGE_BAND_COND);
        } else if (dest == DEST_HAMALERT) {
            ui_navigate_local(PAGE_HAMALERT);
        } else if (dest == DEST_CLOUD_OTA) {
            ui_navigate_local(PAGE_CLOUD_OTA);
        } else if (dest == DEST_SATELLITES) {
            ui_navigate_local(PAGE_SATELLITES);
        } else if (dest == DEST_PSK) {
            ui_navigate_local(PAGE_PSK);
        } else if (dest == DEST_MAP) {
            ui_navigate_local(PAGE_MAP);
        } else if (dest == DEST_GPS) {
            ui_navigate_local(PAGE_GPS);
        } else if (dest == DEST_SYSTEM) {
            ui_navigate_local(PAGE_SYSTEM);
        }
    }

    static void open_settings_screen() {
        sidebar_hide(); 
        if (global_home_btn) {
            lv_obj_set_hidden(global_home_btn, false);
            lv_obj_move_foreground(global_home_btn); 
        }

        SettingsCallbacks scb;
        scb.on_exit = []() {
            settings_destroy();
            ui_navigate_local(PAGE_DASHBOARD);
        };
        scb.on_reboot = []() { services::ota_manager::restart_requested(); };

        settings_create(scb);
        if (global_home_btn) lv_obj_move_foreground(global_home_btn);  // Settings is drawn over the shell
        active_page = PAGE_SETTINGS; 
    }

    void ui_refresh_theme() {
        // The main screen, also when Settings (a screen of its own) is the active one.
        if (view_container) lv_obj_set_style_bg_color(lv_obj_get_screen(view_container), theme_color(COLOR_BG_APP), 0);
        status_bar_refresh_theme();
        if (global_home_btn) lv_obj_set_style_text_color(global_home_btn, theme_color(COLOR_TEXT_MAIN), 0);
        sidebar_rebuild();
    }

    void ui_theme_changed() {
        ui_refresh_theme();
        const bool shell_shown = status_bar_obj && !lv_obj_is_hidden(status_bar_obj);  // not the splash
        if (shell_shown && active_page != PAGE_SETTINGS && !full_screen(active_page)) ui_navigate_local(active_page);
    }

    void ui_init() {
        lv_obj_t* main_screen = lv_screen_active();
        lv_obj_set_style_bg_color(main_screen, theme_color(COLOR_BG_APP), 0);

        view_container = lv_obj_create(main_screen);
        lv_obj_set_size(view_container, SCREEN_W, SCREEN_H);
        lv_obj_align(view_container, LV_ALIGN_TOP_MID, 0, 0);
        lv_obj_set_style_bg_opa(view_container, 0, 0);
        lv_obj_set_style_border_width(view_container, 0, 0);
        lv_obj_set_style_pad_all(view_container, 0, 0);
        lv_obj_set_scrollable(view_container, false);

        StatusBarCallbacks sb_cb;
        sb_cb.on_menu = []() { sidebar_toggle(); };
        sb_cb.on_settings = []() { ui_navigate_local(PAGE_SETTINGS); };
        sb_cb.on_network = []() { ui_navigate_local(PAGE_NETWORK); };
        sb_cb.on_update = []() { ui_navigate_local(PAGE_CLOUD_OTA); };
        sb_cb.on_storm = []() {  // silence the LED, show the weather (ONLINE says when)
            services::storm_alert::silence();
            weather_open_tab(1);
            ui_navigate_local(PAGE_WEATHER);
        };

        status_bar_obj = status_bar_create(main_screen, sb_cb);
        lv_obj_set_hidden(status_bar_obj, true);
        show_menu_button(false);  // not over the splash

        SidebarCallbacks sb_panels;
        sb_panels.on_select = [](DestScreen dest) { sidebar_selection_cb(dest); };

        sidebar_init(main_screen, sb_panels);
        services::PropagationManager::init();
        services::HamAlertManager::start();

        draw_splash_screen(view_container, []() {
            lv_obj_clean(view_container);
            lv_obj_set_hidden(status_bar_obj, false);
            show_menu_button(true);

            lv_obj_set_size(view_container, SCREEN_W, CONTENT_H);
            lv_obj_align(view_container, LV_ALIGN_BOTTOM_MID, 0, 0);

            global_timer = lv_timer_create(global_ui_timer_cb, 500, nullptr);

            // On the system layer, above every dialog's dimming (owner 2026-12-17): its tap and 2 s hold (an SD
            // screenshot, the dialog in it) work over the Status panel too. A tap closes the dialogs, then goes home.
            global_home_btn = home_button_create(lv_layer_sys(), []() {
                if (msg_box::answer_pending()) return;  // the board choice: only its buttons close it
                msg_box::close_all();
                sidebar_hide();  // the menu is on the top layer too
                if (active_page == PAGE_DASHBOARD) return;  // already home: don't rebuild the page
                if (active_page == PAGE_SETTINGS) settings_destroy();
                ui_navigate_local(PAGE_DASHBOARD);
            });

            cycle::init();  // screen cycling (off unless enabled in the settings)
            board_notice::start();  // confirm / mismatch / untested board (v0.3.2)

            if (config::get().aprs_enabled) {
                services::AprsManager::start();
            }

            // Spread out the boot: WiFi, NTP, the solar fetch and the HamAlert/APRS connects all
            // happen in the first seconds (free heap fell to ~6 KB). The automatic update check (a
            // 12 KB task plus TLS) starts two minutes later and, if it fails (usually for heap), is
            // retried every 10 minutes until it succeeds; a manual check runs at once.
            // Not in the screenshot build: at its heap (~800 B left at the check) it restarted the
            // device during captures; the build is never updated over the air.
#ifndef QRP_SCREEN_TOOLS
            lv_timer_create(
                [](lv_timer_t* t) {
                    if (services::cloud_ota::is_check_complete()) {
                        lv_timer_delete(t);
                        return;
                    }
                    // Network busy (another download): try again in 30 s, else every 10 minutes.
                    lv_timer_set_period(t, services::cloud_ota::start_background_check() ? 600000 : 30000);
                },
                120000, nullptr);
#endif

            // Set Stage 4 -> Turn LED faint green to indicate operational readiness
            // (unless the setup hotspot is up: its amber stays)
            hw::led_rgb::set_state(hw::led_rgb::boot_done_state(hw::led_rgb::STATE_BOOT_READY, wifi_manager_setup_hotspot()));

            ui_navigate_local(PAGE_DASHBOARD);
        });
    }

    // Pages that take the whole screen (no status bar, no home button).
    static bool full_screen(LocalPage p) { return p == PAGE_APRS_RADAR || p == PAGE_APRS_MSG || p == PAGE_TOUCH_CAL; }

    // The status bar back and the page area below it.
    // The menu button lives beside the bar (status_bar_menu_button): shown with it, and over the APRS radar.
    static void show_menu_button(bool shown) {
        lv_obj_t* m = status_bar_menu_button();
        if (!m) return;
        lv_obj_set_hidden(m, !shown);
        if (shown) lv_obj_move_foreground(m);
    }

    static void show_shell() {
        if (status_bar_obj) lv_obj_set_hidden(status_bar_obj, false);
        show_menu_button(true);
        lv_obj_set_size(view_container, SCREEN_W, CONTENT_H);
        lv_obj_align(view_container, LV_ALIGN_BOTTOM_MID, 0, 0);
    }

    void ui_navigate_local(LocalPage page) {
        page = page_or_dashboard(page);  // a page this edition leaves out opens the Dashboard (page_built.h)
        // The on-screen keyboard is a modal on the top layer: a page change (home, menu, cycling)
        // closes it, or it stays over the next page.
        keyboard_hide();
        mem_stats::note_page((uint8_t)page);
        if (page == PAGE_SETTINGS) {
            // Already open (the Status panel's Settings button on Settings): nothing to do. A second copy over the
            // first ran LVGL's pool out (review 2026-12-08). The menu destroys it first, so it opens again.
            if (active_page == PAGE_SETTINGS && settings_is_open()) return;
            // Settings is one of the heaviest pages: the page below it goes first (leaving Settings always opens
            // the dashboard), or both together ran LVGL's pool out and the board restarted (2026-12-03, the
            // owner's CYD: lv_draw_add_task on a failed allocation). From a full-screen page (touch
            // calibration) the status bar comes back too.
            if (view_container && active_page != PAGE_SETTINGS) {
                lv_obj_clean(view_container);
                if (full_screen(active_page)) show_shell();
            }
            open_settings_screen();
            return;
        }
        // Settings is a screen of its own on top: close it, or the new page opens hidden behind it.
        if (active_page == PAGE_SETTINGS) settings_destroy();

        active_page = page;
        if (!view_container) return;

        lv_obj_clean(view_container);

        if (full_screen(page)) {
            if (status_bar_obj) lv_obj_set_hidden(status_bar_obj, true);
            // Full-screen pages keep the home corner (and its screenshot hold); touch calibration has none.
            if (global_home_btn) lv_obj_set_hidden(global_home_btn, page == PAGE_TOUCH_CAL);

            lv_obj_set_size(view_container, SCREEN_W, SCREEN_H);
            lv_obj_align(view_container, LV_ALIGN_TOP_MID, 0, 0);

#if QRP_HAS(APRS)
            if (page == PAGE_APRS_RADAR) draw_aprs_radar_page(view_container);
#endif
#if QRP_HAS(APRS) && QRP_HAS(APRS_MSG)
            if (page == PAGE_APRS_MSG) draw_aprs_msg_page(view_container);
#endif
            if (page == PAGE_TOUCH_CAL) draw_touch_cal_page(view_container);
            // The radar keeps the menu button (owner 2026-12-10); APRS Messages has its own controls there.
            show_menu_button(page == PAGE_APRS_RADAR);
            if (global_home_btn) lv_obj_move_foreground(global_home_btn);
            return;
        }

        show_shell();

        if (global_home_btn) {  // every page, the dashboard too: holding it takes a screenshot (v0.3.6)
            lv_obj_set_hidden(global_home_btn, false);
            lv_obj_move_foreground(global_home_btn);
        }
        if (page == PAGE_DASHBOARD) {

            char buf[32];
            snprintf(buf, sizeof(buf), "%s @ %s", config::get().callsign, config::get().grid);
            status_bar_set_title(buf);
            
            lv_obj_set_style_bg_color(view_container, theme_color(COLOR_BG_APP), 0);
            draw_dashboard_page(view_container);
        } else {
#if QRP_HAS(WEATHER)
            if (page == PAGE_WEATHER) {
                status_bar_set_title(menu_label(DEST_WEATHER));
                draw_weather_page(view_container);
                return;
            }
#endif
            if (page == PAGE_NETWORK) {
                status_bar_set_title(menu_label(DEST_NETWORK));
                draw_network_page(view_container);
                return;
            }
#if QRP_HAS(DX)
            if (page == PAGE_SPOTS) {
                status_bar_set_title(menu_label(DEST_SPOTS));
                draw_spots_page(view_container);
                return;
            }
#endif
#if QRP_HAS(XOTA)
            if (page == PAGE_XOTA) {
                status_bar_set_title(menu_label(DEST_XOTA));
                draw_xota_page(view_container);
                return;
            }
#endif
#if QRP_HAS(APRS)
            if (page == PAGE_APRS) {
                draw_aprs_hub_page(view_container);
                return;
            }
#endif
#if QRP_HAS(BANDS)
            if (page == PAGE_BAND_COND) {
                status_bar_set_title(menu_label(DEST_PROP));
                draw_band_cond_page(view_container);
                return;
            }
#endif
#if QRP_HAS(HAMALERT)
            if (page == PAGE_HAMALERT) {
                status_bar_set_title(menu_label(DEST_HAMALERT));
                draw_hamalert_page(view_container);
                return;
            }
#endif
#if QRP_HAS(CLOUD_OTA)
            if (page == PAGE_CLOUD_OTA) {
                status_bar_set_title(menu_label(DEST_CLOUD_OTA));
                draw_cloud_ota_page(view_container);
                return;
            }
#endif
#if QRP_HAS(SATELLITES)
            if (page == PAGE_SATELLITES) {
                status_bar_set_title(menu_label(DEST_SATELLITES));
                draw_satellites_page(view_container);
                return;
            }
#endif
#if QRP_HAS(PSK)
            if (page == PAGE_PSK) {
                status_bar_set_title(menu_label(DEST_PSK));
                draw_psk_page(view_container);
                return;
            }
#endif
#if QRP_HAS(MAP)
            if (page == PAGE_MAP) {
                status_bar_set_title(menu_label(DEST_MAP));
                draw_world_map_page(view_container);
                return;
            }
#endif
#if QRP_HAS(GPS)
            if (page == PAGE_GPS) {
                status_bar_set_title(menu_label(DEST_GPS));
                draw_gps_page(view_container);
                return;
            }
#endif
            if (page == PAGE_SYSTEM) {
                status_bar_set_title(menu_label(DEST_SYSTEM));
                draw_system_page(view_container);
            }
        }
    }

    LocalPage ui_active_page() { return active_page; }

    void ui_hide_page(bool hide) {
        if (view_container) lv_obj_set_hidden(view_container, hide);
        settings_set_hidden(hide);  // Settings is its own screen above the container (no-op when closed)
    }

    void display_update() {
        static uint32_t last_tick = millis();
        uint32_t current_tick = millis();

        lv_tick_inc(current_tick - last_tick);
        last_tick = current_tick;

        lv_timer_handler();
    }

} // namespace ui