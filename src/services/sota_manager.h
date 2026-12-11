#pragma once

#include <cstdint>
#include <cstddef>
#include "sota_cluster_parse.h"
#include "../core/edition_gen.h"
#if QRP_HAS(XOTA)

namespace services {

    struct SotaSpot {
        char time[12];
        char summit[16];
        float freq;            // MHz
        char mode[12];
        char activator[16];
        char comment[64];
        bool is_qrp;
    };

    // SOTA spots from the SOTA cluster (cluster.sota.org.uk:7300, telnet). The connection
    // runs only while the xOTA SOTA tab is open. The cluster sends only spots posted after login (no
    // replay; "sh/dx" returns nothing, tested 2026-11-24), so the tab says it's waiting until one comes.
    class SotaManager {
    public:
        static void start();
        static void stop();
        // True once the background task has fully exited (stop() only requests the exit).
        static bool is_stopped();
        // Frees the list when nothing uses it (list_release.h); main loop only. True if freed.
        static bool release_spots(bool shown, bool cycle_keeps);

        // Kept for the xOTA screen: starts the cluster connection if it isn't running.
        static void fetch_async() { start(); }

        static const SotaSpot* get_spots() { return spots; }
        static size_t get_spot_count() { return spot_count; }
        static bool is_fetching() { return fetching; }
        static bool is_dirty() { return dirty; }
        static void clear_dirty() { dirty = false; }
        static uint32_t get_last_fetch_time() { return last_fetch_time; }
        // Logged in to the cluster now; and since when (UTC epoch seconds, 0 if the clock isn't set yet).
        static bool is_connected();
        static uint32_t connected_since();
        static void expire_timer() { last_fetch_time = 0; }

    private:
        static SotaSpot* spots;
        static size_t spot_count;
        static bool fetching;
        static bool dirty;
        static bool running;
        static uint32_t last_fetch_time;

        static void task_loop(void* param);
        static void store_spot(const sota_cluster::ParsedSpot& p);
    };

} // namespace services
#else  // an edition without it: callers compile, nothing runs
namespace services {
    struct SotaSpot {
        char time[12];
        char summit[16];
        float freq;
        char mode[12];
        char activator[16];
        char comment[64];
        bool is_qrp;
    };
    struct SotaManager {
        static void start() {}
        static void stop() {}
        static bool is_stopped() { return true; }
        static bool release_spots(bool, bool) { return false; }
        static void fetch_async() {}
        static const SotaSpot* get_spots() { return nullptr; }
        static size_t get_spot_count() { return 0; }
        static bool is_fetching() { return false; }
        static bool is_dirty() { return false; }
        static void clear_dirty() {}
        static uint32_t get_last_fetch_time() { return 0; }
        static bool is_connected() { return false; }
        static uint32_t connected_since() { return 0; }
        static void expire_timer() {}
    };
}  // namespace services
#endif  // QRP_HAS(XOTA)
