// Satellite feed (space_parse): one JSON object per input, read as a satellite and as an event.
#include "fuzz_util.h"
#include <ArduinoJson.h>
#include "services/space_parse.h"
#include "services/space_parse.cpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Str in(d, n);
    services::space::categories_from_letters(in.s);
    JsonDocument doc;
    if (deserializeJson(doc, (const char*)d, n)) return 0;
    services::space::Sat s{};
    services::space::parse_sat(doc.as<JsonObjectConst>(), s);
    services::space::Event e{};
    services::space::parse_event(doc.as<JsonObjectConst>(), e);
    return 0;
}
