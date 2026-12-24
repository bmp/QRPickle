#include "gps_trace.h"
#include "../config/config.h"
#include "../core/geo.h"
#include "../hw/gps.h"
#include "../hw/sdcard.h"
#include "location_source.h"
#include "net_lock.h"
#include "sun_calc.h"
#include <Arduino.h>
#include <atomic>
#include <math.h>
#include <FS.h>
#include <esp_timer.h>
#include <time.h>
#include <stdio.h>
#include <string.h>

#if QRP_HAS(GPS)
namespace services {
    namespace gps_trace {
        namespace {
            constexpr uint32_t MIN_VALID_UTC = 1700000000;
            constexpr size_t MAX_FILE_BYTES = 64 * 1024;
            static Snapshot published;
            static uint64_t last_tick_s = UINT64_MAX;
            static uint64_t last_attempt_s = 0;
            static bool attempted = false;
            static State last_attempt_state = State::Waiting;
            static gps_motion::Tracker motion_tracker;
            static bool have_last_point = false;
            static Point last_point;
            static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

#if QRP_HAS(SD)
            struct Write {
                const Point* point;
                bool ok = false;
            };

            void append_point(fs::FS& card, void* context) {
                Write& write = *static_cast<Write*>(context);
                if (!card.exists("/qrpickle") && !card.mkdir("/qrpickle")) return;
                File file = card.open(PATH, FILE_APPEND);
                if (!file) return;
                if (file.size() == 0) {
                    file.close();
                    file = card.open(PATH, FILE_WRITE);
                    if (!file) return;
                    if (file.println("uptime_s,utc,lat,lon,grid,speed_kn,course_deg") == 0) {
                        file.close();
                        return;
                    }
                    file.close();
                    file = card.open(PATH, FILE_APPEND);
                    if (!file) return;
                }

                char grid[7], line[112];
                if (!sun::latlon_to_grid(write.point->lat_e6 / 1000000.0f, write.point->lon_e6 / 1000000.0f, grid)) {
                    file.close();
                    return;
                }
                const double speed_kn = write.point->speed_kn10 < 0 ? -1.0 : write.point->speed_kn10 / 10.0;
                const double course_deg = write.point->course10 < 0 ? -1.0 : write.point->course10 / 10.0;
                const int n = snprintf(line, sizeof(line), "%llu,%lu,%.6f,%.6f,%s,%.1f,%.1f\n",
                                       (unsigned long long)write.point->elapsed_s, (unsigned long)write.point->utc,
                                       write.point->lat_e6 / 1000000.0, write.point->lon_e6 / 1000000.0, grid,
                                       speed_kn, course_deg);
                if (n <= 0 || (size_t)n >= sizeof(line)) {
                    file.close();
                    return;
                }
                if (file.size() + (size_t)n > MAX_FILE_BYTES) {
                    file.close();
                    if (card.exists(PREVIOUS_PATH)) card.remove(PREVIOUS_PATH);
                    if (!card.rename(PATH, PREVIOUS_PATH)) {
                        Serial.println("[GPS] trace rotate failed; restarting trace");
                        card.remove(PATH);
                    }
                    file = card.open(PATH, FILE_WRITE);
                    if (!file || file.println("uptime_s,utc,lat,lon,grid,speed_kn,course_deg") == 0) {
                        if (file) file.close();
                        return;
                    }
                    file.close();
                    file = card.open(PATH, FILE_APPEND);
                    if (!file) return;
                }
                write.ok = file.write((const uint8_t*)line, (size_t)n) == (size_t)n;
                file.close();
            }
#endif

            void publish(State state, gps_motion::State motion, const Point* point, bool success) {
                portENTER_CRITICAL(&mux);
                published.state = state;
                published.motion = motion;
                if (success && point) {
                    published.writes++;
                    published.last_write_elapsed_s = point->elapsed_s;
                    published.recent[published.writes % RECENT_MAX] = *point;
                    if (published.recent_count < RECENT_MAX) published.recent_count++;
                } else if (state == State::WriteFailed) {
                    published.failures++;
                }
                portEXIT_CRITICAL(&mux);
            }
        }  // namespace

