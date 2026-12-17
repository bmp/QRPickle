#include "radio_test.h"
#ifdef QRP_TEST_RADIO
#include "../services/ota_manager.h"
#include "../services/wifi_manager.h"
#include "../ui/screenshot.h"
#include "../ui/ui.h"
#include <Arduino.h>
#include <atomic>
#include <esp_attr.h>

namespace radio_test {
    namespace {
        constexpr uint32_t MAGIC = 0x52414449;  // "RADI": a restart that keeps the radio off
        RTC_NOINIT_ATTR uint32_t boot_magic;
        RTC_NOINIT_ATTR uint32_t boot_seconds;
        std::atomic<uint32_t> asked_s{0};
        std::atomic<bool> asked_reboot{false};
        uint32_t off_since = 0, off_for_ms = 0, next_shot = 0;

        void start(uint32_t seconds) {
            wifi_manager_set_radio(false);
            off_since = millis() | 1;
            off_for_ms = seconds * 1000;
            next_shot = millis() + 40000;  // after the splash (20 s without WiFi): update() opens the System screen
            Serial.printf("[RadioTest] radio off for %lu s\n", (unsigned long)seconds);
        }
    }  // namespace

    void request(uint32_t seconds, bool reboot) {
        asked_reboot = reboot;
        asked_s = seconds;
    }

    void after_wifi_init() {
        if (boot_magic != MAGIC) return;
        boot_magic = 0;
        start(boot_seconds);
    }

    void update() {
        if (const uint32_t s = asked_s.exchange(0)) {
            if (asked_reboot) {
                boot_magic = MAGIC;
                boot_seconds = s;
                services::ota_manager::restart_requested();
            }
            start(s);
        }
        if (!off_since) return;
        if ((int32_t)(millis() - next_shot) >= 0) {  // every 60 s while off: the System screen's clock row
            ui::ui_navigate_local(ui::PAGE_SYSTEM);
            ui::screenshot::request();
            next_shot = millis() + 60000;
        }
        if (millis() - off_since >= off_for_ms) {
            off_since = 0;
            wifi_manager_set_radio(true);
            Serial.println("[RadioTest] radio on again");
        }
    }
}  // namespace radio_test
#else
namespace radio_test {
    void request(uint32_t, bool) {}
    void after_wifi_init() {}
    void update() {}
}  // namespace radio_test
#endif
