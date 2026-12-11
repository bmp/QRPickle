#pragma once
#include <stdint.h>
#include <stddef.h>

namespace services {

    struct HamAlertMessage {
        char time[8];
        char callsign[16];
        char freq[12];
        char mode[12];
        char type[12]; // POTA, SOTA, DXCC, etc.
        char info[36]; // Park/Summit references or descriptions
        int16_t dist_km;  // to the DX station from its CQ zone (always "~"), -1 = unknown
    };

    class HamAlertManager {
    public:
        static void start();
        static void stop();
        // True once the background task has fully exited (stop() only requests the exit).
        static bool is_stopped();
        static bool is_connected();
        static bool is_dirty();
        // The alerts (oldest first, at most 10), copied under a lock: the HamAlert task shifts the list while
        // pages read it (review 2026-12-03). Clears the dirty flag before copying, so an alert added meanwhile
        // marks the list again. clear = false: a reader that isn't the screen (the web console) leaves the flag.
        static size_t copy_messages(HamAlertMessage* out, size_t max, bool clear = true);
        // JSON spots read and rejected since boot (set/json; /api/status shows them, no content).
        static uint16_t json_spots();
        static uint16_t json_rejected();

    private:
        static HamAlertMessage* messages;
        static size_t message_count;
        static bool connected;
        static bool dirty;
        static bool running;

        static void task_loop(void* param);
        static void process_line(char* line);
    };

} // namespace services