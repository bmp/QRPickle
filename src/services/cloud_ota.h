#pragma once
#include <Arduino.h>
#include "../core/edition_gen.h"
#if QRP_HAS(CLOUD_OTA)

namespace services {
    namespace cloud_ota {

        // From ota.json, published by CI to GitHub Pages next to firmware.bin (review 2.9).
        struct ReleaseInfo {
            bool update_available;
            char latest_version[16];
            char release_notes[128];
            char firmware_url[112];
            char sha256[65];        // hex; a release without it is never flashed
            bool other_edition;  // the channel publishes another edition: update from a file instead
        };

        // Starts a background task that reads ota.json.
        bool start_background_check();  // false: not started (network busy or already done); retry soon

        // Re-runs the check in the background (non-blocking; review 2.5). Ignored while a
        // check or flash is already running.
        void force_update_check();

        bool is_update_available();
        bool is_check_running();
        // True once an update check has succeeded (boot retries stop then).
        bool is_check_complete();
        // Result of the most recent check (for diagnosis); age 0 = no check finished yet.
        bool last_check_ok();
        const char* last_check_error();
        uint32_t last_check_age_s();
        ReleaseInfo get_release_info();

        // Streams firmware.bin into the inactive slot and verifies its SHA-256 against ota.json
        // before switching (review 2.4). Restarts on success and on failure (review 2.3).
        bool execute_firmware_flash();
        // A Cloud OTA install runs (it owns the updater until it restarts the CYD).
        bool is_flashing();
    }
}
#else  // an edition without it: callers compile, nothing runs
namespace services {
    namespace cloud_ota {
        struct ReleaseInfo {
            bool update_available;
            char latest_version[16];
            char release_notes[128];
            char firmware_url[112];
            char sha256[65];
            bool other_edition;
        };
        inline bool start_background_check() { return true; }
        inline void force_update_check() {}
        inline bool is_update_available() { return false; }
        inline bool is_check_running() { return false; }
        inline bool is_check_complete() { return true; }  // nothing to retry: the boot timer stops
        inline bool last_check_ok() { return false; }
        inline const char* last_check_error() { return ""; }
        inline uint32_t last_check_age_s() { return 0; }
        inline ReleaseInfo get_release_info() { return ReleaseInfo{}; }
        inline bool execute_firmware_flash() { return false; }
        inline bool is_flashing() { return false; }
    }  // namespace cloud_ota
}  // namespace services
#endif  // QRP_HAS(CLOUD_OTA)
