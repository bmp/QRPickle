// PSK Reporter report lines (psk_parse.h).
#include "fuzz_util.h"
#include "services/psk_parse.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Str in(d, n);
    services::psk::Report r{};
    services::psk::parse_line(in.s, r);
    return 0;
}
