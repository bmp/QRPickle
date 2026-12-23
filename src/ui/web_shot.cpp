#include "web_shot.h"
#include <Arduino.h>
#include <lvgl.h>
#include <string.h>
#if QRP_HAS(WEB_SHOT)

namespace ui {
    namespace web_shot {

        namespace {
            // Shared between the web server task (fill) and the main loop (update): read and written under mux. The
            // filler copies inside it, so the main loop never frees a buffer under a copy (it ends a screenshot by
            // clearing `active` in the mux first). A copy is at most one band (BAND_BYTES).
            portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
            uint32_t active = 0;  // the running screenshot's number; 0 none
            uint32_t counter = 0;
            bool starting = false;  // begin() asked: the main loop takes the buffers
            bool finished = false;  // the last band went out
            bool cut = false;  // the filler waited too long for a band: ended short
            uint32_t last_ms = 0;  // the filler's last call
            int ready[2] = {-1, -1};  // the band each buffer holds; -1 free
            uint8_t* buf[2] = {nullptr, nullptr};  // LVGL's pool (main loop), BAND_BYTES each

            // Main loop only.
            int next_draw = 0;
            uint32_t started_ms = 0;
            uint8_t* capture_buf = nullptr;  // set while one band is redrawn; on_flush copies into it
            int capture_band = -1;

            constexpr uint32_t GIVE_UP_MS = 8000;  // the browser stopped asking (closed, or the connection dropped)
            constexpr int DRAW_PER_PASS = 2;
            constexpr uint32_t WAIT_MS = 5000;  // the filler's longest wait for a band (web server task); a page
                // built mid-screenshot held the main loop 2-4 s (2026-12-11)

            void release() {
                for (uint8_t*& b : buf) {
                    if (b) lv_free(b);
                    b = nullptr;
                }
            }
        }  // namespace

        uint32_t begin() {
            uint32_t shot = 0;
            portENTER_CRITICAL(&mux);
            if (!active) {
                if (!++counter) counter = 1;
                shot = active = counter;
                starting = true;
                finished = false;
                cut = false;
                ready[0] = ready[1] = -1;
                last_ms = millis();
            }
            portEXIT_CRITICAL(&mux);
            return shot;
        }

        size_t fill(uint32_t shot, uint8_t* out, size_t max, size_t index) {
            const Piece p = piece(index, max);
            if (p.band == END_PART || !p.len) return 0;
            if (p.band == HEADER_PART) {
                portENTER_CRITICAL(&mux);
                const bool ok = active == shot && !cut;
                if (ok) last_ms = millis();
                portEXIT_CRITICAL(&mux);
                if (!ok) return 0;
                uint8_t header[screenshot::HEADER];
                screenshot::bmp_header(header, W, H);
                memcpy(out, header + p.offset, p.len);
                return p.len;
            }
            // Wait here for the main loop to draw the band (normally a few ms) rather than answer "again" at once:
            // past the first TCP window the library asks again only when sent data is acknowledged (its in-flight
            // credits; polls don't count), so an "again" with nothing in flight was never asked again and the
            // screenshot stalled (the Dashboard and Weather pages, 2026-12-11). A main loop held up longer (an SD
            // screenshot, a profile load) ends this one: "again" couldn't recover and would leave the browser waiting
            // for good (review 2026-12-11); the response stops short and the console says so.
            const uint32_t t0 = millis();
            for (;;) {
                size_t n = 0;
                bool wait = false;
                portENTER_CRITICAL(&mux);
                if (active == shot && !cut) {  // else ended: the response stops short, the browser reports it
                    last_ms = millis();
                    const int slot = p.band % 2;
                    if (ready[slot] == p.band) {
                        memcpy(out, buf[slot] + p.offset, p.len);
                        n = p.len;
                        if (ends_band(p)) {
                            ready[slot] = -1;  // the main loop may draw the band after the next one into it
                            if (p.band == BANDS - 1) finished = true;
                        }
                    } else {
                        wait = true;
                    }
                }
                portEXIT_CRITICAL(&mux);
                if (!wait) return n;
                if (millis() - t0 >= WAIT_MS) {
                    portENTER_CRITICAL(&mux);
                    if (active == shot) cut = true;  // later calls answer 0 at once; the main loop ends it
                    portEXIT_CRITICAL(&mux);
                    return 0;
                }
                vTaskDelay(pdMS_TO_TICKS(2));
            }
        }

        void on_flush(int32_t x1, int32_t y1, int32_t x2, int32_t y2, const uint8_t* px) {
            if (!capture_buf) return;
            const int32_t top = capture_band * ROWS, bottom = top + ROWS - 1;
            if (x1 < 0 || x2 >= W || x2 < x1) return;
            const int32_t w = x2 - x1 + 1;
            for (int32_t y = (y1 > top ? y1 : top); y <= (y2 < bottom ? y2 : bottom); y++)
                memcpy(capture_buf + ((size_t)(y - top) * W + (size_t)x1) * 2, px + (size_t)(y - y1) * w * 2,
                       (size_t)w * 2);
        }

        void update() {
            portENTER_CRITICAL(&mux);
            const uint32_t shot = active;
            const bool start = starting;
            starting = false;
            const bool done = finished;
            const bool was_cut = cut;
            const bool stale = shot && millis() - last_ms > GIVE_UP_MS;
            portEXIT_CRITICAL(&mux);
            if (!shot) return;

            if (start) {
                next_draw = 0;
                started_ms = millis();
                for (uint8_t*& b : buf) b = (uint8_t*)lv_malloc(BAND_BYTES);
            }
            const bool no_memory = !buf[0] || !buf[1];
            if (done || stale || no_memory || was_cut) {
                portENTER_CRITICAL(&mux);
                active = 0;  // from here the filler touches no buffer
                portEXIT_CRITICAL(&mux);
                release();
                Serial.printf("[Web] Screenshot %s (%lu ms)\n",
                              done        ? "sent"
                              : no_memory ? "refused: no room in LVGL's memory"
                              : was_cut   ? "cut short: the main loop was held up"
                                          : "given up: no reader",
                              (unsigned long)(millis() - started_ms));
                return;
            }

            for (int i = 0; i < DRAW_PER_PASS && next_draw < BANDS; i++) {
                const int slot = next_draw % 2;
                portENTER_CRITICAL(&mux);
                const bool free_slot = ready[slot] == -1;
                portEXIT_CRITICAL(&mux);
                if (!free_slot) break;
                lv_area_t area = {0, (int32_t)(next_draw * ROWS), W - 1, (int32_t)(next_draw * ROWS + ROWS - 1)};
                capture_buf = buf[slot];
                capture_band = next_draw;
                lv_obj_invalidate_area(lv_screen_active(), &area);
                lv_refr_now(nullptr);  // redraws these rows; on_flush() copies them
                capture_buf = nullptr;
                capture_band = -1;
                portENTER_CRITICAL(&mux);
                ready[slot] = next_draw;
                portEXIT_CRITICAL(&mux);
                next_draw++;
            }
        }

    }  // namespace web_shot
}  // namespace ui
#endif  // QRP_HAS(WEB_SHOT)
