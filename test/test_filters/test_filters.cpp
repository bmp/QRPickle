// The header filters' choices (src/ui/filter_cycle.h): a filter offers "all", then each value the list holds now, in
// a fixed order, so no choice shows an empty list (owner 2026-12-10: APRS's type filter offered types no station
// had, and missed the commonest, "Station"). The band names come from one table (src/core/ham_bands.h).
#include <unity.h>
#include <string.h>
#include "../../src/ui/filter_cycle.h"
#include "../../src/core/ham_bands.h"

using namespace ui::filter;

void setUp() {}
void tearDown() {}

void test_add_keeps_values_distinct_in_given_order() {
    const char* list[8];
    size_t n = 0;
    n = add(list, n, 8, "Station");
    n = add(list, n, 8, "Runner");
    n = add(list, n, 8, "Station");
    n = add(list, n, 8, "");  // empty values never become a choice
    n = add(list, n, 8, nullptr);
    TEST_ASSERT_EQUAL_UINT(2, n);
    TEST_ASSERT_EQUAL_STRING("Station", list[0]);
    TEST_ASSERT_EQUAL_STRING("Runner", list[1]);
}

void test_add_sorted() {
    const char* list[8];
    size_t n = 0;
    n = add_sorted(list, n, 8, "SSB");
    n = add_sorted(list, n, 8, "CW");
    n = add_sorted(list, n, 8, "FT8");
    n = add_sorted(list, n, 8, "CW");
    TEST_ASSERT_EQUAL_UINT(3, n);
    TEST_ASSERT_EQUAL_STRING("CW", list[0]);
    TEST_ASSERT_EQUAL_STRING("FT8", list[1]);
    TEST_ASSERT_EQUAL_STRING("SSB", list[2]);
}

void test_add_stops_at_max() {
    const char* list[2];
    size_t n = 0;
    n = add(list, n, 2, "a");
    n = add(list, n, 2, "b");
    n = add(list, n, 2, "c");
    TEST_ASSERT_EQUAL_UINT(2, n);
    n = add_sorted(list, n, 2, "0");
    TEST_ASSERT_EQUAL_UINT(2, n);
}

void test_next_walks_all_then_each_then_all() {
    const char* list[] = {"Station", "Runner", "Fixed Base"};
    TEST_ASSERT_EQUAL_STRING("Station", next("", list, 3));
    TEST_ASSERT_EQUAL_STRING("Runner", next("Station", list, 3));
    TEST_ASSERT_EQUAL_STRING("Fixed Base", next("Runner", list, 3));
    TEST_ASSERT_EQUAL_STRING("", next("Fixed Base", list, 3));
}

void test_next_from_a_value_no_longer_present_goes_to_all() {
    const char* list[] = {"Station"};
    TEST_ASSERT_EQUAL_STRING("", next("Gateway", list, 1));
    TEST_ASSERT_EQUAL_STRING("", next("", list, 0));  // nothing heard: stays at all
}

void test_band_names() {
    TEST_ASSERT_EQUAL_STRING("20m", ham_bands::name(14074000));
    TEST_ASSERT_EQUAL_STRING("2m", ham_bands::name(145500000));
    TEST_ASSERT_EQUAL_STRING("17m", ham_bands::name(18100000));
    TEST_ASSERT_EQUAL_STRING("", ham_bands::name(9000000));
    TEST_ASSERT_EQUAL_STRING("40m", ham_bands::name_mhz(7.074f));
    TEST_ASSERT_EQUAL_STRING("10m", ham_bands::name_mhz(28.074f));
    TEST_ASSERT_EQUAL_STRING("", ham_bands::name_mhz(0.0f));
}

void test_band_order_follows_the_table() {
    TEST_ASSERT_TRUE(ham_bands::COUNT >= 14);
    TEST_ASSERT_EQUAL_STRING("160m", ham_bands::BANDS[0].name);
    TEST_ASSERT_EQUAL_STRING("70cm", ham_bands::BANDS[ham_bands::COUNT - 1].name);
}

