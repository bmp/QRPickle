#include "gps_last.h"
#include "../config/config.h"
#include "../hw/gps.h"
#include "gps_motion.h"
#include "gps_trace.h"
#include "../core/geo.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_timer.h>
#include <string.h>

namespace services {
    namespace gps_last {
        static constexpr const char* NS = "qrpclock";  // config.cpp's namespace: the factory reset clears it

        static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
        static Fix last{}, stored{};
        static uint64_t last_ms = 0;

        static uint64_t now_ms() { return (uint64_t)(esp_timer_get_time() / 1000ULL); }

        void begin() {
            Preferences p;
            if (!p.begin(NS, true)) return;
            int32_t v[2];
            if (p.getBytesLength(LAST_KEY) == sizeof(v) && p.getBytes(LAST_KEY, v, sizeof(v)) == sizeof(v) &&
                v[0] >= -90000000 && v[0] <= 90000000 && v[1] >= -180000000 && v[1] <= 180000000) {
                stored.valid = true;
                stored.lat_e6 = v[0];
                stored.lon_e6 = v[1];
            }
            p.end();
        }

        void update() {
            static uint64_t checked_ms = 0;
            const uint64_t t = now_ms();
            if (t - checked_ms < 1000) return;  // the GPS reports once a second
            checked_ms = t;
            const hw::gps::Status g = hw::gps::status();
            const auto& c = config::get();
            if (!g.fix || !g.have_position || c.gps_ignored) return;
            portENTER_CRITICAL(&mux);
            last.valid = true;
            last.lat_e6 = g.lat_e6;
            last.lon_e6 = g.lon_e6;
            last.moving = gps_trace::motion() == gps_motion::State::Moving || g.speed_kn10 >= gps_motion::MOVING_KN10;
            last_ms = t - g.position_age_ms;
            portEXIT_CRITICAL(&mux);
            if (c.position_source != config::POSITION_GPS) return;  // kept only while the GPS is the position source
            const Fix before = saved();
            if (before.valid && geo::distance_km(before.lat_e6 / 1000000.0f, before.lon_e6 / 1000000.0f,
                                                 g.lat_e6 / 1000000.0f, g.lon_e6 / 1000000.0f) < SAVE_MIN_KM)
                return;
            const int32_t v[2] = {g.lat_e6, g.lon_e6};
            Preferences p;
            if (!p.begin(NS, false)) return;
            const bool ok = p.putBytes(LAST_KEY, v, sizeof(v)) == sizeof(v);
            p.end();
            if (!ok) return;
            portENTER_CRITICAL(&mux);
            stored.valid = true;
            stored.lat_e6 = v[0];
            stored.lon_e6 = v[1];
            portEXIT_CRITICAL(&mux);
            Serial.println("[GPS] position saved for restarts");
        }

        Fix this_start() {
            portENTER_CRITICAL(&mux);
            Fix f = last;
            const uint64_t at = last_ms;
            portEXIT_CRITICAL(&mux);
            if (f.valid) {
                const uint64_t age = now_ms() - at;
                f.age_ms = age > UINT32_MAX ? UINT32_MAX : (uint32_t)age;
            }
            return f;
        }

        Fix saved() {
            portENTER_CRITICAL(&mux);
            const Fix f = stored;
            portEXIT_CRITICAL(&mux);
            return f;
        }
    }  // namespace gps_last
}  // namespace services
