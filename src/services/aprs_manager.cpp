#include "power_save.h"
#include "gps_trace.h"
#include "sources.h"
#include "../core/utf8_trim.h"
#include "link_watch.h"
#include "fresh_registry.h"
#include "aprs_parse.h"
#include "../core/mem_stats.h"
#include "net_connect.h"
#include "../core/crashlog.h"
#include "aprs_manager.h"
#include "aprs_watch.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "sun_calc.h"
#include "location_source.h"
#include "gps_last.h"
#include "../core/geo.h"
#include "../core/top_n.h"
#include "../config/config.h"
#include <atomic>
#include "../core/metadata.h" // Pulls dynamic version
#include "../hw/sensor.h"
#include "../hw/led_rgb.h" 
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <math.h>
#include <strings.h>
#include "../core/edition_gen.h"
#if QRP_HAS(APRS)

namespace services {

    AprsStation* AprsManager::stations = nullptr;
    size_t AprsManager::station_count = 0;
    AprsMessage* AprsManager::messages = nullptr;
    size_t AprsManager::message_count = 0;
    
    bool AprsManager::connected = false;
    bool AprsManager::dirty = false;
    bool AprsManager::msg_dirty = false;
    bool AprsManager::running = false;

    // Created once, then parked (socket closed, stack kept) instead of deleted when stopped, so a
    // stop/start doesn't move the stack around the heap (docs/MEMORY.md, v0.2.5 coordinator).
    static std::atomic<bool> task_alive{false};
    static std::atomic<bool> parked{false};
    static std::atomic<bool> relogin_wanted{false};
    static uint32_t last_rx = 0;  // millis() of the last byte received (link_watch.h)

    uint32_t AprsManager::tx_count = 0;
    uint32_t AprsManager::last_tx_time = 0;
    static uint32_t loop_last_beacon_millis = 0;
    static constexpr uint32_t BEACON_WAIT_RETRY_MS = 60000;  // a beacon waiting for a GPS fix looks again this often
    static std::atomic<bool> beacon_wait_flag{false};  // /api/status aprs_beacon_waiting
    static uint32_t beacon_wait_millis = 0;

    static constexpr size_t MSG_MAX = 10;  // messages kept (AprsManager::copy_messages)

    // Outgoing packets (messages and acks) from any task; drained by the APRS task (review 3.7).
    static QueueHandle_t tx_queue = nullptr;
    static const size_t TX_LEN = 160;

    void AprsManager::start() {
        if (running || !config::get().aprs_enabled || power_save::limits().stop_live) return;  // Max power save and GPS only: off

        if (!stations) stations = (AprsStation*)calloc(30, sizeof(AprsStation));
        if (!messages) messages = (AprsMessage*)calloc(MSG_MAX, sizeof(AprsMessage));
        if (!tx_queue) tx_queue = xQueueCreate(4, TX_LEN);
        
        if (!stations || !messages || !tx_queue) return;

        if (task_alive) {  // parked: wake it
            running = true;
            return;
        }
        running = true;
        task_alive = true;
        TaskHandle_t handle = nullptr;
        // 4.5 KB: ~2.3 KB used on core 2 (mem_stats, 2026-10-11); 4 KB left only 1.4 KB unused on
        // core 3 (v0.3.0 stress run).
        if (xTaskCreate(task_loop, "aprs_task", jobs::job_stack(jobs::APRS), NULL, 1, &handle) != pdPASS) {
            running = false;
            task_alive = false;
            Serial.println("[APRS] Task creation failed (heap).");
        }
        if (handle) mem_stats::watch_stack(mem_stats::STK_APRS, handle);
    }

    void AprsManager::stop() {
        running = false;
        connected = false;
    }

    bool AprsManager::is_stopped() { return !task_alive || parked; }

    void AprsManager::relogin() { relogin_wanted = true; }

    const AprsStation* AprsManager::get_stations() { return stations; }
    size_t AprsManager::get_station_count() { return station_count; }
    bool AprsManager::is_connected() { return connected; }
    bool AprsManager::beacon_waiting() { return beacon_wait_flag.load(); }
    bool AprsManager::is_dirty() { return dirty; }
    void AprsManager::clear_dirty() { dirty = false; }

