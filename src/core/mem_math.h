#pragma once
#include <stdint.h>
#include <atomic>

// Heap figures (host-safe; test/test_parsers).
namespace mem {

    // Fragmentation: the share of free memory that is NOT in the largest block (0 = one block).
    // 0 when nothing is free; a largest block sampled above free (two calls apart) counts as 0.
    inline uint8_t frag_pct(uint32_t free_b, uint32_t largest) {
        if (!free_b || largest >= free_b) return 0;
        return (uint8_t)((uint64_t)(free_b - largest) * 100 / free_b);  // rounded down
    }

    // Lowers m to v when v is lower, from any task; true when it did (a new low).
    inline bool lower_to(std::atomic<uint32_t>& m, uint32_t v) {
        uint32_t cur = m.load();
        while (v < cur)
            if (m.compare_exchange_weak(cur, v)) return true;
        return false;
    }

    // Whether the web server may answer a request: below these limits building any response can fail,
    // and a failed `new` aborts the device (no exceptions; crash decoded 2026-11-06). The request is
    // closed instead; the browser asks again.
    constexpr uint32_t WEB_MIN_FREE = 12288, WEB_MIN_BLOCK = 6144;
    // While a download holds the network (NetLock), twice that: its TLS session takes memory after a request
    // was let in (v0.3.5 stress run, 30 min, web console busy: the heap fell to 2 KB, block 1.1 KB, during
    // POTA and the update check). The browser asks again a moment later.
    constexpr uint32_t WEB_MIN_FREE_DOWNLOAD = 2 * WEB_MIN_FREE, WEB_MIN_BLOCK_DOWNLOAD = 2 * WEB_MIN_BLOCK;
    // What a download's session takes at its peak: TLS (~40 KB) and the job's own buffers. Measured
    // 2026-12-04 (10-min stress runs, web console busy): weather 41, POTA 41, update check 43, solar 46 KB
    // from the job's start (docs/MEMORY.md). v0.3.7 (2026-12-05, the feed no longer failing on a refused address):
    // the satellite feed's handshake with raw.githubusercontent.com took 52-55 KB from NetLock, no web request in
    // between (traced per step), so the largest measured session counts.
    constexpr uint32_t SESSION_PEAK = 53248;

    // session_start_free: the free heap when the download took the network (0 = unknown). A request let in
    // just as a session starts meets it at its peak (v0.3.6 stress run: 0.6 KB free during the update
    // check), so what is left then must also leave the download room.
    inline bool web_can_serve(uint32_t free_b, uint32_t largest, bool download = false, uint32_t session_start_free = 0) {
        if (!download) return free_b >= WEB_MIN_FREE && largest >= WEB_MIN_BLOCK;
        if (session_start_free) {
            const uint32_t at_peak = session_start_free > SESSION_PEAK ? session_start_free - SESSION_PEAK : 0;
            if (at_peak < free_b) free_b = at_peak;
        }
        return free_b >= WEB_MIN_FREE_DOWNLOAD && largest >= WEB_MIN_BLOCK_DOWNLOAD;
    }

}  // namespace mem
