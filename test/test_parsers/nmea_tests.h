#pragma once
// The v0.4 GPS's NMEA lines (src/hw/gps_nmea.h): checksums, fix, satellites, the shown state, line building.
#include <unity.h>
#include <string.h>
#include "../../src/hw/gps_nmea.h"

namespace {
    const char* const RMC_FIX = "$GNRMC,123519.00,A,1259.123,N,07735.456,E,0.02,,141226,,,A*5D";
    const char* const RMC_NOFIX = "$GNRMC,123519.00,V,,,,,,,141226,,,N*6C";
    const char* const GGA_8 = "$GNGGA,123519.00,1259.123,N,07735.456,E,1,08,0.9,920.0,M,-86.0,M,,*58";
    const char* const GGA_0 = "$GNGGA,123520.00,,,,,0,00,99.99,,,,,,*7F";
    void feed_line(hw::nmea::Tracker& t, const char* s, uint32_t now) { t.line(s, strlen(s), now); }
}  // namespace

static void test_nmea_checksum() {
    using hw::nmea::checksum_ok;
    TEST_ASSERT_TRUE(checksum_ok(RMC_FIX, strlen(RMC_FIX)));
    TEST_ASSERT_TRUE(checksum_ok(GGA_0, strlen(GGA_0)));
    const char* lower = "$GNGSA,A,3,10,12,,,,,,,,,,,1.5,0.9,1.2,1*3d";  // lower-case hex is allowed
    TEST_ASSERT_TRUE(checksum_ok(lower, strlen(lower)));
    char bad[100];
    strcpy(bad, RMC_FIX);
    bad[10] = '9';  // one changed digit
    TEST_ASSERT_FALSE(checksum_ok(bad, strlen(bad)));
    TEST_ASSERT_FALSE(checksum_ok("GNRMC,1*00", 10));  // no '$'
    TEST_ASSERT_FALSE(checksum_ok("$GNRMC,1", 8));  // no checksum
    TEST_ASSERT_FALSE(checksum_ok("$GPTXT,01,01,02,HW UBX-M8030 00080000**54", 40));  // a '*' inside
    TEST_ASSERT_FALSE(checksum_ok(nullptr, 20));
}

static void test_nmea_fix_and_satellites() {
    hw::nmea::Tracker t;
    feed_line(t, GGA_0, 1000);
    feed_line(t, RMC_NOFIX, 1000);
    TEST_ASSERT_FALSE(t.fix);
    TEST_ASSERT_EQUAL_UINT8(0, t.sats);
    feed_line(t, GGA_8, 2000);
    feed_line(t, RMC_FIX, 2000);
    TEST_ASSERT_TRUE(t.fix);
    TEST_ASSERT_EQUAL_UINT8(8, t.sats);
    TEST_ASSERT_EQUAL_UINT32(4, t.good);
    TEST_ASSERT_EQUAL_UINT32(2000, t.last_good_ms);
    feed_line(t, "$GNRMC,garbage*00", 3000);  // a bad line changes nothing but the count
    TEST_ASSERT_TRUE(t.fix);
    TEST_ASSERT_EQUAL_UINT32(1, t.bad);
    TEST_ASSERT_EQUAL_UINT32(2000, t.last_good_ms);
}

static void test_nmea_state() {
    using hw::nmea::State;
    hw::nmea::Tracker t;
    TEST_ASSERT_EQUAL(State::Off, hw::nmea::state(t, false, 9000, 0));
    TEST_ASSERT_EQUAL(State::Listening, hw::nmea::state(t, true, 4000, 0));
    TEST_ASSERT_EQUAL(State::NoData, hw::nmea::state(t, true, 5000, 0));  // 5 s and nothing: not there
    feed_line(t, RMC_NOFIX, 6000);
    TEST_ASSERT_EQUAL(State::Searching, hw::nmea::state(t, true, 6500, 0));
    feed_line(t, RMC_FIX, 7000);
    TEST_ASSERT_EQUAL(State::Fix, hw::nmea::state(t, true, 7500, 0));
    TEST_ASSERT_EQUAL(State::NoData, hw::nmea::state(t, true, 12000, 0));  // its wire came off
    // millis() wraps: a line just before the wrap, read just after it, is still fresh.
    hw::nmea::Tracker w;
    feed_line(w, RMC_FIX, 0xFFFFFF00u);
    TEST_ASSERT_EQUAL(State::Fix, hw::nmea::state(w, true, 0x100u, 0xFFFF0000u));
}

static void test_nmea_line_reader() {
    hw::nmea::LineReader r;
    const char* in = "noise\r\n$GNGGA,1*00\r\n$GN";
    int lines = 0;
    for (const char* p = in; *p; p++)
        if (r.feed(*p)) {
            lines++;
            TEST_ASSERT_EQUAL_STRING("$GNGGA,1*00", r.buf);
        }
    TEST_ASSERT_EQUAL_INT(1, lines);  // the noise before '$' isn't a line; "$GN" isn't finished
    // An over-long line is dropped, and the next one reads normally.
    for (int i = 0; i < 200; i++) r.feed(i == 0 ? '$' : 'A');
    TEST_ASSERT_FALSE(r.feed('\n'));
    for (const char* p = RMC_FIX; *p; p++) r.feed(*p);
    TEST_ASSERT_TRUE(r.feed('\r'));
    TEST_ASSERT_EQUAL_STRING(RMC_FIX, r.buf);
    TEST_ASSERT_TRUE(hw::nmea::checksum_ok(r.buf, r.n));
}
