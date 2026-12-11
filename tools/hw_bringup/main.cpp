// QRPickle v0.4 bring-up test (env hwtest): checks each add-on module and prints one line per check,
//   HWTEST <name> PASS|FAIL|SKIP <detail>
// then "HWTEST done pass=N fail=N skip=N". Pins and I2C addresses come from
// hardware/v0.4/generated/hw_pins.h (generated from station.yaml), so this test and the wiring
// diagram can't disagree. A module that isn't fitted yet reports SKIP, so the same build works on
// the bare CYD today and as the arrival test while the modules are added.
//
// Flash: pio run -e hwtest -t upload; read: pio device monitor. Uses QRPickle's partition table, so
// settings (NVS) and LittleFS survive; flash the cyd build again afterwards.
#include <Adafruit_BME280.h>
#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>

#include "hw_pins.h"

static int n_pass, n_fail, n_skip;

// The GPS prints its version lines ($GxTXT) once, at power-up: listen from the start of setup()
// (found in Wokwi, 2026-11-12); pump_gps() then reads it all the time, also between runs.
static HardwareSerial gps(2);

static void report(const char *name, const char *verdict, const String &detail) {
    Serial.printf("HWTEST %s %s %s\r\n", name, verdict, detail.c_str());
    if (verdict[0] == 'P') n_pass++;
    else if (verdict[0] == 'F') n_fail++;
    else n_skip++;
}

static bool present(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

static bool read_regs(uint8_t addr, uint8_t reg, uint8_t *buf, size_t n) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(addr, (uint8_t)n) != n) return false;
    for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
    return true;
}

static void check_i2c_scan() {
    const uint8_t expected[] = {HW_ADDR_INA219, HW_ADDR_DS3231, HW_ADDR_AT24C32, HW_ADDR_BME280_A, HW_ADDR_BME280_B};
    String found, unexpected;
    for (uint8_t a = 1; a < 127; a++) {
        if (!present(a)) continue;
        found += String(" 0x") + String(a, HEX);
        bool known = false;
        for (uint8_t e : expected) known |= (a == e);
        if (!known) unexpected += String(" 0x") + String(a, HEX);
    }
    if (unexpected.length()) report("i2c_scan", "FAIL", "unexpected:" + unexpected + " (found:" + found + ")");
    else report("i2c_scan", "PASS", found.length() ? "found:" + found : "found: none");
}

static void check_bme280() {
    uint8_t addr = present(HW_ADDR_BME280_A) ? HW_ADDR_BME280_A : HW_ADDR_BME280_B;
    if (!present(addr)) return report("bme280", "SKIP", "not on the bus");
    uint8_t id = 0;
    read_regs(addr, 0xD0, &id, 1);
    if (id != 0x60) return report("bme280", "FAIL", String("chip id 0x") + String(id, HEX) + " (0x60 = BME280, 0x58 = BMP280)");
    Adafruit_BME280 bme;
    if (!bme.begin(addr, &Wire)) return report("bme280", "FAIL", "library init failed");
    float t = bme.readTemperature(), h = bme.readHumidity(), p = bme.readPressure() / 100.0f;
    bool ok = t > -20 && t < 60 && h > 0 && h <= 100 && p > 700 && p < 1100;
    report("bme280", ok ? "PASS" : "FAIL", String(t, 1) + " C " + String(h, 0) + " % " + String(p, 0) + " hPa");
}

static uint8_t bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

static uint8_t to_bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

// Sets the DS3231 to the time this firmware was built (local time of the build machine) and clears the
// oscillator-stopped flag, so the power-off test has a known starting point. Only when the flag says
// the time was lost (first power-up, or the coin cell ran out); QRPickle sets the real time later.
static bool set_rtc_from_build_time() {
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char mon[4] = {0};
    int day, year, hh, mm, ss;
    if (sscanf(__DATE__, "%3s %d %d", mon, &day, &year) != 3 || sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss) != 3)
        return false;
    const char* m = strstr(months, mon);
    if (!m) return false;
    int month = (int)(m - months) / 3 + 1;
    const uint8_t regs[] = {0x00, to_bcd(ss), to_bcd(mm), to_bcd(hh), 1, to_bcd(day), to_bcd(month), to_bcd(year % 100)};
    Wire.beginTransmission(HW_ADDR_DS3231);
    Wire.write(regs, sizeof regs);
    if (Wire.endTransmission() != 0) return false;
    uint8_t status = 0;
    if (!read_regs(HW_ADDR_DS3231, 0x0F, &status, 1)) return false;
    Wire.beginTransmission(HW_ADDR_DS3231);
    Wire.write(0x0F);
    Wire.write(status & 0x7F);  // clear OSF
    return Wire.endTransmission() == 0;
}

