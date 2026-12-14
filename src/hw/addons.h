#pragma once
// v0.4's add-on parts on the module connector's I2C bus (the BME280's bus): the INA219 battery monitor and
// the DS3231 clock. Probed once at boot after sensor_init() (owner rule 2026-12-04: a safe probe, no pin driven
// beyond the bus the BME280 already uses, a time limit; hw/inventory lists the result). Main loop only (the bus
// has no lock; the BME280 is read there too).
#include <stdint.h>

namespace hw {
    namespace addons {
        void probe();  // after sensor_init(): needs Wire started; does nothing on boards whose connector is off

        uint8_t ina219_address();  // 0x40, or 0 when not fitted
        uint8_t ds3231_address();  // 0x68, or 0 when not fitted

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
    }  // namespace addons
}  // namespace hw
