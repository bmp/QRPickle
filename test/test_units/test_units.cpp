// Display units and local time (core/units.h, issue #25): conversions, text, 12-hour clock.
#include <unity.h>
#include <math.h>
#include <string.h>
#include "../../src/core/units.h"
#include "../../src/core/geo.h"
#include "../../src/core/zones.h"
#include "../../src/core/top_n.h"
#include "../../src/core/utc_time.h"
#include "../../src/core/time_source.h"
#include "../../src/hw/ds3231_clock.h"

using namespace units;

void setUp() {}
void tearDown() {}

#define DEG "\xC2\xB0"

static char buf[32];

void test_temperature() {
    fmt_temp(buf, sizeof(buf), 0, 21.5f, 1);
    TEST_ASSERT_EQUAL_STRING("21.5" DEG "C", buf);
    fmt_temp(buf, sizeof(buf), 1, 0.0f, 1);
    TEST_ASSERT_EQUAL_STRING("32.0" DEG "F", buf);
    fmt_temp(buf, sizeof(buf), 1, -40.0f, 1);
    TEST_ASSERT_EQUAL_STRING("-40.0" DEG "F", buf);
    fmt_temp(buf, sizeof(buf), 1, 100.0f, 0);
    TEST_ASSERT_EQUAL_STRING("212" DEG "F", buf);
    fmt_temp(buf, sizeof(buf), 0, -0.4f, 1);
    TEST_ASSERT_EQUAL_STRING("-0.4" DEG "C", buf);
    fmt_temp(buf, sizeof(buf), 0, -0.04f, 1);
    TEST_ASSERT_EQUAL_STRING("0.0" DEG "C", buf);  // no "-0.0"
    fmt_temp(buf, sizeof(buf), 0, -0.4f, 0);
    TEST_ASSERT_EQUAL_STRING("0" DEG "C", buf);
    fmt_temp(buf, sizeof(buf), 1, NAN, 1);
    TEST_ASSERT_EQUAL_STRING("--" DEG "F", buf);
}

void test_pressure() {
    fmt_pres(buf, sizeof(buf), 0, 1013.25f);
    TEST_ASSERT_EQUAL_STRING("1013 hPa", buf);
    fmt_pres(buf, sizeof(buf), 1, 1013.25f);
    TEST_ASSERT_EQUAL_STRING("29.92 inHg", buf);
    fmt_pres(buf, sizeof(buf), 1, NAN);
    TEST_ASSERT_EQUAL_STRING("-- inHg", buf);
}

void test_wind() {
    fmt_wind(buf, sizeof(buf), 0, 10.0f, 1);
    TEST_ASSERT_EQUAL_STRING("10.0 m/s", buf);
    fmt_wind(buf, sizeof(buf), 1, 10.0f, 1);
    TEST_ASSERT_EQUAL_STRING("36 km/h", buf);  // km/h never has decimals
    fmt_wind(buf, sizeof(buf), 2, 10.0f, 1);
    TEST_ASSERT_EQUAL_STRING("22.4 mph", buf);
    fmt_wind(buf, sizeof(buf), 3, 10.0f, 1);
    TEST_ASSERT_EQUAL_STRING("19.4 kn", buf);
    fmt_wind(buf, sizeof(buf), 0, 4.2f, 0);
    TEST_ASSERT_EQUAL_STRING("4 m/s", buf);
    fmt_wind(buf, sizeof(buf), 3, NAN, 1);
    TEST_ASSERT_EQUAL_STRING("-- kn", buf);
}

void test_distance() {
    fmt_dist(buf, sizeof(buf), 0, 1.0f);
    TEST_ASSERT_EQUAL_STRING("1.0 km", buf);
    fmt_dist(buf, sizeof(buf), 1, 1.0f);
    TEST_ASSERT_EQUAL_STRING("0.6 mi", buf);
    fmt_dist(buf, sizeof(buf), 1, 12.34f);
    TEST_ASSERT_EQUAL_STRING("7.7 mi", buf);
    fmt_dist(buf, sizeof(buf), 1, NAN);
    TEST_ASSERT_EQUAL_STRING("-- mi", buf);
}