static void check_rtc() {
    if (!present(HW_ADDR_DS3231)) return report("rtc", "SKIP", "not on the bus");
    uint8_t status = 0;
    if (!read_regs(HW_ADDR_DS3231, 0x0F, &status, 1)) return report("rtc", "FAIL", "status read failed");
    String note;
    if (status & 0x80) {  // OSF: the time was lost
        if (!set_rtc_from_build_time()) return report("rtc", "FAIL", "time was lost and setting it failed");
        note = " (time was lost: set to the build time " __DATE__ " " __TIME__ ")";
    }
    uint8_t a[7], b[7];
    if (!read_regs(HW_ADDR_DS3231, 0x00, a, 7)) return report("rtc", "FAIL", "read failed");
    delay(2100);
    if (!read_regs(HW_ADDR_DS3231, 0x00, b, 7)) return report("rtc", "FAIL", "second read failed");
    int s1 = bcd(a[0] & 0x7F) + 60 * bcd(a[1]), s2 = bcd(b[0] & 0x7F) + 60 * bcd(b[1]);
    int dt = (s2 - s1 + 3600) % 3600;
    char when[40];
    snprintf(when, sizeof when, "20%02d-%02d-%02d %02d:%02d:%02d", bcd(b[6]), bcd(b[5] & 0x1F), bcd(b[4]),
             bcd(b[2] & 0x3F), bcd(b[1]), bcd(b[0] & 0x7F));
    report("rtc", (dt >= 1 && dt <= 3) ? "PASS" : "FAIL", String(when) + note + " advanced " + dt + " s in 2.1 s");
}

static void check_ina219() {
    if (!present(HW_ADDR_INA219)) return report("ina219", "SKIP", "not on the bus");
    uint8_t r[2];
    if (!read_regs(HW_ADDR_INA219, 0x02, r, 2)) return report("ina219", "FAIL", "read failed");
    uint16_t raw = (uint16_t)(r[0] << 8 | r[1]);
    float volts = (raw >> 3) * 0.004f;  // bus voltage register: 4 mV per bit (INA219 datasheet)
    bool ok = volts >= 3.0f && volts <= 4.25f;
    report("ina219", ok ? "PASS" : "FAIL", String(volts, 3) + " V (LiPo 3.0-4.25 V)");
}

static bool nmea_ok(const String &line) {
    int star = line.lastIndexOf('*');
    if (line.length() < 8 || line[0] != '$' || star < 0 || star + 3 > (int)line.length()) return false;
    uint8_t sum = 0;
    for (int i = 1; i < star; i++) sum ^= (uint8_t)line[i];
    return strtol(line.substring(star + 1, star + 3).c_str(), nullptr, 16) == sum;
}

// Read by pump_gps() all the time (also between runs), so the version lines the GPS sends once at
// power-up are printed when they arrive instead of being lost in a full receive buffer.
static String gps_line, gps_version, gps_fix;
static int gps_good, gps_bad;

static void pump_gps() {
    while (gps.available()) {
        char c = (char)gps.read();
        if (c != '\n') {
            if (gps_line.length() < 120) gps_line += c;
            continue;
        }
        gps_line.trim();
        if (nmea_ok(gps_line)) {
            gps_good++;
            if (gps_line.indexOf("TXT") == 3) {
                Serial.printf("HWTEST gps_txt %s\r\n", gps_line.c_str());
                // Of the version lines, keep the chip and firmware ones (e.g. "HW UBX-M8030").
                if ((gps_line.indexOf("HW ") > 0 || gps_line.indexOf("FWVER") > 0) && gps_version.length() < 200) {
                    gps_version += " " + gps_line.substring(gps_line.lastIndexOf(',') + 1, gps_line.indexOf('*'));
                    // Kept in NVS (own namespace): opening the serial monitor resets the CYD but not the
                    // GPS, which sends these lines only at its own power-up.
                    Preferences prefs;
                    if (prefs.begin("hwtest", false)) {
                        prefs.putString("gpsver", gps_version);
                        prefs.end();
                    }
                }
            }
            if (gps_line.indexOf("RMC") == 3) gps_fix = gps_line;
        } else if (gps_line.length()) {
            gps_bad++;
        }
        gps_line = "";
    }
}

