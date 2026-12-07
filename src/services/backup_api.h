#pragma once
// Backups with secrets (v0.3.7), the web console's side: /api/backup/secrets and /api/backup/restore
// (registered in web_server.cpp). The CYD builds the plain secrets JSON (settings with the admin password, every
// profile's own secrets), seals it with the passphrase or its own device key (the filesystem upload), and
// opens it again on restore. Wiped after use: the plain text, the key, the passphrase and the request body (the
// routes). Copies inside ArduinoJson documents are freed but not wiped (as every other settings path).
#include <Arduino.h>
#include <ArduinoJson.h>

namespace services {
    namespace backup_api {

        // device: the CYD's own key (no passphrase). Answers the HTTP status and fills `out` with the JSON body:
        // 200 {"secrets":{...}}, 400 {"status":"passphrase"} (under 8 characters), 413 {"status":"too_big"},
        // 500 {"status":"failed"}.
        int make(const char* passphrase, bool device, String& out);

        // body: {"passphrase":"...","secrets":{...},"settings":{...} (optional: the backup's settings, applied in the
        // same staged change as the secrets)}. 200 {"status":"success","admin_changed":b,"restart":b,
        // "missing":[profile names not on this CYD]}, 400 {"status":"bad file"|"wrong passphrase"|"passphrase"},
        // 500 {"status":"failed"}. Settings secrets are staged for the main loop; profiles written at once.
        // check: only open the envelope and answer 200 {"status":"ok"} (the console checks the passphrase before it
        // writes anything); nothing is applied.
        int restore(JsonObjectConst body, bool device, String& out, bool check = false);

        constexpr size_t PASS_MIN = 8, PASS_MAX = 64;

        // The plain secrets JSON: {"settings":{secrets with the admin password},"profiles":{name:{own secrets}}}.
        // Also the USB export's "secrets_plain" (setup_serial.cpp).
        void plain_secrets(JsonDocument& plain);

        // Writes the profiles' secrets and stages `settings` (may be null) with the settings' secrets as one
        // change. `out` and the answer as restore()'s 200. Shared by restore() and the USB PUT SETTINGS.
        int apply_plain(JsonObjectConst plain, JsonObjectConst settings, String& out);
    }
}
