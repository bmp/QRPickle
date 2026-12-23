#pragma once
#include <Arduino.h>
#include "../core/image_marker.h"

namespace services {
    namespace ota_manager {

        enum UpdateType {
            UPDATE_TYPE_FIRMWARE,
            UPDATE_TYPE_FILESYSTEM,
            UPDATE_TYPE_UNKNOWN
        };

        // Starts an update into the inactive app slot (firmware) or the LittleFS partition.
        // The size is taken from the partition table (review 2.1/2.2).
        bool begin(UpdateType type);
        bool write_chunk(uint8_t* data, size_t len);
        // Checks the image is complete and switches the boot partition (firmware).
        // Note: this is not a signature check.
        bool end();
        void abort();
        const char* get_error_string();

        // Firmware uploads (web console and Cloud OTA, v0.4): writes through Update, holding the image's first
        // bytes until its marker is read (core/image_marker.h). A refused image is never written: the slot is
        // untouched. Update.begin() must have succeeded; allocate it on the heap (~340 B).
        class FirmwareGate {
        public:
            // asked: someone confirmed another edition or an older version (web console); Cloud OTA passes false.
            explicit FirmwareGate(bool asked = true) : asked_(asked) {}
            // False when the image is refused (why() names the reason) or a flash write failed (Update's error).
            bool write(const uint8_t* data, size_t len);
            // False when the image ended before its marker (too short to be a firmware).
            bool complete() const { return passed_; }
            const char* why() const { return why_; }

        private:
            image_marker::Head head_{};
            bool asked_;
            bool passed_ = false;
            const char* why_ = "";
        };

        // Trial-boot rollback (review 2.6). After a firmware update, the previous app slot is
        // remembered with 3 boot attempts. Each boot spends one; reaching 0 before the new
        // image is marked healthy boots the previous slot again.
        void arm_rollback_guard();     // call right before restarting into a new image
        void rollback_boot_check();    // call early in setup()
        void mark_healthy_if_ready(bool wifi_connected);  // call from loop()
        bool trial_pending();  // a new image not yet marked healthy (it needs WiFi for that)
        // A restart the user asked for (web files upload, settings, Reboot): it doesn't spend a trial boot.
        [[noreturn]] void restart_requested();
    }
}
