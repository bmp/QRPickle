#pragma once
#include <stdint.h>
#include <string.h>
#include "../core/edition_gen.h"

namespace config {

    constexpr float DEFAULT_LAT = 12.97f, DEFAULT_LON = 77.59f;  // factory lat/lon (Bengaluru)
    constexpr uint8_t BAND_GROUPS_ALL = 0x1F;
    constexpr uint8_t PSK_WINDOW_DEFAULT = 60;  // PSKReporter: reports of the last 15, 30 or 60 minutes
    constexpr size_t WIFI_MORE = 4;  // saved WiFi networks besides network 1 (5 in all)
    constexpr int16_t ALTITUDE_MIN_M = -500, ALTITUDE_MAX_M = 9000;  // station altitude setting
    // Screen cycling: bit i = the entry with id i in core/cycle_list.h (the one list of what can cycle).
    // A new device cycles the seven screens cycling had before v0.3.3.
    constexpr uint32_t CYCLE_SCREENS_DEFAULT = 0x7F;
    constexpr uint16_t CYCLE_SECONDS_MIN = 10, CYCLE_SECONDS_MAX = 600, CYCLE_SECONDS_DEFAULT = 10;
    // The order the cycle visits them: ids, comma-separated (web console); entries not listed follow in
    // the table's order, "" = the table's order (config::parse_cycle_order).
    constexpr const char* CYCLE_ORDER_DEFAULT = "";
    constexpr const char* HOST_NAME_DEFAULT = "qrpickle";  // the name on the network until the owner sets one
    // Satellites (services/space_parse.h): category bits FM 1, linear 2, SSTV 4, voice 8, APRS 16.
    constexpr uint8_t SAT_CATEGORIES_ALL = 0x1F, SAT_CATEGORIES_DEFAULT = 0x0F;
    constexpr uint8_t SAT_MIN_EL_MAX = 60, SAT_MIN_EL_DEFAULT = 10;
    constexpr uint8_t PASS_ALERT_MIN_MAX = 120, PASS_ALERT_MIN_DEFAULT = 30;

    // Display units (issue #25). Readings stay metric inside; only the display converts
    // (core/units.h). 0 = metric everywhere, so boards upgraded from v0.3.0 look the same.
    enum : uint8_t { TEMP_C = 0,
                     TEMP_F = 1,
                     TEMP_UNITS };
    enum : uint8_t { PRES_HPA = 0,
                     PRES_INHG = 1,
                     PRES_UNITS };
    enum : uint8_t { WIND_MPS = 0,
                     WIND_KMH = 1,
                     WIND_MPH = 2,
                     WIND_KN = 3,
                     WIND_UNITS };
    enum : uint8_t { DIST_KM = 0,
                     DIST_MI = 1,
                     DIST_UNITS };

    // Weather service (v0.3.5): Open-Meteo needs no key; OpenWeather needs the user's API key.
    enum : uint8_t { WX_OPEN_METEO = 0,
                     WX_OPENWEATHER = 1,
                     WX_SOURCES };
    enum : uint8_t { POSITION_GRID = 0,
                     POSITION_LATLON = 1,
                     POSITION_GPS = 2,
                     POSITION_SOURCES };
    enum : uint8_t { GPS_FALLBACK_CONFIGURED = 0,
                     GPS_FALLBACK_LAST = 1,
                     GPS_FALLBACKS };

    struct Config {
        char callsign[12];
        char grid[8];
        uint8_t brightness;
        bool auto_brightness;
        uint8_t theme_id;
        int8_t tz_offset_hh;  // UTC offset in HALF-hours (e.g. 11 = +5:30); no DST
        uint8_t screen_timeout_min;  // backlight sleep after N minutes idle; 0 = manual sleep only
        uint8_t power_level;  // services::power::Level: 0 off, 1 saver, 2 max, 3 rover (services/power_policy.h)
        bool power_stepup;  // a low battery raises the power save level by itself (services/power_save)
        uint8_t forecast_slots;  // bitmask of forecast slots shown (set in the web UI; default 0x0F)
        uint8_t unit_temp;  // TEMP_*; set in the web console only
        uint8_t unit_pres;  // PRES_*
        uint8_t unit_wind;  // WIND_*
        uint8_t unit_dist;  // DIST_*
        bool clock_12h;  // local times as 12-hour with AM/PM; UTC is always 24-hour

