#include "../hw/board.h"
#include "setup_serial.h"
#include "setup_serial_proto.h"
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
                    if (!touch_resistive()) {  // a capacitive chip reports screen points itself: no raw values
                        Serial.println("QRPSETUP ERR touch capacitive");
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
                                    "apikey", "wx_src", "hamalert_pass", "aprs_pass"};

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
                    handle(proto.line(line, millis()));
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
