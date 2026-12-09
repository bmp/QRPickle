// APRS-IS packet fields (aprs_parse): position, weather comment, addressee.
#include "fuzz_util.h"
#include "services/aprs_parse.h"
#include "services/aprs_parse.cpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Lines lines(d, n);
    char* a = lines.next();
    char* b = lines.next();
    float lat, lon;
    char table, symbol;
    services::aprs::parse_uncompressed_latlon(a, lat, lon, table, symbol);
    services::aprs::Weather w{};
    services::aprs::parse_weather(a, w);
    services::aprs::addressed_to(a, b);
    free(a);
    free(b);
    return 0;
}
