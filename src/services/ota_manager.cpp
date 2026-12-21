#include "ota_manager.h"
#include <Update.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <new>
#include "fs_priority.h"
#include "space_manager.h"

namespace services {
    namespace ota_manager {

        static const char* err_msg = "NO_ERROR";
        static const char* NS = "qrp_ota";
        static const uint8_t TRIAL_BOOTS = 3;
        static const uint32_t HEALTHY_AFTER_MS = 60000;
        static bool guard_active = false;
        RTC_NOINIT_ATTR static uint32_t requested_magic;  // survives ESP.restart(), not a power-off
        constexpr uint32_t REQUESTED = 0x52455153;  // "REQS"
        static bool fs_update = false;  // a filesystem image is being written (fs_priority.h)
        static FirmwareGate* gate = nullptr;  // the web upload's, while a firmware upload runs
        // A filesystem upload's first bytes, held until fs_refusal() can read its superblock (nothing written before).
        static uint8_t fs_head[image_marker::FS_NEED];
        static size_t fs_n = 0;
        static bool fs_passed = false;

        static uint32_t fs_partition_size() {
            const esp_partition_t* p =
                esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
            return p ? p->size : 0;
        }

        static void drop_gate() {
            delete gate;
            gate = nullptr;
        }

        bool FirmwareGate::write(const uint8_t* data, size_t len) {
            if (!passed_) {
                const size_t k = head_.take(data, len);
                data += k;
                len -= k;
                if (!head_.full()) return true;
                const image_marker::Verdict v = image_marker::check(image_marker::running(), head_.buf, head_.n);
                if (!image_marker::allowed(v, asked_)) {
                    why_ = image_marker::reason(v);
                    Serial.printf("[OTA Engine] Image refused before writing: %s\n", why_);
                    return false;
                }
                if (v != image_marker::Verdict::Ok) Serial.printf("[OTA Engine] Image accepted: %s\n", image_marker::reason(v));
                passed_ = true;
                if (Update.write(head_.buf, head_.n) != head_.n) {
                    why_ = Update.errorString();
                    return false;
                }
            }
            if (len && Update.write(const_cast<uint8_t*>(data), len) != len) {
                why_ = Update.errorString();
                return false;
            }
            return true;
        }

        bool begin(UpdateType type) {
            err_msg = "NO_ERROR";
            int cmd;
            fs_update = false;
            fs_n = 0;
            fs_passed = false;
            drop_gate();
            if (type == UPDATE_TYPE_FIRMWARE) {
                cmd = U_FLASH;
                Serial.println("[OTA Engine] Initializing application firmware update...");
            } else if (type == UPDATE_TYPE_FILESYSTEM) {
                cmd = U_SPIFFS;
                fs_update = true;
                fs_priority::touch(millis());  // no new feed download or pass run from now (fs_priority.h)
                // One already running still uses the file system: writing the image now would mix its writes
                // into the new one. The mark above stops it within seconds, so a retry soon succeeds.
                if (SpaceManager::files_busy()) {
                    err_msg = "the CYD is finishing a satellite feed job: try again in a minute";
                    Serial.println("[OTA Engine] Filesystem update refused: the satellite feed is busy.");
                    return false;
                }
                Serial.println("[OTA Engine] Initializing LittleFS filesystem update...");
            } else {
                err_msg = "INVALID_UPDATE_TYPE";
                return false;
            }
            // UPDATE_SIZE_UNKNOWN = use the real partition size. The old hardcoded sizes
            // (0x180000 / 0xE0000) predated the current partitions.csv (review 2.1/2.2).
            if (cmd == U_FLASH) {
                gate = new (std::nothrow) FirmwareGate;
                if (!gate) {
                    err_msg = "no memory for the update";
                    return false;
                }
            }
            if (!Update.begin(UPDATE_SIZE_UNKNOWN, cmd)) {
                err_msg = Update.errorString();
                Serial.printf("[OTA CRITICAL] Partition allocation failed: %s\n", err_msg);
                drop_gate();
                return false;
            }
            return true;
        }

        bool write_chunk(uint8_t* data, size_t len) {
            if (fs_update) fs_priority::touch(millis());
            if (gate) {
                if (gate->write(data, len)) return true;
                err_msg = gate->why();
                Serial.printf("[OTA CRITICAL] Firmware not written: %s\n", err_msg);
                return false;
            }
            if (fs_update && !fs_passed) {
                const size_t k = image_marker::FS_NEED - fs_n < len ? image_marker::FS_NEED - fs_n : len;
                memcpy(fs_head + fs_n, data, k);
                fs_n += k;
                data += k;
                len -= k;
                if (fs_n < image_marker::FS_NEED) return true;
                const char* no = image_marker::fs_refusal(fs_head, fs_n, fs_partition_size());
                if (no) {
                    err_msg = no;
                    Serial.printf("[OTA Engine] Web files image refused before writing: %s\n", no);
                    return false;
                }
                fs_passed = true;
                if (Update.write(fs_head, fs_n) != fs_n) {
                    err_msg = Update.errorString();
                    return false;
                }
            }
            if (len && Update.write(data, len) != len) {
                err_msg = Update.errorString();
                Serial.printf("[OTA CRITICAL] Chunk write failure: %s\n", err_msg);
                return false;
            }
            return true;
        }

