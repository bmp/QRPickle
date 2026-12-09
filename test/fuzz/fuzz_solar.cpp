// hamqsl.com solar XML (solar_parse).
#include "fuzz_util.h"
#include "services/solar_parse.h"
#include "services/solar_parse.cpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Str in(d, n);
    services::solar::SolarData s{};
    if (services::solar::parse_xml(in.s, s)) services::solar::is_storm(s);
    return 0;
}
