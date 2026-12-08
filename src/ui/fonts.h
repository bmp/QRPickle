#pragma once
#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
    #endif

    // Public, mutable global font structures accessible across C and C++ environments
    extern lv_font_t font_atkinson_10;
    extern lv_font_t font_atkinson_14;
    extern lv_font_t font_jetbrains_10;
    extern lv_font_t font_jetbrains_14;
    extern lv_font_t font_jetbrains_24;

    // Picture icons, 2 bits per pixel, drawn in the label's text colour (owner 2026-12-08; scripts/build_fonts.sh):
    // weather conditions (glyphs: wx_glyph.h) and the weather tile's globe and microchip.
    extern const lv_font_t font_weather_28_raw;
    extern const lv_font_t font_tile_icons_20_raw;

    // Initializes the proxy map and stitches fallback routing tables together
    void fonts_init(void);

    #ifdef __cplusplus
}
#endif
