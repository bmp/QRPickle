// SOTA cluster telnet lines (sota_cluster_parse): one line per input.
#include "fuzz_util.h"
#include "services/sota_cluster_parse.h"
#include "services/sota_cluster_parse.cpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Str in(d, n);
    services::sota_cluster::ParsedSpot s{};
    services::sota_cluster::parse_line(in.s, s);
    services::sota_cluster::spot_recent(in.s, 600, 30);
    services::sota_cluster::is_summit_ref(in.s);
    return 0;
}
