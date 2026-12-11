#pragma once
// How many web requests the CYD serves at once (2026-12-11). Each costs 10-25 KB of heap until it is sent (the
// response's buffer, lwIP's copy, a LittleFS file): six at once, as a browser opening the console sends them, took
// the free heap from 80 KB to 1 KB and the WiFi driver's receive buffers failed. Over the cap a request gets a 503,
// which the console retries (busy_retry.js) and its files reload on (index.html). A slot frees when its request
// ends (the library closes every connection after its response); one held past STALE_MS frees itself so a lost
// callback can't lock the console out, and the late end of that request can't free the slot's next holder.
// Host-safe (test/test_web_data). Used from the web server's task only: no lock.
#include <stdint.h>
#include <string.h>

namespace web_slots {

    // Longer than any response (a screenshot ~2 s, an SD card file ~10 s) and close to the console's own retries (10 s
    // for a request, ~15 s of page reloads), so a lost callback doesn't outlast them by much.
    constexpr uint32_t STALE_MS = 15000;

    template <int N>
    struct Slots {
        static_assert(N > 0 && N < 128, "slot index and generation share an int");
        uint32_t since[N] = {};
        uint16_t gen[N] = {};
        bool used[N] = {};

        // A token for a free (or stale) slot, or -1 when all are busy.
        int take(uint32_t now) {
            for (int i = 0; i < N; i++) {
                if (used[i] && now - since[i] < STALE_MS) continue;
                used[i] = true;
                since[i] = now;
                gen[i]++;
                return i | (gen[i] << 7);
            }
            return -1;
        }

        // Frees the token's slot if it is still that token's.
        void give(int token) {
            if (token < 0) return;
            const int i = token & 127;
            if (i >= N || gen[i] != (uint16_t)(token >> 7)) return;
            used[i] = false;
        }

        int busy(uint32_t now) const {
            int n = 0;
            for (int i = 0; i < N; i++) n += used[i] && now - since[i] < STALE_MS;
            return n;
        }
    };

    // Responses that send a file of 10 KB or more (~25 KB of heap each while sent): one at a time on top of the cap.
    // Three app.js at once still left 5 KB. The screenshot limits itself (ui/web_shot).
    inline bool large(const char* url) {
        if (!url) return false;
        static const char* const LARGE[] = {"/app.js", "/api/logos/get", "/api/sd/file"};
        for (const char* l : LARGE)
            if (strcmp(url, l) == 0) return true;
        return false;
    }

    // Requests the cap counts: the API and large files. Small static files (index.html, and v0.3.9's console's
    // style.css and scripts, which it loads five at once: a v0.4 image put on a v0.3 CYD) pass, so that console
    // still loads; the bundled v0.4 console asks for index.html, then app.js.
    inline bool counted(const char* url) {
        return url && (strncmp(url, "/api/", 5) == 0 || large(url));
    }

}  // namespace web_slots
