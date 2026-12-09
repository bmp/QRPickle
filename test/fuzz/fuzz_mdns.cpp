// mDNS packets from the LAN (mdns_proto.h): parsed as a query, then answered; also the conflict checks.
#include "fuzz_util.h"
#include "services/mdns_proto.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    uint8_t* p = (uint8_t*)malloc(n ? n : 1);
    memcpy(p, d, n);
    static const uint8_t ip[4] = {192, 168, 0, 4};
    const char* host = "qrpickle";
    const services::mdns::Query q = services::mdns::parse_query(p, n, host, ip);
    if (q.what) {
        uint8_t out[512];
        services::mdns::build_response(out, sizeof(out), host, ip, q.what, false, q);
        services::mdns::build_response(out, sizeof(out), host, ip, q.what, true, q);
    }
    services::mdns::claims_host(p, n, host, ip);
    services::mdns::loses_tiebreak(p, n, host, ip);
    free(p);
    return 0;
}
