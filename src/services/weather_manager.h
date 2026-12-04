#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "weather_types.h"

namespace services {
    namespace weather_manager {

        void init();
        void update();
        void force_refresh();
        const CurrentWeather& get_current();
        const ForecastWeather& get_forecast();
        // The station's altitude in metres: the Altitude setting when entered, else Open-Meteo's ground elevation
        // for the station's position once it has arrived; false when neither is known.
        bool station_altitude_m(float& out);
        // Open-Meteo's ground elevation for the station's position, once a reply has given one.
        bool ground_elevation_m(float& out);
        // The weather service in use, for the screens' source line ("Open-Meteo" / "OpenWeather").
        const char* source_name();
    }
}