#pragma once
// The board check (v0.3.4, Set up over USB "Check your board"): the test pattern in one of four orientations
// and the touch readout, driven over USB (services/setup_serial.cpp). Main loop only (LVGL).
#include <stdint.h>

namespace ui {
    namespace board_check {
        // The test pattern (TOP, an arrow, 1-4 clockwise from top-left) with the screen in orientation n (0-3,
        // hw/orientation.h); -1 closes it and puts the saved orientation back. Closes by itself after 2 minutes.
        void pattern(int n);
        // Saves orientation n for this board and uses it from now on (the pattern closes).
        bool save_orientation(int n);
        // The colour squares (RED, GREEN, BLUE, WHITE, BLACK) with colours c (0-3: as listed, red and blue
        // swapped, inverted, both); -1 closes them and puts the saved colours back. Closes after 2 minutes.
        void colours(int c);
        bool save_colours(int c);
        void update();  // every main-loop pass: the pattern's time limit
    }  // namespace board_check
}  // namespace ui
