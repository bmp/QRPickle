#pragma once
// The v0.4 GPS's NMEA lines (src/hw/gps_nmea.h): checksums, fix, satellites, the shown state, line building.
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "../../src/hw/gps_nmea.h"

namespace {
    const char* const RMC_FIX = "$GNRMC,123519.00,A,1259.123,N,07735.456,E,0.02,,141226,,,A*5D";
    const char* const RMC_NOFIX = "$GNRMC,123519.00,V,,,,,,,141226,,,N*6C";
    const char* const GGA_8 = "$GNGGA,123519.00,1259.123,N,07735.456,E,1,08,0.9,920.0,M,-86.0,M,,*58";
    const char* const GGA_0 = "$GNGGA,123520.00,,,,,0,00,99.99,,,,,,*7F";
    void feed_line(hw::nmea::Tracker& t, const char* s, uint64_t now) { t.line(s, strlen(s), now); }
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

static void test_nmea_receiver_version_lines() {
    auto sentence = [](const char* body, char* out, size_t cap) {
        uint8_t sum = 0;
        for (const char* p = body; *p; ++p) sum ^= (uint8_t)*p;
        snprintf(out, cap, "$%s*%02X", body, sum);
    };
    char line[96];
    hw::nmea::Tracker t;
    sentence("GPTXT,01,01,02,HW UBX-M8030 00080000", line, sizeof(line));
    TEST_ASSERT_TRUE(t.line(line, strlen(line), 1000));

    sentence("GNTXT,01,01,02,ANTENNA OK", line, sizeof(line));
    TEST_ASSERT_FALSE(t.line(line, strlen(line), 2000));

    sentence("GPTXT,01,02,02,FWVER=SPG 3.01", line, sizeof(line));
    TEST_ASSERT_TRUE(t.line(line, strlen(line), 3000));

    line[strlen(line) - 1] = line[strlen(line) - 1] == '0' ? '1' : '0';
    TEST_ASSERT_FALSE(t.line(line, strlen(line), 4000));
    TEST_ASSERT_EQUAL_UINT32(1, t.bad);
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
    feed_line(w, RMC_FIX, 0xFFFFFF00ULL);
    TEST_ASSERT_EQUAL(State::Fix, hw::nmea::state(w, true, 0x100000100ULL, 0xFFFF0000ULL));
    hw::nmea::Tracker old;
    old.fix = true;
    old.last_good_ms = 1000;
    TEST_ASSERT_EQUAL(State::NoData, hw::nmea::state(old, true, 0x100001000ULL, 0));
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

static void test_nmea_numbers() {
    int32_t v;
    TEST_ASSERT_TRUE(hw::nmea::fixed("920.4", 5, 1, v));
    TEST_ASSERT_EQUAL_INT32(9204, v);
    TEST_ASSERT_TRUE(hw::nmea::fixed("-86.25", 6, 1, v));  // extra digits cut
    TEST_ASSERT_EQUAL_INT32(-862, v);
    TEST_ASSERT_TRUE(hw::nmea::fixed("12", 2, 2, v));
    TEST_ASSERT_EQUAL_INT32(1200, v);
    TEST_ASSERT_FALSE(hw::nmea::fixed("", 0, 1, v));
    TEST_ASSERT_FALSE(hw::nmea::fixed("1.2.3", 5, 1, v));
    TEST_ASSERT_FALSE(hw::nmea::fixed("12a", 3, 0, v));
    TEST_ASSERT_FALSE(hw::nmea::fixed("-", 1, 0, v));
    TEST_ASSERT_FALSE(hw::nmea::fixed("9999999999999", 13, 0, v));  // too long: no overflow
    TEST_ASSERT_FALSE(hw::nmea::fixed("99999999999", 11, 0, v));  // past 32 bits: refused, not wrapped
    TEST_ASSERT_TRUE(hw::nmea::coord("1255.28220", 10, "N", 1, 2, v));
    TEST_ASSERT_EQUAL_INT32(12921370, v);
    TEST_ASSERT_TRUE(hw::nmea::coord("07735.92320", 11, "W", 1, 3, v));
    TEST_ASSERT_EQUAL_INT32(-77598720, v);
    TEST_ASSERT_FALSE(hw::nmea::coord("1260.00000", 10, "N", 1, 2, v));  // 60 minutes
    TEST_ASSERT_FALSE(hw::nmea::coord("9100.00000", 10, "N", 1, 2, v));  // past the pole
    TEST_ASSERT_FALSE(hw::nmea::coord("1255.28220", 10, "X", 1, 2, v));
    TEST_ASSERT_FALSE(hw::nmea::coord("12", 2, "N", 1, 2, v));
}

static void test_nmea_position() {
    hw::nmea::Tracker t;
    feed_line(t, "$GNRMC,183501.00,V,,,,,,,151226,,,N*6E", 1000);
    feed_line(t, "$GNGGA,183501.00,,,,,0,03,99.99,,,,,,*75", 1000);
    TEST_ASSERT_FALSE(t.have_pos);
    TEST_ASSERT_FALSE(t.have_alt);
    TEST_ASSERT_EQUAL_UINT8(3, t.sats);
    TEST_ASSERT_EQUAL_INT32(999, t.hdop10);  // 99.99 in tenths
    feed_line(t, "$GNRMC,183501.00,A,1255.28220,N,07735.92320,E,0.123,45.6,151226,,,A*7F", 2000);
    feed_line(t, "$GNGGA,183501.00,1255.28220,N,07735.92320,E,1,08,1.21,920.4,M,-86.2,M,,*6D", 2000);
    TEST_ASSERT_TRUE(t.fix);
    TEST_ASSERT_TRUE(t.have_pos);
    TEST_ASSERT_EQUAL_INT32(12921370, t.lat_e6);
    TEST_ASSERT_EQUAL_INT32(77598720, t.lon_e6);
    TEST_ASSERT_EQUAL_UINT32(2000, t.pos_ms);
    TEST_ASSERT_EQUAL_UINT32(2000, t.gga_ms);
    TEST_ASSERT_EQUAL_INT32(1, t.speed_kn10);
    TEST_ASSERT_EQUAL_INT32(456, t.course10);
    TEST_ASSERT_EQUAL_UINT8(1, t.quality);
    TEST_ASSERT_EQUAL_UINT8(8, t.sats);
    TEST_ASSERT_EQUAL_INT32(12, t.hdop10);
    TEST_ASSERT_TRUE(t.have_alt);
    TEST_ASSERT_EQUAL_INT32(9204, t.alt_dm);
    TEST_ASSERT_TRUE(t.utc_valid);
    TEST_ASSERT_TRUE(t.utc_seq == 1);
    TEST_ASSERT_EQUAL_UINT32(1797359701u, t.utc_epoch);
    // South and west are negative.
    feed_line(t, "$GPRMC,000000.00,A,3352.12800,S,15112.54000,W,12.5,270.0,151226,,,A*6A", 3000);
    TEST_ASSERT_EQUAL_INT32(-33868800, t.lat_e6);
    TEST_ASSERT_EQUAL_INT32(-151209000, t.lon_e6);
    TEST_ASSERT_EQUAL_INT32(125, t.speed_kn10);
    // A bad latitude in a valid RMC leaves the last position.
    feed_line(t, "$GNRMC,183501.00,A,9500.00000,N,07735.92320,E,,,151226,,,A*4D", 4000);
    TEST_ASSERT_EQUAL_INT32(-33868800, t.lat_e6);
    TEST_ASSERT_EQUAL_UINT32(3000, t.pos_ms);
    // The fix goes: the last position stays known, the fix flag says it is old.
    feed_line(t, "$GNRMC,183501.00,V,,,,,,,151226,,,N*6E", 5000);
    TEST_ASSERT_FALSE(t.fix);
    TEST_ASSERT_FALSE(t.utc_valid);
    TEST_ASSERT_TRUE(t.have_pos);
}

static void test_nmea_utc_does_not_require_position() {
    const char* body = "GNRMC,123519.00,A,,,,,,,141226,,,A";
    char line[96];
    uint8_t sum = 0;
    for (const char* p = body; *p; ++p) sum ^= (uint8_t)*p;
    snprintf(line, sizeof(line), "$%s*%02X", body, sum);
    hw::nmea::Tracker t;
    feed_line(t, line, 1000);
    TEST_ASSERT_TRUE(t.fix);
    TEST_ASSERT_FALSE(t.have_pos);
    TEST_ASSERT_TRUE(t.utc_valid);
    TEST_ASSERT_EQUAL_UINT32(1797251719u, t.utc_epoch);
}

static void test_nmea_gsv_satellites() {
    auto sentence = [](const char* body, char* out, size_t cap) {
        uint8_t sum = 0;
        for (const char* p = body; *p; ++p) sum ^= (uint8_t)*p;
        snprintf(out, cap, "$%s*%02X", body, sum);
    };
    char line[96];
    hw::nmea::Tracker t;
    sentence("GPGSV,2,1,05,01,40,083,41,02,17,273,35,03,22,123,30,04,10,010,20", line, sizeof(line));
    feed_line(t, line, 1000);
    TEST_ASSERT_TRUE(t.have_gsv);
    TEST_ASSERT_EQUAL_UINT8(5, t.satellites_in_view);
    TEST_ASSERT_EQUAL_UINT8(4, t.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(1, t.satellite[0].id);
    TEST_ASSERT_EQUAL_INT8(40, t.satellite[0].elevation);
    TEST_ASSERT_EQUAL_UINT16(83, t.satellite[0].azimuth);
    TEST_ASSERT_EQUAL_UINT8(41, t.satellite[0].snr);
    TEST_ASSERT_TRUE(t.satellite[0].has_snr);
    sentence("GPGSV,2,2,05,05,05,350,10", line, sizeof(line));
    feed_line(t, line, 2000);
    TEST_ASSERT_EQUAL_UINT8(5, t.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(5, t.satellite[4].id);
    TEST_ASSERT_EQUAL_UINT32(2000, t.gsv_ms);

    sentence("GPGSV,1,1,01,12,45,180,", line, sizeof(line));
    feed_line(t, line, 3000);
    TEST_ASSERT_EQUAL_UINT8(1, t.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(12, t.satellite[0].id);
    TEST_ASSERT_FALSE(t.satellite[0].has_snr);
}

static void test_nmea_fix_quality_gate() {
    using hw::nmea::Satellite;
    Satellite sats[4] = {};
    for (auto& sat : sats) {
        sat.has_snr = true;
        sat.snr = 25;
    }

    TEST_ASSERT_TRUE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 1, 6, 20, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(false, true, 1000, true, 1000, 1, 6, 20, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 5001, true, 1000, 1, 6, 20, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, false, 0, 1, 6, 20, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 5001, 1, 6, 20, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 0, 6, 20, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 1, 3, 20, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 1, 6, 31, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 1, 6, 20, false, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 1, 6, 20, true, 10001, sats, 4));

    sats[3].snr = 15;
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 1, 6, 20, true, 500, sats, 4));
    sats[3].has_snr = false;
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 1, 6, 20, true, 500, sats, 4));
    TEST_ASSERT_FALSE(hw::nmea::fix_quality_ok(true, true, 1000, true, 1000, 1, 6, 20, true, 500, nullptr, 4));
}

static void test_nmea_position_quality_gate() {
    using hw::nmea::position_quality_ok;
    TEST_ASSERT_TRUE(position_quality_ok(true, true, 1000, true, 1000, 1, 4, 50));
    TEST_ASSERT_TRUE(position_quality_ok(true, true, 5000, true, 5000, 2, 4, 50));
    TEST_ASSERT_TRUE(position_quality_ok(true, true, 1000, true, 1000, 2, 6, 31));
    TEST_ASSERT_FALSE(position_quality_ok(false, true, 1000, true, 1000, 1, 4, 20));
    TEST_ASSERT_FALSE(position_quality_ok(true, false, 1000, true, 1000, 1, 4, 20));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 5001, true, 1000, 1, 4, 20));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, false, 0, 1, 4, 20));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 5001, 1, 4, 20));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 1000, 0, 4, 20));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 1000, 3, 4, 20));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 1000, 1, 3, 20));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 1000, 1, 4, 51));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 1000, 1, 4, -1));
}
