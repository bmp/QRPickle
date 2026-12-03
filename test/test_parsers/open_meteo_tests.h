#pragma once
// Open-Meteo (v0.3.5): the reply to weather_manager's request, a real one for the factory location (Bengaluru,
// 2026-12-03, 27 hours asked for), and the WMO weather codes mapped onto the icons the screens and the storm alert use.
#include <unity.h>
#include <ArduinoJson.h>
#include <string.h>
#include <string>
#include "../../src/services/open_meteo.h"
#include "../../src/services/open_meteo.cpp"

namespace om_test {
    static const char* REPLY = R"JSON({"latitude":12.970123,"longitude":77.56364,"generationtime_ms":0.28574466705322266,"utc_offset_seconds":19800,"timezone":"Asia/Kolkata","timezone_abbreviation":"GMT+5:30","elevation":914.0,"current_units":{"time":"unixtime","interval":"seconds","temperature_2m":"\u00b0C","relative_humidity_2m":"%","pressure_msl":"hPa","wind_speed_10m":"m/s","wind_direction_10m":"\u00b0","cloud_cover":"%","visibility":"m","weather_code":"wmo code","is_day":""},"current":{"time":1796317200,"interval":900,"temperature_2m":20.5,"relative_humidity_2m":82,"pressure_msl":1019.1,"wind_speed_10m":3.56,"wind_direction_10m":86,"cloud_cover":9,"visibility":12180.0,"weather_code":0,"is_day":0},"hourly_units":{"time":"unixtime","temperature_2m":"\u00b0C","precipitation_probability":"%","wind_speed_10m":"m/s","weather_code":"wmo code","is_day":""},"hourly":{"time":[1796315400,1796319000,1796322600,1796326200,1796329800,1796333400,1796337000,1796340600,1796344200,1796347800,1796351400,1796355000,1796358600,1796362200,1796365800,1796369400,1796373000,1796376600,1796380200,1796383800,1796387400,1796391000,1796394600,1796398200,1796401800,1796405400,1796409000],"temperature_2m":[20.5,19.6,19.1,19.8,19.2,18.5,18.1,18.0,17.7,18.4,20.1,22.7,25.0,26.7,27.7,28.0,27.8,27.2,26.4,25.7,24.7,23.4,22.4,21.5,20.6,19.7,19.0],"precipitation_probability":[0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0],"wind_speed_10m":[3.56,3.62,3.52,3.89,3.12,2.72,2.65,2.76,2.51,3.13,3.15,2.95,3.26,3.62,3.7,3.75,3.75,3.6,3.25,3.15,2.96,3.18,3.23,2.92,3.12,2.9,2.73],"weather_code":[0,2,3,3,3,3,3,3,3,3,2,2,3,3,3,3,3,3,3,2,0,0,0,1,1,1,0],"is_day":[0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,0,0,0]},"daily_units":{"time":"unixtime","sunrise":"unixtime","sunset":"unixtime"},"daily":{"time":[1796236200],"sunrise":[1796259429],"sunset":[1796300508]}})JSON";

    static bool parse(const char* json, services::weather_manager::CurrentWeather& cur,
                      services::weather_manager::ForecastWeather& fc, services::open_meteo::Extra& x) {
        JsonDocument filter, doc;
        services::open_meteo::filter(filter);
        if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) return false;
        return services::open_meteo::parse(doc.as<JsonVariantConst>(), cur, fc, x);
    }
}  // namespace om_test

static void test_open_meteo_current() {
    services::weather_manager::CurrentWeather cur;
    services::weather_manager::ForecastWeather fc;
    services::open_meteo::Extra x;
    TEST_ASSERT_TRUE(om_test::parse(om_test::REPLY, cur, fc, x));
    TEST_ASSERT_TRUE(cur.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.5f, cur.temp);
    TEST_ASSERT_EQUAL_UINT8(82, cur.humidity);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1019.1f, cur.pressure);  // at sea level, like OpenWeather's
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3.56f, cur.wind_speed);
    TEST_ASSERT_EQUAL_UINT16(86, cur.wind_deg);
    TEST_ASSERT_EQUAL_UINT8(9, cur.clouds);
    TEST_ASSERT_EQUAL_UINT16(12180, cur.visibility);
    TEST_ASSERT_EQUAL_STRING("clear sky", cur.description);
    TEST_ASSERT_EQUAL_STRING("01n", cur.icon);  // is_day 0
    TEST_ASSERT_EQUAL_UINT32(1796317200u, cur.dt);
    TEST_ASSERT_EQUAL_UINT32(1796259429u, cur.sunrise);
    TEST_ASSERT_EQUAL_UINT32(1796300508u, cur.sunset);
    TEST_ASSERT_TRUE(x.has_elevation);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 914.0f, x.elevation_m);
    TEST_ASSERT_TRUE(x.has_offset);
    TEST_ASSERT_EQUAL_INT32(19800, x.utc_offset_s);
    TEST_ASSERT_EQUAL_STRING("Asia/Kolkata", x.tz_name);
}

// 24 hours in eight 3-hour blocks (the Forecast tab's slots): the first hour's time, temperature and wind,
// the highest rain chance and the worst weather of the three hours.
static void test_open_meteo_forecast_blocks() {
    services::weather_manager::CurrentWeather cur;
    services::weather_manager::ForecastWeather fc;
    services::open_meteo::Extra x;
    TEST_ASSERT_TRUE(om_test::parse(om_test::REPLY, cur, fc, x));
    TEST_ASSERT_TRUE(fc.valid);
    TEST_ASSERT_EQUAL_UINT32(1796315400u, fc.blocks[0].dt);  // the hour the current report is in
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.5f, fc.blocks[0].temp);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3.56f, fc.blocks[0].wind_speed);
    TEST_ASSERT_EQUAL_STRING("04n", fc.blocks[0].icon);  // codes 0, 2, 3 at night: overcast
    TEST_ASSERT_EQUAL_UINT32(1796315400u + 7 * 3 * 3600u, fc.blocks[7].dt);
    TEST_ASSERT_EQUAL_STRING("02n", fc.blocks[7].icon);  // 0, 0, 1
    TEST_ASSERT_EQUAL_STRING("04d", fc.blocks[4].icon);  // hours 12-14: 3, 3, 3 by day
}