    bool AprsManager::is_msg_dirty() { return msg_dirty; }

    void AprsManager::add_message(const char* from, const char* text, bool sent) {
        Lock lock;
        if (!messages) return;
        if (message_count == MSG_MAX) {  // full: the oldest goes
            memmove(messages, messages + 1, (MSG_MAX - 1) * sizeof(AprsMessage));
            message_count--;
        }
        AprsMessage& m = messages[message_count++];
        strlcpy(m.from, from, sizeof(m.from));
        snprintf(m.text, sizeof(m.text), "%s%s", sent ? "[TX] " : "", text);
        utf8_trim_partial(m.text);
        msg_dirty = true;
    }

    size_t AprsManager::copy_messages(AprsMessage* out, size_t max, bool clear) {
        Lock lock;
        if (clear) msg_dirty = false;
        const size_t n = message_count < max ? message_count : max;
        if (messages && n) memcpy(out, messages, n * sizeof(AprsMessage));
        return n;
    }

    void AprsManager::trigger_manual_beacon() {
        beacon_wait_millis = 0;  // a waiting beacon looks again now
        loop_last_beacon_millis = 0;  
    }

    void AprsManager::send_message(const char* target, const char* message, bool silent) {
        auto& cfg = config::get();
        if (!connected || !tx_queue) return;
        if (strlen(target) == 0 || strlen(message) == 0) return;

        char src_call[20];
        if (cfg.aprs_ssid == 0) snprintf(src_call, sizeof(src_call), "%s", cfg.callsign);
        else snprintf(src_call, sizeof(src_call), "%s-%d", cfg.callsign, cfg.aprs_ssid);
        for (int i = 0; src_call[i]; i++) src_call[i] = toupper(src_call[i]);

        char padded_target[10] = "         ";
        for (size_t i = 0; i < 9 && target[i] != '\0'; i++) {
            padded_target[i] = toupper(target[i]);
        }

        char packet[TX_LEN];
        snprintf(packet, sizeof(packet), "%s>APRS,TCPIP*::%s:%s\r\n", src_call, padded_target, message);
        if (xQueueSend(tx_queue, packet, 0) != pdTRUE) {
            Serial.println("[APRS-TX] Queue full; message dropped.");
            return;
        }
        Serial.printf("[APRS-TX] Queued for network stream: %s", packet);

        if (!silent) add_message(target, message, true);
    }

    static SemaphoreHandle_t stations_mutex() {
        static SemaphoreHandle_t m = xSemaphoreCreateMutex();
        return m;
    }
    AprsManager::Lock::Lock() { xSemaphoreTake(stations_mutex(), portMAX_DELAY); }
    AprsManager::Lock::~Lock() { xSemaphoreGive(stations_mutex()); }

    // The newest watched station heard (status line of the APRS page); written under the lock.
    static char watched_call[16] = "";
    static uint32_t watched_millis = 0;
    static float watched_dist = 0;
    static int watched_brg = 0;

    // The nearest weather stations' latest reports (Weather NEARBY); written under the lock.
    static constexpr size_t WX_MAX = 6;
    static AprsWeatherReport wx_reports[WX_MAX];
    static size_t wx_count = 0;

    static void keep_weather(const char* call, float dist, const aprs::Weather& w) {
        AprsManager::Lock lock;
        size_t slot = WX_MAX;
        for (size_t i = 0; i < wx_count; i++) {
            if (strcmp(wx_reports[i].callsign, call) == 0) slot = i;  // the same station again
        }
        if (slot == WX_MAX && wx_count < WX_MAX) slot = wx_count++;
        if (slot == WX_MAX) {  // full: replace the farthest if this one is nearer
            size_t far = 0;
            for (size_t i = 1; i < wx_count; i++) {
                if (wx_reports[i].distance_km > wx_reports[far].distance_km) far = i;
            }
            if (dist >= wx_reports[far].distance_km) return;
            slot = far;
        }
        strlcpy(wx_reports[slot].callsign, call, sizeof(wx_reports[slot].callsign));
        wx_reports[slot].distance_km = dist;
        wx_reports[slot].heard_millis = millis();
        wx_reports[slot].wx = w;
    }

