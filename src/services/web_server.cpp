#include "power_save.h"
#include "../core/radio_test.h"
#include "../core/crashlog.h"
#include "../hw/addons.h"
#include "../hw/gps.h"
#include "../hw/board.h"
#include "web_server.h"
#include "mdns_lite.h"
#include "net_lock.h"
#include "web_busy.h"
#include "web_slots.h"
#include "profile_cap.h"
#include "fs_priority.h"
#include "fresh_registry.h"
#include "../ui/screens/splash.h"
#include "../core/mem_stats.h"
#include "profile_manager.h"
#include "backup_api.h"
#include "backup_crypto.h"
#include "ota_manager.h"  
#include "display_manager.h"
#include "cloud_ota.h"
#include "aprs_manager.h"
#include "dx_manager.h"        
#include "hamalert_manager.h"  
#include "../config/config.h"
#include "../config/config_validation.h"
#include "../config/config_json.h"
#include "../ui/ui.h"
#ifdef QRP_SCREEN_TOOLS
#include "../core/screen_tools.h"
#endif
#include "json_copy.h"
#include <atomic>
#include "../hw/touch.h"
#include "../ui/screens/touch_cal.h"
#include "storm_alert.h"
#include "web_data.h"
#include "../core/edition_gen.h"
#include "../core/metadata.h"
#include "../hw/sensor.h"
#include "../ui/status_bar.h"
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <Arduino.h>
#include <Update.h>  
#include <esp_arduino_version.h>
#include "../core/logo_file.h"
#include "../core/cycle_list.h"
#include "weather_manager.h"
#include "location_source.h"
#include "gps_trace.h"
#include "../core/local_time.h"
#include "../core/timekeeper.h"
#include "../core/web_files.h"
#include "../ui/status_facts.h"
#include "../hw/sdcard.h"
#include <FS.h>
#include <algorithm>
#include <new>
#include "../ui/screenshot.h"
#include "../ui/web_shot.h"
#include "../ui/factory_reset.h"
#include "../ui/board_check.h"
#include "../ui/msg_box.h"
#include "../ui/board_notice.h"
#include "../core/mem_math.h"
#include <esp_heap_caps.h>

static AsyncWebServer server(80);
using services::copy_secret;

static std::atomic<bool> flag_trigger_reboot{false};
#ifdef QRP_SCREEN_TOOLS
static std::atomic<bool> flag_debug_splash{false};  // /api/debug/splash: restart into a held splash
#endif
static std::atomic<bool> flag_splash_preview{false};  // /api/splash/preview: show it from the main loop
static std::atomic<bool> flag_trigger_ui_refresh{false};
static std::atomic<bool> flag_trigger_ota_flash{false};
static unsigned long reboot_timer_mark = 0;

// Config/profile changes are validated in the AsyncTCP task but applied on the main loop,
// so no task ever reads a half-written config (review 1.6).
static std::atomic<config::Config*> pending_config{nullptr};
static char pending_profile[25];
static std::atomic<bool> pending_profile_flag{false};
static std::atomic<bool> pending_touch_cal{false};  // POST /api/touch/calibrate -> main loop
static std::atomic<bool> pending_touch_reset{false};  // POST /api/touch/reset -> main loop
#ifdef QRP_SCREEN_TOOLS
static std::atomic<int> storm_force{-1};  // POST /api/debug/storm -> main loop
static std::atomic<int> reset_countdown{-1};
static std::atomic<int> check_pattern{-2};  // POST /api/debug/pattern -> main loop (board check pattern)
static std::atomic<bool> close_dialogs{false};  // POST /api/debug/close_dialogs -> main loop (Status panel shots)
static std::atomic<int> board_dialog{-1};  // POST /api/debug/board_notice -> main loop (dialogs only, nothing saved)
static std::atomic<bool> test_panic{false};  // POST /api/debug/panic -> main loop: checks the crash record
static std::atomic<int> check_colours{-2};  // POST /api/debug/colours -> main loop (board check squares)  // POST /api/debug/factory_reset -> main loop (dialog only)
#endif

// Digest auth on every route, user "admin" (review 1.2).
static bool authorized(AsyncWebServerRequest* r) {
    return r->authenticate("admin", config::get().admin_password);
}
#define REQUIRE_AUTH(req) do { if (!authorized(req)) { (req)->requestAuthentication(); return; } } while (0)
// For POST routes with a body handler: the body callback runs first and checks auth itself;
// this completion callback only answers unauthenticated requests. A body callback answers only after its
// own check passed: don't check again, the request may just have changed the admin password (a restore
// with the main loop applying it in between was answered 401, and the browser retried with the old one).
// Backups with secrets run PBKDF2 (~2 s) and hold several KB: refused at once while a download holds the network
// (the console asks again), before any work. The admission middleware runs only after a body handler.
static bool backup_refused(AsyncWebServerRequest* r, size_t index) {
    if (!services::net_lock_busy()) return false;
    if (index == 0) r->send(503, "application/json", "{\"status\":\"busy\"}");
    return true;
}

static void auth_gate(AsyncWebServerRequest* r) {
    if (!r->getResponse() && !authorized(r)) r->requestAuthentication();
}

// Request bodies can arrive in several TCP chunks (review 1.13). Collect them into the
// request's _tempObject (freed by the library) and return the whole body once complete.
static const size_t MAX_BODY = 8192;
static char* collect_body(AsyncWebServerRequest* r, uint8_t* data, size_t len, size_t index, size_t total) {
    if (total == 0 || total > MAX_BODY) {
        if (index == 0) r->send(413, "application/json", "{\"status\":\"too_large\"}");
        return nullptr;
    }
    if (index == 0) {
        free(r->_tempObject);
        r->_tempObject = malloc(total + 1);
    }
    char* buf = static_cast<char*>(r->_tempObject);
    if (!buf || index + len > total) return nullptr;
    memcpy(buf + index, data, len);
    if (index + len < total) return nullptr;
    buf[total] = '\0';
    return buf;
}

// The filesystem build stores the web console gzipped (scripts/gzip_data.py); the library
// serves "<path>.gz" transparently, so accept either form.
static bool www_exists(const char* path) {
    return LittleFS.exists(path) || LittleFS.exists(String(path) + ".gz");
}

static void queue_config(config::Config* staged) {
    config::sanitize(*staged, config::get());
    delete pending_config.exchange(staged);
}

void web_server_stage_config(config::Config* staged) { queue_config(staged); }