// The hourly list can begin an hour before the current report (seen 2026-12-03: 21:00 at 22:31): the blocks
// start at the hour the report is in, never in the past.
static void test_open_meteo_forecast_starts_now() {
    std::string json = om_test::REPLY;
    const std::string cur = "\"current\":{\"time\":1796317200";
    TEST_ASSERT_TRUE(json.find(cur) != std::string::npos);
    json.replace(json.find(cur), cur.size(), "\"current\":{\"time\":1796320800");  // an hour later
    services::weather_manager::CurrentWeather c;
    services::weather_manager::ForecastWeather fc;
    services::open_meteo::Extra x;
    TEST_ASSERT_TRUE(om_test::parse(json.c_str(), c, fc, x));
    TEST_ASSERT_TRUE(fc.valid);
    TEST_ASSERT_EQUAL_UINT32(1796319000u, fc.blocks[0].dt);  // the second hour of the list
    TEST_ASSERT_EQUAL_UINT32(1796319000u + 7 * 3 * 3600u, fc.blocks[7].dt);
}

static void test_open_meteo_storm_and_rain_reach_the_block() {
    // A thunderstorm (95) in the second hour of block 1 and a 70 % rain chance in its third hour.
    std::string json = om_test::REPLY;
    const std::string wc = "\"weather_code\":[0,2,3,3,3,3", pp = "\"precipitation_probability\":[0,0,0,0,0,0";
    TEST_ASSERT_TRUE(json.find(wc) != std::string::npos && json.find(pp) != std::string::npos);
    json.replace(json.find(wc), wc.size(), "\"weather_code\":[0,2,3,3,95,3");
    json.replace(json.find(pp), pp.size(), "\"precipitation_probability\":[0,0,0,0,0,70");
    services::weather_manager::CurrentWeather cur;
    services::weather_manager::ForecastWeather fc;
    services::open_meteo::Extra x;
    TEST_ASSERT_TRUE(om_test::parse(json.c_str(), cur, fc, x));
    TEST_ASSERT_EQUAL_STRING("11n", fc.blocks[1].icon);  // the storm alert reads "11"
    TEST_ASSERT_EQUAL_UINT32(fc.blocks[1].dt + 3600, fc.blocks[1].storm_dt);  // the hour of the storm
    TEST_ASSERT_EQUAL_UINT32(0, fc.blocks[0].storm_dt);
    TEST_ASSERT_EQUAL_UINT8(70, fc.blocks[1].pop);
}

static void test_open_meteo_rejects_an_incomplete_reply() {
    services::weather_manager::CurrentWeather cur;
    services::weather_manager::ForecastWeather fc;
    services::open_meteo::Extra x;
    TEST_ASSERT_FALSE(om_test::parse("{\"error\":true,\"reason\":\"Latitude must be in range\"}", cur, fc, x));
    TEST_ASSERT_FALSE(cur.valid);
    TEST_ASSERT_FALSE(fc.valid);
    TEST_ASSERT_FALSE(om_test::parse("{\"current\":{\"time\":1796315400}}", cur, fc, x));  // no temperature
}

static void test_wmo_codes() {
    char icon[4];
    struct {
        int code;
        bool day;
        const char* icon;
        const char* text;
    } cases[] = {
        {0, true, "01d", "clear sky"}, {1, false, "02n", "mainly clear"}, {2, true, "03d", "partly cloudy"}, {3, true, "04d", "overcast"}, {45, true, "50d", "fog"}, {48, true, "50d", "rime fog"}, {51, true, "09d", "light drizzle"}, {57, true, "09d", "freezing drizzle"}, {61, true, "10d", "light rain"}, {65, false, "10n", "heavy rain"}, {66, true, "13d", "freezing rain"}, {73, true, "13d", "snow"}, {77, true, "13d", "snow grains"}, {80, true, "09d", "light showers"}, {82, true, "09d", "violent showers"}, {86, true, "13d", "heavy snow showers"}, {95, true, "11d", "thunderstorm"}, {99, false, "11n", "thunderstorm with hail"}, {42, true, "01d", "unknown"},  // not a WMO code Open-Meteo sends
    };
    for (const auto& c : cases) {
        services::open_meteo::wmo_icon(c.code, c.day, icon);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(c.icon, icon, c.text);
        TEST_ASSERT_EQUAL_STRING(c.text, services::open_meteo::wmo_text(c.code));
    }
}

static void test_open_meteo_url() {
    char url[services::open_meteo::URL_MAX];
    TEST_ASSERT_TRUE(services::open_meteo::url(url, sizeof(url), -89.9999f, -179.9999f) < sizeof(url));
    services::open_meteo::url(url, sizeof(url), 12.97f, 77.59f);
    TEST_ASSERT_NOT_NULL(strstr(url, "https://api.open-meteo.com/v1/forecast?latitude=12.9700&longitude=77.5900&"));
    TEST_ASSERT_NOT_NULL(strstr(url, "&timezone=auto&timeformat=unixtime&wind_speed_unit=ms"));
    TEST_ASSERT_TRUE(strlen(url) < sizeof(url) - 1);
}