        char wifi_ssid[33];
        char wifi_password[64];
        // Networks 2-5 (v0.3.5), in the owner's order after network 1 (wifi_ssid): the CYD joins the first in range.
        char wifi_more_ssid[WIFI_MORE][33];
        char wifi_more_password[WIFI_MORE][64];
        char openweather_api_key[40];
        uint8_t wx_source;  // WX_*
        bool tz_auto;  // UTC offset from the weather service (the station's time zone), else tz_offset_hh
        bool psk_enabled;  // PSKReporter "who hears me" (only while its screen shows; only the callsign is sent)
        uint8_t psk_window;  // minutes: 15, 30 or 60
        float lat;
        float lon;
        bool latlon_set;  // legacy manual-position preference; kept for old profiles and Setup over USB
        uint8_t position_source;  // POSITION_*; GPS is live only with a fresh fix
        uint8_t gps_fallback;  // GPS_FALLBACK_*; LAST: this start's last fix, else the saved one (gps_last.h)
        bool gps_ignored;  // software use only; the receiver remains powered and parsed (no power savings)
        int16_t altitude_m;  // station altitude above sea level, ALTITUDE_MIN_M..MAX_M
        bool altitude_set;  // altitude entered by the user; else it is unknown (estimated from pressure)
        uint8_t band_groups;  // groups on the dashboard band tile, bit 0 = 160-60 m ... bit 4 = 6 m
        bool cycle_enabled;  // show the chosen screens one after another (off by default)
        uint32_t cycle_screens;  // bit i = cycle_list entry id i (NVS kept it 32-bit before v0.4.x too)
        uint16_t cycle_seconds;  // per screen, CYCLE_SECONDS_MIN..MAX
        char cycle_order[48];  // ids, e.g. "0,1,2,3,4,5,6"; the longest (17 ids) is 40 characters

        // The name on the network (v0.3.7): <host_name>.local (services/mdns_lite) and the DHCP host name the
        // router lists. Lowercase letters, digits and '-', at most 32 (config_validation: normalize_host_name).
        char host_name[33];

        // Satellites and ARISS events (services/space_manager.h).
        char space_url[96];  // own feed in the same format; "" = the project's space-feed branch
        uint8_t sat_categories;  // SAT_CATEGORIES_* bits shown and predicted
        uint8_t sat_min_el;  // degrees; lower passes are not listed
        bool pass_alert_enabled;  // LED before ISS passes with an SSTV event or school contact
        uint8_t pass_alert_min;  // minutes ahead, 1..PASS_ALERT_MIN_MAX

        char dx_url_primary[64];
        uint16_t dx_port_primary;
        char dx_url_secondary[64];
        uint16_t dx_port_secondary;

        // Solar data (propagation): own source in hamqsl.com's solarxml format; "" = hamqsl.com.
        char solar_url[96];

        bool aprs_enabled;
        char aprs_passcode[8];
        int8_t aprs_ssid;  // 0..15; 0 = no -SSID suffix
        char aprs_comment[48];
        char aprs_icon[4];
        char aprs_macros[5][64];
        char aprs_watch[110];  // watch list "CALL[-SSID],..." (up to 10; config::normalize_watch_list)

        char hamalert_password[33];

        // Web console login (user "admin") and setup-AP WPA2 key. Generated on first boot.
        char admin_password[17];

        // Which board this is (boards/boards.toml): "auto" (detect at boot), a board id, or "<id>!"
        // (the user kept their choice although the screen reported a different chip). Hardware, not a
        // preference: kept out of config_json, so never in /api/config, profiles or backups.
        char board[24];

        // Touch calibration of this CYD (hw/touch_cal.h text "<board id> x_min x_max y_min y_max swap");
        // empty = the board list's values. Used only while the named board is active. Hardware, like
        // `board`: kept out of config_json.
        char touch_cal[48];
    };

    // The display settings in one byte. Screens that redraw only when their data changes keep
    // the key they drew with and redraw when it differs, so a units change shows at once.
    inline uint8_t display_units_key(const Config& c) {
        return (uint8_t)((c.unit_temp & 1) | (c.unit_pres & 1) << 1 | (c.unit_wind & 3) << 2 | (c.unit_dist & 1) << 4 |
                         (c.clock_12h ? 1 : 0) << 5);
    }

    // The board's pins are fixed at boot, so a changed board setting restarts the board.
    inline bool board_changed(const Config& a, const Config& b) {
        return strncmp(a.board, b.board, sizeof(a.board)) != 0;
    }

