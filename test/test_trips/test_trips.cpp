// Trips from the SD movement trace (src/services/gps_trips.h): the line parser, splitting at gaps, summaries,
// keeping the newest trips, thinning a trip for drawing, fitting it into a box, and the card-read gate.
#include <unity.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../../src/services/gps_trips.h"

using namespace services::gps_trips;

void setUp() {}
void tearDown() {}

static Row row(uint32_t utc, int32_t lat_e6, int32_t lon_e6 = 77599073, int32_t kn10 = 50) {
    Row r{};
    r.utc = utc;
    r.lat_e6 = lat_e6;
    r.lon_e6 = lon_e6;
    r.speed_kn10 = kn10;
    r.course10 = 450;
    strcpy(r.grid, "MK82tw");
    return r;
}

static bool parse(const char* s, Row& r) { return parse_line(s, strlen(s), r); }

void test_parse_line() {
    Row r{};
    TEST_ASSERT_TRUE(parse("3600,1766570000,12.921494,77.599073,MK82tw,6.4,45.0", r));
    TEST_ASSERT_EQUAL_UINT32(1766570000u, r.utc);
    TEST_ASSERT_EQUAL_INT32(12921494, r.lat_e6);
    TEST_ASSERT_EQUAL_INT32(77599073, r.lon_e6);
    TEST_ASSERT_EQUAL_INT32(64, r.speed_kn10);
    TEST_ASSERT_EQUAL_INT32(450, r.course10);
    TEST_ASSERT_EQUAL_STRING("MK82tw", r.grid);
    TEST_ASSERT_TRUE(parse("3600,1766570000,12.921494,77.599073,MK82tw,6.4,45.0\r", r));
    TEST_ASSERT_TRUE(parse("3600,1766570000,-33.900000,-151.200000,QF56od,-1.0,-1.0", r));
    TEST_ASSERT_EQUAL_INT32(-1, r.speed_kn10);
    TEST_ASSERT_EQUAL_INT32(-1, r.course10);
    TEST_ASSERT_EQUAL_INT32(-33900000, r.lat_e6);
    TEST_ASSERT_FALSE(parse("uptime_s,utc,lat,lon,grid,speed_kn,course_deg", r));
    TEST_ASSERT_FALSE(parse("3600,1766570000,12.921494,77.599073,MK82tw,6.4", r));  // 6 fields
    TEST_ASSERT_FALSE(parse("3600,1766570000,91.0,77.599073,MK82tw,6.4,45.0", r));  // latitude
    TEST_ASSERT_FALSE(parse("3600,1766570000,12.9,181.0,MK82tw,6.4,45.0", r));  // longitude
    TEST_ASSERT_FALSE(parse("3600,1766570000,12.9,77.5,MK82tw,6.4,45.0,extra", r));  // 8 fields
    TEST_ASSERT_FALSE(parse("3600,1766570000,12.9x,77.5,MK82tw,6.4,45.0", r));  // junk in a number
    TEST_ASSERT_FALSE(parse("3600,1766570000,12.9,77.5,MK82twXYZ,6.4,45.0", r));  // grid too long
    TEST_ASSERT_FALSE(parse("", r));
    char lng[200];
    memset(lng, '1', sizeof(lng) - 1);
    lng[sizeof(lng) - 1] = 0;
    TEST_ASSERT_FALSE(parse(lng, r));
}

void test_split_by_gap() {
    Trip t[4];
    Builder b{t, 4};
    const uint32_t s = 1766570000;
    b.add(row(s, 12900000));
    b.add(row(s + 30, 12901000));
    b.add(row(s + 60, 12902000));
    b.add(row(s + 60 + TRIP_GAP_S + 1, 12903000));
    b.add(row(s + 60 + TRIP_GAP_S + 31, 12904000));
    b.finish();
    TEST_ASSERT_EQUAL_UINT(2, b.count);
    TEST_ASSERT_EQUAL_UINT16(3, t[0].points);
    TEST_ASSERT_EQUAL_UINT16(2, t[1].points);
    TEST_ASSERT_EQUAL_UINT32(0, t[0].first_row);
    TEST_ASSERT_EQUAL_UINT32(3, t[1].first_row);

    Builder same{t, 4};  // a gap of exactly TRIP_GAP_S stays one trip
    same.add(row(s, 12900000));
    same.add(row(s + TRIP_GAP_S, 12901000));
    same.finish();
    TEST_ASSERT_EQUAL_UINT(1, same.count);

    Builder back{t, 4};  // time going backwards (a clock fix) starts a new trip
    back.add(row(s + 100, 12900000));
    back.add(row(s + 130, 12901000));
    back.add(row(s, 12902000));
    back.add(row(s + 30, 12903000));
    back.finish();
    TEST_ASSERT_EQUAL_UINT(2, back.count);
}

void test_skip_no_utc_and_single() {
    Trip t[4];
    Builder b{t, 4};
    const uint32_t s = 1766570000;
    b.add(row(0, 12900000));
    b.add(row(s, 12900000));  // alone between two gaps: no trip
    b.add(row(s + 2000, 12901000));
    b.add(row(0, 12901500));
    b.add(row(s + 2030, 12902000));
    b.finish();
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL_UINT32(2, b.skipped);
    TEST_ASSERT_EQUAL_UINT16(2, t[0].points);
    TEST_ASSERT_EQUAL_UINT32(1, t[0].first_row);  // rows count only accepted points
}

