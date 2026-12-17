#include "../hw/board.h"
#include "setup_serial.h"
#include "setup_serial_proto.h"
#include "fs_priority.h"
#include "net_lock.h"
#include "web_server.h"
#include "../config/config.h"
#include "../config/config_json.h"
#include "../config/config_validation.h"
#include "../core/metadata.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>
#include "json_copy.h"
#include "display_manager.h"
#include "../hw/touch.h"
#include "../hw/led_rgb.h"
#include "../ui/board_check.h"
#include "../ui/ui.h"
#include "../ui/screens/touch_cal.h"
#include "../core/logo_file.h"
#include "../core/mem_math.h"
#include "backup_api.h"
#include "backup_format.h"
#include "profile_manager.h"
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include "../core/edition_gen.h"
#if QRP_HAS(SETUP_USB)

namespace services {

    namespace {
        setup_proto::Proto proto;
        char line[200];  // the longest protocol line is "QRPSETUP DATA <seq> " + 160 B
        size_t line_len = 0;
        bool overlong = false;  // dropping the rest of a too-long line
        // Board check touch test: raw and mapped readings, 6 a second, until TOUCH OFF or 60 s.
        constexpr uint32_t TOUCH_STREAM_MS = 60000, TOUCH_EVERY_MS = 150;
        uint32_t touch_until = 0, touch_last = 0;
        bool touch_was_down = false;

        void test(const setup_proto::Result& r) {
            using setup_proto::Test;
            switch (r.test) {
                case Test::Backlight:
                    display_manager::test_level((uint8_t)r.value);
                    Serial.printf("QRPSETUP OK BL %d\n", r.value);
                    break;
                case Test::Pattern:
                    ui::board_check::pattern(r.value);
                    if (r.value < 0) Serial.println("QRPSETUP OK PATTERN OFF");
                    else Serial.printf("QRPSETUP OK PATTERN %d\n", r.value);
                    break;
                case Test::Touch:
                    if (!touch_available()) {
                        Serial.println("QRPSETUP ERR touch");  // no touch chip answered (or touch off)
                        break;
                    }
                    touch_until = r.value ? (millis() + TOUCH_STREAM_MS) | 1 : 0;
                    touch_was_down = false;
                    Serial.printf("QRPSETUP OK TOUCH %s\n", r.value ? "ON" : "OFF");
                    break;
                case Test::Colours:
                    ui::board_check::colours(r.value);
                    if (r.value < 0) Serial.println("QRPSETUP OK COLOURS OFF");
                    else Serial.printf("QRPSETUP OK COLOURS %d\n", r.value);
                    break;
                case Test::SaveColours:
                    if (ui::board_check::save_colours(r.value)) Serial.printf("QRPSETUP OK COLOURFIX %d\n", r.value);
                    else Serial.println("QRPSETUP ERR colours");
                    break;
                case Test::Led:
                    hw::led_rgb::test_pin((int8_t)r.value);
                    if (r.value < 0) Serial.println("QRPSETUP OK LED OFF");
                    else Serial.printf("QRPSETUP OK LED %c\n", "RGB"[r.value]);
                    break;
                case Test::TouchCal:  // the website's Check your board page: calibrate, or back to the board's values
                    if (!r.value) {
                        config::mutable_get().touch_cal[0] = '\0';
                        config::save();
                        touch_reload_cal();
                        Serial.println("QRPSETUP OK TOUCHRESET");
                    } else if (!touch_resistive() || ui::ui_active_page() == ui::PAGE_TOUCH_CAL) {
                        Serial.println("QRPSETUP ERR touch");  // capacitive (no calibration), or already calibrating
                    } else {
                        if (display_manager::is_sleeping()) display_manager::wake();
                        ui::touch_cal_open(ui::ui_active_page());
                        Serial.println("QRPSETUP OK TOUCHCAL");
                    }
                    break;
                case Test::SaveOrient:
                    if (ui::board_check::save_orientation(r.value)) Serial.printf("QRPSETUP OK ORIENT %d\n", r.value);
                    else Serial.println("QRPSETUP ERR orient");
                    break;
                default: break;
            }
        }

