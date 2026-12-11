#pragma once
// The web console's screenshot (v0.4, owner 2026-12-11: every edition): GET /api/screenshot sends what the CYD
// shows as a 16-bit BMP (web_shot_stream.h); the browser saves it as a PNG. Nothing is stored on the CYD and there
// is no frame buffer: the response's filler (web server task) asks for one band of rows at a time and the main loop
// redraws it, the display's flush copying its rows into one of two small buffers from LVGL's pool (no system heap).
// The main loop draws the next band while one is sent. One screenshot at a time; one whose browser stopped asking
// for 8 s ends and frees its buffers.
#include <stddef.h>
#include <stdint.h>
#include "web_shot_stream.h"
#include "../core/edition_gen.h"
#if QRP_HAS(WEB_SHOT)

namespace ui {
    namespace web_shot {

        // Web server task: starts a screenshot. 0 = one is running already (answer 503), else its number for fill().
        uint32_t begin();
        // Web server task, the response's filler: bytes from index on, at most max. Waits (up to 2 s) for the main
        // loop to draw the band; 0 when the screenshot ended (finished, given up, or the main loop held up longer).
        size_t fill(uint32_t shot, uint8_t* out, size_t max, size_t index);
        // Main loop, after lv_timer_handler: draws the bands asked for, ends a finished or abandoned screenshot.
        void update();
        // The display's flush (hw/display.cpp): x1..x2, y1..y2 in UI pixels, px RGB565 as LVGL renders it.
        void on_flush(int32_t x1, int32_t y1, int32_t x2, int32_t y2, const uint8_t* px);

    }  // namespace web_shot
}  // namespace ui
#else  // an edition without it: callers compile, nothing runs (no route: 404)
namespace ui {
    namespace web_shot {
        inline void update() {}
        inline void on_flush(int32_t, int32_t, int32_t, int32_t, const uint8_t*) {}
    }  // namespace web_shot
}  // namespace ui
#endif  // QRP_HAS(WEB_SHOT)
