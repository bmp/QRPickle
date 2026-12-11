# Asset Generation Pipeline

To display clean textual content on the 320x240 screen without vector aliasing artifacts, the system maps anti-aliased font bitmaps pre-rendered from `.ttf` vector files.

## The Conversion Engine Pipeline
Typography assets are generated using the node-backed engine workspace or the standalone offline command wrapper **`lv_font_conv`**. This module compiles vector layout curves into optimized horizontal subpixel bitmasks.

## Compilation Parameters Layout
To introduce or modify custom typography classes, execute the generation call matching these parameters:

`scripts/build_fonts.sh` runs these for every font (and prepends the OFL header); run it instead of
calling `lv_font_conv` by hand:

```bash
# Text fonts: ASCII plus the Latin-1 letters (U+00C0-00FF) for accented names from downloads
lv_font_conv --no-compress --no-prefilter --bpp 4 --size 14 --font assets/fonts/AtkinsonHyperlegible-Regular.ttf \
    -r 0x20-0x7F,0xC0-0xFF --format lvgl --lv-include lvgl.h -o src/ui/fonts/font_atkinson_14_raw.c

# JetBrains Mono 24 shows numbers only: ASCII plus the degree sign
lv_font_conv --no-compress --no-prefilter --bpp 4 --size 24 --font assets/fonts/JetBrainsMono-Bold.ttf \
    -r 0x20-0x7F,0xB0 --format lvgl --lv-include lvgl.h -o src/ui/fonts/font_jetbrains_24_raw.c
```

## Explanatory Flag Matrix
* `--font`: Specifies the incoming TrueType source tracking container path.
* `-r 0x20-0x7F,0xC0-0xFF`: the glyph ranges. Each range costs flash (the Latin-1 letters added ~20 KB
  for five fonts in v0.3.1). The icons, and the degree sign `°` in the 10 and 14 px fonts, come from the fallback symbol fonts; JetBrains Mono 24 has its own `°` (0xB0), drawn full size beside the number.
* `--size`: Set height parameters matched in vertical screen pixels.
* `--bpp 4`: Sets the anti-aliasing bit depth level to 4 bits per pixel, creating smooth text elements without generating oversized files.

---

## PlatformIO Deployment Integration Workflow

Once assets are generated using the toolchains, apply these PlatformIO orchestration workflows from your project terminal console to deploy them to the device:

### Python Scripts

A few assets are converted to C files to ensure quick load before LittleFS is loaded, whereas the rest are converted to bin files to help with saving space in the main partition for complex logic. The two files are `img_to_c.py` and `png_to_bin_lvgl9.py` respectively.

**Images in LittleFS take whole 4 KB blocks.** Each `.bin` is uncompressed (12-byte header + 3 bytes
per pixel), so a file just over 4,096 B takes two blocks: the 40x40 weather icons (4,812 B) used 144 KB
of the filesystem, and at 36x36 (3,900 B) still 72 KB. 36x36 is the largest square that fits one
block. Since v0.3.8 the icons are font glyphs instead (2 bits per pixel, in the theme's colours:
`scripts/build_fonts.sh`, `src/ui/wx_glyph.h`), and `data/img/` is empty; the converter stays for logos and
new pictures. A one-colour picture built into the firmware can be stored alpha only (`img_to_c.py`,
`ALPHA_ONLY`: 1 byte per pixel instead of 3, drawn in the theme's colour). The converter reports the blocks of every image and warns when a slightly smaller size would
save one:

```bash
python3 scripts/png_to_bin_lvgl9.py -f picture_36x36.png        # size from the name
python3 scripts/png_to_bin_lvgl9.py -f logo.png --fit 60x60     # scale into a box, keep the shape
python3 scripts/png_to_bin_lvgl9.py --report                    # blocks used by data/img/*.bin
```

`--all` converts `assets/img/*.png` into `data/img/`, skipping images built into the firmware
(those with a C file in `src/ui/img/`).

### Compile and Flash Software Layout Logic
Compiles the structural source files (`.cpp`) and asset arrays (`.c`), uploading the firmware payload to application flash space:
```bash
pio run -t upload
```

### Compile and Push Filesystem Images
Formats the local `data/` folder directory tree into a flat binary image using `mklittlefs`, uploading it directly to the storage partition:
```bash
pio run -t uploadfs
```

### Launch Unified Audit Monitoring Console
Executes flash injection operations and hooks the system runtime log monitor stream inside a single terminal sequence loop:
```bash
pio run -t upload -t monitor
```

## Licences for new assets

`scripts/check_licenses.py` runs on every build and fails if a new asset isn't recorded:
- **Fonts:** add the TTF's licence text to `assets/fonts/` and a row to `THIRD_PARTY_NOTICES.md` (with the TTF filename). `scripts/build_fonts.sh` adds the copyright/OFL header to each generated `src/ui/fonts/*_raw.c`.
- **Images:** add every new `assets/img/*.png` to `assets/img/SOURCES.md` with its source and licence.
