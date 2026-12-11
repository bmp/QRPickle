#include "sensor.h"
#include "../core/edition_gen.h"
#include "board.h"
#include <Wire.h>
#if QRP_HAS(BME280)
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

static Adafruit_BME280 bme;
#endif
static bool sensor_online = false;
static uint8_t sensor_addr = 0;  // the address that answered (hw/inventory)

void sensor_init() {
    // The module connector's I2C pins come from the board (CN1 on the 2.8" boards: IO27/IO22). Boards
    // without a mapped connector, or a board in doubt, leave the sensor off.
    const hw::BoardDef& b = hw::board::active();
    if (!hw::board::selection().sensors_on || b.i2c_sda < 0 || b.i2c_scl < 0) {
        Serial.println("[Sensor] Module connector not mapped for this board; BME280 off.");
        return;
    }
    Wire.begin(b.i2c_sda, b.i2c_scl);  // also the add-on parts' bus (hw/addons.h)

#if QRP_HAS(BME280)  // an edition without it leaves the sensor offline (docs/features.toml)
    // Attempt connection on either standard default I2C slave address addresses (0x76 or 0x77)
    if (bme.begin(0x76, &Wire)) sensor_addr = 0x76;
    else if (bme.begin(0x77, &Wire)) sensor_addr = 0x77;
    sensor_online = sensor_addr != 0;
#endif
}

bool sensor_is_online() { return sensor_online; }
uint8_t sensor_address() { return sensor_addr; }

#if QRP_HAS(BME280)
float sensor_get_temp() {
    return sensor_online ? bme.readTemperature() : 0.0f;
}

float sensor_get_humidity() {
    return sensor_online ? bme.readHumidity() : 0.0f;
}

float sensor_get_pressure() {
    // Converts raw pascals directly to standard hectopascals (hPa)
    return sensor_online ? (bme.readPressure() / 100.0f) : 0.0f;
}
#else
float sensor_get_temp() { return 0.0f; }
float sensor_get_humidity() { return 0.0f; }
float sensor_get_pressure() { return 0.0f; }
#endif  // QRP_HAS(BME280)
