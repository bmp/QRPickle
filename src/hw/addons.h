#pragma once
// v0.4's add-on parts on the module connector's I2C bus (the BME280's bus): the INA219 battery monitor and
// the DS3231 clock. Probed once at boot after sensor_init() (owner rule 2026-12-04: a safe probe, no pin driven
// beyond the bus the BME280 already uses, a time limit; hw/inventory lists the result). Main loop only: the bus
// is shared with the BME280, which is read there too (TwoWire's receive buffer isn't safe across tasks).
#include <stdint.h>
#include "battery_history.h"

namespace hw {
    namespace addons {
        void probe();  // after sensor_init(): needs Wire started; does nothing on boards whose connector is off

        uint8_t ina219_address();  // 0x40, or 0 when not fitted
        uint8_t ds3231_address();  // 0x68, or 0 when not fitted

        // DS3231 calendar access; main-loop only, like the rest of this shared I2C bus.
        // A read fails for invalid BCD/calendar data or when the oscillator-stop flag is set.
        bool ds3231_read_utc(uint32_t& epoch);
        bool ds3231_write_utc(uint32_t epoch);

        // The INA219 sits in the battery's + lead (VIN+ on the battery, VIN- on the charger): volts at VIN+ (the
        // battery: bus voltage plus the shunt's drop) and the current through its 0.1 ohm shunt, positive while the
        // battery discharges (VIN+ -> VIN-), negative while it charges.
        // False when not fitted or the read failed.
        bool ina219_read(float& volts, float& milliamps);

        void update();  // main loop: reads the INA219 every 2 s and keeps the result for other tasks
        // The last reading update() took (any task: /api/status, the System screen); false before the first and
        // when it is older than STALE_MS (the INA219 stopped answering).
        constexpr uint32_t STALE_MS = 6000;
        bool ina219_last(float& volts, float& milliamps, uint32_t& age_ms);
        // True while the INA219 answers but reads no battery (under battery::MIN_REAL_VOLTS): ina219_last() then has
        // no reading, so nothing counts it as an empty battery.
        bool battery_open();

        // The web console's Battery page (any task; history copied under a lock). `fitted` means the INA219 was
        // detected; the current reading remains available if history allocation or copying is unavailable.
        struct BatteryView {
            bool fitted = false;  // INA219 found
            bool now = false;  // a fresh reading (v, ma)
            float v = 0, ma = 0;
            int percent = 0;
            int minutes_left = -1;  // -1: no estimate (stale reading, charging, too little trend)
            bool have_lowest = false;
            float lowest_v = 0;
            uint32_t lowest_ago_s = 0;
            float used_mah = 0, charged_mah = 0;  // over the history's slots
            uint32_t newest_age_s = 0;  // the newest slot's end, seconds ago
            uint16_t count = 0;  // slots copied, oldest first
        };
        // `slots` holds battery::History::SLOTS entries. Returns true when history was copied; on false, `fitted`
        // and `now` still describe the detected monitor and its fresh reading.
        bool battery_view(BatteryView& out, battery::History::Slot* slots);
        void battery_reset_lowest();  // any task
    }  // namespace addons
}  // namespace hw
