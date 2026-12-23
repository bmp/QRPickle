#include "sensor.h"
#include "../core/edition_gen.h"
#include "board.h"
#include <Arduino.h>
#include <Wire.h>
#include <atomic>
#include <math.h>
#include <stdio.h>
#include <string.h>
#if QRP_HAS(BME280)
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

// The library's begin() waits for the calibration copy without a limit, and reads a failed read as "still busy":
// a contact that drops during set-up would hang the boot or the main loop (review 2026-12-15). The same steps,
// with a bounded wait (the chip needs ~2 ms).
class BoundedBme280 : public Adafruit_BME280 {
public:
    bool start(uint8_t addr, TwoWire* wire) {
        delete i2c_dev;
        i2c_dev = new Adafruit_I2CDevice(addr, wire);
        if (!i2c_dev->begin()) return false;
        _sensorID = read8(BME280_REGISTER_CHIPID);
        if (_sensorID != 0x60) return false;
        write8(BME280_REGISTER_SOFTRESET, 0xB6);
        delay(10);
        int tries = 10;
        while (isReadingCalibration()) {
            if (--tries <= 0) return false;
            delay(10);
        }
        readCoefficients();
        setSampling();
        delay(100);  // as the library: the first measurement
        return true;
    }
};
static BoundedBme280 bme;
#endif
// The sensor is read only on the main loop (every 10 s, sensor_update()); other tasks get these copies. The bus is
// shared with the INA219 and DS3231 (hw/addons), and TwoWire's receive buffer isn't safe across tasks (review
// 2026-12-15).
static std::atomic<bool> sensor_online{false};
static std::atomic<uint8_t> sensor_addr{0};  // the address that answered (hw/inventory)
static std::atomic<float> cached_t{0}, cached_h{0}, cached_p{0};  // degC, %, hPa
#if QRP_HAS(WEB_WEATHER) && QRP_HAS(WEATHER)  // as web_data.cpp WEB_PAGE_WEATHER
static sensor_history::Ring history;  // 12 h for the web console (main loop only; ~0.3 KB static)
#endif
static bool bus_on = false;
static char note[32] = "not tried";  // why it isn't online, for /api/board (main loop writes; the last byte stays
    // NUL, so another task reading during a write still finds the end)

#if QRP_HAS(BME280)
static uint8_t setup_failures = 0, no_answers = 0;
constexpr uint8_t MAX_SETUP_FAILURES = 3;  // answers but never finishes its set-up: stop trying

static bool read8(uint8_t addr, uint8_t reg, uint8_t& v) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.endTransmission(false);  // core 3: sends nothing yet (the read below is one write-read transaction)
    if (Wire.requestFrom(addr, (uint8_t)1) != 1) return false;
    const int b = Wire.read();
    if (b < 0) return false;
    v = (uint8_t)b;
    return true;
}

static void read_now() {
    const float t = bme.readTemperature(), h = bme.readHumidity(), p = bme.readPressure() / 100.0f;
    if (isnan(t) || isnan(h) || isnan(p)) return;  // a failed read: keep the last values
    cached_t = t;
    cached_h = h;
    cached_p = p;
}

// One try at both addresses. The chip ID is read first, so a missing answer and another chip can be told apart.
static bool try_bme() {
    snprintf(note, sizeof(note) - 1, "no answer");
    for (uint8_t addr : {(uint8_t)0x76, (uint8_t)0x77}) {
        uint8_t id = 0;
        if (!read8(addr, 0xD0, id)) continue;
        if (id != 0x60) {  // 0x60: BME280 (0x58: BMP280, no humidity)
            snprintf(note, sizeof(note) - 1, "0x%02x answered id %02X", addr, id);
            continue;
        }
        if (bme.start(addr, &Wire)) {
            sensor_addr = addr;
            read_now();
            sensor_online = true;
            snprintf(note, sizeof(note) - 1, "ok");
            return true;
        }
        setup_failures++;
        snprintf(note, sizeof(note) - 1, "0x%02x set-up failed", addr);
        return false;
    }
    return false;
}
#endif

void sensor_init() {
    // The module connector's I2C pins come from the board (CN1 on the 2.8" boards: IO27/IO22). Boards
    // without a mapped connector, or a board in doubt, leave the sensor off.
    const hw::BoardDef& b = hw::board::active();
    if (!hw::board::selection().sensors_on || b.i2c_sda < 0 || b.i2c_scl < 0) {
        Serial.println("[Sensor] Module connector not mapped for this board; BME280 off.");
        return;
    }
    Wire.begin(b.i2c_sda, b.i2c_scl);  // also the add-on parts' bus (hw/addons.h)
    bus_on = true;

#if QRP_HAS(BME280)  // an edition without it leaves the sensor offline (docs/features.toml)
    // A restart in the middle of a reading can leave the sensor's first answer garbled: a second try.
    if (!try_bme()) {
        delay(20);
        try_bme();
    }
    Serial.printf("[Sensor] BME280: %s\n", note);
#endif
}

void sensor_update() {
#if QRP_HAS(BME280)
    static uint32_t next_ms = 30000;
    if (!bus_on || (int32_t)(millis() - next_ms) < 0) return;
    if (sensor_online) {  // the copies other tasks read
        next_ms = millis() + 10000;
        // A failed read returns old bytes, not NaN: the chip ID first. Three misses in a row: offline again, and
        // the retry below finds it when it answers (a contact that came loose and back).
        static uint8_t misses = 0;
        uint8_t id = 0;
        if (read8(sensor_addr, 0xD0, id) && id == 0x60) {
            misses = 0;
            read_now();
#if QRP_HAS(WEB_WEATHER) && QRP_HAS(WEATHER)  // as web_data.cpp WEB_PAGE_WEATHER
            if (history.due(millis())) history.add(millis(), cached_t.load(), cached_h.load(), cached_p.load());
#endif
        } else if (++misses >= 3) {
            misses = 0;
            sensor_online = false;
            snprintf(note, sizeof(note) - 1, "stopped answering");
            Serial.println("[Sensor] BME280 stopped answering");
            next_ms = millis() + 30000;
        }
        return;
    }
    // Not found at boot (a loose wire, a sensor plugged in later): a try every 30 s; every 5 min after 10 tries
    // without an answer (each failed read logs an I2C error); none after repeated set-up failures.
    if (setup_failures >= MAX_SETUP_FAILURES) {
        next_ms = millis() + 0x7FFFFFFF;
        snprintf(note, sizeof(note) - 1, "set-up failed %u times", setup_failures);
        return;
    }
    next_ms = millis() + (no_answers >= 10 ? 300000 : 30000);
    if (try_bme()) Serial.printf("[Sensor] BME280 found later at 0x%02x\n", sensor_addr.load());
    else if (!strcmp(note, "no answer") && no_answers < 255) no_answers++;
#endif
}

const char* sensor_note() { return note; }
#if QRP_HAS(WEB_WEATHER) && QRP_HAS(WEATHER)  // as web_data.cpp WEB_PAGE_WEATHER
const sensor_history::Ring& sensor_get_history() { return history; }
#endif

bool sensor_is_online() { return sensor_online; }
uint8_t sensor_address() { return sensor_addr; }

// Any task: the main loop's last reading (0 while offline).
float sensor_get_temp() { return sensor_online ? cached_t.load() : 0.0f; }
float sensor_get_humidity() { return sensor_online ? cached_h.load() : 0.0f; }
float sensor_get_pressure() { return sensor_online ? cached_p.load() : 0.0f; }