const char fallback_html[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>QRPickle Recovery Panel</title>
    <style>
        body { background: #0F0000; color: #FF3333; font-family: Verdana, Geneva, sans-serif; padding: 20px; text-align: center; }
        .box { border: 2px dashed #FF0000; padding: 20px; max-width: 450px; margin: 40px auto; background: #050000; border-radius: 8px; }
        h1 { font-family: Georgia, serif; color: #FF5555; text-align: center; }
        label { display: block; margin: 15px 0 5px; text-align: left; font-weight: bold; color: #FF8888; }
        input { width: 100%; padding: 10px; background: #1A0000; border: 1px solid #550000; color: #FF3333; box-sizing: border-box; }
        button { width: 100%; padding: 12px; margin-top: 25px; background: #FF0000; color: #000; font-weight: bold; cursor: pointer; }
    </style>
</head>
<body>
    <div class="box">
        <h1>[ FILESYSTEM FAULT ]</h1>
        <p>LittleFS partition failed to mount. Local safety fallback active.</p>
        <form action="/save-basic" method="POST">
            <label>CALLSIGN:</label> <input type="text" name="callsign" required>
            <label>GRID SQUARE:</label> <input type="text" name="grid" required>
            <label>UTC OFFSET (Hours):</label> <input type="number" name="offset" step="0.5" value="5.5" required>
            <label>WIFI SSID:</label> <input type="text" name="ssid" required>
            <label>WIFI PASSWORD:</label> <input type="password" name="pass" required>
            <button type="submit">EMERGENCY CORE FLASHDUMP</button>
        </form>
    </div>
</body>
</html>
)rawhtml";

// Custom splash logos (docs/UI_GUIDE.md, "Splash logos"): the browser
// converts, the device only checks and stores. One upload at a time.
struct LogoUpload {
    File file;
    size_t bytes = 0;
    bool too_big = false;
    bool write_failed = false;  // the file system was full (v0.4: 192 KB): never store a cut-off logo
    uint8_t hdr[core::logo::HEADER_BYTES] = {};
};
static LogoUpload logo_up;

static const char* logo_side(AsyncWebServerRequest* r) {
    if (!r->hasParam("side")) return nullptr;
    const String& s = r->getParam("side")->value();
    return s == "left" ? "left" : s == "right" ? "right"
                                               : nullptr;
}

static void logo_info(JsonObject o, const char* side) {
    char path[20];
    snprintf(path, sizeof(path), "/logos/%s.bin", side);
    File f = LittleFS.exists(path) ? LittleFS.open(path, "r") : File();  // no error log when absent
    uint8_t hdr[core::logo::HEADER_BYTES];
    uint16_t w = 0, h = 0;
    bool ok = false;
    if (f) {
        ok = core::logo::header_valid(hdr, f.read(hdr, sizeof(hdr)), f.size(), &w, &h);
        f.close();
    }
    o["custom"] = ok;
    if (ok) {
        o["w"] = w;
        o["h"] = h;
    }
}

static std::atomic<uint32_t> web_refused{0};  // requests closed for lack of memory (mem.web_refused)
static std::atomic<uint32_t> web_queued{0};  // requests sent a 503 because WEB_SLOTS were busy (mem.web_queued)
// Requests served at once (web_slots.h; measured 2026-12-11 with six asked at once).
static web_slots::Slots<3> web_slots_in_use;
static web_slots::Slots<1> web_large_in_use;  // web_slots::large(): one at a time

namespace {
#if QRP_HAS(SD)
    // The web server's SD card use waits while a download holds the network: a mounted card takes ~14-18 KB
    // that the download's TLS session may need (review 2026-12-04).
    bool sd_web_open() { return !services::net_lock_busy(); }

    void sd_web_refuse(AsyncWebServerRequest* request, hw::sdcard::Open o) {
        using hw::sdcard::Open;
        const char* why = "no card";
        if (o == Open::Busy) why = "busy";
        else if (o == Open::LowMem) why = "memory";
        else if (o == Open::NoSlot) why = "no slot";
        char body[32];
        snprintf(body, sizeof(body), "{\"error\":\"%s\"}", why);
        request->send(o == Open::Busy || o == Open::LowMem ? 503 : 404, "application/json", body);
    }

    // /api/sd/list: the newest SD_LIST_MAX screenshot names (they sort by time) and how many there are.
    constexpr int SD_LIST_MAX = 50;
    constexpr size_t SD_NAME_MAX = 48;
    struct SdList {
        char names[SD_LIST_MAX][SD_NAME_MAX];
        int n = 0;
        uint16_t total = 0;
    };

    void sd_list_add(const char* name, void* p) {
        SdList& c = *static_cast<SdList*>(p);
        if (c.total < UINT16_MAX) c.total++;
        if (strlen(name) >= SD_NAME_MAX) return;
        int slot = c.n < SD_LIST_MAX ? c.n++ : -1;
        if (slot < 0) {  // full: replace the oldest kept name
            int lo = 0;
            for (int i = 1; i < SD_LIST_MAX; i++)
                if (ui::screenshot::older(c.names[i], c.names[lo])) lo = i;
            if (ui::screenshot::older(c.names[lo], name)) slot = lo;
        }
        if (slot >= 0) strlcpy(c.names[slot], name, SD_NAME_MAX);
    }

    void sd_list_scan(fs::FS& card, void* p) { hw::sdcard::each_screenshot(card, sd_list_add, p); }

    // Deletes the screenshots sd_list_scan found (up to SD_LIST_MAX a call: async_tcp mustn't wait long); after the
    // scan, not during it (FatFs directory reads and removes don't mix). n becomes how many were removed.
    void sd_clear_scan(fs::FS& card, void* p) {
        SdList& c = *static_cast<SdList*>(p);
        sd_list_scan(card, p);
        int removed = 0;
        char path[96];
        for (int i = 0; i < c.n; i++) {
            snprintf(path, sizeof(path), "%s/%s", hw::sdcard::SHOTS_DIR, c.names[i]);
            if (card.remove(path)) removed++;
        }
        c.n = removed;
    }

    // A file from the SD card. Holds the card session (hw::sdcard::begin(), already taken) and closes the file,
    // then ends the session, when the library deletes the response: sent, or the client went away.
    class SdFileResponse : public AsyncAbstractResponse {
        fs::File file;

    public:
        SdFileResponse(const char* path, const char* name) {
            file = hw::sdcard::card().open(path, FILE_READ);
            _code = 200;
            _contentType = "image/bmp";
            _contentLength = file ? file.size() : 0;
            char disp[96];
            snprintf(disp, sizeof(disp), "attachment; filename=\"%s\"", name);
            addHeader("Content-Disposition", disp);
        }
        ~SdFileResponse() override {
            if (file) file.close();
            hw::sdcard::end();
        }
        bool _sourceValid() const override { return (bool)file; }
        size_t _fillBuffer(uint8_t* buf, size_t maxLen) override { return file.read(buf, maxLen); }
    };
#endif  // QRP_HAS(SD)
}  // namespace

void web_server_init() {
    // Called from setup() and again whenever the setup AP comes up; register routes only once.
    static bool initialized = false;
    if (initialized) return;
    initialized = true;

    WiFi.setSleep(false);
    if (LittleFS.begin()) {
        if (!LittleFS.exists("/profiles")) LittleFS.mkdir("/profiles");
    }

    // Before every route: with too little memory, close the request without building a response
    // (a failed allocation there aborts the device; mem::web_can_serve, crash 2026-11-06). More room is needed
    // while a download holds the network: its TLS session grows after the request was let in.
    server.addMiddleware([](AsyncWebServerRequest* request, ArMiddlewareNext next) {
        // Uploads (firmware, filesystem) have written their data by the time this runs (the library checks after
        // the body): refusing now would leave a written image without the trial-boot guard or the restart
        // (review 2026-12-04). Their reply is small.
        if (request->url() == "/api/system/update") {
            next();
            return;
        }
        // A body handler has answered already (its work is done): a 503 now would replace that answer, and the
        // browser would send the request again (a restore twice; after a new admin password, 401s).
        if (request->getResponse()) {
            next();
            return;
        }
        // A slot for this request until its connection closes (web_slots.h); over the cap, a 503 the console retries.
        // onDisconnect replaces the request's handler: a route or body callback that sets its own would drop this
        // release (only the update upload does, and it is let through above; a lost release frees after STALE_MS).
        const uint32_t now = millis();
        const bool counted = web_slots::counted(request->url().c_str());
        const int slot = counted ? web_slots_in_use.take(now) : -1;
        const bool large = slot >= 0 && web_slots::large(request->url().c_str());
        const int large_slot = large ? web_large_in_use.take(now) : -1;
        if (large && large_slot < 0) web_slots_in_use.give(slot);
        if (counted && (slot < 0 || (large && large_slot < 0))) {
            web_queued++;
            if (request->method() == HTTP_GET && web_busy::is_page(request->url().c_str()))
                request->send(503, "text/html", web_busy::PAGE);
            else request->send(503);
            return;
        }
        if (counted) request->onDisconnect([slot, large_slot]() {
            web_slots_in_use.give(slot);
            web_large_in_use.give(large_slot);
        });
        const uint32_t free_b = heap_caps_get_free_size(MALLOC_CAP_8BIT);
        const uint32_t block = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        if (!mem::web_can_serve(free_b, block, services::net_lock_busy(), services::net_lock_start_free())) {
            web_refused++;
            // Room for a reply now (only the download's peak would be short): a small 503. The console's requests
            // retry it and its files reload the page; a page gets one that reloads itself (web_busy.h). abort()
            // only when even that could fail: aborting often races AsyncTCP's queued receive events (panic in
            // tcp_recved on a freed connection, stress run 2026-12-04).
            if (!mem::web_can_serve(free_b, block)) request->abort();
            else if (request->method() == HTTP_GET && web_busy::is_page(request->url().c_str()))
                request->send(503, "text/html", web_busy::PAGE);  // a ~200 B copy (the byte-buffer overload takes 2.9 KB)
            else request->send(503);
            return;
        }
        next();
    });

    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        if (www_exists("/www/index.html")) request->send(LittleFS, "/www/index.html", "text/html");
        else request->send(200, "text/html", fallback_html);
    });

    server.on("/style.css", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        if (www_exists("/www/style.css")) request->send(LittleFS, "/www/style.css", "text/css");
        else request->send(404, "text/plain", "CSS Missing");
    });

    // Favicon: the International amateur radio symbol (public domain; assets/img/SOURCES.md).
    server.on("/favicon.svg", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (www_exists("/www/favicon.svg")) request->send(LittleFS, "/www/favicon.svg", "image/svg+xml");
        else request->send(404, "text/plain", "Icon Missing");
    });

    server.on("/app.js", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        if (www_exists("/www/app.js")) request->send(LittleFS, "/www/app.js", "application/javascript");
        else request->send(404, "text/plain", "JS Missing");
    });

    // Asks again when a request gets a 503 during a download (v0.3.7); loaded before app.js.
    server.on("/busy_retry.js", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (www_exists("/www/busy_retry.js")) request->send(LittleFS, "/www/busy_retry.js", "application/javascript");
        else request->send(404, "text/plain", "JS Missing");
    });

    server.on("/board_report.js", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (www_exists("/www/board_report.js")) request->send(LittleFS, "/www/board_report.js", "application/javascript");
        else request->send(404, "text/plain", "JS Missing");
    });

    // The board list (generated from boards/boards.toml by scripts/gen_boards.py).
    server.on("/boards.json", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (www_exists("/www/boards.json")) request->send(LittleFS, "/www/boards.json", "application/json");
        else request->send(404, "application/json", "{\"boards\":[]}");
    });

    server.on("/logo.js", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (www_exists("/www/logo.js")) request->send(LittleFS, "/www/logo.js", "application/javascript");
        else request->send(404, "text/plain", "JS Missing");
    });

    server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        doc["uptime"] = millis() / 1000;
        doc["reset_reason"] = (int)esp_reset_reason();
        if (config::get().auto_brightness && services::display_manager::light_raw() >= 0) {
            JsonObject light = doc["light"].to<JsonObject>();  // auto-brightness: the sensor and what it set (every 15 s)
            light["raw"] = services::display_manager::light_raw();
            light["backlight"] = services::display_manager::light_pwm();
        }
        {
            // The previous boot's panic (src/core/crashlog.cpp): addresses for addr2line with that build's ELF,
            // and the tasks' last breadcrumbs, as [CRASHLOG] printed them on serial.
            crashlog::Panic p;
            if (crashlog::previous_panic(p)) {
                JsonObject crash = doc["crash"].to<JsonObject>();
                crash["core"] = p.core;
                JsonArray bt = crash["backtrace"].to<JsonArray>();
                char hex[12];
                for (int i = 0; i < p.depth; i++) {
                    snprintf(hex, sizeof(hex), "0x%08lx", (unsigned long)p.pc[i]);
                    bt.add(hex);
                }
            }
            uint16_t step;
            uint32_t ms;
            if (crashlog::previous_step(0, step, ms)) {
                JsonObject steps = doc["crash_steps"].to<JsonObject>();
                for (int i = 0; i < crashlog::SLOT_COUNT; i++)
                    if (crashlog::previous_step(i, step, ms) && step) steps[crashlog::slot_name(i)] = step;
            }
        }
        services::fresh::to_json(doc["fresh"].to<JsonObject>());  // per-source data age and state (fresh_registry.h)
        JsonObject links = doc["links"].to<JsonObject>();  // background connections (diagnostics)
        links["aprs"] = services::AprsManager::is_connected();
        links["hamalert"] = services::HamAlertManager::is_connected();
        links["hamalert_json"] = services::HamAlertManager::json_spots();  // JSON spots read since boot
        links["hamalert_json_rejected"] = services::HamAlertManager::json_rejected();  // not understood
        links["dx"] = (int)services::DxManager::get_status();  // 0 off .. 4 connected  // esp_reset_reason_t: 1 power-on, 3 software, 4 panic
        {
            JsonObject board = doc["board"].to<JsonObject>();  // for reports and tests (no secrets)
            board["id"] = hw::board::active().id;
            board["decision"] = hw::rules::decision_name(hw::board::selection().decision);
            board["warn_mismatch"] = hw::board::selection().warn_mismatch;
        }
        doc["ui_page"] = static_cast<int>(ui::ui_active_page());  // ui::LocalPage (tests, screen cycling)
        doc["heap"] = ESP.getFreeHeap();
        const auto& m = mem_stats::get();  // main loop: every 5 s (heap_min_free and low: every pass)
        JsonObject mem = doc["mem"].to<JsonObject>();
        mem["heap_free"] = m.heap_free;  // 8-bit (byte-addressable); "heap" above also counts IRAM
        mem["heap_min_free"] = m.heap_min_free;  // the lowest measured (v0.4; mem_stats.h)
        mem["heap_min_worst"] = m.heap_min_worst;  // ESP-IDF's per-region sum: a worst case, never a reading
        JsonObject failed = mem["alloc_failed"].to<JsonObject>();  // allocations the heap couldn't meet
        failed["count"] = m.alloc_failed;
        failed["last_size"] = m.alloc_failed_size;
        failed["last_caps"] = m.alloc_failed_caps;
        failed["last_at_s"] = m.alloc_failed_at_s;
        JsonObject low = mem["low"].to<JsonObject>();  // when heap_min_free happened (v0.3.5)
        low["at_s"] = m.low_at_s;
        low["page"] = m.low_page;
        low["job"] = (const char*)m.low_job;
        low["step"] = m.low_step;
        low["net"] = (const char*)m.low_net;
        mem["largest_block"] = m.largest_block;
        mem["largest_block_min"] = m.largest_block_min;
        mem["lvgl_total"] = m.lvgl_total;
        mem["lvgl_used"] = m.lvgl_used;
        mem["lvgl_max_used"] = m.lvgl_max_used;
        mem["frag_pct"] = mem::frag_pct(m.heap_free, m.largest_block);
        mem["web_refused"] = web_refused.load();
        mem["web_queued"] = web_queued.load();
        mem["netlock_restart"] = services::net_lock_last_stuck();  // task that held the network > 180 s
        JsonObject pages = mem["lvgl_page_peak"].to<JsonObject>();  // ui::LocalPage number -> bytes
        for (int i = 0; i < mem_stats::PAGES; i++)
            if (mem_stats::lvgl_page_peak(i)) pages[String(i)] = mem_stats::lvgl_page_peak(i);
        JsonArray jobs = mem["jobs"].to<JsonArray>();  // last downloads/calculations, oldest first
        for (int i = 0; i < mem_stats::job_count(); i++) {
            const auto& j = mem_stats::job(i);
            JsonArray r = jobs.add<JsonArray>();  // name, ms, free before/min/after, largest before/min/after
            r.add(j.name);
            r.add(j.ms);
            r.add(j.free_before);
            r.add(j.free_min);
            r.add(j.free_after);
            r.add(j.largest_before);
            r.add(j.largest_min);
            r.add(j.largest_after);
        }
        JsonObject stk = mem["stack_free"].to<JsonObject>();  // bytes never used, lowest seen
        for (int i = 0; i < mem_stats::STK_COUNT; i++) {
            const auto slot = (mem_stats::StackSlot)i;
            if (mem_stats::stack_free(slot)) stk[mem_stats::stack_name(slot)] = mem_stats::stack_free(slot);
        }
        doc["rssi"] = WiFi.isConnected() ? WiFi.RSSI() : 0;
        doc["ip"] = WiFi.localIP().toString();
        doc["time_source"] = timekeeper_source_name();
        doc["time_valid"] = timekeeper_has_time();
        doc["time_holdover"] = timekeeper_in_holdover();
        {
            int32_t off = 0;
            uint32_t at = 0;
            if (timekeeper_rtc_offset(off, at)) {  // the RTC's drift check (TASKS, Slice 3)
                doc["rtc_off_s"] = off;
                doc["rtc_off_at"] = at;
            }
        }
        if (timekeeper_has_time()) doc["utc_epoch"] = timekeeper_utc_epoch();
        {
            char name[40];  // <name>.local in use (the Device name, or name-2 when another device had it)
            services::mdns_lite::name(name, sizeof(name));
            doc["mdns_name"] = name;
        }
        {
            float volts, ma;
            uint32_t age_ms;
            if (hw::addons::ina219_last(volts, ma, age_ms)) {  // v0.4 Portable: the INA219 in the battery's + lead
                JsonObject bat = doc["battery"].to<JsonObject>();
                bat["v"] = serialized(String(volts, 3));
                bat["ma"] = serialized(String(ma, 1));  // + discharging, - charging
                bat["age_ms"] = age_ms;
            }
        }
        {
            const hw::gps::Status g = hw::gps::status();  // v0.4: the GPS on the board's gps.rx (hw/gps.h)
            JsonObject gps = doc["gps"].to<JsonObject>();
            gps["state"] = hw::gps::state_name(g.state);
            gps["sats"] = g.sats;
            gps["lines"] = g.good;
            gps["bad_lines"] = g.bad;
            gps["fix"] = g.fix;
            gps["position_usable"] = g.position_usable;
            gps["utc_valid"] = g.utc_valid;
            gps["has_utc"] = g.have_utc;
            if (g.have_utc) {
                gps["utc_epoch"] = g.utc_epoch;
                gps["utc_age_ms"] = g.utc_age_ms;
            }
            gps["has_position"] = g.have_position;
            if (g.have_position) {
                gps["lat"] = g.lat_e6 / 1000000.0f;
                gps["lon"] = g.lon_e6 / 1000000.0f;
                gps["position_age_ms"] = g.position_age_ms;
                char grid[7] = "";
                if (services::sun::latlon_to_grid(g.lat_e6 / 1000000.0f, g.lon_e6 / 1000000.0f, grid))
                    gps["grid"] = grid;
                if (g.position_usable) {
                    if (g.speed_kn10 >= 0) gps["speed_knots"] = g.speed_kn10 / 10.0f;
                    if (g.course10 >= 0) gps["course_deg"] = g.course10 / 10.0f;
                }
            }
            gps["satellites_in_view"] = g.satellites_in_view;
            gps["gga_age_ms"] = g.have_gga ? g.gga_age_ms : 0;
            gps["gsv_age_ms"] = g.have_gsv ? g.gsv_age_ms : 0;
            if (g.have_gsv) {
                JsonArray sats = gps["satellites"].to<JsonArray>();
                for (uint8_t i = 0; i < g.satellite_records; i++) {
                    JsonObject sat = sats.add<JsonObject>();
                    sat["id"] = g.satellite[i].id;
                    if (g.satellite[i].elevation >= 0) sat["elevation"] = g.satellite[i].elevation;
                    sat["azimuth"] = g.satellite[i].azimuth;
                    if (g.satellite[i].has_snr) sat["snr"] = g.satellite[i].snr;
                }
            }
            gps["quality"] = g.quality;
            if (g.hdop10 >= 0) gps["hdop"] = g.hdop10 / 10.0f;
            if (g.have_alt) gps["altitude_m"] = g.alt_dm / 10.0f;

            auto location = services::location_source::resolve(config::get(), g);
            JsonObject pos = doc["position"].to<JsonObject>();
            pos["source"] = services::location_source::kind_name(location.kind);
            pos["valid"] = location.valid;
            pos["fresh"] = location.fresh;
            pos["grid"] = location.grid;
            if (location.valid) {
                pos["lat"] = location.lat;
                pos["lon"] = location.lon;
            }
            if (location.kind == services::location_source::Kind::GpsLive ||
                location.kind == services::location_source::Kind::GpsLast)
                pos["age_ms"] = location.age_ms;
            const auto trace = services::gps_trace::snapshot();
            pos["motion"] = services::gps_trace::motion_name(trace.motion);
            pos["trace_state"] = services::gps_trace::state_name(trace.state);
        }
        if (QRP_HAS(RTC)) doc["clock"] = hw::addons::ds3231_address() ? "found" : "not fitted";  // v0.4 DS3231
        if (QRP_HAS(BATTERY)) doc["battery_fitted"] = hw::addons::ina219_address() != 0;  // battery: the reading
        doc["sensor_online"] = sensor_is_online();  // review 5.1: null instead of a fake 0
        if (sensor_is_online()) {
            doc["temp"] = sensor_get_temp();
            doc["humidity"] = sensor_get_humidity();
            doc["pressure"] = sensor_get_pressure();
        } else {
            doc["temp"] = nullptr;
            doc["humidity"] = nullptr;
            doc["pressure"] = nullptr;
        }
        doc["fw_name"] = meta::FW_NAME;
        doc["fw_version"] = meta::FW_VERSION;
        doc["edition"] = meta::FW_EDITION_ID;  // v0.4: the build's edition and the options built in
        {
            JsonArray opts = doc["options"].to<JsonArray>();
            for (const auto& o : core::edition::OPTIONS)
                if (o.built) opts.add(o.id);
        }
        doc["author_call"] = meta::AUTHOR_CALL;
        if (const char* wf = web_files::version()) doc["web_files"] = wf;  // "" = before v0.3.5 (core/web_files.h)
        else doc["web_files"] = nullptr;
        {  // what needs the owner: the CYD's Status panel rule (ui/status_summary.h), for the console's status strip
            const char* ids[ui::status::MAX_NEEDS];
            JsonArray need = doc["attention"].to<JsonArray>();
            const size_t n = ui::status::needs(ui::status::device_facts(), ids, ui::status::MAX_NEEDS);
            for (size_t i = 0; i < n; i++) need.add(ids[i]);
        }
        {  // power save in force (services/power_save.h); auto: the battery stepped it up
            static const char* const LEVEL[] = {"off", "saver", "max"};
            JsonObject p = doc["power"].to<JsonObject>();
            p["level"] = LEVEL[services::power_save::level()];
            p["auto"] = services::power_save::automatic();
        }
        {  // the station's time zone and ground elevation as the weather service reported them (v0.3.5)
            JsonObject tz = doc["tz"].to<JsonObject>();
            tz["known"] = local_time::auto_known();
            char tz_name[40];
            local_time::auto_name(tz_name, sizeof(tz_name));
            tz["name"] = (const char*)tz_name;
            tz["offset_s"] = local_time::auto_offset_s();
            tz["in_use_min"] = local_time::offset_min();
            JsonObject wx = doc["wx"].to<JsonObject>();
            wx["source"] = services::weather_manager::source_name();
            wx["key_missing"] = config::wx_key_missing(config::get());  // OpenWeather chosen, no key: Open-Meteo in use
            float elev;
            if (services::weather_manager::ground_elevation_m(elev)) wx["elevation_m"] = lroundf(elev);
            else wx["elevation_m"] = nullptr;
        }
        char lvgl_ver[16];
        snprintf(lvgl_ver, sizeof(lvgl_ver), "v%d.%d.%d", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
        doc["ver_lvgl"] = lvgl_ver;
        doc["ver_json"] = "v" ARDUINOJSON_VERSION;
        doc["ver_core"] = "v" + String(ESP_ARDUINO_VERSION_MAJOR) + "." + String(ESP_ARDUINO_VERSION_MINOR) + "." + String(ESP_ARDUINO_VERSION_PATCH);
        doc["ver_idf"]  = String(esp_get_idf_version());
        serializeJson(doc, *response);
        request->send(response);
    });

