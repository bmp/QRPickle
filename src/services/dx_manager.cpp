#include "sources.h"
#include "../core/utf8_trim.h"
#include "link_watch.h"
#include "fresh_registry.h"
#include <esp_attr.h>  // RTC_NOINIT_ATTR
#include "../core/crashlog.h"
#include "../hw/led_rgb.h"
#include "net_connect.h"
#include "dx_manager.h"
#include "dx_location.h"
#include "dx_show.h"
#include "../core/spot_time.h"
#include "../core/top_n.h"
#include "sun_calc.h"
#include "location_source.h"
#include "../core/geo.h"
#include "../config/config.h"
#include <WiFi.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include "../core/edition_gen.h"
#if QRP_HAS(DX)

namespace services {

    WiFiClient client;
    
    DxStatus DxManager::status = DX_STATUS_DISCONNECTED;
    // The list lives in RTC slow memory (8 KB beside the heap, ~7 KB of it unused), not the heap: it stays
    // between visits (the page shows the last spots at once, a reconnect replays only what is new) at no heap
    // cost, now that the connection closes when the page goes (owner 2026-12-05). Cleared on the first start.
    RTC_NOINIT_ATTR static DxSpot rtc_spots[50];
    DxSpot* DxManager::spots = nullptr;
    size_t DxManager::spot_count = 0;
    bool DxManager::buffer_dirty = false; 
    
    char DxManager::line_buffer[160] = {0};
    size_t DxManager::line_idx = 0;
    uint32_t DxManager::state_timer = 0;
    bool DxManager::using_secondary = false;

    // The blocking part of connecting (DNS + connect, up to ~6 s with both clusters down) runs
    // in this short-lived task instead of the UI thread (review 3.3/3.12). It touches `client`
    // only until it hands over by setting status = CONNECTING; after that only update() does.
    static std::atomic<bool> dial_alive{false};

    // Locations (dx_location.h): which cluster program this is, whether its location command went out,
    // and how many spots since login carried a location (none after 10 spots: "No locations").
    static dxloc::Cluster cluster = dxloc::Cluster::Unknown;
    static bool location_cmd_sent = false;
    static uint16_t spots_since_login = 0, located_since_login = 0;
    // The list filled on connect (dx_show.h): "sh/dx 30" once per connection, after the location command
    // (or 5 s after login on a program QRPickle doesn't know).
    static bool show_sent = false;
    static uint32_t connected_at = 0;
    constexpr uint32_t SHOW_UNKNOWN_DELAY_MS = 5000;

    static void note_cluster(const char* text) {
        if (cluster == dxloc::Cluster::Unknown) cluster = dxloc::detect(text);
    }

    bool DxManager::no_locations() { return spots_since_login >= 10 && located_since_login == 0; }
    static std::atomic<bool> stop_requested{false};
    // When the connection last closed (UTC, 0 = not yet): a kept list older than the replay's 2 hours is dropped
    // on the next start, so a visit after a long gap doesn't open on stale spots (review 2026-12-06).
    static uint32_t stopped_utc = 0;
    static uint32_t last_rx = 0;  // millis() of the last byte received (link_watch.h); main loop only

    void DxManager::start() {
        // Back on the page while the last visit's dial still runs: keep that dial instead of letting its pending
        // stop close the new visit's connection (review 2026-12-06: the page then waited 30 s).
        if (dial_alive) {
            stop_requested = false;
            return;
        }
        if (status != DX_STATUS_DISCONNECTED) {
            if (!stop_requested) return;  // connected or logging in: nothing to do
            stop();  // a stop that arrived during the dial's hand-over left the socket open (reap())
        }

        if (!spots) {  // first start since boot: RTC memory holds whatever was there before
            memset(rtc_spots, 0, sizeof(rtc_spots));
            spots = rtc_spots;
            spot_count = 0;
        } else if (stopped_utc && (uint32_t)time(nullptr) - stopped_utc > spot_time::REPLAY_MAX_AGE_MIN * 60u) {
            clear_spots();
        }

        line_idx = 0;
        using_secondary = false;
        cluster = dxloc::Cluster::Unknown;
        location_cmd_sent = false;
        show_sent = false;
        spots_since_login = located_since_login = 0;
        buffer_dirty = true;
        stop_requested = false;
        status = DX_STATUS_DIALING;
        dial_alive = true;
        if (xTaskCreate(dial_task, "dx_dial", jobs::job_stack(jobs::DX), NULL, 1, NULL) != pdPASS) {
            dial_alive = false;
            status = DX_STATUS_DISCONNECTED;
            Serial.println("[DX Engine] Dial task creation failed (heap).");
        }
    }

