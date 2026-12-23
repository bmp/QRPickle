#include "fs_priority.h"
#include "sources.h"
#include "../core/utf8_trim.h"
#include "fresh_registry.h"
#include "../core/crashlog.h"
#include "space_schedule.h"
#include "tls_error.h"
#include "space_manager.h"
#include "net_lock.h"
#include "safe_client.h"
#include "sun_calc.h"
#include "location_source.h"
#include "wifi_manager.h"
#include "../config/config.h"
#include "../core/mem_stats.h"
#include "../core/metadata.h"
#include "../hw/led_rgb.h"
#include <Arduino.h>
#include <new>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <time.h>
#include <Sgp4.h>  // last: it defines a macro named pi
#include "../core/edition_gen.h"
#if QRP_HAS(SATELLITES)
#undef pi

namespace services {

    using namespace space;

    // What stays in RAM (~3 KB); the feed itself is in LittleFS.
    static SatInfo sats_[MAX_SATS];
    static Event events_[MAX_EVENTS];
    static Pass passes_[MAX_PASSES];
    static int8_t geo_el_[MAX_SATS];
    static SpaceManager::TrackPoint track_[SpaceManager::TRACK_N];  // 484 B
    static uint32_t track_start_ = 0;
    static SpaceView view_ = {};
    static SemaphoreHandle_t mtx = nullptr;

    static std::atomic<bool> fetching{false}, computing{false};
    static std::atomic<bool> fetch_done{false}, fetch_ok{false}, passes_done{false};
    static std::atomic<bool> fetch_yielded{false};  // stopped for a user write (fs_priority.h): not a failure
    static uint32_t next_fetch_ms = 0, next_pass_ms = 0, last_try_ms = 0, last_alert_ms = 0;
    static uint32_t pass_inputs = 0;  // hash of what the last pass run used (location, filters)
    static bool cache_checked = false;
    static uint8_t fail_count = 0;  // consecutive failed downloads (space_retry_ms)

    static constexpr const char* FEED_PATH = "/space.json";
    static constexpr const char* TMP_PATH = "/space.tmp";
    static constexpr uint32_t FIRST_FETCH_MS = 4 * 60000;  // after the boot rush and the update check
    static constexpr uint32_t FETCH_EVERY_S = 6 * 3600, RETRY_MS = 15 * 60000, PASS_EVERY_MS = 30 * 60000;
    static constexpr uint32_t YIELD_RETRY_MS = 2 * 60000;  // after giving way to a user write
    static constexpr uint32_t MIN_VALID_UTC = 1700000000, WINDOW_S = 24 * 3600;
    // To start the download. GitHub's TLS handshake alone took 52-55 KB from here (stress runs 2026-12-05, every
    // screen cycling and the web console busy: from 56 KB the heap fell to 0.7 KB, from 55.9 KB to 3.9 KB, no
    // crash: web requests are refused during downloads, mem::SESSION_PEAK). A 60 KB limit never started under that
    // load (free memory before downloads 51-56 KB), so the limit stays; more room needs more free heap (TASKS).
    static constexpr uint32_t FEED_MIN_FREE = 52000, FEED_MIN_BLOCK = 28000;
    static constexpr size_t OBJ_BUF = 1280;  // one feed object (a satellite is ~0.6 KB)

