#include "gps.h"
#include "../core/edition_gen.h"
#include "board.h"
#include <Arduino.h>
#include <atomic>

namespace hw {
    namespace gps {

        // The main loop's parse state; other tasks read only the atomics below.
        static nmea::LineReader reader;
        static nmea::Tracker tracker;
        static bool listening = false;
        static uint32_t started_ms = 0;  // written once in begin(), before any task reads it

        // For other tasks: fix and satellites in one word (always from the same lines), the last good line's time.
        static std::atomic<uint32_t> shared_fix_sats{0};  // bit 8: fix, bits 0-7: satellites
        static std::atomic<uint32_t> shared_last_good{0};
        static std::atomic<uint32_t> shared_good{0}, shared_bad{0};
        static std::atomic<bool> shared_listening{false};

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
            started_ms = millis();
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
                    const uint32_t good_before = tracker.good;
                    tracker.line(reader.buf, reader.n, millis());
                    shared_bad.store(tracker.bad, std::memory_order_relaxed);
                    if (tracker.good == good_before) continue;
                    shared_good.store(tracker.good, std::memory_order_relaxed);
                    shared_fix_sats.store((tracker.fix ? 0x100u : 0u) | tracker.sats, std::memory_order_relaxed);
                    shared_last_good.store(tracker.last_good_ms, std::memory_order_release);
                }
            }
        }

        Status status() {
            Status s{};
            const bool on = shared_listening.load(std::memory_order_acquire);
            nmea::Tracker t;
            t.last_good_ms = shared_last_good.load(std::memory_order_acquire);
            const uint32_t fs = shared_fix_sats.load(std::memory_order_relaxed);
            t.fix = fs & 0x100u;
            t.sats = (uint8_t)(fs & 0xFF);
            s.state = nmea::state(t, on, millis(), started_ms);
            s.sats = t.sats;
            s.good = shared_good.load(std::memory_order_relaxed);
            s.bad = shared_bad.load(std::memory_order_relaxed);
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
