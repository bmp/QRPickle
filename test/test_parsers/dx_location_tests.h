#pragma once
// DX spot locations (services/dx_location.h) and the shared distance sort (ui/sort_order.h). The spot
// lines are real ones captured from each cluster program on 2026-12-02 (docs/TASKS.md v0.3.3).
#include <unity.h>
#include <string.h>
#include "../../src/services/dx_location.h"
#include "../../src/services/dx_status_text.h"
#include "../../src/ui/sort_order.h"

inline void test_dx_cluster_detected_from_greeting() {
    using services::dxloc::Cluster;
    using services::dxloc::detect;
    TEST_ASSERT_TRUE(detect("running DXSpider V1.57 build 940") == Cluster::DXSpider);
    TEST_ASSERT_TRUE(detect("VU3GLJ de G6NHU-2  2-Dec-2026 1716Z dxspider >") == Cluster::DXSpider);
    TEST_ASSERT_TRUE(detect("VU3GLJ de VE7CC-1 02-Dec-2026 1733Z   CCC >") == Cluster::CC);
    TEST_ASSERT_TRUE(detect("Welcome to NC7J, running AR-Cluster 6.6.247.16.") == Cluster::AR);
    TEST_ASSERT_TRUE(detect("VU3GLJ de NC7J 02-Dec 1740Z arc6>") == Cluster::AR);
    TEST_ASSERT_TRUE(detect("Capabilities: ve7cc rbn") == Cluster::Unknown);  // a DXSpider line, not CC
    TEST_ASSERT_TRUE(detect("Greetings from the VE7CC-1 cluster.") == Cluster::Unknown);
    TEST_ASSERT_TRUE(detect("") == Cluster::Unknown);
    TEST_ASSERT_EQUAL_STRING("set/dxgrid", services::dxloc::login_command(Cluster::DXSpider));
    TEST_ASSERT_EQUAL_STRING("set/dxcq", services::dxloc::login_command(Cluster::CC));
    TEST_ASSERT_EQUAL_STRING("set/dx/extension grid", services::dxloc::login_command(Cluster::AR));
    TEST_ASSERT_NULL(services::dxloc::login_command(Cluster::Unknown));
}

inline void test_dx_location_from_the_field_before_the_time() {
    using services::dxloc::Cluster;
    using services::dxloc::parse;
    float lat = 0, lon = 0;
    bool approx = true;
    // DXSpider with set/dxgrid: the DX grid, the spotter's after the time
    TEST_ASSERT_TRUE(parse("DX de LZ1001SWL:   7074.0  CN8NS       FT8 -4 dB 1983 Hz         IM63 1902Z LN76",
                           Cluster::DXSpider, lat, lon, approx));
    TEST_ASSERT_FALSE(approx);
    TEST_ASSERT_FLOAT_WITHIN(0.6f, 33.5f, lat);  // IM63 centre
    TEST_ASSERT_FLOAT_WITHIN(1.1f, -7.0f, lon);
    // no grid known: nothing (the spotter's grid after the time is not the DX's)
    TEST_ASSERT_FALSE(parse("DX de AG3I:      28031.3  WJ9B         CW                             1903Z FN00",
                            Cluster::DXSpider, lat, lon, approx));
    // DXSpider numbers are ITU zones (no table): ignored
    TEST_ASSERT_FALSE(parse("DX de F6HTJ:    144174.0  IU5REE       JN53er<tr>JN12kq            28 1736Z JN12",
                            Cluster::DXSpider, lat, lon, approx));
    // CC Cluster with set/dxcq: the DX's CQ zone, an estimate
    TEST_ASSERT_TRUE(parse("DX de N2RIT-3:   14280.0  M0RDX        USB                         14 1747Z 5",
                           Cluster::CC, lat, lon, approx));
    TEST_ASSERT_TRUE(approx);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 46.0f, lat);  // CQ 14 centre
    // a comment running up to the field: "H 36" -> 36, a CC zone only
    TEST_ASSERT_TRUE(parse("DX de EB4DOX:     7114.0  EA5JAR       ACRAB SORTEO DE UNA EMISORA 14 1747Z 14",
                           Cluster::CC, lat, lon, approx));
    TEST_ASSERT_FALSE(parse("DX de EB4DOX:     7114.0  EA5JAR       ACRAB SORTEO DE UNA EMISORA 41 1747Z 14",
                            Cluster::CC, lat, lon, approx));  // not a CQ zone
    // AR-Cluster with set/dx/extension grid
    TEST_ASSERT_TRUE(parse("DX de W7EY:      14074.0  W1AW/7       FT8 ARRL 250 MT           FN31 1742Z",
                           Cluster::AR, lat, lon, approx));
    TEST_ASSERT_FALSE(parse("DX de KI4MRC:    14090.0  AF4XL        Heard in EL96VO 73s KI4MRC via 1741Z",
                            Cluster::AR, lat, lon, approx));  // a comment word, not a grid
    // a word ending one column early is comment text, not the field
    TEST_ASSERT_FALSE(parse("DX de EA5JN:      7033.0  EA8RM/P      EAFF-0754 ES-1707 DME-38901    1904Z IM97",
                            Cluster::DXSpider, lat, lon, approx));
    // a time in the comment is not the spot time: the last one is, with at most the spotter's field after
    // it (review 2026-12-03: JN45 from the comment was taken as the DX grid)
    TEST_ASSERT_FALSE(parse("DX de EA5JN:      7033.0  EA8RM/P      QRV DAILY FROM  JN45 1200Z     1904Z",
                            Cluster::DXSpider, lat, lon, approx));
    TEST_ASSERT_TRUE(parse("DX de EA5JN:      7033.0  EA8RM/P      QRV FROM 1200Z ON        IL18 1904Z IM97",
                           Cluster::DXSpider, lat, lon, approx));
    TEST_ASSERT_FLOAT_WITHIN(0.6f, 28.5f, lat);  // IL18, not a field near the comment's time
    // unknown server, short or odd lines: nothing
    TEST_ASSERT_FALSE(parse("DX de W7EY:      14074.0  W1AW/7       FT8 ARRL 250 MT           FN31 1742Z",
                            Cluster::Unknown, lat, lon, approx));
    TEST_ASSERT_FALSE(parse("DX de X: 1 Y 1742Z", Cluster::DXSpider, lat, lon, approx));
    TEST_ASSERT_FALSE(parse("", Cluster::DXSpider, lat, lon, approx));
}

