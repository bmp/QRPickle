// The web console's screen pages: snapshots built on the main loop (web_data.h).
#include "web_data.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <stdlib.h>
#include "../core/edition_gen.h"
#include "../core/ham_bands.h"
#include "../hw/sensor.h"
#include "aprs_manager.h"
#include "aprs_watch.h"
#include "../config/config.h"
#include "dx_manager.h"
#include "hamalert_manager.h"
#include "net_lock.h"
#include "pota_manager.h"
#include "prop_manager.h"
#include "psk_manager.h"
#include "sota_manager.h"
#include "space_manager.h"
#include "weather_manager.h"

// Each page: its WEB_* option and the feature it shows (docs/features.toml). The builders and built() use these.
#define WEB_PAGE_SPOTS (QRP_HAS(WEB_SPOTS) && (QRP_HAS(DX) || QRP_HAS(XOTA) || QRP_HAS(HAMALERT)))
#define WEB_PAGE_WEATHER (QRP_HAS(WEB_WEATHER) && QRP_HAS(WEATHER))
#define WEB_PAGE_BANDS (QRP_HAS(WEB_BANDS) && QRP_HAS(BANDS))
#define WEB_PAGE_PSK (QRP_HAS(WEB_PSK) && QRP_HAS(PSK))
#define WEB_PAGE_SATS (QRP_HAS(WEB_SATS) && QRP_HAS(SATELLITES))
#define WEB_PAGE_APRS (QRP_HAS(WEB_APRS) && QRP_HAS(APRS))

namespace web_data {

    namespace {
        constexpr uint8_t N = (uint8_t)Page::COUNT;
        constexpr uint32_t WANT_MS = 75000, DROP_MS = 60000, REBUILD_MS = 2000;
        constexpr size_t MEM_MARGIN = 16384;  // left in the largest block after a page's buffer (TLS needs it)
        // The most a page's answer takes (rows that don't fit are left out and the page says "more").
        constexpr size_t CAP[N] = {12288, 3584, 2560, 3072, 4096, 6144};  // Weather: + 24 h of the sensor (worst case ~3 KB in all)

        volatile uint32_t asked_ms[N];  // 0 = never; written by the web task, read on the main loop
        std::shared_ptr<const Snap> slot[N];
        portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

        bool fresh(uint32_t at, uint32_t window) { return at && millis() - at < window; }

        void put(Page p, std::shared_ptr<const Snap> s) {
            portENTER_CRITICAL(&mux);
            slot[(uint8_t)p].swap(s);
            portEXIT_CRITICAL(&mux);
            // The old snapshot (now in s) is released here, outside the lock (free() mustn't run in it).
        }

#if WEB_PAGE_SPOTS
        // ---- Spots: DX Cluster, POTA, SOTA and HamAlert in one list --------------------------------------------
        // rows: [source, "HH:MM", call, kHz, mode, reference, note, spotter, km (-1 = unknown), band ("" = none;
        // core/ham_bands.h, the one band table: the console filters by it)]
        bool spot_row(JsonRows& r, const char* src, const char* time, const char* call, double khz, const char* mode,
                      const char* ref, const char* note, const char* by, long km) {
            JsonBuf& j = r.j;
            return r.end(r.begin() && jb_str(j, src) && jb_raw(j, ",") && jb_str(j, time) && jb_raw(j, ",") &&
                         jb_str(j, call) && jb_raw(j, ",") && jb_num(j, khz, 1) && jb_raw(j, ",") && jb_str(j, mode) &&
                         jb_raw(j, ",") && jb_str(j, ref) && jb_raw(j, ",") && jb_str(j, note) && jb_raw(j, ",") &&
                         jb_str(j, by) && jb_raw(j, ",") && jb_int(j, km) && jb_raw(j, ",") &&
                         jb_str(j, ham_bands::name_mhz((float)(khz / 1000.0))));
        }

