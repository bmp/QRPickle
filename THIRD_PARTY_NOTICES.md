# Third-Party Notices

QRPickle's own code is MIT-licensed (see [`License`](License)). The firmware and documentation also contain the components below, each under its own licence.

## In the firmware

| Component | Licence | Copyright / source | Licence text |
|---|---|---|---|
| Atkinson Hyperlegible font (AtkinsonHyperlegible-Regular.ttf, converted to `src/ui/fonts/font_atkinson_*_raw.c`) | SIL OFL 1.1 | © 2020 Braille Institute of America, Inc. | [`assets/fonts/OFL-AtkinsonHyperlegible.txt`](assets/fonts/OFL-AtkinsonHyperlegible.txt) |
| JetBrains Mono font (JetBrainsMono-Bold.ttf, converted to `src/ui/fonts/font_jetbrains_*_raw.c`) | SIL OFL 1.1 | © 2020 The JetBrains Mono Project Authors | [`assets/fonts/OFL-JetBrainsMono.txt`](assets/fonts/OFL-JetBrainsMono.txt) |
| Font Awesome 5 Free symbols: 18 icons in `src/ui/fonts/font_symbols_*_raw.c` and the weather tile's globe and microchip in `src/ui/fonts/font_tile_icons_20_raw.c`, converted from `assets/fonts/FontAwesome5-Solid+Brands+Regular.woff` (from LVGL v8.3.11 `scripts/built_in_font/`) | SIL OFL 1.1 | © Fonticons, Inc. | [`assets/fonts/OFL-LVGL-builtin.txt`](assets/fonts/OFL-LVGL-builtin.txt) |
| Solar-terrestrial data (fetched at run time, not redistributed) | Free use; credit requested | HAMQSL.com, Paul L Herrman, N0NBH | [hamqsl.com/solar.html](https://www.hamqsl.com/solar.html); credited in About and the band screen's guide |
| Weather data from Open-Meteo (fetched at run time, not redistributed; v0.3.5) | CC BY 4.0; the free API is for non-commercial use only: devices sold or used commercially use OpenWeather (the owner's key) instead | Open-Meteo.com | [open-meteo.com/en/licence](https://open-meteo.com/en/licence); credited on the Weather ONLINE line, in About and the web console |
| PSKReporter reception data (fetched at run time for the station's own callsign, not redistributed; v0.3.5) | Free use; at most one query per 5 minutes requested | PSKReporter, Philip Gladstone, N1DQ | [pskreporter.info/pskdev.html](https://pskreporter.info/pskdev.html); credited on the PSK screen, in About and the web console |
| Natural Earth 1:110m land polygons (`assets/map/ne_110m_land.geojson`), turned into the world map's land mask `src/ui/world_map_data.cpp` by `scripts/gen_world_map.py` (v0.3.6) | Public domain | [naturalearthdata.com](https://www.naturalearthdata.com), via [nvkelso/natural-earth-vector](https://github.com/nvkelso/natural-earth-vector) | [naturalearthdata.com/about/terms-of-use](https://www.naturalearthdata.com/about/terms-of-use/) |
| Weather Icons font (`assets/fonts/WeatherIcons-Regular.ttf`): 16 condition icons converted to `src/ui/fonts/font_weather_28_raw.c` | SIL OFL 1.1 | © 2015 Erik Flowers, Lukas Bischoff (v1 art), [erikflowers/weather-icons](https://github.com/erikflowers/weather-icons) | [`assets/fonts/OFL-WeatherIcons.txt`](assets/fonts/OFL-WeatherIcons.txt) |
| International amateur radio symbol (splash screen; web console favicon `data/www/favicon.svg`) | Public domain | Denelson83, [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:International_amateur_radio_symbol.svg) | [`assets/img/SOURCES.md`](assets/img/SOURCES.md) |
| Bangalore Amateur Radio Club (VU2ARC) logo (splash screen) | Not MIT; used with the club's permission, given to the QRPickle owner only: forks and resellers must leave it out (`-DQRP_NO_CLUB_LOGO`) | © Bangalore Amateur Radio Club, [barc.in](https://www.barc.in/) | [`assets/img/SOURCES.md`](assets/img/SOURCES.md) |
| LVGL 9.6; also its ILI9341, ST7789 and ST7796 start-up lists in `src/hw/display_init_seq.h` | MIT | © LVGL Kft, [lvgl/lvgl](https://github.com/lvgl/lvgl) | [`LICENSES/`](LICENSES/README.md) |
| qrcodegen (QR code generator) inside LVGL (`src/libs/qrcode/`): encodes the board report code on the CYD | MIT | © Project Nayuki, [nayuki.io](https://www.nayuki.io/page/qr-code-generator-library) | [`LICENSES/qrcodegen-MIT.txt`](LICENSES/qrcodegen-MIT.txt) |
| TFT_eSPI 2.5: its ILI9341_2 start-up sequence for CYD panel clones in `src/hw/display_init_seq.h` (the library itself no longer draws the screen from v0.3.2) | FreeBSD (BSD-2-Clause) for Bodmer's own code, MIT for its Adafruit_ILI9341 origins (the library's `license.txt`; library.json says MIT for the whole): both apply | © 2023 Bodmer; Adafruit Industries (Limor Fried), [Bodmer/TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) | [`LICENSES/TFT_eSPI.txt`](LICENSES/TFT_eSPI.txt) |
| ArduinoJson 7 | MIT | © Benoît Blanchon, [arduinojson.org](https://arduinojson.org) | [`LICENSES/`](LICENSES/README.md) |
| ESPAsyncWebServer 3.12, AsyncTCP 3.5 | LGPL-3.0 | [ESP32Async](https://github.com/ESP32Async) | [`LICENSES/`](LICENSES/README.md) (with GPL-3.0 and the source offer); QRPickle's full source is public, so the firmware can be relinked with modified versions |
| Adafruit BME280 Library | BSD | © Adafruit Industries | [`LICENSES/`](LICENSES/README.md) |
| Adafruit Unified Sensor | Apache-2.0 | © Adafruit Industries | [`LICENSES/`](LICENSES/README.md) |
| Adafruit BusIO | MIT | © Adafruit Industries | [`LICENSES/`](LICENSES/README.md) |
| XPT2046_Touchscreen | MIT-style | © 2015 Paul Stoffregen | [`LICENSES/`](LICENSES/README.md) |
| Sgp4 (Hopperpop) 1.0.3, satellite passes | MIT | © 2016 Hopperpop; SGP4 code from "Fundamentals of Astrodynamics and Applications" by David Vallado (freely distributed) | [`LICENSES/`](LICENSES/README.md) |
| Space feed data (fetched at run time) | CC BY-SA 4.0 (SatNOGS DB); CelesTrak and ARISS credited | SatNOGS, CelesTrak, ARISS | built by `tools/space_feed/build_feed.py`; credited in About |
| Arduino-ESP32 core 3.3.13 (platform `https://github.com/pioarduino/platform-espressif32/releases/download/55.03.313/platform-espressif32.zip`) | LGPL-2.1 | © Espressif Systems and contributors, [espressif/arduino-esp32](https://github.com/espressif/arduino-esp32) | [`LICENSES/Arduino-ESP32-LGPL-2.1.txt`](LICENSES/Arduino-ESP32-LGPL-2.1.txt) (with the source offer in [`LICENSES/`](LICENSES/README.md)) |
| pioarduino platform-espressif32 55.03.313 (build platform) | Apache-2.0 | © pioarduino and contributors, [pioarduino/platform-espressif32](https://github.com/pioarduino/platform-espressif32) | build tool only, not in the firmware |
| ESP-IDF 5.5 (incl. FreeRTOS, lwIP, mbedTLS 3) | Apache-2.0 (FreeRTOS: MIT, lwIP: BSD) | © Espressif Systems and the respective authors, [espressif/esp-idf](https://github.com/espressif/esp-idf) | [`LICENSES/`](LICENSES/README.md): ESP-IDF, FreeRTOS, lwIP, mbedTLS |
| littlefs file system in esp_littlefs (the files partition; ESP-IDF component `joltwallet/littlefs`, fetched by the build) | littlefs: BSD-3-Clause; esp_littlefs: MIT | © 2022 The littlefs authors, © 2017 Arm Limited; © 2020 Brian Pugh, [joltwallet/esp_littlefs](https://github.com/joltwallet/esp_littlefs) | [`LICENSES/littlefs-BSD-3-Clause.txt`](LICENSES/littlefs-BSD-3-Clause.txt), [`LICENSES/esp_littlefs-MIT.txt`](LICENSES/esp_littlefs-MIT.txt) |
| newlib C library and the GCC runtime libraries (libgcc, libstdc++) from the Xtensa toolchain | newlib: BSD-style and similar per file; GCC runtime: GPL-3.0 with the GCC Runtime Library Exception (no conditions on the firmware) | © Red Hat, the Free Software Foundation and the respective authors, [espressif/crosstool-NG](https://github.com/espressif/crosstool-NG) | [`LICENSES/newlib.txt`](LICENSES/newlib.txt), [`LICENSES/GCC-Runtime-Exception.txt`](LICENSES/GCC-Runtime-Exception.txt) |

Board pin data in `boards/boards.toml` (screen, touch and LED pins of each CYD model) comes from the boards'
published definitions, listed per board in [`docs/BOARDS.md`](docs/BOARDS.md); pin numbers are facts, no code is
copied. Board photos in `boards/img/` are the owner's own or contributed with permission ([`boards/img/README.md`](boards/img/README.md)).

The libraries are fetched by PlatformIO at the versions pinned in `platformio.ini`. Their licence texts are copied into [`LICENSES/`](LICENSES/README.md) by `scripts/gen_licenses.py` (checked on every build); the release zip and the website ([licenses/](https://bmp.github.io/QRPickle/licenses/)) carry them. Image assets and their sources are listed in [`assets/img/SOURCES.md`](assets/img/SOURCES.md).

`scripts/check_licenses.py` runs on every build and in CI. It fails when a library, font, platform version, image or file with a foreign copyright line is added without being recorded here (or in the image manifests).

## In the documentation only

| Component | Licence | Copyright / source |
|---|---|---|
| CYD pinout image (`docs/pics/third-party/`) | CC BY-NC-ND 4.0 (not MIT) | © Renzo Mischianti, [mischianti.org](https://mischianti.org/esp32-2432s028-cheap-yellow-display-high-resolution-pinout-datasheet-schema-and-specs/). Unmodified; see [`docs/pics/third-party/README.md`](docs/pics/third-party/README.md). |

## Hardware validation tools (not in the firmware)

| Component | Licence | Copyright / source |
|---|---|---|
| Wokwi chip API header (`hardware/v0.4/wokwi/chips/wokwi-api.h`, from [wokwi/inverter-chip](https://github.com/wokwi/inverter-chip)) | MIT | © 2022 Uri Shaked |

## Web installer page

The GitHub Pages installer loads [ESP Web Tools](https://github.com/esphome/esp-web-tools) (Apache-2.0) from a CDN; it is not bundled.
