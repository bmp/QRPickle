#pragma once
#include <stdint.h>
#include <stddef.h>
#include "aprs_parse.h"
#include "../core/edition_gen.h"
#if QRP_HAS(APRS)

namespace services {

    struct AprsStation {
        char callsign[16];
        char type[16];
        float distance_km;
        int bearing_deg;
        char course_speed[24];
        char comment[64];
        uint32_t last_seen_millis;
        float lat;
        float lon;
        uint32_t watch_blink_millis;  // last LED blink for this watched station (once per 10 min), 0 = none
    };

    // An APRS weather station's latest report (Weather NEARBY tab).
    struct AprsWeatherReport {
        char callsign[16];
        float distance_km;
        uint32_t heard_millis;
        aprs::Weather wx;
    };

    struct AprsMessage {
        char from[16];
        char text[64];
    };

    class AprsManager {
    public:
        static void start();
        static void stop();
        // Log in again with the current settings (the login carries the filter; config::aprs_login_key).
        static void relogin();
        // True once the background task has fully exited (stop() only requests the exit).
        static bool is_stopped();

        // The station list is written by the APRS task and read on the main loop: hold a Lock while
        // reading it (v0.3.3; before, the screen could show half-updated rows and its sort could lose
        // entries).
        struct Lock {
            Lock();
            ~Lock();
            Lock(const Lock&) = delete;
            Lock& operator=(const Lock&) = delete;
        };
        static const AprsStation* get_stations();
        static size_t get_station_count();
        static bool is_connected();
        static bool beacon_waiting();  // Position from = GPS and no usable fix: the beacon waits (never the home position)
        static bool is_dirty();
        static void clear_dirty();

        // The messages (newest last, at most 10), copied under the lock: the APRS task, the device's compose
        // page and the web console add them (review 2026-12-03: unlocked, the count could pass 10). Clears
        // the dirty flag before copying, so a message added meanwhile marks the list again.
        // clear = false: a reader that isn't the screen (the web console) leaves the flag.
        static size_t copy_messages(AprsMessage* out, size_t max, bool clear = true);
        static bool is_msg_dirty();

        // Thread-safe injection into the TX socket queue
        static void send_message(const char* target_callsign, const char* message_body, bool silent = false);

        // Beacon Stats Endpoints
        static uint32_t get_tx_count() { return tx_count; }
        static uint32_t get_last_tx_time() { return last_tx_time; }
        static void get_current_payload(char* buf, size_t max_len);
        static void trigger_manual_beacon();

        // Sorting and Filtering Methods
        // The nearest APRS weather stations heard (at most `max`, nearest first); copies under the lock.
        static size_t weather_reports(AprsWeatherReport* out, size_t max);
        // The newest watched station heard (watch list, config aprs_watch): false if none since boot.
        static bool last_watched(char* call, size_t len, uint32_t& heard_millis, float& dist_km, int& bearing_deg);

    private:
        static AprsStation* stations;
        static size_t station_count;
        static AprsMessage* messages;
        static size_t message_count;
        
        static bool connected;
        static bool dirty;
        static bool msg_dirty;
        static bool running;
        
        static uint32_t tx_count;
        static uint32_t last_tx_time;

        static void task_loop(void* param);
        static void process_line(char* line);
        static void parse_uncompressed_position(const char* call, const char* info);
        static void parse_incoming_message(const char* call, const char* info);
        static void update_or_add_station(const char* call, float lat, float lon, const char* table_char, const char* symbol_char, const char* cmt);
        static void add_message(const char* from, const char* text, bool sent);

        static void convert_decimal_to_aprs(float lat, float lon, char* out_str, char& table, char& symbol);
    };

} // namespace services
#else  // an edition without it: callers compile, nothing runs
namespace services {
    struct AprsStation {
        char callsign[16];
        char type[16];
        float distance_km;
        int bearing_deg;
        char course_speed[24];
        char comment[64];
        uint32_t last_seen_millis;
        float lat;
        float lon;
        uint32_t watch_blink_millis;
    };
    struct AprsWeatherReport {
        char callsign[16];
        float distance_km;
        uint32_t heard_millis;
        aprs::Weather wx;
    };
    struct AprsMessage {
        char from[16];
        char text[64];
    };
    struct AprsManager {
        static void start() {}
        static void stop() {}
        static void relogin() {}
        static bool is_stopped() { return true; }
        struct Lock {
            Lock() {}
            Lock(const Lock&) = delete;
            Lock& operator=(const Lock&) = delete;
        };
        static const AprsStation* get_stations() { return nullptr; }
        static size_t get_station_count() { return 0; }
        static bool is_connected() { return false; }
        static bool beacon_waiting() { return false; }
        static bool is_dirty() { return false; }
        static void clear_dirty() {}
        static size_t copy_messages(AprsMessage*, size_t, bool = true) { return 0; }
        static bool is_msg_dirty() { return false; }
        static void send_message(const char*, const char*, bool = false) {}
        static uint32_t get_tx_count() { return 0; }
        static uint32_t get_last_tx_time() { return 0; }
        static void get_current_payload(char* buf, size_t max_len) {
            if (max_len) buf[0] = '\0';
        }
        static void trigger_manual_beacon() {}
        static size_t weather_reports(AprsWeatherReport*, size_t) { return 0; }
        static bool last_watched(char*, size_t, uint32_t&, float&, int&) { return false; }
    };
}  // namespace services
#endif  // QRP_HAS(APRS)
