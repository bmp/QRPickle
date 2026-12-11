#pragma once
// The SD card (v0.3.6): on its own pins (boards.toml [board.sd]) but no SPI bus of its own: it borrows the
// touch's (HSPI) only while mounted, and is mounted only for an operation (the FAT work area and file buffers
// take heap only then). One session at a time from any task (a mutex; the touch reads "not pressed" meanwhile):
// the main loop's screenshots, and the web server's list and download.
#include <stdint.h>
#include <stddef.h>
#include "../core/edition_gen.h"
#if QRP_HAS(SD)

namespace fs {
    class FS;
}

namespace hw {
    namespace sdcard {

        struct Info {
            bool slot = false;  // the board has an SD slot
            bool present = false;  // a card answered and mounted
            const char* fat = "";  // "FAT12", "FAT16", "FAT32", "exFAT" or "" (unknown)
            uint32_t total_mb = 0, free_mb = 0;
            uint16_t screenshots = 0;  // qrpickle-*.bmp files in SHOTS_DIR
        };

        enum class Open : uint8_t {
            Ok,
            NoSlot,  // the board has no SD slot
            NoCard,  // no card answered (or it isn't FAT)
            Busy,  // another task has the card
            LowMem,  // too little heap to mount it (MIN_FREE, MIN_BLOCK)
        };

        // A mounted card takes ~14 KB in one block (the FAT work area with its 4 KB sector and two file slots)
        // plus a 4 KB buffer per open file (review 2026-12-04): begin() refuses below these (LowMem).
        constexpr uint32_t MIN_FREE = 40000, MIN_BLOCK = 20000;

        // A session: mounts the card (no waiting: Busy while another task has it). After Ok, card() is the
        // file system until end(), which the same task calls (files closed first).
        Open begin();
        fs::FS& card();
        void end();
        // begin(), fn, end(). fn runs only on Ok.
        Open with_card(void (*fn)(fs::FS& card, void* ctx), void* ctx);
        // Reads the card's details (mounts for the time) and keeps them for info(); kept as they were when the
        // card is busy or memory is short. Main loop.
        void refresh();
        // Any task: refresh() at the next update() (the web console asks; a card put in after boot is seen).
        void request_refresh();
        void update();  // main loop
        // The details from the last refresh() (any task: a copy).
        Info info();

        constexpr const char* DIR = "/qrpickle";  // everything QRPickle keeps on the card
        constexpr const char* SHOTS_DIR = "/qrpickle/screenshots";

        // The screenshots in SHOTS_DIR (ui::screenshot::is_screenshot): calls fn(name) for each, the name
        // without the folder (directory entries only, no file opened). False when the folder doesn't exist.
        bool each_screenshot(fs::FS& card, void (*fn)(const char* name, void* ctx), void* ctx);

    }  // namespace sdcard
}  // namespace hw
#else  // an edition without it: callers compile, nothing runs
namespace hw {
    namespace sdcard {
        struct Info {
            bool slot = false;
            bool present = false;
            const char* fat = "";
            uint32_t total_mb = 0, free_mb = 0;
            uint16_t screenshots = 0;
        };
        inline void refresh() {}
        inline void request_refresh() {}
        inline void update() {}
        inline Info info() { return Info{}; }
    }  // namespace sdcard
}  // namespace hw
#endif  // QRP_HAS(SD)