        void update() {
            const uint64_t now_s = (uint64_t)(esp_timer_get_time() / 1000000ULL);
            if (now_s == last_tick_s) return;
            last_tick_s = now_s;

            const auto gps = hw::gps::status();
            const auto& cfg = config::get();
            const bool fresh = gps.fix && gps.have_position && gps.position_age_ms <= location_source::GPS_FRESH_MS;
            const auto motion =
                motion_tracker.update(gps_motion::motion_fix_ok(fresh && !cfg.gps_ignored, gps.sats), now_s, gps.lat_e6,
                                      gps.lon_e6, gps.speed_kn10);
            if (cfg.gps_ignored) {
                publish(State::Ignored, motion, nullptr, false);
                return;
            }
            if (!fresh) {
                publish(State::NoFix, motion, nullptr, false);
                return;
            }
            if (motion != gps_motion::State::Moving) {
                publish(State::WaitingMovement, motion, nullptr, false);
                return;
            }

            Point point;
            point.elapsed_s = now_s;
            const time_t utc = time(nullptr);
            if (utc >= MIN_VALID_UTC) point.utc = (uint32_t)utc;
            point.lat_e6 = gps.lat_e6;
            point.lon_e6 = gps.lon_e6;
            point.speed_kn10 = gps.speed_kn10;
            point.course10 = gps.course10;
            const float distance_m = have_last_point
                                         ? geo::distance_km(last_point.lat_e6 / 1000000.0f, last_point.lon_e6 / 1000000.0f,
                                                            point.lat_e6 / 1000000.0f, point.lon_e6 / 1000000.0f) *
                                               1000.0f
                                         : 0.0f;
            if (!gps_motion::trace_due(motion, fresh, gps.speed_kn10, have_last_point, attempted, now_s, last_attempt_s,
                                       distance_m)) {
                publish(last_attempt_state, motion, nullptr, false);
                return;
            }
            last_attempt_s = now_s;
            attempted = true;
#if QRP_HAS(SD)
            services::NetLock network(0);
            if (!network.held()) {
                last_attempt_state = State::Busy;
                publish(last_attempt_state, motion, nullptr, false);
                return;
            }
            Write write{&point};
            const hw::sdcard::Open open = hw::sdcard::with_card(append_point, &write);
            State state = State::Recording;
            if (!write.ok) {
                switch (open) {
                    case hw::sdcard::Open::NoSlot: state = State::NoSlot; break;
                    case hw::sdcard::Open::NoCard: state = State::NoCard; break;
                    case hw::sdcard::Open::Busy:   state = State::Busy; break;
                    case hw::sdcard::Open::LowMem: state = State::LowMemory; break;
                    case hw::sdcard::Open::Ok:     state = State::WriteFailed; break;
                }
                last_attempt_state = state;
                publish(last_attempt_state, motion, nullptr, false);
                if (state == State::WriteFailed) Serial.println("[GPS] SD trace write failed");
                return;
            }
#else
            last_attempt_state = State::NoSlot;
            publish(last_attempt_state, motion, nullptr, false);
            return;
#endif
            last_point = point;
            have_last_point = true;
            last_attempt_state = State::Recording;
            publish(state, motion, &point, true);
        }

#if QRP_HAS(SD)
        namespace {
            uint32_t last_read = 0;  // ms, the latest trip read (main loop writes, the web task reads a word)
            struct Read {
                gps_trips::Builder* b;
                gps_trips::Picker* p;
                char* chunk;  // heap: the main loop's stack is small
                uint32_t lines = 0;
            };
            constexpr size_t READ_CHUNK = 512;

            void read_one(fs::FS& card, const char* path, Read& r) {
                File f = card.open(path, FILE_READ);
                if (!f) return;
                char line[gps_trips::TRACE_LINE_MAX];
                size_t n = 0;
                bool too_long = false;
                auto finish_line = [&]() {
                    gps_trips::Row row{};
                    if (!too_long && n && gps_trips::parse_line(line, n, row)) {
                        if (r.b) r.b->add(row);
                        if (r.p) r.p->add(row);
                    }
                    r.lines++;
                    n = 0;
                    too_long = false;
                };
                // The writer never goes past MAX_FILE_BYTES: a larger file (copied from a PC, a damaged card) is read
                // only this far, so the main loop never stalls toward its watchdog.
                for (size_t total = 0; total < 2 * MAX_FILE_BYTES;) {
                    const int got = f.read((uint8_t*)r.chunk, READ_CHUNK);
                    if (got <= 0) break;
                    total += (size_t)got;
                    for (int i = 0; i < got; i++) {
                        const char c = r.chunk[i];
                        if (c == '\n') finish_line();
                        else if (n < sizeof(line) - 1) line[n++] = c;
                        else too_long = true;  // parse_line refuses it whole at the newline
                    }
                }
                if (n) r.lines++;  // a last line without its newline was cut mid-write: its numbers may be short
                f.close();
            }