        // "QRPSETUP TOUCH <raw x> <raw y> <ui x> <ui y>" while pressed, "QRPSETUP TOUCH -" once when released.
        void touch_stream() {
            if (!touch_until) return;
            const uint32_t now = millis();
            if ((int32_t)(now - touch_until) >= 0) {
                touch_until = 0;
                Serial.println("QRPSETUP OK TOUCH OFF");
                return;
            }
            if (now - touch_last < TOUCH_EVERY_MS) return;
            touch_last = now;
            int16_t rx, ry;
            if (touch_read_raw(rx, ry)) {
                int ux = 0, uy = 0;
                touch_raw_to_ui(touch_active_cal(), rx, ry, &ux, &uy);
                Serial.printf("QRPSETUP TOUCH %d %d %d %d\n", rx, ry, ux, uy);
                touch_was_down = true;
            } else if (touch_was_down) {
                Serial.println("QRPSETUP TOUCH -");
                touch_was_down = false;
            }
        }

        // Only these settings come over USB (the rest stays in the web console).
        const char* const KEYS[] = {"callsign", "grid", "lat", "lon", "latlon_set", "offset", "clock_12h",
                                    "unit_temp", "unit_pres", "unit_wind", "unit_dist", "ssid", "password",
                                    "apikey", "wx_src", "hamalert_pass", "aprs_pass", "wifi_list"};  // wifi_list: v0.4.x, all networks

        void append_key(char* list, size_t len, const char* key) {
            if (strlen(list) + strlen(key) + 2 > len) return;
            if (*list) strcat(list, ",");
            strcat(list, key);
        }

        // Applies the JSON on the main loop through the web console's queue; replies with the
        // keys that changed (SAVED), the ones sanitize() put back (KEPT) and the admin password.
        void apply(const char* json, size_t len) {
            if (net_lock_busy()) {  // a download holds the network: TLS needs the heap (page retries)
                Serial.println("QRPSETUP ERR busy");
                return;
            }
            JsonDocument in;
            if (deserializeJson(in, json, len) || !in.is<JsonObject>()) {
                Serial.println("QRPSETUP ERR json");
                return;
            }
            JsonDocument allowed;
            for (const char* k : KEYS)
                if (!in[k].isNull()) allowed[k] = in[k];
            // The board is hardware, not a profile setting: it isn't in config_json (v0.3.2).
            char board[sizeof(config::Config::board)] = "";
            const bool has_board = in["board"].is<const char*>();
            if (has_board) copy_str(board, in["board"]);  // services::copy_str (json_copy.h)
            in.clear();

            const config::Config& live = config::get();
            auto* staged = new config::Config(live);
            config::from_json(*staged, allowed.as<JsonObjectConst>());
            config::sanitize(*staged, live);
            bool board_kept = false;
            if (has_board && !config::apply_board_setting(*staged, board)) board_kept = true;

            JsonDocument before, after;
            config::to_json(live, before.to<JsonObject>(), config::Secrets::Include);
            config::to_json(*staged, after.to<JsonObject>(), config::Secrets::Include);
            char saved[200] = "", kept[200] = "";
            int n_saved = 0;
            for (JsonPairConst kv : allowed.as<JsonObjectConst>()) {
                const char* k = kv.key().c_str();
                if (before[k] != after[k]) {
                    append_key(saved, sizeof(saved), k);
                    n_saved++;
                } else if (kv.value() != before[k] && !(kv.value().is<const char*>() && !*kv.value().as<const char*>())) {
                    append_key(kept, sizeof(kept), k);  // sent, but sanitize() kept the old value
                }
            }
            before.clear();
            after.clear();
            if (config::board_changed(live, *staged)) {
                append_key(saved, sizeof(saved), "board");
                n_saved++;
            } else if (board_kept) {
                append_key(kept, sizeof(kept), "board");
            }
            const bool restart = config::wifi_changed(live, *staged) || config::board_changed(live, *staged);
            web_server_stage_config(staged);  // applied and saved by web_server_update() this loop

            Serial.printf("[Setup] USB setup: saved %d fields\n", n_saved);
            Serial.printf("QRPSETUP SAVED %s KEPT %s ADMIN %s\n", *saved ? saved : "-", *kept ? kept : "-",
                          config::get().admin_password);
            if (restart) Serial.println("QRPSETUP RESTART");
        }

        // ---- Backups over USB (v0.3.7): EXPORT and PUT. Values are never logged, only sizes. ----

