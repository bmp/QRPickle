#pragma once
// The weather the screens show, whichever service it came from (Open-Meteo or OpenWeather; weather_manager).
// Host-safe (test/test_parsers).
#include <stdint.h>

namespace services {
    namespace weather_manager {

        struct CurrentWeather {
            bool valid = false;
            float temp = 0.0f;
            uint8_t humidity = 0;
            float pressure = 0.0f;
            float wind_speed = 0.0f;
            uint16_t wind_deg = 0;
            uint8_t clouds = 0;
            uint16_t visibility = 0;
            char description[32] = "";
            char icon[4] = "";
            char location[32] = "";
            uint32_t sunrise = 0;
            uint32_t sunset = 0;
            uint32_t dt = 0;  // when the report was made (UTC; the thunderstorm alert ignores old ones)
        };

        struct ForecastBlock {
            uint32_t dt = 0;
            float temp = 0.0f;
            uint8_t pop = 0;
            float wind_speed = 0.0f;  // Added wind speed extraction for Forecast tab
            char icon[4] = "";
            uint32_t storm_dt = 0;  // Open-Meteo: the first hour with a thunderstorm (the alert's time); 0 = dt
        };

        struct ForecastWeather {
            bool valid = false;
            ForecastBlock blocks[8];
        };

    }  // namespace weather_manager
}  // namespace services
