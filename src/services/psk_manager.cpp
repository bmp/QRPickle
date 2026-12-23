#include "../core/edition_gen.h"
#if QRP_HAS(PSK)  // the editions that have the PSK screen (docs/features.toml)
#include "psk_manager.h"
#include "psk_parse.h"
#include "sources.h"
#include "fresh_registry.h"
#include "list_release.h"
#include "net_lock.h"
#include "safe_client.h"
#include "sun_calc.h"
#include "location_source.h"
#include "../config/config.h"
#include "../core/geo.h"
#include "../core/mem_stats.h"
#include "../core/metadata.h"
#include "../core/top_n.h"
#include "../hw/led_rgb.h"
#include "wifi_manager.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <math.h>
#include <string.h>

namespace services {

    PskRow* PskManager::rows = nullptr;
    size_t PskManager::row_count = 0;
    uint16_t PskManager::reports = 0, PskManager::countries = 0;
    volatile bool PskManager::capped = false, PskManager::result = false;
    volatile bool PskManager::fetching = false;
    volatile bool PskManager::dirty = false;
    volatile bool PskManager::failed = false;
    uint32_t PskManager::last_fetch_ms = 0;
    volatile uint32_t PskManager::refused_until_ms = 0;

    static portMUX_TYPE rows_mux = portMUX_INITIALIZER_UNLOCKED;  // the task writes, the screen copies
    static constexpr uint32_t MIN_INTERVAL_MS = 5 * 60 * 1000;  // PSKReporter: no more often than this
    static constexpr uint32_t REFUSED_WAIT_MS = 30 * 60 * 1000;  // after HTTP 429 (its limit is per IP)
    static constexpr uint32_t READ_DEADLINE_MS = 20000;  // the whole reply; NetLock is held meanwhile
    static constexpr int MAX_LINES = 1000;  // a busy station has hundreds an hour
    // No byte for this long, still open: the reply stalled (shown cut). As long as the request's timeout: TCP's
    // resends after a lost packet take ~1 s, then ~2 s (3 s cut replies short on a weak link; review 2026-12-10).
    static constexpr uint32_t IDLE_MS = 8000;
    static constexpr size_t MAX_COUNTRIES = 48;

    bool PskManager::fetch_if_due() {
        const auto& c = config::get();
        if (!c.psk_enabled || !c.callsign[0] || fetching || !wifi_manager_is_connected()) return true;
        const uint32_t now = millis();
        if (refused_until_ms && (int32_t)(now - refused_until_ms) < 0) return true;
        refused_until_ms = 0;
        if (last_fetch_ms && now - last_fetch_ms < MIN_INTERVAL_MS) return true;
        if (net_lock_busy()) return false;
        if (!rows) {
            rows = (PskRow*)calloc(MAX_ROWS, sizeof(PskRow));
            if (!rows) return true;  // no memory: the screen shows the empty list
        }
        fetching = true;
        last_fetch_ms = now;
        if (xTaskCreate(fetch_task, "psk_fetch", jobs::job_stack(jobs::PSK), nullptr, 1, nullptr) != pdPASS) {
            fetching = false;
            Serial.println("[PSK] Task creation failed (heap).");
        }
        return true;
    }

    void PskManager::fetch_task(void*) {
        mem_stats::job_begin("psk");
        run_fetch();
        if (failed) fresh::fail(fresh::PSK);
        else fresh::ok(fresh::PSK);
        mem_stats::job_end();
        mem_stats::note_stack(mem_stats::STK_PSK);
        fetching = false;
        dirty = true;  // after fetching ends: the screen redraws with the result (not "Asking..." for 30 s)
        vTaskDelete(nullptr);
    }