    size_t AprsManager::weather_reports(AprsWeatherReport* out, size_t max) {
        Lock lock;
        size_t n = 0;  // the nearest max of all kept reports, nearest first
        for (size_t i = 0; i < wx_count; i++) {
            n = top_n::insert(out, n, max, wx_reports[i], [](const AprsWeatherReport& a, const AprsWeatherReport& b) {
                return a.distance_km < b.distance_km;
            });
        }
        return n;
    }

    bool AprsManager::last_watched(char* call, size_t len, uint32_t& heard_millis, float& dist_km, int& bearing_deg) {
        Lock lock;
        if (!watched_call[0]) return false;
        strlcpy(call, watched_call, len);
        heard_millis = watched_millis;
        dist_km = watched_dist;
        bearing_deg = watched_brg;
        return true;
    }

    // The station's position: lat/lon from Settings, or the centre of the grid square when only the grid
    // was entered (sun_calc.h), as for satellites and band conditions. Used for distances, the APRS-IS
    // range filter and the beacon (before v0.3.3 APRS used the raw lat/lon, i.e. the factory default
    // position when only a grid had been entered).
    // Distances and the APRS-IS range filter follow the lookup position (with the GPS's last or saved fix); the beacon
    // has its own rule (location_source::beacon_position).
    static void station_position(float& lat, float& lon) {
        const auto& c = config::get();
        const auto location = location_source::resolve(c);
        lat = location.lat;
        lon = location.lon;
    }

    void AprsManager::convert_decimal_to_aprs(float lat, float lon, char* out_str, char& table, char& symbol) {
        auto& cfg = config::get();
        table = (strlen(cfg.aprs_icon) >= 2) ? cfg.aprs_icon[0] : '/';
        symbol = (strlen(cfg.aprs_icon) >= 2) ? cfg.aprs_icon[1] : '[';

        char lat_dir = (lat >= 0) ? 'N' : 'S';
        char lon_dir = (lon >= 0) ? 'E' : 'W';
        lat = fabs(lat); lon = fabs(lon);

        // Whole hundredths of a minute, so 59.996' carries into the degrees instead of printing an
        // invalid "60.00". Config validation keeps lat/lon within +/-90 / +/-180.
        long lat_h = lroundf(fminf(lat, 90.0f) * 6000.0f);
        long lon_h = lroundf(fminf(lon, 180.0f) * 6000.0f);
        int n = snprintf(out_str, 24, "%02ld%02ld.%02ld%c%c%03ld%02ld.%02ld%c%c",
                         lat_h / 6000, (lat_h % 6000) / 100, lat_h % 100, lat_dir, table,
                         lon_h / 6000, (lon_h % 6000) / 100, lon_h % 100, lon_dir, symbol);
        if (n < 0 || n >= 24) out_str[0] = '\0';  // cannot happen for valid coordinates
    }

    void AprsManager::get_current_payload(char* buf, size_t max_len) {
        auto& cfg = config::get();
        // Without a sensor the comment alone (it sent "T:0.0C H:0% P:0hPa" before v0.3.3).
        if (!sensor_is_online()) {
            snprintf(buf, max_len, "%s", cfg.aprs_comment);
            return;
        }
        snprintf(buf, max_len, "%s | T:%.1fC H:%.0f%% P:%.0fhPa", cfg.aprs_comment, sensor_get_temp(), sensor_get_humidity(),
                 sensor_get_pressure());
    }

