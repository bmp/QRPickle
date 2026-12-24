#include <unity.h>
#include "../../src/services/sota_cluster_parse.h"
#include "version_tests.h"
#include "aprs_tests.h"
#include "aprs_watch_tests.h"
#include "wx_nearby_tests.h"
#include "storm_tests.h"
#include "solar_tests.h"
#include "sun_tests.h"
#include "band_tests.h"
#include "hamalert_tests.h"
#include "hamalert_json_tests.h"
#include "json_field_tests.h"
#include "space_tests.h"
#include "logo_tests.h"
#include "dx_tests.h"
#include "dx_location_tests.h"
#include "dx_show_tests.h"
#include "open_meteo_tests.h"
#include "web_files_tests.h"
#include "web_busy_tests.h"
#include "psk_tests.h"
#include "nmea_tests.h"
#include "mem_tests.h"
#include "xota_tests.h"
#include "aprs_row_tests.h"
#include "utf8_tests.h"
#include "feed_key_tests.h"
#include "lock_watch_tests.h"
#include "list_release_tests.h"
#include "xota_fetch_tests.h"
#include "freshness_tests.h"
#include "link_watch_tests.h"
#include "wifi_retry_tests.h"
#include "addr_try_tests.h"
#include "../../src/services/location_source.h"
#include "../../src/services/gps_motion.h"

using services::sota_cluster::ParsedSpot;
using services::sota_cluster::parse_line;
using services::sota_cluster::is_summit_ref;
using services::sota_cluster::mode_for_freq;

namespace hw {
    namespace gps {
        Status status() { return Status{}; }
    }
}

void setUp() {}
void tearDown() {}

// Lines below are verbatim from cluster.sota.org.uk (2026-10-06) unless noted.

// sh/dx at login replays the cluster's recent spots (SOTA's advice, 2026-12-03), hours old: only those of
// the last RECENT_MIN minutes count as on air. Midnight UTC wraps; no time or no clock: kept / not judged.
void test_spot_recent() {
    using services::sota_cluster::spot_recent;
    TEST_ASSERT_TRUE(spot_recent("08:30", 8 * 60 + 40, 120));
    TEST_ASSERT_TRUE(spot_recent("06:40", 8 * 60 + 40, 120));  // exactly 2 h
    TEST_ASSERT_FALSE(spot_recent("06:39", 8 * 60 + 40, 120));
    TEST_ASSERT_TRUE(spot_recent("23:30", 0 * 60 + 20, 120));  // across midnight
    TEST_ASSERT_FALSE(spot_recent("20:25", 8 * 60 + 40, 120));  // yesterday evening
    TEST_ASSERT_TRUE(spot_recent("08:45", 8 * 60 + 40, 120));  // a few minutes ahead (clock skew): now
    TEST_ASSERT_TRUE(spot_recent("20:25", -1, 120));  // clock not set yet: not judged
    TEST_ASSERT_FALSE(spot_recent("", 8 * 60 + 40, 120));
}

// v0.4.2: with no fix since this start, the last fix saved by an earlier start comes before the configured position.
void test_position_saved_gps_fallback() {
    using services::location_source::Kind;
    config::Config c{};
    strcpy(c.grid, "MK82tw");
    c.position_source = config::POSITION_GPS;
    c.gps_fallback = config::GPS_FALLBACK_LAST;
    hw::gps::Status g{};  // no position this start
    services::gps_last::Fix saved;
    saved.valid = true;
    saved.lat_e6 = 13050000;  // MK83 (away from home)
    saved.lon_e6 = 77550000;
    auto p = services::location_source::resolve_with_fix(c, g, false, saved);
    TEST_ASSERT_TRUE(p.kind == Kind::GpsSaved);
    TEST_ASSERT_FALSE(p.fresh);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 13.05f, p.lat);
    // The strict rule (transmitting) never uses it; the configured choice and Ignore GPS still win.
    TEST_ASSERT_TRUE(services::location_source::resolve_with_fix(c, g, true, saved).kind == Kind::FallbackGrid);
    c.gps_fallback = config::GPS_FALLBACK_CONFIGURED;
    TEST_ASSERT_TRUE(services::location_source::resolve_with_fix(c, g, false, saved).kind == Kind::FallbackGrid);
    c.gps_fallback = config::GPS_FALLBACK_LAST;
    c.gps_ignored = true;
    TEST_ASSERT_TRUE(services::location_source::resolve_with_fix(c, g, false, saved).kind == Kind::IgnoredGrid);
    c.gps_ignored = false;
    // A position from this start comes first.
    g.have_position = true;
    g.lat_e6 = 12921370;
    g.lon_e6 = 77598720;
    g.position_age_ms = 60000;
    TEST_ASSERT_TRUE(services::location_source::resolve_with_fix(c, g, false, saved).kind == Kind::GpsLast);
}

