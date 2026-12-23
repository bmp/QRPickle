#include "power_save.h"
#include "sources.h"
#include "../core/utf8_trim.h"
#include "link_watch.h"
#include "fresh_registry.h"
#include "net_connect.h"
#include "../core/mem_stats.h"
#include "../core/crashlog.h"
#include "hamalert_manager.h"
#include "sun_calc.h"
#include "location_source.h"
#include "../core/geo.h"
#include "../core/zones.h"
#include "hamalert_parse.h"
#include "../config/config.h"
#include "../hw/led_rgb.h" // Needed for LED telemetry
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <cstring>
#include <cstdio>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "../core/edition_gen.h"
#if QRP_HAS(HAMALERT)

namespace services {

    HamAlertMessage* HamAlertManager::messages = nullptr;
    size_t HamAlertManager::message_count = 0;
    bool HamAlertManager::connected = false;
    bool HamAlertManager::dirty = false;
    bool HamAlertManager::running = false;

    // The task is created once and then parks (socket closed, stack kept) instead of exiting when
    // stopped: deleting and re-creating it moved its stack around the heap on every stop and
    // fragmented it (docs/MEMORY.md, v0.2.5 coordinator).
    static std::atomic<bool> task_alive{false};
    static std::atomic<bool> parked{false};
    static uint32_t last_rx = 0;  // millis() of the last byte received (link_watch.h)

    void HamAlertManager::start() {
        if (running || power_save::limits().stop_live) return;  // Max power save and GPS only: off
        if (strlen(config::get().hamalert_password) == 0) {
            Serial.println("[HamAlert-Engine] Token password missing. Aborting start.");
            return;
        }

        if (!messages) {
            messages = (HamAlertMessage*)calloc(10, sizeof(HamAlertMessage)); 
            if (!messages) return;
        }

        if (task_alive) {  // parked: wake it
            running = true;
            return;
        }
        Serial.println("[HamAlert-Engine] Initializing background monitoring task...");
        running = true;
        task_alive = true;
        TaskHandle_t handle = nullptr;
        if (xTaskCreate(task_loop, "hamalert_task", jobs::job_stack(jobs::HAMALERT), NULL, 1, &handle) /* 3072 was tight (review 3.9) */ != pdPASS) {
            running = false;
            task_alive = false;
            Serial.println("[HamAlert-Engine] Task creation failed (heap).");
        }
        if (handle) mem_stats::watch_stack(mem_stats::STK_HAMALERT, handle);
    }

    void HamAlertManager::stop() { 
        running = false; 
        connected = false; 
    }
    bool HamAlertManager::is_stopped() { return !task_alive || parked; }
    bool HamAlertManager::is_connected() { return connected; }
    bool HamAlertManager::is_dirty() { return dirty; }

    static SemaphoreHandle_t list_mutex() {
        static SemaphoreHandle_t m = xSemaphoreCreateMutex();
        return m;
    }

    size_t HamAlertManager::copy_messages(HamAlertMessage* out, size_t max, bool clear) {
        xSemaphoreTake(list_mutex(), portMAX_DELAY);
        if (clear) dirty = false;
        const size_t n = message_count < max ? message_count : max;
        if (messages && n) memcpy(out, messages, n * sizeof(HamAlertMessage));
        xSemaphoreGive(list_mutex());
        return n;
    }

    static uint16_t json_ok = 0, json_bad = 0;
    uint16_t HamAlertManager::json_spots() { return json_ok; }
    uint16_t HamAlertManager::json_rejected() { return json_bad; }

    // Keeps the newest 10 alerts and signals the user (LED strobe).
    static void add_alert(HamAlertMessage* messages, size_t& count, bool& dirty, const HamAlertMessage& m) {
        xSemaphoreTake(list_mutex(), portMAX_DELAY);
        if (count < 10) {
            messages[count++] = m;
        } else {
            memmove(messages, messages + 1, 9 * sizeof(HamAlertMessage));
            messages[9] = m;
        }
        dirty = true;
        xSemaphoreGive(list_mutex());
        hw::led_rgb::trigger_priority_strobe();
    }