    void AprsManager::update_or_add_station(const char* call, float lat, float lon, const char* table_char, const char* symbol_char, const char* cmt) {
        float my_lat, my_lon;
        station_position(my_lat, my_lon);
        const float dist = geo::distance_km(my_lat, my_lon, lat, lon);
        const int brg = geo::bearing_deg(my_lat, my_lon, lat, lon);

        Lock lock;
        int target_idx = -1;
        for (size_t i = 0; i < station_count; i++) {
            if (strcmp(stations[i].callsign, call) == 0) {
                target_idx = i;
                break;
            }
        }

        if (target_idx == -1) {
            if (station_count < 30) {
                target_idx = station_count++;
            } else {
                uint32_t oldest = 0xFFFFFFFF;
                for (size_t i = 0; i < 30; i++) {
                    if (stations[i].last_seen_millis < oldest) {
                        oldest = stations[i].last_seen_millis;
                        target_idx = i;
                    }
                }
            }
        }

        if (target_idx != -1) {
            if (strcmp(stations[target_idx].callsign, call) != 0) stations[target_idx].watch_blink_millis = 0;
            strncpy(stations[target_idx].callsign, call, sizeof(stations[0].callsign)-1);
            stations[target_idx].lat = lat;
            stations[target_idx].lon = lon;
            stations[target_idx].distance_km = dist;
            stations[target_idx].bearing_deg = brg;
            stations[target_idx].last_seen_millis = millis();
            
            if (symbol_char[0] == '[' && table_char[0] == '/')     strncpy(stations[target_idx].type, "Runner", 15);
            else if (symbol_char[0] == '-' && table_char[0] == '/') strncpy(stations[target_idx].type, "Fixed Base", 15);
            else if (symbol_char[0] == '&' && table_char[0] == 'I') strncpy(stations[target_idx].type, "Gateway", 15);
            else if (symbol_char[0] == 'Y' && table_char[0] == '\\') strncpy(stations[target_idx].type, "Radios/APRS", 15);
            else if (symbol_char[0] == ';' && table_char[0] == '/')  strncpy(stations[target_idx].type, "Portable", 15);
            else if (symbol_char[0] == 'F' && table_char[0] == '\\') strncpy(stations[target_idx].type, "Field Day", 15);
            else if (symbol_char[0] == ';' && table_char[0] == '\\') strncpy(stations[target_idx].type, "Park/Picnic", 15);
            else strncpy(stations[target_idx].type, "Station", 15);

            if (cmt) {
                strncpy(stations[target_idx].comment, cmt, sizeof(stations[0].comment)-1);
                stations[target_idx].comment[sizeof(stations[0].comment)-1] = '\0';
                char* end = strchr(stations[target_idx].comment, '\r'); if(end) *end = '\0';
                end = strchr(stations[target_idx].comment, '\n'); if(end) *end = '\0';
                utf8_trim_partial(stations[target_idx].comment);
            }
            dirty = true;
            hw::led_rgb::trigger_traffic_pulse();  // data ingress (docs/LEDColours.md)

            // Watch list: remember the newest one heard; green triple blink at most every 10 min per station
            // (a car beaconing every minute would blink every minute otherwise).
            if (aprs_watch::matches(config::get().aprs_watch, call)) {
                AprsStation& s = stations[target_idx];
                strlcpy(watched_call, call, sizeof(watched_call));
                watched_millis = s.last_seen_millis;
                watched_dist = dist;
                watched_brg = brg;
                if (!s.watch_blink_millis || s.last_seen_millis - s.watch_blink_millis >= 10UL * 60 * 1000) {
                    s.watch_blink_millis = s.last_seen_millis | 1;
                    hw::led_rgb::trigger_watch_blink();
                }
            }
        }
    }

    void AprsManager::parse_uncompressed_position(const char* call, const char* info) {
        float lat, lon;
        char table, symbol;
        if (!aprs::parse_uncompressed_latlon(info, lat, lon, table, symbol)) return;  // compressed/garbage
        char table_char[2] = {table, '\0'};
        char symbol_char[2] = {symbol, '\0'};
        update_or_add_station(call, lat, lon, table_char, symbol_char, info + 20);
        // A weather station: its report follows the "_" symbol (Weather NEARBY tab).
        aprs::Weather w;
        if (symbol == '_' && aprs::parse_weather(info + 20, w)) {
            float my_lat, my_lon;
            station_position(my_lat, my_lon);
            keep_weather(call, geo::distance_km(my_lat, my_lon, lat, lon), w);
        }
    }