    // New WiFi details take effect only after a restart (in the first-setup hotspot the board
    // never reconnects by itself), so every save that changes them restarts the board.
    // The device name counts too: the router learns it when the CYD joins (v0.3.7).
    inline bool wifi_changed(const Config& a, const Config& b) {
        if (strncmp(a.host_name, b.host_name, sizeof(a.host_name)) != 0) return true;
        if (strncmp(a.wifi_ssid, b.wifi_ssid, sizeof(a.wifi_ssid)) != 0 ||
            strncmp(a.wifi_password, b.wifi_password, sizeof(a.wifi_password)) != 0)
            return true;
        for (size_t i = 0; i < WIFI_MORE; i++)
            if (strncmp(a.wifi_more_ssid[i], b.wifi_more_ssid[i], sizeof(a.wifi_more_ssid[i])) != 0 ||
                strncmp(a.wifi_more_password[i], b.wifi_more_password[i], sizeof(a.wifi_more_password[i])) != 0)
                return true;
        return false;
    }

    // Some settings as one number (FNV-1a), to notice when any of them changes.
    struct SettingsKey {
        uint32_t h = 2166136261u;
        void mix(const void* p, size_t n) {
            for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t*)p)[i]) * 16777619u;
        }
        void mix_str(const char* s, size_t cap) {
            mix(s, strnlen(s, cap));
            mix("", 1);  // the end, so "AB" + "C" and "A" + "BC" differ
        }
    };

    // What the APRS-IS login is built from (call, SSID, passcode, the position filter, the watch list's buddy
    // filter): when it changes, APRS-IS logs in again.
    inline uint32_t aprs_login_key(const Config& c) {
        SettingsKey k;
        k.mix_str(c.callsign, sizeof(c.callsign));
        k.mix_str(c.aprs_passcode, sizeof(c.aprs_passcode));
        k.mix_str(c.aprs_watch, sizeof(c.aprs_watch));
        k.mix_str(c.grid, sizeof(c.grid));
        k.mix(&c.aprs_ssid, sizeof(c.aprs_ssid));
        k.mix(&c.lat, sizeof(c.lat));
        k.mix(&c.lon, sizeof(c.lon));
        k.mix(&c.latlon_set, sizeof(c.latlon_set));
        k.mix(&c.position_source, sizeof(c.position_source));
        k.mix(&c.gps_fallback, sizeof(c.gps_fallback));
        k.mix(&c.gps_ignored, sizeof(c.gps_ignored));
        return k.h;
    }

    // The weather service actually used: OpenWeather without a key falls back to Open-Meteo (owner 2026-12-08: the
    // weather stayed empty for days on a device set to OpenWeather with no key), and the screens say so.
    inline bool wx_key_missing(const Config& c) { return c.wx_source == WX_OPENWEATHER && !c.openweather_api_key[0]; }
    // An edition without OpenWeather (docs/features.toml) always uses Open-Meteo; the setting stays for profiles.
    inline uint8_t wx_source_in_use(const Config& c) {
        return !QRP_HAS(OPENWEATHER) || wx_key_missing(c) ? (uint8_t)WX_OPEN_METEO : c.wx_source;
    }

    // What the weather request is built from (service, key, the station's position): when it changes, the
    // weather manager drops what it showed and fetches again at once.
    inline uint32_t weather_key(const Config& c) {
        SettingsKey k;
        k.mix(&c.wx_source, sizeof(c.wx_source));
        k.mix_str(c.openweather_api_key, sizeof(c.openweather_api_key));
        k.mix_str(c.grid, sizeof(c.grid));
        k.mix(&c.lat, sizeof(c.lat));
        k.mix(&c.lon, sizeof(c.lon));
        k.mix(&c.latlon_set, sizeof(c.latlon_set));
        k.mix(&c.position_source, sizeof(c.position_source));
        k.mix(&c.gps_fallback, sizeof(c.gps_fallback));
        k.mix(&c.gps_ignored, sizeof(c.gps_ignored));
        return k.h;
    }

    void load();
    void save();
    // True when the stored settings predate v0.3.2 (they have no board key yet): the board selection
    // then keeps the screen as v0.3.1 drove it. Valid after load().
    bool is_upgrade();
    const Config& get();
    Config& mutable_get();
    void reset_to_defaults();
    void log_summary();

}  // namespace config
