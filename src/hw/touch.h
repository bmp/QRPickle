#ifndef TOUCH_H
#define TOUCH_H

class SPIClass;

// Hardware Abstraction Layer interface for the XPT2046 resistive touch controller.
// Initializes the dedicated touch SPI bus and registers the input tracking pointer device with the LVGL engine.
void touch_init();

// true when the board has a touch chip QRPickle drives (false: no tap can wake the screen)
bool touch_available();
// The SD card has no SPI bus of its own on these boards: it borrows the touch's (HSPI) while it is mounted
// (v0.3.6, hw/sdcard.h). While lent, touch reads as "not pressed". Any task; the same task returns it.
SPIClass& touch_lend_spi();
void touch_return_spi();

#include "touch_cal.h"

// Calibration (resistive XPT2046 boards only; GT911 reports pixels itself).
bool touch_resistive();
// Reads config `touch_cal` again (after the calibration screen, the web console or a reset changed it);
// a value saved for another board is ignored.
void touch_reload_cal();
bool touch_calibrated();  // a saved calibration is in use (else the board list's values)
hw::tcal::TouchCal touch_active_cal();  // what raw readings are mapped with right now
// The calibration screen: the raw reading while pressed (false when not pressed or not resistive).
bool touch_read_raw(int16_t& rx, int16_t& ry);
// A raw reading as a point of the 320 x 240 UI, mapped with `cal` (calibration check, board check).
void touch_raw_to_ui(const hw::tcal::TouchCal& cal, int16_t rx, int16_t ry, int* ux, int* uy);
// While on, LVGL sees no presses (taps on the targets must not press anything behind them).
void touch_set_capture(bool on);
// Try new values before saving them (the check step); nullptr = back to the saved or board values.
void touch_set_trial(const hw::tcal::TouchCal* cal);

#endif // TOUCH_H
