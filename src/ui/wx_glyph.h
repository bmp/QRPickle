#pragma once
// The Weather screen's condition icon (owner 2026-12-08): an OpenWeather icon code ("01d", "10n", ...; Open-Meteo's
// WMO codes are mapped to them in services/open_meteo.cpp) -> a glyph of Erik Flowers' Weather Icons in
// font_weather_28_raw (scripts/build_fonts.sh, WX_GLYPHS: add a code point there and here together).
// Host-safe (test/test_system).
#include <stdint.h>
#include <string.h>

namespace ui {
    namespace wx_glyph {

        // OpenWeather's codes: 01 clear, 02 few clouds, 03 scattered, 04 broken/overcast, 09 showers, 10 rain,
        // 11 thunderstorm, 13 snow, 50 mist; "d" day, "n" night.
        inline uint16_t code_point(const char* icon) {
            if (!icon || strlen(icon) < 2) return 0xf041;  // a cloud when the code is missing
            const int n = (icon[0] - '0') * 10 + (icon[1] - '0');
            const bool night = icon[2] == 'n';
            switch (n) {
                case 1:  return night ? 0xf02e : 0xf00d;  // night-clear, day-sunny
                case 2:  return night ? 0xf086 : 0xf002;  // night-alt-cloudy, day-cloudy
                case 3:  return 0xf041;  // cloud
                case 4:  return 0xf013;  // cloudy
                case 9:  return night ? 0xf029 : 0xf009;  // showers
                case 10: return night ? 0xf028 : 0xf008;  // rain
                case 11: return night ? 0xf02d : 0xf010;  // thunderstorm
                case 13: return night ? 0xf02a : 0xf00a;  // snow
                case 50: return night ? 0xf04a : 0xf003;  // fog
                default: return 0xf041;
            }
        }

        // The glyph as UTF-8 for a label (code points U+F000-F0FF: three bytes).
        inline void utf8(const char* icon, char out[4]) {
            const uint16_t cp = code_point(icon);
            out[0] = (char)(0xE0 | (cp >> 12));
            out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[2] = (char)(0x80 | (cp & 0x3F));
            out[3] = 0;
        }

    }  // namespace wx_glyph
}  // namespace ui