void test_dist_in() {
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 100.0f, dist_in(0, 100.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 62.14f, dist_in(1, 100.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, dist_in(9, 5.0f));  // unknown -> km
}

void test_unit_labels_and_unknown_units() {
    TEST_ASSERT_EQUAL_STRING(DEG "F", temp_unit(1));
    TEST_ASSERT_EQUAL_STRING("inHg", pres_unit(1));
    TEST_ASSERT_EQUAL_STRING("km/h", wind_unit(1));
    TEST_ASSERT_EQUAL_STRING("mi", dist_unit(1));
    TEST_ASSERT_EQUAL_STRING(DEG "C", temp_unit(9));  // unknown -> metric
    TEST_ASSERT_EQUAL_STRING("m/s", wind_unit(9));
    fmt_wind(buf, sizeof(buf), 9, 10.0f, 1);
    TEST_ASSERT_EQUAL_STRING("10.0 m/s", buf);
}

void test_clock_24h() {
    fmt_clock(buf, sizeof(buf), false, 9, 5, 0, false);
    TEST_ASSERT_EQUAL_STRING("09:05", buf);
    fmt_clock(buf, sizeof(buf), false, 14, 5, 33, true);
    TEST_ASSERT_EQUAL_STRING("14:05:33", buf);
    fmt_clock(buf, sizeof(buf), false, -1, 0, 0, false);
    TEST_ASSERT_EQUAL_STRING("--:--", buf);
}

void test_clock_12h() {
    fmt_clock(buf, sizeof(buf), true, 0, 5, 0, false);
    TEST_ASSERT_EQUAL_STRING("12:05 AM", buf);
    fmt_clock(buf, sizeof(buf), true, 11, 59, 0, false);
    TEST_ASSERT_EQUAL_STRING("11:59 AM", buf);
    fmt_clock(buf, sizeof(buf), true, 12, 0, 0, false);
    TEST_ASSERT_EQUAL_STRING("12:00 PM", buf);
    fmt_clock(buf, sizeof(buf), true, 23, 59, 0, false);
    TEST_ASSERT_EQUAL_STRING("11:59 PM", buf);
    fmt_clock(buf, sizeof(buf), true, 14, 5, 33, true);
    TEST_ASSERT_EQUAL_STRING("2:05:33 PM", buf);
    fmt_clock(buf, sizeof(buf), true, -1, 0, 0, false);
    TEST_ASSERT_EQUAL_STRING("--:--", buf);
}

void test_small_buffer_is_terminated() {
    char small[4];
    memset(small, 'x', sizeof(small));
    size_t n = fmt_pres(small, sizeof(small), 1, 1013.25f);
    TEST_ASSERT_EQUAL_STRING("29.", small);
    TEST_ASSERT_EQUAL_size_t(3, n);
    TEST_ASSERT_EQUAL_size_t(0, fmt_temp(nullptr, 0, 0, 1.0f, 1));
}

// Sea-level pressure from the sensor's station pressure, the station altitude and the temperature
// (the barometric formula WMO stations use; reference values from the same formula).
void test_sea_level_pressure() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1000.0f, sea_level_hpa(1000.0f, 0.0f, 15.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 1012.49f, sea_level_hpa(912.6f, 900.0f, 20.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 1014.86f, sea_level_hpa(1065.5f, -430.0f, 30.0f));
    TEST_ASSERT_TRUE(isnan(sea_level_hpa(NAN, 900.0f, 20.0f)));
    TEST_ASSERT_TRUE(isnan(sea_level_hpa(912.6f, 900.0f, NAN)));
}

void test_utc_to_local() {
    struct tm t;
    const uint32_t new_year = 1767225600;  // 2026-01-01 00:00 UTC
    TEST_ASSERT_TRUE(utc_to_local(new_year, 330, &t));  // +5:30
    TEST_ASSERT_EQUAL_INT(5, t.tm_hour);
    TEST_ASSERT_EQUAL_INT(30, t.tm_min);
    TEST_ASSERT_EQUAL_INT(1, t.tm_mday);
    TEST_ASSERT_EQUAL_INT(0, t.tm_mon);
    TEST_ASSERT_TRUE(utc_to_local(new_year, -210, &t));  // -3:30: the day before
    TEST_ASSERT_EQUAL_INT(20, t.tm_hour);
    TEST_ASSERT_EQUAL_INT(30, t.tm_min);
    TEST_ASSERT_EQUAL_INT(31, t.tm_mday);
    TEST_ASSERT_EQUAL_INT(11, t.tm_mon);
    TEST_ASSERT_EQUAL_INT(125, t.tm_year);
    TEST_ASSERT_TRUE(utc_to_local(new_year, 840, &t));  // +14:00 (Kiribati)
    TEST_ASSERT_EQUAL_INT(14, t.tm_hour);
    TEST_ASSERT_TRUE(utc_to_local(new_year, 345, &t));  // +5:45 (Nepal, from the automatic time zone)
    TEST_ASSERT_EQUAL_INT(5, t.tm_hour);
    TEST_ASSERT_EQUAL_INT(45, t.tm_min);
    TEST_ASSERT_FALSE(utc_to_local(0, 330, &t));  // no time yet
}

void test_utc_calendar_and_rmc_fields() {
    uint32_t epoch = 0;
    TEST_ASSERT_TRUE(core::utc_time::parse_rmc("123519.00", 9, "141226", 6, epoch));
    TEST_ASSERT_EQUAL_UINT32(1797251719u, epoch);  // 2026-12-14 12:35:19 UTC
    char iso[24];
    TEST_ASSERT_TRUE(core::utc_time::format_iso8601(epoch, iso, sizeof(iso)));
    TEST_ASSERT_EQUAL_STRING("2026-12-14 12:35:19Z", iso);
    TEST_ASSERT_FALSE(core::utc_time::parse_rmc("123519.", 7, "141226", 6, epoch));
    TEST_ASSERT_FALSE(core::utc_time::parse_rmc("246000", 6, "141226", 6, epoch));
    TEST_ASSERT_FALSE(core::utc_time::parse_rmc("123519", 6, "311126", 6, epoch));
    TEST_ASSERT_FALSE(core::utc_time::parse_rmc("123519", 6, "141299", 6, epoch));
    TEST_ASSERT_FALSE(core::utc_time::parse_rmc("235960", 6, "311226", 6, epoch));
    TEST_ASSERT_TRUE(core::utc_time::parse_rmc("000000", 6, "290228", 6, epoch));
    core::utc_time::Fields f;
    TEST_ASSERT_TRUE(core::utc_time::from_epoch(epoch, f));
    TEST_ASSERT_EQUAL_INT(2028, f.year);
    TEST_ASSERT_EQUAL_INT(2, f.month);
    TEST_ASSERT_EQUAL_INT(29, f.day);
}

void test_ds3231_clock_registers() {
    uint8_t regs[7];
    uint32_t epoch = 0;
    TEST_ASSERT_TRUE(hw::ds3231_clock::encode(1797251719u, regs));
    TEST_ASSERT_EQUAL_HEX8(0x19, regs[0]);
    TEST_ASSERT_EQUAL_HEX8(0x35, regs[1]);
    TEST_ASSERT_EQUAL_HEX8(0x12, regs[2]);
    TEST_ASSERT_EQUAL_HEX8(0x14, regs[4]);
    TEST_ASSERT_EQUAL_HEX8(0x12, regs[5]);
    TEST_ASSERT_EQUAL_HEX8(0x26, regs[6]);
    TEST_ASSERT_TRUE(hw::ds3231_clock::decode(regs, 0, epoch));
    TEST_ASSERT_EQUAL_UINT32(1797251719u, epoch);
    TEST_ASSERT_FALSE(hw::ds3231_clock::decode(regs, hw::ds3231_clock::OSCILLATOR_STOPPED, epoch));
    regs[0] = 0x6A;
    TEST_ASSERT_FALSE(hw::ds3231_clock::decode(regs, 0, epoch));
    regs[0] = 0x19;
    regs[2] = 0x72;  // 12-hour mode, 12 PM
    TEST_ASSERT_TRUE(hw::ds3231_clock::decode(regs, 0, epoch));
    core::utc_time::Fields f;
    TEST_ASSERT_TRUE(core::utc_time::from_epoch(epoch, f));
    TEST_ASSERT_EQUAL_INT(12, f.hour);
}

void test_time_source_priority_and_gps_sequence() {
    using core::time_source::GpsSequence;
    using core::time_source::Source;
    TEST_ASSERT_TRUE(core::time_source::promote(Source::None, Source::RTC) == Source::RTC);
    TEST_ASSERT_TRUE(core::time_source::promote(Source::RTC, Source::GPS) == Source::GPS);
    TEST_ASSERT_TRUE(core::time_source::promote(Source::GPS, Source::NTP) == Source::NTP);
    TEST_ASSERT_TRUE(core::time_source::promote(Source::NTP, Source::GPS) == Source::NTP);
    Source active = core::time_source::promote(Source::None, Source::RTC);
    active = core::time_source::promote(active, Source::GPS);
    TEST_ASSERT_TRUE(active == Source::GPS);
    TEST_ASSERT_TRUE(core::time_source::holdover(active, false, false, true, 0));
    active = core::time_source::promote(active, Source::NTP);
    TEST_ASSERT_TRUE(active == Source::NTP);
    TEST_ASSERT_TRUE(core::time_source::promote(active, Source::GPS) == Source::NTP);
    TEST_ASSERT_TRUE(core::time_source::gps_candidate_valid(true, 5000, false, 1797251719u));
    TEST_ASSERT_FALSE(core::time_source::gps_candidate_valid(false, 0, false, 1797251719u));
    TEST_ASSERT_FALSE(core::time_source::gps_candidate_valid(true, 5001, false, 1797251719u));
    TEST_ASSERT_FALSE(core::time_source::gps_candidate_valid(true, 0, true, 1797251719u));
    TEST_ASSERT_FALSE(core::time_source::gps_candidate_valid(true, 0, false, 1577836799u));
    TEST_ASSERT_FALSE(core::time_source::gps_candidate_valid(true, 0, false, 4102444800u));
    TEST_ASSERT_FALSE(core::time_source::holdover(Source::GPS, true, false, true, 0));
    TEST_ASSERT_TRUE(core::time_source::holdover(Source::GPS, false, false, true, 0));
    TEST_ASSERT_TRUE(core::time_source::holdover(Source::GPS, true, true, true, 0));
    TEST_ASSERT_FALSE(core::time_source::holdover(Source::NTP, true, false, true, 1000));
    TEST_ASSERT_TRUE(core::time_source::holdover(Source::NTP, true, false, false, 1000));
    using core::time_source::RTC_TAKEOVER_MS;  // the RTC takes over after a long holdover, with a DS3231 only
    TEST_ASSERT_FALSE(core::time_source::rtc_takes_over(Source::NTP, true, RTC_TAKEOVER_MS - 1, true));
    TEST_ASSERT_TRUE(core::time_source::rtc_takes_over(Source::NTP, true, RTC_TAKEOVER_MS, true));
    TEST_ASSERT_TRUE(core::time_source::rtc_takes_over(Source::GPS, true, RTC_TAKEOVER_MS, true));
    TEST_ASSERT_FALSE(core::time_source::rtc_takes_over(Source::NTP, true, RTC_TAKEOVER_MS, false));
    TEST_ASSERT_FALSE(core::time_source::rtc_takes_over(Source::NTP, false, RTC_TAKEOVER_MS, true));
    TEST_ASSERT_FALSE(core::time_source::rtc_takes_over(Source::RTC, true, RTC_TAKEOVER_MS, true));
    using core::time_source::GPS_OVER_NTP_MS;  // GPS replaces held NTP after a minute, not on a WiFi blip
    TEST_ASSERT_FALSE(core::time_source::gps_replaces_ntp(Source::NTP, 0));
    TEST_ASSERT_FALSE(core::time_source::gps_replaces_ntp(Source::NTP, GPS_OVER_NTP_MS - 1));
    TEST_ASSERT_TRUE(core::time_source::gps_replaces_ntp(Source::NTP, GPS_OVER_NTP_MS));
    TEST_ASSERT_FALSE(core::time_source::gps_replaces_ntp(Source::RTC, GPS_OVER_NTP_MS));
    TEST_ASSERT_FALSE(core::time_source::holdover(Source::NTP, true, false, true,
                                                  core::time_source::NTP_HOLDOVER_MS));
    TEST_ASSERT_TRUE(core::time_source::holdover(Source::NTP, true, false, true,
                                                 core::time_source::NTP_HOLDOVER_MS + 1));
    TEST_ASSERT_TRUE(core::time_source::gps_correction(true, 2100) == core::time_source::GpsCorrection::Slew);
    TEST_ASSERT_TRUE(core::time_source::gps_correction(true, -2101) == core::time_source::GpsCorrection::Step);
    TEST_ASSERT_TRUE(core::time_source::gps_correction(false, 0) == core::time_source::GpsCorrection::Step);
    GpsSequence sequence;
    TEST_ASSERT_FALSE(sequence.observe(100, 1000));
    TEST_ASSERT_FALSE(sequence.observe(100, 1200));  // duplicate RMC second doesn't count or break progression
    TEST_ASSERT_FALSE(sequence.observe(101, 2000));
    TEST_ASSERT_TRUE(sequence.observe(102, 3000));
    TEST_ASSERT_FALSE(sequence.observe(104, 4000));  // a skipped second starts a new candidate
    TEST_ASSERT_FALSE(sequence.observe(105, 5000));
    TEST_ASSERT_FALSE(sequence.observe(106, 11001));  // stale sample gap restarts confirmation
    TEST_ASSERT_FALSE(sequence.observe(107, 12000));
    TEST_ASSERT_TRUE(sequence.observe(108, 13000));
    sequence.reset();
    TEST_ASSERT_FALSE(sequence.observe(109, 14000));
}

// The offset in use (v0.3.5): the weather service's when "automatic" is on and one has arrived, else the
// manual setting in half-hours.
void test_offset_in_use() {
    TEST_ASSERT_EQUAL_INT(330, offset_min(true, true, 19800, -10));  // automatic, known: +5:30
    TEST_ASSERT_EQUAL_INT(-300, offset_min(false, true, 19800, -10));  // manual: -5:00
    TEST_ASSERT_EQUAL_INT(-300, offset_min(true, false, 0, -10));  // automatic, nothing yet: manual
    TEST_ASSERT_EQUAL_INT(345, offset_min(true, true, 20700, 0));  // +5:45
    TEST_ASSERT_EQUAL_INT(-570, offset_min(true, true, -34200, 0));  // -9:30 (Marquesas)
    TEST_ASSERT_EQUAL_INT(0, offset_min(true, true, 100000, 0));  // nonsense from the service: manual
}


// core/geo.h: one compass table and one distance formula for every screen.
void test_compass16_sectors() {
    TEST_ASSERT_EQUAL_STRING("N", geo::compass16(0));
    TEST_ASSERT_EQUAL_STRING("N", geo::compass16(11));
    TEST_ASSERT_EQUAL_STRING("NNE", geo::compass16(12));
    TEST_ASSERT_EQUAL_STRING("E", geo::compass16(100));  // the old (deg + 11) / 22 gave ESE
    TEST_ASSERT_EQUAL_STRING("NNW", geo::compass16(341));  // 341-348 read past the old tables
    TEST_ASSERT_EQUAL_STRING("NNW", geo::compass16(348));
    TEST_ASSERT_EQUAL_STRING("N", geo::compass16(349));
    TEST_ASSERT_EQUAL_STRING("N", geo::compass16(360));
    TEST_ASSERT_EQUAL_STRING("W", geo::compass16(-90));
    for (int d = -720; d <= 720; d++) TEST_ASSERT_NOT_NULL(geo::compass16(d));
}

// Near the opposite side of the Earth float rounding pushed haversine's a above 1: NaN (review 2026-12-03).
void test_distance_near_the_antipode() {
    for (int i = 0; i <= 200; i++) {
        const float d = i * 0.00001f;
        const float km = geo::distance_km(10.0f + d, 20.0f - d, -10.0f, -160.0f);
        TEST_ASSERT_FALSE(isnan(km));
        TEST_ASSERT_FLOAT_WITHIN(5.0f, 20015.0f, km);
    }
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 20015.1f, geo::distance_km(0, 0, 0, 180));
    // points found where a rounds to 1 + 1.2e-7 in float (host search, 2026-12-03)
    const float pts[][4] = {{-71.449997f, 108.040009f, 71.449104f, -71.959381f},
                            {3.989998f, -10.039993f, -3.990050f, 169.960785f},
                            {50.000000f, -159.540009f, -50.000504f, 20.460670f}};
    for (const auto& p : pts) {
        const float km = geo::distance_km(p[0], p[1], p[2], p[3]);
        TEST_ASSERT_FALSE(isnan(km));
        TEST_ASSERT_FLOAT_WITHIN(5.0f, 20015.0f, km);
    }
}

