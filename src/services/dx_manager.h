#pragma once
#include <stdint.h>
#include <stddef.h>
#include "../core/edition_gen.h"
#if QRP_HAS(DX)

namespace services {

    enum DxStatus {
        DX_STATUS_DISCONNECTED,
        DX_STATUS_DIALING,       // DNS + connect running in the background task
        DX_STATUS_CONNECTING,
        DX_STATUS_AUTHORIZING,
        DX_STATUS_CONNECTED
    };

    struct DxSpot {
        char dx_call[12];
        float freq;
        char mode[8];
        char spotter[12];
        char comment[32];
        int16_t dist_km;  // to the DX station, -1 = unknown (dx_location.h)
        bool dist_approx;  // from a CQ zone, not a grid
        int16_t utc_min;  // the spot's time, minutes since midnight UTC; -1 = unknown (clock not set)
    };

    class DxManager {
    public:
        static void start();
        static void stop();
        static void update(); 

        static DxStatus get_status() { return status; }
        static const DxSpot* get_spots() { return spots; } 
        static size_t get_spot_count() { return spot_count; }
        static void clear_spots();
        // No spot since login carried a location (after 10): the server can't give distances.
        static bool no_locations();
        static void reap();  // closes a connection a stop() during the dial's hand-over left open; main loop

        // Added high-speed cache dirty validation flags
        static bool is_dirty() { return buffer_dirty; }
        static void clear_dirty() { buffer_dirty = false; }

    private:
        static DxStatus status;
        static DxSpot* spots; 
        static size_t spot_count;
        static bool buffer_dirty; // Cache invalidation tracker
        
        static char line_buffer[160];
        static size_t line_idx;
        static uint32_t state_timer;
        static bool using_secondary;

        static void dial_task(void* param);
        static void handle_line(const char* line);
        static void parse_dx_line(const char* line);
        static void add_replayed(const char* line);
        static void deduce_mode(float freq, const char* comment, char* out_mode, size_t max_len);
    };

}  // namespace services
#else  // an edition without it: callers compile, nothing runs
namespace services {
    enum DxStatus { DX_STATUS_DISCONNECTED,
                    DX_STATUS_DIALING,
                    DX_STATUS_CONNECTING,
                    DX_STATUS_AUTHORIZING,
                    DX_STATUS_CONNECTED };
    struct DxSpot {
        char dx_call[12];
        float freq;
        char mode[8];
        char spotter[12];
        char comment[32];
        int16_t dist_km;
        bool dist_approx;
        int16_t utc_min;
    };
    struct DxManager {
        static void start() {}
        static void stop() {}
        static void update() {}
        static DxStatus get_status() { return DX_STATUS_DISCONNECTED; }
        static const DxSpot* get_spots() { return nullptr; }
        static size_t get_spot_count() { return 0; }
        static void clear_spots() {}
        static bool no_locations() { return false; }
        static void reap() {}
        static bool is_dirty() { return false; }
        static void clear_dirty() {}
    };
}  // namespace services
#endif  // QRP_HAS(DX)
