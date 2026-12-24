// The SD movement trace (services/gps_trips.h): every line through the parser, the rows into a Builder that keeps
// few trips, then a Picker over the first trip and the projection of what it picked.
#include <string.h>
#include "fuzz_util.h"
#include "services/gps_trips.h"

using namespace services::gps_trips;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* d, size_t n) {
    Trip trips[4];
    Builder b{trips, 4};
    fuzz::Lines lines(d, n);
    while (lines.more()) {
        char* s = lines.next();
        Row r{};
        if (parse_line(s, strlen(s), r)) b.add(r);
        free(s);
    }
    b.finish();
    if (!b.count) return 0;
    Row out[8];
    Picker p{trips[0].first_row, trips[0].points, out, 8};
    fuzz::Lines again(d, n);
    while (again.more()) {
        char* s = again.next();
        Row r{};
        if (parse_line(s, strlen(s), r)) p.add(r);
        free(s);
    }
    const Fit f = fit(out, p.n, 186, 158);
    int16_t x, y;
    for (size_t i = 0; i < p.n; i++) f.place(out[i], x, y);
    return 0;
}
