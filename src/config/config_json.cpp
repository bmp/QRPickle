#include "config_json.h"
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

namespace config {

    namespace {
        // clang-format off
        enum class Kind : uint8_t { STR, SECRET, U8, I8, I16, U16, U32, BOOL, F32, TZ_HOURS, MACROS, WIFI_LIST };
        // clang-format on
        struct Field { const char* key; const char* set_key; Kind kind; size_t offset; size_t size; };
        #define FIELD(key, kind, member)   { key, nullptr, Kind::kind, offsetof(Config, member), sizeof(Config::member) }
        #define SECRET(key, member)    { key, key "_set", Kind::SECRET, offsetof(Config, member), sizeof(Config::member) }

        // Keys are the ones the web console already uses.
        // clang-format off
        const Field FIELDS[] = {
            FIELD("callsign",     STR,      callsign),
            FIELD("grid",         STR,      grid),
            FIELD("ssid",         STR,      wifi_ssid),
            SECRET("password",          wifi_password),
            SECRET("apikey",            openweather_api_key),
            FIELD("wx_src",       U8,       wx_source),
            FIELD("tz_auto",      BOOL,     tz_auto),
            FIELD("psk_en",       BOOL,     psk_enabled),
            FIELD("psk_win",      U8,       psk_window),
            FIELD("lat",          F32,      lat),
            FIELD("lon",          F32,      lon),
            FIELD("latlon_set",   BOOL,     latlon_set),
            FIELD("position_source", U8,    position_source),
            FIELD("gps_fallback", U8,       gps_fallback),
            FIELD("gps_ignored",  BOOL,     gps_ignored),
            FIELD("alt_m",        I16,      altitude_m),
            FIELD("alt_set",      BOOL,     altitude_set),
            FIELD("band_groups",  U8,       band_groups),
            FIELD("cycle_en",     BOOL,     cycle_enabled),
            FIELD("cycle_screens", U32,     cycle_screens),
            FIELD("cycle_s",      U16,      cycle_seconds),
            FIELD("cycle_order",  STR,      cycle_order),
            FIELD("host_name",    STR,      host_name),
            FIELD("space_url",    STR,      space_url),
            FIELD("sat_categories", U8,     sat_categories),
            FIELD("sat_min_el",   U8,       sat_min_el),
            FIELD("pass_alert_en", BOOL,    pass_alert_enabled),
            FIELD("pass_alert_min", U8,     pass_alert_min),
            FIELD("offset",       TZ_HOURS, tz_offset_hh),
            FIELD("brightness",   U8,       brightness),
            FIELD("auto_bright",  BOOL,     auto_brightness),
            FIELD("theme_id",     U8,       theme_id),
            FIELD("timeout",      U8,       screen_timeout_min),
            FIELD("power_level",  U8,       power_level),
            FIELD("power_stepup", BOOL,     power_stepup),
            FIELD("fc_slots",     U8,       forecast_slots),
            FIELD("unit_temp",    U8,       unit_temp),
            FIELD("unit_pres",    U8,       unit_pres),
            FIELD("unit_wind",    U8,       unit_wind),
            FIELD("unit_dist",    U8,       unit_dist),
            FIELD("clock_12h",    BOOL,     clock_12h),
            FIELD("dx_url_p",     STR,      dx_url_primary),
            FIELD("dx_port_p",    U16,      dx_port_primary),
            FIELD("dx_url_s",     STR,      dx_url_secondary),
            FIELD("dx_port_s",    U16,      dx_port_secondary),
            FIELD("solar_url",    STR,      solar_url),
            FIELD("aprs_en",      BOOL,     aprs_enabled),
            SECRET("aprs_pass",         aprs_passcode),
            FIELD("aprs_ssid",    I8,       aprs_ssid),
            FIELD("aprs_cmt",     STR,      aprs_comment),
            FIELD("aprs_icn",     STR,      aprs_icon),
            FIELD("aprs_watch",   STR,      aprs_watch),
            FIELD("aprs_macros",  MACROS,   aprs_macros),
            FIELD("wifi_list",    WIFI_LIST, wifi_more_ssid),  // all networks; after ssid/password: it wins
            SECRET("hamalert_pass",     hamalert_password),
        };
        #undef FIELD
        #undef SECRET
        // clang-format on

