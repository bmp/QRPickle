#pragma once
// DX list filled on connect (v0.3.5): the replies to "sh/dx 30" from each cluster program, real lines captured
// 2026-12-03 from dxspider.co.uk (DXSpider), dxc.nc7j.com (AR-Cluster 6) and dxc.ve7cc.net (CC Cluster).
#include <unity.h>
#include "../../src/services/dx_show.h"
#include "../../src/core/spot_time.h"
#include "../../src/core/top_n.h"

using services::dxshow::ShowDxRow;

static void test_show_dx_dxspider() {
    ShowDxRow r;
    TEST_ASSERT_TRUE(services::dxshow::parse("  21074.0 NZ7P         3-Dec-2026 1622Z FT8 0 IM97JX<>CN85            <EB5GC>", r));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 21074.0f, r.freq_khz);
    TEST_ASSERT_EQUAL_STRING("NZ7P", r.call);
    TEST_ASSERT_EQUAL_INT(16 * 60 + 22, r.utc_min);
    TEST_ASSERT_EQUAL_UINT32(1796314920u, r.utc);  // 2026-12-03 16:22 UTC
    TEST_ASSERT_EQUAL_STRING("FT8 0 IM97JX<>CN85", r.comment);
    TEST_ASSERT_EQUAL_STRING("EB5GC", r.spotter);
    TEST_ASSERT_TRUE(services::dxshow::parse("  14095.6 EA6ALL       3-Dec-2026 1622Z WSPR sign -23              <UR2680YL>", r));
    TEST_ASSERT_EQUAL_STRING("UR2680YL", r.spotter);
    TEST_ASSERT_EQUAL_STRING("WSPR sign -23", r.comment);
}

static void test_show_dx_ar_cluster() {
    ShowDxRow r;
    TEST_ASSERT_TRUE(services::dxshow::parse(" 18101.0  LY2KM       03-Dec-2026 1601Z                               <N0YO>", r));
    TEST_ASSERT_EQUAL_STRING("LY2KM", r.call);
    TEST_ASSERT_EQUAL_STRING("", r.comment);  // no comment
    TEST_ASSERT_EQUAL_STRING("N0YO", r.spotter);
    TEST_ASSERT_TRUE(services::dxshow::parse("  3573.0  JA1RL       03-Dec-2026 1601Z  /11 JCC110109 JARL 100th SES <NA6JD>", r));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 3573.0f, r.freq_khz);
    TEST_ASSERT_EQUAL_STRING("/11 JCC110109 JARL 100th SES", r.comment);
}

static void test_show_dx_cc_cluster() {
    ShowDxRow r;
    TEST_ASSERT_TRUE(services::dxshow::parse(" 10144.0  3B9FR       03-Dec-2026 1448Z  cq rtty now               <3B9FR>", r));
    TEST_ASSERT_EQUAL_STRING("3B9FR", r.call);
    TEST_ASSERT_EQUAL_INT(14 * 60 + 48, r.utc_min);
    TEST_ASSERT_EQUAL_STRING("cq rtty now", r.comment);
    TEST_ASSERT_TRUE(services::dxshow::parse("  7056.0  VK9XY/P     03-Dec-2026 0005Z  QRT                       <NA6JD-2>", r));
    TEST_ASSERT_EQUAL_STRING("VK9XY/P", r.call);
    TEST_ASSERT_EQUAL_STRING("NA6JD-2", r.spotter);
    TEST_ASSERT_EQUAL_INT(5, r.utc_min);
}

static void test_show_dx_rejects_other_lines() {
    ShowDxRow r;
    const char* other[] = {
        "VU3GLJ de G6NHU-2  3-Dec-2026 1620Z dxspider >",
        "DX de NA6JD:      7056.0  VK9XY        FH - Last hours of QRV -QRT    1621Z",
        " 3-Dec-2026   15   114   5   2 Minor w/R1 -> Minor w/G1              <VE7CC>",  // CC's WWV line
        "Nodes: 17/467 Users [Loc/Clr]: 949/7143 Max: 1000/8319 - Uptime:  6d 3h 0m",
        "  14210.0 F5ASD        3-Dec-2026 2460Z                                <W2JV>",  // no such time
        "  14210.0 F5ASD        3-Dec-2026 1620Z                                W2JV",  // no <spotter>
        "  14210.0 F5ASD        3-Dec-2026 1620Z",
        "",
    };
    for (const char* l : other) TEST_ASSERT_FALSE_MESSAGE(services::dxshow::parse(l, r), l);
    TEST_ASSERT_FALSE(services::dxshow::parse(nullptr, r));
}