// A spot list's filters: each button's choices come from the spots the other filters keep (owner 2026-12-10:
// 12m then a mode offered modes of other bands, and the list went empty).
void test_band_name_far_above_the_table_is_empty() {
    TEST_ASSERT_EQUAL_STRING("", ham_bands::name_mhz(3400.0f));  // a kHz value read as MHz
    TEST_ASSERT_EQUAL_STRING("", ham_bands::name_mhz(1.0e9f));
}

// An empty filtered list says why and keeps the choice (owner 2026-12-10, 2B).
void test_no_match_text_names_the_filters() {
    char out[40];
    const char* xota[] = {"20m", "CW", ""};
    ui::filter::no_match_text(out, sizeof(out), xota, 3, "spots");
    TEST_ASSERT_EQUAL_STRING("No 20m CW spots now", out);
    const char* aprs[] = {"Runner"};
    ui::filter::no_match_text(out, sizeof(out), aprs, 1, "stations");
    TEST_ASSERT_EQUAL_STRING("No Runner stations now", out);
    const char* qrp[] = {"", "", "QRP"};
    ui::filter::no_match_text(out, sizeof(out), qrp, 3, "spots");
    TEST_ASSERT_EQUAL_STRING("No QRP spots now", out);
    char tiny[8];
    ui::filter::no_match_text(tiny, sizeof(tiny), xota, 3, "spots");
    TEST_ASSERT_EQUAL_UINT(7, strlen(tiny));  // cut, always terminated
}

void test_spot_filter_qrp_word() {
    ui::filter::Spots f;
    TEST_ASSERT_EQUAL_STRING("", f.qrp_word());
    f.qrp = 1;
    TEST_ASSERT_EQUAL_STRING("QRP", f.qrp_word());
    f.qrp = 2;
    TEST_ASSERT_EQUAL_STRING("non-QRP", f.qrp_word());
    TEST_ASSERT_FALSE(ui::filter::Spots{}.any());
    TEST_ASSERT_TRUE(f.any());
}

void test_spot_filter_keeps_matching_spots() {
    ui::filter::Spots f;
    TEST_ASSERT_TRUE(f.keeps(24.935f, "SSB", false));
    strcpy(f.band, "12m");
    TEST_ASSERT_TRUE(f.keeps(24.935f, "SSB", false));
    TEST_ASSERT_FALSE(f.keeps(14.074f, "FT8", false));
    strcpy(f.mode, "ssb");
    TEST_ASSERT_TRUE(f.keeps(24.935f, "SSB", false));
    TEST_ASSERT_FALSE(f.keeps(24.915f, "FT8", false));
    f.qrp = 1;
    TEST_ASSERT_FALSE(f.keeps(24.935f, "SSB", false));
    TEST_ASSERT_TRUE(f.keeps(24.935f, "SSB", true));
    f.qrp = 2;
    TEST_ASSERT_TRUE(f.keeps(24.935f, "SSB", false));
}

void test_spot_filter_skips_its_own_button() {
    ui::filter::Spots f;
    strcpy(f.band, "12m");
    strcpy(f.mode, "CW");
    // The mode button's choices: spots on 12m, any mode.
    TEST_ASSERT_TRUE(f.keeps(24.935f, "SSB", false, ui::filter::Spots::MODE));
    TEST_ASSERT_FALSE(f.keeps(14.074f, "FT8", false, ui::filter::Spots::MODE));
    // The band button's choices: CW spots, any band.
    TEST_ASSERT_TRUE(f.keeps(7.026f, "CW", false, ui::filter::Spots::BAND));
    TEST_ASSERT_FALSE(f.keeps(24.935f, "SSB", false, ui::filter::Spots::BAND));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_add_keeps_values_distinct_in_given_order);
    RUN_TEST(test_add_sorted);
    RUN_TEST(test_add_stops_at_max);
    RUN_TEST(test_next_walks_all_then_each_then_all);
    RUN_TEST(test_next_from_a_value_no_longer_present_goes_to_all);
    RUN_TEST(test_band_names);
    RUN_TEST(test_band_order_follows_the_table);
    RUN_TEST(test_band_name_far_above_the_table_is_empty);
    RUN_TEST(test_no_match_text_names_the_filters);
    RUN_TEST(test_spot_filter_qrp_word);
    RUN_TEST(test_spot_filter_keeps_matching_spots);
    RUN_TEST(test_spot_filter_skips_its_own_button);
    return UNITY_END();
}
