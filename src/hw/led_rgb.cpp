#include "../core/crashlog.h"
#include "led_rgb.h"
#include "../services/display_manager.h"

#include "boards_gen.h"

// The LED starts before the board is known, on the first listed board's pins (scripts/check_boards.py
// checks they are safe to drive on every board); use_pins() moves it to the detected board's pins.
static volatile int8_t pin_r = hw::BOARDS[0].led_r, pin_g = hw::BOARDS[0].led_g, pin_b = hw::BOARDS[0].led_b;
static volatile int8_t next_r = -1, next_g = -1, next_b = -1;
static volatile bool pins_moving = false;

namespace hw {
    namespace led_rgb {

        static volatile LEDState current_state = STATE_OFF;
        static volatile bool traffic_pulse_active = false;
        static volatile unsigned long traffic_pulse_start = 0;

        static volatile bool priority_strobe_active = false;
        static volatile unsigned long priority_strobe_start = 0;

        static void write_raw_rgb(uint8_t r, uint8_t g, uint8_t b) {
            crashlog::mark(crashlog::SLOT_LED, 2);
            analogWrite(pin_r, pwm_duty(r));
            crashlog::mark(crashlog::SLOT_LED, 3);
            analogWrite(pin_g, pwm_duty(g));
            crashlog::mark(crashlog::SLOT_LED, 4);
            analogWrite(pin_b, pwm_duty(b));
            crashlog::mark(crashlog::SLOT_LED, 5);
        }

        // How long to hold a colour before re-evaluating (unchanged from the original loop).
        static volatile PassAlert pass_alert = PassAlert::NONE;
        static volatile bool watch_active = false, storm_alert = false;
        static volatile int8_t test_channel = -1;  // board check: 0 red, 1 green, 2 blue pin lit (-1 none)
        static volatile uint32_t test_until = 0;
        static volatile unsigned long watch_start = 0;

        static uint32_t hold_ms(LEDState state, bool strobe, bool pulse, PassAlert pass, bool watch, bool storm) {
            if (strobe) return 20;
            if (pulse) return 5;
            if (watch) return 20;
            if (storm) return 50;
            if (pass != PassAlert::NONE) return 40;  // smooth breathing, crisp 120 ms blinks
            switch (state) {
                case STATE_BOOT_HW:
                case STATE_BOOT_WIFI:  return 50;
                case STATE_BOOT_READY: return 1000;
                case STATE_FAULT:      return 30;
                default:               return 100;
            }
        }

        static void led_engine_task(void* pvParameters) {
            Rgb shown = {0, 0, 0};  // init() leaves the LED off
            while (true) {
                crashlog::mark(crashlog::SLOT_LED, 1);
                if (pins_moving) {  // in this task, which owns the PWM channels
                    volatile int8_t* cur[3] = {&pin_r, &pin_g, &pin_b};
                    const int8_t want[3] = {next_r, next_g, next_b};
                    for (int i = 0; i < 3; i++) {
                        if (*cur[i] == want[i]) continue;
                        ledcDetach(*cur[i]);
                        pinMode(*cur[i], INPUT);  // let go of the other board's pin
                        pinMode(want[i], OUTPUT);
                        *cur[i] = want[i];
                    }
                    shown = {1, 1, 1};  // write all three again on the new pins
                    pins_moving = false;
                }
                const uint32_t now = millis();

                int32_t strobe_age = priority_strobe_active ? (int32_t)(now - priority_strobe_start) : -1;
                if (strobe_age > (int32_t)STROBE_MS) { priority_strobe_active = false; strobe_age = -1; }
                int32_t pulse_age = traffic_pulse_active ? (int32_t)(now - traffic_pulse_start) : -1;
                if (pulse_age > (int32_t)PULSE_MS) { traffic_pulse_active = false; pulse_age = -1; }

                int32_t watch_age = watch_active ? (int32_t)(now - watch_start) : -1;
                if (watch_age > (int32_t)WATCH_MS) {
                    watch_active = false;
                    watch_age = -1;
                }
                const bool storm = storm_alert;

                const LEDState state = current_state;
                const PassAlert pass = pass_alert;
                Rgb c = pattern_color(state, now, strobe_age, pulse_age, pass, watch_age, storm);
                // Board check: one pin full on, the others off, ahead of every other signal.
                const int8_t ch = test_channel;
                if (ch >= 0) {
                    if ((int32_t)(now - test_until) >= 0) test_channel = -1;
                    else c = Rgb{(uint8_t)(ch == 0 ? 255 : 0), (uint8_t)(ch == 1 ? 255 : 0), (uint8_t)(ch == 2 ? 255 : 0)};
                }
                // Only touch the PWM channels when the colour changes (review 5.3): in standby the
                // task used to rewrite all three every 100 ms forever.
                if (c.r != shown.r || c.g != shown.g || c.b != shown.b) {
                    write_raw_rgb(c.r, c.g, c.b);
                    shown = c;
                }
                vTaskDelay(pdMS_TO_TICKS(hold_ms(state, strobe_age >= 0, pulse_age >= 0, pass, watch_age >= 0, storm)));

                // "Ready" green is shown for one hold (1 s), then the LED goes dark.
                if (strobe_age < 0 && pulse_age < 0 && state == STATE_BOOT_READY && current_state == STATE_BOOT_READY) {
                    current_state = STATE_OFF;
                }
            }
        }

        void init() {
            pinMode(pin_r, OUTPUT);
            pinMode(pin_g, OUTPUT);
            pinMode(pin_b, OUTPUT);
            write_raw_rgb(0, 0, 0);  
            xTaskCreatePinnedToCore(led_engine_task, "rgb_telemetry_loop", 2048, NULL, 1, NULL, 0);
        }

        void test_pin(int8_t channel) {
            test_until = millis() + TEST_PIN_MS;
            test_channel = channel >= 0 && channel <= 2 ? channel : -1;
        }

        void use_pins(int8_t r, int8_t g, int8_t b) {
            if (r < 0 || g < 0 || b < 0 || (r == pin_r && g == pin_g && b == pin_b)) return;
            next_r = r;
            next_g = g;
            next_b = b;
            pins_moving = true;
        }

        void set_state(LEDState new_state) {
            current_state = new_state;
        }

        void trigger_traffic_pulse() {
            if (services::display_manager::is_sleeping()) return;  
            traffic_pulse_start = millis();
            traffic_pulse_active = true;
        }

        void trigger_priority_strobe() {
            priority_strobe_start = millis();
            priority_strobe_active = true;
        }

        void set_pass_alert(PassAlert alert) { pass_alert = alert; }

        void trigger_watch_blink() {
            watch_start = millis();
            watch_active = true;
        }

        void set_storm_alert(bool on) { storm_alert = on; }
    }
}