#if QRP_HAS(GPS)
    server.on("/api/gps/traces", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const auto trace = services::gps_trace::snapshot();
        JsonDocument doc;
        doc["state"] = services::gps_trace::state_name(trace.state);
        doc["motion"] = services::gps_trace::motion_name(trace.motion);
        doc["writes"] = trace.writes;
        doc["failures"] = trace.failures;
        doc["path"] = services::gps_trace::PATH;
        JsonArray rows = doc["recent"].to<JsonArray>();
        for (uint8_t i = 0; i < trace.recent_count; i++) {
            const auto& p = trace.recent[i];
            JsonObject row = rows.add<JsonObject>();
            row["elapsed_s"] = p.elapsed_s;
            if (p.utc) row["utc"] = p.utc;
            row["lat"] = p.lat_e6 / 1000000.0f;
            row["lon"] = p.lon_e6 / 1000000.0f;
            if (p.speed_kn10 >= 0) row["speed_knots"] = p.speed_kn10 / 10.0f;
        }
        AsyncResponseStream* response = request->beginResponseStream("application/json");
        serializeJson(doc, *response);
        request->send(response);
    });
#endif

    // The board (v0.3.2): what was detected and the "board" setting. Not part of /api/config, profiles
    // or backups (it describes the hardware); changing it restarts the board.
    server.on("/api/board", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        JsonDocument doc;
        hw::board::to_json(doc.to<JsonObject>());
        AsyncResponseStream* response = request->beginResponseStream("application/json");
        serializeJson(doc, *response);
        request->send(response);
    });

