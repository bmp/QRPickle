#include "profile_manager.h"
#include "../config/config_json.h"
#include "../config/config_validation.h"
#include <LittleFS.h>

namespace services {
    namespace profile_manager {

        static String path_for(const char* name) {
            return "/profiles/" + String(name) + ".json";
        }

        std::vector<String> get_profile_list() {
            std::vector<String> list;
            File dir = LittleFS.open("/profiles", "r");
            if (!dir || !dir.isDirectory()) return list;

            File file = dir.openNextFile();
            while (file) {
                String name = String(file.name());
                if (name.endsWith(".json")) {
                    name.replace(".json", "");
                    list.push_back(name);
                }
                file = dir.openNextFile();
            }
            dir.close();
            return list;
        }

        bool read_profile(const char* name, config::Config& out, Secrets secrets) {
            if (!config::is_valid_profile_name(name)) return false;  // review 1.7
            File file = LittleFS.open(path_for(name), "r");
            if (!file) return false;
            JsonDocument doc;
            DeserializationError err = deserializeJson(doc, file);
            file.close();
            if (err || !doc.is<JsonObject>()) return false;
            // Profiles written before 0.2.0 used "scr_to" for the sleep timeout.
            if (doc["timeout"].isNull() && !doc["scr_to"].isNull()) doc["timeout"] = doc["scr_to"];

            const config::Config& live = config::get();
            out = live;
            if (secrets == Secrets::Own) config::clear_secrets(out);
            config::from_json(out, doc.as<JsonObjectConst>());
            config::sanitize(out, live);
            return true;
        }

        static bool write_profile(const char* name, const config::Config& c) {
            if (!config::is_valid_profile_name(name)) return false;
            if (!LittleFS.exists("/profiles")) LittleFS.mkdir("/profiles");
            File file = LittleFS.open(path_for(name), "w");
            if (!file) return false;
            JsonDocument doc;
            config::to_json(c, doc.to<JsonObject>(), config::Secrets::Include);
            bool ok = serializeJson(doc, file) > 0;
            file.close();
            return ok;
        }

        bool save_profile_from_json(const char* name, JsonObjectConst json, bool without_live_secrets) {
            if (!config::is_valid_profile_name(name)) return false;
            config::Config c;
            if (!read_profile(name, c, Secrets::Own)) {
                c = config::get();
                if (without_live_secrets) config::clear_secrets(c);
            }
            config::from_json(c, json);
            config::sanitize(c, config::get());
            return write_profile(name, c);
        }

        bool profile_secrets_to_json(const char* name, JsonObject out) {
            config::Config c;
            if (!read_profile(name, c, Secrets::Own)) return false;
            config::secrets_to_json(c, out, false);
            return true;
        }

        bool set_profile_secrets(const char* name, JsonObjectConst secrets) {
            config::Config c;
            if (!read_profile(name, c, Secrets::Own)) return false;
            config::secrets_from_json(secrets, c, false);
            return write_profile(name, c);
        }

        bool delete_profile(const char* name) {
            if (!config::is_valid_profile_name(name)) return false;
            return LittleFS.remove(path_for(name));
        }

        bool apply_profile_to_live(const char* name, bool* wifi_changed) {
            config::Config c;
            if (!read_profile(name, c, Secrets::LiveFallback)) return false;
            // The device's own name stays, like the admin password: a profile or a restored backup from another CYD
            // would clone it (review 2026-12-06).
            memcpy(c.host_name, config::get().host_name, sizeof(c.host_name));
            if (wifi_changed) *wifi_changed = config::wifi_changed(config::get(), c);
            config::mutable_get() = c;  // admin password: read_profile starts from the live one
            config::save();
            return true;
        }
    }
}