    void PskManager::run_fetch() {
        failed = true;  // until a reply arrives
        char call[sizeof(config::Config::callsign)];
        uint8_t window;
        float my_lat, my_lon;
        {
            const auto& c = config::get();
            strlcpy(call, c.callsign, sizeof(call));
            window = c.psk_window;
            const auto location = location_source::resolve(c);
            my_lat = location.lat;
            my_lon = location.lon;
        }
        // Only the callsign goes to PSKReporter ('/' as %2F); no contact address.
        char enc[3 * sizeof(call)] = "";
        for (size_t i = 0, o = 0; call[i] && o + 4 < sizeof(enc); i++) {
            if (call[i] == '/') o += (size_t)snprintf(enc + o, sizeof(enc) - o, "%%2F");
            else enc[o++] = call[i], enc[o] = '\0';
        }
        char url[160];
        snprintf(url, sizeof(url),
                 "https://retrieve.pskreporter.info/query?senderCallsign=%s&flowStartSeconds=-%u&rronly=1&noactive=1",
                 enc, (unsigned)window * 60u);

        NetLock lock;
        if (!lock.held() || !tls_heap_ready("PSKReporter")) {
            last_fetch_ms = 0;  // PSKReporter wasn't asked: the next tick may try again (not 5 min later)
            return;
        }
        SafeTlsClient tls;  // thread-safe DNS (safe_client.h)
        tls.setInsecure();
        HTTPClient http;
        http.useHTTP10(true);  // a plain body to read line by line
        http.setTimeout(8000);
        http.begin(tls, url);
        char ua[48];
        snprintf(ua, sizeof(ua), "%s/%s", meta::FW_NAME, meta::FW_VERSION);
        http.addHeader("User-Agent", ua);
        const int code = http.GET();
        if (code == 429) {
            refused_until_ms = millis() + REFUSED_WAIT_MS;
            if (!refused_until_ms) refused_until_ms = 1;
            Serial.println("[PSK] PSKReporter: too many requests (429); next try in 30 min");
        } else if (code == HTTP_CODE_OK) {
            // One report per line, newest kept; all of them counted (reports, countries). The buffers live in one
            // heap block (the task's stack holds the TLS session's calls: 1 KB was left with them on it).
            struct Work {
                PskRow found[MAX_ROWS];
                char seen[MAX_COUNTRIES][6];
                char line[768];
            };
            Work* w = static_cast<Work*>(malloc(sizeof(Work)));
            if (!w) {
                Serial.println("[PSK] No memory for the reply");
                http.end();
                tls.stop();
                return;
            }
            size_t n = 0, n_seen = 0;
            uint16_t total = 0;
            // Bytes are read only while available() reports them. PSKReporter answers HTTP/1.0 and closes, and a
            // closed TLS client must not be read: core 3.3's stop_ssl_socket() leaves its socket number at 0, so
            // every read() retried a socket option on it and logged "fail on 0, errno: 9" every 10 ms until the
            // stream's 3 s timeout ran out, on each fetch (readBytesUntil, measured 2026-12-10).
            // The reply is complete only with its closing tag (psk::is_reply_end): reading stops there, without
            // waiting for the close. A connection that ends before it (a reset; a proxy closing it) is cut.
            Stream& s = http.getStream();
            const uint32_t t0 = millis();
            uint32_t last_data = t0;
            bool complete = false;  // the closing tag arrived
            const char* ended = nullptr;  // why reading stopped without it (the log); "closed" may follow the tag
            for (int lines = 0; !complete && !ended; lines++) {
                if (lines >= MAX_LINES) {
                    ended = "line limit";
                    break;
                }
                size_t len = 0;
                bool whole = false;  // the line ended with '\n'
                while (!ended) {  // one line
                    if (millis() - t0 > READ_DEADLINE_MS) {
                        ended = "deadline";
                    } else if (s.available() > 0) {
                        const int ch = s.read();
                        if (ch < 0) continue;
                        last_data = millis();
                        if (ch == '\n') {
                            whole = true;
                            break;
                        }
                        if (len < sizeof(w->line) - 1) w->line[len++] = (char)ch;
                    } else if (!http.connected()) {
                        ended = "closed";
                    } else if (millis() - last_data > IDLE_MS) {
                        ended = "stalled";  // still open but silent
                    } else {
                        vTaskDelay(pdMS_TO_TICKS(10));
                    }
                }
                w->line[len] = '\0';
                // The loop ends after this line; a report sharing the tag's line is still counted below. The last
                // line may have no '\n'.
                complete = psk::is_reply_end(w->line);
                if (!whole && !complete) continue;  // cut off mid-way: not a report (mode, SNR or country missing)
                psk::Report r;
                if (!psk::parse_line(w->line, r)) continue;
                if (total < UINT16_MAX) total++;
                n_seen = psk::count_country(w->seen, n_seen, MAX_COUNTRIES, r.dxcc);
                PskRow row{};
                strlcpy(row.call, r.call, sizeof(row.call));
                strlcpy(row.band, psk::band(r.freq_hz), sizeof(row.band));
                strlcpy(row.mode, r.mode, sizeof(row.mode));
                row.snr = r.snr;
                row.has_snr = r.has_snr;
                row.t = r.t;
                row.dist_km = -1;
                row.lat10 = row.lon10 = 0;
                float lat, lon;
                if (r.grid[0] && sun::grid_to_latlon(r.grid, lat, lon)) {
                    row.dist_km = (int16_t)lroundf(geo::distance_km(my_lat, my_lon, lat, lon));
                    row.lat10 = (int16_t)lroundf(lat * 10);
                    row.lon10 = (int16_t)lroundf(lon * 10);
                }
                n = top_n::insert(w->found, n, MAX_ROWS, row, [](const PskRow& a, const PskRow& b) { return a.t > b.t; });
            }
            if (!complete && !total) {
                // No report and no closing tag (an empty or cut body, an error text): a failure, not "nobody heard
                // you"; the last list stays (review 2026-12-10).
                free(w);
                Serial.printf("[PSK] Failed: no reports and no closing tag (%s)\n", ended ? ended : "?");
            } else {
                portENTER_CRITICAL(&rows_mux);
                if (rows) {
                    memcpy(rows, w->found, n * sizeof(PskRow));
                    row_count = n;
                }
                reports = total;
                countries = (uint16_t)n_seen;
                capped = !complete;  // more was coming
                result = true;
                portEXIT_CRITICAL(&rows_mux);
                free(w);
                failed = false;
                dirty = true;
                if (reports) hw::led_rgb::trigger_traffic_pulse();  // data ingress (docs/LEDColours.md)
                Serial.printf("[PSK] %u%s reports, %u countries\n", (unsigned)reports, capped ? "+" : "",
                              (unsigned)countries);
                if (!complete) Serial.printf("[PSK] The reply ended without its closing tag (%s)\n", ended ? ended : "?");
            }
        } else {
            Serial.printf("[PSK] Failed. HTTP code %d\n", code);
        }
        http.end();
        tls.stop();
        dirty = true;  // the screen shows the result (or the failure)
    }

