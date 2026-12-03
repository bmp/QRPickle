#include "aprs_parse.h"
#include <ctype.h>
#include <string.h>
#include <cctype>
#include <initializer_list>
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace services {
namespace aprs {

    static bool digit_or_space(char c) { return isdigit((unsigned char)c) || c == ' '; }

    // "DDMM.mm" / "DDDMM.mm" with ambiguity spaces -> decimal degrees
    static float to_degrees(const char* s, int deg_digits) {
        char buf[10];
        int n = deg_digits + 5;
        for (int i = 0; i < n; i++) buf[i] = (s[i] == ' ') ? '0' : s[i];
        buf[n] = '\0';
        char deg[4] = {0};
        memcpy(deg, buf, deg_digits);
        return (float)atoi(deg) + (float)atof(buf + deg_digits) / 60.0f;
    }

    bool parse_uncompressed_latlon(const char* info, float& lat, float& lon, char& table, char& symbol) {
        if (!info || strlen(info) < 20) return false;  // type + 8 lat + table + 9 lon + symbol
        const char* la = info + 1;   // DDMM.mmN
        const char* lo = info + 10;  // DDDMM.mmE
        for (int i : {0, 1, 2, 3, 5, 6}) if (!digit_or_space(la[i])) return false;
        if (la[4] != '.' || (la[7] != 'N' && la[7] != 'S')) return false;
        for (int i : {0, 1, 2, 3, 4, 6, 7}) if (!digit_or_space(lo[i])) return false;
        if (lo[5] != '.' || (lo[8] != 'E' && lo[8] != 'W')) return false;

        float lat_v = to_degrees(la, 2), lon_v = to_degrees(lo, 3);
        if (lat_v > 90.0f || lon_v > 180.0f) return false;
        lat = (la[7] == 'S') ? -lat_v : lat_v;
        lon = (lo[8] == 'W') ? -lon_v : lon_v;
        table = info[9];
        symbol = info[19];  // info[18] is the E/W of the longitude
        return true;
    }

    bool addressed_to(const char* addressee, const char* mycall) {
        if (!addressee || !mycall || !*mycall) return false;
        size_t n = strlen(mycall);
        if (strncasecmp(addressee, mycall, n) != 0) return false;
        const char* rest = addressee + n;
        if (*rest == '\0' || *rest == ' ') return true;          // exact
        if (*rest != '-') return false;                          // e.g. "VU3GLJX"
        rest++;
        if (!isalnum((unsigned char)*rest)) return false;        // "-" needs an SSID
        while (isalnum((unsigned char)*rest)) rest++;
        return *rest == '\0' || *rest == ' ';
    }

    // A fixed-width field of `n` digits (an optional leading "-"); false for dots, spaces or anything else.
    static bool wx_number(const char* p, int n, int& out) {
        int v = 0, sign = 1, i = 0;
        if (p[0] == '-') {
            sign = -1;
            i = 1;
        }
        if (i >= n) return false;
        for (; i < n; i++) {
            if (!isdigit((unsigned char)p[i])) return false;
            v = v * 10 + (p[i] - '0');
        }
        out = v * sign;
        return true;
    }

    bool parse_weather(const char* c, Weather& w) {
        memset(&w, 0, sizeof(w));
        if (!c || strlen(c) < 7 || c[3] != '/') return false;  // "DDD/SSS" comes first
        int v;
        // Values no weather station reports count as missing (a broken station or a typo).
        if (wx_number(c, 3, w.wind_dir) && wx_number(c + 4, 3, v) && w.wind_dir >= 0 && w.wind_dir <= 360 && v >= 0 &&
            v <= 250) {
            w.has_wind = true;
            w.wind_ms = v * 0.44704f;  // mph
        }
        // Then single-letter fields; stop at the first unknown letter (a free comment follows).
        const char* p = c + 7;
        while (*p) {
            const char key = *p;
            int width;
            switch (key) {
                case 'g':
                case 't':
                case 'r':
                case 'p':
                case 'P':
                case 's':
                case 'L':
                case 'l':
                case '#': width = 3; break;
                case 'h': width = 2; break;
                case 'b': width = 5; break;
                default:  width = 0; break;
            }
            if (!width || strlen(p + 1) < (size_t)width) break;
            if (key == 't' && wx_number(p + 1, width, v) && v >= -99 && v <= 140) {  // F
                w.has_temp = true;
                w.temp_c = (v - 32) * 5.0f / 9.0f;
            } else if (key == 'h' && wx_number(p + 1, width, v) && v >= 0) {  // 00 = 100 %
                w.has_hum = true;
                w.humidity = v == 0 ? 100 : v;
            } else if (key == 'b' && wx_number(p + 1, width, v) && v >= 8000 && v <= 11000) {  // tenths of hPa
                w.has_press = true;
                w.press_hpa = v / 10.0f;
            }
            p += 1 + width;
        }
        return w.has_wind || w.has_temp || w.has_hum || w.has_press;
    }

}  // namespace aprs
}  // namespace services
