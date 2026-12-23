#pragma once

#include "../core/utc_time.h"
#include <stdint.h>

namespace hw {
    namespace ds3231_clock {

        constexpr uint8_t OSCILLATOR_STOPPED = 0x80;

        inline bool bcd(uint8_t raw, uint8_t max, uint8_t& value) {
            const uint8_t lo = raw & 0x0F, hi = raw >> 4;
            if (lo > 9 || hi > 9) return false;
            const uint8_t decoded = (uint8_t)(hi * 10 + lo);
            if (decoded > max) return false;
            value = decoded;
            return true;
        }

        inline bool decode(const uint8_t registers[7], uint8_t status, uint32_t& epoch) {
            if (!registers || (status & OSCILLATOR_STOPPED) || (registers[0] & 0x80) || (registers[1] & 0x80) ||
                (registers[2] & 0x80) || (registers[5] & 0x80))
                return false;
            uint8_t second, minute, hour, day, month, year;
            if (!bcd(registers[0] & 0x7F, 59, second) || !bcd(registers[1] & 0x7F, 59, minute) ||
                !bcd(registers[4] & 0x3F, 31, day) || !bcd(registers[5] & 0x1F, 12, month) ||
                !bcd(registers[6], 99, year) || day == 0 || month == 0)
                return false;
            if (registers[5] & 0x80) return false;  // century 1 is outside the supported 2000-2099 range

            if (registers[2] & 0x40) {  // 12-hour mode
                uint8_t hour12;
                if (!bcd(registers[2] & 0x1F, 12, hour12) || hour12 == 0) return false;
                hour = (uint8_t)(hour12 % 12 + ((registers[2] & 0x20) ? 12 : 0));
            } else if (!bcd(registers[2] & 0x3F, 23, hour)) {
                return false;
            }
            const core::utc_time::Fields fields{2000 + year, month, day, hour, minute, second};
            return core::utc_time::to_epoch(fields, epoch);
        }

        inline bool encode(uint32_t epoch, uint8_t registers[7]) {
            if (!registers) return false;
            core::utc_time::Fields fields;
            if (!core::utc_time::from_epoch(epoch, fields)) return false;
            const auto to_bcd = [](unsigned value) { return (uint8_t)(((value / 10) << 4) | (value % 10)); };
            const int64_t days = core::utc_time::days_from_civil(fields.year, (unsigned)fields.month, (unsigned)fields.day);
            registers[0] = to_bcd((unsigned)fields.second);
            registers[1] = to_bcd((unsigned)fields.minute);
            registers[2] = to_bcd((unsigned)fields.hour);
            registers[3] = to_bcd((unsigned)((days + 4) % 7 + 1));  // DS3231 weekday: Sunday = 1
            registers[4] = to_bcd((unsigned)fields.day);
            registers[5] = to_bcd((unsigned)fields.month);
            registers[6] = to_bcd((unsigned)(fields.year - 2000));
            return true;
        }

    }  // namespace ds3231_clock
}  // namespace hw