#if QRP_HAS(BATTERY)
    // The web console's Battery page (v0.4 Portable): the reading, the trend and the last 24 h as 5-minute averages
    // (millivolts and tenths of a mA, oldest first; 0 mV: no reading in that slot).
    server.on("/api/battery/reset_lowest", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        hw::addons::battery_reset_lowest();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // After /api/battery/reset_lowest: the library also matches "/api/battery/<anything>" to "/api/battery".
    server.on("/api/battery", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        using Slot = hw::battery::History::Slot;
        auto* slots = static_cast<Slot*>(malloc(hw::battery::History::BYTES));
        hw::addons::BatteryView b;
        // History is optional: still return monitor presence and a fresh current reading if it cannot be copied.
        const bool history_available = hw::addons::battery_view(b, slots);
        // Sized once (each slot at most "65535," and "-32768,"): growing it a few bytes at a time copied the whole
        // answer ~300 times. Integers only: no float formatting on async_tcp's small stack.
        AsyncResponseStream* r = request->beginResponseStream("application/json", hw::battery::History::SLOTS * 13 + 256);
        r->printf("{\"fitted\":%s,\"history_available\":%s", b.fitted ? "true" : "false",
                  history_available ? "true" : "false");
        if (b.now) r->printf(",\"mv\":%ld,\"ma10\":%ld,\"percent\":%d", lroundf(b.v * 1000), lroundf(b.ma * 10), b.percent);
        if (history_available) {
            r->printf(",\"minutes_left\":%d", b.minutes_left);
            if (b.have_lowest) r->printf(",\"lowest_mv\":%ld,\"lowest_ago_s\":%lu", lroundf(b.lowest_v * 1000), (unsigned long)b.lowest_ago_s);
            r->printf(",\"used_mah\":%ld,\"charged_mah\":%ld,\"slot_s\":%lu,\"newest_age_s\":%lu,\"slots_mv\":[", lroundf(b.used_mah),
                      lroundf(b.charged_mah), (unsigned long)hw::battery::History::SLOT_S, (unsigned long)b.newest_age_s);
            for (uint16_t k = 0; k < b.count; k++) r->printf(k ? ",%u" : "%u", (unsigned)slots[k].mv);
            r->print("],\"slots_ma10\":[");
            for (uint16_t k = 0; k < b.count; k++) r->printf(k ? ",%d" : "%d", (int)slots[k].ma10);
            r->print("]");
        }
        r->print("}");
        free(slots);
        request->send(r);
    });
#endif  // QRP_HAS(BATTERY)

    server.on("/api/board", HTTP_POST, auth_gate, nullptr,
              [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
                  if (!authorized(request)) return;
                  const char* body = collect_body(request, data, len, index, total);
                  if (!body) return;
                  JsonDocument doc;
                  char board[sizeof(config::Config::board)] = "";
                  if (deserializeJson(doc, body, total) || !doc["board"].is<const char*>()) {
                      request->send(400, "application/json", "{\"status\":\"malformed\"}");
                      return;
                  }
                  services::copy_str(board, doc["board"]);
                  if (!config::is_valid_board_setting(board)) {
                      request->send(400, "application/json", "{\"status\":\"unknown_board\"}");
                      return;
                  }
                  auto* c = new config::Config(config::get());
                  strlcpy(c->board, board, sizeof(c->board));
                  const bool restart = config::board_changed(config::get(), *c);
                  queue_config(c);
                  request->send(200, "application/json",
                                restart ? "{\"status\":\"success\",\"restart\":true}" : "{\"status\":\"success\"}");
              });

    server.on("/api/config", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        const auto& c = config::get();
        doc["fw_name"] = meta::FW_NAME;
        doc["fw_version"] = meta::FW_VERSION;
        doc["author_call"] = meta::AUTHOR_CALL;

        // Secrets are never returned (review 1.3): "" plus "<key>_set"; the UI sends "" to keep them.
        config::to_json(c, doc.as<JsonObject>(), config::Secrets::Mask);

        serializeJson(doc, *response);
        request->send(response);
    });

#if QRP_HAS(PROFILES)
    server.on("/api/profiles/get", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        if (request->hasParam("name") && config::is_valid_profile_name(request->getParam("name")->value().c_str())) {
            String name = request->getParam("name")->value();
            config::Config p;
            if (services::profile_manager::read_profile(name.c_str(), p, services::profile_manager::Secrets::Own)) {
                AsyncResponseStream *response = request->beginResponseStream("application/json");
                JsonDocument doc;
                config::to_json(p, doc.to<JsonObject>(), config::Secrets::Mask);
                serializeJson(doc, *response);
                request->send(response);
                return;
            }
        }
        request->send(404, "application/json", "{\"status\":\"not_found\"}");
    });
#endif  // QRP_HAS(PROFILES)

    server.on("/api/config/save", HTTP_POST, auth_gate, nullptr,
             [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
                 if (!authorized(request)) return;
                 const char* body = collect_body(request, data, len, index, total);
                 if (!body) return;  // more chunks to come (or rejected as too large)
                 JsonDocument doc;
                 DeserializationError err = deserializeJson(doc, body, total);
                 if (!err) {
                     auto* c = new config::Config(config::get());
                     config::from_json(*c, doc.as<JsonObjectConst>());
                     copy_secret(c->admin_password, doc["admin_pw"]);  // sanitize() keeps the old one unless 8..16 printable chars
                     config::sanitize(*c, config::get());
                     const bool restart = config::wifi_changed(config::get(), *c);  // web_server_update() restarts
                     queue_config(c);
                     request->send(200, "application/json",
                                   restart ? "{\"status\":\"success\",\"restart\":true}" : "{\"status\":\"success\"}");
                 } else {
                     request->send(400, "application/json", "{\"status\":\"malformed\"}");
                 }
             });

