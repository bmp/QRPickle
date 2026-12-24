# AGENTS.md

Guidance for AI coding agents (Claude Code, GitHub Copilot) working in this repository. `CLAUDE.md` only imports this file.

## Project

QRPickle is ESP32 firmware for a ham-radio dashboard running on the "Cheap Yellow Display" (CYD: ESP32, 4MB flash, **no PSRAM**, ILI9341 320x240 + XPT2046 touch). Arduino framework (core 3.3 / ESP-IDF 5.5, pioarduino platform, exact pin in `platformio.ini`; since v0.3.0) on PlatformIO, UI in LVGL 9, plus an on-device web console served from LittleFS.

## Commands

```bash
pio run                        # build firmware (default env: cyd, CORE_DEBUG_LEVEL=1); core 3 setup: docs/DEVELOPMENT.md (Python <= 3.14, PlatformIO 6.2.0 also in pioarduino's penv, first build ~7 min)
pio run -e qrpickle-mini       # one edition (qrpickle-<id>; cyd alone is the default one): docs/features.toml [[edition]], scripts/gen_editions.py
pio run -e cyd-debug -t upload # verbose framework logs (level 4); never release (docs/DEBUGGING.md)
pio run -t buildfs             # build littlefs.bin from data/
pio run -t upload              # flash firmware over USB (needs device attached)
pio run -t uploadfs            # flash data/ (web UI, images) to LittleFS
pio device monitor             # serial log @ 115200
pio test -e native             # host-side unit tests (Unity): test_parsers, test_config, test_led, test_battery, test_status, test_system, test_units, test_setup_serial, test_boards, test_screenshot, test_home_hold, test_mdns, test_backup, test_brightness, test_editions, test_radar, test_filters, test_image_marker, test_web_data, test_power, test_trips
pio test -e native -f test_config    # run a single test folder
scripts/fuzz.sh [secs] [target]      # libFuzzer + ASan/UBSan on every parser of outside input (test/fuzz/; docs/TESTING.md)
python3 -I scripts/sanitize_tests.py # native unit tests under ASan/UBSan, built with clang
ruff check                     # Python lint (scripts/, tools/; config ruff.toml)
scripts/dev.sh all             # everything above in a container with CI's exact tools (docs/DEVELOPMENT.md)
scripts/check_format.sh        # clang-format on lines changed vs origin/main (config .clang-format)
scripts/dev.sh format          # apply CI's clang-format 19.1.7 to your changed lines (host clang-format differs)
```

Linters are pinned in CI: `pip install "clang-format==19.1.7" "ruff==0.16.10"` (use the same versions locally; set `CLANG_FORMAT` to that binary). Format only what you change: `git clang-format --binary "$CLANG_FORMAT" origin/main`; never reformat whole files. Generated files and library-template configs are in `.clang-format-ignore`.

Every build runs `extra_scripts` from `platformio.ini`. `scripts/release_copy.py` copies the built binaries into `release/` for convenience (other envs, e.g. `qrpickle-mini`, into `release/<env>/`; builds with extra flags are not copied). That folder is **gitignored**: published binaries come only from CI on GitHub Releases.