    uint32_t PskManager::next_fetch_s() {
        const uint32_t now = millis();
        if (refused_until_ms && (int32_t)(refused_until_ms - now) > 0) return (refused_until_ms - now) / 1000;
        if (!last_fetch_ms || now - last_fetch_ms >= MIN_INTERVAL_MS) return 0;
        return (MIN_INTERVAL_MS - (now - last_fetch_ms)) / 1000;
    }

    size_t PskManager::copy_rows(PskRow* out, size_t max) {
        portENTER_CRITICAL(&rows_mux);
        const size_t n = rows ? (row_count < max ? row_count : max) : 0;
        if (n) memcpy(out, rows, n * sizeof(PskRow));
        portEXIT_CRITICAL(&rows_mux);
        return n;
    }

    bool PskManager::release_rows(bool shown, bool cycle_keeps) {
        if (!may_release_list(rows != nullptr, fetching, shown, cycle_keeps)) return false;
        portENTER_CRITICAL(&rows_mux);
        PskRow* p = rows;
        rows = nullptr;
        row_count = 0;
        reports = countries = 0;  // with the list: a quick return shows "next update in N min", not old counts
        capped = false;
        result = false;
        portEXIT_CRITICAL(&rows_mux);
        free(p);
        dirty = true;  // the 5-minute spacing stays: a quick return waits (next_fetch_s), PSKReporter blocks otherwise
        return true;
    }

}  // namespace services
#endif  // QRP_HAS(PSK)
