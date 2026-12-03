#include "../../services/net_lock.h"
#include "xota.h"
#include "../layout.h"
#include "../theme.h"
#include "../privacy.h"
#include "../corner.h"
#include "../fonts.h"
#include "../ui.h"
#include "../../services/pota_manager.h"
#include "../../services/xota_row_text.h"
#include "../sort_order.h"
#include "../../config/config.h"
#include "../../core/units.h"
#include "../../services/sota_manager.h"
#include "../../services/dx_manager.h"
#include "../xota_fetch.h"
#include "../fresh_text.h"
#include "../screen_cycle.h"
#include <cctype>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <Arduino.h>
#include <time.h>

namespace ui {

    enum XotaTab { TAB_POTA, TAB_SOTA };
    static XotaTab active_tab = TAB_POTA;
    static bool cycle_visit_pending = false;  // set by xota_open_for_cycle(), read by draw
    static bool visit_passive = false;  // this visit came from screen cycling

    static lv_obj_t* scr = nullptr;
    static lv_obj_t* btn_tab_pota = nullptr;
    static lv_obj_t* btn_tab_sota = nullptr;
    static lv_obj_t* lbl_tab_pota = nullptr;
    static lv_obj_t* lbl_tab_sota = nullptr;
    static lv_obj_t* lbl_hdr_ref = nullptr;
    static lv_obj_t* btn_freq = nullptr;
    static lv_obj_t* btn_mode = nullptr;
    static lv_obj_t* btn_qrp = nullptr;
    static lv_obj_t* btn_sort = nullptr;  // POTA only: NEW / FAR over the time column (owner 2026-12-03)
    static lv_obj_t* lbl_time = nullptr;  // the SOTA tab keeps the TIME label there
    static SortOrder pota_sort = SortOrder::Newest;
    static lv_obj_t* list_container = nullptr;
    static lv_obj_t* lbl_comment = nullptr;
    static bool footer_default = true;  // the footer shows the default line, not a tapped row's comment
    static char footer_last[64] = "";
    static bool failed_shown = false;  // the comment bar shows the POTA download failure
    static lv_obj_t* lbl_loading = nullptr; 
    static lv_obj_t* status_dot = nullptr;
    static lv_timer_t* ui_timer = nullptr;
    static lv_timer_t* delayed_fetch_timer = nullptr;
    // Lives outside the screen's lifetime: restarts the socket services after leaving xOTA.

    // Layout (pixels): tabs 0-24, header 24-50, list, 24 px footer, inside a 216 px content area.
    // CONTENT_H (216 px below the status bar) comes from ui/layout.h.
    static constexpr int LIST_TOP = 50;
    static constexpr int FOOT_H = 24;
    
    static uint32_t last_auto_refresh_millis = 0;

    static int active_band = 0; 
    static const char* BANDS[] = {"FRQ", "160", "80", "40", "20", "15", "10", "6"};
    static int active_mode = 0; 
    static const char* MODES[] = {"MOD", "CW", "SSB", "FT8", "FT4"};
    static int active_qrp = 0; 
    static const char* QRPS[] = {"Q", "•", "-"};

#define MAX_UI_ROWS 15

    // Two labels per row: the spot as one monospace line (services::xota_row_text, columns at the
    // header's x) and the QRP dot (accent colour). Six labels per row took the page to 49 KB of the
    // LVGL pool (2026-11-06).
    struct RowX {
        lv_obj_t* base;
        size_t spot;  // index of the spot shown in this row (filters hide spots, so row N is not spot N)
        lv_obj_t* l_line;
        lv_obj_t* l_q;
    };
    
    static RowX* rows = nullptr;

    static bool match_b(float f, int b) {
        if(b==0) return true;
        switch(b) {
            case 1: return f>=1.8f && f<=2.0f;
            case 2: return f>=3.5f && f<=4.0f;
            case 3: return f>=7.0f && f<=7.3f;
            case 4: return f>=14.0f && f<=14.35f;
            case 5: return f>=21.0f && f<=21.45f;
            case 6: return f>=28.0f && f<=29.7f;
            case 7: return f>=50.0f && f<=54.0f;
            default: return false;
        }
    }