Build guards and tests:
- `scripts/check_secrets.py` (pre-build) fails the build on credential-like literals in `src/`, `include/` and `data/`, and on anything secret-looking in `.claude/settings.json`.
- `scripts/check_licenses.py` (pre-build, also standalone) fails the build when a library, platform version, font, image or file with a foreign copyright line isn't recorded in `THIRD_PARTY_NOTICES.md`, `assets/img/SOURCES.md` or `docs/pics/third-party/README.md`. It warns while image entries are UNCONFIRMED. It also checks `LICENSES/`: every component's licence text, copied from the component by `python3 -I scripts/gen_licenses.py` (a new library needs an entry there). Tests: `scripts/test_gen_licenses.py`.
- `scripts/gzip_data.py` (pre-build) builds the LittleFS image from a staged copy of `data/`: `scripts/console_bundle.py` turns the web console's sources in `data/www` into two files (`index.html` with the CSS and favicon inlined; `app.js` with every script, the console's data from `scripts/gen_console.py` and `boards.json`, made smaller by terser: build-only, pinned in `tools/minify/package-lock.json`, needs Node), then `www/*` is gzipped; the server sends the `.gz` files with `Content-Encoding: gzip`. Edit the plain files in `data/`; never commit `.gz`. Tests: `scripts/test_console_bundle.py`.
- `scripts/check_boards.py` (pre-build, also standalone) fails the build when `boards/boards.toml` breaks a rule (ids, required values, flash/input-only pins, pins used twice, statuses, sources, photos; identical LED and screen pins on every board, which start before detection) or a generated file is out of date (run `python3 -I scripts/gen_boards.py`). It also computes the pin-conflict table. Tests: `scripts/test_check_boards.py`.
- `scripts/check_flash_docs.py` (pre-build, also standalone) fails the build when the flash layout in README.md or docs/RELEASING.md differs from `partitions.csv` (run `python3 -I scripts/gen_flash_docs.py`). Tests: `scripts/test_flash_docs.py`.
- `scripts/check_features.py` (pre-build, also standalone) fails the build when README.md's feature section differs from `docs/features.toml` (run `python3 -I scripts/gen_features.py`). Tests: `scripts/test_features.py`.
- `scripts/check_tls_errors.py` (pre-build, also standalone) fails the build when the TLS error-code table in `docs/DEBUGGING.md` differs from mbedTLS's headers (run `python3 -I scripts/gen_tls_errors.py`). The firmware has no mbedTLS error texts (`CONFIG_MBEDTLS_ERROR_STRINGS=n`); show errors with `services::tls_error_text()`. Tests: `scripts/test_tls_errors.py`.
- `scripts/check_lvgl_usage.py` (pre-build, also standalone) fails the build when code uses an LVGL widget switched off in `include/lv_conf.h`, or an `LV_SYMBOL_*` missing from the icons-only font (`scripts/build_fonts.sh`). What is switched off: `docs/UI_GUIDE.md`.
- `scripts/check_fs_budget.py` (run by `gzip_data.py` on the staged image) fails the build when the LittleFS blocks don't fit: the web console in at most 14 blocks of 4 KB (`CONSOLE_MAX`), and 4 blocks free after the fixed costs and profiles in `src/services/profile_cap.h`. Tests: `scripts/test_check_fs_budget.py`.
- `scripts/check_size.py` (post-build) fails when less than `DRAM_MIN_HEAP` of `dram0_0_seg` (its length read from the framework's `memory.ld`) is left for the heap, or the image is over `FLASH_FAIL` of the OTA slot (read from `partitions.csv`).
- Native unit tests (host): `test/test_parsers` (SOTA cluster, APRS parsing, version compare, solarxml + fetch schedule, sun/grid, band rating model, HamAlert spot lines, GPS NMEA lines `src/hw/gps_nmea.h`) `test/test_config` (validation, profile names, the JSON field table) `test/test_led` (status LED colours and timings from `src/hw/led_pattern`) `test/test_battery` (v0.4 battery level: percent, icon, lowest, time left, charging, `src/hw/battery_model.h`) `test/test_status` (the status button's dot and the Status panel's rows, `src/ui/status_summary.h`) `test/test_system` (the System screen's box texts, `src/ui/system_text.h`) `test/test_units` (display units and local time, `src/core/units`), `test/test_setup_serial` (the Setup over USB line protocol, `src/services/setup_serial_proto`) `test/test_boards` (board selection rules, `src/hw/board_rules`) `test/test_screenshot` (the SD card screenshot's BMP header, names and order, `src/ui/screenshot_bmp.h`; the web console screenshot's stream, `src/ui/web_shot_stream.h`) `test/test_home_hold` (the home button's tap / 2 s hold with the contact-drop grace, `src/ui/home_hold.h`) `test/test_mdns` (the `qrpickle.local` responder's queries and answers, `src/services/mdns_proto.h`) `test/test_backup` (the encrypted backup's envelope and base64, `src/services/backup_format.h`) `test/test_brightness` (the auto-brightness curve from the light sensor's reading, `src/services/auto_brightness.h`) and `test/test_editions` (an edition without options, built as Mini with some forced off: `src/core/cycle_list.h` `built()`, `src/ui/page_built.h`) and `test/test_radar` (the APRS radar's positions, range steps and nearest tap, `src/ui/radar_model.h`) and `test/test_filters` (the list headers' filter choices and the one band table, `src/ui/filter_cycle.h`, `src/core/ham_bands.h`) and `test/test_image_marker` (the firmware image marker an upload is checked against before anything is written, `src/core/image_marker.h`; `scripts/image_marker.py` reads it back from `firmware.bin` after each build) and `test/test_web_data` (the web console's screen pages: page ids and the bounded JSON writer, `src/services/web_data_json.h`) and `test/test_power` (the power save levels' limits and the low-battery step-up, `src/services/power_policy.h`) and `test/test_trips` (trips from the SD movement trace: parsing, splitting at gaps, thinning and the drawing's fit, `src/services/gps_trips.h`). The native env compiles only the host-safe sources in `build_src_filter`; tests may `#include` other host-safe `.cpp` files directly. `test_filter` takes one pattern per line.
- `pio check -e cyd --severity=high --severity=medium` (cppcheck) must report no defects. CI (`.github/workflows/ci.yml`) runs all of the above, plus `ruff check` and `scripts/check_format.sh` (changed lines only).

## Single source of truth (every change, every release)

Each fact lives in one file; every other place is generated from it or only links to it. Never copy a fact into a second doc by hand.

| Fact | Source | Generated / checked by |
|---|---|---|
| Boards: pins, screens, touch, status (tested or not) | `boards/boards.toml` | `gen_boards.py` → `boards_gen.h`, `docs/BOARDS.md`, `boards.json`, README + HARDWARE tables; `check_boards.py` |
| Flash layout and install addresses | `partitions.csv` | `gen_flash_docs.py` → docs/INSTALL.md partition table and offsets, RELEASING offsets; `check_flash_docs.py` also checks every `0x… file.bin` in the docs; the installer reads the CSV |
| Downloads, background jobs, refreshes | `src/services/sources.h` | `gen_data_flow.py` → `docs/DATA_FLOW.md`; `check_data_flow.py` |
| Libraries, versions, licences | `THIRD_PARTY_NOTICES.md` (versions = `platformio.ini` pins) | `check_licenses.py` (names, licences, versions); the website's Credits page via `about_credits.py` and `make_pages_site.py` (the web console links to it). Other docs link to it, no own lists |
| Firmware version | `FW_VERSION` in `src/core/metadata.h` | CI checks the tag and the CHANGELOG section |
| Features (README section, website home list) | `docs/features.toml` | `gen_features.py` → README section; `make_pages_site.py` builds the home list from it; `check_features.py` |
| Settings | `config_json` field table | `/api/config` and profiles |

Rules:
- Prose names no generated fact (which board is tested, versions, addresses, sizes): link to the source or its generated doc.
- A new fact that more than one doc needs gets a source and a generator with a `--check` (pre-build + CI) before it is used twice.
- Comments and docs name the constant or config option (`STA_RETRY_FAST_MS`, `CONFIG_LWIP_SNTP_UPDATE_DELAY`), not its value. A value the user must read (screen text, manual) is generated from the constant or pinned to it with a `static_assert` or a test; counts of things that grow (screens, checks, boards) are never written down. A size the platform defines (linker segments, partitions, framework limits) is read from its own file when the build runs, never copied into a script or doc, so a framework update can't leave a stale figure behind. Before writing any number, read it from the code or measure it.

## Licensing (owner 2026-12-08)

- QRPickle stays **MIT**, "Copyright (c) 2026 Bharath M. Palavalli (VU3GLJ)". The options compared (GPLv3 with extra terms, dual licensing, EUPL, non-commercial, FSL/BSL) and the open items: `docs/TASKS.md`, "Licence review".
- Keep the relicensing option open: don't merge code from anyone else without an agreement that lets the owner relicense it.
- Every third-party file that ships (library, font, icon, image, copied code) needs a licence that allows redistribution, recorded in `THIRD_PARTY_NOTICES.md` or `assets/img/SOURCES.md`; credit alone isn't permission. Licence texts travel with the binaries.
- Anything used with the owner's personal permission (the BARC logo) is marked as such and must be removable by forks (`-DQRP_NO_CLUB_LOGO`).
- No outside pull requests are merged until there is a contributor agreement (`CONTRIBUTING.md`).
- A data service with use limits (Open-Meteo's free API: non-commercial only) says so where the user picks it (web console, SETUP, features.toml).

**Hardware features need device evidence before a release (owner 2026-12-24):** a change to a feature that reads hardware is released only after its own result was seen on the CYD (a GPS fix, not "GPS found"), with tests built from data recorded from the real part, and no open validation item in `docs/TASKS.md` (gate: `docs/RELEASING.md` step 1). A go-ahead that depends on a result is not a go-ahead until the result is shown.

Open work, owner checks and known gaps: `docs/TASKS.md` (the single tracker; don't add new TODO files).

Work in progress between agents (Claude Code, GitHub Copilot): `docs/private/plans/HANDOFF.md` (local, gitignored). Read it before starting; update it after each step, and before stopping at a usage limit, so the other agent can continue.

Current gaps (don't assume these work):
- `test/test_hw_led/` is an optional on-device sketch for checking the LED by eye; the automated LED test is `test/test_led`.

## Device checks and memory budgets

- `python3 -I tools/device_check.py --cycles 5` (run with PlatformIO's Python: `~/.platformio/penv/bin/python`) resets the CYD over USB N times and reports per boot: WiFi, NTP, watchdog resets and panics; with `--wifi` (`QRP_ADMIN_PW` set) it restarts it through `/api/system/reboot` instead and reads `/api/status` after each boot, no cable needed (the CYD in its box). It exits 0 on PASS. Expected result: 0 watchdog resets (30/30 boots after the 3.14 fix).
- Firmware over WiFi (no USB, e.g. while the CYD runs on the battery): `QRP_ADMIN_PW=... tools/ota_upload.sh [host] [env]` (host: `qrpickle.local` unless given) builds, uploads through `/api/system/update`, keeps the ELF in `release/elf/` and waits for the restart. Firmware only; `data/` goes through the web console.
- Screenshots: `pio run -e cyd-screens -t upload`, then `QRP_ADMIN_PW=... python3 -I tools/device_screens.py [--ip <host>] --out <dir> [--themes 0] [--pages 9] [--shots band_solar,...]` (tabs, menu, keyboard, splash via debug taps). Capture only new or changed screens (docs/UI_GUIDE.md). The `cyd-screens` build is short of heap: judge network behaviour on `cyd`.
- Opening the serial port can reset the board, and **DTR drives IO0 (BOOT): held 5 s at start it is the factory reset** (it erased the owner's settings once, 2026-12-04). In pyserial set `dtr = False` and `rts = False` *before* `open()` (`tools/serial_soak.py`), then pulse `rts` for a boot log; release both before closing. For a running board, `stty -F <port> -hupcl raw` then `cat`. The port may be `/dev/ttyUSB0` or `ttyUSB1`. Back up NVS first (`esptool read_flash 0x9000 0x5000`).
- **Crashes:** after a panic, `/api/status` has `crash.backtrace` (and `crash_steps`, the tasks' last breadcrumbs), recorded through Arduino's panic hook (`src/core/crashlog.cpp`; the `-Wl,--wrap=esp_panic_handler` flag in `platformio.ini` turns the hook on). Decode with `~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32-elf-addr2line -pfiaC -e <elf>` of that exact build, so copy `firmware.elf` of every build you flash to the gitignored `release/elf/`. The `cyd-screens` build has `POST /api/debug/panic` to check the record.
- `tools/dram_report.py <map>` lists the largest static DRAM users. Static DRAM (`dram0_0_seg`, read by `check_size.py` from the framework's `memory.ld`: docs/MEMORY.md) is separate from heap; PlatformIO's "RAM %" does not show it. Build a map with `PLATFORMIO_BUILD_FLAGS='-Wl,-Map,${BUILD_DIR}/firmware.map' pio run`.
- **Changes to `include/lv_conf.h` need `pio run -t clean`.** The `LV_CONF_PATH` include isn't dependency-tracked, so LVGL won't rebuild otherwise.
- LVGL's 48KB pool is heap-allocated at `lv_init()` (`LV_MEM_POOL_ALLOC`). Don't add large static buffers; allocate them at init.

## OTA

- Web uploads (`/api/system/update?target=firmware|filesystem`) and Cloud OTA both use the partition sizes.
- After a firmware update the **trial-boot guard** keeps the previous slot. A new image that doesn't reach 60s with WiFi within 3 boots is rolled back (`ota_manager.h`).
- Test builds can use `-DQRP_TEST_CRASH_AT_BOOT` (never release these).
- Cloud OTA reads `https://<owner>.github.io/<repo>/ota/<edition>/ota.json` (since v0.4, one channel per edition; version, notes, sha256, edition) and downloads `firmware.bin` from the same place. `ota/ota.json` stays the last layout A release (v0.3.9): v0.3 CYDs read it, and a v0.4 image would land on their old table (`make_pages_site.py`). GitHub's release download host is unreachable with this mbedTLS (review 2.9). The SHA-256 is mandatory, and since v0.2.2 TLS is verified against ISRG Root X1/X2 (`ota_ca_certs.h`, review 2.11). The automatic check starts 2 minutes after boot and retries every 10 minutes until it succeeds; manual checks run at once. Test builds can override the base URL with `-DQRP_OTA_BASE_URL=\"http://...\"` (used as is, without `<edition>/`: point it at the folder holding `ota.json`; also export it for `-t upload`, which rebuilds).
- `scripts/make_pages_site.py` builds the Pages site: Cloud OTA files, the ESP Web Tools installer and the QRPickle microsite (home with the screen tour `docs/pics/qrpickle-tour.gif` from `scripts/make_screens_gif.py`, the manual as one page via `build_manual.py --html-out`, the space feed page), all pages from `web-installer/layout.html` + `web-installer/pages/*.html`, in the web console's look (since v0.4: the console's `data/www/style.css` is copied as `console.css`, `site.css` adds only the site's parts; the ☰ menu is `MENU` in the script). `release.yml` runs it on each release; `pages.yml` rebuilds the site from the latest release's files when site or docs change on `main` (no version needed). Both also publish to quixotic.bharathpalavalli.com/QRPickle/. The installer offers the newest 5 releases from v0.2.0 on (`install/<version>/`, `versions.json`); CI downloads earlier releases' five images from their GitHub release assets. Releases v0.2.0 to v0.3.x share one flash layout (layout A); v0.4 on use layout B. The installer writes each version at the addresses of its own `partitions.bin` and offers each edition's firmware (`firmware.bin` = the default edition, `firmware-<id>.bin` the others); the site script refuses any other layout (`LAYOUTS`).

## Release process (important)

Work happens on a branch per release from `main` (`release/vX.Y.Z`), merged by pull request; personal notes stay in the gitignored `docs/private/` (never commit them, never rewrite history to hide files). Release notes are the `CHANGELOG.md` section for the version (`scripts/release_notes.py`); a change users must know about before or after updating (update order, files to upload, moved controls, behaviour that changes by itself, rollback effects) adds a line to the section's **Before you update** list in the same commit (rule: `docs/RELEASING.md` step 2). When a feature is added, changed or removed, edit `docs/features.toml` (it generates the README's **Features and Data Sources** section and the website's feature list) and the first-time setup guide (`docs/SETUP.md`) where settings, accounts or first-start steps change; new or changed screens also need their screenshots and the screen tour (checklist: `docs/RELEASING.md` step 1b). Releases happen **only** when a `v*` tag matching `FW_VERSION` (`src/core/metadata.h`) is pushed. CI checks the tag, runs the tests, builds, publishes `firmware.bin`, `firmware.bin.sha256` and `littlefs.bin` to the Release, and deploys GitHub Pages (`ota/`, `install/`). Pushing to `main` does not release; `ci.yml` checks pull requests and pushes to `main` (a branch push alone runs nothing: open its PR). Never push tags without explicit confirmation. Full procedure: `docs/RELEASING.md`.

## Architecture

**Boot and main loop** (`src/main.cpp`). `setup()` initialises, in order: LED, config (NVS), sensors, display, LVGL filesystem bridge, touch, WiFi, fonts, UI, web server. `loop()` is a cooperative poll on core 1. It calls each subsystem's `update()`, then `delay(5)`. `ui::display_update()` drives `lv_tick_inc` and `lv_timer_handler` from that loop.

**Threading model.** LVGL isn't thread-safe and only runs in `loop()`. Long or blocking network work runs in FreeRTOS tasks (APRS, HamAlert, Cloud OTA check/flash, the LED engine, xOTA resume), and POTA/SOTA fetches are started with `fetch_async()`. Results reach the UI through a **static manager + dirty-flag** pattern. Managers in `src/services/` (e.g. `PotaManager`) expose `get_*()`, `is_dirty()` and `clear_dirty()`, and screens poll them from LVGL timers. When several screens follow the same data, use a version counter instead of a dirty flag (`PropagationManager::get_view().version`). Never call `lv_*` from a background task.

**Memory constraints drive the design** (budgets and rules: `docs/MEMORY.md`). There is no PSRAM, and a TLS session (mbedTLS) needs ~40 KB in total, including two ~16.7 KB buffers from the byte-addressable (8-bit) heap, which fragments over time. Network fetches therefore:
- use `WiFiClientSecure::setInsecure()` (except Cloud OTA, which verifies certificates),
- stream-parse JSON element by element with ArduinoJson, or parse small bodies in one buffer,
- are serialised so that two TLS sessions never overlap (`NetLock`); HamAlert and APRS stay connected during downloads (their reconnects split the heap), and `tls_heap_ready()` postpones a download when memory is short,
- measure with `heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)` or `/api/status` → `mem`, never `ESP.getMaxAllocHeap()` (it counts 32-bit-only IRAM).

Out-of-memory panics during HTTPS fetches and OTA are a recurring bug class (see git log).

**Data flow:** `docs/DATA_FLOW.md` lists every download and background job (refresh, retry, task and stack, where the data is kept, which screens use it). Its table is generated from `src/services/sources.h` (`python3 -I scripts/gen_data_flow.py`) and `scripts/check_data_flow.py` fails the build when they disagree. Changing a download, task, list or screen visit means updating `sources.h` and the doc in the same commit.

**Network sessions:** wrap every DNS+connect or HTTP(S) request in `services::NetLock` (`net_lock.h`); one session at a time, which keeps TLS heap use and lookups serialised. `connect_host()` takes it already.

**DNS:** never call `WiFi.hostByName()` or `WiFiClient::connect(hostname, …)` from tasks. Arduino 2.0.17's implementation wasn't thread-safe and caused boot-time watchdog resets (review 3.14); keep using one way to connect on core 3 too. Use `services::connect_host()` (`src/services/net_connect.h`), which uses `getaddrinfo()`. After an abnormal reset, `[CRASHLOG]` lines at boot show each task's last breadcrumb (`src/core/crashlog.h`). When adding a network feature, check the heap: TLS needs byte-addressable memory, so use `heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)` (or `mem` in `/api/status`); `ESP.getMaxAllocHeap()` also counts 32-bit-only IRAM and overstates it. Don't start a TLS request while another is in flight.

**Layers:**
- `src/hw/`: board drivers (display, touch, BME280 sensor, RGB status LED). Since v0.3.2 every pin comes from the **board list**: `boards/boards.toml` → `scripts/gen_boards.py` → `src/hw/boards_gen.h` (+ `docs/BOARDS.md`, `data/www/boards.json`); `hw::board::select_at_boot()` (right after `config::load()`, before any board pin is driven) reads the screen's ID, probes touch chips when several boards fit and applies the host-tested rules in `board_rules` (setting `board` = `auto` | id | `<id>!`, NVS only). `display.cpp` starts the panel with the board's list (`display_init_seq.h`) and sends LVGL's pixels with `writePixels`; TFT_eSPI no longer draws. LED state meanings are documented in `docs/LEDColours.md`.
- **New hardware (owner rule 2026-12-04):** every part QRPickle adds (v0.4: GPS, RTC, battery monitor, SD card) is probed at boot, safely (no pin driven against a chip of the detected board: the pin-conflict table; a time limit), and listed in `hw/inventory` — the one source for the splash, System Info, `/api/board` and the board report — and every screen that uses it adapts when it is missing.
- `src/core/`: `metadata.h` (version and identity), `timekeeper`, and `lvgl_fs` (maps the LVGL filesystem to LittleFS so images (`data/img/*.bin`, uploaded logos) load at runtime).
- `src/config/`: a single `config::Config` struct persisted to NVS through `Preferences`. Read it with `config::get()`; mutate with `mutable_get()` then `save()`. **All credentials are entered at runtime** through the setup AP or web UI and stored in NVS, not compiled in: WiFi, the OpenWeather key, the APRS passcode and the HamAlert password. `config_validation` sanitises input. The weather service in use is `config::wx_source_in_use()` (OpenWeather without a key falls back to Open-Meteo); never test `wx_source` directly. `config_json` is the one JSON field table shared by `/api/config` and profiles: add a new setting there (and to the NVS table in `config.cpp`) and both pick it up. Profiles (`profile_manager`) hold every setting except the admin password, as JSON under `/profiles` in LittleFS; writing `littlefs.bin` erases them: the web console's filesystem upload keeps profiles and logos (it reads them first and writes them back, without the profiles' own secrets), a USB install or a direct `/api/system/update?target=filesystem` call doesn't (the web console also has backup/restore, without secrets). Release notes say so whenever `data/` changes (`docs/RELEASING.md`).
- `src/services/`: one manager per data source (weather, POTA, SOTA, DX cluster, HamAlert telnet, APRS-IS, propagation), plus wifi, web_server, OTA (manual upload), cloud_ota (GitHub pull) and display_manager (backlight, sleep, LDR auto-brightness).
- `src/ui/`: `ui.cpp` owns the persistent shell (status bar, sidebar, home button) and swaps page content into a single `view_container` via `ui_navigate_local(LocalPage)`. Each page lives in `screens/` with create/destroy lifecycle functions. The status bar has one status button (since v0.3.8); a new status item is a row in its Status panel (`status_panel.cpp`, `status_summary.h`), never another bar icon (docs/UI_GUIDE.md). Dashboard tiles live in `widgets/` and are sized by `WidgetSize`.

**Web console security.**
- Every route requires Digest auth: `REQUIRE_AUTH` for plain routes; `auth_gate` plus an `authorized()` check in the body/upload callback for POST bodies.
- Never return secrets from the API; send `*_set` flags instead.
- Parse JSON strings with `copy_str`/`copy_secret` (`src/services/json_copy.h`).
- Validate with `config::sanitize()`.
- Apply config changes on the main loop via `pending_config`.
- Test with `QRP_ADMIN_PW=… tools/web_security_check.sh` (`qrpickle.local`, or give the IP).

**Setup over USB.** The website's Set up over USB page (`web-installer/pages/setup.html`, `setup-usb.js`) sends settings as `QRPSETUP` lines over Web Serial; `services/setup_serial` reads them on the main loop and applies them through the web console's queue (`web_server_stage_config`). Protocol: `services/setup_serial_proto.h`. Never log the values.

**Web console.** `data/www` (`index.html`, `style.css`, `core.js` with the tested pure functions, `app.js`; bundled into `index.html` + `app.js` at build time) is served from LittleFS; its layout rules are in docs/UI_GUIDE.md (Web console), its settings come from `docs/settings.toml` (`scripts/gen_console.py`); there is an inline fallback page in `web_server.cpp` if the filesystem is missing. The REST endpoints (`/api/config`, `/api/profiles/*`, `/api/aprs/*`, `/api/system/update`, `/api/cloud_ota/*`) are registered in `web_server_init()`. Changes to `data/` require `pio run -t buildfs` / `uploadfs`; they don't go out with a firmware flash.

**Flash layout** (`partitions.csv`, the single source; generated table in docs/INSTALL.md): two OTA app slots (`app0`/`app1`) and a LittleFS partition. v0.4 uses layout B (larger slots, a smaller file system, NVS unchanged); moving a CYD from layout A takes one USB install, so any change to the table means that move for every deployed device. `check_size.py` reads the slot size from it.

## Assets

Generated assets are committed; regenerate them only when the sources change:
- `assets/img/*.png` → `src/ui/img/*.c` via `scripts/img_to_c.py` (one-colour pictures alpha only, `ALPHA_ONLY`) or `data/img/*.bin` (LVGL 9 RGB565A8) via `scripts/png_to_bin_lvgl9.py`. Filenames must end in `_WxH.png`. Icons are font glyphs where possible (2 bpp, theme colours; `build_fonts.sh`): no picture files.
- World map: `assets/map/ne_110m_land.geojson` (Natural Earth, public domain) → `src/ui/world_map_data.cpp` (1-bit 320 x 160 land mask) via `scripts/gen_world_map.py`; CI runs its `--check` and `scripts/test_world_map.py`.
- Fonts: `assets/fonts/*.ttf` → `src/ui/fonts/*_raw.c` via `scripts/build_fonts.sh`. This needs `lv_font_conv` and prompts interactively before overwriting. It prepends the OFL copyright header to each generated file. New third-party components go in `THIRD_PARTY_NOTICES.md` (the release zip ships it with the OFL texts).

See `docs/AssetGenerationPipeline.md` for details.

## Secrets

`src/config/secrets_default.h` is gitignored and not referenced by the code. Never commit real credentials.

`.claude/settings.json` is committed (shared permission rules) and must **never hold a secret**: no password, key, token or `user:password` in a rule; name the variable instead (`-u admin:$QRP_ADMIN_PW`). Personal rules and anything secret go in the gitignored `.claude/settings.local.json` or the environment. `check_secrets.py` enforces it. Keep log output that prints config values masked (see `config::log_summary()`).

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- When graphify-out/graph.json exists, use the graph before your first grep, search or source-file read for a codebase question, and put this rule in every subagent prompt that explores code. For a precise structural lookup, run a terse `file:line` command — `graphify def NAME`, `graphify callers NAME` / `graphify callees NAME` (add `--depth 3` for callers of callers), `graphify chain FROM TO`, `graphify importers FILE`, `graphify tests NAME`, or `graphify outline FILE`; `callers` already cross-checks with rg, so do not grep again to confirm. Use `graphify query "<question>"` for a broad question about how a feature spans files. Read raw files only for the lines these commands point to. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. When the answer is under a Markdown heading, `graphify section "<heading>"` prints that section's text, so the .md need not be opened. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
- graphify-out/ is gitignored: build it locally with `graphify update .`; if `graphify` is not installed, search the code directly.
- The graph misses namespace-qualified calls to inline header functions (`location_source::resolve(c)`): for "who calls X" use `graphify callers` (it lists rg hits the graph lacks), not query/path/explain.