    // Copy the response body into the file with a size and time limit. HTTPClient::writeToStream()
    // waited for the connection to close and, on Arduino core 3, never returned (the board went off
    // the network until the NetLock watch restarted it; PLATFORM_SPIKE.md). Stops at Content-Length
    // when the server sends one (raw.githubusercontent.com does), else when the stream closes or
    // stays idle. Returns the bytes written, -1 when the body was cut short, or YIELDED when a user write came
    // (layout B has room for one temporary copy at a time: fs_priority.h).
    static constexpr int YIELDED = -2;
    static constexpr int MAX_FEED_B = 64 * 1024;
    static constexpr uint32_t BODY_DEADLINE_MS = 30000, BODY_IDLE_MS = 10000;
    static int copy_body(HTTPClient& http, File& f) {
        const int len = http.getSize();  // -1 when unknown
        if (len > MAX_FEED_B) return -1;
        WiFiClient* s = http.getStreamPtr();
        uint8_t buf[256];  // on the fetch task's stack (~2.6 KB free)
        int n = 0;
        const uint32_t start = millis();
        uint32_t last = start;
        while ((len < 0 || n < len) && n < MAX_FEED_B && millis() - start < BODY_DEADLINE_MS) {
            if (fs_priority::busy(millis())) return YIELDED;
            const int avail = s->available();
            if (avail > 0) {
                const int want = min(avail, (int)sizeof(buf));
                const int c = s->read(buf, len < 0 ? want : min(want, len - n));
                if (c <= 0) continue;
                if (f.write(buf, c) != (size_t)c) return -1;
                n += c;
                last = millis();
            } else if (!s->connected() || millis() - last > BODY_IDLE_MS) {
                break;
            } else {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        }
        return (len >= 0 && n != len) ? -1 : n;
    }

    static uint32_t jd_to_unix(double jd) { return (uint32_t)((jd - 2440587.5) * 86400.0 + 0.5); }

    // ---- Reading the feed ------------------------------------------------------------------

    // Reads the next {...} of a JSON array into buf (strings and escapes respected). False at the
    // array's end or the end of the file; an object longer than buf is skipped (buf[0] = 0).
    static bool read_object(Stream& s, char* buf, size_t cap) {
        int depth = 0;
        size_t n = 0;
        bool in_str = false, esc = false, overflow = false;
        while (s.available()) {
            const char c = (char)s.read();
            if (depth == 0) {
                if (c == ']') return false;
                if (c != '{') continue;
            }
            if (n < cap - 1) buf[n++] = c;
            else overflow = true;
            if (in_str) {
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == '"') in_str = false;
                continue;
            }
            if (c == '"') in_str = true;
            else if (c == '{') depth++;
            else if (c == '}' && --depth == 0) {
                buf[overflow ? 0 : n] = '\0';
                return true;
            }
        }
        return false;
    }

    // Reads s until the key (space::KeyScan: JSON whitespace allowed around ':'); false at the end.
    static bool find_key(Stream& s, const char* key, char open) {
        space::KeyScan k(key, open);
        while (s.available())
            if (k.feed((char)s.read())) return true;
        return false;
    }

    // Walks the usable satellites of a feed file in order (the order of the indices everywhere).
    // fn(index, sat) returns false to stop. Returns the number visited; generated is set if found.
    template <typename Fn>
    static int each_sat(File& f, char* buf, uint32_t* generated, Fn fn) {
        f.setTimeout(20);
        if (generated) *generated = find_key(f, "generated", ':') ? (uint32_t)f.parseInt() : 0;
        if (!find_key(f, "sats", '[')) return 0;
        int n = 0;
        Sat s;
        while (n < MAX_SATS && read_object(f, buf, OBJ_BUF)) {
            JsonDocument doc;
            if (!buf[0] || deserializeJson(doc, buf) || !parse_sat(doc.as<JsonObjectConst>(), s)) continue;
            if (!fn(n, s)) return n + 1;
            n++;
        }
        return n;
    }

    // ---- Download --------------------------------------------------------------------------

    static void feed_url(char* out, size_t len) {
        const char* own = config::get().space_url;
        if (own[0]) {
            strlcpy(out, own, len);
            return;
        }
#ifdef QRP_SPACE_URL  // test builds: a feed served on the LAN
        strlcpy(out, QRP_SPACE_URL, len);
#else
        snprintf(out, len, "https://raw.githubusercontent.com/%s/space-feed/space.json", meta::GITHUB_REPO);
#endif
    }

