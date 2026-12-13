#include "addons.h"
#include "../core/edition_gen.h"
#include "board.h"
#include <Arduino.h>
#include <Wire.h>

namespace hw {
    namespace addons {

        static uint8_t ina_addr = 0, rtc_addr = 0;

        // INA219 (TI SBOS448): registers are 16-bit, big-endian.
        constexpr uint8_t INA219 = 0x40, DS3231 = 0x68;
        constexpr uint8_t REG_CONFIG = 0x00, REG_SHUNT = 0x01, REG_BUS = 0x02;
        constexpr uint16_t POWER_ON_CONFIG = 0x399F;  // the INA219's reset value: tells it from others at 0x40 (HTU21D, Si7021)
        // 16 V bus range; PGA /8 (+-320 mV: 3.2 A through 0.1 ohm; the shunt sits in the battery's + lead, which carries
        // up to ~1 A discharging and up to ~1.65 A charging a flat cell: hardware/v0.4 sim ina_shunt; the shunt's 10 uV step
        // is the same at every PGA setting); 12-bit with 8 samples averaged for bus and shunt; shunt and bus continuous.
        constexpr uint16_t OUR_CONFIG = 0x1800 | 0x0580 | 0x0058 | 0x0007;
        constexpr uint16_t V040_CONFIG = 0x1000 | 0x0580 | 0x0058 | 0x0007;  // v0.4.0's PGA /4, after an update without power loss
        constexpr float SHUNT_OHM = 0.1f;

        [[maybe_unused]] static bool acks(uint8_t addr) {
            Wire.beginTransmission(addr);
            return Wire.endTransmission() == 0;
        }

        static bool read16(uint8_t addr, uint8_t reg, uint16_t& v) {
            Wire.beginTransmission(addr);
            Wire.write(reg);
            if (Wire.endTransmission(false) != 0) return false;
            if (Wire.requestFrom(addr, (uint8_t)2) != 2) return false;
            v = (uint16_t)(Wire.read() << 8);
            v |= (uint16_t)Wire.read();
            return true;
        }

        [[maybe_unused]] static bool write16(uint8_t addr, uint8_t reg, uint16_t v) {
            Wire.beginTransmission(addr);
            Wire.write(reg);
            Wire.write((uint8_t)(v >> 8));
            Wire.write((uint8_t)v);
            return Wire.endTransmission() == 0;
        }

        void probe() {
            const BoardDef& b = board::active();
            if (!board::selection().sensors_on || b.i2c_sda < 0 || b.i2c_scl < 0) return;  // sensor_init() left the bus off
            Wire.setTimeOut(20);  // ms: a stuck bus can't hold up the boot

            uint16_t cfg = 0;
            // Each part is probed only in an edition that has it (docs/features.toml): elsewhere it reads "not fitted".
#if QRP_HAS(BATTERY)
            // Configured only when it looks like an INA219: its reset value, or ours after a restart without power loss.
            if (acks(INA219) && read16(INA219, REG_CONFIG, cfg) &&
                (cfg == POWER_ON_CONFIG || cfg == OUR_CONFIG || cfg == V040_CONFIG) &&
                write16(INA219, REG_CONFIG, OUR_CONFIG))
                ina_addr = INA219;
#endif
#if QRP_HAS(RTC)
            if (acks(DS3231)) rtc_addr = DS3231;  // read only: the clock slice sets it (docs/TASKS.md)
#endif

            Serial.printf("[Addons] INA219 %s, DS3231 %s\n", ina_addr ? "found at 0x40" : "not fitted",
                          rtc_addr ? "found at 0x68" : "not fitted");
            if (!ina_addr && cfg) Serial.printf("[Addons] 0x40 answered with config 0x%04X: not an INA219, left alone\n", cfg);
        }

        uint8_t ina219_address() { return ina_addr; }
        uint8_t ds3231_address() { return rtc_addr; }

        bool ina219_read(float& volts, float& milliamps) {
            if (!ina_addr) return false;
            uint16_t bus = 0, shunt = 0;
            if (!read16(ina_addr, REG_BUS, bus) || !read16(ina_addr, REG_SHUNT, shunt)) return false;
            const float shunt_volts = (float)(int16_t)shunt * 0.00001f;  // signed, 10 uV each
            volts = (float)(bus >> 3) * 0.004f + shunt_volts;  // bus (bits 15-3, 4 mV each) is VIN-: add the shunt
            milliamps = shunt_volts * 1000.0f / SHUNT_OHM;
            return true;
        }

    }  // namespace addons
}  // namespace hw
