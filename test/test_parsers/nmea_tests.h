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
    using hw::nmea::fix_quality_ok;
    // The strict fix: a usable position with HDOP at most FIX_MAX_HDOP10; signal strengths don't count (v0.4.2).
    TEST_ASSERT_TRUE(fix_quality_ok(true, true, 1000, true, 1000, 1, 4, hw::nmea::FIX_MAX_HDOP10));
    TEST_ASSERT_TRUE(fix_quality_ok(true, true, 1000, true, 1000, 2, 6, 15));
    TEST_ASSERT_FALSE(fix_quality_ok(true, true, 1000, true, 1000, 1, 6, hw::nmea::FIX_MAX_HDOP10 + 1));
    TEST_ASSERT_FALSE(fix_quality_ok(true, true, 1000, true, 1000, 1, 6, -1));  // HDOP not given
    TEST_ASSERT_FALSE(fix_quality_ok(false, true, 1000, true, 1000, 1, 6, 15));
    TEST_ASSERT_FALSE(fix_quality_ok(true, true, 1000, true, 1000, 1, 3, 15));
}

static void test_nmea_position_quality_gate() {
    using hw::nmea::position_quality_ok;
    // The receiver's own fix: RMC valid, GGA quality 1 or 2, both fresh, POSITION_MIN_SATELLITES in use; any HDOP.
    TEST_ASSERT_TRUE(position_quality_ok(true, true, 1000, true, 1000, 1, 4));
    TEST_ASSERT_TRUE(position_quality_ok(true, true, 5000, true, 5000, 2, 4));
    TEST_ASSERT_FALSE(position_quality_ok(false, true, 1000, true, 1000, 1, 4));
    TEST_ASSERT_FALSE(position_quality_ok(true, false, 1000, true, 1000, 1, 4));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 5001, true, 1000, 1, 4));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, false, 0, 1, 4));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 5001, 1, 4));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 1000, 0, 4));
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 1000, 6, 4));  // 6: dead reckoning, not a fix
    TEST_ASSERT_FALSE(position_quality_ok(true, true, 1000, true, 1000, 1, 3));
}

// One second recorded from the owner's NEO-M8N indoors (2026-12-24, release/logs/nmea-raw-1.txt): a GPS group
// ($GPGSV, 14 satellites) then a GLONASS group ($GLGSV, 8), NMEA 4.10 with a signal ID after the satellites.
static const char* const M8N_SECOND[] = {
    "$GNRMC,052646.00,A,1255.27648,N,07735.93163,E,0.965,,241226,,,A,V*18",
    "$GNVTG,,T,,M,0.965,N,1.788,K,A*31",
    "$GNGGA,052646.00,1255.27648,N,07735.93163,E,1,05,1.59,905.3,M,-86.5,M,,*64",
    "$GNGSA,A,3,03,08,02,27,17,,,,,,,,2.79,1.59,2.29,1*03",
    "$GNGSA,A,3,,,,,,,,,,,,,2.79,1.59,2.29,2*0A",
    "$GPGSV,4,1,14,01,13,149,,02,17,124,11,03,14,178,13,04,63,136,,0*66",
    "$GPGSV,4,2,14,07,33,342,,08,52,060,34,09,79,325,,14,30,261,,0*6A",
    "$GPGSV,4,3,14,16,00,043,,17,08,205,20,21,02,305,,22,13,243,,0*6C",
    "$GPGSV,4,4,14,27,18,043,26,30,15,315,13,0*6D",
    "$GLGSV,2,1,08,66,44,171,,67,68,301,,68,18,331,,77,24,008,,0*70",
    "$GLGSV,2,2,08,78,31,308,,79,07,261,,87,16,086,,88,20,144,,0*7E",
    "$GNGLL,1255.27648,N,07735.93163,E,052646.00,A,A*70",
};

static uint8_t strong(const hw::nmea::Tracker& t) {  // satellites at 20 dB-Hz or more
    uint8_t n = 0;
    for (uint8_t i = 0; i < t.satellite_records; i++)
        if (t.satellite[i].has_snr && t.satellite[i].snr >= 20) n++;
    return n;
}

static void gsv_sentence(const char* body, char* out, size_t cap) {
    uint8_t sum = 0;
    for (const char* p = body; *p; ++p) sum ^= (uint8_t)*p;
    snprintf(out, cap, "$%s*%02X", body, sum);
}

