#ifndef SENSOR_H
#define SENSOR_H

// Initializes the physical I2C bus and verifies connection to the BME280 sensor chip
void sensor_init();

// False until a BME280 answered (at boot, or a later retry); the getters then return 0.0 (review 5.1).
bool sensor_is_online();
// The BME280's I2C address (0x76 or 0x77), 0 when none answered.
#include <stdint.h>
uint8_t sensor_address();

// Main loop: reads the sensor every 10 s for the getters; while none answered, tries again (BME280 editions).
void sensor_update();
// Why the sensor isn't online ("no answer", "0x76 answered id 58", ...), "ok" when it is (/api/board).
const char* sensor_note();

// Any task: the main loop's last reading (at most 10 s old)
float sensor_get_temp();
float sensor_get_humidity();
float sensor_get_pressure();

#include "sensor_history.h"
// Main loop: the last 24 h, one reading every 15 min since boot (the web console's Weather page; editions with it).
const sensor_history::Ring& sensor_get_history();

#endif // SENSOR_H
