#include "screenshot.h"
#include "../hw/sdcard.h"
#include "status_bar.h"
#include <Arduino.h>
#include <FS.h>
#include <lvgl.h>
#include <atomic>
#include <string.h>

namespace ui {
    namespace screenshot {

        namespace {
            std::atomic<bool> pending{false};
            portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;  // last_name / last_ok, read from the web server
            char last_name[16] = "";
            bool last_ok = false;

            // While a capture runs (main loop only): the open file; on_flush writes into it.
            fs::File* target = nullptr;
            bool write_failed = false;
            constexpr int W = 320, H = 240;

            struct Job {
                char name[16];
                bool ok;
                const char* why;  // the failed step, for the log
            };

            void capture(fs::FS& card, void* ctx) {
                Job& job = *static_cast<Job*>(ctx);
                job.ok = false;
                job.why = "folder";
                if (!card.exists(hw::sdcard::DIR) && !card.mkdir(hw::sdcard::DIR)) return;
                // The next number after the highest SCRnnnn.BMP in the folder.
                int next = 1;
                hw::sdcard::each_screenshot(
                    card,
                    [](int v, void* p) {
                        int& n = *static_cast<int*>(p);
                        if (v + 1 > n) n = v + 1;
                    },
                    &next);
                job.why = "numbers used up";
                if (next < 1 || next > 9999) return;
                snprintf(job.name, sizeof(job.name), "SCR%04d.BMP", next);
                char path[40];
                snprintf(path, sizeof(path), "%s/%s", hw::sdcard::DIR, job.name);
                job.why = "open";
                fs::File f = card.open(path, FILE_WRITE);
                if (!f) return;
                uint8_t header[HEADER];
                bmp_header(header, W, H);
                write_failed = f.write(header, HEADER) != HEADER;
                // Redraw the whole screen once; the display's flush hands every strip to on_flush.
                target = &f;
                lv_obj_invalidate(lv_screen_active());
                lv_obj_invalidate(lv_layer_top());
                lv_refr_now(nullptr);
                target = nullptr;
                f.flush();  // size() reads the directory entry: 0 until the buffered data is written
                const size_t size = f.size();
                f.close();
                job.ok = !write_failed && size == HEADER + (size_t)W * H * 2;
                job.why = write_failed ? "write" : "size";
                if (!job.ok) Serial.printf("[SD] Screenshot: %u bytes written\n", (unsigned)size);
                if (!job.ok) card.remove(path);  // a cut file would look like a screenshot
            }
        }  // namespace

        void request() { pending = true; }

        void on_flush(int32_t x1, int32_t y1, int32_t x2, int32_t y2, const uint8_t* px) {
            if (!target || write_failed) return;
            if (x1 < 0 || y1 < 0 || x2 >= W || y2 >= H || x2 < x1 || y2 < y1) return;
            const int32_t w = x2 - x1 + 1;
            for (int32_t y = y1; y <= y2; y++) {
                // Rows in screen order (top-down BMP); a strip narrower than the screen lands at its column.
                if (!target->seek(HEADER + ((size_t)y * W + (size_t)x1) * 2) ||
                    target->write(px + (size_t)(y - y1) * w * 2, (size_t)w * 2) != (size_t)w * 2) {
                    write_failed = true;
                    return;
                }
            }
        }

        void update() {
            if (!pending.exchange(false)) return;
            Job job{};
            const uint32_t t0 = millis();
            const hw::sdcard::Open o = hw::sdcard::with_card(capture, &job);
            const bool ok = o == hw::sdcard::Open::Ok && job.ok;
            portENTER_CRITICAL(&mux);
            strlcpy(last_name, ok ? job.name : "", sizeof(last_name));
            last_ok = ok;
            portEXIT_CRITICAL(&mux);
            const char* why = o == hw::sdcard::Open::Busy     ? "SD card busy"
                              : o == hw::sdcard::Open::LowMem ? "Memory low: try again"
                              : o != hw::sdcard::Open::Ok     ? "No SD card"
                                                              : "Screenshot failed";
            Serial.printf("[SD] Screenshot %s%s%s (%lu ms)\n", ok ? job.name : why, !ok && job.why ? ": " : "",
                          !ok && job.why ? job.why : "", (unsigned long)(millis() - t0));
            char msg[32];
            if (ok) snprintf(msg, sizeof(msg), "Saved %s", job.name);
            else strlcpy(msg, why, sizeof(msg));
            status_bar_flash(msg, 3000);  // in the title's place (mockup)
            if (ok) hw::sdcard::refresh();  // the file count for the web console and System Info
        }

        void last(char* name, size_t n, bool* ok) {
            portENTER_CRITICAL(&mux);
            if (name && n) strlcpy(name, last_name, n);
            if (ok) *ok = last_ok;
            portEXIT_CRITICAL(&mux);
        }

    }  // namespace screenshot
}  // namespace ui
