#include "crashlog.h"
#include <Arduino.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <string.h>

namespace crashlog {

    struct Mark { uint32_t ms; uint16_t step; uint16_t core; };

    static const uint32_t MAGIC = 0x4C4B5051;  // "QPKL"
    RTC_NOINIT_ATTR static uint32_t magic;
    RTC_NOINIT_ATTR static Mark marks[SLOT_COUNT];
    static const char* const NAMES[SLOT_COUNT] = {"loop", "aprs", "hamalert", "gh_ota", "led", "sota", "net", "solar", "space"};

    // The panic record: written by the wrapped panic handler, read once at the next boot.
    static const uint32_t PANIC_MAGIC = 0x434E4150;  // "PANC"
    RTC_NOINIT_ATTR static uint32_t panic_magic;
    RTC_NOINIT_ATTR static Panic panic_rec;
    static Panic last_panic;
    static bool have_panic = false;
    static Mark last_marks[SLOT_COUNT];
    static bool have_marks = false;

    // Arduino's panic hook (esp32-hal-misc.c), called inside the panic handler with the backtrace it walked:
    // copy only, no flash strings (the cache may be off), no locks.
    static void IRAM_ATTR on_panic(arduino_panic_info_t* info, void*) {
        panic_magic = 0;
        panic_rec.core = (uint8_t)info->core;
        panic_rec.depth = 0;
        if (info->pc) panic_rec.pc[panic_rec.depth++] = (uint32_t)info->pc;
        for (unsigned i = 0; i < info->backtrace_len && panic_rec.depth < 8; i++) {
            if (i == 0 && info->backtrace[0] == (uint32_t)info->pc) continue;  // the same address twice
            panic_rec.pc[panic_rec.depth++] = info->backtrace[i];
        }
        panic_magic = PANIC_MAGIC;
    }

    void mark(Slot slot, uint16_t step) {
        marks[slot] = {millis(), step, (uint16_t)xPortGetCoreID()};
    }

    void report_previous() {
        esp_reset_reason_t r = esp_reset_reason();
        bool abnormal = r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT ||
                        r == ESP_RST_PANIC || r == ESP_RST_BROWNOUT;
        if (magic == MAGIC && abnormal) {
            memcpy(last_marks, marks, sizeof(marks));
            have_marks = true;
            Serial.printf("[CRASHLOG] previous reset reason=%d, last steps:\n", (int)r);
            for (int i = 0; i < SLOT_COUNT; i++) {
                Serial.printf("[CRASHLOG]   %-8s step=%u t=%lu ms core=%u\n", NAMES[i], marks[i].step,
                              (unsigned long)marks[i].ms, marks[i].core);
            }
        }
        memset(marks, 0, sizeof(marks));
        magic = MAGIC;
        // A watchdog that fires goes through the same panic handler but restarts with its own reason (review
        // 2026-12-08: those records were dropped).
        const bool panicked = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
        if (panic_magic == PANIC_MAGIC && panicked && panic_rec.depth <= 8) {
            last_panic = panic_rec;
            have_panic = true;
            Serial.printf("[CRASHLOG] panic on core %u, backtrace:", last_panic.core);
            for (int i = 0; i < last_panic.depth; i++) Serial.printf(" 0x%08lx", (unsigned long)last_panic.pc[i]);
            Serial.println();
        }
        panic_magic = 0;
        set_arduino_panic_handler(on_panic, nullptr);
    }

    bool previous_panic(Panic& out) {
        if (!have_panic) return false;
        out = last_panic;
        return true;
    }

    const char* slot_name(int slot) { return slot >= 0 && slot < SLOT_COUNT ? NAMES[slot] : ""; }

    bool previous_step(int slot, uint16_t& step, uint32_t& ms) {
        if (!have_marks || slot < 0 || slot >= SLOT_COUNT) return false;
        step = last_marks[slot].step;
        ms = last_marks[slot].ms;
        return true;
    }

    void dump(const char* why) {
        Serial.printf("[CRASHLOG] dump (%s) at %lu ms:\n", why, (unsigned long)millis());
        for (int i = 0; i < SLOT_COUNT; i++) {
            Serial.printf("[CRASHLOG]   %-8s step=%u t=%lu ms core=%u\n", NAMES[i], marks[i].step,
                          (unsigned long)marks[i].ms, marks[i].core);
        }
    }

}  // namespace crashlog
