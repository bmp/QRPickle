#pragma once
#include <unity.h>
#include "../../src/services/aprs_parse.h"
#include "../../src/services/aprs_parse.cpp"  // host-safe; compiled into this suite

inline void test_aprs_uncompressed_position() {
    float lat, lon; char t, s;
    TEST_ASSERT_TRUE(services::aprs::parse_uncompressed_latlon("!4903.50N/07201.75W-Test", lat, lon, t, s));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 49.0583f, lat);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -72.0292f, lon);
    TEST_ASSERT_EQUAL_CHAR('/', t);
    TEST_ASSERT_EQUAL_CHAR('-', s);
    TEST_ASSERT_TRUE(services::aprs::parse_uncompressed_latlon("=1258.  N/07735.  E>", lat, lon, t, s));  // ambiguity
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.9667f, lat);
}

inline void test_aprs_rejects_compressed_and_garbage() {
    float lat, lon; char t, s;
    TEST_ASSERT_FALSE(services::aprs::parse_uncompressed_latlon("!/5L!!<*e7>7P[ab", lat, lon, t, s));        // compressed
    TEST_ASSERT_FALSE(services::aprs::parse_uncompressed_latlon("!/5L!!<*e7>7P[ comment long", lat, lon, t, s));
    TEST_ASSERT_FALSE(services::aprs::parse_uncompressed_latlon("!9903.50N/07201.75W-", lat, lon, t, s));   // lat > 90
    TEST_ASSERT_FALSE(services::aprs::parse_uncompressed_latlon("!4903.50X/07201.75W-", lat, lon, t, s));   // bad N/S
}

inline void test_aprs_addressee() {
    using services::aprs::addressed_to;
    TEST_ASSERT_TRUE(addressed_to("VU3GLJ   ", "VU3GLJ"));
    TEST_ASSERT_TRUE(addressed_to("vu3glj-7 ", "VU3GLJ"));
    TEST_ASSERT_TRUE(addressed_to("VU3GLJ-15", "VU3GLJ"));
    TEST_ASSERT_FALSE(addressed_to("VU3GLJX  ", "VU3GLJ"));
    TEST_ASSERT_FALSE(addressed_to("VU3GL    ", "VU3GLJ"));
    TEST_ASSERT_FALSE(addressed_to("VU3GLJ-  ", "VU3GLJ"));
}

// APRS weather reports (APRS 1.0.1 ch. 12) after the "_" symbol: wind dir/speed (mph), gust, temperature
// (F), rain, humidity (00 = 100 %), barometer (tenths of hPa, sea level). For the Weather NEARBY tab.
inline void test_aprs_weather_report() {
    services::aprs::Weather w;
    TEST_ASSERT_TRUE(services::aprs::parse_weather("180/005g010t077r000p000P000h65b10132", w));
    TEST_ASSERT_TRUE(w.has_wind);
    TEST_ASSERT_EQUAL(180, w.wind_dir);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.235f, w.wind_ms);  // 5 mph
    TEST_ASSERT_TRUE(w.has_temp);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, w.temp_c);  // 77 F
    TEST_ASSERT_TRUE(w.has_hum);
    TEST_ASSERT_EQUAL(65, w.humidity);
    TEST_ASSERT_TRUE(w.has_press);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1013.2f, w.press_hpa);
    // negative temperature, 100 % humidity, a comment after the data
    TEST_ASSERT_TRUE(services::aprs::parse_weather("090/000g000t-05h00b09875Davis VP2", w));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, -20.56f, w.temp_c);
    TEST_ASSERT_EQUAL(100, w.humidity);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 987.5f, w.press_hpa);
    // missing values as dots or spaces
    TEST_ASSERT_TRUE(services::aprs::parse_weather(".../...g...t082h..b.....", w));
    TEST_ASSERT_FALSE(w.has_wind);
    TEST_ASSERT_TRUE(w.has_temp);
    TEST_ASSERT_FALSE(w.has_hum);
    TEST_ASSERT_FALSE(w.has_press);
    // not a weather report
    TEST_ASSERT_FALSE(services::aprs::parse_weather("PHG5130/Digi on the hill", w));
    TEST_ASSERT_FALSE(services::aprs::parse_weather("", w));
    TEST_ASSERT_FALSE(services::aprs::parse_weather(nullptr, w));
    TEST_ASSERT_FALSE(services::aprs::parse_weather(".../...g...t...h..b.....", w));  // nothing in it
    // Values no weather station can report count as missing (review 2026-12-03: -5 %, 0.0 hPa, 537 C).
    TEST_ASSERT_TRUE(services::aprs::parse_weather("180/005t999h-5b00000", w));
    TEST_ASSERT_TRUE(w.has_wind);
    TEST_ASSERT_FALSE(w.has_temp);
    TEST_ASSERT_FALSE(w.has_hum);
    TEST_ASSERT_FALSE(w.has_press);
    TEST_ASSERT_TRUE(services::aprs::parse_weather("400/900t-99h01b11000", w));  // limits: -99 F, 1 %, 1100 hPa
    TEST_ASSERT_FALSE(w.has_wind);  // no direction 400, no 900 mph
    TEST_ASSERT_TRUE(w.has_temp);
    TEST_ASSERT_EQUAL(1, w.humidity);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1100.0f, w.press_hpa);
    TEST_ASSERT_FALSE(services::aprs::parse_weather("000/000t141h..b07999", w) && (w.has_temp || w.has_press));
}