    void DxManager::dial_task(void*) {
        const auto& cfg = config::get();
        char host_p[sizeof(cfg.dx_url_primary)], host_s[sizeof(cfg.dx_url_secondary)];
        strncpy(host_p, cfg.dx_url_primary, sizeof(host_p));
        strncpy(host_s, cfg.dx_url_secondary, sizeof(host_s));
        uint16_t port_p = cfg.dx_port_primary, port_s = cfg.dx_port_secondary;

        Serial.printf("[DX Engine] Connecting to Primary Node: %s:%u\n", host_p, port_p);
        bool ok = connect_host(client, host_p, port_p, 3000, crashlog::SLOT_NET);
        if (!ok && !stop_requested) {
            Serial.println("[DX Engine] Primary connection failed, attempting Secondary...");
            using_secondary = true;
            ok = connect_host(client, host_s, port_s, 3000, crashlog::SLOT_NET);
        }

        if (stop_requested) {
            if (ok) client.stop();
            status = DX_STATUS_DISCONNECTED;
        } else if (ok) {
            state_timer = millis();
            status = DX_STATUS_CONNECTING;  // hand-over: update() owns the socket from here
        } else {
            fresh::fail(fresh::DX);
            Serial.println("[DX Engine] Secondary connection failed completely.");
            status = DX_STATUS_DISCONNECTED;
        }
        dial_alive = false;
        vTaskDelete(NULL);
    }

    // A stop() that came while the dial task was handing over (status CONNECTING, dial_alive still set) only set
    // stop_requested; with the page gone nobody reads the socket. Main loop, every few seconds (screen_cycle.cpp).
    void DxManager::reap() {
        if (stop_requested && !dial_alive && status != DX_STATUS_DISCONNECTED) stop();
    }

    void DxManager::stop() {
        if (dial_alive) {
            // The dial task still owns the socket; it closes it and finishes the state change.
            stop_requested = true;
            buffer_dirty = false;
            return;
        }
        if (client.connected()) client.println("bye");
        // Always closed: after the cluster hangs up connected() is false, and the socket (1 of lwIP's 16) and its
        // receive buffer stayed open until the next start() (review 2026-12-10).
        client.stop();
        if (status != DX_STATUS_DISCONNECTED) stopped_utc = (uint32_t)time(nullptr);
        status = DX_STATUS_DISCONNECTED;
        buffer_dirty = false;
        // We intentionally DO NOT free the spots array here anymore. 
        // This prevents Use-After-Free race conditions during time-slicing pauses!
        Serial.println("[DX Engine] Socket safely suspended for Time-Slicing.");
    }

    void DxManager::clear_spots() {
        if (spots) {
            memset(spots, 0, 50 * sizeof(DxSpot));
        }
        spot_count = 0;
        buffer_dirty = true;
    }