    void AprsManager::parse_incoming_message(const char* call, const char* info) {
        auto& cfg = config::get();
        if (strlen(info) < 11 || info[0] != ':') return;

        char rx_target[10];
        memcpy(rx_target, info + 1, 9);
        rx_target[9] = '\0';
        for (int i = 8; i >= 0; i--) {
            if (rx_target[i] == ' ') rx_target[i] = '\0';
            else break;
        }

        if (!aprs::addressed_to(rx_target, cfg.callsign)) return;

        if (info[10] == ':') {
            char msg_body[64];
            strncpy(msg_body, info + 11, 63);
            msg_body[63] = '\0';

            char* ack_start = strrchr(msg_body, '{');
            if (ack_start) {
                *ack_start = '\0'; 
                char ack_id[10];
                strncpy(ack_id, ack_start + 1, 9);
                ack_id[9] = '\0';

                char ack_payload[16];
                snprintf(ack_payload, sizeof(ack_payload), "ack%s", ack_id);
                send_message(call, ack_payload, true);
            }

            if (strncasecmp(msg_body, "ack", 3) == 0) return;

            add_message(call, msg_body, false);

            hw::led_rgb::trigger_priority_strobe();
        }
    }

    void AprsManager::process_line(char* line) {
        fresh::ok(fresh::APRS);
        char* colon = strchr(line, ':');
        if (!colon) return;
        
        *colon = '\0';  
        char* header = line;
        char* info = colon + 1;
        
        char* call_end = strchr(header, '>');
        if (!call_end) return;
        *call_end = '\0';
        char* callsign = header;

        if (info[0] == ':') {
            parse_incoming_message(callsign, info);
        } else if (info[0] == '!' || info[0] == '=' || info[0] == '@' || info[0] == '/') {
            const char* coord_start = info;
            if (info[0] == '@' || info[0] == '/') {
                if (strlen(info) > 8) coord_start = info + 7;  
            }
            parse_uncompressed_position(callsign, coord_start);
        }
    }