    void HamAlertManager::process_line(char* line) {
        fresh::ok(fresh::HAMALERT);

        if (line[0] == '{') {  // set/json (owner 2026-12-03)
            hamalert::JsonSpot j;
            if (!hamalert::parse_json_spot(line, j)) {
                if (json_bad < UINT16_MAX) json_bad++;
                Serial.println("[HamAlert] JSON spot not understood");
                return;
            }
            if (json_ok < UINT16_MAX) json_ok++;
            HamAlertMessage m{};
            strlcpy(m.time, j.time, sizeof(m.time));
            strlcpy(m.callsign, j.call, sizeof(m.callsign));
            strlcpy(m.freq, j.freq, sizeof(m.freq));
            strlcpy(m.mode, j.mode[0] ? j.mode : "DATA", sizeof(m.mode));
            strlcpy(m.type, j.type, sizeof(m.type));
            strlcpy(m.info, j.info[0] ? j.info : "Alert Triggered", sizeof(m.info));
            m.dist_km = -1;
            float lat, lon;
            if (zones::cq_centre(j.cq, lat, lon)) {
                const auto& c = config::get();
                const auto location = location_source::resolve(c);
                if (location.valid) m.dist_km = (int16_t)lroundf(geo::distance_km(location.lat, location.lon, lat, lon));
            }
            add_alert(messages, message_count, dirty, m);
            return;
        }

        if (strstr(line, "DX de") == nullptr) return;

        hamalert::SpotFields f;
        if (hamalert::split_spot(line, f) < 3) return;
        char* remainder = f.rest;

        HamAlertMessage m{};
        strncpy(m.freq, f.freq, sizeof(m.freq) - 1);
        strncpy(m.callsign, f.call, sizeof(m.callsign) - 1);

        int r_len = strlen(remainder);
        while (r_len > 0 && remainder[r_len - 1] == ' ') {
            remainder[r_len - 1] = '\0';
            r_len--;
        }

        char* last_space = strrchr(remainder, ' ');
        if (last_space) {
            strncpy(m.time, last_space + 1, sizeof(m.time)-1);
            *last_space = '\0'; 
        } else {
            strncpy(m.time, remainder, sizeof(m.time)-1);
            remainder[0] = '\0';
        }

        char* z_char = strchr(m.time, 'Z');
        if (z_char) *z_char = '\0';

        char* comment = remainder;
        while (*comment == ' ') comment++; 
        
        if (strlen(comment) > 0) {
            utf8_copy(m.info, sizeof(m.info), comment);
        } else {
            strncpy(m.info, "Alert Triggered", sizeof(m.info)-1);
        }

        if (strcasestr(comment, "SOTA")) strncpy(m.type, "SOTA", sizeof(m.type)-1);
        else if (strcasestr(comment, "POTA")) strncpy(m.type, "POTA", sizeof(m.type)-1);
        else if (strcasestr(comment, "WWFF")) strncpy(m.type, "WWFF", sizeof(m.type)-1);
        else strncpy(m.type, "DXCC", sizeof(m.type)-1);

        if (strcasestr(comment, "FT8")) strncpy(m.mode, "FT8", sizeof(m.mode)-1);
        else if (strcasestr(comment, "FT4")) strncpy(m.mode, "FT4", sizeof(m.mode)-1);
        else if (strcasestr(comment, "CW")) strncpy(m.mode, "CW", sizeof(m.mode)-1);
        else if (strcasestr(comment, "SSB")) strncpy(m.mode, "SSB", sizeof(m.mode)-1);
        else strncpy(m.mode, "DATA", sizeof(m.mode)-1);

        m.dist_km = -1;  // plain spot lines carry no zone
        add_alert(messages, message_count, dirty, m);
    }