// v0.4.2: with Position from = GPS the beacon never sends the configured (home) position.
void test_beacon_position_never_home_in_gps_mode() {
    using services::location_source::beacon_position;
    config::Config c{};
    strcpy(c.grid, "MK82tw");
    c.position_source = config::POSITION_GPS;
    hw::gps::Status g{};
    g.state = hw::nmea::State::Searching;  // a GPS is fitted
    services::gps_last::Fix last;
    float lat = 0, lon = 0;
    TEST_ASSERT_FALSE(beacon_position(c, g, last, lat, lon));  // no fix ever: no beacon
    // A live strict fix.
    g.fix = g.position_usable = g.have_position = true;
    g.lat_e6 = 12921370;
    g.lon_e6 = 77598720;
    g.position_age_ms = 1000;
    TEST_ASSERT_TRUE(beacon_position(c, g, last, lat, lon));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 12.92137f, lat);
    // The fix gone: this start's last fix if it wasn't moving then and is recent enough.
    g.fix = g.position_usable = false;
    last.valid = true;
    last.lat_e6 = 13050000;
    last.lon_e6 = 77550000;
    last.age_ms = services::location_source::BEACON_LAST_FIX_MAX_S * 1000UL;
    TEST_ASSERT_TRUE(beacon_position(c, g, last, lat, lon));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 13.05f, lat);
    last.moving = true;  // the fix dropped while driving: the motion state has reset by now, the record hasn't
    TEST_ASSERT_FALSE(beacon_position(c, g, last, lat, lon));
    last.moving = false;
    last.age_ms++;
    TEST_ASSERT_FALSE(beacon_position(c, g, last, lat, lon));
    // A usable fix with high HDOP (fix false) isn't sent either.
    g.position_usable = true;
    TEST_ASSERT_FALSE(beacon_position(c, g, last, lat, lon));
    // Ignore GPS, grid or latitude/longitude as the source, or no GPS in this edition: the configured position.
    c.gps_ignored = true;
    TEST_ASSERT_TRUE(beacon_position(c, g, last, lat, lon));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 12.9f, lat);  // MK82tw's centre
    c.gps_ignored = false;
    g.state = hw::nmea::State::Off;
    TEST_ASSERT_TRUE(beacon_position(c, g, last, lat, lon));
    g.state = hw::nmea::State::Searching;
    c.position_source = config::POSITION_GRID;
    TEST_ASSERT_TRUE(beacon_position(c, g, last, lat, lon));
    strcpy(c.grid, "");  // an invalid grid: nothing to send
    TEST_ASSERT_FALSE(beacon_position(c, g, last, lat, lon));
}

// Values the user reads in CHANGELOG v0.4.2 and docs/SETUP.md: change them there too.
static_assert(hw::nmea::POSITION_MIN_SATELLITES == 4, "CHANGELOG v0.4.2: at least 4 satellites");
static_assert(hw::nmea::FIX_MAX_HDOP10 == 50, "CHANGELOG v0.4.2: HDOP 5 or better");
static_assert(services::location_source::BEACON_LAST_FIX_MAX_S == 600, "CHANGELOG v0.4.2: up to 10 minutes");
static_assert(services::gps_last::SAVE_MIN_KM == 1.0f, "CHANGELOG v0.4.2, settings.toml: saved after about a kilometre");