    void DxManager::update() {
        if (status == DX_STATUS_DISCONNECTED || status == DX_STATUS_DIALING || !spots) return;

        if (status == DX_STATUS_CONNECTING || status == DX_STATUS_AUTHORIZING) {
            if (millis() - state_timer > 10000) {
                Serial.println("[DX Engine] Connection or authorization timed out.");
                stop();
                return;
            }
        }

        while (client.available()) {
            char c = client.read();
            last_rx = millis();

            if (line_idx < sizeof(line_buffer) - 1) {
                line_buffer[line_idx++] = c;
                line_buffer[line_idx] = '\0';
            } else {
                line_idx = 0;
                line_buffer[0] = '\0';
            }

            if (status == DX_STATUS_CONNECTING) {
                if (strcasestr(line_buffer, "login:") || 
                    strcasestr(line_buffer, "call:") || 
                    strcasestr(line_buffer, "callsign:") || 
                    strcasestr(line_buffer, "enter your call")) {
                    
                    Serial.printf("[DX Engine] Sending automated credential authorization: %s\n", config::get().callsign);
                    client.println(config::get().callsign);
                    status = DX_STATUS_AUTHORIZING;
                    line_idx = 0;
                    line_buffer[0] = '\0';
                    buffer_dirty = true;
                    continue;
                }
            }

            if (status == DX_STATUS_AUTHORIZING && (c == '\n' || c == '>')) note_cluster(line_buffer);

            if (status == DX_STATUS_AUTHORIZING) {
                if (c == '>' || strcasestr(line_buffer, "welcome") || strcasestr(line_buffer, "cluster")) {
                    status = DX_STATUS_CONNECTED;
                    last_rx = millis();
                    connected_at = last_rx;
                    Serial.println("[DX Engine] Full pipeline established.");
                    line_idx = 0;
                    line_buffer[0] = '\0';
                    buffer_dirty = true;
                    continue;
                }
            }

            if (status == DX_STATUS_CONNECTED) {
                if (c == '\n' || c == '\r') {
                    if (line_idx > 1) {
                        line_buffer[line_idx - 1] = '\0'; 
                        handle_line(line_buffer);
                    }
                    line_idx = 0;
                    line_buffer[0] = '\0';
                }
            }
        }

        // Ask for locations once per connection, as soon as the program is known (stored on the cluster under
        // the callsign; dx_location.h). Unknown programs get no command and show no distances.
        if (status == DX_STATUS_CONNECTED && !location_cmd_sent && cluster != dxloc::Cluster::Unknown) {
            location_cmd_sent = true;
            client.print(dxloc::login_command(cluster));
            client.print("\r\n");
            Serial.printf("[DX Engine] Cluster type %d: asked for locations\n", (int)cluster);
        }
        // Only with the clock set: without it no replayed spot can be told recent (dxshow::recent).
        if (status == DX_STATUS_CONNECTED && !show_sent && spot_time::utc_now_min() >= 0 &&
            (location_cmd_sent || millis() - connected_at > SHOW_UNKNOWN_DELAY_MS)) {
            show_sent = true;
            client.print(dxshow::COMMAND);
            client.print("\r\n");
        }

        if (status == DX_STATUS_CONNECTED && link_silent(last_rx, millis(), LINK_SILENT_DX_MS)) {
            Serial.printf("[DX Engine] Link silent %u min; dropping it\n", (unsigned)(LINK_SILENT_DX_MS / 60000));
            client.stop();  // handled as a lost connection below
        }
        if (!client.connected() && status != DX_STATUS_DISCONNECTED) {
            Serial.println("[DX Engine] Connection lost to remote node.");
            stop(); 
        }
    }

    void DxManager::handle_line(const char* line) {
        fresh::ok(fresh::DX);
        if (strncmp(line, "DX de ", 6) == 0) {
            parse_dx_line(line);
        } else if (show_sent) {
            add_replayed(line);  // ignores anything that isn't a row of the sh/dx reply
            note_cluster(line);
        } else {
            note_cluster(line);
        }
    }

    // A row of the sh/dx reply: placed by its time (the programs send newest or oldest first), left out when
    // older than spot_time::REPLAY_MAX_AGE_MIN by date and time, or already in the list (a reconnect replays what we
    // have).
    void DxManager::add_replayed(const char* line) {
        dxshow::ShowDxRow r;
        if (!spots || !dxshow::parse(line, r)) return;
        if (!dxshow::recent(r.utc, (uint32_t)time(nullptr))) return;  // by date and time: not yesterday's
        const int now = spot_time::utc_now_min();
        for (size_t i = 0; i < spot_count; i++) {
            // The same call and frequency within DUP_MIN (a live spot's time is when it arrived here, the
            // replayed one's the cluster's: their clocks may differ a little).
            constexpr int DUP_MIN = 5;
            const int d = spots[i].utc_min < 0 ? 0 : abs(r.utc_min - spots[i].utc_min);
            if (strcmp(spots[i].dx_call, r.call) == 0 && fabsf(spots[i].freq - r.freq_khz) < 1.0f &&
                (d <= DUP_MIN || d >= 1440 - DUP_MIN))
                return;
        }
        DxSpot s{};
        snprintf(s.dx_call, sizeof(s.dx_call), "%s", r.call);
        snprintf(s.spotter, sizeof(s.spotter), "%s", r.spotter);
        snprintf(s.comment, sizeof(s.comment), "%s", r.comment);
        s.freq = r.freq_khz;
        s.utc_min = (int16_t)r.utc_min;
        s.dist_km = -1;  // sh/dx rows carry no location
        deduce_mode(s.freq, s.comment, s.mode, sizeof(s.mode));
        // Newest first: a spot goes before every older one (without a clock: after the ones there).
        spot_count = top_n::insert(spots, spot_count, 50, s,
                                   [now](const DxSpot& a, const DxSpot& b) { return dxshow::newer(a.utc_min, b.utc_min, now); });
        buffer_dirty = true;
    }

