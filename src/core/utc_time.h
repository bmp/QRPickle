#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace core {
    namespace utc_time {

        struct Fields {
            int year = 0;
            int month = 0;
            int day = 0;
            int hour = 0;
            int minute = 0;
            int second = 0;
        };

        inline bool leap_year(int year) {
            return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        }

        inline bool valid(const Fields& f, bool allow_leap_second = false) {
            if (f.year < 2000 || f.year > 2099 || f.month < 1 || f.month > 12 || f.hour < 0 || f.hour > 23 ||
                f.minute < 0 || f.minute > 59 || f.second < 0 || f.second > (allow_leap_second ? 60 : 59))
                return false;
            static constexpr uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
            const int max_day = days[f.month - 1] + (f.month == 2 && leap_year(f.year) ? 1 : 0);
            return f.day >= 1 && f.day <= max_day;
        }

        inline int64_t days_from_civil(int year, unsigned month, unsigned day) {
            year -= month <= 2;
            const int era = (year >= 0 ? year : year - 399) / 400;
            const unsigned year_of_era = (unsigned)(year - era * 400);
            const unsigned adjusted_month = (unsigned)((int)month + (month > 2 ? -3 : 9));
            const unsigned day_of_year = (153 * adjusted_month + 2) / 5 + day - 1;
            const unsigned day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
            return (int64_t)era * 146097 + day_of_era - 719468;
        }

        inline bool to_epoch(const Fields& f, uint32_t& epoch, bool allow_leap_second = false) {
            if (!valid(f, allow_leap_second)) return false;
            const int64_t seconds = days_from_civil(f.year, (unsigned)f.month, (unsigned)f.day) * 86400 +
                                    f.hour * 3600 + f.minute * 60 + f.second;
            if (seconds < 0 || seconds > UINT32_MAX) return false;
            epoch = (uint32_t)seconds;
            return true;
        }

        inline bool from_epoch(uint32_t epoch, Fields& out) {
            int64_t days = epoch / 86400;
            int64_t rem = epoch % 86400;
            const int64_t z = days + 719468;
            const int era = (int)(z / 146097);
            const unsigned day_of_era = (unsigned)(z - (int64_t)era * 146097);
            const unsigned year_of_era =
                (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
            int year = (int)year_of_era + era * 400;
            const unsigned day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
            const unsigned month_part = (5 * day_of_year + 2) / 153;
            const unsigned day = day_of_year - (153 * month_part + 2) / 5 + 1;
            const unsigned month = (unsigned)((int)month_part + (month_part < 10 ? 3 : -9));
            year += month <= 2;
            Fields f{year, (int)month, (int)day, (int)(rem / 3600), (int)(rem / 60 % 60), (int)(rem % 60)};
            if (!valid(f)) return false;
            out = f;
            return true;
        }

        inline bool digits(const char* text, size_t len, unsigned& value) {
            if (!text || !len) return false;
            value = 0;
            for (size_t i = 0; i < len; ++i) {
                if (text[i] < '0' || text[i] > '9') return false;
                value = value * 10 + (unsigned)(text[i] - '0');
            }
            return true;
        }

        // NMEA RMC uses hhmmss[.fraction] and ddmmyy; years 80-99 map to 1980-1999
        // and are rejected by the supported clock range.
        inline bool parse_rmc(const char* time, size_t time_len, const char* date, size_t date_len, uint32_t& epoch) {
            if (!time || time_len < 6 || date_len != 6) return false;
            if (time_len > 6) {
                if (time[6] != '.' || time_len == 7) return false;
                for (size_t i = 7; i < time_len; ++i)
                    if (time[i] < '0' || time[i] > '9') return false;
            }
            unsigned hh, mm, ss, dd, mo, yy;
            if (!digits(time, 2, hh) || !digits(time + 2, 2, mm) || !digits(time + 4, 2, ss) ||
                !digits(date, 2, dd) || !digits(date + 2, 2, mo) || !digits(date + 4, 2, yy))
                return false;
            if (ss > 59) return false;  // don't promote an unannounced/invalid leap-second value
            const int year = yy < 80 ? 2000 + (int)yy : 1900 + (int)yy;
            const Fields f{year, (int)mo, (int)dd, (int)hh, (int)mm, (int)ss};
            return to_epoch(f, epoch, true);
        }

        inline bool format_iso8601(uint32_t epoch, char* out, size_t len) {
            if (!out || !len) return false;
            Fields f;
            if (!from_epoch(epoch, f)) {
                out[0] = '\0';
                return false;
            }
            snprintf(out, len, "%04d-%02d-%02d %02d:%02d:%02dZ",
                     f.year, f.month, f.day, f.hour, f.minute, f.second);
            return true;
        }

    }  // namespace utc_time
}  // namespace core
