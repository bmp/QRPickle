#include "config_json.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

namespace config {

    namespace {
        // clang-format off
        enum class Kind : uint8_t { STR, SECRET, U8, I8, I16, U16, BOOL, F32, TZ_HOURS, MACROS, WIFI_LIST };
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
            FIELD("lat",          F32,      lat),
            FIELD("lon",          F32,      lon),
            FIELD("latlon_set",   BOOL,     latlon_set),
            FIELD("alt_m",        I16,      altitude_m),
            FIELD("alt_set",      BOOL,     altitude_set),
            FIELD("band_groups",  U8,       band_groups),
            FIELD("cycle_en",     BOOL,     cycle_enabled),
            FIELD("cycle_screens", U16,     cycle_screens),
            FIELD("cycle_s",      U16,      cycle_seconds),
            FIELD("cycle_order",  STR,      cycle_order),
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
                        o["from"] = (int)n;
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
        for (const Field& f : FIELDS) {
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
                case Kind::BOOL: if (v.is<bool>()) *static_cast<bool*>(dst) = v.as<bool>(); break;
                case Kind::F32:  if (v.is<float>()) *static_cast<float*>(dst) = v.as<float>(); break;
                case Kind::TZ_HOURS:
                    if (v.is<float>()) {
                        float half_hours = roundf(v.as<float>() * 2.0f);
                        if (half_hours >= -128.0f && half_hours <= 127.0f) *static_cast<int8_t*>(dst) = (int8_t)half_hours;
                    }
                    break;
                case Kind::WIFI_LIST: {
                    // The whole list in its new order; an entry's empty password keeps the one saved in the slot it
                    // came from ("from", 0 = network 1), so reordering doesn't need the passwords again.
                    if (!v.is<JsonArrayConst>()) break;
                    char ssid[WIFI_MORE + 1][sizeof(c.wifi_ssid)] = {}, pw[WIFI_MORE + 1][sizeof(c.wifi_password)] = {};
                    size_t n = 0;
                    for (JsonObjectConst o : v.as<JsonArrayConst>()) {
                        if (n > WIFI_MORE) break;
                        const char* s = o["ssid"] | "";
                        if (!s[0]) continue;
                        copy_into(ssid[n], sizeof(ssid[n]), s);
                        const char* p = o["password"] | "";
                        const int from = o["from"] | -1;
                        if (p[0]) copy_into(pw[n], sizeof(pw[n]), p);
                        else if (from == 0) copy_into(pw[n], sizeof(pw[n]), c.wifi_password);
                        else if (from > 0 && from <= (int)WIFI_MORE) copy_into(pw[n], sizeof(pw[n]), c.wifi_more_password[from - 1]);
                        n++;
                    }
                    copy_into(c.wifi_ssid, sizeof(c.wifi_ssid), ssid[0]);
                    copy_into(c.wifi_password, sizeof(c.wifi_password), pw[0]);
                    for (size_t k = 0; k < WIFI_MORE; k++) {
                        copy_into(c.wifi_more_ssid[k], sizeof(c.wifi_more_ssid[k]), ssid[k + 1]);
                        copy_into(c.wifi_more_password[k], sizeof(c.wifi_more_password[k]), pw[k + 1]);
                    }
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
        }
    }

    void clear_secrets(Config& c) {
        for (const Field& f : FIELDS) {
            if (f.kind == Kind::SECRET) reinterpret_cast<char*>(&c)[f.offset] = '\0';
        }
        for (size_t k = 0; k < WIFI_MORE; k++) c.wifi_more_password[k][0] = '\0';
    }

}  // namespace config