void test_position_source_resolution() {
    using services::location_source::Kind;
    config::Config c{};
    strcpy(c.grid, "MK82tw");
    c.lat = 12.95f;
    c.lon = 77.60f;
    hw::gps::Status g{};
    c.position_source = config::POSITION_GPS;
    c.gps_fallback = config::GPS_FALLBACK_CONFIGURED;
    g.position_usable = true;
    g.have_position = true;
    g.lat_e6 = 12921370;
    g.lon_e6 = 77598720;
    g.position_age_ms = 1000;
    auto p = services::location_source::resolve(c, g);
    TEST_ASSERT_TRUE(p.valid);
    TEST_ASSERT_TRUE(p.fresh);
    TEST_ASSERT_TRUE(p.kind == Kind::GpsLive);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 12.92137f, p.lat);
    TEST_ASSERT_EQUAL_STRING("MK82tw", p.grid);

    p = services::location_source::resolve_strict(c, g);
    TEST_ASSERT_TRUE(p.valid);
    TEST_ASSERT_FALSE(p.fresh);
    TEST_ASSERT_TRUE(p.kind == Kind::FallbackGrid);

    g.fix = true;
    p = services::location_source::resolve_strict(c, g);
    TEST_ASSERT_TRUE(p.kind == Kind::GpsLive);

    g.position_usable = false;
    g.fix = false;
    p = services::location_source::resolve(c, g);
    TEST_ASSERT_TRUE(p.valid);
    TEST_ASSERT_FALSE(p.fresh);
    TEST_ASSERT_TRUE(p.kind == Kind::FallbackGrid);
    TEST_ASSERT_EQUAL_STRING("MK82tw", p.grid);

    c.gps_fallback = config::GPS_FALLBACK_LAST;
    g.position_age_ms = 30000;
    p = services::location_source::resolve(c, g);
    TEST_ASSERT_TRUE(p.valid);
    TEST_ASSERT_FALSE(p.fresh);
    TEST_ASSERT_TRUE(p.kind == Kind::GpsLast);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 12.92137f, p.lat);

    p = services::location_source::resolve_strict(c, g);
    TEST_ASSERT_TRUE(p.kind == Kind::FallbackGrid);

    c.gps_ignored = true;
    g.fix = true;
    p = services::location_source::resolve(c, g);
    TEST_ASSERT_TRUE(p.kind == Kind::IgnoredGrid);
    TEST_ASSERT_EQUAL_STRING("MK82tw", p.grid);

    c.gps_ignored = false;
    g.position_age_ms = services::location_source::GPS_FRESH_MS + 1;
    p = services::location_source::resolve(c, g);
    TEST_ASSERT_TRUE(p.kind == Kind::GpsLast);
    TEST_ASSERT_FALSE(p.fresh);

    g.have_position = false;
    p = services::location_source::resolve(c, g);
    TEST_ASSERT_TRUE(p.valid);
    TEST_ASSERT_TRUE(p.kind == Kind::FallbackGrid);

    c.position_source = config::POSITION_LATLON;
    c.latlon_set = true;
    p = services::location_source::resolve(c, g);
    TEST_ASSERT_TRUE(p.valid);
    TEST_ASSERT_TRUE(p.kind == Kind::LatLon);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 12.95f, p.lat);
    TEST_ASSERT_EQUAL_STRING("MK82tw", p.grid);
}