    void DxManager::parse_dx_line(const char* line) {
        if (strlen(line) < 60 || !spots) return;

        DxSpot spot{};

        snprintf(spot.spotter, sizeof(spot.spotter), "%.9s", line + 6);
        char* colon = strchr(spot.spotter, ':');
        if (colon) *colon = '\0';
        for (int i = strlen(spot.spotter) - 1; i >= 0 && spot.spotter[i] == ' '; i--) spot.spotter[i] = '\0';

        char freq_buf[12];
        snprintf(freq_buf, sizeof(freq_buf), "%.9s", line + 16);
        spot.freq = strtof(freq_buf, nullptr);

        snprintf(spot.dx_call, sizeof(spot.dx_call), "%.*s", (int)sizeof(spot.dx_call) - 1, line + 26);
        for (int i = strlen(spot.dx_call) - 1; i >= 0 && spot.dx_call[i] == ' '; i--) spot.dx_call[i] = '\0';

        snprintf(spot.comment, sizeof(spot.comment), "%.29s", line + 39);
        utf8_trim_partial(spot.comment);
        for (int i = strlen(spot.comment) - 1; i >= 0 && spot.comment[i] == ' '; i--) spot.comment[i] = '\0';

        deduce_mode(spot.freq, spot.comment, spot.mode, sizeof(spot.mode));
        spot.utc_min = (int16_t)spot_time::utc_now_min();  // a live spot is from now

        spot.dist_km = -1;
        float lat, lon;
        bool approx = false;
        if (dxloc::parse(line, cluster, lat, lon, approx)) {
            const auto& c = config::get();
            const auto location = location_source::resolve(c);
            if (location.valid) {
                spot.dist_km = (int16_t)lroundf(geo::distance_km(location.lat, location.lon, lat, lon));
                spot.dist_approx = approx;
                if (located_since_login < UINT16_MAX) located_since_login++;
            }
        }
        if (spots_since_login < UINT16_MAX) spots_since_login++;

        for (int i = 49; i > 0; i--) {
            spots[i] = spots[i - 1];
        }
        spots[0] = spot;

        if (spot_count < 50) spot_count++;
        
        buffer_dirty = true; 
        hw::led_rgb::trigger_traffic_pulse();  // data ingress (docs/LEDColours.md)
    }

    void DxManager::deduce_mode(float freq, const char* comment, char* out_mode, size_t max_len) {
        if (strcasestr(comment, "FT8"))   { strncpy(out_mode, "FT8", max_len); return; }
        if (strcasestr(comment, "FT4"))   { strncpy(out_mode, "FT4", max_len); return; }
        if (strcasestr(comment, "CW"))    { strncpy(out_mode, "CW", max_len); return; }
        if (strcasestr(comment, "RTTY"))  { strncpy(out_mode, "RTTY", max_len); return; }
        if (strcasestr(comment, "SSB") || strcasestr(comment, "LSB") || strcasestr(comment, "USB")) { 
            strncpy(out_mode, "SSB", max_len); return; 
        }

        if (freq > 0.0f) {
            float mhz = (freq > 1000.0f) ? (freq / 1000.0f) : freq;
            if (abs(mhz - 14.074f) < 0.003f || abs(mhz - 7.074f) < 0.003f || abs(mhz - 21.074f) < 0.003f || abs(mhz - 3.573f) < 0.003f) {
                strncpy(out_mode, "FT8", max_len); return;
            }
            if (abs(mhz - 14.047f) < 0.003f || abs(mhz - 7.047f) < 0.003f) {
                strncpy(out_mode, "FT4", max_len); return;
            }
            if (mhz >= 14.000f && mhz < 14.070f) { strncpy(out_mode, "CW", max_len); return; }
            if (mhz >= 14.150f && mhz <= 14.350f) { strncpy(out_mode, "SSB", max_len); return; }
            if (mhz >= 7.000f && mhz < 7.040f) { strncpy(out_mode, "CW", max_len); return; }
            if (mhz >= 7.100f && mhz <= 7.300f) { strncpy(out_mode, "SSB", max_len); return; }
            if (mhz >= 21.000f && mhz < 21.070f) { strncpy(out_mode, "CW", max_len); return; }
            if (mhz >= 21.150f && mhz <= 21.450f) { strncpy(out_mode, "SSB", max_len); return; }
            if (mhz >= 28.000f && mhz < 28.070f) { strncpy(out_mode, "CW", max_len); return; }
            if (mhz >= 28.300f && mhz <= 29.300f) { strncpy(out_mode, "SSB", max_len); return; }
        }
        strncpy(out_mode, "OTHER", max_len);
    }

}  // namespace services
#endif  // QRP_HAS(DX)