        void build_spots(JsonBuf& j) {
            jb_raw(j, "{\"dx\":");
            jb_int(j, (long)services::DxManager::get_status());
            jb_raw(j, ",\"pota\":{\"at\":");
            const uint32_t pf = services::PotaManager::get_last_fetch_time();
            jb_int(j, pf ? (long)((millis() - pf) / 1000) : -1);  // seconds since the last download, -1 = none
            jb_raw(j, services::PotaManager::last_fetch_failed() ? ",\"failed\":true}" : ",\"failed\":false}");
            jb_raw(j, services::SotaManager::is_connected() ? ",\"sota\":true" : ",\"sota\":false");
            jb_raw(j, services::HamAlertManager::is_connected() ? ",\"ha\":true" : ",\"ha\":false");
            jb_raw(j, ",\"rows\":");
            JsonRows r{j};
            char hhmm[12];  // "HH:MM"; room for any int16_t the compiler can imagine
            // DX: in RTC memory, written on this loop (dx_manager.cpp).
            const services::DxSpot* dx = services::DxManager::get_spots();
            const size_t ndx = services::DxManager::get_spot_count();
            for (size_t i = 0; dx && i < ndx && i < 30; i++) {
                const auto& s = dx[i];
                if (s.utc_min >= 0) snprintf(hhmm, sizeof hhmm, "%02d:%02d", s.utc_min / 60, s.utc_min % 60);
                else hhmm[0] = '\0';
                const double khz = s.freq > 1000.0f ? s.freq : s.freq * 1000.0;
                spot_row(r, "dx", hhmm, s.dx_call, khz, s.mode, "", s.comment, s.spotter, s.dist_km);
            }
            const services::PotaSpot* po = services::PotaManager::get_spots();
            const size_t npo = services::PotaManager::get_spot_count();
            for (size_t i = 0; po && i < npo; i++) {
                const auto& s = po[i];
                spot_row(r, "pota", s.time, s.activator, s.freq * 1000.0, s.mode, s.reference, s.comment, "",
                         s.dist_km);
            }
            const services::SotaSpot* so = services::SotaManager::get_spots();
            const size_t nso = services::SotaManager::get_spot_count();
            for (size_t i = 0; so && i < nso; i++) {
                const auto& s = so[i];
                spot_row(r, "sota", s.time, s.activator, s.freq * 1000.0, s.mode, s.summit, s.comment, "", -1);
            }
            // HamAlert: copied under its lock, without clearing the CYD screen's dirty flag. 10 x 108 B on the heap.
            constexpr size_t HA_MAX = 10;
            auto* ha = (services::HamAlertMessage*)malloc(HA_MAX * sizeof(services::HamAlertMessage));
            const size_t nha = ha ? services::HamAlertManager::copy_messages(ha, HA_MAX, false) : 0;
            for (size_t i = nha; i-- > 0;) {  // newest first, like the rest
                const auto& a = ha[i];
                spot_row(r, "ha", a.time, a.callsign, atof(a.freq) * 1000.0, a.mode, a.type, a.info, "", a.dist_km);
            }
            free(ha);
            r.close();
        }
#endif

#if WEB_PAGE_WEATHER
        // ---- Weather: the sensor, the weather service, its forecast, APRS weather nearby ------------------------
        void build_weather(JsonBuf& j) {
            jb_raw(j, "{\"local\":");
            if (sensor_is_online()) {
                jb_raw(j, "{\"t\":");
                jb_num(j, sensor_get_temp(), 1);
                jb_raw(j, ",\"h\":");
                jb_num(j, sensor_get_humidity(), 0);
                jb_raw(j, ",\"p\":");
                jb_num(j, sensor_get_pressure(), 1);
                jb_raw(j, "}");
            } else {
                jb_raw(j, "null");
            }
            // hist: the sensor's last 24 h, oldest first, one row per 15 min: [°C x 10, % x 10, station hPa x 10],
            // [null] for a missed step; hist_age: seconds since the newest row.
            const auto& hs = sensor_get_history();
            jb_raw(j, ",\"hist_age\":");
            jb_int(j, hs.count ? (long)((millis() - hs.last_ms) / 1000) : -1);
            jb_raw(j, ",\"hist\":");
            JsonRows hr{j};
            for (int i = 0; i < hs.count; i++) {
                const auto& x = hs.at(i);
                if (x.t10 == sensor_history::NONE) hr.end(hr.begin() && jb_raw(j, "null"));
                else
                    hr.end(hr.begin() && jb_int(j, x.t10) && jb_raw(j, ",") && jb_int(j, x.h10) && jb_raw(j, ",") &&
                           jb_int(j, x.p10));
            }
            hr.close();
            float alt;
            jb_raw(j, ",\"alt\":");
            if (services::weather_manager::station_altitude_m(alt)) jb_num(j, alt, 0);
            else jb_raw(j, "null");
            const auto& c = services::weather_manager::get_current();
            jb_raw(j, ",\"src\":");
            jb_str(j, services::weather_manager::source_name());
            jb_raw(j, ",\"now\":");
            if (c.valid) {
                jb_raw(j, "{\"t\":");
                jb_num(j, c.temp, 1);
                jb_raw(j, ",\"h\":");
                jb_int(j, c.humidity);
                jb_raw(j, ",\"p\":");
                jb_num(j, c.pressure, 1);
                jb_raw(j, ",\"ws\":");
                jb_num(j, c.wind_speed, 1);
                jb_raw(j, ",\"wd\":");
                jb_int(j, c.wind_deg);
                jb_raw(j, ",\"cl\":");
                jb_int(j, c.clouds);
                jb_raw(j, ",\"d\":");
                jb_str(j, c.description);
                jb_raw(j, ",\"loc\":");
                jb_str(j, c.location);
                jb_raw(j, ",\"rise\":");
                jb_int(j, (long)c.sunrise);
                jb_raw(j, ",\"set\":");
                jb_int(j, (long)c.sunset);
                jb_raw(j, ",\"at\":");
                jb_int(j, (long)c.dt);
                jb_raw(j, "}");
            } else {
                jb_raw(j, "null");
            }
            // fc: [UTC, °C, rain %, wind m/s, icon]
            jb_raw(j, ",\"fc\":");
            JsonRows r{j};
            const auto& f = services::weather_manager::get_forecast();
            for (size_t i = 0; f.valid && i < sizeof f.blocks / sizeof f.blocks[0]; i++) {
                const auto& b = f.blocks[i];
                if (!b.dt) continue;
                r.end(r.begin() && jb_int(j, (long)b.dt) && jb_raw(j, ",") && jb_num(j, b.temp, 1) && jb_raw(j, ",") &&
                      jb_int(j, b.pop) && jb_raw(j, ",") && jb_num(j, b.wind_speed, 1) && jb_raw(j, ",") &&
                      jb_str(j, b.icon));
            }
            r.close();
            // near: [call, km, age s, °C|null, humidity|null, hPa|null, wind m/s|null, wind from|null]
            jb_raw(j, ",\"near\":");
            JsonRows n{j};
            services::AprsWeatherReport w[6];
            const size_t nw = services::AprsManager::weather_reports(w, 6);
            for (size_t i = 0; i < nw; i++) {
                const auto& x = w[i];
                const auto opt = [&](bool has, double v, int d) { return has ? jb_num(j, v, d) : jb_raw(j, "null"); };
                n.end(n.begin() && jb_str(j, x.callsign) && jb_raw(j, ",") && jb_num(j, x.distance_km, 1) &&
                      jb_raw(j, ",") && jb_int(j, (long)((millis() - x.heard_millis) / 1000)) && jb_raw(j, ",") &&
                      opt(x.wx.has_temp, x.wx.temp_c, 1) && jb_raw(j, ",") && opt(x.wx.has_hum, x.wx.humidity, 0) &&
                      jb_raw(j, ",") && opt(x.wx.has_press, x.wx.press_hpa, 1) && jb_raw(j, ",") &&
                      opt(x.wx.has_wind, x.wx.wind_ms, 1) && jb_raw(j, ",") && opt(x.wx.has_wind, x.wx.wind_dir, 0));
            }
            n.close();
        }
#endif

#if WEB_PAGE_BANDS
        // ---- Band conditions: day/night per band and group, the solar numbers, VHF ------------------------------
        // Ratings: 0 unknown, 1 poor, 2 fair, 3 good, 4 Es possible, 5 closed (bands::Rating).
        void build_bands(JsonBuf& j) {
            const auto& v = services::PropagationManager::get_view();
            const auto& t = services::PropagationManager::get_telemetry();
            jb_raw(j, "{\"has\":");
            jb_raw(j, t.has_data ? "true" : "false");
            jb_raw(j, t.own_source ? ",\"own\":true" : ",\"own\":false");
            jb_raw(j, ",\"at\":");
            jb_int(j, (long)t.fetched_utc);
            jb_raw(j, ",\"failed\":");
            jb_int(j, (long)t.failed_utc);
            jb_raw(j, ",\"next_sun\":");
            jb_int(j, (long)v.next_sun_utc);
            jb_raw(j, v.next_rising ? ",\"rising\":true" : ",\"rising\":false");
            jb_raw(j, v.storm ? ",\"storm\":true" : ",\"storm\":false");
            jb_raw(j, ",\"bands\":");
            JsonRows r{j};
            for (int i = 0; i < services::bands::BAND_COUNT; i++)
                r.end(r.begin() && jb_str(j, services::bands::BANDS[i].name) && jb_raw(j, ",") &&
                      jb_int(j, (long)v.band_day[i]) && jb_raw(j, ",") && jb_int(j, (long)v.band_night[i]));
            r.close();
            jb_raw(j, ",\"groups\":");
            JsonRows g{j};
            for (int i = 0; i < services::bands::GROUP_COUNT; i++)
                g.end(g.begin() && jb_str(j, services::bands::GROUP_NAMES[i]) && jb_raw(j, ",") &&
                      jb_int(j, (long)v.group_day[i]) && jb_raw(j, ",") && jb_int(j, (long)v.group_night[i]));
            g.close();
            const auto& s = t.solar;
            const size_t solar_at = jb_mark(j);  // the block is whole or left out (review 2026-12-11)
            jb_raw(j, ",\"solar\":");
            if (s.valid) {
                jb_raw(j, "{\"sfi\":");
                jb_int(j, s.sfi);
                jb_raw(j, ",\"ssn\":");
                jb_int(j, s.sunspots);
                jb_raw(j, ",\"a\":");
                jb_int(j, s.a_index);
                jb_raw(j, ",\"k\":");
                jb_int(j, s.k_index);
                jb_raw(j, ",\"aurora\":");
                jb_int(j, s.aurora);
                jb_raw(j, ",\"wind\":");
                if (s.solar_wind < 0) jb_raw(j, "null");
                else jb_num(j, s.solar_wind, 0);
                jb_raw(j, ",\"bz\":");
                jb_num(j, s.bz, 1);
                jb_raw(j, ",\"xray\":");
                jb_str(j, s.xray);
                jb_raw(j, ",\"geomag\":");
                jb_str(j, s.geomag);
                jb_raw(j, ",\"noise\":");
                jb_str(j, s.noise);
                jb_raw(j, ",\"muf\":");
                jb_str(j, s.muf);
                jb_raw(j, ",\"updated\":");
                jb_int(j, (long)s.updated_utc);
                jb_raw(j, ",\"vhf\":[");
                const char* const names[] = {"Aurora (north)", "6m Es Europe", "4m Es Europe", "2m Es Europe",
                                             "2m Es North America"};
                const char* const vals[] = {s.vhf.aurora_north, s.vhf.es_eu_6m, s.vhf.es_eu_4m, s.vhf.es_eu_2m,
                                            s.vhf.es_na_2m};
                bool first = true;
                for (int i = 0; i < 5; i++) {
                    if (!vals[i][0]) continue;
                    jb_raw(j, first ? "[" : ",[");
                    jb_str(j, names[i]);
                    jb_raw(j, ",");
                    jb_str(j, vals[i]);
                    jb_raw(j, "]");
                    first = false;
                }
                jb_raw(j, "]}");
            } else {
                jb_raw(j, "null");
            }
            if (j.full) jb_rewind(j, solar_at);
        }
#endif