        constexpr size_t MACRO_COUNT = sizeof(Config::aprs_macros) / sizeof(Config::aprs_macros[0]);
        constexpr size_t MACRO_SIZE = sizeof(Config::aprs_macros[0]);

        void copy_into(char* dst, size_t size, const char* src) {
            strncpy(dst, src, size - 1);
            dst[size - 1] = '\0';
        }

        long clamp_int(JsonVariantConst v, long lo, long hi) {
            long x = v.as<long>();
            return x < lo ? lo : (x > hi ? hi : x);
        }
    }

    void to_json(const Config& c, JsonObject out, Secrets secrets) {
        for (const Field& f : FIELDS) {
            const void* src = reinterpret_cast<const uint8_t*>(&c) + f.offset;
            // (const char*) casts make ArduinoJson copy the text instead of keeping a pointer.
            switch (f.kind) {
                case Kind::STR:  out[f.key] = (const char*)src; break;
                case Kind::SECRET:
                    if (secrets == Secrets::Include) {
                        out[f.key] = (const char*)src;
                    } else {
                        const char* v = static_cast<const char*>(src);
                        const size_t n = strnlen(v, f.size);
                        out[f.key] = "";
                        out[f.set_key] = n > 0;
                        // "saved, ends in ..4f" in the web console: the last 2 characters, and only
                        // of secrets of 6+ (never most of a short one, e.g. an APRS passcode).
                        if (n >= SECRET_TAIL_MIN) {
                            char key[32], tail[3] = {v[n - 2], v[n - 1], '\0'};
                            snprintf(key, sizeof(key), "%s_tail", f.key);
                            out[(char*)key] = (char*)tail;  // char*: ArduinoJson copies both
                        }
                    }
                    break;
                case Kind::U8:   out[f.key] = *static_cast<const uint8_t*>(src); break;
                case Kind::I8:   out[f.key] = *static_cast<const int8_t*>(src); break;
                case Kind::I16:       out[f.key] = *static_cast<const int16_t*>(src); break;
                case Kind::U16:  out[f.key] = *static_cast<const uint16_t*>(src); break;
                case Kind::U32:       out[f.key] = *static_cast<const uint32_t*>(src); break;
                case Kind::BOOL: out[f.key] = *static_cast<const bool*>(src); break;
                case Kind::F32:  out[f.key] = *static_cast<const float*>(src); break;
                case Kind::TZ_HOURS: out[f.key] = *static_cast<const int8_t*>(src) / 2.0f; break;
                case Kind::WIFI_LIST: {  // network 1 (wifi_ssid) and networks 2-5, in order; passwords masked
                    JsonArray arr = out[f.key].to<JsonArray>();
                    for (size_t n = 0; n <= WIFI_MORE; n++) {
                        const char* ssid = n ? c.wifi_more_ssid[n - 1] : c.wifi_ssid;
                        const char* pw = n ? c.wifi_more_password[n - 1] : c.wifi_password;
                        if (!ssid[0]) continue;
                        JsonObject o = arr.add<JsonObject>();
                        o["ssid"] = (const char*)ssid;
                        o["password"] = secrets == Secrets::Include ? (const char*)pw : "";
                        if (secrets != Secrets::Include) o["password_set"] = pw[0] != '\0';
                    }
                    break;
                }
                case Kind::MACROS: {
                    JsonArray arr = out[f.key].to<JsonArray>();
                    for (size_t i = 0; i < MACRO_COUNT; i++) arr.add((const char*)c.aprs_macros[i]);
                    break;
                }
            }
        }
    }

