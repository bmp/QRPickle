#pragma once
#include <Arduino.h>
#include "led_pattern.h"   // LEDState and the colour/timing rules

namespace hw {
    namespace led_rgb {

        // Initializes the GPIO allocations and launches the background FreeRTOS task
        void init();
        // After board detection: the detected board's LED pins, when they differ from the early ones.
        void use_pins(int8_t r, int8_t g, int8_t b);
        // The board check (Set up over USB, v0.3.4): light the red (0), green (1) or blue (2) pin alone for
        // TEST_PIN_MS; -1 stops it. The user says what colour lit: it tests the board list's LED pins.
        constexpr uint32_t TEST_PIN_MS = 3000;
        void test_pin(int8_t channel);

        // Updates the active underlying persistent operational state
        void set_state(LEDState new_state);

        // Triggers an immediate 30ms dim Cyan pulse for standard packet arrivals
        void trigger_traffic_pulse();

        // Triggers a high-priority 3-second White/Magenta strobe loop for APRS or HamAlert
        void trigger_priority_strobe();

        // Satellite pass alert overlay (services/space_manager; docs/LEDColours.md).
        void set_pass_alert(PassAlert alert);
        // A watched APRS station was heard (three green blinks); the thunderstorm alert on or off.
        void trigger_watch_blink();
        void set_storm_alert(bool on);
    }
}