    void HamAlertManager::task_loop(void* param) {
        vTaskDelay(pdMS_TO_TICKS(5000)); 

        WiFiClient client;
        client.setTimeout(5000);  // ms (core 3 Stream::setTimeout; core 2's WiFiClient took seconds)

        // JSON spots run to several hundred bytes: the line buffer is allocated once when the task starts
        // (not on this task's stack, the one with the least headroom; not static: docs/MEMORY.md rules 1, 3).
        constexpr size_t LINE_BYTES = 1024;
        char* buffer = (char*)malloc(LINE_BYTES);
        while (!buffer) {  // only possible at boot with the heap exhausted: try again later
            vTaskDelay(pdMS_TO_TICKS(10000));
            buffer = (char*)malloc(LINE_BYTES);
        }
        size_t buf_idx = 0;

        for (;;) {
            while (running) {
                auto& cfg = config::get();

                if (!WiFi.isConnected()) {
                    if (connected || client.connected()) {
                        client.stop();
                        connected = false;
                    }
                    for (int i = 0; i < 30 && running; i++) vTaskDelay(pdMS_TO_TICKS(100));
                    continue;
                }

                if (!connected) {
                    client.stop();
                    Serial.println("[HamAlert-Socket] Directing link to hamalert.org:7300...");

                    crashlog::mark(crashlog::SLOT_HAMALERT, 2);
                    const bool conn = connect_host(client, "hamalert.org", 7300, 5000, crashlog::SLOT_HAMALERT);
                    if (!conn) fresh::fail(fresh::HAMALERT);
                    if (conn) {
                        unsigned long timeout_mark = millis();
                        bool authenticated = false;

                        buf_idx = 0;
                        buffer[0] = '\0';

                        while (client.connected() && (millis() - timeout_mark < 15000) && !authenticated && running) {
                            if (client.available()) {
                                char c = client.read();
                                buffer[buf_idx++] = c;
                                buffer[buf_idx] = '\0';

                                if (strstr(buffer, "login:") || strstr(buffer, "callsign:") || strstr(buffer, "Callsign:")) {
                                    client.printf("%s\r\n", cfg.callsign);
                                    buf_idx = 0;
                                    buffer[0] = '\0';
                                } else if (strstr(buffer, "password:")) {
                                    client.printf("%s\r\n", cfg.hamalert_password);
                                    buf_idx = 0;
                                    buffer[0] = '\0';
                                }
                                // Only HamAlert's greeting proves the login worked (review 3.8).
                                else if (strstr(buffer, "Hello ")) {
                                    connected = true;
                                    last_rx = millis();
                                    authenticated = true;
                                    client.print("set/json\r\n");  // full spot details, incl. the CQ zone
                                    buf_idx = 0;
                                    buffer[0] = '\0';
                                } else if (strcasestr(buffer, "fail") || strcasestr(buffer, "incorrect") || strcasestr(buffer, "invalid")) {
                                    Serial.println("[HamAlert-Socket] Login rejected; check callsign/password.");
                                    break;
                                } else if (c == '\n' || buf_idx >= LINE_BYTES - 1) {
                                    buf_idx = 0;
                                    buffer[0] = '\0';
                                }
                            }
                            vTaskDelay(pdMS_TO_TICKS(10));
                        }

                        if (!authenticated && running) {
                            client.stop();
                            for (int i = 0; i < 300 && running; i++) vTaskDelay(pdMS_TO_TICKS(100));
                            continue;
                        }
                    } else {
                        client.stop();
                        for (int i = 0; i < 300 && running; i++) vTaskDelay(pdMS_TO_TICKS(100));
                        continue;
                    }
                }

                while (client.available() && running) {
                    char c = client.read();
                    last_rx = millis();
                    if (c == '\n') {
                        buffer[buf_idx] = '\0';
                        if (buf_idx > 0 && buffer[buf_idx - 1] == '\r') buffer[buf_idx - 1] = '\0';

                        if (buffer[0] != '#' && strlen(buffer) > 10) {
                            crashlog::mark(crashlog::SLOT_HAMALERT, 5);
                            process_line(buffer);
                        }
                        buf_idx = 0;
                    } else if (buf_idx < LINE_BYTES - 1) {
                        buffer[buf_idx++] = c;
                    }
                }

                if (connected && link_silent(last_rx, millis(), LINK_SILENT_QUIET_MS)) {
                    Serial.printf("[HamAlert] Link silent %u h; reconnecting\n", (unsigned)(LINK_SILENT_QUIET_MS / 3600000));
                    client.stop();  // the branch below reconnects
                }
                if (!client.connected() && connected) {
                    client.stop();
                    connected = false;
                    for (int i = 0; i < 300 && running; i++) vTaskDelay(pdMS_TO_TICKS(100));
                }

                crashlog::mark(crashlog::SLOT_HAMALERT, 6);
                vTaskDelay(pdMS_TO_TICKS(50));
            }

            client.stop();
            connected = false;
            Serial.println("[HamAlert-Socket] Safely suspended for Time-Slicing.");
            parked = true;  // socket closed by stop(); start() wakes the task
            while (!running) vTaskDelay(pdMS_TO_TICKS(200));
            parked = false;
            buf_idx = 0;
        }
    }
}  // namespace services
#endif  // QRP_HAS(HAMALERT)
