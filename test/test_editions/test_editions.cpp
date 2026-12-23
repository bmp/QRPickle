// An edition without some options (src/core/edition_gen.h, docs/features.toml), compiled here as Mini with DX,
// xOTA and PSK also left out by build flags (as a feature-cost build does): cycling and the pages skip what isn't
// built, yet the screens' ids and setting bits stay (a profile or a switch to another edition keeps the tick and
// the order). The native env builds the default edition everywhere else.
#define QRP_EDITION_MINI
#define QRP_FEAT_DX 0
#define QRP_FEAT_XOTA 0
#define QRP_FEAT_PSK 0
#include <initializer_list>
#include <string.h>
#include <unity.h>
#include "../../src/core/cycle_list.h"
#include "../../src/core/metadata.h"
#include "../../src/ui/page_built.h"

void setUp() {}
void tearDown() {}

static void test_built_as_mini_with_the_flags() {
    TEST_ASSERT_EQUAL_STRING("mini", meta::FW_EDITION_ID);
    for (const auto& o : core::edition::OPTIONS) {
        const bool off = !strcmp(o.id, "dx") || !strcmp(o.id, "xota") || !strcmp(o.id, "psk") ||
                         !strcmp(o.id, "satellites") || !strncmp(o.id, "web_", 4) || !strcmp(o.id, "sd") ||
                         !strcmp(o.id, "gps") || !strcmp(o.id, "rtc") || !strcmp(o.id, "battery") ||
                         !strcmp(o.id, "accel") || !strcmp(o.id, "sd_cache");
        const bool shot = !strcmp(o.id, "web_shot");  // the one web_* option Mini has
        TEST_ASSERT_EQUAL_MESSAGE(!off || shot, o.built, o.id);
    }
}

static void test_cycling_skips_what_is_not_built() {
    using cycle_list::Target;
    TEST_ASSERT_FALSE(cycle_list::built(Target::Dx));
    TEST_ASSERT_FALSE(cycle_list::built(Target::Pota));
    TEST_ASSERT_FALSE(cycle_list::built(Target::Sota));
    TEST_ASSERT_FALSE(cycle_list::built(Target::Psk));
    TEST_ASSERT_FALSE(cycle_list::built(Target::Satellites));
    TEST_ASSERT_FALSE(cycle_list::built(Target::Gps));
    TEST_ASSERT_TRUE(cycle_list::built(Target::Dashboard));
    TEST_ASSERT_TRUE(cycle_list::built(Target::Band));
    TEST_ASSERT_TRUE(cycle_list::built(Target::Weather));
    TEST_ASSERT_TRUE(cycle_list::built(Target::HamAlert));
    TEST_ASSERT_TRUE(cycle_list::built(Target::Aprs));
    TEST_ASSERT_TRUE(cycle_list::built(Target::AprsRadar));
    uint32_t off = 0;
    for (Target t : {Target::Dx, Target::Pota, Target::Sota, Target::Psk, Target::Satellites, Target::Gps})
        off |= cycle_list::bit_of(t);
    TEST_ASSERT_EQUAL_HEX32(cycle_list::ALL_BITS & ~off, cycle_list::built_bits());
}

static void test_the_table_keeps_every_entry() {
    TEST_ASSERT_EQUAL(17, (int)cycle_list::COUNT);  // ids and bits are stored: none disappear in an edition
    TEST_ASSERT_NOT_NULL(cycle_list::find(15));
    TEST_ASSERT_EQUAL_HEX32(0x1FFFF, cycle_list::ALL_BITS);
}

static void test_pages_follow_their_option() {
    using namespace ui;
    TEST_ASSERT_FALSE(page_built(PAGE_SPOTS));
    TEST_ASSERT_FALSE(page_built(PAGE_XOTA));
    TEST_ASSERT_FALSE(page_built(PAGE_PSK));
    TEST_ASSERT_FALSE(page_built(PAGE_SATELLITES));
    // What every build has, and what Mini keeps.
    for (LocalPage p : {PAGE_DASHBOARD, PAGE_NETWORK, PAGE_SETTINGS, PAGE_SYSTEM, PAGE_TOUCH_CAL, PAGE_WEATHER,
                        PAGE_BAND_COND, PAGE_HAMALERT, PAGE_APRS, PAGE_APRS_RADAR, PAGE_APRS_MSG, PAGE_CLOUD_OTA,
                        PAGE_MAP})
        TEST_ASSERT_TRUE_MESSAGE(page_built(p), "page");
    // A page that isn't built opens the Dashboard instead (a cycling entry, a menu tap from an old profile).
    TEST_ASSERT_EQUAL(PAGE_DASHBOARD, page_or_dashboard(PAGE_PSK));
    TEST_ASSERT_EQUAL(PAGE_MAP, page_or_dashboard(PAGE_MAP));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_built_as_mini_with_the_flags);
    RUN_TEST(test_cycling_skips_what_is_not_built);
    RUN_TEST(test_the_table_keeps_every_entry);
    RUN_TEST(test_pages_follow_their_option);
    return UNITY_END();
}
