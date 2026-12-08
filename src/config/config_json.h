#pragma once
#include <ArduinoJson.h>
#include "config.h"

// One JSON field table for the web API (/api/config) and profile files (review 1.9).
// The admin password is not in the table: profiles never hold it and the API only accepts it
// explicitly ("admin_pw" in /api/config/save).
namespace config {

    // Masked output shows the last 2 characters of a secret ("<key>_tail") only from this length on.
    constexpr size_t SECRET_TAIL_MIN = 6;

    enum class Secrets : uint8_t {
        Mask,     // "" plus "<key>_set": true/false (web API, review 1.3)
        Include   // the stored value (profile files on the device only)
    };

    void to_json(const Config& c, JsonObject out, Secrets secrets);

    // Keys that are missing or of the wrong type keep c's value; a blank or "unset" secret keeps
    // c's secret. Numbers are range-limited to their field; call sanitize() afterwards.
    void from_json(Config& c, JsonObjectConst in);

    // Blanks WiFi password, API key, APRS passcode and HamAlert password.
    void clear_secrets(Config& c);

    // Backups with secrets (v0.3.7): every secret of c (the table's SECRET fields, networks 2-5's passwords as
    // "wifi_list", and with with_admin the admin password as "admin_password") in out, and back. A key missing
    // from `in` keeps c's value; an empty string clears it.
    void secrets_to_json(const Config& c, JsonObject out, bool with_admin);
    void secrets_from_json(JsonObjectConst in, Config& c, bool with_admin);

}  // namespace config
