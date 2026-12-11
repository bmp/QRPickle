#pragma once
// Screenshots to the SD card (v0.3.6, mockup approved 2026-12-03): the screen is redrawn once and each strip is
// written to /qrpickle/screenshots/qrpickle-<local time>-<version>.bmp as it goes out to the panel (16-bit RGB565 BMP, top-down), so no frame
// buffer is needed. Started from a long press on the status-bar title or the web console; runs on the main loop
// outside LVGL's own refresh (update()).
#include <stddef.h>
#include <stdint.h>
#include "screenshot_bmp.h"  // the BMP header and the numbering (host-tested)
#include "../core/edition_gen.h"
#if QRP_HAS(SD)

namespace ui {
    namespace screenshot {

        void request();  // any task: take one at the next update()
        void update();  // main loop, after lv_timer_handler
        // The display's flush (hw/display.cpp): x1..x2, y1..y2 in UI pixels, px RGB565 as LVGL renders it.
        void on_flush(int32_t x1, int32_t y1, int32_t x2, int32_t y2, const uint8_t* px);
        // The last result: its file name ("" none yet) and whether it worked (any task).
        void last(char* name, size_t n, bool* ok);

    }  // namespace screenshot
}  // namespace ui
#else  // an edition without it: callers compile, nothing runs
namespace ui {
    namespace screenshot {
        inline void request() {}
        inline void update() {}
        inline void on_flush(int32_t, int32_t, int32_t, int32_t, const uint8_t*) {}
        inline void last(char* name, size_t n, bool* ok) {
            if (n) name[0] = '\0';
            if (ok) *ok = false;
        }
    }  // namespace screenshot
}  // namespace ui
#endif  // QRP_HAS(SD)