static void test_show_dx_long_fields_are_cut() {
    ShowDxRow r;
    TEST_ASSERT_TRUE(services::dxshow::parse(
        "  14074.0 ABCDEFGHIJKLMNOP 3-Dec-2026 1620Z a comment that is far longer than the list shows <SPOTTERCALL-12>",
        r));
    TEST_ASSERT_EQUAL_size_t(sizeof(r.call) - 1, strlen(r.call));
    TEST_ASSERT_EQUAL_size_t(sizeof(r.spotter) - 1, strlen(r.spotter));
    TEST_ASSERT_TRUE(strlen(r.comment) < sizeof(r.comment));
}

// The date counts (review 2026-12-03): a quiet cluster replays yesterday's spots, which are not 29 minutes old.
static void test_show_dx_date_and_recent() {
    ShowDxRow r;
    TEST_ASSERT_TRUE(services::dxshow::parse(" 18101.0  LY2KM       02-Dec-2026 1601Z                               <N0YO>", r));
    TEST_ASSERT_EQUAL_UINT32(1796227260u, r.utc);
    const uint32_t now = 1796314920u + 8 * 60;  // 2026-12-03 16:30
    TEST_ASSERT_FALSE(services::dxshow::recent(r.utc, now));  // yesterday's
    TEST_ASSERT_TRUE(services::dxshow::recent(1796314920u, now));  // 8 minutes old
    TEST_ASSERT_TRUE(services::dxshow::recent(now - 120 * 60, now));  // the limit
    TEST_ASSERT_FALSE(services::dxshow::recent(now - 121 * 60, now));
    TEST_ASSERT_TRUE(services::dxshow::recent(now + 10 * 60, now));  // cluster clock 10 min ahead
    TEST_ASSERT_FALSE(services::dxshow::recent(now + 16 * 60, now));
    TEST_ASSERT_FALSE(services::dxshow::recent(1796314920u, 0));  // no clock: nothing is recent
    TEST_ASSERT_TRUE(services::dxshow::parse("  14074.0 K1ABC        29-Feb-2024 0005Z FT8                           <W1AW>", r));
    TEST_ASSERT_EQUAL_UINT32(1709165100u, r.utc);  // leap day
    TEST_ASSERT_FALSE(services::dxshow::parse("  14074.0 K1ABC        3-Dex-2026 0005Z FT8                           <W1AW>", r));
    TEST_ASSERT_FALSE(services::dxshow::parse("  14074.0 K1ABC        32-Dec-2026 0005Z FT8                          <W1AW>", r));
}

// Replayed rows land in time order whatever order the program sends them in (DXSpider newest first, AR and
// CC oldest first), across midnight too, the same way the list inserts them (top_n + dxshow::newer).
static void test_show_dx_order() {
    const int now = 5;  // 00:05 UTC
    const int oldest_first[] = {1430, 1435, 0, 3};  // 23:50 .. 00:03
    const int newest_first[] = {3, 0, 1435, 1430};
    for (const int* in : {oldest_first, newest_first}) {
        int list[4];
        size_t n = 0;
        for (int i = 0; i < 4; i++)
            n = top_n::insert(list, n, 4, in[i], [now](int a, int b) { return services::dxshow::newer(a, b, now); });
        TEST_ASSERT_EQUAL_INT(3, list[0]);
        TEST_ASSERT_EQUAL_INT(0, list[1]);
        TEST_ASSERT_EQUAL_INT(1435, list[2]);
        TEST_ASSERT_EQUAL_INT(1430, list[3]);
    }
    TEST_ASSERT_FALSE(services::dxshow::newer(3, 0, -1));  // no clock: arrival order
    TEST_ASSERT_TRUE(services::dxshow::newer(3, -1, now));  // a time beats an unknown one (oldest)
    TEST_ASSERT_FALSE(services::dxshow::newer(-1, 3, now));
}

// Ages for the list order and the "recent" filter: minutes since a spot, midnight wraps, up to 15 minutes
// ahead counts as now (clock skew).
static void test_spot_time_age() {
    TEST_ASSERT_EQUAL_INT(16 * 60 + 22, spot_time::parse_hhmm("16:22"));
    TEST_ASSERT_EQUAL_INT(16 * 60 + 22, spot_time::parse_hhmm("1622"));
    TEST_ASSERT_EQUAL_INT(-1, spot_time::parse_hhmm("2400"));
    TEST_ASSERT_EQUAL_INT(-1, spot_time::parse_hhmm("12:6"));
    TEST_ASSERT_EQUAL_INT(-1, spot_time::parse_hhmm(nullptr));
    TEST_ASSERT_EQUAL_INT(0, spot_time::age_min(600, 600));
    TEST_ASSERT_EQUAL_INT(30, spot_time::age_min(570, 600));
    TEST_ASSERT_EQUAL_INT(20, spot_time::age_min(1430, 10));  // 23:50 -> 00:10
    TEST_ASSERT_EQUAL_INT(0, spot_time::age_min(610, 600));  // 10 min ahead: now
    TEST_ASSERT_EQUAL_INT(1424, spot_time::age_min(616, 600));  // 16 min ahead: yesterday's
}
