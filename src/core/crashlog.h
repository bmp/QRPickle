#pragma once
#include <stdint.h>

// Breadcrumbs that survive a watchdog/panic reset (RTC no-init memory). Each task records
// its last step with mark(); after an abnormal reset, report_previous() prints them so the
// hang location is visible even when the panic handler prints nothing. (Review 3.14)
namespace crashlog {

    enum Slot : uint8_t {
        SLOT_LOOP,
        SLOT_APRS,
        SLOT_HAMALERT,
        SLOT_GH_OTA,
        SLOT_LED,
        SLOT_SOTA,
        SLOT_NET,
        SLOT_SOLAR,
        SLOT_SPACE,
        SLOT_COUNT
    };

    void mark(Slot slot, uint16_t step);

    // Call right after Serial.begin() in setup().
    void report_previous();

    // Print the current breadcrumbs (diagnostics).
    void dump(const char* why);

    // The previous boot's panic, kept over the restart (RTC memory) so /api/status can show it without a
    // serial log (owner 2026-12-08: a restart with no USB attached): the core and the call chain's addresses
    // (decode them with `xtensa-esp32-elf-addr2line -pfiaC -e firmware.elf` of the same build). False when
    // the last reset wasn't a recorded panic. Recorded through Arduino's panic hook from report_previous() on.
    struct Panic {
        uint8_t core;
        uint8_t depth;  // addresses in pc[]
        uint32_t pc[8];  // pc[0]: where it stopped; then its callers
    };
    bool previous_panic(Panic& out);
    // The previous boot's breadcrumbs after an abnormal reset (the same as [CRASHLOG] on serial).
    const char* slot_name(int slot);
    bool previous_step(int slot, uint16_t& step, uint32_t& ms);

}  // namespace crashlog
