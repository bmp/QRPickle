#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "weather_types.h"
#include "../core/edition_gen.h"
#if QRP_HAS(WEATHER)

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
#else  // an edition without it: callers compile, nothing runs
namespace services {
    namespace weather_manager {
        inline void init() {}
        inline void update() {}
        inline void force_refresh() {}
        inline const CurrentWeather& get_current() {
            static const CurrentWeather none;
            return none;
        }
        inline const ForecastWeather& get_forecast() {
            static const ForecastWeather none;
            return none;
        }
        inline bool station_altitude_m(float&) { return false; }
        inline bool ground_elevation_m(float&) { return false; }
        inline const char* source_name() { return ""; }
    }  // namespace weather_manager
}  // namespace services
#endif  // QRP_HAS(WEATHER)
