#include "display_manager.h"
#include "auto_brightness.h"
#include "power_save.h"
#include "../config/config.h"
#include "../hw/board.h"
#include "../hw/touch.h"
#include <lvgl.h>

namespace services {
    namespace display_manager {

        static bool sleeping = false;
        static unsigned long wake_timestamp = 0;
        static constexpr uint32_t GHOST_TAP_LOCKOUT_MS = 350; 

        static unsigned long last_ldr_read_ms = 0;
        static float smoothed_pwm = 0.0f;

        static bool ready = false;  // the panel is cleared: the backlight may come on
        static int8_t bl_pin = -1;  // -1: this board's backlight must stay off (board selection)
        static bool bl_active_high = true;
        // The light sensor's pin, -1 if the board has none. Read with Arduino's analogRead(), which uses
        // ESP-IDF's adc_oneshot driver: every ADC reading in the firmware must go through it (the legacy
        // driver/adc.h and adc_oneshot can't both be linked: boot stops with a driver conflict).
        static int8_t ldr_pin = -1;
        static volatile int16_t last_raw = -1;  // the last reading (web server task reads it: /api/status)
        static volatile uint8_t last_pwm = 0;  // the backlight level auto mode wrote

        // ADC1 only (GPIO 32-39): ADC2 doesn't work while WiFi is on.
        static bool on_adc1(int8_t gpio) { return gpio >= 32 && gpio <= 39; }

        static uint32_t test_until = 0;  // board check: a test level holds until then (0 = none)

        // Every backlight write goes through here: off until the panel is ready, never on a pin the
        // board selection keeps off, inverted for boards whose backlight is active low, capped by power save
        // (not the board check's test levels).
        static void write_bl(uint8_t level) {
            if (bl_pin < 0) return;
            if (!ready) level = 0;
            if (!test_until && level > power_save::limits().backlight_max) level = power_save::limits().backlight_max;
            analogWrite(bl_pin, bl_active_high ? level : 255 - level);
        }

        void init() {
            const hw::BoardDef& b = hw::board::active();
            const bool allowed = hw::board::selection().backlight_on && hw::board::pin_allowed(b.bl_pin);
            bl_pin = allowed ? b.bl_pin : -1;
            bl_active_high = b.bl_active_high;
            if (bl_pin >= 0) pinMode(bl_pin, OUTPUT);
            write_bl(0);

            ldr_pin = on_adc1(b.ldr_gpio) ? b.ldr_gpio : -1;
            if (ldr_pin >= 0) {
                analogReadResolution(12);  // 0..4095, as the brightness curve expects
                analogSetPinAttenuation(ldr_pin, ADC_11db);  // 12 dB (the 11db name is the old one): up to ~3.1 V
            }
            smoothed_pwm = (float)config::get().brightness;
        }

        void backlight_ready() {
            ready = true;
            write_bl(config::get().brightness);
        }

        int light_raw() { return ldr_pin >= 0 ? last_raw : -1; }
        uint8_t light_pwm() { return last_pwm; }

        void force_ldr_sample() {
            last_ldr_read_ms = 0; // Forces update() to sample immediately
        }

        void test_level(uint8_t level) {
            if (sleeping) wake();
            lv_display_trigger_activity(lv_display_get_default());
            test_until = (millis() + TEST_HOLD_MS) | 1;
            write_bl(level);
            Serial.printf("[Display] Board check: backlight %u\n", level);
        }

        void update() {
            if (test_until) {  // the board check's level stays, then the setting comes back by itself
                if ((int32_t)(millis() - test_until) < 0) return;
                test_until = 0;
                write_bl(config::get().brightness);  // auto brightness takes over again below
            }
            if (sleeping) return;

            // Sleep after the configured idle time. 0 = manual sleep only. Without a working touch chip
            // nothing could wake the screen again, so it never sleeps by itself there. (Before v0.3.2 a
            // timeout of 0 also returned here and so skipped the brightness logic below.)
            uint32_t timeout_s = config::get().screen_timeout_min * 60;
            const uint32_t cap_s = power_save::limits().sleep_max_s;
            if (cap_s && (!timeout_s || timeout_s > cap_s)) timeout_s = cap_s;
            if (timeout_s > 0 && touch_available() &&
                lv_display_get_inactive_time(lv_display_get_default()) > timeout_s * 1000) {
                sleep();
                return;
            }

            // LDR Auto-Brightness Logic (Runs every 15 seconds)
            if (config::get().auto_brightness && ldr_pin >= 0) {
                if (millis() - last_ldr_read_ms > 15000) {
                    last_ldr_read_ms = millis();

                    const int raw_ldr = analogRead(ldr_pin);

                    const float target_pwm = auto_brightness::level(raw_ldr);  // dark reads high: inverted, logarithmic

                    smoothed_pwm = (0.3f * target_pwm) + (0.7f * smoothed_pwm);

                    uint8_t final_pwm = (uint8_t)smoothed_pwm;
                    write_bl(final_pwm);
                    last_raw = (int16_t)raw_ldr;
                    last_pwm = final_pwm;

                    // Optional: You can comment this line out now that we know it works!
                    // Serial.printf("[LDR] Raw HW ADC: %d | Target: %.1f | Smoothed: %.1f -> Writing: %d\n", raw_ldr, target_pwm, smoothed_pwm, final_pwm);
                    Serial.printf("[Display] Auto Mode | LDR ADC: %d | PWM Written: %d\n", raw_ldr, final_pwm);
                }
            } else {
                // If Auto is OFF, ensure the screen respects the manual config value!
                // We only write it once to avoid spamming the PWM controller.
                static uint8_t last_manual_write = 0;
                const uint8_t cap = power_save::limits().backlight_max;
                const uint8_t want = config::get().brightness < cap ? config::get().brightness : cap;
                if (last_manual_write != want) {
                    last_manual_write = want;
                    write_bl(last_manual_write);

                    Serial.printf("[Display] Manual Mode | PWM Restored: %d\n", last_manual_write);
                }
            }
        }

        void sleep() {
            if (sleeping) return;
            sleeping = true;
            write_bl(0);
            Serial.println("[DisplayManager] Screen asleep.");
        }

        void wake() {
            if (!sleeping) return;
            sleeping = false;
            wake_timestamp = millis();

            write_bl(config::get().brightness);
            lv_display_trigger_activity(lv_display_get_default());
            
            Serial.println("[DisplayManager] Hardware interrupt. Screen awakened.");
        }

        void set_brightness(uint8_t level) {
            if (!sleeping) {
                write_bl(level);
                Serial.printf("[Display] Slider Adjusted | PWM Written: %d\n", level);
            }
        }

        bool is_sleeping() { return sleeping; }

        bool should_block_touch() {
            if (millis() - wake_timestamp < GHOST_TAP_LOCKOUT_MS) return true;
            return false;
        }
    }
}