#if QRP_HAS(PROFILES)
    server.on("/api/profiles", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        JsonArray array = doc.to<JsonArray>();
        auto list = services::profile_manager::get_profile_list();
        for (const auto& name : list) array.add(name);
        serializeJson(doc, *response);
        request->send(response);
    });
#endif  // QRP_HAS(PROFILES)

#if QRP_HAS(PROFILES)
    server.on("/api/profiles/save", HTTP_POST, auth_gate, nullptr,
             [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
                 if (!authorized(request)) return;
                 const char* body = collect_body(request, data, len, index, total);
                 if (!body) return;  // more chunks to come (or rejected as too large)
                 JsonDocument doc;
                 DeserializationError err = deserializeJson(doc, body, total);
                 if (!err && doc["name"].is<const char*>() && config::is_valid_profile_name(doc["name"].as<const char*>()) && !doc["config"].isNull()) {
                     String p_name = doc["name"].as<String>();
                     using SR = services::profile_manager::SaveResult;
                     const SR res = services::profile_manager::save_profile_from_json(p_name.c_str(), doc["config"].as<JsonObjectConst>(), doc["restore"] | false);
                     if (res == SR::Ok) {
                         request->send(200, "application/json", "{\"status\":\"success\"}");
                         return;
                     }
                     if (res == SR::Full) {  // v0.4: the console tells the user to delete one first
                         char reply[40];
                         snprintf(reply, sizeof(reply), "{\"status\":\"full\",\"max\":%u}", (unsigned)services::profile_cap::MAX_PROFILES);
                         request->send(409, "application/json", reply);
                         return;
                     }
                 }
                 request->send(400, "application/json", "{\"status\":\"failed\"}");
             });
#endif  // QRP_HAS(PROFILES)

    // Backups with secrets (v0.3.7): sealed and opened on the CYD (backup_api.h). ?device=1: the CYD's own key,
    // used by the console's filesystem upload to keep the profiles' secrets. The restore route isn't under
    // /api/backup/secrets/: the server matches routes by prefix, so the backup route would answer it.
    server.on("/api/backup/secrets", HTTP_POST, auth_gate, nullptr,
              [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
                  if (!authorized(request)) return;
                  if (backup_refused(request, index)) return;
                  const char* body = collect_body(request, data, len, index, total);
                  if (!body) return;
                  JsonDocument doc;
                  if (deserializeJson(doc, body, total)) {
                      request->send(400, "application/json", "{\"status\":\"malformed\"}");
                      return;
                  }
                  const bool device = request->hasParam("device") && request->getParam("device")->value() == "1";
                  char pass[services::backup_api::PASS_MAX + 2] = "";
                  copy_secret(pass, doc["passphrase"]);
                  String out;
                  // An edition without backups keeps only the device key (the filesystem upload's profile secrets).
                  const int code = QRP_HAS(BACKUP) || device ? services::backup_api::make(pass, device, out) : 404;
                  services::backup::wipe(pass, sizeof(pass));
                  services::backup::wipe(const_cast<char*>(body), total);  // the passphrase in the request body
                  if (out.isEmpty()) out = "{\"status\":\"not_found\"}";  // an edition without backups
                  request->send(code, "application/json", out);
              });

    server.on("/api/backup/restore", HTTP_POST, auth_gate, nullptr,
              [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
                  if (!authorized(request)) return;
                  if (backup_refused(request, index)) return;
                  const char* body = collect_body(request, data, len, index, total);
                  if (!body) return;
                  JsonDocument doc;
                  if (deserializeJson(doc, body, total)) {
                      request->send(400, "application/json", "{\"status\":\"malformed\"}");
                      return;
                  }
                  const bool device = request->hasParam("device") && request->getParam("device")->value() == "1";
                  String out;
                  const bool check = request->hasParam("check") && request->getParam("check")->value() == "1";
                  const int code = QRP_HAS(BACKUP) || device
                                       ? services::backup_api::restore(doc.as<JsonObjectConst>(), device, out, check)
                                       : 404;
                  services::backup::wipe(const_cast<char*>(body), total);  // the passphrase in the request body
                  if (out.isEmpty()) out = "{\"status\":\"not_found\"}";  // an edition without backups
                  request->send(code, "application/json", out);
              });

#if QRP_HAS(PROFILES)
    server.on("/api/profiles/load", HTTP_POST, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        if (request->hasParam("name")) {
            String name = request->getParam("name")->value();
            config::Config probe;
            if (services::profile_manager::read_profile(name.c_str(), probe, services::profile_manager::Secrets::Own)) {
                strncpy(pending_profile, name.c_str(), sizeof(pending_profile) - 1);
                pending_profile[sizeof(pending_profile) - 1] = '\0';
                pending_profile_flag = true;  // applied on the main loop
                request->send(200, "application/json", "{\"status\":\"success\"}");
                return;
            }
        }
        request->send(404, "application/json", "{\"status\":\"not_found\"}");
    });
#endif  // QRP_HAS(PROFILES)

#if QRP_HAS(PROFILES)
    server.on("/api/profiles/delete", HTTP_POST, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        if (request->hasParam("name") && services::profile_manager::delete_profile(request->getParam("name")->value().c_str())) {
            request->send(200, "application/json", "{\"status\":\"success\"}");
            return;
        }
        request->send(404, "application/json", "{\"status\":\"not_found\"}");
    });
#endif  // QRP_HAS(PROFILES)

#if QRP_HAS(APRS_MSG)
    server.on("/api/aprs/send", HTTP_POST, auth_gate, nullptr,
             [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
                 if (!authorized(request)) return;
                 const char* body = collect_body(request, data, len, index, total);
                 if (!body) return;  // more chunks to come (or rejected as too large)
                 JsonDocument doc;
                 DeserializationError err = deserializeJson(doc, body, total);

                 if (!err && doc["target"].is<const char*>() && doc["message"].is<const char*>()) {
                     String target = doc["target"].as<String>();
                     String message = doc["message"].as<String>();
                     services::AprsManager::send_message(target.c_str(), message.c_str(), false);
                     request->send(200, "application/json", "{\"status\":\"success\"}");
                 } else {
                     request->send(400, "application/json", "{\"status\":\"failed\",\"error\":\"Invalid JSON payload\"}");
                 }
             }
    );
#endif  // QRP_HAS(APRS_MSG)

#if QRP_HAS(APRS_MSG)
    server.on("/api/aprs/messages", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;
        JsonArray arr = doc.to<JsonArray>();

        // A copy on the heap: 800 B on this task's 6 KB stack would eat most of its headroom.
        auto* msgs = (services::AprsMessage*)malloc(10 * sizeof(services::AprsMessage));
        const size_t count = msgs ? services::AprsManager::copy_messages(msgs, 10, false) : 0;  // the CYD's list still redraws
        for (size_t i = 0; i < count; i++) {
            JsonObject obj = arr.add<JsonObject>();
            obj["from"] = msgs[i].from;  // char arrays: the document keeps copies
            obj["text"] = msgs[i].text;
        }
        free(msgs);

        serializeJson(doc, *response);
        request->send(response);
    });
#endif  // QRP_HAS(APRS_MSG)

    // The console's screen pages (v0.4): a snapshot the main loop built (web_data.h). None from the last 3 s yet:
    // 202, and the console asks again in a moment; its last try (&old=1) takes one up to a minute old (the main loop
    // skips building while a download needs the memory). The filler holds the snapshot until the answer is sent.
    server.on("/api/screen", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        web_data::Page page;
        const AsyncWebParameter* id = request->getParam("id");
        if (!id || !web_data::page_from(id->value().c_str(), page) || !web_data::built(page))
            return request->send(404);
        web_data::ask(page);
        auto snap = web_data::get(page, request->hasParam("old") ? 60000 : 3000);
        if (!snap) return request->send(202, "application/json", "{\"wait\":1}");
        const size_t len = snap->len;
        AsyncWebServerResponse* r = request->beginResponse(
            "application/json", len, [snap](uint8_t* out, size_t max, size_t index) -> size_t {
                if (index >= snap->len) return 0;
                const size_t n = snap->len - index < max ? snap->len - index : max;
                memcpy(out, snap->text + index, n);
                return n;
            });
        r->addHeader("Cache-Control", "no-store");
        request->send(r);
    });

    // What the CYD shows, as a BMP (v0.4, every edition; ui/web_shot.h): the main loop redraws it band by band as the
    // browser reads it, and the filler waits for each band. One at a time: 503 while one runs.
#if QRP_HAS(WEB_SHOT)
    server.on("/api/screenshot", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const uint32_t shot = ui::web_shot::begin();
        if (!shot) return request->send(503, "application/json", "{\"status\":\"busy\"}");
        AsyncWebServerResponse* r = request->beginResponse(
            "image/bmp", ui::web_shot::TOTAL,
            [shot, padded = false](uint8_t* out, size_t max, size_t index) mutable -> size_t {
                const size_t n = ui::web_shot::fill(shot, out, max, index);
                if (n || padded || !max) return n;
                // Ended short: one more byte, so that its acknowledgement makes the library ask again, get the 0 and
                // close the connection. A 0 answered to a poll left it open with nothing in flight, and the browser
                // waited for the missing bytes until its own time limit (2026-12-11).
                padded = true;
                out[0] = 0;
                return 1;
            });
        r->addHeader("Cache-Control", "no-store");
        request->send(r);
    });