    // Downloads into TMP_PATH, then replaces the feed if the file holds at least one satellite.
    static void fetch_task(void*) {
        mem_stats::job_begin("feed");
        char url[sizeof(config::Config::space_url) + 40];
        feed_url(url, sizeof(url));
        const bool https = strncmp(url, "https://", 8) == 0;

        int code = 0, written = 0;
        bool created = false;  // TMP_PATH was opened here (only then removed: no file system write otherwise)
        crashlog::mark(crashlog::SLOT_SPACE, 1);
        mem_stats::job_step(1);  // mem.low: 1 start, 2 connect, 3 request, 4 write, 5 closed, 6 parse
        {
            NetLock lock;
            // The TLS handshake takes 52-55 KB (FEED_MIN_FREE). It runs in the background and can wait.
            const bool may = lock.held() && (!https || tls_heap_ready("Space feed", 5000, FEED_MIN_FREE, FEED_MIN_BLOCK));
            if (may && fs_priority::busy(millis())) {
                written = YIELDED;  // a user write came while waiting: no handshake for nothing
            } else if (may) {
                SafeClient plain;  // thread-safe DNS (safe_client.h)
                SafeTlsClient tls;
                tls.setInsecure();  // public data; the parser rejects anything else
                HTTPClient http;
                http.useHTTP10(true);
                crashlog::mark(crashlog::SLOT_SPACE, 2);
                mem_stats::job_step(2);
                if (https ? http.begin(tls, url) : http.begin(plain, url)) {
                    char ua[40];
                    snprintf(ua, sizeof(ua), "%s/%s", meta::FW_NAME, meta::FW_VERSION);
                    http.setUserAgent(ua);
                    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
                    http.setTimeout(15000);
                    crashlog::mark(crashlog::SLOT_SPACE, 3);
                    mem_stats::job_step(3);
                    code = http.GET();
                    if (code < 0 && https) {
                        // The feed's connect fails now and then with plenty of memory free (TASKS.md):
                        // say whether DNS, the address or the TLS handshake failed.
                        char unused[2], err[48];
                        tls_error_text(tls.lastError(unused, sizeof(unused)), err, sizeof(err));
                        Serial.printf("[Space] Connect failed: %s; address %s; %s\n", http.errorToString(code).c_str(),
                                      tls.last_ip.toString().c_str(), err);
                    }
                    if (code == HTTP_CODE_OK && fs_priority::busy(millis())) {
                        written = YIELDED;
                    } else if (code == HTTP_CODE_OK) {
                        File f = LittleFS.open(TMP_PATH, "w");
                        created = (bool)f;
                        if (f) {
                            // The file's stdio buffer is 4 KB by default, taken from the heap while the TLS
                            // session is open: the feed's lowest point was ~2 KB largest block (stress tool,
                            // 2026-12-03). copy_body writes 256 B at a time anyway.
                            f.setBufferSize(512);
                            crashlog::mark(crashlog::SLOT_SPACE, 4);
                            mem_stats::job_step(4);
                            written = copy_body(http, f);
                            f.close();
                        }
                    }
                    http.end();
                }
            }
        }
        crashlog::mark(crashlog::SLOT_SPACE, 5);
        mem_stats::job_step(5);

        int n_sats = 0;
        if (written > 0) {
            mem_stats::job_step(6);
            char* buf = static_cast<char*>(malloc(OBJ_BUF));
            File f = LittleFS.open(TMP_PATH, "r");
            if (buf && f) n_sats = each_sat(f, buf, nullptr, [](int, const Sat&) { return true; });
            if (f) f.close();
            free(buf);
        }
        const bool ok = n_sats > 0 && LittleFS.rename(TMP_PATH, FEED_PATH);
        if (!ok && created) LittleFS.remove(TMP_PATH);
        const bool yielded = written == YIELDED;
        if (yielded) {
            Serial.println("[Space] Feed download stopped for a file write; trying again in 2 minutes");
        } else if (ok) {
            fresh::ok(fresh::FEED);
            Serial.printf("[Space] Feed downloaded: %d satellites, %d B\n", n_sats, written);
            hw::led_rgb::trigger_traffic_pulse();
        } else {
            fresh::fail(fresh::FEED);
            Serial.printf("[Space] Feed download failed (HTTP %d, %d B, %d satellites)\n", code, written, n_sats);
        }
        fetch_ok = ok;
        fetch_yielded = yielded;
        fetch_done = true;
        mem_stats::note_stack(mem_stats::STK_SPACE);
        fetching = false;
        mem_stats::job_end();
        vTaskDelete(NULL);
    }

