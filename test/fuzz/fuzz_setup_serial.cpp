// Set up over USB (setup_serial_proto): a session of QRPSETUP lines, one per input line, as a browser or
// anything else on the USB port could send them.
#include "fuzz_util.h"
#include "services/setup_serial_proto.h"
#include "services/setup_serial_proto.cpp"

using namespace services::setup_proto;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    Proto p;
    fuzz::Lines lines(d, n);
    uint32_t now = 0;
    while (lines.more()) {
        char* l = lines.next();
        now += (uint8_t)l[0] * 50u;  // time moves, sometimes past TIMEOUT_MS
        const Result r = p.line(l, now, (l[0] & 1) != 0);
        if (r.act == Act::Apply || r.act == Act::Put) {
            if (r.json) {
                volatile char sink = 0;
                for (size_t i = 0; i < r.json_len; i++) sink ^= r.json[i];  // the JSON must be readable to its length
                (void)sink;
            }
            p.done();
        }
        p.tick(now);
        free(l);
    }
    return 0;
}