void test_gps_motion_and_trace_limits() {
    using services::gps_motion::State;
    services::gps_motion::Tracker motion;
    TEST_ASSERT_TRUE(motion.update(true, 0, 0, 0, 0) == State::Still);
    TEST_ASSERT_TRUE(motion.update(true, 1, 100, 0, 64) == State::Still);  // isolated 6.4 kn spike, 11 m jitter
    TEST_ASSERT_TRUE(motion.update(true, 2, 200, 0, 0) == State::Still);
    TEST_ASSERT_TRUE(motion.update(true, 3, 300, 0, 64) == State::Still);
    TEST_ASSERT_TRUE(motion.update(true, 4, 400, 0, 0) == State::Still);

    motion.reset();
    TEST_ASSERT_TRUE(motion.update(true, 10, 0, 0, 0) == State::Still);
    TEST_ASSERT_TRUE(motion.update(true, 11, 100, 0, 64) == State::Still);
    TEST_ASSERT_TRUE(motion.update(true, 12, 200, 0, 64) == State::Still);
    TEST_ASSERT_TRUE(motion.update(true, 13, 300, 0, 64) == State::Still);  // displacement is too fast for 6.4 kn

    motion.reset();
    TEST_ASSERT_TRUE(motion.update(true, 10, 0, 0, 0) == State::Still);
    for (uint64_t second = 11; second <= 18; second++)
        TEST_ASSERT_TRUE(motion.update(true, second, (int32_t)(second - 10) * 30, 0, 64) == State::Still);
    TEST_ASSERT_TRUE(motion.update(true, 19, 270, 0, 64) == State::Moving);  // ~30 m over 9 s at 6.4 kn
    TEST_ASSERT_TRUE(motion.update(true, 80, 2100, 0, 64) == State::Moving);  // a confirmed track stays moving past 60 s
    TEST_ASSERT_TRUE(motion.update(true, 81, 2110, 0, 0) == State::Moving);
    TEST_ASSERT_TRUE(motion.update(true, 82, 2120, 0, 0) == State::Moving);
    TEST_ASSERT_TRUE(motion.update(true, 83, 2130, 0, 0) == State::Still);
    TEST_ASSERT_TRUE(motion.update(false, 84, 2200, 0, 64) == State::Unknown);

    // In the box on 2026-12-24 every false trace point came from a fix using 4-5 satellites (no spare to check the
    // answer), with speed and jump agreeing; with 6+ the reported speed stayed near zero. The walk above, same data:
    using services::gps_motion::motion_fix_ok;
    TEST_ASSERT_EQUAL(6, services::gps_motion::MOTION_MIN_SATELLITES);
    TEST_ASSERT_FALSE(motion_fix_ok(false, 9));
    for (uint8_t used : {4, 5, 6}) {
        services::gps_motion::Tracker walk;
        State last = walk.update(motion_fix_ok(true, used), 10, 0, 0, 0);
        for (uint64_t second = 11; second <= 19; second++)
            last = walk.update(motion_fix_ok(true, used), second, second == 19 ? 280 : (int32_t)(second - 10) * 30, 0, 64);
        TEST_ASSERT_TRUE(last == (used >= 6 ? State::Moving : State::Unknown));
    }

    services::gps_motion::Tracker stalled;
    TEST_ASSERT_TRUE(stalled.update(true, 0, 0, 0, 0) == State::Still);
    for (uint64_t second = 1; second <= 8; second++)
        TEST_ASSERT_TRUE(stalled.update(true, second, (int32_t)second * 30, 0, 64) == State::Still);
    TEST_ASSERT_TRUE(stalled.update(true, 9, 270, 0, 64) == State::Moving);
    TEST_ASSERT_TRUE(stalled.update(true, 70, 270, 0, 64) == State::Still);  // high speed without continued displacement

    using services::gps_motion::TRACE_DISTANCE_M;
    using services::gps_motion::trace_due;
    using services::gps_motion::TRACE_INTERVAL_S;
    TEST_ASSERT_EQUAL_FLOAT(35.0f, TRACE_DISTANCE_M);
    TEST_ASSERT_FALSE(trace_due(State::Still, true, 64, false, false, 1, 0, 0));
    TEST_ASSERT_FALSE(trace_due(State::Moving, false, 64, false, false, 1, 0, 0));
    TEST_ASSERT_FALSE(trace_due(State::Moving, true, 14, false, false, 1, 0, 0));
    TEST_ASSERT_TRUE(trace_due(State::Moving, true, 15, false, false, 1, 0, 0));
    TEST_ASSERT_TRUE(trace_due(State::Moving, true, 15, true, false, 1, 0, TRACE_DISTANCE_M));
    TEST_ASSERT_FALSE(trace_due(State::Moving, true, 15, true, false, 1, 0, TRACE_DISTANCE_M - 0.1f));
    TEST_ASSERT_FALSE(trace_due(State::Moving, true, 15, true, true, TRACE_INTERVAL_S - 1, 0, TRACE_DISTANCE_M));
    TEST_ASSERT_TRUE(trace_due(State::Moving, true, 15, true, true, TRACE_INTERVAL_S, 0, TRACE_DISTANCE_M));
    TEST_ASSERT_FALSE(trace_due(State::Moving, true, 15, true, true, 9, 10, 100));  // monotonic-time rollback
}