    void AprsManager::task_loop(void* param) {
        WiFiClient client;
        char buffer[256];
        size_t buf_idx = 0;
        // The login with the watch list's buddy filter runs to about 330 characters: allocated once when the
        // task starts (not on this task's stack; not static: docs/MEMORY.md rules 1, 3).
        constexpr size_t LOGIN_MAX = 160 + aprs_watch::BUDDY_FILTER_MAX;
        struct LoginBuffers {
            char login[LOGIN_MAX];
            char buddies[aprs_watch::BUDDY_FILTER_MAX];  // watched stations beyond the 50 km range
        };
        LoginBuffers* lb = (LoginBuffers*)malloc(sizeof(LoginBuffers));
        while (!lb) {  // only possible at boot with the heap exhausted: try again later
            vTaskDelay(pdMS_TO_TICKS(10000));
            lb = (LoginBuffers*)malloc(sizeof(LoginBuffers));
        }
        char* login = lb->login;
        char* buddies = lb->buddies;

        for (;;) {
            while (running) {
                auto& cfg = config::get();
                if (!WiFi.isConnected() || strlen(cfg.aprs_passcode) == 0) {
                    vTaskDelay(pdMS_TO_TICKS(4000));
                    continue;
                }

                if (relogin_wanted.exchange(false) && client.connected()) {
                    Serial.println("[APRS] Settings changed: logging in again");
                    client.stop();
                }
                if (!client.connected()) {
                    connected = false;
                    crashlog::mark(crashlog::SLOT_APRS, 2);
                    const bool conn = connect_host(client, "rotate.aprs.net", 14580, 3000, crashlog::SLOT_APRS);
                    if (!conn) fresh::fail(fresh::APRS);
                    if (conn) {
                        char src_call[20];
                        if (cfg.aprs_ssid == 0) snprintf(src_call, sizeof(src_call), "%s", cfg.callsign);
                        else snprintf(src_call, sizeof(src_call), "%s-%d", cfg.callsign, cfg.aprs_ssid);

                        float my_lat, my_lon;
                        station_position(my_lat, my_lon);
                        aprs_watch::buddy_filter(cfg.aprs_watch, buddies, aprs_watch::BUDDY_FILTER_MAX);
                        snprintf(login, LOGIN_MAX, "user %s pass %s vers %s %s filter r/%.2f/%.2f/50 p/%s%s\r\n",
                                 src_call, cfg.aprs_passcode, meta::FW_NAME, meta::FW_VERSION, my_lat, my_lon, cfg.callsign,
                                 buddies);

                        crashlog::mark(crashlog::SLOT_APRS, 3);
                        client.print(login);
                        connected = true;
                        last_rx = millis();
                        // No beacon on every reconnect (reconnects can be frequent): the first
                        // connect beacons (timer still 0), then every 30 min as usual.
                    } else {
                        vTaskDelay(pdMS_TO_TICKS(5000));
                        continue;
                    }
                }

                // Rover: every 5 min while the GPS says moving and gives the position sent, else 30 min (power_policy.h)
                const bool moving = gps_trace::motion() == gps_motion::State::Moving &&
                                    location_source::resolve_strict(cfg).kind == location_source::Kind::GpsLive;
                const uint32_t beacon_ms = power::beacon_interval_s(power_save::level(), moving) * 1000UL;
                float my_lat = 0, my_lon = 0;
                bool send = millis() - loop_last_beacon_millis > beacon_ms || loop_last_beacon_millis == 0;
                // GPS without a fix: no beacon (never the configured home position); looked at again each minute.
                if (send && beacon_wait_flag && millis() - beacon_wait_millis < BEACON_WAIT_RETRY_MS) send = false;
                if (send &&
                    !location_source::beacon_position(cfg, hw::gps::status(), gps_last::this_start(), my_lat, my_lon)) {
                    if (!beacon_wait_flag)
                        Serial.println(cfg.position_source == config::POSITION_GPS
                                           ? "[APRS] beacon waits for a GPS fix"
                                           : "[APRS] no beacon: the configured grid square isn't valid");
                    beacon_wait_flag = true;
                    beacon_wait_millis = millis();
                    send = false;
                }
                if (send) {
                    beacon_wait_flag = false;
                    char coord_str[24];
                    char table_c;
                    char symbol_c;
                    convert_decimal_to_aprs(my_lat, my_lon, coord_str, table_c, symbol_c);

                    char dynamic_cmt[70];
                    get_current_payload(dynamic_cmt, sizeof(dynamic_cmt));

                    char src_call[20];
                    if (cfg.aprs_ssid == 0) snprintf(src_call, sizeof(src_call), "%s", cfg.callsign);
                    else snprintf(src_call, sizeof(src_call), "%s-%d", cfg.callsign, cfg.aprs_ssid);

                    char beacon[160];
                    snprintf(beacon, sizeof(beacon), "%s>APRS,TCPIP*:=%s%s\r\n",
                             src_call, coord_str, dynamic_cmt);

                    crashlog::mark(crashlog::SLOT_APRS, 4);
                    client.print(beacon);
                    tx_count++;
                    last_tx_time = millis();
                    loop_last_beacon_millis = millis();
                    if (loop_last_beacon_millis == 0) loop_last_beacon_millis = 1;
                }

                char out[TX_LEN];
                while (connected && xQueueReceive(tx_queue, out, 0) == pdTRUE) {
                    client.print(out);
                    client.flush();
                    Serial.printf("[APRS-TX] Sent: %s", out);
                }

                while (client.available() && running) {
                    char c = client.read();
                    last_rx = millis();  // "#" keepalives count: the link is alive
                    if (c == '\n') {
                        buffer[buf_idx] = '\0';
                        if (buf_idx > 0 && buffer[buf_idx - 1] == '\r') buffer[buf_idx - 1] = '\0';
                        if (buffer[0] != '#') {
                            crashlog::mark(crashlog::SLOT_APRS, 7);
                            process_line(buffer);
                        }
                        buf_idx = 0;
                    } else if (buf_idx < sizeof(buffer) - 1) {
                        buffer[buf_idx++] = c;
                    }
                }
                if (connected && link_silent(last_rx, millis(), LINK_SILENT_APRS_MS)) {
                    Serial.printf("[APRS] Link silent %u min; reconnecting\n", (unsigned)(LINK_SILENT_APRS_MS / 60000));
                    client.stop();  // the connect branch above runs on the next pass
                    connected = false;
                }
                crashlog::mark(crashlog::SLOT_APRS, 8);
                vTaskDelay(pdMS_TO_TICKS(30));
            }
            client.stop();
            connected = false;
            parked = true;  // socket closed by stop(); start() wakes the task
            while (!running) vTaskDelay(pdMS_TO_TICKS(200));
            parked = false;
            buf_idx = 0;
        }
    }
}  // namespace services
#endif  // QRP_HAS(APRS)
