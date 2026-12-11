#include "sources.h"
#include "../core/utf8_trim.h"
#include "fresh_registry.h"
#include "list_release.h"
#include "net_lock.h"
#include "../core/mem_stats.h"
#include "../hw/led_rgb.h"
#include "pota_manager.h"
#include "../core/json_field.h"
#include "../config/config.h"
#include "sun_calc.h"
#include <math.h>
#include "../core/geo.h"
#include "../core/top_n.h"
#include "../core/metadata.h" 
#include <Arduino.h>
#include <WiFiClientSecure.h>
#include "safe_client.h"
#include <HTTPClient.h>
#include <cstring>
#include <ctype.h>
#include <strings.h>
#include "../core/edition_gen.h"
#if QRP_HAS(XOTA)

namespace services {

    PotaSpot* PotaManager::spots = nullptr;
    size_t PotaManager::spot_count = 0;
    bool PotaManager::fetching = false;
    bool PotaManager::dirty = false;
    uint32_t PotaManager::last_fetch_time = 0;
    bool PotaManager::failed = false;

    void PotaManager::deduce_mode(float freq, const char* comment, char* out_mode, size_t max_len) {
        if (strcasestr(comment, "FT8"))   { strncpy(out_mode, "FT8", max_len); return; }
        if (strcasestr(comment, "CW"))    { strncpy(out_mode, "CW", max_len); return; }
        if (strcasestr(comment, "SSB"))   { strncpy(out_mode, "SSB", max_len); return; }
        if (freq > 0.0f) {
            if (freq >= 14.000f && freq < 14.070f) { strncpy(out_mode, "CW", max_len); return; }
            if (freq >= 14.150f && freq <= 14.350f) { strncpy(out_mode, "SSB", max_len); return; }
        }
        strncpy(out_mode, "OTHER", max_len);
    }

    // One field of a spot object (core/json_field.h, shared with HamAlert); comments are cut to the field
    // on a whole UTF-8 letter. A missing or null field gives "" (the old reader copied "null").
    static void extract_json_value(const char* json, const char* key, char* out, size_t max_len) {
        json_field::get(json, key, out, max_len);
        utf8_trim_partial(out);
        size_t idx = strlen(out);
        while (idx > 0 && (out[idx - 1] == ' ' || out[idx - 1] == '\r' || out[idx - 1] == '\n')) out[--idx] = '\0';
    }

    static bool read_next_json_object(Stream& stream, char* buffer, size_t max_len) {
        int brace_depth = 0;
        size_t idx = 0;
        unsigned long start_ms = millis();
        
        while (millis() - start_ms < 4000) {
            if (!stream.available()) {
                delay(2); 
                continue;
            }
            char c = stream.read();
            
            if (brace_depth == 0) {
                if (c == '{') {
                    brace_depth = 1;
                    buffer[idx++] = c;
                } else if (c == ']') {
                    return false; 
                }
            } else {
                if (idx < max_len - 1) {
                    buffer[idx++] = c;
                }
                if (c == '{') brace_depth++;
                else if (c == '}') {
                    brace_depth--;
                    if (brace_depth == 0) {
                        buffer[idx] = '\0';
                        return true;
                    }
                }
            }
        }
        return false;
    }

    bool PotaManager::release_spots(bool shown, bool cycle_keeps) {
        if (!may_release_list(spots != nullptr, fetching, shown, cycle_keeps)) return false;
        free(spots);
        spots = nullptr;
        spot_count = 0;
        last_fetch_time = 0;  // the next xOTA visit fetches at once
        dirty = true;
        return true;
    }

    bool PotaManager::fetch_async() {
        // Another download holds the network: no list, no task yet (xOTA's fetch timer retries).
        if (net_lock_busy()) return false;
        if (!spots) {
            spots = (PotaSpot*)calloc(30, sizeof(PotaSpot));
            if (!spots) return true;  // no memory: reported by the empty list
        }

        if (fetching || (millis() - last_fetch_time < 30000 && last_fetch_time != 0)) return true;
        fetching = true;
        // Off the UI thread (review 3.3): the TLS handshake and stream used to freeze the screen.
        // 6 KB: 4.2 KB of 8 KB was never used (mem.stack_free.pota); the 2 KB go to the TLS session.
        if (xTaskCreate(fetch_task, "pota_fetch", jobs::job_stack(jobs::POTA), NULL, 1, NULL) != pdPASS) {
            fetching = false;
            Serial.println("[POTA] Task creation failed (heap).");
        }
        return true;
    }