// core/top_n.h: the first max of an order, in an array of max entries.
void test_top_n_keeps_the_first_max() {
    struct {
        int v[3];
        int guard;
    } b = {{0, 0, 0}, 777};
    auto less = [](int a, int c) { return a < c; };
    size_t n = 0;
    const int in1[] = {50, 10, 40, 5, 30, 20};
    for (int x : in1) n = top_n::insert(b.v, n, 3, x, less);
    TEST_ASSERT_EQUAL(3, (int)n);
    const int want[] = {5, 10, 20};
    TEST_ASSERT_EQUAL_INT_ARRAY(want, b.v, 3);
    TEST_ASSERT_EQUAL(777, b.guard);  // nothing past max
    n = 0;
    const int in2[] = {7, 7, 3};
    for (int x : in2) n = top_n::insert(b.v, n, 3, x, less);
    const int ties[] = {3, 7, 7};
    TEST_ASSERT_EQUAL_INT_ARRAY(ties, b.v, 3);
    TEST_ASSERT_EQUAL(0, (int)top_n::insert(b.v, 0, 0, 1, less));  // max 0: nothing kept
}

void test_distance_and_bearing() {
    // Bengaluru to London: 8,035 km, bearing 320.3 (NW); reference values from a double-precision haversine
    TEST_ASSERT_FLOAT_WITHIN(10.0f, 8035.0f, geo::distance_km(12.97f, 77.59f, 51.51f, -0.13f));
    TEST_ASSERT_INT_WITHIN(1, 320, geo::bearing_deg(12.97f, 77.59f, 51.51f, -0.13f));
    TEST_ASSERT_EQUAL_STRING("NW", geo::compass16(geo::bearing_deg(12.97f, 77.59f, 51.51f, -0.13f)));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, geo::distance_km(10.0f, 20.0f, 10.0f, 20.0f));
    TEST_ASSERT_FLOAT_WITHIN(5.0f, 20015.0f, geo::distance_km(0.0f, 0.0f, 0.0f, 180.0f));  // half the equator
    TEST_ASSERT_EQUAL(90, geo::bearing_deg(0.0f, 0.0f, 0.0f, 10.0f));
    TEST_ASSERT_EQUAL(0, geo::bearing_deg(0.0f, 0.0f, 10.0f, 0.0f));
}

