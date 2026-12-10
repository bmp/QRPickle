#include "../core/edition_gen.h"
#include "../services/psk_manager.h"
#include "../services/net_lock.h"
#include "screen_cycle.h"
#include "screens/splash.h"
#include "sidebar.h"
#include "status_bar.h"
#include "ui.h"
#include "screens/xota.h"
#include "screens/band_cond.h"
#include "screens/weather.h"
#include "screens/world_map.h"
#include "../core/cycle_list.h"
#include "../config/config.h"
#include "../config/config_validation.h"
#include "../services/display_manager.h"
#include "../services/dx_manager.h"
#include "../services/pota_manager.h"
#include "../services/sota_manager.h"
#include <Arduino.h>
#include <lvgl.h>

namespace ui {
    namespace cycle {

        static bool user_paused = false;
        static bool run_now = false;  // Resume tapped: running until the next touch
        static uint32_t run_now_tick = 0;
        static State current = State::OFF;
        static uint32_t last_switch_ms = 0;
        static int index = -1;  // the position in the cycling order shown last

        static void show(const cycle_list::Entry& e) {
            using cycle_list::Target;
            switch (e.target) {
                case Target::Dashboard: ui_navigate_local(PAGE_DASHBOARD); break;
                case Target::Band:
                    band_cond_open_tab(e.tab);
                    ui_navigate_local(PAGE_BAND_COND);
                    break;
                case Target::Weather:
                    weather_open_tab(e.tab);
                    ui_navigate_local(PAGE_WEATHER);
                    break;
                case Target::Dx:         ui_navigate_local(PAGE_SPOTS); break;
                case Target::Pota:       xota_open_for_cycle(false); break;
                case Target::Sota:       xota_open_for_cycle(true); break;
                case Target::AprsRadar:  ui_navigate_local(PAGE_APRS_RADAR); break;
                case Target::HamAlert:   ui_navigate_local(PAGE_HAMALERT); break;
                case Target::Aprs:       ui_navigate_local(PAGE_APRS); break;
                case Target::Satellites: ui_navigate_local(PAGE_SATELLITES); break;
                case Target::Psk:        ui_navigate_local(PAGE_PSK); break;
            }
        }

        static State compute() {
            const auto& cfg = config::get();
            if (!cfg.cycle_enabled) return State::OFF;
            if (user_paused) return State::PAUSED_USER;
            // Resume (the Status panel) runs at once, until the next touch (a touch pause would otherwise win:
            // the Resume tap itself is a touch). A touch after it starts the usual 2-minute pause again.
            // Busy pages (Settings, the menu, APRS messages, touch calibration, the splash) pause it even after
            // Resume: cycling away from Settings lost unsaved edits (review 2026-12-08).
            const bool busy = services::display_manager::is_sleeping() || ui_active_page() == PAGE_SETTINGS ||
                              sidebar_is_visible() || ui_active_page() == PAGE_APRS_MSG ||
                              ui_active_page() == PAGE_TOUCH_CAL || splash_preview_active();
            if (busy) return State::PAUSED_TOUCH;
            if (run_now) {
                if (lv_display_get_inactive_time(nullptr) + 300 < lv_tick_elaps(run_now_tick)) run_now = false;
                else return State::RUNNING;
            }
            if (lv_display_get_inactive_time(nullptr) < RESUME_AFTER_MS) return State::PAUSED_TOUCH;
            return State::RUNNING;
        }

        static void tick(lv_timer_t*) {
            const State s = compute();
            if (s != current) {
                current = s;
                status_bar_set_cycle(static_cast<int>(s));
                if (s == State::RUNNING) last_switch_ms = millis();  // a full interval on the screen in view
            }
            if (s != State::RUNNING) return;
            const auto& cfg = config::get();
            if (millis() - last_switch_ms < (uint32_t)cfg.cycle_seconds * 1000) return;
            // Hold the screen while a download has the network: opening PSK or DX takes 14-16 KB of heap (their
            // task, list and connection), which a TLS session in progress needs (the satellite feed fell to a
            // 2 KB block, stress runs 2026-12-04). The next screen follows when the download ends.
            if (services::net_lock_busy()) return;
            uint8_t order[cycle_list::COUNT];  // the web console's order (sanitised; the table's as a fallback)
            if (!config::parse_cycle_order(cfg.cycle_order, order)) config::parse_cycle_order("", order);
            const int pos = config::cycle_next(order, cfg.cycle_screens & cycle_list::built_bits(), index);
            const cycle_list::Entry* e = pos >= 0 ? cycle_list::find(order[pos]) : nullptr;
            if (e) {
                index = pos;
                show(*e);
                lv_mem_monitor_t mon;
                lv_mem_monitor(&mon);
                Serial.printf("[Cycle] screen %d, LVGL pool %u%% used (peak %u B, largest free %u B)\n", order[pos],
                              mon.used_pct, (unsigned)mon.max_used, (unsigned)mon.free_biggest_size);
            }
            last_switch_ms = millis();
        }

        // Frees the spot lists no screen shows (services/list_release.h): xOTA shows POTA and SOTA; a list stays
        // while cycling includes its screen. The DX list is in RTC memory, not the heap (dx_manager.cpp).
        static void release_tick(lv_timer_t*) {
            const auto& cfg = config::get();
            const auto page = ui_active_page();
            const bool xota = page == PAGE_XOTA;
            if (page != PAGE_SPOTS) services::DxManager::reap();
            const auto cycles = [&](cycle_list::Target t) { return cfg.cycle_enabled && (cfg.cycle_screens & cycle_list::bit_of(t)); };
            if (services::PotaManager::release_spots(xota, cycles(cycle_list::Target::Pota))) Serial.println("[Mem] POTA list freed");
            if (services::SotaManager::release_spots(xota, cycles(cycle_list::Target::Sota))) Serial.println("[Mem] SOTA list freed");
#if QRP_HAS(PSK)
            if (services::PskManager::release_rows(page == PAGE_PSK || world_map_shows_psk(page == PAGE_MAP),
                                                   cycles(cycle_list::Target::Psk)))
                Serial.println("[Mem] PSK list freed");
#endif
        }

        void init() {
            lv_timer_create(tick, 500, nullptr);
            lv_timer_create(release_tick, 5000, nullptr);
            status_bar_set_cycle(static_cast<int>(State::OFF));
        }

        State state() { return current; }

        bool paused_by_user() { return user_paused; }

        void toggle_pause() {
            user_paused = !user_paused;
            run_now = !user_paused;  // Resume: run now, not after 2 minutes without a touch
            run_now_tick = lv_tick_get();
            current = compute();
            status_bar_set_cycle(static_cast<int>(current));
            last_switch_ms = millis();
        }

    }  // namespace cycle
}  // namespace ui
