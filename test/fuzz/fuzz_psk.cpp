// PSK Reporter reply lines (psk_parse.h): reports and the closing tag.
#include "fuzz_util.h"
#include "services/psk_parse.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Str in(d, n);
    services::psk::Report r{};
    services::psk::parse_line(in.s, r);
    services::psk::is_reply_end(in.s);
    return 0;
}