        // ---- PSK: who heard the station ----------------------------------------------------------------------
#if WEB_PAGE_PSK
        // rows: [call, band, mode, snr|null, km (-1 = no locator), UTC heard]
        void build_psk(JsonBuf& j) {
            using services::PskManager;
            jb_raw(j, "{\"has\":");
            jb_raw(j, PskManager::has_result() ? "true" : "false");
            jb_raw(j, ",\"n\":");
            jb_int(j, PskManager::report_count());
            jb_raw(j, PskManager::count_capped() ? ",\"capped\":true" : ",\"capped\":false");
            jb_raw(j, ",\"countries\":");
            jb_int(j, PskManager::country_count());
            jb_raw(j, PskManager::is_fetching() ? ",\"fetching\":true" : ",\"fetching\":false");
            jb_raw(j, PskManager::refused() ? ",\"refused\":true" : ",\"refused\":false");
            jb_raw(j, PskManager::last_failed() ? ",\"failed\":true" : ",\"failed\":false");
            jb_raw(j, ",\"next\":");
            jb_int(j, (long)PskManager::next_fetch_s());
            jb_raw(j, ",\"rows\":");
            auto* rows = (services::PskRow*)malloc(PskManager::MAX_ROWS * sizeof(services::PskRow));
            const size_t n = rows ? PskManager::copy_rows(rows, PskManager::MAX_ROWS) : 0;
            JsonRows r{j};
            for (size_t i = 0; i < n; i++) {
                const auto& x = rows[i];
                r.end(r.begin() && jb_str(j, x.call) && jb_raw(j, ",") && jb_str(j, x.band) && jb_raw(j, ",") &&
                      jb_str(j, x.mode) && jb_raw(j, ",") && (x.has_snr ? jb_int(j, x.snr) : jb_raw(j, "null")) &&
                      jb_raw(j, ",") && jb_int(j, x.dist_km) && jb_raw(j, ",") && jb_int(j, (long)x.t));
            }
            free(rows);
            r.close();
        }
#endif

#if WEB_PAGE_SATS
        // ---- Satellites: the passes and events of the next 24 hours ------------------------------------------
        // False while a background task holds the records: try again next pass.
        bool build_sats(JsonBuf& j) {
            using services::SpaceManager;
            if (!SpaceManager::lock(0)) return false;
            const auto& v = SpaceManager::view();
            jb_raw(j, "{\"feed\":");
            jb_raw(j, v.has_feed ? "true" : "false");
            jb_raw(j, ",\"at\":");
            jb_int(j, (long)v.fetched_utc);
            jb_raw(j, ",\"failed\":");
            jb_int(j, (long)v.failed_utc);
            jb_raw(j, ",\"gen\":");
            jb_int(j, (long)v.generated_utc);
            jb_raw(j, ",\"passes_at\":");
            jb_int(j, (long)v.passes_utc);
            jb_raw(j, v.computing ? ",\"computing\":true" : ",\"computing\":false");
            // passes: [name, rise, highest, set, max elevation, azimuth at rise, at set, flags]
            jb_raw(j, ",\"passes\":");
            JsonRows r{j};
            const auto* sats = SpaceManager::sats();
            const auto* ps = SpaceManager::passes();
            for (uint8_t i = 0; ps && sats && i < v.pass_count; i++) {
                const auto& p = ps[i];
                const char* name = p.sat < v.sat_count ? sats[p.sat].name : "";
                r.end(r.begin() && jb_str(j, name) && jb_raw(j, ",") && jb_int(j, (long)p.aos) && jb_raw(j, ",") &&
                      jb_int(j, (long)p.tca) && jb_raw(j, ",") && jb_int(j, (long)p.los) && jb_raw(j, ",") &&
                      jb_int(j, p.max_el) && jb_raw(j, ",") && jb_int(j, p.az_aos) && jb_raw(j, ",") &&
                      jb_int(j, p.az_los) && jb_raw(j, ",") && jb_int(j, p.flags));
            }
            r.close();
            // events: [kind 0 contact / 1 SSTV, start, end, title, detail, Hz, mode, heard here]
            jb_raw(j, ",\"events\":");
            JsonRows e{j};
            const auto* ev = SpaceManager::events();
            for (uint8_t i = 0; ev && i < v.event_count; i++) {
                const auto& x = ev[i];
                e.end(e.begin() && jb_int(j, x.kind) && jb_raw(j, ",") && jb_int(j, (long)x.start) && jb_raw(j, ",") &&
                      jb_int(j, (long)x.end) && jb_raw(j, ",") && jb_str(j, x.title) && jb_raw(j, ",") &&
                      jb_str(j, x.detail) && jb_raw(j, ",") && jb_int(j, (long)x.freq_hz) && jb_raw(j, ",") &&
                      jb_str(j, x.mode) && jb_raw(j, x.audible_here ? ",true" : ",false"));
            }
            SpaceManager::unlock();
            e.close();
            return true;
        }
#endif

#if WEB_PAGE_APRS
        // ---- APRS: the stations heard (radar and list) -------------------------------------------------------
        // st: [call, type, km, bearing, course/speed, comment, age s, watched]
        void build_aprs(JsonBuf& j) {
            using services::AprsManager;
            jb_raw(j, "{\"on\":");
            jb_raw(j, AprsManager::is_connected() ? "true" : "false");
            jb_raw(j, ",\"st\":");
            JsonRows r{j};
            const char* watch = config::get().aprs_watch;
            {
                AprsManager::Lock lock;
                const auto* st = AprsManager::get_stations();
                const size_t n = AprsManager::get_station_count();
                for (size_t i = 0; st && i < n && i < 40; i++) {
                    const auto& s = st[i];
                    r.end(r.begin() && jb_str(j, s.callsign) && jb_raw(j, ",") && jb_str(j, s.type) && jb_raw(j, ",") &&
                          jb_num(j, s.distance_km, 1) && jb_raw(j, ",") && jb_int(j, s.bearing_deg) && jb_raw(j, ",") &&
                          jb_str(j, s.course_speed) && jb_raw(j, ",") && jb_str(j, s.comment) && jb_raw(j, ",") &&
                          jb_int(j, (long)((millis() - s.last_seen_millis) / 1000)) &&
                          jb_raw(j, services::aprs_watch::matches(watch, s.callsign) ? ",true" : ",false"));
                }
            }
            r.close();
        }
#endif

