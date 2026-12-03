#include "sources.h"
#include "../core/utf8_trim.h"
#include "link_watch.h"
#include "fresh_registry.h"
#include "list_release.h"
#include "net_connect.h"
#include "../hw/led_rgb.h"
#include "../core/crashlog.h"
#include "sota_manager.h"
#include "../config/config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <atomic>
#include <time.h>
#include <cstring>
#include <strings.h>

namespace services {

    static const char* CLUSTER_HOST = "cluster.sota.org.uk";
    static const uint16_t CLUSTER_PORT = 7300;
    static const size_t MAX_SPOTS = 30;

    SotaSpot* SotaManager::spots = nullptr;
    size_t SotaManager::spot_count = 0;
    bool SotaManager::fetching = false;
    bool SotaManager::dirty = false;
    bool SotaManager::running = false;
    uint32_t SotaManager::last_fetch_time = 0;

    // Set before the task is created, cleared by the task as its last action.
    static std::atomic<bool> task_alive{false};
    static std::atomic<bool> link_up{false};  // logged in (task writes, UI reads)
    static std::atomic<uint32_t> link_since{0};  // UTC epoch of the login, 0 if the clock isn't set
    static uint32_t last_rx = 0;  // millis() of the last byte received (link_watch.h); task only
    // Guards the spot list while the task reorders it; the UI reads it from loop().
    static portMUX_TYPE spots_mux = portMUX_INITIALIZER_UNLOCKED;

    void SotaManager::start() {
        if (running || task_alive) return;  // previous task may still be exiting

        const char* call = config::get().callsign;
        if (strlen(call) < 3 || strcmp(call, "N0CALL") == 0) {
            Serial.println("[SOTA] Callsign not set; cluster login skipped.");
            return;
        }
        if (!spots) {
            spots = (SotaSpot*)calloc(MAX_SPOTS, sizeof(SotaSpot));
            if (!spots) return;
        }

        running = true;
        task_alive = true;
        fetching = true;
        if (xTaskCreate(task_loop, "sota_cluster", jobs::job_stack(jobs::SOTA), NULL, 1, NULL) != pdPASS) {
            running = false;
            task_alive = false;
            fetching = false;
            Serial.println("[SOTA] Task creation failed (heap).");
        }
    }

    bool SotaManager::release_spots(bool shown, bool cycle_keeps) {
        if (!may_release_list(spots != nullptr, running || task_alive, shown, cycle_keeps)) return false;
        free(spots);
        spots = nullptr;
        spot_count = 0;
        return true;
    }

    void SotaManager::stop() { running = false; }

    bool SotaManager::is_stopped() { return !task_alive; }

    // Newest first; a new spot for an activator replaces that activator's older entry.
    void SotaManager::store_spot(const sota_cluster::ParsedSpot& p) {
        SotaSpot s{};
        strncpy(s.time, p.time, sizeof(s.time) - 1);
        utf8_copy(s.summit, sizeof(s.summit), p.summit);
        strncpy(s.mode, p.mode, sizeof(s.mode) - 1);
        strncpy(s.activator, p.activator, sizeof(s.activator) - 1);
        s.freq = p.freq_mhz;
        if (p.comment[0]) {
            utf8_copy(s.comment, sizeof(s.comment), p.comment);
            strncat(s.comment, " | ", sizeof(s.comment) - strlen(s.comment) - 1);
        }
        strncat(s.comment, "de ", sizeof(s.comment) - strlen(s.comment) - 1);
        strncat(s.comment, p.spotter, sizeof(s.comment) - strlen(s.comment) - 1);
        s.is_qrp = (strcasestr(s.comment, "QRP") != nullptr);

        portENTER_CRITICAL(&spots_mux);
        size_t i = 0;
        while (i < spot_count && strcmp(spots[i].activator, s.activator) != 0) i++;
        if (i == spot_count) {
            if (spot_count < MAX_SPOTS) spot_count++;  // use the free slot
            else i = MAX_SPOTS - 1;                    // drop the oldest
        }
        memmove(&spots[1], &spots[0], i * sizeof(SotaSpot));
        spots[0] = s;
        dirty = true;
        portEXIT_CRITICAL(&spots_mux);
        hw::led_rgb::trigger_traffic_pulse();  // data ingress (docs/LEDColours.md)
    }

