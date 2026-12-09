// HamAlert telnet: cluster-style spot lines and JSON spots (hamalert_parse).
#include "fuzz_util.h"
#include "services/hamalert_parse.h"
#include "services/hamalert_parse.cpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Str in(d, n);
    services::hamalert::SpotFields f{};
    services::hamalert::split_spot(in.s, f);
    services::hamalert::JsonSpot j{};
    services::hamalert::parse_json_spot(in.s, j);
    return 0;
}