namespace dxloc_test {
    struct Item {
        int id;
        int dist;
    };
}  // namespace dxloc_test

// The lists sort NEW (newest first) or CLOSE (closest first; owner 2026-12-03, was FAR).
inline void test_closest_first_keeps_unknown_last() {
    using dxloc_test::Item;
    Item a{1, 500}, b{2, -1}, c{3, 9000}, d{4, 500}, e{5, -1}, f{6, 20};
    Item* items[] = {&a, &b, &c, &d, &e, &f};
    ui::order_closest_first(items, 6, [](const Item* i) { return i->dist; });
    const int want[] = {6, 1, 4, 3, 2, 5};  // equal distances and unknowns keep their order
    for (int i = 0; i < 6; i++) TEST_ASSERT_EQUAL(want[i], items[i]->id);
    ui::order_closest_first(items, 0, [](const Item* i) { return i->dist; });  // empty: no-op
    TEST_ASSERT_EQUAL_STRING("NEW", ui::sort_label(ui::SortOrder::Newest));
    TEST_ASSERT_EQUAL_STRING("CLOSE", ui::sort_label(ui::SortOrder::Closest));
}

inline void test_dx_row_text_shows_distance_in_far_mode() {
    services::DxSpot s = {};
    strcpy(s.dx_call, "VK9DX");
    s.freq = 3505.0f;
    strcpy(s.mode, "CW");
    strcpy(s.spotter, "NL7M");
    strcpy(s.comment, "up 1");
    s.dist_km = 14900;
    s.dist_approx = true;
    char out[80];
    services::dx_row_text(s, true, 0, out, sizeof(out));  // 0 = km
    TEST_ASSERT_EQUAL_STRING("VK9DX      3505.000 CW        ~14900km up 1", out);
    s.dist_approx = false;
    services::dx_row_text(s, true, 1, out, sizeof(out));  // 1 = miles
    TEST_ASSERT_EQUAL_STRING("VK9DX      3505.000 CW        9258mi   up 1", out);
    s.dist_km = -1;
    services::dx_row_text(s, true, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("VK9DX      3505.000 CW        --       up 1", out);
    services::dx_row_text(s, false, 0, out, sizeof(out));  // NEW: the spotter as before
    TEST_ASSERT_EQUAL_STRING("VK9DX      3505.000 CW        NL7M     up 1", out);
}

inline void test_dx_status_line_for_the_distance_sort() {
    using namespace services;
    TEST_ASSERT_EQUAL_STRING("Closest first, ~ = zone estimate", dx_status_line(DX_STATUS_CONNECTED, 5, 3, true, false));
    TEST_ASSERT_EQUAL_STRING("No locations from this server", dx_status_line(DX_STATUS_CONNECTED, 12, 12, true, true));
    TEST_ASSERT_EQUAL_STRING("Tap a row to read the full spot.", dx_status_line(DX_STATUS_CONNECTED, 5, 3, false, true));
    TEST_ASSERT_EQUAL_STRING("No spots match the filters.", dx_status_line(DX_STATUS_CONNECTED, 5, 0, true, false));
    TEST_ASSERT_TRUE(strlen(dx_status_line(DX_STATUS_CONNECTED, 5, 3, true, false)) <= 40);  // footer ends at x 250
}
