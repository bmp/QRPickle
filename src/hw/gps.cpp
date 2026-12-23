#include "gps.h"
#include "../core/edition_gen.h"
#include "board.h"
#include <Arduino.h>
#include <atomic>
#include <esp_timer.h>

namespace hw {
    namespace gps {

        // The main loop's parse state; other tasks read only the atomics below.
        static nmea::LineReader reader;
        static nmea::Tracker tracker;
        static bool listening = false;
        static uint64_t started_ms = 0;  // written once in begin(), before any task reads it

        // The loop owns the parser; readers in the web task take one short snapshot of its decoded values.
        static Status published{};
        static uint64_t published_last_good_ms = 0, published_pos_ms = 0, published_gga_ms = 0, published_gsv_ms = 0;
        static uint64_t published_utc_ms = 0;
        static portMUX_TYPE status_mux = portMUX_INITIALIZER_UNLOCKED;
        static std::atomic<bool> shared_listening{false};

        static void publish_tracker() {
            portENTER_CRITICAL(&status_mux);
            published.fix = tracker.fix;
            published.sats = tracker.sats;
            published.satellites_in_view = tracker.satellites_in_view;
            published.satellite_records = tracker.satellite_records;
            published.have_gsv = tracker.have_gsv;
            memcpy(published.satellite, tracker.satellite, sizeof(published.satellite));
            published.good = tracker.good;
            published.bad = tracker.bad;
            published.have_position = tracker.have_pos;
            published.lat_e6 = tracker.lat_e6;
            published.lon_e6 = tracker.lon_e6;
            published.utc_valid = tracker.utc_valid;
            published.have_utc = tracker.utc_ms != 0;
            published.utc_epoch = tracker.utc_epoch;
            published.utc_seq = tracker.utc_seq;
            published.speed_kn10 = tracker.speed_kn10;
            published.course10 = tracker.course10;
            published.quality = tracker.quality;
            published.hdop10 = tracker.hdop10;
            published.have_alt = tracker.have_alt;
            published.alt_dm = tracker.alt_dm;
            published_last_good_ms = tracker.last_good_ms;
            published_pos_ms = tracker.pos_ms;
            published_gga_ms = tracker.gga_ms;
            published_gsv_ms = tracker.gsv_ms;
            published_utc_ms = tracker.utc_ms;
            portEXIT_CRITICAL(&status_mux);
        }

        void begin() {
            if (!QRP_HAS(GPS)) return;
            const BoardDef& b = board::active();
            if (!b.addons_v04 || b.gps_rx < 0 || !board::pin_allowed(b.gps_rx)) return;
            // At 9600 baud 960 bytes come per second; 256 (the default, heap) covers a main-loop pause of about
            // a quarter second. Lines lost in a longer pause (the weather's HTTPS fetch runs on the main loop)
            // count as bad lines and only delay the next good one (each second sends a full set).
            Serial2.setRxBufferSize(256);
            Serial2.begin(9600, SERIAL_8N1, b.gps_rx, -1);  // TX -1: no pin driven (UART2's default TX is the LED)
            if (!Serial2) {  // the driver didn't start (no heap): "off", not a wiring fault's "no data"
                Serial.println("[GPS] UART2 failed to start");
                return;
            }
            started_ms = (uint64_t)(esp_timer_get_time() / 1000ULL);
            listening = true;
            shared_listening.store(true, std::memory_order_release);
            Serial.printf("[GPS] listening on GPIO%d at 9600\n", b.gps_rx);
        }

        void update() {
            if (!listening) return;
            // Bounded: at most one buffer's worth per call, so a noisy floating pin can't hold the loop. read() with
            // a length doesn't wait (timeout 0) and locks the driver once per chunk, not per byte.
            uint8_t chunk[64];
            for (int left = 256; left > 0;) {
                const size_t got = Serial2.read(chunk, sizeof(chunk));
                if (!got) break;
                left -= (int)got;
                for (size_t i = 0; i < got; i++) {
                    if (!reader.feed((char)chunk[i])) continue;
                    if (tracker.line(reader.buf, reader.n, (uint64_t)(esp_timer_get_time() / 1000ULL))) {
                        const char* version;
                        size_t len;
                        if (nmea::field(reader.buf, reader.n, 4, version, len))
                            Serial.printf("[GPS] receiver version: %.*s\n", (int)len, version);
                    }
                    publish_tracker();
                }
            }
        }

        Status status() {
            const bool on = shared_listening.load(std::memory_order_acquire);
            Status s;
            uint64_t last_good_ms, pos_ms, gga_ms, gsv_ms, utc_ms;
            portENTER_CRITICAL(&status_mux);
            s = published;
            last_good_ms = published_last_good_ms;
            pos_ms = published_pos_ms;
            gga_ms = published_gga_ms;
            gsv_ms = published_gsv_ms;
            utc_ms = published_utc_ms;
            portEXIT_CRITICAL(&status_mux);
            const uint64_t now_ms = (uint64_t)(esp_timer_get_time() / 1000ULL);
            nmea::Tracker t;
            t.last_good_ms = last_good_ms;
            t.fix = s.fix;
            const nmea::State stream_state = nmea::state(t, on, now_ms, started_ms);
            if (s.have_position) {
                const uint64_t age = now_ms - pos_ms;
                s.position_age_ms = age > UINT32_MAX ? UINT32_MAX : (uint32_t)age;
            }
            if (s.have_utc) {
                const uint64_t age = now_ms - utc_ms;
                s.utc_age_ms = age > UINT32_MAX ? UINT32_MAX : (uint32_t)age;
                s.utc_valid = s.utc_valid && s.utc_age_ms <= nmea::QUIET_MS;
            }
            if (gga_ms) {
                const uint64_t age = now_ms - gga_ms;
                s.have_gga = true;
                s.gga_age_ms = age > UINT32_MAX ? UINT32_MAX : (uint32_t)age;
            }
            if (s.have_gsv) {
                const uint64_t age = now_ms - gsv_ms;
                s.gsv_age_ms = age > UINT32_MAX ? UINT32_MAX : (uint32_t)age;
            }
            const bool rmc_fix = s.fix;
            s.position_usable = stream_state == nmea::State::Fix &&
                                nmea::position_quality_ok(rmc_fix, s.have_position, s.position_age_ms, s.have_gga,
                                                          s.gga_age_ms, s.quality, s.sats, s.hdop10);
            s.fix = stream_state == nmea::State::Fix &&
                    nmea::fix_quality_ok(rmc_fix, s.have_position, s.position_age_ms, s.have_gga, s.gga_age_ms,
                                         s.quality, s.sats, s.hdop10, s.have_gsv, s.gsv_age_ms, s.satellite,
                                         s.satellite_records);
            s.state = stream_state == nmea::State::Fix && !s.fix ? nmea::State::Searching : stream_state;
            return s;
        }

        const char* state_name(nmea::State s) {
            switch (s) {
                case nmea::State::Off:       return "off";
                case nmea::State::Listening: return "listening";
                case nmea::State::NoData:    return "no data";
                case nmea::State::Searching: return "searching";
                case nmea::State::Fix:       return "fix";
            }
            return "off";
        }

    }  // namespace gps
}  // namespace hw