// core/zones.h: CQ zone centres for "~" distances.
void test_cq_zone_centres() {
    float lat = 0, lon = 0;
    TEST_ASSERT_FALSE(zones::cq_centre(0, lat, lon));
    TEST_ASSERT_FALSE(zones::cq_centre(41, lat, lon));
    for (int z = 1; z <= 40; z++) {
        TEST_ASSERT_TRUE(zones::cq_centre(z, lat, lon));
        TEST_ASSERT_TRUE(lat >= -90.0f && lat <= 90.0f);
        TEST_ASSERT_TRUE(lon >= -180.0f && lon <= 180.0f);
    }
    // Spot checks: a station well inside each zone lies within 2,500 km of its centre.
    const struct {
        int zone;
        float lat, lon;
    } inside[] = {
        {22, 12.97f, 77.59f},  // Bengaluru
        {14, 51.51f, -0.13f},  // London
        {3, 37.77f, -122.42f},  // San Francisco
        {5, 40.71f, -74.01f},  // New York
        {25, 35.68f, 139.69f},  // Tokyo
        {30, -33.87f, 151.21f},  // Sydney
        {38, -26.20f, 28.05f},  // Johannesburg
        {11, -15.79f, -47.88f},  // Brasilia
    };
    for (const auto& c : inside) {
        TEST_ASSERT_TRUE(zones::cq_centre(c.zone, lat, lon));
        TEST_ASSERT_TRUE_MESSAGE(geo::distance_km(lat, lon, c.lat, c.lon) < 2500.0f, "city far from its zone centre");
    }
}