#endif  // QRP_HAS(WEB_SHOT)

#ifdef QRP_SCREEN_TOOLS
    // Screenshot build only (cyd-screens): tools/device_screens.py drives these.
    server.on("/api/debug/screen", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (!request->hasParam("page")) {
            request->send(400);
            return;
        }
        int page = request->getParam("page")->value().toInt();
        int theme = request->hasParam("theme") ? request->getParam("theme")->value().toInt() : -1;
        if (page < 0 || page > ui::PAGE_GPS || theme > config::THEME_ID_MAX) {
            request->send(400);
            return;
        }
        screen_tools::request_page(page, theme);
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // Band n of a screenshot: POST renders it, GET downloads it (404 until it's ready).
    // Tap at x/y (tabs, menu, buttons) and the splash hold, for tools/device_screens.py.
    server.on("/api/debug/tap", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (!request->hasParam("x") || !request->hasParam("y")) {
            request->send(400);
            return;
        }
        screen_tools::request_tap(request->getParam("x")->value().toInt(), request->getParam("y")->value().toInt());
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    server.on("/api/debug/splash", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (request->hasParam("release")) {
            screen_tools::release_splash();
            request->send(200, "application/json", "{\"status\":\"released\"}");
            return;
        }
        request->send(200, "application/json", "{\"status\":\"rebooting into the splash\"}");
        flag_debug_splash = true;  // restart from the main loop after the response went out
    });
    // Thunderstorm alert state for screenshots: state=none|now|soon.
    server.on("/api/debug/storm", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const String st = request->hasParam("state") ? request->getParam("state")->value() : "none";
        storm_force = st == "now" ? 1 : st == "soon" ? 2
                                                     : 0;
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // Reports the web files as needing an upload (1) or as they are (0): the Status panel's WEB FILES row.
    server.on("/api/debug/web_files", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        ui::status::debug_force_web_files(request->hasParam("on") && request->getParam("on")->value() == "1");
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // Closes every open dialog (the Status panel between screenshots).
    server.on("/api/debug/close_dialogs", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        close_dialogs = true;
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // Crashes the board on purpose (a null write on the main loop) to check the crash record in /api/status.
    server.on("/api/debug/panic", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        test_panic = true;
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // The board check's test pattern for screenshots (n=0..3, -1 closes it); nothing is saved.
    server.on("/api/debug/pattern", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const int n = request->hasParam("n") ? request->getParam("n")->value().toInt() : 0;
        check_pattern = n < -1 ? -1 : n > 3 ? 3
                                            : n;
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // The board check's colour squares for screenshots (n=0..3, -1 closes them); nothing is saved.
    server.on("/api/debug/colours", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const int n = request->hasParam("n") ? request->getParam("n")->value().toInt() : 0;
        check_colours = n < -1 ? -1 : n > 3 ? 3
                                            : n;
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // The board check's dialogs for screenshots (n=0 confirm, 1 mismatch, 2 report code); nothing is saved.
    server.on("/api/debug/board_notice", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const int n = request->hasParam("n") ? request->getParam("n")->value().toInt() : 0;
        board_dialog = n < 0 ? 0 : n > 2 ? 2
                                         : n;
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // The factory reset countdown dialog for screenshots (left=1..5); nothing is erased.
    server.on("/api/debug/factory_reset", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const int left = request->hasParam("left") ? request->getParam("left")->value().toInt() : 4;
        reset_countdown = left < 1 ? 1 : left > 5 ? 5
                                                  : left;
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    // Touch calibration screen (step=cross|check) and Settings scrolled to the Touch row.
    server.on("/api/debug/touch_cal", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const bool check = request->hasParam("step") && request->getParam("step")->value() == "check";
        screen_tools::request_touch_cal(check);
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    server.on("/api/debug/settings_touch", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        screen_tools::request_settings_touch();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    server.on("/api/debug/band", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        int n = request->hasParam("n") ? request->getParam("n")->value().toInt() : -1;
        if (!screen_tools::request_band(n)) {
            request->send(400);
            return;
        }
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    server.on("/api/debug/band", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        int n = request->hasParam("n") ? request->getParam("n")->value().toInt() : -1;
        const uint8_t* data = screen_tools::band_data(n);
        if (!data) {
            request->send(404);
            return;
        }
        request->send(request->beginResponse(200, "application/octet-stream", data, screen_tools::BAND_BYTES));
    });
#endif

    // What screen cycling can show (core/cycle_list.h): the web console builds its list from this.
    server.on("/api/cycle_list", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        AsyncResponseStream* response = request->beginResponseStream("application/json");
        JsonDocument doc;
        JsonArray arr = doc.to<JsonArray>();
        for (const auto& e : cycle_list::ENTRIES) {
            JsonObject o = arr.add<JsonObject>();
            o["id"] = e.id;
            o["name"] = e.name;  // string literals: stored by pointer
            if (!cycle_list::built(e.target)) o["built"] = false;  // kept (setting) but hidden: not in this edition
        }
        serializeJson(doc, *response);
        request->send(response);
    });

    server.on("/save-basic", HTTP_POST, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        auto* c = new config::Config(config::get());
        auto param = [&](const char* k) -> const char* {
            return request->hasParam(k, true) ? request->getParam(k, true)->value().c_str() : nullptr;
        };
        if (const char* v = param("callsign")) { strncpy(c->callsign, v, sizeof(c->callsign) - 1); }
        if (const char* v = param("grid"))     { strncpy(c->grid, v, sizeof(c->grid) - 1); }
        if (const char* v = param("ssid"))     { strncpy(c->wifi_ssid, v, sizeof(c->wifi_ssid) - 1); }
        if (const char* v = param("pass"))     { if (v[0]) strncpy(c->wifi_password, v, sizeof(c->wifi_password) - 1); }
        if (const char* v = param("offset"))   { c->tz_offset_hh = (int8_t)constrain((int)(atof(v) * 2.0f), -128, 127); }
        queue_config(c);
        request->send(200, "text/html", "<h3>Basic Config Committed. Rebooting...</h3>");
        flag_trigger_reboot = true;
        reboot_timer_mark = millis();
    });

    // Touch calibration (resistive boards): start the calibration screen on the CYD (for when touch is too
    // far off to reach Settings), or go back to the board list's values. Both run on the main loop.
#ifdef QRP_TEST_RADIO  // test builds only: the RTC/NTP check without hands (core/radio_test.h)
    server.on("/api/debug/radio_off", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const AsyncWebParameter* s = request->getParam("s");
        const long n = s ? s->value().toInt() : 0;
        if (n < 10 || n > 3600) return request->send(400, "application/json", "{\"error\":\"s\"}");
        radio_test::request((uint32_t)n, request->hasParam("reboot"));
        request->send(202, "application/json", "{\"status\":\"queued\"}");
    });
#endif
    server.on("/api/touch/calibrate", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (!touch_resistive()) {
            request->send(409, "application/json", "{\"status\":\"not_resistive\"}");
            return;
        }
        pending_touch_cal = true;
        request->send(200, "application/json", "{\"status\":\"started\"}");
    });
    server.on("/api/touch/reset", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        pending_touch_reset = true;
        request->send(200, "application/json", "{\"status\":\"reset\"}");
    });

    server.on("/api/system/reboot", HTTP_POST, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        request->send(200, "application/json", "{\"status\":\"rebooting\"}");
        flag_trigger_reboot = true;
        reboot_timer_mark = millis();
    });

    // The request whose upload callback ran last (async_tcp only): the completion handler checks a file came.
    static AsyncWebServerRequest* upload_request = nullptr;
    server.on("/api/system/update", HTTP_POST,  
        [](AsyncWebServerRequest *request) {
            REQUIRE_AUTH(request);
            // No upload callback ran for this request (no file part): the updater still holds an earlier upload's
            // state and error, so say what happened instead of repeating them.
            const bool sent = upload_request == request;
            upload_request = nullptr;
            if (services::cloud_ota::is_flashing()) {
                request->send(409, "application/json",
                              "{\"status\":\"failed\",\"error\":\"a Cloud OTA update is installing\"}");
                return;
            }
            if (!sent) {
                request->send(400, "application/json", "{\"status\":\"failed\",\"error\":\"no file sent\"}");
                return;
            }
            bool failed = Update.hasError() || !Update.isFinished();
            if (!failed) {
                if (request->hasParam("target") && request->getParam("target")->value() == "firmware") {
                    services::ota_manager::arm_rollback_guard();
                }
                request->send(200, "application/json", "{\"status\":\"success\"}");
                flag_trigger_reboot = true;
                reboot_timer_mark = millis();
            } else {
                char err_json[192];
                snprintf(err_json, sizeof(err_json), "{\"status\":\"failed\",\"error\":\"%s\"}", services::ota_manager::get_error_string());
                request->send(400, "application/json", err_json);
            }
        },
        [](AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final) {
            if (!authorized(request)) return;  // never write flash for an unauthenticated upload
            // One update session belongs to one request. An upload cut off mid-way left its session
            // open; the next upload's begin() then failed and its later chunks were appended to the old
            // half image ("Could Not Activate The Firmware", 2026-11-06). Now a new upload aborts a
            // stale session, only the owner writes, and a dropped connection aborts its session.
            static AsyncWebServerRequest* owner = nullptr;
            if (index == 0) {
                upload_request = request;
                owner = nullptr;
                // The updater is Cloud OTA's until it restarts the CYD: never abort or join its session.
                if (services::cloud_ota::is_flashing()) return;
                if (Update.isRunning()) {
                    Serial.println("[OTA Engine] Aborting an unfinished upload session.");
                    services::ota_manager::abort();
                }
                owner = nullptr;
                services::ota_manager::UpdateType type = services::ota_manager::UPDATE_TYPE_UNKNOWN;
                if (request->hasParam("target")) {
                    String target = request->getParam("target")->value();
                    if (target == "firmware") type = services::ota_manager::UPDATE_TYPE_FIRMWARE;
                    else if (target == "filesystem") type = services::ota_manager::UPDATE_TYPE_FILESYSTEM;
                }
                if (!services::ota_manager::begin(type)) return;  // completion handler reports the error (2.8)
                owner = request;
                request->onDisconnect([request]() {
                    if (owner == request) {
                        owner = nullptr;
                        if (Update.isRunning()) services::ota_manager::abort();
                    }
                });
            }
            if (owner != request || !Update.isRunning()) return;  // not this request's session
            if (len > 0) {
                if (!services::ota_manager::write_chunk(data, len)) {
                    services::ota_manager::abort();
                    return;
                }
            }
            if (final) {
                if (!services::ota_manager::end()) Serial.println("[OTA CRITICAL] Error validating terminal binary block.");
                owner = nullptr;
            }
        }
    );

#if QRP_HAS(SD)
    // The SD card's details (v0.3.6): read on the main loop (hw/sdcard.h); this only reports them.
    // Take a screenshot to the SD card (v0.3.6): on the main loop; /api/sd tells the result.
    server.on("/api/sd/screenshot", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        ui::screenshot::request();
        request->send(202, "application/json", "{\"status\":\"queued\"}");
    });
#endif  // QRP_HAS(SD)

#if QRP_HAS(SD)
    // The screenshots on the card (v0.3.6): the newest SD_LIST_MAX names, oldest first, and how many there are.
    server.on("/api/sd/list", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        SdList* ctx = new (std::nothrow) SdList;  // off async_tcp's stack (FatFs and the VFS use it meanwhile)
        if (!ctx) return request->send(503, "application/json", "{\"error\":\"memory\"}");
        hw::sdcard::Open o = hw::sdcard::Open::Busy;
        if (sd_web_open()) o = hw::sdcard::with_card(sd_list_scan, ctx);
        if (o != hw::sdcard::Open::Ok) {
            delete ctx;
            return sd_web_refuse(request, o);
        }
        qsort(ctx->names, ctx->n, SD_NAME_MAX, [](const void* a, const void* b) {
            const char *x = (const char*)a, *y = (const char*)b;  // by when they were taken (screenshot_bmp.h)
            return ui::screenshot::older(x, y) ? -1 : ui::screenshot::older(y, x) ? 1
                                                                                  : 0;
        });
        JsonDocument doc;
        JsonArray files = doc["files"].to<JsonArray>();
        for (int i = 0; i < ctx->n; i++) files.add((const char*)ctx->names[i]);
        doc["total"] = ctx->total;
        delete ctx;
        String out;
        serializeJson(doc, out);
        request->send(200, "application/json", out);
    });
#endif  // QRP_HAS(SD)

#if QRP_HAS(SD)
    // Clear the screenshots (v0.4, the web console asks first): up to SD_LIST_MAX a call; "left" says how many
    // remain, so the console calls again until 0.
    server.on("/api/sd/clear", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        SdList* ctx = new (std::nothrow) SdList;  // off async_tcp's stack, as /api/sd/list
        if (!ctx) return request->send(503, "application/json", "{\"error\":\"memory\"}");
        hw::sdcard::Open o = hw::sdcard::Open::Busy;
        if (sd_web_open()) o = hw::sdcard::with_card(sd_clear_scan, ctx);
        if (o != hw::sdcard::Open::Ok) {
            delete ctx;
            return sd_web_refuse(request, o);
        }
        if (ctx->n == 0 && ctx->total > 0) {  // none could go (write-protected card, too long names): don't call again
            delete ctx;
            return request->send(409, "application/json", "{\"error\":\"not deleted\"}");
        }
        char out[48];
        snprintf(out, sizeof(out), "{\"deleted\":%d,\"left\":%d}", ctx->n, (int)ctx->total - ctx->n);
        delete ctx;
        hw::sdcard::request_refresh();  // /api/sd's count
        request->send(200, "application/json", out);
    });
#endif  // QRP_HAS(SD)

#if QRP_HAS(SD)
    // One screenshot (?name=qrpickle-....bmp), streamed from the card; the card stays mounted (and the touch off)
    // until the reply is sent or the connection drops (SdFileResponse).
    server.on("/api/sd/file", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const AsyncWebParameter* p = request->getParam("name");
        if (!p || p->value().length() >= SD_NAME_MAX || !ui::screenshot::is_screenshot(p->value().c_str()) ||
            strchr(p->value().c_str(), '/'))
            return request->send(400, "application/json", "{\"error\":\"name\"}");
        const hw::sdcard::Open o = sd_web_open() ? hw::sdcard::begin() : hw::sdcard::Open::Busy;
        if (o != hw::sdcard::Open::Ok) return sd_web_refuse(request, o);
        char path[96];
        snprintf(path, sizeof(path), "%s/%s", hw::sdcard::SHOTS_DIR, p->value().c_str());
        auto* r = new (std::nothrow) SdFileResponse(path, p->value().c_str());  // ends the session when deleted
        if (!r) {
            hw::sdcard::end();
            return request->send(503);
        }
        if (!r->_sourceValid()) {
            delete r;
            return request->send(404, "application/json", "{\"error\":\"not found\"}");
        }
        request->send(r);
    });
#endif  // QRP_HAS(SD)

#if QRP_HAS(SD)
    // After the /api/sd/... routes: the library also matches "/api/sd/<anything>" to "/api/sd".
    server.on("/api/sd", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (request->hasParam("refresh")) hw::sdcard::request_refresh();  // read on the main loop; ask again
        const hw::sdcard::Info i = hw::sdcard::info();
        JsonDocument doc;
        doc["slot"] = i.slot;
        doc["present"] = i.present;
        doc["fat"] = i.fat;
        doc["total_mb"] = i.total_mb;
        doc["free_mb"] = i.free_mb;
        doc["files"] = i.screenshots;
        char name[SD_NAME_MAX];
        bool ok = false;
        ui::screenshot::last(name, sizeof(name), &ok);
        doc["last"] = (const char*)name;  // the last screenshot ("" none yet)
        doc["last_ok"] = ok;
        String out;
        serializeJson(doc, out);
        request->send(200, "application/json", out);
    });
