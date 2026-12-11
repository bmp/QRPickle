#pragma once
// PSKReporter "who hears me" (v0.3.5): who decoded the station's own signal in the last 15/30/60 minutes
// (Settings psk_window). Fetched only while the PSK screen shows (or cycling shows it), at most every
// 5 minutes as PSKReporter asks, and not for 30 minutes after it refuses (HTTP 429: it limits per IP).
// Only the callsign is sent. Runs in its own task (sources.h PSK); the screen polls is_dirty().
#include <stddef.h>
#include <stdint.h>
#include "../core/edition_gen.h"

namespace services {

    struct PskRow {
        char call[12];
        char band[5];
        char mode[8];
        int8_t snr;
        bool has_snr;
        int16_t dist_km;  // -1 = no locator
        int16_t lat10, lon10;  // the locator's centre in tenths of a degree (the world map); dist_km -1: none
        uint32_t t;  // when heard (UTC seconds)
    };

#if QRP_HAS(PSK)
    class PskManager {
    public:
        static constexpr size_t MAX_ROWS = 20;  // the newest (the screen shows 20)
        // Starts a fetch when one is due (enabled, a callsign, 5 min since the last, no refusal pending).
        // false when another download holds the network (call again).
        static bool fetch_if_due();
        // A copy of the list (newest first) under the lock; the task replaces it.
        static size_t copy_rows(PskRow* out, size_t max);
        static uint16_t report_count() { return reports; }  // in the window, all of them (up to MAX_LINES)
        static bool count_capped() { return capped; }  // more lines than were read: show "N+"
        static bool has_result() { return result; }  // a reply since the list was (re)made
        static uint16_t country_count() { return countries; }
        static bool is_fetching() { return fetching; }
        static bool is_dirty() { return dirty; }
        static void clear_dirty() { dirty = false; }
        static bool refused() { return refused_until_ms != 0; }  // PSKReporter said "too many requests"
        static bool last_failed() { return failed; }
        static uint32_t next_fetch_s();  // seconds until a fetch may start (0 = now)
        // Frees the list when nothing uses it (list_release.h); main loop only. True if freed.
        static bool release_rows(bool shown, bool cycle_keeps);

    private:
        static PskRow* rows;
        static size_t row_count;
        static uint16_t reports, countries;
        static volatile bool capped, result;
        static volatile bool fetching;
        static volatile bool dirty;
        static volatile bool failed;
        static uint32_t last_fetch_ms;
        static volatile uint32_t refused_until_ms;
        static void fetch_task(void*);
        static void run_fetch();
    };
#endif  // QRP_HAS(PSK): an edition without it has no PskManager; guard every call

}  // namespace services
