#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>

// Hardware Abstraction Layer interface for the CYD display panel.
// Handles display subsystem startup, configuration routing, and periodic redraw cycles.

// Initializes the TFT display screen, backlight pin, and maps the layout render buffers into the core LVGL framework
void display_init();

// Services the LVGL internal timer task handler and increments systemic tick timings inside the main runtime loop

// The screen's SPI bus object: touch chips that share the bus (XPT2046 on the R boards) use it too.
class SPIClass;
SPIClass& display_spi();

// Waits until the last pixel transfer has finished (no-op: transfers are blocking).
void display_wait_idle();
#ifdef QRP_BENCH
// Test builds only: logs full-screen redraw times and memory 20 s after boot, three times.
void display_bench_start();
#endif

#endif // DISPLAY_H

// Screen orientation (v0.3.4 board check, hw/orientation.h): 0 as the board list says, 1 mirrored left-right,
// 2 up-down, 3 both. set() changes it now (main loop, LVGL redraws); save() keeps it for this board.
uint8_t display_saved_orientation();
uint8_t display_orientation();
void display_set_orientation(uint8_t n);
bool display_save_orientation(uint8_t n);
// Colours the same way: 0 as listed, 1 red and blue swapped, 2 inverted, 3 both.
uint8_t display_saved_colours();
uint8_t display_colours();
void display_set_colours(uint8_t c);
bool display_save_colours(uint8_t c);