    void PotaManager::fetch_task(void*) {
        mem_stats::job_begin("pota");
        run_fetch();
        if (failed) fresh::fail(fresh::POTA);
        else fresh::ok(fresh::POTA);
        mem_stats::job_end();
        mem_stats::note_stack(mem_stats::STK_POTA);
        vTaskDelete(NULL);
    }

    void PotaManager::run_fetch() {
        failed = true;  // until a list arrives
        NetLock lock;
        if (!lock.held() || !tls_heap_ready("POTA fetch")) {
            fetching = false;
            return;
        }
        Serial.println("[POTA] Fetch started.");

        SafeTlsClient secureClient;  // thread-safe DNS (safe_client.h)
        secureClient.setInsecure(); 

        HTTPClient http;
        http.useHTTP10(true); 
        http.begin(secureClient, "https://api.pota.app/spot/activator");
        
        char user_agent[64];
        snprintf(user_agent, sizeof(user_agent), "%s/%s", meta::FW_NAME, meta::FW_VERSION);
        http.addHeader("User-Agent", user_agent); 
        
        // Hard-closes the link instantly to clear lingering cache sockets
        http.addHeader("Connection", "close"); 
        
        http.setTimeout(8000); 

        int httpCode = http.GET();
        if (httpCode == HTTP_CODE_OK) {
            Stream& stream = http.getStream();
            stream.setTimeout(3000);

            if (stream.find('[')) {
                spot_count = 0;
                char chunk[512];

                float my_lat, my_lon;  // the station (Settings lat/lon, else the grid centre)
                {
                    const auto& c = config::get();
                    sun::station_location(c.latlon_set, c.lat, c.lon, c.grid, my_lat, my_lon);
                }
                // The API lists one spot per activator in no time order: keep the 30 newest, newest first
                // (owner 2026-12-03: NEW must mean newest first; the first 30 sent weren't the newest).
                for (int objects = 0; objects < 400; objects++) {
                    if (!read_next_json_object(stream, chunk, sizeof(chunk))) break;

                    PotaSpot s{};
                    char time_buf[24] = {0};
                    extract_json_value(chunk, "spotTime", time_buf, sizeof(time_buf));
                    char id_buf[16] = {0};
                    extract_json_value(chunk, "spotId", id_buf, sizeof(id_buf));
                    s.id = (uint32_t)strtoul(id_buf, nullptr, 10);
                    if (strlen(time_buf) >= 16) snprintf(s.time, sizeof(s.time), "%.5s", time_buf + 11);

                    extract_json_value(chunk, "reference", s.reference, sizeof(s.reference));
                    extract_json_value(chunk, "activator", s.activator, sizeof(s.activator));
                    extract_json_value(chunk, "comments", s.comment, sizeof(s.comment));

                    char freq_buf[16] = {0};
                    extract_json_value(chunk, "frequency", freq_buf, sizeof(freq_buf));
                    float f = atof(freq_buf);
                    if (f > 0) s.freq = (f > 1000.0f) ? (f / 1000.0f) : f;

                    extract_json_value(chunk, "mode", s.mode, sizeof(s.mode));
                    if (strlen(s.mode) > 0) {
                        for(char* p = s.mode; *p; ++p) *p = toupper(*p);
                    } else {
                        deduce_mode(s.freq, s.comment, s.mode, sizeof(s.mode));
                    }
                    
                    s.is_qrp = (strcasestr(s.comment, "QRP") != nullptr);

                    // The park's position comes with every spot: an exact distance for SORT FAR.
                    s.dist_km = -1;
                    char lat_buf[16] = {0}, lon_buf[16] = {0};
                    extract_json_value(chunk, "latitude", lat_buf, sizeof(lat_buf));
                    extract_json_value(chunk, "longitude", lon_buf, sizeof(lon_buf));
                    if (lat_buf[0] && lon_buf[0]) {
                        s.dist_km = (int16_t)lroundf(geo::distance_km(my_lat, my_lon, (float)atof(lat_buf), (float)atof(lon_buf)));
                    }
                    spot_count = top_n::insert(spots, spot_count, 30, s,
                                               [](const PotaSpot& a, const PotaSpot& b) { return a.id > b.id; });
                }
                dirty = true;
                failed = false;
                hw::led_rgb::trigger_traffic_pulse();  // data ingress (docs/LEDColours.md)
                Serial.printf("[POTA] Success. Mapped %u spots.\n", spot_count);
            }
        } else {
            Serial.printf("[POTA] Failed. HTTP Code: %d\n", httpCode);
        }

        http.end();
        secureClient.stop();
        
        last_fetch_time = millis();
        fetching = false;
    }
}
#endif  // QRP_HAS(XOTA)