void test_across_files() {
    // The previous file's last lines and the current file's first: fed in that order, one trip.
    Trip t[2];
    Builder b{t, 2};
    const char* older[] = {"uptime_s,utc,lat,lon,grid,speed_kn,course_deg",
                           "100,1766570000,12.900000,77.500000,MK82tv,5.0,10.0",
                           "130,1766570030,12.901000,77.500000,MK82tv,5.0,10.0"};
    const char* newer[] = {"uptime_s,utc,lat,lon,grid,speed_kn,course_deg",
                           "160,1766570060,12.902000,77.500000,MK82tv,5.0,10.0"};
    Row r{};
    for (const char* l : older)
        if (parse(l, r)) b.add(r);
    for (const char* l : newer)
        if (parse(l, r)) b.add(r);
    b.finish();
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_EQUAL_UINT16(3, t[0].points);
}

void test_summary() {
    Trip t[1];
    Builder b{t, 1};
    const uint32_t s = 1766570000;
    Row a = row(s, 12900000, 77500000, 40), m = row(s + 60, 12910000, 77500000, 95), z = row(s + 120, 12920000, 77500000, 30);
    strcpy(z.grid, "MK82ua");
    b.add(a);
    b.add(m);
    b.add(z);
    b.finish();
    TEST_ASSERT_EQUAL_UINT(1, b.count);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 2.22f, t[0].km);
    TEST_ASSERT_EQUAL_INT32(95, t[0].top_kn10);
    TEST_ASSERT_EQUAL_UINT32(s, t[0].start_utc);
    TEST_ASSERT_EQUAL_UINT32(s + 120, t[0].end_utc);
    TEST_ASSERT_EQUAL_STRING("MK82tw", t[0].from_grid);
    TEST_ASSERT_EQUAL_STRING("MK82ua", t[0].to_grid);
}

void test_keep_newest() {
    Trip t[TRIPS_MAX];
    Builder b{t, TRIPS_MAX};
    uint32_t s = 1766570000;
    for (int i = 0; i < 35; i++, s += 10000) {
        b.add(row(s, 12900000));
        b.add(row(s + 30, 12901000));
    }
    b.finish();
    TEST_ASSERT_EQUAL_UINT(TRIPS_MAX, b.count);
    TEST_ASSERT_TRUE(b.older_dropped);
    TEST_ASSERT_EQUAL_UINT32(s - 10000, t[b.count - 1].start_utc);  // oldest first, the newest last
    TEST_ASSERT_EQUAL_UINT32(1766570000u + 5 * 10000, t[0].start_utc);
}

void test_picker_thins() {
    Row out[TRIP_DRAW_MAX];
    Picker p{100, 500, out, TRIP_DRAW_MAX};
    for (uint32_t i = 0; i < 700; i++) p.add(row(1766570000 + i, 12900000 + (int32_t)i));
    TEST_ASSERT_TRUE(p.n <= TRIP_DRAW_MAX);
    TEST_ASSERT_TRUE(p.n >= TRIP_DRAW_MAX / 2);
    TEST_ASSERT_EQUAL_INT32(12900000 + 100, out[0].lat_e6);
    TEST_ASSERT_EQUAL_INT32(12900000 + 599, out[p.n - 1].lat_e6);

    Picker small{3, 10, out, TRIP_DRAW_MAX};
    for (uint32_t i = 0; i < 20; i++) small.add(row(1766570000 + i, 12900000 + (int32_t)i));
    TEST_ASSERT_EQUAL_UINT(10, small.n);
    TEST_ASSERT_EQUAL_INT32(12900000 + 3, out[0].lat_e6);
}

void test_fit() {
    Row r[2] = {row(1, 12900000, 77500000), row(2, 12900090, 77500000)};  // 10 m apart
    const Fit f = fit(r, 2, 186, 158);
    TEST_ASSERT_TRUE(f.scale > 0);
    int16_t x, y;
    for (int i = 0; i < 2; i++) {
        f.place(r[i], x, y);
        TEST_ASSERT_TRUE(x >= 0 && x <= 186 && y >= 0 && y <= 158);
    }
    f.place(r[0], x, y);
    int16_t x1, y1;
    f.place(r[1], x1, y1);
    TEST_ASSERT_TRUE(y1 < y);  // north is up

    Row same[2] = {row(1, 12900000), row(2, 12900000)};
    const Fit g = fit(same, 2, 186, 158);
    TEST_ASSERT_FALSE(isnan(g.scale));
    g.place(same[0], x, y);
    TEST_ASSERT_EQUAL_INT16(93, x);
    TEST_ASSERT_EQUAL_INT16(79, y);
}

// e6 values near 77 degrees are past a float's exact integers: the box must come from integer differences.
void test_fit_small_offsets_stay_in_box() {
    Row pairs[2][2] = {{row(1, 12900000, 77600003), row(2, 12900000, 77600091)},
                       {row(1, 12900000, 77600005), row(2, 12900001, 77600011)}};
    for (auto& r : pairs) {
        const Fit f = fit(r, 2, 172, 158);
        for (int i = 0; i < 2; i++) {
            int16_t x, y;
            f.place(r[i], x, y);
            TEST_ASSERT_TRUE(x >= 0 && x <= 172);
            TEST_ASSERT_TRUE(y >= 0 && y <= 158);
        }
    }
}

void test_read_gate() {
    TEST_ASSERT_FALSE(read_allowed(true));
    TEST_ASSERT_TRUE(read_allowed(false));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_parse_line);
    RUN_TEST(test_split_by_gap);
    RUN_TEST(test_skip_no_utc_and_single);
    RUN_TEST(test_across_files);
    RUN_TEST(test_summary);
    RUN_TEST(test_keep_newest);
    RUN_TEST(test_picker_thins);
    RUN_TEST(test_fit);
    RUN_TEST(test_fit_small_offsets_stay_in_box);
    RUN_TEST(test_read_gate);
    return UNITY_END();
}
