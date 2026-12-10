// Version strings from ota.json (version.h): two per input, compared both ways.
#include "fuzz_util.h"
#include "services/version.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    fuzz::Lines lines(d, n);
    char* a = lines.next();
    char* b = lines.next();
    services::compare_versions(a, b);
    services::compare_versions(b, a);
    free(a);
    free(b);
    return 0;
}
