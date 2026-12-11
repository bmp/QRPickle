#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>
#include "../config/config.h"
#include "../core/edition_gen.h"
#if QRP_HAS(PROFILES)

// Profiles are JSON files under /profiles holding every setting except the admin password,
// with the keys of /api/config (config_json.h). Writing the filesystem image erases them.
namespace services {
    namespace profile_manager {

        enum class Secrets : uint8_t {
            Own,           // only the profile's own secrets (blank if it has none): viewing/editing
            LiveFallback   // a blank profile secret keeps the device's current one: applying
        };

        std::vector<String> get_profile_list();

        // Settings missing from the file keep the live values; the result is sanitized.
        bool read_profile(const char* name, config::Config& out, Secrets secrets);

        enum class SaveResult : uint8_t {
            Ok,
            Invalid,  // not a valid profile name
            Full,  // a new profile while profile_cap::MAX_PROFILES are stored (v0.4)
            Failed  // the file couldn't be written
        };

        // Creates or updates a profile from web console JSON (keys as in /api/config). An existing
        // profile is the base for an edit; a new one starts from the live settings, with the live
        // secrets unless `without_live_secrets` (restoring a backup, which never contains secrets).
        // A new profile is refused when the CYD keeps its most (profile_cap.h); an existing one can always be saved.
        SaveResult save_profile_from_json(const char* name, JsonObjectConst json, bool without_live_secrets);

        bool delete_profile(const char* name);

        // Backups with secrets (v0.3.7): a profile's own secrets (config::secrets_to_json, no admin password), and
        // writing them back into an existing profile file (false if it doesn't exist).
        bool profile_secrets_to_json(const char* name, JsonObject out);
        bool set_profile_secrets(const char* name, JsonObjectConst secrets);

        // Call from the main loop only.
        // wifi_changed (optional): set when the profile's WiFi details differ from the live ones,
        // so the caller restarts the board to join (config::wifi_changed).
        bool apply_profile_to_live(const char* name, bool* wifi_changed = nullptr);
    }
}
#else  // an edition without it: callers compile, nothing runs
namespace services {
    namespace profile_manager {
        enum class Secrets : uint8_t { Own,
                                       LiveFallback };
        enum class SaveResult : uint8_t { Ok,
                                          Invalid,
                                          Full,
                                          Failed };
        inline std::vector<String> get_profile_list() { return {}; }
        inline bool read_profile(const char*, config::Config&, Secrets) { return false; }
        inline SaveResult save_profile_from_json(const char*, JsonObjectConst, bool) { return SaveResult::Failed; }
        inline bool delete_profile(const char*) { return false; }
        inline bool profile_secrets_to_json(const char*, JsonObject) { return false; }
        inline bool set_profile_secrets(const char*, JsonObjectConst) { return false; }
        inline bool apply_profile_to_live(const char*, bool* = nullptr) { return false; }
    }  // namespace profile_manager
}  // namespace services
#endif  // QRP_HAS(PROFILES)