        // Builds page p into a new block; false when it can't now (memory, a lock taken): the next pass tries again.
        bool build(Page p) {
            const size_t cap = CAP[(uint8_t)p];
            // Not while a download holds the network (its TLS session needs the memory), nor without room to spare.
            if (services::net_lock_busy() || heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < cap + MEM_MARGIN)
                return false;
            Snap* s = (Snap*)malloc(sizeof(Snap) + cap);
            if (!s) return false;
            JsonBuf j;
            jb_init(j, s->text, cap + 1);
            j.reserve = 24;  // the closing text below
            bool ok = true;
            switch (p) {
#if WEB_PAGE_SPOTS
                case Page::Spots: build_spots(j); break;
#endif
#if WEB_PAGE_WEATHER
                case Page::Weather: build_weather(j); break;
#endif
#if WEB_PAGE_BANDS
                case Page::Bands: build_bands(j); break;
#endif
#if WEB_PAGE_PSK
                case Page::Psk: build_psk(j); break;
#endif
#if WEB_PAGE_SATS
                case Page::Sats: ok = build_sats(j); break;
#endif
#if WEB_PAGE_APRS
                case Page::Aprs: build_aprs(j); break;
#endif
                default: ok = false; break;
            }
            if (!ok) {
                free(s);
                return false;
            }
            jb_end(j, j.full ? ",\"more\":true}" : "}");
            s->len = j.len;
            s->built_ms = millis() | 1;
            // Give the unused part back (shrinking keeps the block where it is).
            Snap* t = (Snap*)realloc(s, sizeof(Snap) + s->len);
            if (t) s = t;
            put(p, std::shared_ptr<const Snap>(s, [](const Snap* x) { free((void*)x); }));
            return true;
        }
    }  // namespace