    // ---- Passes ----------------------------------------------------------------------------

    // Reads the feed file and computes the passes (~12 s for 40 satellites, ~15 KB while it runs).
    // It doesn't take NetLock (the network would wait that long); it is scheduled away from the boot rush.
    static void pass_task(void*) {
        mem_stats::job_begin("passes");
        const uint32_t t0 = millis();
        const auto& cfg = config::get();
        const auto location = location_source::resolve(cfg);
        const float lat = location.lat, lon = location.lon;
        const uint8_t cats = cfg.sat_categories, min_el = cfg.sat_min_el;
        const uint32_t now = (uint32_t)time(nullptr);

        // Scratch for this run on the heap, freed at the end: none of it is held between runs.
        struct Scratch {
            SatInfo info[MAX_SATS];
            Pass found[MAX_PASSES];  // the earliest, sorted
            Event ev[MAX_EVENTS];
            int8_t geo[MAX_SATS];
            char l1[130], l2[130], iss1[70], iss2[70];
            SpaceManager::TrackPoint track[SpaceManager::TRACK_N];
        };
        Scratch* sc = static_cast<Scratch*>(calloc(1, sizeof(Scratch)));
        if (!sc) {
            Serial.println("[Space] No memory for the pass run");
            passes_done = true;
            computing = false;
            mem_stats::job_end();
            vTaskDelete(NULL);
            return;
        }
        auto& info = sc->info;
        auto& found = sc->found;
        auto& ev = sc->ev;
        auto& geo = sc->geo;
        auto& l1 = sc->l1;
        auto& l2 = sc->l2;
        auto& iss1 = sc->iss1;
        auto& iss2 = sc->iss2;
        size_t n = 0;
        int count = 0, n_ev = 0;
        uint32_t generated = 0;
        bool have_iss = false, track_ok = false;
        memset(geo, -128, sizeof(geo));

        char* buf = static_cast<char*>(malloc(OBJ_BUF));
        Sgp4* sgp = new (std::nothrow) Sgp4();  // checked below (a plain new would throw and restart)
        File f = LittleFS.open(FEED_PATH, "r");
        if (buf && sgp && f) {
            sgp->site(lat, lon, 0);
            count = each_sat(f, buf, &generated, [&](int i, const Sat& s) {
                info[i] = {s.norad, {}, s.categories};
                utf8_copy(info[i].name, sizeof(info[i].name), s.name);
                if (s.norad == ISS) {
                    memcpy(iss1, s.tle1, sizeof(iss1));
                    memcpy(iss2, s.tle2, sizeof(iss2));
                    have_iss = true;
                }
                if (!(s.categories & cats)) return true;
                strlcpy(l1, s.tle1, sizeof(l1));
                strlcpy(l2, s.tle2, sizeof(l2));
                char name[16];
                strlcpy(name, s.name, sizeof(name));
                if (!sgp->init(name, l1, l2)) return true;
                if (sgp->revpday < 1.5) {  // geostationary: never rises or sets
                    sgp->findsat((unsigned long)now);
                    geo[i] = (int8_t)std::max(-90.0, std::min(90.0, sgp->satEl));
                    return true;
                }
                sgp->initpredpoint((unsigned long)now, 0.0);
                for (int k = 0; k < 8; k++) {
                    passinfo p;
                    if (!sgp->nextpass(&p, 20, false, (double)min_el)) break;
                    const uint32_t aos = jd_to_unix(p.jdstart);
                    if (aos > now + WINDOW_S || (n == MAX_PASSES && aos >= found[n - 1].aos)) break;
                    const Pass pass = {(uint8_t)i, aos, jd_to_unix(p.jdmax), jd_to_unix(p.jdstop),
                                       (uint8_t)std::max(0.0, std::min(90.0, p.maxelevation)), (uint16_t)p.azstart,
                                       (uint16_t)p.azstop, 0};
                    n = insert_pass(found, n, MAX_PASSES, pass);
                }
                vTaskDelay(1);  // let other tasks run between satellites
                return true;
            });
            if (find_key(f, "events", '[')) {
                while (n_ev < MAX_EVENTS && read_object(f, buf, OBJ_BUF)) {
                    JsonDocument doc;
                    if (buf[0] && !deserializeJson(doc, buf) && parse_event(doc.as<JsonObjectConst>(), ev[n_ev]))
                        n_ev++;
                }
            }
            // School contacts: audible here when the ISS is above the horizon at contact time.
            if (have_iss) {
                strlcpy(l1, iss1, sizeof(l1));
                strlcpy(l2, iss2, sizeof(l2));
                char name[] = "ISS";
                if (sgp->init(name, l1, l2)) {
                    // The ground track for the world map: from now on, one point a minute.
                    for (int k = 0; k < SpaceManager::TRACK_N; k++) {
                        sgp->findsat((unsigned long)(now + (uint32_t)k * SpaceManager::TRACK_STEP_S));
                        sc->track[k] = {(int16_t)lround(sgp->satLat * 10), (int16_t)lround(sgp->satLon * 10)};
                    }
                    track_ok = true;
                    for (int e = 0; e < n_ev; e++) {
                        if (ev[e].kind != EVENT_CONTACT) continue;
                        sgp->findsat((unsigned long)ev[e].start);
                        ev[e].audible_here = sgp->satEl > 0;
                    }
                }
            }
        }
        if (f) f.close();
        delete sgp;
        free(buf);
        mark_event_passes(found, n, info, ev, n_ev);

        xSemaphoreTake(mtx, portMAX_DELAY);
        memcpy(sats_, info, sizeof(SatInfo) * count);
        memcpy(passes_, found, sizeof(Pass) * n);
        memcpy(geo_el_, geo, sizeof(geo_el_));
        memcpy(track_, sc->track, sizeof(track_));
        track_start_ = track_ok ? now : 0;
        memcpy(events_, ev, sizeof(Event) * n_ev);
        view_.has_feed = count > 0;
        view_.sat_count = (uint8_t)count;
        view_.event_count = (uint8_t)n_ev;
        view_.pass_count = (uint8_t)n;
        if (generated) view_.generated_utc = generated;
        view_.passes_utc = now;
        view_.version++;
        xSemaphoreGive(mtx);

        Serial.printf("[Space] %u passes (%d satellites, %d events) in %lu ms\n", (unsigned)n, count, n_ev,
                      (unsigned long)(millis() - t0));
        for (size_t i = 0; i < n && i < 6; i++) {  // the next few, for checking against other trackers
            const time_t t = found[i].aos;
            struct tm tm;
            gmtime_r(&t, &tm);
            Serial.printf("[Space]   %02d:%02d:%02d UTC %-12s max %u deg, %u s\n", tm.tm_hour, tm.tm_min, tm.tm_sec,
                          info[found[i].sat].name, found[i].max_el, (unsigned)(found[i].los - found[i].aos));
        }
        free(sc);
        mem_stats::note_stack(mem_stats::STK_SPACE_PASS);
        passes_done = true;
        computing = false;
        mem_stats::job_end();
        vTaskDelete(NULL);
    }