static void check_gps() {
    gps_good = gps_bad = 0;
    gps_fix = "";
    uint32_t start = millis();
    while (millis() - start < 5000) {
        pump_gps();
        delay(5);
    }
    // No valid sentence: not fitted (an open IO35 can pick up noise that looks like bad sentences).
    if (gps_good == 0)
        return report("gps", "SKIP", "no valid NMEA on IO" + String(HW_GPS_RX_PIN) + " (" + String(gps_bad) + " noise lines)");
    String detail = String(gps_good) + " good / " + String(gps_bad) + " bad sentences";
    // RMC field 2 is the status: A = fix, V = no fix yet.
    if (gps_fix.length()) detail += gps_fix.indexOf(",A,") > 0 ? "; FIX: " + gps_fix : "; no fix yet";
    String version = gps_version, seen = "";
    if (!version.length()) {
        Preferences prefs;
        if (prefs.begin("hwtest", true)) {
            version = prefs.getString("gpsver", "");
            prefs.end();
        }
        seen = " (saved at an earlier GPS power-up)";
    }
    bool m8 = version.indexOf("M8") >= 0;
    if (version.length())
        detail += String("; version:") + version + seen + (m8 ? " (an M8 chip)" : " (NOT an M8 chip)");
    else
        detail += "; no version lines yet (sent only at GPS power-up: unplug the CYD's USB, plug it back in, "
                  "then open the monitor)";
    bool ok = gps_good > 0 && gps_bad <= gps_good / 10 && (version.length() == 0 || m8);
    report("gps", ok ? "PASS" : "FAIL", detail);
}

static void check_sd() {
    SPIClass spi(VSPI);
    spi.begin(HW_SD_SCK, HW_SD_MISO, HW_SD_MOSI, HW_SD_CS);
    if (!SD.begin(HW_SD_CS, spi)) {
        spi.end();
        return report("sd", "SKIP", "no card (or not readable)");
    }
    const char *path = "/hwtest.txt";
    File f = SD.open(path, FILE_WRITE);
    bool ok = f && f.print("qrpickle hwtest") > 0;
    if (f) f.close();
    f = SD.open(path);
    String back = f ? f.readString() : "";
    if (f) f.close();
    ok = ok && back == "qrpickle hwtest" && SD.remove(path);
    String detail = String((uint32_t)(SD.cardSize() / (1024 * 1024))) + " MB card, type " + String(SD.cardType());
    SD.end();
    spi.end();
    report("sd", ok ? "PASS" : "FAIL", detail + (ok ? ", write/read/delete ok" : ", write/read/delete failed"));
}

static void run_all() {
    n_pass = n_fail = n_skip = 0;
    Serial.print("HWTEST start\r\n");
    check_i2c_scan();
    check_bme280();
    check_rtc();
    check_ina219();
    check_gps();
    check_sd();
    Serial.printf("HWTEST done pass=%d fail=%d skip=%d\r\n", n_pass, n_fail, n_skip);
}

void setup() {
    gps.setRxBufferSize(4096);
    gps.begin(HW_GPS_BAUD, SERIAL_8N1, HW_GPS_RX_PIN, -1);  // receive only: the GPS's RX stays open
    Serial.begin(115200);
    delay(1500);
    Wire.begin(HW_I2C_SDA, HW_I2C_SCL);
    run_all();
}

void loop() {
    uint32_t start = millis();
    while (millis() - start < 20000) {  // repeat, so a monitor attached late still sees a full run
        pump_gps();
        delay(5);
    }
    run_all();
}