void test_parses_standard_spot() {
    ParsedSpot s;
    TEST_ASSERT_TRUE(parse_line("DX de K1GC:      14054.0  K1GC         W1/DI-009                      1704Z", s));
    TEST_ASSERT_EQUAL_STRING("K1GC", s.spotter);
    TEST_ASSERT_EQUAL_STRING("K1GC", s.activator);
    TEST_ASSERT_EQUAL_STRING("W1/DI-009", s.summit);
    TEST_ASSERT_EQUAL_STRING("17:04", s.time);
    TEST_ASSERT_EQUAL_STRING("", s.comment);
    TEST_ASSERT_FLOAT_WITHIN(0.0005f, 14.054f, s.freq_mhz);
    TEST_ASSERT_EQUAL_STRING("CW", s.mode);
}

void test_parses_vhf_fm_spot() {
    ParsedSpot s;
    TEST_ASSERT_TRUE(parse_line("DX de K2CPT:    146520.0  K2CPT        W2/GA-026                      1719Z", s));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 146.52f, s.freq_mhz);
    TEST_ASSERT_EQUAL_STRING("W2/GA-026", s.summit);
    TEST_ASSERT_EQUAL_STRING("FM", s.mode);
}

// Synthetic: long spotter calls are glued to the frequency on some clusters.
void test_parses_spotter_glued_to_frequency() {
    ParsedSpot s;
    TEST_ASSERT_TRUE(parse_line("DX de KG7LBY-#:14325.0  KG7LBY  W6/NE-124  1737Z", s));
    TEST_ASSERT_EQUAL_STRING("KG7LBY-#", s.spotter);
    TEST_ASSERT_FLOAT_WITHIN(0.0005f, 14.325f, s.freq_mhz);
    TEST_ASSERT_EQUAL_STRING("SSB", s.mode);
}

// Synthetic: free-text comment between summit and time.
void test_parses_comment_between_summit_and_time() {
    ParsedSpot s;
    TEST_ASSERT_TRUE(parse_line("DX de W7DLZ:  14259.0  W7DLZ  W6/NE-124  tnx all qrp 1735Z", s));
    TEST_ASSERT_EQUAL_STRING("W6/NE-124", s.summit);
    TEST_ASSERT_EQUAL_STRING("tnx all qrp", s.comment);
    TEST_ASSERT_EQUAL_STRING("17:35", s.time);
}

void test_mode_word_in_comment_wins() {
    ParsedSpot s;
    TEST_ASSERT_TRUE(parse_line("DX de N1XX:  14300.0  N1XX  W1/HA-001  FT8 1200Z", s));
    TEST_ASSERT_EQUAL_STRING("FT8", s.mode);
}

void test_rbnhole_spotter_means_cw() {
    ParsedSpot s;
    TEST_ASSERT_TRUE(parse_line("DX de RBNHOLE:    7120.0  KX0R         W0C/SR-046                     1715Z", s));
    TEST_ASSERT_EQUAL_STRING("CW", s.mode);
}

void test_rejects_non_spot_lines() {
    ParsedSpot s;
    TEST_ASSERT_FALSE(parse_line("login: ", s));
    TEST_ASSERT_FALSE(parse_line("VU3GLJ de GM4LLD sota_cluster >", s));
    TEST_ASSERT_FALSE(parse_line("", s));
    TEST_ASSERT_FALSE(parse_line("DX de K1GC:  abc  K1GC  W1/DI-009  1704Z", s));   // bad frequency
    TEST_ASSERT_FALSE(parse_line("DX de K1GC:  14054.0  K1GC  hello  1704Z", s));   // no summit
}

void test_summit_ref_shapes() {
    TEST_ASSERT_TRUE(is_summit_ref("W0C/SR-046"));
    TEST_ASSERT_TRUE(is_summit_ref("3B8/MU-001"));
    TEST_ASSERT_TRUE(is_summit_ref("G/LD-001"));
    TEST_ASSERT_FALSE(is_summit_ref("K1GC"));
    TEST_ASSERT_FALSE(is_summit_ref("W1/DI-09"));
    TEST_ASSERT_FALSE(is_summit_ref("W1DI-009"));
    TEST_ASSERT_FALSE(is_summit_ref("/DI-009"));
}