            void read_files(fs::FS& card, void* ctx) {
                Read& r = *static_cast<Read*>(ctx);
                read_one(card, PREVIOUS_PATH, r);
                read_one(card, PATH, r);
            }

#ifdef QRP_SCREEN_TOOLS
            // Screenshot build only: made-up trips (nowhere near the owner's home) instead of the card, so public
            // screenshots never show a real trace. Nothing is written to the card.
            std::atomic<bool> demo{false};
            std::atomic<uint32_t> demo_now{0};  // fixed when switched on: the list and a trip must match
            void demo_rows(Read& r) {
                const uint32_t now = demo_now;
                struct Leg {
                    uint32_t start;  // seconds before now
                    float lat, lon, dlat, dlon, kn;  // start, end offset, speed
                    int points, step_s;
                    float wiggle;
                };
                const Leg legs[3] = {
                    {3 * 86400 + 5400, 13.3702f, 77.6835f, 0.0040f, -0.0060f, 1.5f, 24, 30, 0.0006f},  // a short walk
                    {86400 + 9000, 13.1000f, 77.5900f, 0.2650f, 0.0900f, 22.0f, 50, 60, 0.0040f},  // a drive
                    {7200, 13.3702f, 77.6835f, -0.0055f, 0.0075f, 1.8f, 60, 30, 0.0009f},  // to the activation spot
                };
                for (const auto& l : legs) {
                    for (int k = 0; k < l.points; k++) {
                        const float f = (float)k / (l.points - 1);
                        const float lat = l.lat + l.dlat * f + l.wiggle * sinf(f * 9.0f);
                        const float lon = l.lon + l.dlon * f + l.wiggle * cosf(f * 7.0f) * 0.7f;
                        gps_trips::Row row{};
                        row.utc = now - l.start + (uint32_t)(k * l.step_s);
                        row.lat_e6 = (int32_t)lroundf(lat * 1e6f);
                        row.lon_e6 = (int32_t)lroundf(lon * 1e6f);
                        row.speed_kn10 = (int32_t)lroundf(l.kn * (0.8f + 0.4f * sinf(k * 1.3f)) * 10);
                        row.course10 = (int32_t)((k * 370) % 3600);
                        sun::latlon_to_grid(lat, lon, row.grid);
                        if (r.b) r.b->add(row);
                        if (r.p) r.p->add(row);
                        r.lines++;
                    }
                }
            }
#endif

            ReadResult read(gps_trips::Builder* b, gps_trips::Picker* p) {
#ifdef QRP_SCREEN_TOOLS
                if (demo) {
                    Read r{b, p, nullptr};
                    demo_rows(r);
                    return ReadResult::Ok;
                }
#endif
                services::NetLock network(0);  // as the writer: never beside a download's TLS session
                if (!gps_trips::read_allowed(!network.held())) return ReadResult::Busy;
                Read r{b, p, (char*)malloc(READ_CHUNK)};
                if (!r.chunk) return ReadResult::LowMemory;
                const uint32_t t0 = millis();
                const hw::sdcard::Open open = hw::sdcard::with_card(read_files, &r);
                free(r.chunk);
                switch (open) {
                    case hw::sdcard::Open::Ok:     break;
                    case hw::sdcard::Open::Busy:   return ReadResult::Busy;
                    case hw::sdcard::Open::LowMem: return ReadResult::LowMemory;
                    default:                       return ReadResult::NoCard;
                }
                last_read = millis() - t0;  // in /api/gps/traces; no printf here: the main loop's stack is small
                return ReadResult::Ok;
            }
        }  // namespace

        ReadResult read_trips(gps_trips::Builder& b) {
            const ReadResult res = read(&b, nullptr);
            b.finish();
            return res;
        }
        ReadResult read_trip_points(gps_trips::Picker& p) { return read(nullptr, &p); }
        uint32_t last_read_ms() { return last_read; }
#ifdef QRP_SCREEN_TOOLS
        void set_demo(bool on) {
            demo_now = (uint32_t)time(nullptr);
            demo = on;
        }
#endif
#else
        ReadResult read_trips(gps_trips::Builder& b) {
            b.finish();
            return ReadResult::NoCard;
        }
        ReadResult read_trip_points(gps_trips::Picker&) { return ReadResult::NoCard; }
        uint32_t last_read_ms() { return 0; }
#endif

        gps_motion::State motion() {
            portENTER_CRITICAL(&mux);
            const gps_motion::State m = published.motion;
            portEXIT_CRITICAL(&mux);
            return m;
        }

        Snapshot snapshot() {
            portENTER_CRITICAL(&mux);
            Snapshot out = published;
            portEXIT_CRITICAL(&mux);
            if (out.recent_count) {
                const uint32_t start = out.writes >= out.recent_count ? out.writes - out.recent_count : 0;
                Point ordered[RECENT_MAX];
                for (uint8_t i = 0; i < out.recent_count; i++)
                    ordered[i] = out.recent[(start + i + 1) % RECENT_MAX];
                memcpy(out.recent, ordered, sizeof(Point) * out.recent_count);
            }
            return out;
        }

        const char* state_name(State state) {
            switch (state) {
                case State::WaitingMovement: return "waiting for movement";
                case State::Recording:       return "recording movement";
                case State::Ignored:         return "GPS ignored in software";
                case State::NoFix:           return "waiting for a fresh fix";
                case State::NoSlot:          return "no SD slot";
                case State::NoCard:          return "no mounted SD card";
                case State::Busy:            return "network or SD card busy";
                case State::LowMemory:       return "not enough memory to mount SD";
                case State::WriteFailed:     return "SD write failed";
                default:                     return "waiting for GPS";
            }
        }

        const char* motion_name(gps_motion::State state) {
            switch (state) {
                case gps_motion::State::Still:  return "still";
                case gps_motion::State::Moving: return "moving";
                default:                        return "unknown";
            }
        }
    }  // namespace gps_trace
}  // namespace services
#endif