    // ---- Schedule --------------------------------------------------------------------------

    static uint32_t inputs_hash() {
        const auto& c = config::get();
        uint32_t h = 2166136261u;
        auto mix = [&](const void* p, size_t n) {
            for (size_t i = 0; i < n; i++) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619u;
        };
        const auto location = location_source::resolve(c);
        mix(&c.position_source, sizeof(c.position_source));
        mix(&c.gps_fallback, sizeof(c.gps_fallback));
        mix(&c.gps_ignored, sizeof(c.gps_ignored));
        if (c.position_source == config::POSITION_GPS && !c.gps_ignored) {
            mix(location.grid, sizeof(location.grid));  // don't restart pass prediction for every 1 Hz GPS fix
        } else {
            mix(&location.lat, sizeof(location.lat));
            mix(&location.lon, sizeof(location.lon));
        }
        mix(&c.sat_categories, sizeof(c.sat_categories));
        mix(&c.sat_min_el, sizeof(c.sat_min_el));
        return h;
    }

    // Fetch and pass runs never overlap: the pass run reads the file the fetch replaces.
    static bool start_fetch() {
        // Next tick tries again (next_fetch_ms unchanged); a user write in the last 30 s comes first (fs_priority.h).
        if (computing || net_lock_busy() || fs_priority::busy(millis())) return false;
        bool expected = false;
        if (!fetching.compare_exchange_strong(expected, true)) return false;
        last_try_ms = millis();
        if (xTaskCreatePinnedToCore(fetch_task, "space_fetch", jobs::job_stack(jobs::FEED), NULL, 1, NULL, 0) != pdPASS) {
            fetching = false;
            return false;
        }
        return true;
    }

