#include "addons.h"
#include "../core/edition_gen.h"
#include "board.h"
#include "battery_model.h"
#include "ds3231_clock.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <Wire.h>
#include <atomic>
#include <cmath>
#include <esp_timer.h>
#include <new>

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
            const int hi = Wire.read(), lo = Wire.read();
            if (hi < 0 || lo < 0) return false;
            v = (uint16_t)((hi << 8) | lo);
            return true;
        }

        [[maybe_unused]] static bool write16(uint8_t addr, uint8_t reg, uint16_t v) {
            Wire.beginTransmission(addr);
            Wire.write(reg);
            Wire.write((uint8_t)(v >> 8));
            Wire.write((uint8_t)v);
            return Wire.endTransmission() == 0;
        }

        // The battery's history and trend (the Battery page): written by update() on the main loop, read by the web
        // server's task, both under `bat_lock`.
        static battery::History history;
        static battery::Tracker* tracker = nullptr;
        static SemaphoreHandle_t bat_lock = nullptr;

        // Battery history uses monotonic seconds; millis() wraps after about 49.7 days.
        static uint32_t battery_uptime_s() { return (uint32_t)(esp_timer_get_time() / 1000000LL); }

        static void battery_begin() {
            auto* buf = static_cast<battery::History::Slot*>(malloc(battery::History::BYTES));
            tracker = new (std::nothrow) battery::Tracker();
            bat_lock = xSemaphoreCreateMutex();
            if (!buf || !tracker || !bat_lock) {  // no history: the page shows the reading only
                free(buf);
                delete tracker;
                tracker = nullptr;
                if (bat_lock) vSemaphoreDelete(bat_lock);
                bat_lock = nullptr;
                Serial.println("[Addons] battery history: out of memory");
                return;
            }
            history.attach(buf);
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

            if (ina_addr) battery_begin();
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
            if (!battery::ina219_plausible(bus, (int16_t)shunt)) return false;  // a bad sample: the next one in 2 s
            const float shunt_volts = (float)(int16_t)shunt * 0.00001f;  // signed, 10 uV each
            volts = (float)(bus >> 3) * 0.004f + shunt_volts;  // bus (bits 15-3, 4 mV each) is VIN-: add the shunt
            milliamps = shunt_volts * 1000.0f / SHUNT_OHM;
            return true;
        }

        static bool ds3231_read(uint8_t reg, uint8_t* out, size_t count) {
            if (!rtc_addr || !out || !count || count > 7) return false;
            Wire.beginTransmission(rtc_addr);
            Wire.write(reg);
            if (Wire.endTransmission(false) != 0) return false;
            if (Wire.requestFrom(rtc_addr, (uint8_t)count) != count) return false;
            for (size_t i = 0; i < count; ++i) {
                const int b = Wire.read();
                if (b < 0) return false;
                out[i] = (uint8_t)b;
            }
            return true;
        }

        static bool ds3231_write(uint8_t reg, const uint8_t* data, size_t count) {
            if (!rtc_addr || !data || !count || count > 7) return false;
            Wire.beginTransmission(rtc_addr);
            Wire.write(reg);
            for (size_t i = 0; i < count; ++i) Wire.write(data[i]);
            return Wire.endTransmission() == 0;
        }

        bool ds3231_read_utc(uint32_t& epoch) {
            uint8_t registers[7], status;
            if (!ds3231_read(0x00, registers, sizeof(registers)) || !ds3231_read(0x0F, &status, 1)) return false;
            return ds3231_clock::decode(registers, status, epoch);
        }

        bool ds3231_write_utc(uint32_t epoch) {
            uint8_t registers[7], status;
            if (!ds3231_clock::encode(epoch, registers) || !ds3231_read(0x0F, &status, 1)) return false;
            if (!ds3231_write(0x00, registers, sizeof(registers))) return false;
            status &= (uint8_t)~ds3231_clock::OSCILLATOR_STOPPED;
            return ds3231_write(0x0F, &status, 1);
        }

        // The last reading, for other tasks, in one atomic word so volts and current always come from the same
        // reading: millivolts in the upper 16 bits (the bus reads up to 32 V), tenths of a mA as int16 in the lower
        // (+-320 mV over 0.1 ohm at PGA /8 = +-3200 mA). Not a 64-bit atomic: not lock-free on the ESP32.
        static std::atomic<uint32_t> last_packed{0};
        static std::atomic<uint32_t> last_at_ms{0};  // when it was read; 0: no reading yet
        static std::atomic<bool> open_input{false};  // the last sample read no battery

        void update() {
            static uint32_t next_ms = 0;
            if (!ina_addr || (int32_t)(millis() - next_ms) < 0) return;
            next_ms = millis() + 2000;
            float v, ma;
            if (!ina219_read(v, ma)) {  // not answering (or a bad sample): "no reading", not "not connected"
                open_input.store(false, std::memory_order_relaxed);
                return;
            }
            const bool open = !battery::reads_battery(v);
            open_input.store(open, std::memory_order_relaxed);
            if (open) {  // noise from the open terminal: no reading, no history, no low-battery step-up
                last_at_ms.store(0, std::memory_order_release);
                return;
            }
            const long mv = constrain(lroundf(v * 1000.0f), 0L, 65535L);
            const long ma10 = constrain(lroundf(ma * 10.0f), -32768L, 32767L);
            last_packed.store(((uint32_t)mv << 16) | (uint16_t)(int16_t)ma10, std::memory_order_relaxed);
            const uint32_t now_ms = millis();
            last_at_ms.store(now_ms ? now_ms : 1u, std::memory_order_release);  // never 0 once read
            if (bat_lock && xSemaphoreTake(bat_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                const uint32_t now_s = battery_uptime_s();
                history.add(now_s, v, ma);
                tracker->add(now_s, battery::rest_volts(v, ma));  // time left and lowest at rest, like the percent
                xSemaphoreGive(bat_lock);
            }
        }

        bool battery_view(BatteryView& out, battery::History::Slot* slots) {
            out = BatteryView{};
            out.fitted = ina_addr != 0;
            uint32_t age_ms;
            out.now = ina219_last(out.v, out.ma, age_ms);
            if (out.now) out.percent = battery::percent_under_load(out.v, out.ma);
            if (!out.fitted || !bat_lock || !tracker || !history.ready() || !slots) return false;
            if (xSemaphoreTake(bat_lock, pdMS_TO_TICKS(200)) != pdTRUE) return false;
            const uint32_t now_s = battery_uptime_s();
            out.minutes_left = tracker->minutes_left(out.now);
            out.have_lowest = tracker->has_reading();
            out.lowest_v = tracker->lowest_volts();
            out.lowest_ago_s = now_s - tracker->lowest_at_s();
            history.totals(out.used_mah, out.charged_mah);
            out.newest_age_s = history.newest_age_s(now_s);
            out.count = (uint16_t)history.count();
            for (size_t k = 0; k < history.count(); k++) slots[k] = history.at(k);
            xSemaphoreGive(bat_lock);
            return true;
        }

        void battery_reset_lowest() {
            if (!bat_lock || !tracker || !history.ready() || xSemaphoreTake(bat_lock, pdMS_TO_TICKS(200)) != pdTRUE)
                return;
            tracker->reset_lowest(battery_uptime_s());
            xSemaphoreGive(bat_lock);
        }

        bool battery_open() { return ina_addr && open_input.load(std::memory_order_relaxed); }

        bool ina219_last(float& volts, float& milliamps, uint32_t& age_ms) {
            const uint32_t at = last_at_ms.load(std::memory_order_acquire);
            if (!at) return false;
            const uint32_t packed = last_packed.load(std::memory_order_relaxed);
            volts = (packed >> 16) / 1000.0f;
            milliamps = (int16_t)(packed & 0xFFFF) / 10.0f;
            const uint32_t d = millis() - at;
            age_ms = (int32_t)d < 0 ? 0 : d;  // read in the same millisecond as the store: 0, not a wrap
            return age_ms <= STALE_MS;  // the INA219 stopped answering: no reading rather than an old one
        }

    }  // namespace addons
}  // namespace hw
