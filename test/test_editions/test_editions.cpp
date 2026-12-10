// An edition without an option (src/core/edition_gen.h, docs/features.toml), compiled here as Lite: cycling skips
// the screens it leaves out, yet their ids and setting bits stay (a profile or a switch back to Standard keeps the
// tick and the order). The native env builds Standard everywhere else.
#define QRP_EDITION_LITE
#include <unity.h>
#include "../../src/core/cycle_list.h"
#include "../../src/core/metadata.h"

void setUp() {}
void tearDown() {}

static void test_lite_is_built_as_lite() {
    TEST_ASSERT_EQUAL_STRING("lite", meta::FW_EDITION_ID);
    TEST_ASSERT_EQUAL_STRING("Lite", meta::FW_EDITION);
    for (const auto& o : core::edition::OPTIONS) TEST_ASSERT_FALSE_MESSAGE(o.built, o.id);
}

static void test_cycling_skips_psk_only() {
    TEST_ASSERT_FALSE(cycle_list::built(cycle_list::Target::Psk));
    const uint16_t psk = cycle_list::bit_of(cycle_list::Target::Psk);
    TEST_ASSERT_EQUAL_HEX16(1u << 15, psk);
    TEST_ASSERT_EQUAL_HEX16(cycle_list::ALL_BITS & ~psk, cycle_list::built_bits());
}

static void test_the_table_keeps_every_entry() {
    TEST_ASSERT_EQUAL(16, (int)cycle_list::COUNT);  // ids and bits are stored: none disappear in an edition
    TEST_ASSERT_NOT_NULL(cycle_list::find(15));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, cycle_list::ALL_BITS);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_lite_is_built_as_lite);
    RUN_TEST(test_cycling_skips_psk_only);
    RUN_TEST(test_the_table_keeps_every_entry);
    return UNITY_END();
}
