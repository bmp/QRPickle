#include "open_meteo.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace services {
    namespace open_meteo {

        namespace {
            // WMO code -> OpenWeather icon number and words (Open-Meteo's list, open-meteo.com/en/docs).
            struct Wmo {
                uint8_t code;
                const char* icon;
                const char* text;
            };
            // clang-format off
            const Wmo WMO[] = {
                {0, "01", "clear sky"},          {1, "02", "mainly clear"},       {2, "03", "partly cloudy"},
                {3, "04", "overcast"},           {45, "50", "fog"},               {48, "50", "rime fog"},
                {51, "09", "light drizzle"},     {53, "09", "drizzle"},           {55, "09", "dense drizzle"},
                {56, "09", "freezing drizzle"},  {57, "09", "freezing drizzle"},  {61, "10", "light rain"},
                {63, "10", "rain"},              {65, "10", "heavy rain"},        {66, "13", "freezing rain"},
                {67, "13", "freezing rain"},     {71, "13", "light snow"},        {73, "13", "snow"},
                {75, "13", "heavy snow"},        {77, "13", "snow grains"},       {80, "09", "light showers"},
                {81, "09", "showers"},           {82, "09", "violent showers"},   {85, "13", "snow showers"},
                {86, "13", "heavy snow showers"}, {95, "11", "thunderstorm"},     {96, "11", "thunderstorm with hail"},
                {99, "11", "thunderstorm with hail"},
            };
            // clang-format on
            const Wmo* find(int code) {
                for (const Wmo& w : WMO)
                    if (w.code == code) return &w;
                return nullptr;
            }
            constexpr int HOURS = 24, BLOCK_H = 3;  // 24 hours in the Forecast tab's eight 3-hour blocks
            constexpr int ASK_HOURS = HOURS + 3;  // the list can begin up to an hour back: room to start at now
        }  // namespace

        void wmo_icon(int code, bool day, char out[4]) {
            const Wmo* w = find(code);
            snprintf(out, 4, "%s%c", w ? w->icon : "01", day ? 'd' : 'n');
        }

        const char* wmo_text(int code) {
            const Wmo* w = find(code);
            return w ? w->text : "unknown";
        }

        size_t url(char* out, size_t n, float lat, float lon) {
            const int len = snprintf(out, n,
                                     "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
                                     "&current=temperature_2m,relative_humidity_2m,pressure_msl,wind_speed_10m,"
                                     "wind_direction_10m,cloud_cover,visibility,weather_code,is_day"
                                     "&hourly=temperature_2m,precipitation_probability,wind_speed_10m,weather_code,is_day"
                                     "&daily=sunrise,sunset&forecast_hours=%d&forecast_days=1"
                                     "&timezone=auto&timeformat=unixtime&wind_speed_unit=ms",
                                     lat, lon, ASK_HOURS);
            return len < 0 ? 0 : (size_t)len;
        }

        void filter(JsonDocument& f) {
            f["elevation"] = true;
            f["utc_offset_seconds"] = true;
            f["timezone"] = true;
            for (const char* k : {"time", "temperature_2m", "relative_humidity_2m", "pressure_msl", "wind_speed_10m",
                                  "wind_direction_10m", "cloud_cover", "visibility", "weather_code", "is_day"})
                f["current"][k] = true;
            for (const char* k : {"time", "temperature_2m", "precipitation_probability", "wind_speed_10m", "weather_code",
                                  "is_day"})
                f["hourly"][k] = true;
            f["daily"]["sunrise"] = true;
            f["daily"]["sunset"] = true;
        }

        bool parse(JsonVariantConst doc, weather_manager::CurrentWeather& cur, weather_manager::ForecastWeather& fc,
                   Extra& x) {
            cur.valid = false;
            fc.valid = false;
            JsonVariantConst c = doc["current"];
            if (!c["temperature_2m"].is<float>() || !c["time"].is<uint32_t>()) return false;

            cur.temp = c["temperature_2m"].as<float>();
            cur.humidity = (uint8_t)(c["relative_humidity_2m"] | 0);
            cur.pressure = c["pressure_msl"] | 0.0f;  // at sea level, like OpenWeather's
            cur.wind_speed = c["wind_speed_10m"] | 0.0f;
            cur.wind_deg = (uint16_t)(c["wind_direction_10m"] | 0);
            cur.clouds = (uint8_t)(c["cloud_cover"] | 0);
            const float vis = c["visibility"] | 0.0f;
            cur.visibility = vis <= 0.0f ? 0 : (vis >= 65535.0f ? 65535 : (uint16_t)lroundf(vis));
            const int code = c["weather_code"] | 0;
            snprintf(cur.description, sizeof(cur.description), "%s", wmo_text(code));
            wmo_icon(code, (c["is_day"] | 1) != 0, cur.icon);
            cur.dt = c["time"].as<uint32_t>();
            cur.sunrise = doc["daily"]["sunrise"][0] | 0u;
            cur.sunset = doc["daily"]["sunset"][0] | 0u;
            cur.valid = true;

            x.has_elevation = doc["elevation"].is<float>();
            x.elevation_m = doc["elevation"] | 0.0f;
            x.has_offset = doc["utc_offset_seconds"].is<int32_t>();
            x.utc_offset_s = doc["utc_offset_seconds"] | 0;
            snprintf(x.tz_name, sizeof(x.tz_name), "%s", doc["timezone"] | "");

            // Eight blocks from the hour the current report is in (the list can begin an hour earlier): the first
            // hour's time, temperature, wind and day/night, the highest rain chance and the worst weather (the
            // highest WMO code, roughly the worst: a storm in any of the three hours shows).
            JsonVariantConst h = doc["hourly"];
            JsonArrayConst t = h["time"].as<JsonArrayConst>();
            size_t start = 0;
            while (start < t.size() && (t[start] | 0u) + 3600u <= cur.dt) start++;
            if (t.size() < start + (size_t)HOURS) return true;  // the current weather alone
            for (int b = 0; b < HOURS / BLOCK_H; b++) {
                weather_manager::ForecastBlock& fb = fc.blocks[b];
                const int i0 = (int)start + b * BLOCK_H;
                fb.dt = t[i0] | 0u;
                fb.temp = h["temperature_2m"][i0] | 0.0f;
                fb.wind_speed = h["wind_speed_10m"][i0] | 0.0f;
                int worst = 0, pop = 0;
                fb.storm_dt = 0;
                for (int i = i0; i < i0 + BLOCK_H; i++) {
                    const int wc = h["weather_code"][i] | 0, pp = h["precipitation_probability"][i] | 0;
                    if (wc > worst) worst = wc;
                    if (pp > pop) pop = pp;
                    // The storm alert's time: the first thunderstorm hour, not the block's start (the first block
                    // starts with the current hour, so a storm two hours on would read "now").
                    if (!fb.storm_dt && wc >= 95) fb.storm_dt = t[i] | 0u;
                }
                fb.pop = (uint8_t)(pop < 0 ? 0 : (pop > 100 ? 100 : pop));
                wmo_icon(worst, (h["is_day"][i0] | 1) != 0, fb.icon);
            }
            fc.valid = true;
            return true;
        }

    }  // namespace open_meteo
}  // namespace services