        // A download holds the network (TLS needs the heap), or too little memory for a JSON document.
        bool busy() {
            return net_lock_busy() || !mem::web_can_serve(heap_caps_get_free_size(MALLOC_CAP_8BIT),
                                                          heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        }

        // The export's JSON text goes out in pieces, twice: counted first (BEGIN gives its size), then sent.
        struct Out {
            virtual void write(const char* s, size_t n) = 0;
            void str(const char* s) { write(s, strlen(s)); }
            // ArduinoJson's writer interface
            size_t write(uint8_t c) {
                write(reinterpret_cast<const char*>(&c), 1);
                return 1;
            }
            size_t write(const uint8_t* s, size_t n) {
                write(reinterpret_cast<const char*>(s), n);
                return n;
            }
        };
        struct Count : Out {
            using Out::write;
            size_t n = 0;
            void write(const char*, size_t k) override { n += k; }
        };
        // "QRPSETUP EXPORT DATA <seq> <base64 of up to 120 B>" lines and the CRC-32 for END.
        struct Send : Out {
            using Out::write;
            uint8_t pend[120];
            size_t have = 0;
            uint32_t seq = 0, crc = 0;
            void write(const char* s, size_t n) override {
                crc = setup_proto::crc32(crc, s, n);
                while (n) {
                    const size_t k = n < sizeof(pend) - have ? n : sizeof(pend) - have;
                    memcpy(pend + have, s, k);
                    have += k, s += k, n -= k;
                    if (have == sizeof(pend)) flush();
                }
            }
            void flush() {
                if (!have) return;
                char b64[sizeof(pend) / 3 * 4 + 1];
                const size_t m = backup::b64_encode(pend, have, b64, sizeof(b64));
                b64[m] = '\0';
                Serial.printf("QRPSETUP EXPORT DATA %lu %s\n", (unsigned long)seq++, b64);
                have = 0;
            }
        };

        // Backups never carry the secrets' endings (a hint for the web console only).
        void strip_tails(JsonObject o) {
            for (bool found = true; found;) {
                found = false;
                for (JsonPair kv : o) {
                    const char* k = kv.key().c_str();
                    const size_t n = strlen(k);
                    if (n > 5 && strcmp(k + n - 5, "_tail") == 0) {
                        o.remove(kv.key());
                        found = true;
                        break;
                    }
                }
            }
        }

        void write_config(Out& o, const config::Config& c) {
            JsonDocument d;
            config::to_json(c, d.to<JsonObject>(), config::Secrets::Mask);
            strip_tails(d.as<JsonObject>());
            serializeJson(d, o);
        }

        // As the web console's backup file (version 2), with the secrets in plain text ("secrets_plain": the page
        // encrypts them before anything is saved).
        void write_backup(Out& o) {
            o.str("{\"format\":\"qrpickle-backup\",\"version\":2,\"settings\":");
            write_config(o, config::get());
            o.str(",\"profiles\":{");
            bool first = true;
            for (const String& name : profile_manager::get_profile_list()) {
                config::Config p;
                if (!profile_manager::read_profile(name.c_str(), p, profile_manager::Secrets::Own)) continue;
                o.str(first ? "\"" : ",\"");  // profile names are letters, digits, - and _: no escaping
                o.str(name.c_str());
                o.str("\":");
                write_config(o, p);
                first = false;
            }
            o.str("},\"logos\":{");
            first = true;
            for (const char* side : {"left", "right"}) {
                char path[20];
                snprintf(path, sizeof(path), "/logos/%s.bin", side);
                File f = LittleFS.open(path, "r");
                if (!f) continue;
                o.str(first ? "\"" : ",\"");
                o.str(side);
                o.str("\":\"");
                uint8_t raw[120];
                char b64[161];
                size_t n;
                while ((n = f.read(raw, sizeof(raw))) > 0) o.write(b64, backup::b64_encode(raw, n, b64, sizeof(b64)));
                f.close();
                o.str("\"");
                first = false;
            }
            o.str("},\"secrets_plain\":");
            {
                JsonDocument plain;
                backup_api::plain_secrets(plain);
                serializeJson(plain, o);
            }
            o.str("}");
        }

        void export_backup() {
            if (busy()) {
                Serial.println("QRPSETUP ERR busy");
                return;
            }
            Count count;
            write_backup(count);
            Serial.printf("QRPSETUP EXPORT BEGIN %u\n", (unsigned)count.n);
            Send send;
            write_backup(send);
            send.flush();
            Serial.printf("QRPSETUP EXPORT END %08lx\n", (unsigned long)send.crc);
            Serial.printf("[Setup] USB backup sent: %u bytes\n", (unsigned)count.n);
        }

        // A splash logo from its base64 text: checked as the web console's upload, written through a .tmp file.
        const char* put_logo(const char* side, const char* b64) {
            uint8_t* raw = static_cast<uint8_t*>(malloc(core::logo::MAX_BYTES + 3));
            if (!raw) return "memory";
            const size_t n = backup::b64_decode(b64, raw, core::logo::MAX_BYTES + 3);
            const char* err = nullptr;
            char tmp[40], path[40];  // side is "left" or "right" (the protocol checks it)
            snprintf(tmp, sizeof(tmp), "/logos/%s.tmp", side);
            snprintf(path, sizeof(path), "/logos/%s.bin", side);
            if (n == SIZE_MAX || !core::logo::header_valid(raw, n, n)) {
                err = "logo";
            } else {
                if (!LittleFS.exists("/logos")) LittleFS.mkdir("/logos");
                File f = LittleFS.open(tmp, "w");
                const bool written = f && f.write(raw, n) == n;
                if (f) f.close();
                if (!written || (!LittleFS.rename(tmp, path) && !(LittleFS.remove(path) && LittleFS.rename(tmp, path)))) {
                    LittleFS.remove(tmp);
                    err = "write";
                }
            }
            free(raw);
            return err;
        }

        void put(const setup_proto::Result& r) {
            using setup_proto::Kind;
            if (busy()) {
                Serial.println("QRPSETUP ERR busy");
                return;
            }
            if (r.kind == Kind::Logo) {
                const char* err = put_logo(r.name, r.json);
                if (err) Serial.printf("QRPSETUP ERR %s\n", err);
                else Serial.println("QRPSETUP OK PUT");
                return;
            }
            JsonDocument in;
            if (deserializeJson(in, r.json, r.json_len) || !in.is<JsonObject>()) {
                Serial.println("QRPSETUP ERR json");
                return;
            }
            if (r.kind == Kind::Profile) {
                if (!config::is_valid_profile_name(r.name)) {
                    Serial.println("QRPSETUP ERR name");
                    return;
                }
                // As the console's restore: an existing profile keeps its own secrets; a new one starts without.
                const auto res = profile_manager::save_profile_from_json(r.name, in.as<JsonObjectConst>(), true);
                using SR = profile_manager::SaveResult;
                Serial.println(res == SR::Ok ? "QRPSETUP OK PUT" : (res == SR::Full ? "QRPSETUP ERR full" : "QRPSETUP ERR write"));
                return;
            }
            // Settings with the secrets: one staged change (one restart if the network changed).
            String out;
            const int code = backup_api::apply_plain(in["secrets"].as<JsonObjectConst>(), in["settings"].as<JsonObjectConst>(), out);
            in.clear();
            if (code != 200) {
                Serial.println("QRPSETUP ERR failed");
                return;
            }
            Serial.printf("[Setup] USB restore: settings and secrets staged (%u bytes)\n", (unsigned)r.json_len);
            Serial.printf("QRPSETUP OK PUT %s\n", out.c_str());
        }

        void handle(const setup_proto::Result& r) {
            if (r.act == setup_proto::Act::Reply) {
                if (strcmp(r.reply, "QRPSETUP READY") == 0) Serial.printf("QRPSETUP READY %s\n", meta::FW_VERSION);
                else Serial.println(r.reply);
            } else if (r.act == setup_proto::Act::Info) {
                // What the board detected, for the page's board check and report (no secrets).
                JsonDocument doc;
                hw::board::to_json(doc.to<JsonObject>());
                Serial.print("QRPSETUP BOARD ");
                serializeJson(doc, Serial);
                Serial.println();
            } else if (r.act == setup_proto::Act::Test) {
                test(r);
            } else if (r.act == setup_proto::Act::Apply) {
                apply(r.json, r.json_len);
                proto.done();
            } else if (r.act == setup_proto::Act::Export) {
                export_backup();
            } else if (r.act == setup_proto::Act::Put) {
                put(r);
                proto.done();
            }
        }
    }  // namespace

    void setup_serial_update() {
        handle(proto.tick(millis()));
        touch_stream();
        ui::board_check::update();
        while (Serial.available()) {
            const char c = (char)Serial.read();
            if (c == '\r') continue;
            if (c == '\n') {
                if (!overlong) {
                    line[line_len] = '\0';
                    const bool put_busy = strncmp(line, "QRPSETUP PUT ", 13) == 0 && busy();
                    // A restore writes profiles and logos: the satellite feed gives way (fs_priority.h).
                    if (strncmp(line, "QRPSETUP PUT ", 13) == 0 || strncmp(line, "QRPSETUP DATA ", 14) == 0 ||
                        strcmp(line, "QRPSETUP COMMIT") == 0)
                        fs_priority::touch(millis());
                    handle(proto.line(line, millis(), put_busy));
                }
                line_len = 0;
                overlong = false;
            } else if (line_len < sizeof(line) - 1) {
                line[line_len++] = c;
            } else {
                overlong = true;  // not ours, or broken: dropped up to the next newline
            }
        }
    }

}  // namespace services
#endif  // QRP_HAS(SETUP_USB)