#endif  // QRP_HAS(SD)

#if QRP_HAS(CLOUD_OTA)
    server.on("/api/cloud_ota/check", HTTP_GET, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        if (request->hasParam("force") && request->getParam("force")->value() == "true") {
            services::cloud_ota::force_update_check();
        }

        AsyncResponseStream *response = request->beginResponseStream("application/json");
        JsonDocument doc;

        auto info = services::cloud_ota::get_release_info();
        doc["available"] = info.update_available;
        doc["other_edition"] = info.other_edition;  // the channel publishes another edition
        doc["latest_ver"] = info.latest_version;
        doc["notes"] = info.release_notes;
        doc["local_ver"] = meta::FW_VERSION;
        doc["last_ok"] = services::cloud_ota::last_check_ok();
        doc["last_age_s"] = services::cloud_ota::last_check_age_s();
        doc["last_error"] = services::cloud_ota::last_check_error();

        serializeJson(doc, *response);
        request->send(response);
    });
#endif  // QRP_HAS(CLOUD_OTA)

#if QRP_HAS(CLOUD_OTA)
    server.on("/api/cloud_ota/flash", HTTP_POST, [](AsyncWebServerRequest *request) {
        REQUIRE_AUTH(request);
        // Just send success back to the browser and flip the execution flag.
        // We MUST exit this async callback context before trying to kill the server!
        request->send(200, "application/json", "{\"status\":\"flashing\"}");
        flag_trigger_ota_flash = true; 
    });
