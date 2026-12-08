/*
 * Converted from FontAwesome5-Solid+Brands+Regular.woff with lv_font_conv (glyphs 0xf0ac,0xf2db).
 * Copyright Fonticons, Inc. (https://fontawesome.com)
 * Licensed under the SIL Open Font License, Version 1.1: see assets/fonts/OFL-LVGL-builtin.txt
 */
/*******************************************************************************
 * Size: 20 px
 * Bpp: 2
 * Opts: --no-compress --no-prefilter --bpp 2 --size 20 --font assets/fonts/FontAwesome5-Solid+Brands+Regular.woff -r 0xf0ac,0xf2db --format lvgl --lv-include lvgl.h -o src/ui/fonts/font_tile_icons_20_raw.c
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl.h"
#endif

#ifndef FONT_TILE_ICONS_20_RAW
#define FONT_TILE_ICONS_20_RAW 1
#endif

#if FONT_TILE_ICONS_20_RAW

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+F0AC "" */
    0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x4, 0x7c,
    0x0, 0x0, 0x0, 0x75, 0xfe, 0x3c, 0x0, 0x2,
    0xf3, 0xff, 0x1f, 0x40, 0xb, 0xd3, 0xff, 0x8f,
    0xc0, 0x1f, 0xc7, 0xff, 0xcf, 0xf0, 0x3f, 0xcb,
    0xff, 0xcb, 0xf4, 0x0, 0x0, 0x0, 0x0, 0x0,
    0xff, 0xcf, 0xff, 0xd7, 0xfc, 0xff, 0x8f, 0xff,
    0xd7, 0xfd, 0xff, 0x8f, 0xff, 0xd3, 0xfd, 0xff,
    0x8f, 0xff, 0xd7, 0xfd, 0xbf, 0xcf, 0xff, 0xd7,
    0xfc, 0x0, 0x0, 0x0, 0x0, 0x0, 0x3f, 0xcb,
    0xff, 0xcb, 0xf4, 0x1f, 0xc7, 0xff, 0xcf, 0xf0,
    0xb, 0xe3, 0xff, 0x8f, 0xc0, 0x2, 0xf3, 0xff,
    0x1f, 0x40, 0x0, 0x75, 0xfe, 0x3c, 0x0, 0x0,
    0x4, 0x7c, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0,
    0x0,

    /* U+F2DB "" */
    0x0, 0x5, 0x55, 0x50, 0x0, 0x0, 0xff, 0xff,
    0xff, 0x0, 0x0, 0xff, 0xff, 0xff, 0x0, 0x1,
    0xff, 0xff, 0xff, 0x40, 0x79, 0xff, 0xff, 0xff,
    0x6d, 0xbd, 0xff, 0xff, 0xff, 0x7e, 0x1, 0xff,
    0xff, 0xff, 0x40, 0x1, 0xff, 0xff, 0xff, 0x40,
    0xbd, 0xff, 0xff, 0xff, 0x7e, 0x79, 0xff, 0xff,
    0xff, 0x6d, 0x1, 0xff, 0xff, 0xff, 0x40, 0x15,
    0xff, 0xff, 0xff, 0x54, 0xfd, 0xff, 0xff, 0xff,
    0x7f, 0x25, 0xff, 0xff, 0xff, 0x58, 0x1, 0xff,
    0xff, 0xff, 0x40, 0x25, 0xff, 0xff, 0xff, 0x58,
    0xfd, 0xff, 0xff, 0xff, 0x7f, 0x11, 0xff, 0xff,
    0xff, 0x44, 0x0, 0xff, 0xff, 0xff, 0x0, 0x0,
    0xff, 0xff, 0xff, 0x0, 0x0, 0x6a, 0xaa, 0xa9,
    0x0
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 310, .box_w = 20, .box_h = 21, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 105, .adv_w = 320, .box_w = 20, .box_h = 21, .ofs_x = 0, .ofs_y = -3}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/

static const uint16_t unicode_list_0[] = {
    0x0, 0x22f
};

/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 61612, .range_length = 560, .glyph_id_start = 1,
        .unicode_list = unicode_list_0, .glyph_id_ofs_list = NULL, .list_length = 2, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY
    }
};



/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LVGL_VERSION_MAJOR == 8
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
#endif

#if LVGL_VERSION_MAJOR >= 8
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 2,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LVGL_VERSION_MAJOR == 8
    .cache = &cache
#endif
};



/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LVGL_VERSION_MAJOR >= 8
const lv_font_t font_tile_icons_20_raw = {
#else
lv_font_t font_tile_icons_20_raw = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 21,          /*The maximum line height required by the font*/
    .base_line = 3,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = -7,
    .underline_thickness = 1,
#endif
    .dsc = &font_dsc,          /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
#if LV_VERSION_CHECK(8, 2, 0) || LVGL_VERSION_MAJOR >= 9
    .fallback = NULL,
#endif
    .user_data = NULL,
};



#endif /*#if FONT_TILE_ICONS_20_RAW*/