static void test_nmea_real_m8n_second() {
    hw::nmea::Tracker t;
    for (const char* line : M8N_SECOND) feed_line(t, line, 1000);
    TEST_ASSERT_EQUAL_UINT32(12, t.good);
    TEST_ASSERT_EQUAL_UINT32(0, t.bad);
    // Both systems kept (the v0.4.1 bug kept only the last group: 8 GLONASS satellites).
    TEST_ASSERT_EQUAL_UINT8(22, t.satellites_in_view);
    TEST_ASSERT_EQUAL_UINT8(22, t.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(1, t.satellite[0].id);
    TEST_ASSERT_EQUAL_UINT8(30, t.satellite[13].id);  // GPS's last line: 2 satellites, then the signal ID
    TEST_ASSERT_EQUAL_UINT8(66, t.satellite[14].id);
    TEST_ASSERT_EQUAL_UINT8(88, t.satellite[21].id);
    for (uint8_t i = 0; i < t.satellite_records; i++) TEST_ASSERT_NOT_EQUAL(0, t.satellite[i].id);
    TEST_ASSERT_EQUAL_UINT8(3, strong(t));  // 08 (34), 27 (26), 17 (20): all GPS
    TEST_ASSERT_TRUE(t.fix);
    TEST_ASSERT_EQUAL_UINT8(5, t.sats);
    TEST_ASSERT_EQUAL_INT32(15, t.hdop10);  // tenths, extra digits cut
    TEST_ASSERT_EQUAL_INT32(9053, t.alt_dm);
    TEST_ASSERT_EQUAL_INT32(12921275, t.lat_e6);
    TEST_ASSERT_EQUAL_INT32(77598861, t.lon_e6);
    // The receiver's fix (5 satellites, HDOP 1.59) is a fix: v0.4.1's signal-strength rule hid it.
    TEST_ASSERT_TRUE(hw::nmea::position_quality_ok(t.fix, t.have_pos, 0, true, 0, t.quality, t.sats));
    TEST_ASSERT_TRUE(hw::nmea::fix_quality_ok(t.fix, t.have_pos, 0, true, 0, t.quality, t.sats, t.hdop10));
    // The same second again replaces each system's list instead of adding to it.
    for (const char* line : M8N_SECOND) feed_line(t, line, 2000);
    TEST_ASSERT_EQUAL_UINT8(22, t.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(22, t.satellites_in_view);
}

// The regression: four strong GPS satellites followed by a GLONASS group with none stay in the list.
static void test_nmea_gsv_strong_gps_then_weak_glonass() {
    char line[96];
    hw::nmea::Tracker t;
    gsv_sentence("GPGSV,1,1,04,01,40,083,41,02,17,273,35,03,22,123,30,04,10,010,25", line, sizeof(line));
    feed_line(t, line, 1000);
    gsv_sentence("GLGSV,1,1,02,66,44,171,,67,68,301,", line, sizeof(line));
    feed_line(t, line, 1000);
    TEST_ASSERT_EQUAL_UINT8(6, t.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(6, t.satellites_in_view);
    TEST_ASSERT_EQUAL_UINT8(4, strong(t));  // the GPS group's strong satellites survive the GLONASS group
}

static void test_nmea_gsv_signal_id_not_a_satellite() {
    char line[96];
    hw::nmea::Tracker t;
    // A last line with one satellite and signal ID 1 (GPS L1 C/A): the "1" must not become satellite 1.
    gsv_sentence("GPGSV,2,1,05,03,40,083,41,04,17,273,35,05,22,123,30,06,10,010,20,1", line, sizeof(line));
    feed_line(t, line, 1000);
    gsv_sentence("GPGSV,2,2,05,07,05,350,10,1", line, sizeof(line));
    feed_line(t, line, 1000);
    TEST_ASSERT_EQUAL_UINT8(5, t.satellite_records);
    for (uint8_t i = 0; i < t.satellite_records; i++) TEST_ASSERT_NOT_EQUAL(1, t.satellite[i].id);
}

static void test_nmea_gsv_systems_and_limits() {
    char line[160];
    hw::nmea::Tracker t;
    // A lost line: the rest of that group is ignored, the other system still counts.
    gsv_sentence("GPGSV,3,1,09,01,40,083,41,02,17,273,35,03,22,123,30,04,10,010,25", line, sizeof(line));
    feed_line(t, line, 1000);
    gsv_sentence("GPGSV,3,3,09,09,05,350,10", line, sizeof(line));  // line 2 lost
    feed_line(t, line, 1000);
    TEST_ASSERT_EQUAL_UINT8(4, t.satellite_records);
    gsv_sentence("GLGSV,1,1,01,70,44,171,30", line, sizeof(line));
    feed_line(t, line, 1000);
    TEST_ASSERT_EQUAL_UINT8(5, t.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(10, t.satellites_in_view);  // 9 GPS (as announced) + 1 GLONASS
    // A line from another system in the middle of a group isn't taken as its next line.
    gsv_sentence("GAGSV,2,1,05,01,40,083,41,02,17,273,35,03,22,123,30,04,10,010,25", line, sizeof(line));
    feed_line(t, line, 1000);
    gsv_sentence("GBGSV,2,2,05,05,05,350,10", line, sizeof(line));
    feed_line(t, line, 1000);
    TEST_ASSERT_EQUAL_UINT8(9, t.satellite_records);  // GA's 4 added, GB's stray line ignored
    // A system that stops sending is dropped once its data is older than GSV_FRESH_MS.
    gsv_sentence("GPGSV,1,1,01,01,40,083,41", line, sizeof(line));
    feed_line(t, line, 1000 + hw::nmea::GSV_FRESH_MS + 1);
    TEST_ASSERT_EQUAL_UINT8(1, t.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(1, t.satellites_in_view);
    // Many systems: the list stops at MAX_SATELLITES_IN_VIEW, the count in view doesn't.
    hw::nmea::Tracker big;
    const char* talkers[] = {"GP", "GL", "GA", "GB", "GQ", "GI"};
    for (const char* tk : talkers) {
        char body[128];
        for (int m = 1; m <= 2; m++) {
            snprintf(body, sizeof(body), "%sGSV,2,%d,08,%02d,40,083,41,%02d,17,273,35,%02d,22,123,30,%02d,10,010,25",
                     tk, m, m * 10 + 1, m * 10 + 2, m * 10 + 3, m * 10 + 4);
            gsv_sentence(body, line, sizeof(line));
            feed_line(big, line, 1000);
        }
    }
    TEST_ASSERT_EQUAL_UINT8(hw::nmea::MAX_SATELLITES_IN_VIEW, big.satellite_records);
    TEST_ASSERT_EQUAL_UINT8(48, big.satellites_in_view);
    // A seventh system has no slot: ignored, nothing else lost.
    gsv_sentence("GXGSV,1,1,01,01,40,083,41", line, sizeof(line));
    feed_line(big, line, 1000);
    TEST_ASSERT_EQUAL_UINT8(48, big.satellites_in_view);
}
