    #pragma once
#include <Arduino.h>

namespace services {
    namespace display_manager {

        // Sets up the backlight (off) and light sensor from the active board (hw::board)
        void init();

        // The panel has been cleared: switch the backlight on at the configured level
        void backlight_ready();

        // Polled inside the main loop to handle inactivity timeouts
        void update();

        // Commands the backlight down to 0 and flags the system as asleep
        void sleep();

        // Commands the backlight back up and starts the touch "Ghost Tap" block timer
        void wake();

        // Returns true if the screen is currently dark
        bool is_sleeping();

        // Intercept query for touch.cpp: Returns true if LVGL should ignore touches right now
        bool should_block_touch();

        // Expose a dynamic hook to change the backlight PWM at runtime
        void set_brightness(uint8_t level);

        // The board check (Set up over USB, v0.3.4): this backlight level, 0 = off, for TEST_HOLD_MS; then the
        // brightness setting comes back by itself (a closed page can't leave the screen dark).
        constexpr uint32_t TEST_HOLD_MS = 20000;
        void test_level(uint8_t level);

        // Trigger to immediately force an LDR sample
        // (Used so the screen doesn't take 15 seconds to update when you first click the checkbox)
        void force_ldr_sample();

        // The light sensor's last raw reading (0..4095; -1: none yet, or no sensor) and the backlight level auto
        // mode wrote from it (/api/status "light": checking auto-brightness without the serial port).
        int light_raw();
        uint8_t light_pwm();
    }
}
