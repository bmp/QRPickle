#include "backup_api.h"
#include "backup_crypto.h"
#include "profile_manager.h"
#include "web_server.h"
#include "../config/config.h"
#include "../config/config_json.h"
#include "../config/config_validation.h"
#include <string.h>

namespace services {
    namespace backup_api {

        namespace {
            using namespace services::backup;

            int answer(String& out, int code, const char* status) {
                out = String("{\"status\":\"") + status + "\"}";
                return code;
            }

            // The key for this backup: the device key, or PBKDF2 of the passphrase with `salt`.
            bool key_for(const char* passphrase, bool device, const uint8_t salt[SALT], uint32_t iter, uint8_t key[KEY]) {
                return device ? device_key(key) : derive_key(passphrase, salt, iter, key);
            }
        }

        void plain_secrets(JsonDocument& plain) {
            config::secrets_to_json(config::get(), plain["settings"].to<JsonObject>(), true);
            JsonObject profiles = plain["profiles"].to<JsonObject>();
            for (const String& name : profile_manager::get_profile_list()) {
                profile_manager::profile_secrets_to_json(name.c_str(), profiles[name].to<JsonObject>());
            }
        }

        int apply_plain(JsonObjectConst plain, JsonObjectConst settings, String& out) {
            auto* c = new (std::nothrow) config::Config(config::get());
            if (!c) return answer(out, 500, "failed");
            // The file's settings go in the same staged change: a second one would replace this (or restart first).
            if (!settings.isNull()) config::from_json(*c, settings);
            config::secrets_from_json(plain["settings"].as<JsonObjectConst>(), *c, true);
            config::sanitize(*c, config::get());  // an invalid admin password keeps the current one
            const bool admin_changed = strcmp(c->admin_password, config::get().admin_password) != 0;
            const bool restart = config::wifi_changed(config::get(), *c) || config::board_changed(config::get(), *c);
            web_server_stage_config(c);  // applied (and the restart done) on the main loop

            JsonDocument doc;
            doc["status"] = "success";
            doc["admin_changed"] = admin_changed;
            doc["restart"] = restart;
            JsonArray missing = doc["missing"].to<JsonArray>();
            for (JsonPairConst p : plain["profiles"].as<JsonObjectConst>()) {
                const char* name = p.key().c_str();
                if (!config::is_valid_profile_name(name) || !profile_manager::set_profile_secrets(name, p.value().as<JsonObjectConst>())) missing.add(name);
            }
            serializeJson(doc, out);
            return 200;
        }

        int make(const char* passphrase, bool device, String& out) {
            if (!device && (!passphrase || strlen(passphrase) < PASS_MIN || strlen(passphrase) > PASS_MAX)) return answer(out, 400, "passphrase");

            JsonDocument plain;
            plain_secrets(plain);
            const size_t n = measureJson(plain);
            if (n > MAX_PLAIN) return answer(out, 413, "too_big");
            char* text = (char*)malloc(n + 1);
            if (!text) return answer(out, 500, "failed");
            serializeJson(plain, text, n + 1);
            plain.clear();

            uint8_t salt[SALT], key[KEY];
            random_bytes(salt, SALT);
            Envelope env{};
            const bool ok = key_for(passphrase, device, salt, ITER, key) && seal(key, ITER, salt, text, n, env);
            wipe(key, KEY);
            wipe(text, n);
            free(text);
            if (!ok) return answer(out, 500, "failed");

            JsonDocument doc;
            write_envelope(env, doc["secrets"].to<JsonObject>());
            free_envelope(env);
            if (doc["secrets"]["ct"].isNull()) return answer(out, 500, "failed");
            serializeJson(doc, out);
            return 200;
        }

        int restore(JsonObjectConst body, bool device, String& out, bool check) {
            char pass[PASS_MAX + 1] = "";
            if (!device) {
                const char* p = body["passphrase"].is<const char*>() ? body["passphrase"].as<const char*>() : "";
                if (!*p || strlen(p) > PASS_MAX) return answer(out, 400, "passphrase");
                strncpy(pass, p, PASS_MAX);
            }
            Envelope env{};
            if (parse_envelope(body["secrets"].as<JsonObjectConst>(), env) != Parse::Ok) {
                wipe(pass, sizeof(pass));
                return answer(out, 400, "bad file");
            }
            uint8_t key[KEY];
            const bool have_key = key_for(pass, device, env.salt, env.iter, key);
            wipe(pass, sizeof(pass));
            char* text = nullptr;
            size_t n = 0;
            const Open r = have_key ? open(key, env, &text, &n) : Open::NoMemory;
            wipe(key, KEY);
            free_envelope(env);
            if (r == Open::WrongKey) return answer(out, 400, "wrong passphrase");
            if (r != Open::Ok) return answer(out, 500, "failed");

            JsonDocument plain;
            const DeserializationError err = deserializeJson(plain, text, n);
            wipe(text, n);
            free(text);
            if (err || !plain["settings"].is<JsonObjectConst>()) return answer(out, 400, "bad file");
            if (check) return answer(out, 200, "ok");
            const int code = apply_plain(plain.as<JsonObjectConst>(), body["settings"].as<JsonObjectConst>(), out);
            plain.clear();
            return code;
        }
    }
}