    bool built(Page p) {
        switch (p) {
            case Page::Spots:   return WEB_PAGE_SPOTS;
            case Page::Weather: return WEB_PAGE_WEATHER;
            case Page::Bands:   return WEB_PAGE_BANDS;
            case Page::Psk:     return WEB_PAGE_PSK;
            case Page::Sats:    return WEB_PAGE_SATS;
            case Page::Aprs:    return WEB_PAGE_APRS;
            default:            return false;
        }
    }

    void ask(Page p) {
        if (!built(p)) return;
        if ((uint8_t)p < N) asked_ms[(uint8_t)p] = millis() | 1;
    }

    std::shared_ptr<const Snap> get(Page p, uint32_t max_age_ms) {
        std::shared_ptr<const Snap> s;
        if ((uint8_t)p >= N) return s;
        portENTER_CRITICAL(&mux);
        s = slot[(uint8_t)p];
        portEXIT_CRITICAL(&mux);
        if (s && millis() - s->built_ms >= max_age_ms) s.reset();
        return s;
    }

    bool wants(Page p) { return (uint8_t)p < N && fresh(asked_ms[(uint8_t)p], WANT_MS); }

    void update() {
        static uint32_t last_ms = 0;
        if (millis() - last_ms < 100) return;  // ten passes a second is plenty for a browser's ask
        last_ms = millis();
        for (uint8_t i = 0; i < N; i++) {
            const Page p = (Page)i;
            const uint32_t at = asked_ms[i];
            std::shared_ptr<const Snap> cur;
            portENTER_CRITICAL(&mux);
            cur = slot[i];
            portEXIT_CRITICAL(&mux);
            if (!fresh(at, DROP_MS)) {
                if (cur) {
                    cur.reset();
                    put(p, nullptr);
                }
                continue;
            }
            // Asked since the last build, and that build is 2 s old: build again.
            if (cur && (millis() - cur->built_ms < REBUILD_MS || (int32_t)(at - cur->built_ms) < 0)) continue;
            cur.reset();
            build(p);
        }
    }

}  // namespace web_data