// The bare conversions (tables with the unit in a header); fmt_* use the same factors.
void test_bare_conversions() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 77.0f, units::temp_in(1 /* F */, 25.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 25.0f, units::temp_in(0 /* C */, 25.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 29.92f, units::pres_in(1 /* inHg */, 1013.25f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1013.25f, units::pres_in(0 /* hPa */, 1013.25f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 36.0f, units::wind_in(1 /* km/h */, 10.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 22.37f, units::wind_in(2 /* mph */, 10.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 19.44f, units::wind_in(3 /* kn */, 10.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, units::wind_in(0 /* m/s */, 10.0f));
}

// "as of" for the screens' data (owner 2026-12-17): 2026-12-17 04:30 UTC is 10:00 at +5:30.
void test_as_of() {
    const uint32_t now = 1797481800;
    const int16_t ist = 330;
    char b[24];
    units::fmt_as_of(b, sizeof(b), now, UINT32_MAX, ist, false);
    TEST_ASSERT_EQUAL_STRING("no data", b);
    units::fmt_as_of(b, sizeof(b), now, 1200, ist, false);
    TEST_ASSERT_EQUAL_STRING("as of 09:40", b);
    units::fmt_as_of(b, sizeof(b), now, 1200, ist, true);
    TEST_ASSERT_EQUAL_STRING("as of 9:40 AM", b);
    units::fmt_as_of(b, sizeof(b), now, 86400, ist, true);
    TEST_ASSERT_EQUAL_STRING("as of Wed 10:00 AM", b);  // the longest form: 18 characters
    units::fmt_as_of(b, sizeof(b), now, 10 * 86400, ist, false);
    TEST_ASSERT_EQUAL_STRING("as of 7 Dec", b);
    units::fmt_as_of(b, sizeof(b), 0, 1200, ist, false);  // no clock: the age
    TEST_ASSERT_EQUAL_STRING("20 min ago", b);
    units::fmt_as_of(b, sizeof(b), 0, 30, ist, false);
    TEST_ASSERT_EQUAL_STRING("just now", b);
    units::fmt_as_of(b, sizeof(b), 100, 1200, ist, false);  // older than the clock: no time to show
    TEST_ASSERT_EQUAL_STRING("20 min ago", b);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_bare_conversions);
    RUN_TEST(test_cq_zone_centres);
    RUN_TEST(test_compass16_sectors);
    RUN_TEST(test_distance_and_bearing);
    RUN_TEST(test_distance_near_the_antipode);
    RUN_TEST(test_top_n_keeps_the_first_max);
    RUN_TEST(test_temperature);
    RUN_TEST(test_pressure);
    RUN_TEST(test_wind);
    RUN_TEST(test_distance);
    RUN_TEST(test_dist_in);
    RUN_TEST(test_unit_labels_and_unknown_units);
    RUN_TEST(test_clock_24h);
    RUN_TEST(test_clock_12h);
    RUN_TEST(test_small_buffer_is_terminated);
    RUN_TEST(test_utc_to_local);
    RUN_TEST(test_utc_calendar_and_rmc_fields);
    RUN_TEST(test_ds3231_clock_registers);
    RUN_TEST(test_time_source_priority_and_gps_sequence);
    RUN_TEST(test_offset_in_use);
    RUN_TEST(test_sea_level_pressure);
    RUN_TEST(test_as_of);
    return UNITY_END();
}
