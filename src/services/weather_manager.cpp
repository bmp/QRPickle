#include "fresh_registry.h"
#include "../core/utf8_trim.h"
#include "../core/mem_stats.h"
#include <WiFiClientSecure.h>
#include "safe_client.h"
#include "../hw/led_rgb.h"
#include "net_lock.h"
#include "weather_manager.h"
#include "wifi_manager.h"
#include "../config/config.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>

namespace services {
    namespace weather_manager {

        static CurrentWeather current_wx;
        static ForecastWeather forecast_wx;
        
        static unsigned long last_fetch_ms = 0;
        static bool initial_fetch_done = false;
        static uint32_t active_interval_ms = 7200000;

        // Each returns true when this run got new data (a skipped or failed run keeps the old).
        static bool fetch_current(const config::Config& cfg) {
            if (strlen(cfg.openweather_api_key) == 0) return false;
            char url[256];
            snprintf(url, sizeof(url), "https://api.openweathermap.org/data/2.5/weather?lat=%.4f&lon=%.4f&appid=%s&units=metric", cfg.lat, cfg.lon, cfg.openweather_api_key);

            NetLock lock;
            if (!lock.held() || !tls_heap_ready("OpenWeather", 0)) return false;  // main loop: never wait here
            // HTTPS so the API key isn't sent in clear (review 3.5); serialised by NetLock.
            SafeTlsClient tls;  // thread-safe DNS (safe_client.h)
            tls.setInsecure();
            HTTPClient http;
            bool got = false;
            http.begin(tls, url);
            if (http.GET() == 200) {
                // Strict Memory Filter
                JsonDocument filter;
                filter["main"]["temp"] = true;
                filter["main"]["humidity"] = true;
                filter["main"]["pressure"] = true;
                filter["wind"]["speed"] = true;
                filter["wind"]["deg"] = true;
                filter["clouds"]["all"] = true;
                filter["visibility"] = true;
                filter["sys"]["sunrise"] = true;
                filter["sys"]["sunset"] = true;
                filter["dt"] = true;
                filter["weather"][0]["description"] = true;
                filter["weather"][0]["icon"] = true;
                filter["name"] = true;

                JsonDocument doc;
                if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
                    current_wx.temp = doc["main"]["temp"] | 0.0f;
                    current_wx.humidity = doc["main"]["humidity"] | 0;
                    current_wx.pressure = doc["main"]["pressure"] | 0.0f;
                    current_wx.wind_speed = doc["wind"]["speed"] | 0.0f;
                    current_wx.wind_deg = doc["wind"]["deg"] | 0;
                    current_wx.clouds = doc["clouds"]["all"] | 0;
                    current_wx.visibility = doc["visibility"] | 0;
                    current_wx.sunrise = doc["sys"]["sunrise"] | 0;
                    current_wx.sunset = doc["sys"]["sunset"] | 0;
                    current_wx.dt = doc["dt"] | 0u;
                    utf8_copy(current_wx.description, sizeof(current_wx.description), doc["weather"][0]["description"] | "Unknown");
                    strlcpy(current_wx.icon, doc["weather"][0]["icon"] | "01d", sizeof(current_wx.icon));
                    utf8_copy(current_wx.location, sizeof(current_wx.location), doc["name"] | "Local Area");
                    current_wx.valid = true;
                    got = true;
                    hw::led_rgb::trigger_traffic_pulse();  // data ingress (docs/LEDColours.md)
                }
            }
            http.end();
            return got;
        }