    static void update_ui(lv_timer_t* t);

    static void execute_delayed_fetch(lv_timer_t* t) {
        // One path for manual and cycle visits; only the age limit differs (xota_fetch.h).
        const bool pota = active_tab == TAB_POTA;
        if (pota) {
            // POTA uses TLS: wait until the SOTA cluster task (stopped when its tab closes) has
            // exited and released its stack; stop() only requests the exit. Retry in 100 ms.
            // HamAlert and APRS stay connected (the TLS heap gate protects the download).
            if (!services::SotaManager::is_stopped() || services::net_lock_busy()) return;
            if (xota_should_fetch(visit_passive, true, services::PotaManager::get_last_fetch_time(), millis()))
                if (!services::PotaManager::fetch_async()) return;  // network taken meanwhile: retry
        } else if (services::net_lock_busy()) {
            return;  // another download: retry in 100 ms (the SOTA list is allocated on start)
        } else if (xota_should_fetch(visit_passive, false, services::SotaManager::get_last_fetch_time(), millis())) {
            services::SotaManager::fetch_async();  // starts the cluster client; spots arrive asynchronously
        }

        if (lbl_comment) {
            lv_label_set_text(lbl_comment, "COMMENT: Tap a row to read.");
            footer_default = true;
            footer_last[0] = '\0';
        }
        services::PotaManager::clear_dirty();
        services::SotaManager::clear_dirty();
        
        update_ui(nullptr); 
        lv_timer_delete(t); 
        delayed_fetch_timer = nullptr;
    }

