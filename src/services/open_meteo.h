#pragma once
// Open-Meteo (v0.3.5, the default weather service; no key): one request gives the current weather, 24 hours
// of forecast, sunrise/sunset, the ground elevation and the time zone of the station's position. Free for
// non-commercial use with the credit "Weather data by Open-Meteo.com" (CC BY 4.0, open-meteo.com/en/licence).
// The WMO weather codes it sends are mapped onto the OpenWeather icon names the screens, images and the
// thunderstorm alert already use ("11d" = thunderstorm). Host-safe (test/test_parsers/open_meteo_tests.h).
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>
#include "weather_types.h"

namespace services {
    namespace open_meteo {

        constexpr const char* NAME = "Open-Meteo";

        // What else the reply says about the station's position.
        struct Extra {
            bool has_elevation = false;
            float elevation_m = 0.0f;  // ground height of the forecast point (station altitude when not entered)
            bool has_offset = false;
            int32_t utc_offset_s = 0;  // the local time zone's offset now (summer time included)
            char tz_name[40] = "";  // e.g. "Asia/Kolkata"
        };

        // The request for a position (lat/lon in degrees) into out; 401 characters at most (-12.3456, -123.4567).
        constexpr size_t URL_MAX = 416;
        size_t url(char* out, size_t n, float lat, float lon);
        // Only the fields parse() reads (ArduinoJson filter: the units sections are left out).
        void filter(JsonDocument& f);
        // From the filtered reply; false (cur and fc left invalid) when the current weather is missing.
        bool parse(JsonVariantConst doc, weather_manager::CurrentWeather& cur, weather_manager::ForecastWeather& fc,
                   Extra& x);

        // A WMO weather code as an OpenWeather icon name ("01d".."50n") into out[4], and as words.
        void wmo_icon(int code, bool day, char out[4]);
        const char* wmo_text(int code);

    }  // namespace open_meteo
}  // namespace services