void test_mode_for_freq_band_plan() {
    TEST_ASSERT_EQUAL_STRING("FT8", mode_for_freq(14.074f));
    TEST_ASSERT_EQUAL_STRING("CW",  mode_for_freq(10.113f));
    TEST_ASSERT_EQUAL_STRING("CW",  mode_for_freq(7.059f));
    TEST_ASSERT_EQUAL_STRING("SSB", mode_for_freq(7.195f));
    TEST_ASSERT_EQUAL_STRING("CW",  mode_for_freq(144.100f));
    TEST_ASSERT_EQUAL_STRING("SSB", mode_for_freq(144.200f));
    TEST_ASSERT_EQUAL_STRING("FM",  mode_for_freq(433.500f));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_spot_recent);
    RUN_TEST(test_parses_standard_spot);
    RUN_TEST(test_parses_vhf_fm_spot);
    RUN_TEST(test_parses_spotter_glued_to_frequency);
    RUN_TEST(test_parses_comment_between_summit_and_time);
    RUN_TEST(test_mode_word_in_comment_wins);
    RUN_TEST(test_rbnhole_spotter_means_cw);
    RUN_TEST(test_rejects_non_spot_lines);
    RUN_TEST(test_summit_ref_shapes);
    RUN_TEST(test_mode_for_freq_band_plan);
    RUN_TEST(test_version_compare);
    RUN_TEST(test_aprs_uncompressed_position);
    RUN_TEST(test_aprs_rejects_compressed_and_garbage);
    RUN_TEST(test_aprs_addressee);
    RUN_TEST(test_solar_parses_hamqsl_sample);
    RUN_TEST(test_solar_rejects_garbage_and_missing_fields);
    RUN_TEST(test_solar_parse_updated);
    RUN_TEST(test_solar_vhf_conditions);
    RUN_TEST(test_solar_vhf_area);
    RUN_TEST(test_solar_fetch_schedule);
    RUN_TEST(test_solar_manual_refresh_limit);
    RUN_TEST(test_grid_to_latlon);
    RUN_TEST(test_latlon_to_grid);
    RUN_TEST(test_position_source_resolution);
    RUN_TEST(test_position_saved_gps_fallback);
    RUN_TEST(test_beacon_position_never_home_in_gps_mode);
    RUN_TEST(test_gps_motion_and_trace_limits);
    RUN_TEST(test_station_location);
    RUN_TEST(test_sun_elevation);
    RUN_TEST(test_next_sun_event);
    RUN_TEST(test_subsolar);
    RUN_TEST(test_band_ratings_snapshot);
    RUN_TEST(test_band_ratings_unknown_until_data);
    RUN_TEST(test_band_ratings_monotonic);
    RUN_TEST(test_band_daytime_absorption_and_noise);
    RUN_TEST(test_band_6m_es_and_f2);
    RUN_TEST(test_band_model_parts);
    RUN_TEST(test_band_groups_show_best_band);
    RUN_TEST(test_hamalert_split_spot);
    RUN_TEST(test_aprs_weather_report);
    RUN_TEST(test_wx_nearby_header_and_rows);
    RUN_TEST(test_storm_now_soon_none);
    RUN_TEST(test_storm_current_report_ages_out);
    RUN_TEST(test_space_doppler);
    RUN_TEST(test_aprs_watch_matching);
    RUN_TEST(test_aprs_watch_buddy_filter);
    RUN_TEST(test_aprs_list_order);
    RUN_TEST(test_aprs_list_order_bounded);
    RUN_TEST(test_json_field_reads_strings_numbers_and_null);
    RUN_TEST(test_json_field_escapes_and_limits);
    RUN_TEST(test_hamalert_json_sota_spot);
    RUN_TEST(test_hamalert_json_dx_and_pota);
    RUN_TEST(test_hamalert_json_rejects_junk);
    RUN_TEST(test_version_parse_edge_cases);
    RUN_TEST(test_ota_channel_edition);
    RUN_TEST(test_space_parse_sat);
    RUN_TEST(test_space_parse_event);
    RUN_TEST(test_space_insert_pass_keeps_earliest);
    RUN_TEST(test_space_event_passes_and_alert);
    RUN_TEST(test_logo_header_valid_sizes);
    RUN_TEST(test_logo_header_rejects_bad_files);
    RUN_TEST(test_space_retry_backs_off);
    RUN_TEST(test_dx_status_line_follows_the_connection);
    RUN_TEST(test_dx_row_text_has_fixed_columns);
    RUN_TEST(test_dx_cluster_detected_from_greeting);
    RUN_TEST(test_dx_location_from_the_field_before_the_time);
    RUN_TEST(test_show_dx_dxspider);
    RUN_TEST(test_show_dx_ar_cluster);
    RUN_TEST(test_show_dx_cc_cluster);
    RUN_TEST(test_show_dx_rejects_other_lines);
    RUN_TEST(test_show_dx_long_fields_are_cut);
    RUN_TEST(test_spot_time_age);
    RUN_TEST(test_show_dx_order);
    RUN_TEST(test_show_dx_date_and_recent);
    RUN_TEST(test_open_meteo_current);
    RUN_TEST(test_open_meteo_forecast_blocks);
    RUN_TEST(test_open_meteo_forecast_starts_now);
    RUN_TEST(test_open_meteo_storm_and_rain_reach_the_block);
    RUN_TEST(test_open_meteo_rejects_an_incomplete_reply);
    RUN_TEST(test_wmo_codes);
    RUN_TEST(test_open_meteo_url);
    RUN_TEST(test_web_files_state_and_text);
    RUN_TEST(test_web_files_needs_upload);
    RUN_TEST(test_web_busy_pages);
    RUN_TEST(test_psk_report_line);
    RUN_TEST(test_nmea_checksum);
    RUN_TEST(test_nmea_receiver_version_lines);
    RUN_TEST(test_nmea_fix_and_satellites);
    RUN_TEST(test_nmea_state);
    RUN_TEST(test_nmea_line_reader);
    RUN_TEST(test_nmea_numbers);
    RUN_TEST(test_nmea_position);
    RUN_TEST(test_nmea_utc_does_not_require_position);
    RUN_TEST(test_nmea_gsv_satellites);
    RUN_TEST(test_nmea_fix_quality_gate);
    RUN_TEST(test_nmea_position_quality_gate);
    RUN_TEST(test_nmea_real_m8n_second);
    RUN_TEST(test_nmea_gsv_strong_gps_then_weak_glonass);
    RUN_TEST(test_nmea_gsv_signal_id_not_a_satellite);
    RUN_TEST(test_nmea_gsv_systems_and_limits);
    RUN_TEST(test_psk_other_lines_and_missing_fields);
    RUN_TEST(test_psk_reply_end);
    RUN_TEST(test_psk_countries);
    RUN_TEST(test_closest_first_keeps_unknown_last);
    RUN_TEST(test_dx_row_text_shows_distance_in_far_mode);
    RUN_TEST(test_dx_status_line_for_the_distance_sort);
    RUN_TEST(test_mem_frag_pct);
    RUN_TEST(test_mem_lower_to);
    RUN_TEST(test_mem_web_can_serve);
    RUN_TEST(test_tls_error_text);
    RUN_TEST(test_xota_row_text_columns);
    RUN_TEST(test_xota_dist_text);
    RUN_TEST(test_aprs_row_text_columns);
    RUN_TEST(test_aprs_row_text_longest_values);
    RUN_TEST(test_aprs_row_text_miles);
    RUN_TEST(test_utf8_trim_partial_end);
    RUN_TEST(test_utf8_copy_cuts_whole_letters);
    RUN_TEST(test_hamalert_comment_cut_keeps_whole_letters);
    RUN_TEST(test_feed_key_scan_allows_whitespace);
    RUN_TEST(test_lock_watch_warns_then_restarts);
    RUN_TEST(test_lock_held_s_never_wraps);
    RUN_TEST(test_list_release_only_when_unused);
    RUN_TEST(test_xota_fetch_manual_and_cycle_share_one_rule);
    RUN_TEST(test_freshness_states);
    RUN_TEST(test_freshness_age_text);
    RUN_TEST(test_link_silent_after_limit);
    RUN_TEST(test_wifi_retry_fast_then_slow);
    RUN_TEST(test_wifi_sta_retry_when_station_gave_up);
    RUN_TEST(test_wifi_pick_saved_network);
    RUN_TEST(test_connect_any_tries_addresses_in_order);
    return UNITY_END();
}