    static void start_passes() {
        if (fetching) return;
        bool expected = false;
        if (!computing.compare_exchange_strong(expected, true)) return;
        pass_inputs = inputs_hash();
        view_.computing = true;
        // 6 KB: 8 KB left 4.7 KB unused (v0.2.8 stress run).
        if (xTaskCreatePinnedToCore(pass_task, "space_passes", jobs::job_stack(jobs::PASSES), NULL, 1, NULL, 0) != pdPASS) {
            computing = false;
            view_.computing = false;
        }
    }

    void SpaceManager::init() {
        mtx = xSemaphoreCreateMutex();
        memset(geo_el_, -128, sizeof(geo_el_));
        next_fetch_ms = FIRST_FETCH_MS;
        next_pass_ms = UINT32_MAX / 2;  // set when there is a feed (cached or downloaded)
    }

    void SpaceManager::update() {
        if (!mtx) return;
        const uint32_t now_ms = millis();
        const uint32_t now = (uint32_t)time(nullptr);
        const bool clock_ok = now >= MIN_VALID_UTC;

        // A feed cached before the reboot: passes once the boot's network work is done (the update
        // check at 2 minutes needs the heap). LittleFS is mounted by core::lvgl_fs_init() at boot.
        if (!cache_checked && clock_ok && now_ms >= FIRST_FETCH_MS) {
            cache_checked = true;
            if (LittleFS.exists(FEED_PATH)) next_pass_ms = now_ms;
        }

        if (fetch_done.exchange(false)) {
            if (fetch_yielded) {
                next_fetch_ms = now_ms + YIELD_RETRY_MS;  // no failure counted: the user's write came first
            } else if (fetch_ok) {
                view_.fetched_utc = now;
                view_.failed_utc = 0;
                fail_count = 0;
                next_fetch_ms = now_ms + FETCH_EVERY_S * 1000;
                next_pass_ms = now_ms;  // new orbits and events
            } else {
                view_.failed_utc = now;
                if (fail_count < 255) fail_count++;
                next_fetch_ms = now_ms + space_retry_ms(fail_count);
            }
            view_.version++;
        }
        if (passes_done.exchange(false)) {
            view_.computing = false;
            // A fresh cached feed waits for its six hours (GitHub rebuilds it on that schedule).
            if (!view_.fetched_utc && view_.generated_utc && now - view_.generated_utc < FETCH_EVERY_S) {
                const uint32_t due_ms = now_ms + (view_.generated_utc + FETCH_EVERY_S - now) * 1000;
                if ((int32_t)(due_ms - next_fetch_ms) > 0) next_fetch_ms = due_ms;
            }
        }

        if (clock_ok && wifi_manager_is_connected() && (int32_t)(now_ms - next_fetch_ms) >= 0) start_fetch();

        if (view_.passes_utc && !computing && inputs_hash() != pass_inputs) {  // location or filters changed
            Serial.printf("[Space] inputs changed %08lx -> %08lx\n", (unsigned long)pass_inputs, (unsigned long)inputs_hash());
            pass_inputs = inputs_hash();
            next_pass_ms = now_ms;
        }
        if (clock_ok && !computing && !fetching && !net_lock_busy() && !fs_priority::busy(now_ms) &&
            (int32_t)(now_ms - next_pass_ms) >= 0) {
            next_pass_ms = now_ms + PASS_EVERY_MS;
            start_passes();
        }

        // LED pass alert, checked every 5 s.
        if (now_ms - last_alert_ms >= 5000) {
            last_alert_ms = now_ms;
            const auto& cfg = config::get();
            hw::led_rgb::PassAlert led = hw::led_rgb::PassAlert::NONE;
            if (cfg.pass_alert_enabled && view_.pass_count && xSemaphoreTake(mtx, 0) == pdTRUE) {
                const Alert a = alert_state(passes_, view_.pass_count, now, (uint32_t)cfg.pass_alert_min * 60);
                xSemaphoreGive(mtx);
                led = a == Alert::NOW ? hw::led_rgb::PassAlert::NOW
                                      : (a == Alert::SOON ? hw::led_rgb::PassAlert::SOON : hw::led_rgb::PassAlert::NONE);
            }
            hw::led_rgb::set_pass_alert(led);
        }
    }

