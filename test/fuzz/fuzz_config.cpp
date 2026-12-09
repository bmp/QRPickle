// Settings JSON (config_json + config_validation): what /api/config, profiles, backups and Set up over USB
// apply. from_json, then sanitize, then the secrets path, as the device does.
#include "fuzz_util.h"
#include <ArduinoJson.h>
#include "config/config.h"
#include "config/config_validation.h"
#include "config/config_validation.cpp"
#include "config/config_json.h"
#include "config/config_json.cpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    JsonDocument doc;
    if (deserializeJson(doc, (const char*)d, n)) return 0;
    const JsonObjectConst in = doc.as<JsonObjectConst>();
    config::Config previous{};
    config::Config c = previous;
    config::from_json(c, in);
    config::sanitize(c, previous);
    config::secrets_from_json(in, c, true);
    config::sanitize(c, previous);
    JsonDocument back;
    config::to_json(c, back.to<JsonObject>(), config::Secrets::Include);
    return 0;
}
