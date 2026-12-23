#include "units.h"
#include <math.h>
#include <stdio.h>
#include "../config/config.h"  // the unit enums only (plain header, host-safe)

namespace units {

    namespace {
        using config::DIST_MI;
        using config::PRES_INHG;
        using config::TEMP_F;
        using config::WIND_KMH;
        using config::WIND_KN;
        using config::WIND_MPH;

        size_t finish(char* buf, size_t len, int n) {
            if (n < 0) {
                buf[0] = '\0';
                return 0;
            }
            return (size_t)n < len ? (size_t)n : len - 1;
        }

        // Rounded to `decimals`, without "-0" for values that round to zero.
        float rounded(float v, uint8_t decimals) {
            const float scale = decimals ? 10.0f : 1.0f;
            const float r = roundf(v * scale) / scale;
            return r == 0.0f ? 0.0f : r;
        }

        // "<value><sep><unit>", or "--<sep><unit>" when v is NAN.
        size_t number(char* buf, size_t len, float v, uint8_t decimals, const char* sep, const char* unit) {
            if (!buf || !len) return 0;
            if (isnan(v)) return finish(buf, len, snprintf(buf, len, "--%s%s", sep, unit));
            return finish(buf, len, snprintf(buf, len, "%.*f%s%s", decimals, (double)rounded(v, decimals), sep, unit));
        }
    }  // namespace

    const char* temp_unit(uint8_t unit) { return unit == TEMP_F ? "\xC2\xB0"
                                                                  "F"
                                                                : "\xC2\xB0"
                                                                  "C"; }
    const char* pres_unit(uint8_t unit) { return unit == PRES_INHG ? "inHg" : "hPa"; }
    const char* dist_unit(uint8_t unit) { return unit == DIST_MI ? "mi" : "km"; }
    const char* wind_unit(uint8_t unit) {
        switch (unit) {
            case WIND_KMH: return "km/h";
            case WIND_MPH: return "mph";
            case WIND_KN:  return "kn";
            default:       return "m/s";
        }
    }

    float temp_in(uint8_t unit, float c) { return unit == TEMP_F ? c * 9.0f / 5.0f + 32.0f : c; }
    float pres_in(uint8_t unit, float hpa) { return unit == PRES_INHG ? hpa * 0.029530f : hpa; }

    float sea_level_hpa(float station_hpa, float alt_m, float temp_c) {
        const float lapse = 0.0065f * alt_m;  // K over the height
        return station_hpa * powf(1.0f - lapse / (temp_c + lapse + 273.15f), -5.257f);
    }
    float wind_in(uint8_t unit, float mps) {
        switch (unit) {
            case WIND_KMH: return mps * 3.6f;
            case WIND_MPH: return mps * 2.23694f;
            case WIND_KN:  return mps * 1.94384f;
            default:       return mps;
        }
    }
    float dist_in(uint8_t unit, float km) { return unit == DIST_MI ? km * 0.621371f : km; }

    size_t fmt_temp(char* buf, size_t len, uint8_t unit, float c, uint8_t decimals) {
        return number(buf, len, temp_in(unit, c), decimals ? 1 : 0, "", temp_unit(unit));
    }

    size_t fmt_pres(char* buf, size_t len, uint8_t unit, float hpa) {
        if (unit == PRES_INHG) {
            if (!buf || !len) return 0;
            if (isnan(hpa)) return finish(buf, len, snprintf(buf, len, "-- inHg"));
            return finish(buf, len, snprintf(buf, len, "%.2f inHg", (double)pres_in(unit, hpa)));
        }
        return number(buf, len, hpa, 0, " ", "hPa");
    }

    size_t fmt_wind(char* buf, size_t len, uint8_t unit, float mps, uint8_t decimals) {
        if (unit == WIND_KMH) decimals = 0;  // km/h never with decimals
        return number(buf, len, wind_in(unit, mps), decimals ? 1 : 0, " ", wind_unit(unit));
    }

    size_t fmt_dist(char* buf, size_t len, uint8_t unit, float km) {
        return number(buf, len, dist_in(unit, km), 1, " ", dist_unit(unit));
    }

    size_t fmt_clock(char* buf, size_t len, bool h12, int h, int m, int s, bool with_seconds) {
        if (!buf || !len) return 0;
        if (h < 0) return finish(buf, len, snprintf(buf, len, "--:--"));
        if (!h12) {
            if (with_seconds) return finish(buf, len, snprintf(buf, len, "%02d:%02d:%02d", h, m, s));
            return finish(buf, len, snprintf(buf, len, "%02d:%02d", h, m));
        }
        const char* ampm = h < 12 ? "AM" : "PM";
        const int h12v = h % 12 == 0 ? 12 : h % 12;  // 00:xx is 12:xx AM, 12:xx is 12:xx PM
        if (with_seconds) return finish(buf, len, snprintf(buf, len, "%d:%02d:%02d %s", h12v, m, s, ampm));
        return finish(buf, len, snprintf(buf, len, "%d:%02d %s", h12v, m, ampm));
    }

    bool utc_to_local(uint32_t utc, int16_t offset_min, struct tm* out) {
        if (utc == 0 || !out) return false;
        const time_t local = (time_t)utc + (time_t)offset_min * 60;
        return gmtime_r(&local, out) != nullptr;
    }

    size_t fmt_as_of(char* buf, size_t len, uint32_t now_utc, uint32_t age_s, int16_t offset_min, bool h12) {
        if (!buf || !len) return 0;
        if (age_s == UINT32_MAX) return finish(buf, len, snprintf(buf, len, "no data"));
        struct tm now, then;
        if (age_s > now_utc || !utc_to_local(now_utc, offset_min, &now) ||
            !utc_to_local(now_utc - age_s, offset_min, &then)) {  // no clock: the age itself
            if (age_s < 120) return finish(buf, len, snprintf(buf, len, "just now"));
            if (age_s < 2 * 3600) return finish(buf, len, snprintf(buf, len, "%lu min ago", (unsigned long)(age_s / 60)));
            return finish(buf, len, snprintf(buf, len, "%lu h ago", (unsigned long)(age_s / 3600)));
        }
        static const char* const DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
        static const char* const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                             "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        char hhmm[12];
        fmt_clock(hhmm, sizeof(hhmm), h12, then.tm_hour, then.tm_min, 0, false);
        if (then.tm_year == now.tm_year && then.tm_yday == now.tm_yday)
            return finish(buf, len, snprintf(buf, len, "as of %s", hhmm));
        if (age_s < 6 * 86400) return finish(buf, len, snprintf(buf, len, "as of %s %s", DAYS[then.tm_wday], hhmm));
        return finish(buf, len, snprintf(buf, len, "as of %d %s", then.tm_mday, MONTHS[then.tm_mon]));
    }

    int16_t offset_min(bool tz_auto, bool known, int32_t auto_s, int8_t manual_half_hours) {
        if (tz_auto && known && auto_s >= -12 * 3600 && auto_s <= 14 * 3600) return (int16_t)(auto_s / 60);
        return (int16_t)(manual_half_hours * 30);
    }

}  // namespace units