    void from_json(Config& c, JsonObjectConst in) {
        // With the whole WiFi list, network 1's own keys (sent too, for older firmware) are left to the list: a
        // reorder would otherwise pair the new first name with the old first password.
        const bool wifi_list = in["wifi_list"].is<JsonArrayConst>();
        for (const Field& f : FIELDS) {
            if (wifi_list && f.offset == offsetof(Config, wifi_ssid)) continue;
            if (wifi_list && f.offset == offsetof(Config, wifi_password)) continue;
            JsonVariantConst v = in[f.key];
            void* dst = reinterpret_cast<uint8_t*>(&c) + f.offset;
            switch (f.kind) {
                case Kind::STR:
                    if (v.is<const char*>()) copy_into(static_cast<char*>(dst), f.size, v.as<const char*>());
                    break;
                case Kind::SECRET: {
                    char clear_key[32];
                    snprintf(clear_key, sizeof(clear_key), "%s_clear", f.key);
                    if (in[(const char*)clear_key] | false) static_cast<char*>(dst)[0] = '\0';  // "Clear"; a new value wins
                    if (v.is<const char*>()) {
                        const char* s = v.as<const char*>();
                        if (s[0] != '\0' && strcmp(s, "unset") != 0) copy_into(static_cast<char*>(dst), f.size, s);
                    }
                    break;
                }
                case Kind::U8:   if (v.is<long>()) *static_cast<uint8_t*>(dst)  = (uint8_t)clamp_int(v, 0, 255); break;
                case Kind::I8:   if (v.is<long>()) *static_cast<int8_t*>(dst)   = (int8_t)clamp_int(v, -128, 127); break;
                case Kind::I16:  // whole numbers; decimals (914.6 from a profile or the API) are rounded
                    if (v.is<long>()) {
                        *static_cast<int16_t*>(dst) = (int16_t)clamp_int(v, -32768, 32767);
                    } else if (v.is<float>()) {
                        const float x = roundf(v.as<float>());
                        *static_cast<int16_t*>(dst) = (int16_t)(x < -32768.0f ? -32768 : (x > 32767.0f ? 32767 : (int)x));
                    }
                    break;
                case Kind::U16:  if (v.is<long>()) *static_cast<uint16_t*>(dst) = (uint16_t)clamp_int(v, 0, 65535); break;
                case Kind::U32:
                    if (v.is<uint32_t>()) *static_cast<uint32_t*>(dst) = v.as<uint32_t>();
                    break;  // sanitize() masks it
                case Kind::BOOL: if (v.is<bool>()) *static_cast<bool*>(dst) = v.as<bool>(); break;
                case Kind::F32:  if (v.is<float>()) *static_cast<float*>(dst) = v.as<float>(); break;
                case Kind::TZ_HOURS:
                    if (v.is<float>()) {
                        float half_hours = roundf(v.as<float>() * 2.0f);
                        if (half_hours >= -128.0f && half_hours <= 127.0f) *static_cast<int8_t*>(dst) = (int8_t)half_hours;
                    }
                    break;
                case Kind::WIFI_LIST: {
                    // The whole list in its new order. An entry's empty password keeps the password saved for the
                    // same SSID (reordering needs no passwords); a network not saved here stays without one. Not by
                    // slot: a backup's or profile's slots are another device's (review 2026-12-03). On the heap:
                    // the web server's task stack is small.
                    if (!v.is<JsonArrayConst>()) break;
                    struct Net {
                        char ssid[sizeof(c.wifi_ssid)];
                        char pw[sizeof(c.wifi_password)];
                    };
                    Net* nets = static_cast<Net*>(calloc(WIFI_MORE + 1, sizeof(Net)));
                    if (!nets) break;  // no memory: the list stays as it was
                    // The saved password for this name: the entry's own slot when it holds the same name (the same
                    // name twice, two routers, keeps both while in place; moved past another name, a duplicate
                    // takes the first one's password: retype it), else the first slot with it.
                    auto saved_pw = [&c](const char* ssid, size_t pos) -> const char* {
                        const char* own = pos ? c.wifi_more_ssid[pos - 1] : c.wifi_ssid;
                        if (pos <= WIFI_MORE && strcmp(own, ssid) == 0) return pos ? c.wifi_more_password[pos - 1] : c.wifi_password;
                        if (strcmp(c.wifi_ssid, ssid) == 0) return c.wifi_password;
                        for (size_t k = 0; k < WIFI_MORE; k++)
                            if (strcmp(c.wifi_more_ssid[k], ssid) == 0) return c.wifi_more_password[k];
                        return "";
                    };
                    size_t n = 0;
                    for (JsonObjectConst o : v.as<JsonArrayConst>()) {
                        if (n > WIFI_MORE) break;
                        const char* s = o["ssid"] | "";
                        if (!s[0]) continue;
                        copy_into(nets[n].ssid, sizeof(nets[n].ssid), s);
                        const char* p = o["password"] | "";
                        copy_into(nets[n].pw, sizeof(nets[n].pw), p[0] ? p : saved_pw(nets[n].ssid, n));
                        n++;
                    }
                    copy_into(c.wifi_ssid, sizeof(c.wifi_ssid), nets[0].ssid);
                    copy_into(c.wifi_password, sizeof(c.wifi_password), nets[0].pw);
                    for (size_t k = 0; k < WIFI_MORE; k++) {
                        copy_into(c.wifi_more_ssid[k], sizeof(c.wifi_more_ssid[k]), nets[k + 1].ssid);
                        copy_into(c.wifi_more_password[k], sizeof(c.wifi_more_password[k]), nets[k + 1].pw);
                    }
                    free(nets);
                    break;
                }
                case Kind::MACROS: {
                    JsonArrayConst arr = v.as<JsonArrayConst>();
                    for (size_t i = 0; i < MACRO_COUNT && i < arr.size(); i++) {
                        if (arr[i].is<const char*>()) copy_into(c.aprs_macros[i], MACRO_SIZE, arr[i].as<const char*>());
                    }
                    break;
                }
            }
            if (in["position_source"].is<long>()) {
                c.position_source = (uint8_t)clamp_int(in["position_source"], 0, POSITION_SOURCES - 1);
                if (c.position_source == POSITION_GRID) c.latlon_set = false;
                else if (c.position_source == POSITION_LATLON) c.latlon_set = true;
            } else if (in["latlon_set"].is<bool>()) {
                // Older profiles, firmware and Setup-over-USB send only this bool.
                c.position_source = c.latlon_set ? POSITION_LATLON : POSITION_GRID;
            }
        }
    }

