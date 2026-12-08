#include "factory_reset.h"
#include "msg_box.h"
#include "../hw/boot_hold.h"
#include "../services/display_manager.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>

namespace ui {
    namespace factory_reset {
        namespace {
            constexpr int BOOT_PIN = 0;  // the BOOT button on every listed board (boards/boards.toml uses no IO0)
            hw::boot_hold::Tracker tracker;
            lv_obj_t* box = nullptr;
            int shown_left = -1;
            bool debug_hold = false;  // screenshot build: the dialog stays without BOOT held

            void close_box() {
                if (box) lv_msgbox_close(box);
                box = nullptr;
                shown_left = -1;
            }

            void show(int left) {
                if (left == shown_left) return;
                char text[64];
                snprintf(text, sizeof(text), "Factory reset in %d s. Release BOOT to cancel.", left);
                if (!box) {
                    if (services::display_manager::is_sleeping()) services::display_manager::wake();
                    box = msg_box::open("Factory reset", text);
                    lv_obj_add_event_cb(lv_obj_get_parent(box), [](lv_event_t*) {
                        box = nullptr;
                        shown_left = -1;
                        debug_hold = false; }, LV_EVENT_DELETE, nullptr);
                } else {
                    lv_label_set_text(lv_obj_get_child(lv_msgbox_get_content(box), 0), text);
                }
                shown_left = left;
            }

            void remove_dir(const char* dir) {
                File d = LittleFS.open(dir);
                if (!d || !d.isDirectory()) return;
                for (File f = d.openNextFile(); f; f = d.openNextFile()) {
                    char path[64];
                    snprintf(path, sizeof(path), "%s/%s", dir, f.name());
                    f.close();
                    LittleFS.remove(path);
                }
            }

            void erase_and_restart() {
                Serial.println("[Reset] BOOT held: factory reset (settings, profiles, logos)");
                for (const char* ns : {"qrpclock", "qrp_board"}) {  // config.cpp, board_notice.cpp
                    Preferences p;
                    if (p.begin(ns, false)) {
                        p.clear();
                        p.end();
                    }
                }
                remove_dir("/profiles");  // they hold WiFi passwords and keys
                remove_dir("/logos");
                Serial.flush();
                delay(200);
                ESP.restart();
            }
        }  // namespace

        void init() { pinMode(BOOT_PIN, INPUT_PULLUP); }

        void update() {
            const hw::boot_hold::State s = tracker.update(digitalRead(BOOT_PIN) == LOW, millis());
            switch (s.phase) {
                case hw::boot_hold::Phase::Countdown: show(s.seconds_left); break;
                case hw::boot_hold::Phase::Erase:
                    show(0);
                    erase_and_restart();
                    break;
                default:
                    if (box && !debug_hold) {
                        close_box();
                        Serial.println("[Reset] BOOT released: factory reset cancelled");
                    }
                    break;
            }
        }

#ifdef QRP_SCREEN_TOOLS
        void debug_show(int seconds_left) {
            show(seconds_left);
            debug_hold = true;
            msg_box::close_after(box, 15000);
        }
#endif
    }  // namespace factory_reset
}  // namespace ui