    static constexpr int RECENT_MIN = 120;  // a SOTA spot older than this is likely over

    // Minutes since midnight UTC, or -1 before the clock is set.
    static int utc_minutes() {
        const time_t now = time(nullptr);
        if (now < 1700000000) return -1;
        struct tm t;
        gmtime_r(&now, &t);
        return t.tm_hour * 60 + t.tm_min;
    }

    void SotaManager::task_loop(void* param) {
        WiFiClient client;
        char line[192];
        size_t idx = 0;

        while (running) {
            if (!WiFi.isConnected()) {
                client.stop();
                for (int i = 0; i < 30 && running; i++) vTaskDelay(pdMS_TO_TICKS(100));
                continue;
            }

            if (!client.connected()) {
                link_up = false;
                Serial.printf("[SOTA] Connecting to %s:%u...\n", CLUSTER_HOST, CLUSTER_PORT);
                crashlog::mark(crashlog::SLOT_SOTA, 1);
                // Milliseconds: core 3 uses Stream::setTimeout(); core 2's WiFiClient took seconds, and
                // setTimeout(10) became 10 ms, so find("login:") never waited (v0.3.0 stress run).
                client.setTimeout(10000);  // bounds the wait for the login prompt
                if (!connect_host(client, CLUSTER_HOST, CLUSTER_PORT, 5000, crashlog::SLOT_SOTA) || !client.find("login:")) {
                    client.stop();
                    fresh::fail(fresh::SOTA);
                    Serial.println("[SOTA] Cluster unreachable; retrying in 30 s.");
                    for (int i = 0; i < 300 && running; i++) vTaskDelay(pdMS_TO_TICKS(100));
                    continue;
                }
                client.printf("%s\r\n", config::get().callsign);
                // The cluster sends only spots posted after login: sh/dx replays the ones it knows (SOTA's
                // advice, 2026-12-03), so the list isn't empty after a restart. After its prompt.
                if (client.find((char*)">")) client.print("sh/dx\r\n");
                idx = 0;
                fetching = false;
                Serial.println("[SOTA] Logged in to SOTA cluster.");
                {
                    const time_t now = time(nullptr);
                    link_since = now > 1700000000 ? (uint32_t)now : 0;  // before NTP: no time to show
                    link_up = true;
                }
                last_rx = millis();
            }

            while (client.available() && running) {
                char c = client.read();
                last_rx = millis();
                if (c == '\n') {
                    line[idx] = '\0';
                    fresh::ok(fresh::SOTA);
                    sota_cluster::ParsedSpot p;
                    crashlog::mark(crashlog::SLOT_SOTA, 2);
                    // Replayed spots go back hours: only the last RECENT_MIN minutes count as on air.
                    if (sota_cluster::parse_line(line, p) && sota_cluster::spot_recent(p.time, utc_minutes(), RECENT_MIN))
                        store_spot(p);
                    idx = 0;
                } else if (c != '\r' && idx < sizeof(line) - 1) {
                    line[idx++] = c;
                }
            }

            if (link_silent(last_rx, millis(), LINK_SILENT_QUIET_MS)) {
                Serial.printf("[SOTA] Link silent %u h; reconnecting\n", (unsigned)(LINK_SILENT_QUIET_MS / 3600000));
                client.stop();  // the connect branch above runs on the next pass
                last_rx = 0;
            }
            last_fetch_time = millis();  // live feed: never stale while connected
            vTaskDelay(pdMS_TO_TICKS(50));
        }

        client.stop();
        fetching = false;
        link_up = false;
        Serial.println("[SOTA] Cluster session closed.");
        task_alive = false;
        vTaskDelete(NULL);
    }

    bool SotaManager::is_connected() { return link_up; }
    uint32_t SotaManager::connected_since() { return link_since; }

} // namespace services
