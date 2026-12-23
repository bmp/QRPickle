#pragma once
// Display units and local time (issue #25). Host-safe: no Arduino, LVGL or config, so the
// native tests cover it. Readings stay metric everywhere else; only the text changes here.
// Callers pass the unit from config::get() (config::TEMP_* etc., 0 = metric); an unknown unit
// is shown as metric. Every fmt_* writes into buf (always NUL-terminated when len > 0) and
// returns the length written; NAN prints the offline form ("--°F", "-- inHg").
#include <stddef.h>
#include <stdint.h>
#include <time.h>

namespace units {

    // "21.5°C" / "70.7°F"; decimals 0 or 1.
    size_t fmt_temp(char* buf, size_t len, uint8_t unit, float celsius, uint8_t decimals);
    // "1013 hPa" / "29.92 inHg".
    size_t fmt_pres(char* buf, size_t len, uint8_t unit, float hpa);
    // "4.2 m/s" / "15 km/h" (never decimals) / "9.4 mph" / "8.2 kn".
    size_t fmt_wind(char* buf, size_t len, uint8_t unit, float mps, uint8_t decimals);
    // "12.3 km" / "7.6 mi".
    size_t fmt_dist(char* buf, size_t len, uint8_t unit, float km);
    // "14:05" / "2:05 PM", with seconds "14:05:33" / "2:05:33 PM"; h < 0 gives "--:--".
    size_t fmt_clock(char* buf, size_t len, bool h12, int h, int m, int s, bool with_seconds);

    // A value in the chosen unit, for labels with their own format (tables with the unit in a header).
    // The one place for the conversion factors; the fmt_* functions use them.
    float dist_in(uint8_t unit, float km);
    float temp_in(uint8_t unit, float celsius);
    float pres_in(uint8_t unit, float hpa);
    // Sea-level pressure (hPa) from station pressure, station altitude (m) and air temperature (C): the
    // barometric formula with the standard lapse rate. NAN in, NAN out.
    float sea_level_hpa(float station_hpa, float alt_m, float temp_c);
    float wind_in(uint8_t unit, float mps);

    const char* temp_unit(uint8_t unit);  // "°C" / "°F"
    const char* pres_unit(uint8_t unit);  // "hPa" / "inHg"
    const char* wind_unit(uint8_t unit);  // "m/s" / "km/h" / "mph" / "kn"
    const char* dist_unit(uint8_t unit);  // "km" / "mi"

    // UTC seconds plus the UTC offset in minutes (offset_min()) as a broken-down local time. False (out
    // untouched) when utc is 0, i.e. no time yet.
    bool utc_to_local(uint32_t utc, int16_t offset_min, struct tm* out);

    // When data was fetched (owner 2026-12-17, offline state): "as of 09:40" today, "as of Tue 09:40" in the last
    // week, "as of 12 Dec" before; "no data" for age UINT32_MAX; without a clock (now_utc 0) "5 min ago" / "3 h
    // ago". At most 19 characters.
    size_t fmt_as_of(char* buf, size_t len, uint32_t now_utc, uint32_t age_s, int16_t offset_min, bool h12);

    // The UTC offset in use, in minutes: the weather service's (auto_s seconds, summer time included) when the
    // automatic time zone is on and one has arrived (known), else the manual setting (config tz_offset_hh,
    // half-hours). An offset beyond -12..+14 hours from the service counts as not known.
    int16_t offset_min(bool tz_auto, bool known, int32_t auto_s, int8_t manual_half_hours);

}  // namespace units
