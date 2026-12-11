#include "sdcard.h"
#include "board.h"
#include "touch.h"
#include "../ui/screenshot_bmp.h"
#include <atomic>
#include <esp_heap_caps.h>
#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include "ff.h"
#include "../core/edition_gen.h"
#if QRP_HAS(SD)

namespace hw {
    namespace sdcard {

        namespace {
            portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;  // info() may be read from the web server's task
            Info cached;
            constexpr uint32_t SPI_HZ = 10000000;  // 10 MHz: safe on the CYD's wiring; the card reads only bursts

            SPIClass* lent = nullptr;  // the touch's bus while a session runs
            std::atomic<bool> refresh_wanted{false};

            bool has_slot(const BoardDef& b) { return b.sd_cs >= 0 && b.sd_sclk >= 0 && b.sd_mosi >= 0 && b.sd_miso >= 0; }

            SemaphoreHandle_t session_mutex() {
                static StaticSemaphore_t buf;
                static SemaphoreHandle_t m = xSemaphoreCreateMutexStatic(&buf);
                return m;
            }

            void release(SPIClass& spi) {
                spi.end();
                touch_return_spi();
                xSemaphoreGive(session_mutex());
            }

            const char* fat_name(BYTE t) {
                switch (t) {
                    case FS_FAT12: return "FAT12";
                    case FS_FAT16: return "FAT16";
                    case FS_FAT32: return "FAT32";
                    default:       return "";  // exFAT isn't built in (FF_FS_EXFAT 0): such a card doesn't mount
                }
            }
        }  // namespace

        Open begin() {
            const BoardDef& b = board::active();
            if (!has_slot(b)) return Open::NoSlot;
            if (heap_caps_get_free_size(MALLOC_CAP_8BIT) < MIN_FREE ||
                heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < MIN_BLOCK)
                return Open::LowMem;
            if (xSemaphoreTake(session_mutex(), 0) != pdTRUE) return Open::Busy;
            SPIClass& spi = touch_lend_spi();
            lent = &spi;
            spi.begin(b.sd_sclk, b.sd_miso, b.sd_mosi, b.sd_cs);
            if (SD.begin(b.sd_cs, spi, SPI_HZ, "/sd", 2)) return Open::Ok;  // 2 open files at most (heap)
            release(spi);
            return Open::NoCard;
        }

        fs::FS& card() { return SD; }

        void end() {
            SD.end();
            release(*lent);
        }

        Open with_card(void (*fn)(fs::FS& card, void* ctx), void* ctx) {
            const Open o = begin();
            if (o != Open::Ok) return o;
            if (fn) fn(SD, ctx);
            end();
            return o;
        }

        void refresh() {
            Info i;
            const BoardDef& b = board::active();
            i.slot = has_slot(b);
            if (i.slot) {
                const Open o = with_card(
                    [](fs::FS& card, void* ctx) {
                        Info& r = *static_cast<Info*>(ctx);
                        r.present = true;
                        r.total_mb = (uint32_t)(SD.totalBytes() >> 20);
                        r.free_mb = (uint32_t)((SD.totalBytes() - SD.usedBytes()) >> 20);
                        // The FAT type from FatFs (the SD library doesn't say which drive it took: try them).
                        for (char d = '0'; d <= '3'; d++) {
                            const char drv[3] = {d, ':', 0};
                            FATFS* fs = nullptr;
                            DWORD free_clusters = 0;
                            if (f_getfree(drv, &free_clusters, &fs) == FR_OK && fs) {
                                r.fat = fat_name(fs->fs_type);
                                break;
                            }
                        }
                        each_screenshot(
                            card,
                            [](const char*, void* p) {
                                uint16_t& n = *static_cast<uint16_t*>(p);
                                if (n < UINT16_MAX) n++;
                            },
                            &r.screenshots);
                    },
                    &i);
                if (o == Open::Busy || o == Open::LowMem) return;  // keep the last details
            }
            portENTER_CRITICAL(&mux);
            cached = i;
            portEXIT_CRITICAL(&mux);
            Serial.printf("[SD] %s%s %s %lu MB, %lu MB free, %u screenshots in %s\n", i.slot ? "" : "no slot",
                          i.slot && !i.present ? "no card" : "", i.fat, (unsigned long)i.total_mb,
                          (unsigned long)i.free_mb, (unsigned)i.screenshots, SHOTS_DIR);
        }

        bool each_screenshot(fs::FS& card, void (*fn)(const char* name, void* ctx), void* ctx) {
            File dir = card.open(SHOTS_DIR);
            if (!dir || !dir.isDirectory()) return false;
            // getNextFileName reads the directory only: openNextFile would open each file (slow, 4 KB each).
            bool is_dir = false;
            for (String name = dir.getNextFileName(&is_dir); name.length(); name = dir.getNextFileName(&is_dir)) {
                if (is_dir || !ui::screenshot::is_screenshot(name.c_str())) continue;
                const char* base = strrchr(name.c_str(), '/');
                fn(base ? base + 1 : name.c_str(), ctx);
            }
            return true;
        }

        void request_refresh() { refresh_wanted = true; }

        void update() {
            if (refresh_wanted.exchange(false)) refresh();
        }

        Info info() {
            portENTER_CRITICAL(&mux);
            const Info i = cached;
            portEXIT_CRITICAL(&mux);
            return i;
        }

    }  // namespace sdcard
}  // namespace hw
#endif  // QRP_HAS(SD)
