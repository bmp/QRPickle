#include "config_validation.h"
#include "config.h"
#include "../hw/boards_gen.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace config {

    uint8_t clamp_brightness(int v) {
        if (v < 10) return 10;
        if (v > 255) return 255;
        return (uint8_t)v;
    }

    int8_t clamp_tz_hh(int v) {
        if (v < -24) return -24;
        if (v > 28) return 28;
        return (int8_t)v;
    }

    uint8_t clamp_theme_id(int v) {
        if (v < 0) return 0;
        if (v > THEME_ID_MAX) return THEME_ID_MAX;  // was 5: "E-Ink Monochrome Dark" (6) became 5
        return (uint8_t)v;
    }

    // A DNS label (RFC 1035/6762): 1-32 of a-z, 0-9 and '-', not starting or ending with '-'; upper case is
    // lowered. Used as <name>.local and the DHCP host name.
    bool normalize_host_name(char* s, size_t len) {
        if (!s || len == 0) return false;
        const size_t n = strnlen(s, len);
        if (n < 1 || n > 32 || n >= len) return false;
        for (size_t i = 0; i < n; i++) {
            const char c = (char)tolower((unsigned char)s[i]);
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
        }
        if (s[0] == '-' || s[n - 1] == '-') return false;
        for (size_t i = 0; i < n; i++) s[i] = (char)tolower((unsigned char)s[i]);
        return true;
    }

    bool normalize_callsign(char* s, size_t len) {
        if (!s || len == 0) return false;
        size_t n = strnlen(s, len);
        if (n < 3 || n > 11) return false;
        for (size_t i = 0; i < n; i++) {
            char c = (char)toupper((unsigned char)s[i]);
            // Allow alphanumeric tokens and standard portable subnet dividers (/)
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/')) {
                return false;
            }
            s[i] = c;
        }
        return true;
    }

    bool normalize_grid(char* s, size_t len) {
        if (!s || len == 0) return false;
        size_t n = strnlen(s, len);
        if (n != 4 && n != 6) return false;

        // Positions 0 and 1 must be large geographic alpha fields (A-R)
        for (size_t i = 0; i < 2; i++) {
            char c = (char)toupper((unsigned char)s[i]);
            if (c < 'A' || c > 'R') return false;
            s[i] = c;
        }
        // Positions 2 and 3 must contain standard numeric digits (0-9)
        for (size_t i = 2; i < 4; i++) {
            if (s[i] < '0' || s[i] > '9') return false;
        }
        // Sub-square indexes 4 and 5 (if present) must be lower-case alpha fields (a-x)
        for (size_t i = 4; i < n; i++) {
            char c = (char)tolower((unsigned char)s[i]);
            if (c < 'a' || c > 'x') return false;
            s[i] = c;
        }
        return true;
    }

    bool is_valid_profile_name(const char* s) {
        if (!s) return false;
        size_t n = strnlen(s, 25);
        if (n == 0 || n > 24) return false;
        for (size_t i = 0; i < n; i++) {
            char c = s[i];
            if (!(isalnum((unsigned char)c) || c == '_' || c == '-')) return false;
        }
        return true;
    }

    // Web login and setup-AP WPA2 key: 8..16 printable ASCII, no spaces (shown on the Network screen).
    static bool valid_admin_password(const char* s) {
        size_t n = strlen(s);
        if (n < 8) return false;
        for (size_t i = 0; i < n; i++)
            if (s[i] < 0x21 || s[i] > 0x7E) return false;
        return true;
    }

    bool parse_cycle_order(const char* s, uint8_t out[cycle_list::COUNT]) {
        if (!s) return false;
        uint32_t seen = 0;
        size_t n = 0;
        for (const char* p = s; *p;) {
            if (!isdigit((unsigned char)*p)) return false;  // also ",0", "1,,2", " 1"
            int id = 0, digits = 0;
            while (isdigit((unsigned char)*p) && digits < 3) id = id * 10 + (*p++ - '0'), digits++;
            if (isdigit((unsigned char)*p) || id > 31 || !cycle_list::find((uint8_t)id) || (seen & (1u << id)))
                return false;
            seen |= 1u << id;
            out[n++] = (uint8_t)id;
            if (*p == ',') {
                if (!*++p) return false;  // "0,1,"
            } else if (*p) {
                return false;
            }
        }
        for (const auto& e : cycle_list::ENTRIES)  // the rest in the table's order
            if (!(seen & (1u << e.id))) out[n++] = e.id;
        return true;
    }

    int cycle_next(const uint8_t order[cycle_list::COUNT], uint32_t mask, int pos) {
        const int count = (int)cycle_list::COUNT;
        for (int step = 1; step <= count; step++) {
            const int p = ((pos < 0 ? -1 : pos) + step) % count;
            if (mask & (1u << order[p])) return p;
        }
        return -1;
    }

    bool is_valid_solar_url(const char* s) {
        if (!s[0]) return true;
        const char* host;
        if (strncmp(s, "https://", 8) == 0) host = s + 8;
        else if (strncmp(s, "http://", 7) == 0) host = s + 7;
        else return false;
        if (!*host || *host == '/') return false;
        for (const char* p = s; *p; p++)
            if (*p < 0x21 || *p > 0x7E || *p == '"' || *p == '<' || *p == '>') return false;
        return true;
    }

    template <size_t N> static void terminate(char (&s)[N]) { s[N - 1] = '\0'; }

    bool is_valid_board_setting(const char* s) {
        if (!s) return false;
        if (strcmp(s, "auto") == 0) return true;
        size_t n = strnlen(s, 24);
        if (n == 0 || n >= 24) return false;
        if (s[n - 1] == '!') n--;
        for (size_t i = 0; i < hw::BOARD_COUNT; i++)
            if (strlen(hw::BOARDS[i].id) == n && strncmp(hw::BOARDS[i].id, s, n) == 0) return true;
        return false;
    }

    void normalize_watch_list(char* s, size_t len) {
        if (!s || !len) return;
        char out[110] = "";
        size_t n = 0, count = 0;
        const char* p = s;
        while (*p && count < 10) {
            while (*p == ',' || *p == ';' || isspace((unsigned char)*p)) p++;
            const char* start = p;
            while (*p && *p != ',' && *p != ';' && !isspace((unsigned char)*p)) p++;
            const size_t m = (size_t)(p - start);
            if (m == 0 || m > 9) continue;
            char tok[10];
            for (size_t i = 0; i < m; i++) tok[i] = (char)toupper((unsigned char)start[i]);
            tok[m] = '\0';
            // A callsign: at least 3 letters and digits with both kinds (no "/": APRS-IS calls never have
            // one, and it would split the buddy filter), then maybe "-" and a 1-2 character SSID.
            const char* dash = strchr(tok, '-');
            const size_t base = dash ? (size_t)(dash - tok) : m;
            bool ok = base >= 3 && (!dash || (m - base - 1 >= 1 && m - base - 1 <= 2));
            bool letter = false, digit = false;
            for (size_t i = 0; ok && i < m; i++) {
                const unsigned char c = (unsigned char)tok[i];
                ok = i == base ? c == '-' : isalnum(c) != 0;
                if (i < base) letter = letter || isalpha(c), digit = digit || isdigit(c);
            }
            if (!ok || !letter || !digit) continue;
            bool dup = false;
            for (const char* q = out; *q && !dup;) {  // already on the list?
                const char* e = strchr(q, ',');
                const size_t k = e ? (size_t)(e - q) : strlen(q);
                dup = k == m && strncmp(q, tok, m) == 0;
                q = e ? e + 1 : q + k;
            }
            if (dup) continue;
            const int w = snprintf(out + n, sizeof(out) - n, "%s%s", n ? "," : "", tok);
            if (w < 0 || n + (size_t)w >= sizeof(out)) break;
            n += (size_t)w;
            count++;
        }
        strncpy(s, out, len - 1);
        s[len - 1] = '\0';
    }

    bool replace_dead_dx_servers(Config& c) {
        static const char* const DEAD = "dxc.w6bgr.com";
        bool changed = false;
        if (strcasecmp(c.dx_url_primary, DEAD) == 0) {
            strncpy(c.dx_url_primary, DX_FALLBACK_HOST, sizeof(c.dx_url_primary) - 1);
            c.dx_url_primary[sizeof(c.dx_url_primary) - 1] = '\0';
            c.dx_port_primary = DX_FALLBACK_PORT;
            changed = true;
        }
        if (strcasecmp(c.dx_url_secondary, DEAD) == 0) {
            strncpy(c.dx_url_secondary, DX_FALLBACK_HOST, sizeof(c.dx_url_secondary) - 1);
            c.dx_url_secondary[sizeof(c.dx_url_secondary) - 1] = '\0';
            c.dx_port_secondary = DX_FALLBACK_PORT;
            changed = true;
        }
        return changed;
    }

    bool apply_board_setting(Config& c, const char* value) {
        if (!is_valid_board_setting(value)) return false;
        strncpy(c.board, value, sizeof(c.board) - 1);
        c.board[sizeof(c.board) - 1] = '\0';
        return true;
    }

    void sanitize(Config& c, const Config& prev) {
        terminate(c.callsign);
        terminate(c.grid);
        terminate(c.wifi_ssid);
        terminate(c.wifi_password);
        terminate(c.openweather_api_key);
        terminate(c.dx_url_primary);
        terminate(c.dx_url_secondary);
        terminate(c.solar_url);
        terminate(c.space_url);
        terminate(c.host_name);
        terminate(c.cycle_order);
        terminate(c.aprs_passcode);
        terminate(c.aprs_comment);
        terminate(c.aprs_watch);
        normalize_watch_list(c.aprs_watch, sizeof(c.aprs_watch));
        terminate(c.aprs_icon);
        for (auto& m : c.aprs_macros) terminate(m);
        terminate(c.hamalert_password);
        terminate(c.admin_password);
        terminate(c.board);
        terminate(c.touch_cal);
        replace_dead_dx_servers(c);  // also from old profiles and backups
        if (!is_valid_board_setting(c.board)) strcpy(c.board, "auto");

        if (!normalize_callsign(c.callsign, sizeof(c.callsign))) memcpy(c.callsign, prev.callsign, sizeof(c.callsign));
        if (!normalize_grid(c.grid, sizeof(c.grid))) memcpy(c.grid, prev.grid, sizeof(c.grid));
        c.brightness = clamp_brightness((int)c.brightness);
        c.theme_id = clamp_theme_id((int)c.theme_id);
        c.tz_offset_hh = clamp_tz_hh((int)c.tz_offset_hh);
        if (c.screen_timeout_min > 60) c.screen_timeout_min = 60;
        if (c.power_level > 3) c.power_level = 0;  // services::power::Level: 0-3 stored (power::STORED_MAX)
        if (c.unit_temp >= TEMP_UNITS) c.unit_temp = TEMP_C;  // unknown unit -> metric
        if (c.unit_pres >= PRES_UNITS) c.unit_pres = PRES_HPA;
        if (c.unit_wind >= WIND_UNITS) c.unit_wind = WIND_MPS;
        if (c.unit_dist >= DIST_UNITS) c.unit_dist = DIST_KM;
        if (c.aprs_ssid < 0 || c.aprs_ssid > 15) c.aprs_ssid = prev.aprs_ssid;
        if (!(c.lat >= -90.0f && c.lat <= 90.0f)) c.lat = prev.lat;  // also rejects NaN
        if (!(c.lon >= -180.0f && c.lon <= 180.0f)) c.lon = prev.lon;
        if (c.position_source >= POSITION_SOURCES)
            c.position_source = prev.position_source < POSITION_SOURCES ? prev.position_source : (uint8_t)POSITION_GRID;
        if (c.gps_fallback >= GPS_FALLBACKS)
            c.gps_fallback = prev.gps_fallback < GPS_FALLBACKS ? prev.gps_fallback : (uint8_t)GPS_FALLBACK_CONFIGURED;
        // WiFi networks: terminated, and no gaps (network 1 is the one the CYD's Settings and USB setup show).
        // In place: this runs on the web server's small task stack too.
        {
            auto ssid = [&c](size_t i) { return i ? c.wifi_more_ssid[i - 1] : c.wifi_ssid; };
            auto pass = [&c](size_t i) { return i ? c.wifi_more_password[i - 1] : c.wifi_password; };
            size_t w = 0;
            for (size_t i = 0; i <= WIFI_MORE; i++) {
                ssid(i)[sizeof(c.wifi_ssid) - 1] = '\0';
                pass(i)[sizeof(c.wifi_password) - 1] = '\0';
                if (!ssid(i)[0]) continue;
                if (i != w) {  // w < i: move it up and empty its old slot
                    memcpy(ssid(w), ssid(i), sizeof(c.wifi_ssid));
                    memcpy(pass(w), pass(i), sizeof(c.wifi_password));
                    ssid(i)[0] = '\0';
                    pass(i)[0] = '\0';
                }
                w++;
            }
            for (size_t i = w; i <= WIFI_MORE; i++) pass(i)[0] = '\0';  // no password without a network
        }
        if (c.altitude_m < ALTITUDE_MIN_M || c.altitude_m > ALTITUDE_MAX_M) {  // the whole setting stays as it was
            c.altitude_m = prev.altitude_m;
            c.altitude_set = prev.altitude_set;
        }
        if (c.psk_window != 15 && c.psk_window != 30 && c.psk_window != 60)
            c.psk_window = (prev.psk_window == 15 || prev.psk_window == 30 || prev.psk_window == 60) ? prev.psk_window : PSK_WINDOW_DEFAULT;
        if (c.wx_source >= WX_SOURCES) c.wx_source = prev.wx_source < WX_SOURCES ? prev.wx_source : (uint8_t)WX_OPEN_METEO;
        c.band_groups &= BAND_GROUPS_ALL;
        if (!c.band_groups) c.band_groups = prev.band_groups ? prev.band_groups : BAND_GROUPS_ALL;  // at least one
        c.cycle_screens &= cycle_list::ALL_BITS;
        if (!c.cycle_screens) c.cycle_screens = prev.cycle_screens ? prev.cycle_screens : CYCLE_SCREENS_DEFAULT;
        if (c.cycle_seconds < CYCLE_SECONDS_MIN) c.cycle_seconds = CYCLE_SECONDS_MIN;
        if (c.cycle_seconds > CYCLE_SECONDS_MAX) c.cycle_seconds = CYCLE_SECONDS_MAX;
        uint8_t order[cycle_list::COUNT];
        if (!parse_cycle_order(c.cycle_order, order)) {
            if (parse_cycle_order(prev.cycle_order, order)) memcpy(c.cycle_order, prev.cycle_order, sizeof(c.cycle_order));
            else strcpy(c.cycle_order, CYCLE_ORDER_DEFAULT);
        }
        if (!is_valid_solar_url(c.space_url)) memcpy(c.space_url, prev.space_url, sizeof(c.space_url));  // same rules
        if (!normalize_host_name(c.host_name, sizeof(c.host_name))) {
            memcpy(c.host_name, prev.host_name, sizeof(c.host_name));
            if (!normalize_host_name(c.host_name, sizeof(c.host_name))) strcpy(c.host_name, HOST_NAME_DEFAULT);
        }
        c.sat_categories &= SAT_CATEGORIES_ALL;
        if (!c.sat_categories) c.sat_categories = prev.sat_categories ? prev.sat_categories : SAT_CATEGORIES_DEFAULT;
        if (c.sat_min_el > SAT_MIN_EL_MAX) c.sat_min_el = SAT_MIN_EL_MAX;
        if (c.pass_alert_min < 1) c.pass_alert_min = 1;
        if (c.pass_alert_min > PASS_ALERT_MIN_MAX) c.pass_alert_min = PASS_ALERT_MIN_MAX;
        if (c.dx_port_primary == 0) c.dx_port_primary = prev.dx_port_primary;
        if (c.dx_port_secondary == 0) c.dx_port_secondary = prev.dx_port_secondary;
        if (!is_valid_solar_url(c.solar_url)) memcpy(c.solar_url, prev.solar_url, sizeof(c.solar_url));
        if (!valid_admin_password(c.admin_password)) memcpy(c.admin_password, prev.admin_password, sizeof(c.admin_password));
    }

    void apply_update_defaults(Config& c, bool has_settings, bool has_wx_src, bool has_tz_auto) {
        if (!has_settings) return;
        if (!has_wx_src) c.wx_source = c.openweather_api_key[0] ? WX_OPENWEATHER : WX_OPEN_METEO;
        if (!has_tz_auto) c.tz_auto = false;
    }

}  // namespace config