#endif  // QRP_HAS(CLOUD_OTA)

    server.on("/api/logos/get", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const char* side = logo_side(request);
        char path[20];
        if (side) snprintf(path, sizeof(path), "/logos/%s.bin", side);
        if (!side || !LittleFS.exists(path)) {
            request->send(404);
            return;
        }
        request->send(LittleFS, path, "application/octet-stream");
    });

    // The splash with the current logos over the screen for 10 s, without a restart.
    server.on("/api/splash/preview", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        if (ui::splash_preview_active() || flag_splash_preview) {
            request->send(409, "application/json", "{\"error\":\"a preview is already showing\"}");
            return;
        }
        flag_splash_preview = true;
        request->send(200, "application/json", "{\"status\":\"showing for 10 s\"}");
    });
    server.on("/api/logos/delete", HTTP_POST, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        const char* side = logo_side(request);
        char path[20];
        if (side) snprintf(path, sizeof(path), "/logos/%s.bin", side);
        if (!side || !LittleFS.remove(path)) {
            request->send(404, "application/json", "{\"status\":\"not_found\"}");
            return;
        }
        request->send(200, "application/json", "{\"status\":\"success\"}");
    });

    server.on("/api/logos/upload", HTTP_POST, [](AsyncWebServerRequest* request) {
            REQUIRE_AUTH(request);
            const char* side = logo_side(request);
            const char* err = nullptr;
            uint16_t w = 0, h = 0;
            if (logo_up.file) logo_up.file.close();
            if (!side) {
                err = "side must be left or right";
            } else {
                char tmp[20], path[20];
                snprintf(tmp, sizeof(tmp), "/logos/%s.tmp", side);
                snprintf(path, sizeof(path), "/logos/%s.bin", side);
                const size_t hdr_len = logo_up.bytes < core::logo::HEADER_BYTES ? logo_up.bytes : core::logo::HEADER_BYTES;
                if (logo_up.too_big) err = "larger than 10,812 bytes (60 x 60)";
                else if (logo_up.write_failed) err = "no room on the CYD: try again in a minute";
                else if (!core::logo::header_valid(logo_up.hdr, hdr_len, logo_up.bytes, &w, &h))
                    err = "not an LVGL RGB565A8 image of at most 60 x 60";
                else if (!LittleFS.rename(tmp, path) && !(LittleFS.remove(path) && LittleFS.rename(tmp, path)))
                    err = "could not store the logo";
                if (err) LittleFS.remove(tmp);
            }
            logo_up = LogoUpload{};
            char body[96];
            if (err) {
                snprintf(body, sizeof(body), "{\"status\":\"failed\",\"error\":\"%s\"}", err);
                request->send(400, "application/json", body);
                return;
            }
            snprintf(body, sizeof(body), "{\"status\":\"success\",\"w\":%u,\"h\":%u}", w, h);
            request->send(200, "application/json", body); }, [](AsyncWebServerRequest* request, String, size_t index, uint8_t* data, size_t len, bool) {
            if (!authorized(request)) return;  // never write for an unauthenticated upload
            const char* side = logo_side(request);
            if (!side) return;
            services::fs_priority::touch(millis());  // each chunk: the satellite feed gives way (fs_priority.h)
            if (index == 0) {
                logo_up = LogoUpload{};
                char tmp[20];
                snprintf(tmp, sizeof(tmp), "/logos/%s.tmp", side);
                if (!LittleFS.exists("/logos")) LittleFS.mkdir("/logos");
                logo_up.file = LittleFS.open(tmp, "w");
            }
            if (logo_up.too_big || !logo_up.file) return;
            if (index + len > core::logo::MAX_BYTES) {
                logo_up.too_big = true;
                return;
            }
            for (size_t i = 0; i < len && index + i < core::logo::HEADER_BYTES; i++) logo_up.hdr[index + i] = data[i];
            if (logo_up.file.write(data, len) != len) logo_up.write_failed = true;
            logo_up.bytes = index + len; });

    // After /api/logos/*: a route also matches "<uri>/..." (as for /api/profiles/get and /api/profiles).
    server.on("/api/logos", HTTP_GET, [](AsyncWebServerRequest* request) {
        REQUIRE_AUTH(request);
        JsonDocument doc;
        logo_info(doc["left"].to<JsonObject>(), "left");
        logo_info(doc["right"].to<JsonObject>(), "right");
        AsyncResponseStream* response = request->beginResponseStream("application/json");
        serializeJson(doc, *response);
        request->send(response);
    });

    // Defence in depth for review 1.1: no remote scripts, no requests to other hosts.
    DefaultHeaders::Instance().addHeader("Content-Security-Policy",
        "default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; "
        "img-src 'self' data:; connect-src 'self'; form-action 'self'; frame-ancestors 'none'");
    server.begin();
}

void web_server_stop() { server.end(); }

void web_server_update() {
#ifdef QRP_SCREEN_TOOLS
    const int force = storm_force.exchange(-1);
    if (force >= 0) services::storm_alert::debug_force(force);
    const int left = reset_countdown.exchange(-1);
    if (left > 0) ui::factory_reset::debug_show(left);
    const int pat = check_pattern.exchange(-2);
    if (pat > -2) ui::board_check::pattern(pat);
    const int col = check_colours.exchange(-2);
    if (col > -2) ui::board_check::colours(col);
    if (close_dialogs.exchange(false)) ui::msg_box::close_all();
    const int dialog = board_dialog.exchange(-1);
    if (dialog >= 0) ui::board_notice::debug_show(dialog);
    if (test_panic.exchange(false)) {
        delay(200);  // the answer goes out first
        *(volatile uint32_t*)nullptr = 0;
    }
#endif
    if (pending_touch_reset.exchange(false)) {
        config::mutable_get().touch_cal[0] = '\0';
        config::save();
        touch_reload_cal();
        Serial.println("[Touch] back to the board's values");
    }
    if (pending_touch_cal.exchange(false) && touch_resistive() && ui::ui_active_page() != ui::PAGE_TOUCH_CAL) {
        if (services::display_manager::is_sleeping()) services::display_manager::wake();
        ui::touch_cal_open(ui::ui_active_page());
    }
    // APRS-IS on/off from the web console or a profile applies at once, as on the device's Settings
    // screen (it used to wait for a restart).
    const bool aprs_was = config::get().aprs_enabled;
    const uint8_t theme_was = config::get().theme_id;
    const uint32_t aprs_login_was = config::aprs_login_key(config::get());
    // New WiFi details take effect only after a restart (in the first-setup hotspot the board never
    // reconnects by itself): a save or profile that changes them restarts the board.
    bool wifi_new = false, board_new = false;
    if (config::Config* staged = pending_config.exchange(nullptr)) {
        wifi_new = config::wifi_changed(config::get(), *staged);
        board_new = config::board_changed(config::get(), *staged);  // pins are fixed at boot
        // Touch calibration is set on its own (device screen, /api/touch/*), never by a staged config: keep
        // the live value (review 2026-12-03: a reset or Save in the same pass was undone).
        memcpy(staged->touch_cal, config::get().touch_cal, sizeof(staged->touch_cal));
        config::mutable_get() = *staged;
        delete staged;
        config::save();
        flag_trigger_ui_refresh = true;
    }
    if (pending_profile_flag.exchange(false)) {
        bool profile_wifi = false;
        if (services::profile_manager::apply_profile_to_live(pending_profile, &profile_wifi)) {
            flag_trigger_ui_refresh = true;
            wifi_new = wifi_new || profile_wifi;
        }
    }
    if (board_new && !flag_trigger_reboot) {
        Serial.printf("[BOARD] Board setting now '%s': restarting\n", config::get().board);
        flag_trigger_reboot = true;
        reboot_timer_mark = millis();
    }
    if (wifi_new && !flag_trigger_reboot) {
        Serial.println("[Wi-Fi] New network settings saved: restarting to join");
        flag_trigger_reboot = true;
        reboot_timer_mark = millis();
    }
    if (config::get().aprs_enabled != aprs_was) {
        if (config::get().aprs_enabled) services::AprsManager::start();
        else services::AprsManager::stop();
    } else if (config::get().aprs_enabled && config::aprs_login_key(config::get()) != aprs_login_was) {
        services::AprsManager::relogin();  // a new watch list, call, passcode or location
    }
    if (flag_trigger_ui_refresh) {
        flag_trigger_ui_refresh = false;
        if (config::get().theme_id != theme_was) ui::ui_theme_changed();  // the page in view too
        else ui::ui_refresh_theme();
        services::display_manager::set_brightness(config::get().brightness);  
    }
    
    if (flag_trigger_reboot && (millis() - reboot_timer_mark > 1500)) {
        services::ota_manager::restart_requested();
    }
    if (flag_splash_preview.exchange(false)) {
        // The splash takes ~SPLASH_LVGL_NEED of the LVGL pool on top of the page in view; a heavy page
        // (Weather, Settings) leaves less, so the dashboard is opened under it first.
        constexpr uint32_t SPLASH_LVGL_NEED = 16 * 1024;
        lv_mem_monitor_t mon;
        lv_mem_monitor(&mon);
        if (mon.free_biggest_size < SPLASH_LVGL_NEED) ui::ui_navigate_local(ui::PAGE_DASHBOARD);
        services::display_manager::wake();
        ui::splash_preview_show(10000);
        lv_mem_monitor(&mon);
        Serial.printf("[Splash] preview: LVGL pool %u%% used, largest free %u B\n", mon.used_pct,
                      (unsigned)mon.free_biggest_size);
    }
#ifdef QRP_SCREEN_TOOLS
    if (flag_debug_splash) {
        delay(500);  // let the HTTP response go out
        screen_tools::hold_splash();
    }
#endif

    // THE INFINITE STASIS TRAP
    // This executes safely inside the main core loop.
    if (flag_trigger_ota_flash) {
        flag_trigger_ota_flash = false;
        
        Serial.println("[SYSTEM-LOCKDOWN] Main loop intercepted! Securing network state...");
        
        // 1. Destroy the background task stacks (recovers ~15KB RAM)
        services::DxManager::stop();
        services::HamAlertManager::stop();
        services::AprsManager::stop();
        delay(1000); 

        // 2. Shut down the web server safely from the main thread
        Serial.println("[SYSTEM-LOCKDOWN] Terminating asynchronous web server listener...");
        web_server_stop(); 
        delay(1500); // Allow LwIP to finalize socket closure
        
        // 3. Dispatch the OTA worker
        Serial.println("[SYSTEM-LOCKDOWN] All background activity halted. Commencing OTA flash...");
        if (!services::cloud_ota::execute_firmware_flash()) {
            Serial.println("[SYSTEM-LOCKDOWN] Flash could not start; restarting (review 2.3).");
            delay(1000);
            ESP.restart();
        }

        // 4. Park the main loop so nothing else opens TLS sessions while the worker runs.
        // The worker restarts the device on success and on failure; the timeout is a backstop.
        Serial.println("[SYSTEM-LOCKDOWN] Device entering Stasis. Awaiting auto-reboot...");
        const uint32_t parked_at = millis();
        while (millis() - parked_at < 5UL * 60UL * 1000UL) {
            // The loop watchdog (30 s, main.cpp) would otherwise reboot mid-download: a download
            // with certificate verification took > 30 s and the device restarted on v0.1.99.
            feedLoopWDT();
            delay(100);
        }
        Serial.println("[SYSTEM-LOCKDOWN] OTA worker timed out; restarting.");
        ESP.restart();
    }
}