        static bool fetch_forecast(const config::Config& cfg) {
            if (strlen(cfg.openweather_api_key) == 0) return false;
            char url[256];
            snprintf(url, sizeof(url), "https://api.openweathermap.org/data/2.5/forecast?lat=%.4f&lon=%.4f&appid=%s&units=metric&cnt=8", cfg.lat, cfg.lon, cfg.openweather_api_key);

            NetLock lock;
            if (!lock.held() || !tls_heap_ready("OpenWeather", 0)) return false;  // main loop: never wait here
            // HTTPS so the API key isn't sent in clear (review 3.5); serialised by NetLock.
            SafeTlsClient tls;  // thread-safe DNS (safe_client.h)
            tls.setInsecure();
            HTTPClient http;
            bool got = false;
            http.begin(tls, url);
            if (http.GET() == 200) {
                // Strict Memory Filter
                JsonDocument filter;
                filter["list"][0]["dt"] = true;
                filter["list"][0]["main"]["temp"] = true;
                filter["list"][0]["pop"] = true;
                filter["list"][0]["wind"]["speed"] = true;
                filter["list"][0]["weather"][0]["icon"] = true;

                JsonDocument doc;
                if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
                    JsonArray list = doc["list"].as<JsonArray>();
                    int idx = 0;
                    for (JsonObject item : list) {
                        if (idx >= 8) break;
                        forecast_wx.blocks[idx].dt = item["dt"] | 0;
                        forecast_wx.blocks[idx].temp = item["main"]["temp"] | 0.0f;
                        forecast_wx.blocks[idx].pop = (uint8_t)((item["pop"] | 0.0f) * 100.0f);
                        forecast_wx.blocks[idx].wind_speed = item["wind"]["speed"] | 0.0f;
                        strlcpy(forecast_wx.blocks[idx].icon, item["weather"][0]["icon"] | "01d", sizeof(forecast_wx.blocks[idx].icon));
                        idx++;
                    }
                    forecast_wx.valid = true;
                    got = true;
                    hw::led_rgb::trigger_traffic_pulse();  // data ingress (docs/LEDColours.md)
                }
            }
            http.end();
            return got;
        }

        void init() { current_wx.valid = false; forecast_wx.valid = false; }

        void update() {
            if (!wifi_manager_is_connected()) return;
            unsigned long now = millis();

            if (current_wx.valid && current_wx.sunrise > 0) {
                time_t sys_now = time(nullptr);
                long dist_sunrise = labs((long)(sys_now - current_wx.sunrise));
                long dist_sunset  = labs((long)(sys_now - current_wx.sunset));
                
                if (dist_sunrise <= 2700 || dist_sunset <= 2700) {  
                    active_interval_ms = 180000;  
                } else {
                    active_interval_ms = 7200000;  
                }
            }

            // A failed fetch (heap is tight at boot) is retried after RETRY_MS, not after the normal
            // 2-hour interval: the OpenWeather tab showed "Connecting..." for up to 2 hours.
            constexpr uint32_t RETRY_MS = 300000;
            const uint32_t interval = (current_wx.valid && forecast_wx.valid) ? active_interval_ms : RETRY_MS;
            if (!initial_fetch_done || (now - last_fetch_ms >= interval)) {
                last_fetch_ms = now;
                initial_fetch_done = true;
                const auto& cfg = config::get();
                if (strlen(cfg.openweather_api_key) == 0) return;
                // The main loop must never wait for the network (30 s loop watchdog): a download in a
                // task can hold NetLock for 20 s or more, and each fetch below waited up to 20 s for
                // it; two such waits reset the board (stress run, 2026-11-06). Take the lock without
                // waiting and hold it across both fetches (it is recursive); when busy, retry in 30 s.
                constexpr uint32_t BUSY_RETRY_MS = 30000;
                NetLock lock(0);
                if (!lock.held()) {
                    last_fetch_ms = now - interval + BUSY_RETRY_MS;
                    return;
                }
                mem_stats::job_begin("weather");
                const bool cur = fetch_current(cfg);
                const bool fore = fetch_forecast(cfg);
                mem_stats::job_end();
                if (cur && fore) fresh::ok(fresh::WEATHER);
                else fresh::fail(fresh::WEATHER);
                Serial.printf("[Weather] OpenWeather: current %s, forecast %s%s\n", cur ? "OK" : "failed",
                              fore ? "OK" : "failed",
                              cur && fore                             ? ""
                              : current_wx.valid && forecast_wx.valid ? " (kept the last data)"
                                                                      : " (retry in 5 min)");
            }
        }

        void force_refresh() { last_fetch_ms = 0; initial_fetch_done = false; }
        const CurrentWeather& get_current() { return current_wx; }
        const ForecastWeather& get_forecast() { return forecast_wx; }

        bool station_altitude_m(float& out) {
            const auto& c = config::get();
            if (!c.altitude_set) return false;
            out = c.altitude_m;
            return true;
        }
    }
}