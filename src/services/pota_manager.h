#ifndef POTA_MANAGER_H
#define POTA_MANAGER_H

#include <cstdint>
#include <cstddef>

namespace services {

    struct PotaSpot {
        char time[12];
        char reference[16];
        float freq;
        char mode[12];
        char activator[16];
        char comment[64];
        bool is_qrp;
        int16_t dist_km;  // from the station to the park (POTA's latitude/longitude), -1 = unknown
        uint32_t id;  // POTA's spotId: grows with each spot, so the newest has the largest
    };

    class PotaManager {
    public:
        // false only when another download holds the network (nothing started; call again).
        static bool fetch_async();
        static const PotaSpot* get_spots() { return spots; }
        static size_t get_spot_count() { return spot_count; }
        static bool is_fetching() { return fetching; }
        static bool is_dirty() { return dirty; }
        static void clear_dirty() { dirty = false; }
        static uint32_t get_last_fetch_time() { return last_fetch_time; }
        static bool last_fetch_failed() { return failed; }  // the last try got no list (shown on xOTA)
        static void expire_timer() { last_fetch_time = 0; } // Forces refresh on button tap
        // Frees the list when nothing uses it (list_release.h); main loop only. True if freed.
        static bool release_spots(bool shown, bool cycle_keeps);

    private:
        static PotaSpot* spots;
        static size_t spot_count;
        static bool fetching;
        static bool dirty;
        static uint32_t last_fetch_time;
        static bool failed;

        static void deduce_mode(float freq, const char* comment, char* out_mode, size_t max_len);
        static void run_fetch();             // the HTTPS fetch; runs in its own task
        static void fetch_task(void* param);
    };

} // namespace services

#endif // POTA_MANAGER_H