    bool SpaceManager::files_busy() { return fetching || computing; }

    bool SpaceManager::refresh_now() {
        if (fetching || computing || (last_try_ms && millis() - last_try_ms < RETRY_MS)) return false;
        return start_fetch();
    }

    bool SpaceManager::range_rates(const space::Sat& sat, const uint32_t* t, size_t n, float* out) {
        return range_rates(sat.name, sat.tle1, sat.tle2, t, n, out);
    }

    bool SpaceManager::range_rates(const char* sat_name, const char* tle1, const char* tle2, const uint32_t* t, size_t n,
                                   float* out) {
        const auto& c = config::get();
        const auto location = location_source::resolve(c);
        const float lat = location.lat, lon = location.lon;
        // nothrow: with exceptions on, a failed plain new ends in terminate() and a restart (review 2026-12-03)
        Sgp4* sgp = new (std::nothrow) Sgp4();
        if (!sgp) return false;
        char name[16], l1[70], l2[70];  // init() takes writable strings
        strlcpy(name, sat_name, sizeof(name));
        strlcpy(l1, tle1, sizeof(l1));
        strlcpy(l2, tle2, sizeof(l2));
        bool ok = sgp->init(name, l1, l2);
        if (ok) {
            sgp->site(lat, lon, 0);
            for (size_t i = 0; i < n; i++) {  // the change in distance over 4 s
                sgp->findsat((unsigned long)(t[i] - 2));
                const double d1 = sgp->satDist;
                sgp->findsat((unsigned long)(t[i] + 2));
                out[i] = (float)((sgp->satDist - d1) / 4.0);
            }
        }
        delete sgp;
        return ok;
    }

    bool SpaceManager::load_sat(uint8_t sat_index, Sat& out) {
        if (sat_index >= MAX_SATS || fetching) return false;
        char* buf = static_cast<char*>(malloc(OBJ_BUF));
        File f = LittleFS.open(FEED_PATH, "r");
        bool found = false;
        if (buf && f) {
            each_sat(f, buf, nullptr, [&](int i, const Sat& s) {
                if (i != sat_index) return true;
                out = s;
                found = true;
                return false;
            });
        }
        if (f) f.close();
        free(buf);
        return found;
    }

    const SpaceView& SpaceManager::view() { return view_; }
    bool SpaceManager::lock(uint32_t timeout_ms) { return mtx && xSemaphoreTake(mtx, pdMS_TO_TICKS(timeout_ms)) == pdTRUE; }
    void SpaceManager::unlock() { xSemaphoreGive(mtx); }
    const SatInfo* SpaceManager::sats() { return sats_; }
    const Event* SpaceManager::events() { return events_; }
    const Pass* SpaceManager::passes() { return passes_; }
    const SpaceManager::TrackPoint* SpaceManager::iss_track() { return track_; }
    uint32_t SpaceManager::iss_track_start() { return track_start_; }
    int8_t SpaceManager::geo_elevation(uint8_t i) { return i < MAX_SATS ? geo_el_[i] : -128; }

}  // namespace services
#endif  // QRP_HAS(SATELLITES)