        bool end() {
            const bool short_fs = fs_update && !fs_passed;
            fs_update = false;
            if (short_fs) {
                Update.abort();
                err_msg = "not a QRPickle web files image (littlefs.bin)";
                Serial.println("[OTA CRITICAL] Web files upload too short to check.");
                return false;
            }
            const bool short_image = gate && !gate->complete();
            drop_gate();
            if (short_image) {
                Update.abort();
                err_msg = image_marker::reason(image_marker::Verdict::NoMarker);
                Serial.println("[OTA CRITICAL] Firmware upload ended before its marker.");
                return false;
            }
            if (!Update.end(true)) {
                err_msg = Update.errorString();
                Serial.printf("[OTA CRITICAL] Image incomplete or invalid: %s\n", err_msg);
                return false;
            }
            Serial.println("[OTA Engine] Image complete (firmware: boot partition switched; filesystem: written).");
            return true;
        }

        void abort() {
            fs_update = false;
            drop_gate();
            Update.abort();
            if (strcmp(err_msg, "NO_ERROR") == 0) err_msg = "SESSION_ABORTED";  // keep a refusal's reason
            Serial.println("[OTA Engine] Update session aborted.");
        }

        const char* get_error_string() { return err_msg; }

        void arm_rollback_guard() {
            const esp_partition_t* running = esp_ota_get_running_partition();
            if (!running) return;
            Preferences p;
            p.begin(NS, false);
            p.putString("prev", running->label);
            p.putUChar("trials", TRIAL_BOOTS);
            p.end();
            guard_active = false;  // the restart into the new image is its first trial
            Serial.printf("[OTA Guard] Armed: %u trial boots, fallback slot %s\n", TRIAL_BOOTS, running->label);
        }

        void rollback_boot_check() {
            const bool requested = requested_magic == REQUESTED && esp_reset_reason() == ESP_RST_SW;
            requested_magic = 0;
            Preferences p;
            p.begin(NS, false);
            uint8_t trials = p.getUChar("trials", 0);
            if (trials == 0) { p.end(); return; }

            char prev[17] = {0};
            p.getString("prev", prev, sizeof(prev));
            const esp_partition_t* running = esp_ota_get_running_partition();
            const esp_partition_t* back = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, prev);
            esp_app_desc_t back_desc;
            // No firmware to fall back to: a USB install since the guard was armed (after the move to layout B the other
            // slot starts at a new address with no image there; the old record stays in NVS). Nothing to roll back to.
            const bool nothing_there = !back || esp_ota_get_partition_description(back, &back_desc) != ESP_OK;
            if ((running && strcmp(running->label, prev) == 0) || nothing_there) {
                // Already back on the fallback slot (rolled back or never switched), or no fallback: disarm.
                p.putUChar("trials", 0);
                p.end();
                return;
            }
            if (!requested) {
                trials--;
                p.putUChar("trials", trials);
            }
            p.end();
            Serial.printf("[OTA Guard] Trial boot of new image%s, %u attempt(s) left after this one\n",
                          requested ? " (requested restart, not counted)" : "", trials);

            if (trials == 0) {
                const esp_partition_t* fallback =
                    esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, prev);
                if (fallback && esp_ota_set_boot_partition(fallback) == ESP_OK) {
                    Serial.printf("[OTA Guard] New image never became healthy; rolling back to %s\n", prev);
                    delay(200);
                    ESP.restart();
                }
                Serial.println("[OTA Guard] Rollback impossible (fallback slot missing); keeping image.");
                return;
            }
            guard_active = true;
        }

        void mark_healthy_if_ready(bool wifi_connected) {
            if (!guard_active || millis() < HEALTHY_AFTER_MS || !wifi_connected) return;
            guard_active = false;
            Preferences p;
            p.begin(NS, false);
            p.putUChar("trials", 0);
            p.end();
            Serial.println("[OTA Guard] New image healthy (60 s with WiFi); rollback disarmed.");
        }

        bool trial_pending() { return guard_active; }

        void restart_requested() {
            if (guard_active) requested_magic = REQUESTED;  // only a new image on trial gets the trial back
            ESP.restart();
            __builtin_unreachable();  // ESP.restart() is not marked noreturn
        }
    }
}
