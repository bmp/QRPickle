#pragma once
// The web console's screen pages (v0.4 phase 2): GET /api/screen?id=<page> answers a JSON snapshot of what the CYD's
// own screen shows. The web task never reads a manager's list: it asks, and the main loop (where the screens read the
// same data) builds the page into one heap block. The route serves the block through a shared_ptr, so two browsers
// share it and the last reference frees it (a browser that closes mid-answer included). Not asked for 60 s: freed.
// While Spots or PSK is asked and the CYD shows another screen, their sources keep running (screen_cycle.cpp; owner
// 2026-12-11). JSON shapes: the page builders' comments in web_data.cpp.
#include <memory>
#include <stddef.h>
#include <stdint.h>
#include "web_data_json.h"

namespace web_data {

    struct Snap {
        uint32_t built_ms;
        size_t len;
        char text[1];  // len bytes (and a NUL)
    };

    // Whether this edition has the page: its WEB_* option and the feature it shows (docs/features.toml); others
    // answer 404.
    bool built(Page p);
    // Web task: the browser wants this page; the main loop builds it within a pass (a page not built: ignored).
    void ask(Page p);
    // Web task: the newest snapshot if built within max_age_ms, else null (answer 202 and let the console ask again).
    std::shared_ptr<const Snap> get(Page p, uint32_t max_age_ms);
    // Main loop: asked within the last 75 s (the console asks every 30 s while the page is shown).
    bool wants(Page p);
    // Main loop: builds the asked pages (each at most every 2 s, only with memory to spare), frees unasked ones.
    void update();

}  // namespace web_data