    // Highlight the active tab and set the header (no fetch).
    static void style_tabs() {
        if (!lbl_tab_pota || !lbl_tab_sota || !lbl_hdr_ref) return;
        const XotaTab t = active_tab;
        if (t == TAB_POTA) {
            lv_obj_set_style_text_color(lbl_tab_pota, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_obj_set_style_border_width(btn_tab_pota, 2, 0);
            lv_obj_set_style_border_color(btn_tab_pota, theme_color(COLOR_ACCENT_PRIMARY), 0);
            
            lv_obj_set_style_text_color(lbl_tab_sota, theme_color(COLOR_TEXT_MUTED), 0);
            lv_obj_set_style_border_width(btn_tab_sota, 0, 0);
            lv_label_set_text(lbl_hdr_ref, "PARK");
            if (btn_sort) lv_obj_set_hidden(btn_sort, false);
            if (lbl_time) lv_obj_set_hidden(lbl_time, true);
        } else {
            lv_obj_set_style_text_color(lbl_tab_pota, theme_color(COLOR_TEXT_MUTED), 0);
            lv_obj_set_style_border_width(btn_tab_pota, 0, 0);
            
            lv_obj_set_style_text_color(lbl_tab_sota, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_obj_set_style_border_width(btn_tab_sota, 2, 0);
            lv_obj_set_style_border_color(btn_tab_sota, theme_color(COLOR_ACCENT_PRIMARY), 0);
            lv_label_set_text(lbl_hdr_ref, "SUMMIT");
            if (btn_sort) lv_obj_set_hidden(btn_sort, true);  // SOTA spots carry no position
            if (lbl_time) lv_obj_set_hidden(lbl_time, false);
        }
    }

    static void set_tab(XotaTab t) {
        if (delayed_fetch_timer) return;

        active_tab = t;
        last_auto_refresh_millis = millis();
        if (t == TAB_POTA) services::SotaManager::stop();  // free the socket before POTA's TLS fetch

        style_tabs();

        const uint32_t last = t == TAB_POTA ? services::PotaManager::get_last_fetch_time()
                                            : services::SotaManager::get_last_fetch_time();
        const bool needs_fetch = xota_should_fetch(false, t == TAB_POTA, last, millis());

        if (needs_fetch) {
            if (list_container) lv_obj_set_hidden(list_container, true);
            if (lbl_loading) lv_obj_set_hidden(lbl_loading, false);

            if (lbl_comment) {
                lv_label_set_text(lbl_comment, "Please wait...");
            }
            
            delayed_fetch_timer = lv_timer_create(execute_delayed_fetch, 100, NULL);
        } else {
            services::PotaManager::clear_dirty();
            services::SotaManager::clear_dirty();
            update_ui(nullptr);
        }
    }

    static void cycle_cb(lv_event_t* e) {
        if (delayed_fetch_timer) return; 

        int id = (intptr_t)lv_event_get_user_data(e);
        if(id == 1) { active_band = (active_band + 1) % 8; lv_label_set_text(lv_obj_get_child(btn_freq, 0), BANDS[active_band]); }
        if(id == 2) { active_mode = (active_mode + 1) % 5; lv_label_set_text(lv_obj_get_child(btn_mode, 0), MODES[active_mode]); }
        if(id == 3) { active_qrp = (active_qrp + 1) % 3; lv_label_set_text(lv_obj_get_child(btn_qrp, 0), QRPS[active_qrp]); }
        
        services::PotaManager::clear_dirty(); 
        services::SotaManager::clear_dirty(); 
        update_ui(nullptr);
    }

    static void sort_cb(lv_event_t*) {
        if (delayed_fetch_timer) return;
        pota_sort = pota_sort == SortOrder::Newest ? SortOrder::Farthest : SortOrder::Newest;
        lv_label_set_text(lv_obj_get_child(btn_sort, 0), sort_label(pota_sort, true));
        footer_last[0] = '\0';  // the footer says what the column shows
        update_ui(nullptr);
    }

    static void row_click(lv_event_t* e) {
        int idx = (intptr_t)lv_event_get_user_data(e);
        char b[64] = "COMMENT: ";
        
        if (idx < 0 || idx >= MAX_UI_ROWS || !rows) return;
        size_t si = rows[idx].spot;
        if (active_tab == TAB_POTA) {
            const auto* sp = services::PotaManager::get_spots();
            if(si < services::PotaManager::get_spot_count()) strncat(b, sp[si].comment, sizeof(b)-10);
        } else {
            const auto* sp = services::SotaManager::get_spots();
            if(si < services::SotaManager::get_spot_count()) strncat(b, sp[si].comment, sizeof(b)-10);
        }
        if(lbl_comment) lv_label_set_text(lbl_comment, b);
        footer_default = false;
    }

    static void update_ui(lv_timer_t* t) {
        if(!scr || !rows) return;

        bool fetching = (delayed_fetch_timer != nullptr) ||
                        (active_tab == TAB_POTA ? services::PotaManager::is_fetching() : services::SotaManager::is_fetching());
        bool dirty = (active_tab == TAB_POTA) ? services::PotaManager::is_dirty() : services::SotaManager::is_dirty();

        // A failed POTA download used to leave an empty list without a word.
        const bool failed = active_tab == TAB_POTA && !fetching && services::PotaManager::last_fetch_failed();
        if (status_dot) {
            lv_obj_set_style_bg_color(status_dot, fetching ? theme_color(COLOR_STATUS_BUSY) : theme_color(failed ? COLOR_STATUS_ERROR : COLOR_STATUS_OK), 0);
        }
        if (lbl_comment && failed != failed_shown) {
            failed_shown = failed;
            footer_default = true;
            footer_last[0] = '\0';
            lv_label_set_text(lbl_comment, failed ? "POTA download failed. Tap refresh to retry." : "COMMENT: Tap a row to read.");
            lv_obj_set_style_text_color(lbl_comment, theme_color(failed ? COLOR_STATUS_WARN : COLOR_TEXT_MUTED), 0);
        }
        // POTA tab, nothing tapped: say how old the list is (services/fresh_registry.h).
        if (lbl_comment && footer_default && !failed && !fetching && active_tab == TAB_POTA) {
            char age[32], line[64];
            bool stale = fresh_text(age, sizeof(age), services::fresh::POTA);
            if (pota_sort == SortOrder::Farthest) {
                snprintf(line, sizeof(line), "Farthest first, distances in %s", units::dist_unit(config::get().unit_dist));
                stale = false;
            } else {
                snprintf(line, sizeof(line), "%s - tap a row to read", age);
                line[0] = (char)toupper((unsigned char)line[0]);
            }
            if (strcmp(line, footer_last) != 0) {
                strlcpy(footer_last, line, sizeof(footer_last));
                lv_label_set_text(lbl_comment, line);
                lv_obj_set_style_text_color(lbl_comment, theme_color(stale ? COLOR_STATUS_WARN : COLOR_TEXT_MUTED), 0);
            }
        }

        // SOTA tab, nothing tapped: the cluster only sends new spots, so say it's live and waiting.
        if (lbl_comment && footer_default && !fetching && active_tab == TAB_SOTA) {
            char line[64];
            const uint32_t since = services::SotaManager::connected_since();
            const bool any = services::SotaManager::get_spot_count() > 0;
            if (!services::SotaManager::is_connected()) {
                snprintf(line, sizeof(line), "Connecting to the SOTA cluster...");
            } else if (since) {
                const time_t s = (time_t)since;
                struct tm tmv;
                gmtime_r(&s, &tmv);
                snprintf(line, sizeof(line), "Live since %02d:%02d UTC - %s", tmv.tm_hour, tmv.tm_min,
                         any ? "tap a row to read" : "waiting for spots");
            } else {
                snprintf(line, sizeof(line), "Live - %s", any ? "tap a row to read" : "waiting for spots");
            }
            if (strcmp(line, footer_last) != 0) {
                strlcpy(footer_last, line, sizeof(footer_last));
                lv_label_set_text(lbl_comment, line);
                lv_obj_set_style_text_color(lbl_comment, theme_color(COLOR_TEXT_MUTED), 0);
            }
        }

        // A POTA download rewrites the list from the top: the rows drawn stay until it ends, and its dirty flag
        // redraws them then, with any filter tapped meanwhile (review 2026-12-03: a tap drew a partial list).
        static bool redraw_pending = false;  // a redraw asked for during a download (a failed one sets no flag)
        const bool pota_busy = active_tab == TAB_POTA && services::PotaManager::is_fetching();
        if (pota_busy && t == nullptr) redraw_pending = true;
        if ((dirty || t == nullptr || redraw_pending) && !pota_busy) {
            redraw_pending = false;
            if (lbl_loading) lv_obj_set_hidden(lbl_loading, true);

            lv_obj_set_hidden(list_container, true);
            int vis = 0;

            if (active_tab == TAB_POTA) {
                services::PotaManager::clear_dirty();  // before reading: news from now on marks it again
                const auto* spots = services::PotaManager::get_spots();
                size_t c = services::PotaManager::get_spot_count();
                // Every match (newest first), then FAR orders them by distance.
                const services::PotaSpot* match[30];
                size_t found = 0;
                for (size_t i = 0; spots && i < c && found < 30; i++) {
                    if (match_b(spots[i].freq, active_band) &&
                        (active_mode == 0 || strcasecmp(spots[i].mode, MODES[active_mode]) == 0) &&
                        (active_qrp == 0 || (active_qrp == 1 && spots[i].is_qrp) || (active_qrp == 2 && !spots[i].is_qrp))) {
                        match[found++] = &spots[i];
                    }
                }
                const bool far = pota_sort == SortOrder::Farthest;
                if (far) order_farthest_first(match, found, [](const services::PotaSpot* s) { return s->dist_km; });
                const uint8_t dist_unit = config::get().unit_dist;
                for (size_t k = 0; k < found && vis < MAX_UI_ROWS; k++) {
                    const size_t i = (size_t)(match[k] - spots);
                    {
                        char line[48], first[8];
                        // Screenshot builds: parks are exact places, so distances would locate the station.
                        if (far) services::xota_dist_text(privacy::HIDE_POSITIONS ? -1 : spots[i].dist_km, dist_unit, first, sizeof(first));
                        services::xota_row_text(far ? first : spots[i].time, spots[i].reference, spots[i].freq, spots[i].mode,
                                                spots[i].activator, line, sizeof(line));
                        lv_label_set_text(rows[vis].l_line, line);
                        lv_label_set_text(rows[vis].l_q, spots[i].is_qrp ? "•" : "-");
                        lv_obj_set_style_text_color(rows[vis].l_q, spots[i].is_qrp ? theme_color(COLOR_ACCENT_PRIMARY) : theme_color(COLOR_TEXT_MAIN), 0);
                        rows[vis].spot = i;
                        lv_obj_set_hidden(rows[vis].base, false);
                        vis++;
                    }
                }
            } else {
                services::SotaManager::clear_dirty();
                const auto* spots = services::SotaManager::get_spots();
                size_t c = services::SotaManager::get_spot_count();
                for(size_t i=0; i<c && vis < MAX_UI_ROWS; i++) {
                    bool show = match_b(spots[i].freq, active_band) &&
                    (active_mode == 0 || strcasecmp(spots[i].mode, MODES[active_mode])==0) &&
                    (active_qrp == 0 || (active_qrp==1 && spots[i].is_qrp) || (active_qrp==2 && !spots[i].is_qrp));
                    if(show) {
                        char line[48];
                        services::xota_row_text(spots[i].time, spots[i].summit, spots[i].freq, spots[i].mode,
                                                spots[i].activator, line, sizeof(line));
                        lv_label_set_text(rows[vis].l_line, line);
                        lv_label_set_text(rows[vis].l_q, spots[i].is_qrp ? "•" : "-");
                        lv_obj_set_style_text_color(rows[vis].l_q, spots[i].is_qrp ? theme_color(COLOR_ACCENT_PRIMARY) : theme_color(COLOR_TEXT_MAIN), 0);
                        rows[vis].spot = i;
                        lv_obj_set_hidden(rows[vis].base, false);
                        vis++;
                    }
                }
            }

            for (int i = vis; i < MAX_UI_ROWS; i++) lv_obj_set_hidden(rows[i].base, true);
            lv_obj_set_hidden(list_container, false);
        }
    }

    void draw_xota_page(lv_obj_t* parent) {
        visit_passive = cycle_visit_pending;
        cycle_visit_pending = false;
        // A manual visit closes the DX cluster socket (its buffered spots) before POTA's TLS download;
        // the Spots page reconnects it. Cycling keeps DX when it is cycled (screen_cycle.cpp).
        if (!visit_passive && !cycle::keeps_dx_connected()) services::DxManager::stop();

        if (!rows) {
            rows = (RowX*)calloc(MAX_UI_ROWS, sizeof(RowX));
            if (!rows) return; 
        }

        scr = lv_obj_create(parent);
        // Drawn inside the content area below the status bar (320x216), not the full screen.
        lv_obj_set_size(scr, SCREEN_W, CONTENT_H);
        lv_obj_set_style_bg_color(scr, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_width(scr, 0, 0);
        lv_obj_set_style_pad_all(scr, 0, 0);

        status_dot = lv_obj_create(lv_layer_top());
        lv_obj_set_size(status_dot, 6, 6);
        lv_obj_set_pos(status_dot, 118, 9);  // as on DX: clear of the status-bar icons (they reach x 136)
        lv_obj_set_style_radius(status_dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(status_dot, 0, 0);

        lv_obj_t* tabs = lv_obj_create(scr);
        lv_obj_set_size(tabs, SCREEN_W, 24);
        lv_obj_set_style_bg_color(tabs, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_width(tabs, 0, 0);
        lv_obj_set_style_pad_all(tabs, 0, 0);
        lv_obj_set_scrollable(tabs, false);

        btn_tab_pota = lv_button_create(tabs);
        lv_obj_set_size(btn_tab_pota, 160, 24);
        lv_obj_align(btn_tab_pota, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_set_style_radius(btn_tab_pota, 0, 0);
        lv_obj_set_style_bg_color(btn_tab_pota, theme_color(COLOR_BG_PANEL), 0); 
        lv_obj_set_style_border_side(btn_tab_pota, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_add_event_cb(btn_tab_pota, [](lv_event_t*){ set_tab(TAB_POTA); }, LV_EVENT_CLICKED, nullptr);
        lbl_tab_pota = lv_label_create(btn_tab_pota);
        lv_label_set_text(lbl_tab_pota, "POTA SPOTS");
        lv_obj_set_style_text_font(lbl_tab_pota, &font_atkinson_14, 0); 
        lv_obj_center(lbl_tab_pota);

        btn_tab_sota = lv_button_create(tabs);
        lv_obj_set_size(btn_tab_sota, 160, 24);
        lv_obj_align(btn_tab_sota, LV_ALIGN_RIGHT_MID, 0, 0);
        lv_obj_set_style_radius(btn_tab_sota, 0, 0);
        lv_obj_set_style_bg_color(btn_tab_sota, theme_color(COLOR_BG_PANEL), 0); 
        lv_obj_set_style_border_side(btn_tab_sota, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_add_event_cb(btn_tab_sota, [](lv_event_t*){ set_tab(TAB_SOTA); }, LV_EVENT_CLICKED, nullptr);
        lbl_tab_sota = lv_label_create(btn_tab_sota);
        lv_label_set_text(lbl_tab_sota, "SOTA SPOTS");
        lv_obj_set_style_text_font(lbl_tab_sota, &font_atkinson_14, 0); 
        lv_obj_center(lbl_tab_sota);

        lv_obj_t* head = lv_obj_create(scr);
        lv_obj_set_size(head, SCREEN_W, 26);
        lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 24);
        lv_obj_set_style_bg_color(head, theme_color(COLOR_BG_PANEL), 0); 
        lv_obj_set_style_border_side(head, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_color(head, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(head, 1, 0);
        lv_obj_set_style_pad_all(head, 0, 0);
        lv_obj_set_scrollable(head, false);

        lbl_time = lv_label_create(head);
        lv_label_set_text(lbl_time, "TIME");
        lv_obj_set_style_text_font(lbl_time, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_time, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(lbl_time, LV_ALIGN_LEFT_MID, 4, 0);

        // POTA: NEW / FAR over the time column, short like FRQ / MOD / Q (style_tabs() shows it on POTA only).
        btn_sort = lv_button_create(head);
        lv_obj_set_size(btn_sort, 32, 20);
        lv_obj_align(btn_sort, LV_ALIGN_LEFT_MID, 1, 0);
        lv_obj_set_style_bg_color(btn_sort, theme_color(COLOR_BG_APP), 0);
        lv_obj_set_style_border_color(btn_sort, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(btn_sort, 1, 0);
        lv_obj_set_style_radius(btn_sort, 3, 0);
        lv_obj_set_style_pad_all(btn_sort, 0, 0);
        lv_obj_add_event_cb(btn_sort, sort_cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lbl_sort = lv_label_create(btn_sort);
        lv_label_set_text(lbl_sort, sort_label(pota_sort, true));
        lv_obj_set_style_text_font(lbl_sort, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_sort, theme_color(COLOR_TEXT_MAIN), 0);
        lv_obj_center(lbl_sort);
        lbl_hdr_ref = lv_label_create(head); lv_label_set_text(lbl_hdr_ref, "PARK"); lv_obj_set_style_text_font(lbl_hdr_ref, &font_jetbrains_10, 0); lv_obj_set_style_text_color(lbl_hdr_ref, theme_color(COLOR_TEXT_MUTED), 0); lv_obj_align(lbl_hdr_ref, LV_ALIGN_LEFT_MID, 40, 0);

        btn_freq = lv_button_create(head);
        lv_obj_set_size(btn_freq, 44, 20);
        lv_obj_align(btn_freq, LV_ALIGN_LEFT_MID, 106, 0);  // over the frequency column
        lv_obj_set_style_bg_color(btn_freq, theme_color(COLOR_BG_APP), 0); lv_obj_set_style_border_color(btn_freq, theme_color(COLOR_BORDER), 0); lv_obj_set_style_border_width(btn_freq, 1, 0); lv_obj_set_style_radius(btn_freq, 3, 0); lv_obj_set_style_pad_all(btn_freq, 0, 0);
        lv_obj_add_event_cb(btn_freq, cycle_cb, LV_EVENT_CLICKED, (void*)1);
        lv_obj_t* l3 = lv_label_create(btn_freq); lv_label_set_text(l3, BANDS[active_band]); lv_obj_set_style_text_font(l3, &font_jetbrains_10, 0); lv_obj_set_style_text_color(l3, theme_color(COLOR_TEXT_MAIN), 0); lv_obj_center(l3);

        btn_mode = lv_button_create(head);
        lv_obj_set_size(btn_mode, 28, 20);
        lv_obj_align(btn_mode, LV_ALIGN_LEFT_MID, 154, 0);  // over the mode column
        lv_obj_set_style_bg_color(btn_mode, theme_color(COLOR_BG_APP), 0); lv_obj_set_style_border_color(btn_mode, theme_color(COLOR_BORDER), 0); lv_obj_set_style_border_width(btn_mode, 1, 0); lv_obj_set_style_radius(btn_mode, 3, 0); lv_obj_set_style_pad_all(btn_mode, 0, 0);
        lv_obj_add_event_cb(btn_mode, cycle_cb, LV_EVENT_CLICKED, (void*)2);
        lv_obj_t* l4 = lv_label_create(btn_mode); lv_label_set_text(l4, MODES[active_mode]); lv_obj_set_style_text_font(l4, &font_jetbrains_10, 0); lv_obj_set_style_text_color(l4, theme_color(COLOR_TEXT_MAIN), 0); lv_obj_center(l4);

        lv_obj_t* l5 = lv_label_create(head);
        lv_label_set_text(l5, "ACT");
        lv_obj_set_style_text_font(l5, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(l5, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(l5, LV_ALIGN_LEFT_MID, 184, 0);

        btn_qrp = lv_button_create(head); lv_obj_set_size(btn_qrp, 20, 20); lv_obj_align(btn_qrp, LV_ALIGN_LEFT_MID, 290, 0); 
        lv_obj_set_style_bg_color(btn_qrp, theme_color(COLOR_BG_APP), 0); lv_obj_set_style_border_color(btn_qrp, theme_color(COLOR_BORDER), 0); lv_obj_set_style_border_width(btn_qrp, 1, 0); lv_obj_set_style_radius(btn_qrp, 3, 0); lv_obj_set_style_pad_all(btn_qrp, 0, 0);
        lv_obj_add_event_cb(btn_qrp, cycle_cb, LV_EVENT_CLICKED, (void*)3);
        lv_obj_t* l6 = lv_label_create(btn_qrp); lv_label_set_text(l6, QRPS[active_qrp]); lv_obj_set_style_text_font(l6, &font_jetbrains_10, 0); lv_obj_set_style_text_color(l6, theme_color(COLOR_TEXT_MAIN), 0); lv_obj_center(l6);

        lv_obj_t* foot = lv_obj_create(scr);
        lv_obj_set_size(foot, SCREEN_W, FOOT_H);
        lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(foot, theme_color(COLOR_BG_PANEL), 0);
        lv_obj_set_style_border_side(foot, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_color(foot, theme_color(COLOR_BORDER), 0);
        lv_obj_set_style_border_width(foot, 1, 0);
        lv_obj_set_scrollable(foot, false);

        lbl_comment = lv_label_create(foot);
        failed_shown = false;
        footer_default = true;
        footer_last[0] = '\0';
        lv_label_set_text(lbl_comment, "INITIALIZING...");
        lv_obj_set_style_text_font(lbl_comment, &font_jetbrains_10, 0);
        lv_obj_set_style_text_color(lbl_comment, theme_color(COLOR_TEXT_MUTED), 0);
        lv_obj_align(lbl_comment, LV_ALIGN_LEFT_MID, 8, 0);
        lv_obj_set_size(lbl_comment, CONTENT_RIGHT - 8, 12);  // one line, before the corner (corner.h)
        lv_label_set_long_mode(lbl_comment, LV_LABEL_LONG_DOT);

        refresh_button_create(scr, [](lv_event_t*) {  // the corner's fixed spot (corner.h)
            if (delayed_fetch_timer) return;
            if (active_tab == TAB_POTA) services::PotaManager::expire_timer();
            else services::SotaManager::expire_timer();
            set_tab(active_tab);
        });

        list_container = lv_obj_create(scr);
        lv_obj_set_size(list_container, SCREEN_W, CONTENT_H - LIST_TOP - FOOT_H);  // between header and footer
        lv_obj_align(list_container, LV_ALIGN_TOP_MID, 0, LIST_TOP);
        lv_obj_set_style_bg_opa(list_container, 0, 0);
        lv_obj_set_style_border_width(list_container, 0, 0);
        lv_obj_set_style_pad_all(list_container, 0, 0);
        lv_obj_set_flex_flow(list_container, LV_FLEX_FLOW_COLUMN);

        lv_obj_set_hidden(list_container, true);

        lbl_loading = lv_label_create(scr);
        lv_obj_set_style_text_font(lbl_loading, &font_atkinson_14, 0); // Crisp 14px text element
        lv_obj_set_style_text_color(lbl_loading, theme_color(COLOR_ACCENT_PRIMARY), 0);
        lv_obj_set_style_text_align(lbl_loading, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(lbl_loading, "SYNCING...\nSecuring network stream connection.");
        lv_obj_align(lbl_loading, LV_ALIGN_CENTER, 0, 10);
        lv_obj_set_hidden(lbl_loading, true);

        for(int i=0; i<MAX_UI_ROWS; i++) {
            lv_obj_t* r = lv_obj_create(list_container);
            lv_obj_set_size(r, SCREEN_W, 20);

            lv_color_t bg_c = (i % 2 == 0) ? theme_color(COLOR_BG_PANEL) : theme_color(COLOR_BG_APP);
            lv_obj_set_style_bg_color(r, bg_c, 0);
            
            lv_obj_set_style_border_width(r, 0, 0);
            lv_obj_set_style_radius(r, 0, 0);
            lv_obj_set_style_pad_all(r, 0, 0);
            lv_obj_set_scrollable(r, false);
            lv_obj_set_clickable(r, true);
            lv_obj_set_hidden(r, true);

            lv_obj_add_event_cb(r, row_click, LV_EVENT_CLICKED, (void*)(intptr_t)i);
            
            rows[i].base = r;

            rows[i].l_line = lv_label_create(r);
            lv_obj_set_style_text_font(rows[i].l_line, &font_jetbrains_10, 0);
            lv_obj_set_style_text_color(rows[i].l_line, theme_color(COLOR_TEXT_MAIN), 0);
            lv_obj_align(rows[i].l_line, LV_ALIGN_LEFT_MID, 4, 0);

            rows[i].l_q = lv_label_create(r); 
            lv_obj_set_style_text_font(rows[i].l_q, &font_jetbrains_10, 0); 
            lv_obj_align(rows[i].l_q, LV_ALIGN_LEFT_MID, 290, 0);
        }

        lv_obj_add_event_cb(scr, [](lv_event_t*){
            if(ui_timer) { lv_timer_delete(ui_timer); ui_timer = nullptr; }
            if(delayed_fetch_timer) { lv_timer_delete(delayed_fetch_timer); delayed_fetch_timer = nullptr; }
            services::SotaManager::stop();
            if(status_dot) { lv_obj_delete(status_dot); status_dot = nullptr; }
            scr = list_container = lbl_comment = lbl_loading = btn_freq = btn_mode = btn_qrp = lbl_tab_pota = lbl_tab_sota = lbl_hdr_ref = btn_tab_pota = btn_tab_sota = btn_sort = lbl_time = nullptr;

            if (rows) {
                free(rows);
                rows = nullptr;
            }

            
        }, LV_EVENT_DELETE, NULL);

        // The fetch runs from a 100 ms timer so LVGL renders the loading label first
        // (a nested lv_timer_handler() call here would be ignored by LVGL's re-entrancy guard).
        style_tabs();
        delayed_fetch_timer = lv_timer_create(execute_delayed_fetch, 100, NULL);

        ui_timer = lv_timer_create(update_ui, 300, NULL);
    }

    void xota_open_for_cycle(bool sota) {
        active_tab = sota ? TAB_SOTA : TAB_POTA;
        cycle_visit_pending = true;
        ui_navigate_local(PAGE_XOTA);
    }
}
