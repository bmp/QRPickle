// Backup restore (backup_format): base64 and the encrypted envelope from an uploaded file.
#include "fuzz_util.h"
#include <ArduinoJson.h>
#include "services/backup_format.h"
#include "services/backup_format.cpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Str in(d, n);
    uint8_t out[256];
    services::backup::b64_decode(in.s, out, sizeof(out));
    JsonDocument doc;
    if (deserializeJson(doc, (const char*)d, n)) return 0;
    services::backup::Envelope e{};
    if (services::backup::parse_envelope(doc.as<JsonObjectConst>(), e) == services::backup::Parse::Ok)
        services::backup::free_envelope(e);
    return 0;
}