    void clear_secrets(Config& c) {
        for (const Field& f : FIELDS) {
            if (f.kind == Kind::SECRET) reinterpret_cast<char*>(&c)[f.offset] = '\0';
        }
        for (size_t k = 0; k < WIFI_MORE; k++) c.wifi_more_password[k][0] = '\0';
    }

    void secrets_to_json(const Config& c, JsonObject out, bool with_admin) {
        for (const Field& f : FIELDS) {
            if (f.kind == Kind::SECRET) out[f.key] = reinterpret_cast<const char*>(&c) + f.offset;
        }
        JsonArray more = out["wifi_list"].to<JsonArray>();
        for (size_t k = 0; k < WIFI_MORE; k++) more.add(c.wifi_more_password[k]);
        if (with_admin) out["admin_password"] = c.admin_password;
    }

    void secrets_from_json(JsonObjectConst in, Config& c, bool with_admin) {
        for (const Field& f : FIELDS) {
            if (f.kind != Kind::SECRET || !in[f.key].is<const char*>()) continue;
            copy_into(reinterpret_cast<char*>(&c) + f.offset, f.size, in[f.key].as<const char*>());
        }
        JsonArrayConst more = in["wifi_list"].as<JsonArrayConst>();
        for (size_t k = 0; k < WIFI_MORE && k < more.size(); k++) {
            if (more[k].is<const char*>()) copy_into(c.wifi_more_password[k], sizeof(c.wifi_more_password[k]), more[k].as<const char*>());
        }
        if (with_admin && in["admin_password"].is<const char*>()) copy_into(c.admin_password, sizeof(c.admin_password), in["admin_password"].as<const char*>());
    }

}  // namespace config
