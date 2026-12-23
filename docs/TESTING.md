# Testing

What is tested where, and what isn't (audit 2026-11-04). CI (`.github/workflows/ci.yml`) runs
everything in the first table on every push and pull request.

## Automated (host, CI)

| Test | Covers | Run |
|---|---|---|
| `test/test_parsers` (Unity, native) | SOTA cluster, APRS, HamAlert and solar parsers; version compare; solar fetch schedule and manual refresh limit; grid/sun; band ratings; satellite feed parsing, passes and alerts; feed retry backoff; custom logo header check; DX status line and row columns | `pio test -e native -f test_parsers` |
| `test/test_config` | Config validation (`sanitize`), profile names, the JSON field table (round trips, secrets masked, `_tail`, `_clear`), cycling settings and order, satellite settings, the profile cap (`profile_cap.h`) | `pio test -e native -f test_config` |
| `test/test_led` | Status LED colours and timings, the setup-hotspot amber | `pio test -e native -f test_led` |
| `scripts/test_source_tables.py` | Every setting in both the NVS and the JSON table, NVS keys (unique, at most 15 characters); every theme defines every base colour | `python3 -m unittest scripts/test_source_tables.py` |
| `test/js/logo_test.mjs`, `scripts/test_png_to_bin_lvgl9.py` | The web console's logo converter and the Python image converter (same bytes, same rounding, LittleFS blocks) | `node test/js/logo_test.mjs` |
| `test/js/install_plan_test.mjs`, `scripts/test_make_pages_site.py` | Installer modes and addresses, overlap/size/protected-area checks, the erase question in every manifest; the site builder's offsets, manifests and sizes | `node test/js/install_plan_test.mjs` |
| `test/js/busy_retry_test.mjs`, `test/js/busy_reload_test.mjs` | The web console while the CYD refuses requests during a download (503): its requests ask again, and a refused script or stylesheet reloads the page (at most 5 times in a row) | `node test/js/busy_retry_test.mjs`, `node test/js/busy_reload_test.mjs` |
| `tools/space_feed/test_build_feed.py` | Feed builder: categories, ARISS parsing, the source list (validation, fallbacks, credit, own events) | `python3 -m unittest discover -s tools/space_feed` |
| Build guards (pre/post-build scripts) | Secrets in sources, licences, LVGL widgets/symbols, static DRAM and image size | `pio run -e cyd` |
| `pio check`, `ruff`, `scripts/check_format.sh` | cppcheck (high/medium), Python lint, C/C++ format of changed lines | see AGENTS.md |

## Host: fuzzing and sanitizers

Both use clang and need `pio test -e native` run once (Unity, ArduinoJson). In CI: the sanitizer tests are
a job in `ci.yml` (every pull request and `main`); `fuzz.yml` fuzzes 30 s per target on pull requests that
touch a parser or `test/fuzz/`, 10 min per target every Monday (keeping the grown corpus), and any length
by hand (Actions → Fuzz parsers → Run workflow). A finding fails the run and is kept as the
`fuzz-findings` artifact.

| Tool | Covers | Run |
|---|---|---|
| `scripts/fuzz.sh` (libFuzzer + AddressSanitizer + UBSan; targets `test/fuzz/fuzz_*.cpp`, seeds `test/fuzz/seeds/`) | Everything that reads outside input, fed random and mutated bytes: SOTA cluster, HamAlert (lines and JSON), APRS-IS fields, PSK Reporter lines, solar XML, the satellite feed, Set up over USB sessions, mDNS packets, GPS NMEA bytes, backup restore (base64, envelope), settings JSON (`from_json`, `sanitize`, secrets), version strings | `scripts/fuzz.sh [seconds per target] [target ...]`; findings: `.pio/fuzz/<target>/crash-*`, replay with `.pio/fuzz/<target>/fuzz <file>` |
| `scripts/sanitize_tests.py` | The native unit tests built with AddressSanitizer + UBSan (suites and sources read from `[env:native]`; the host gcc's sanitizer runtime isn't needed) | `python3 -I scripts/sanitize_tests.py [suite ...]` |

A new parser of outside input gets a `test/fuzz/fuzz_<name>.cpp` (copy one; `fuzz_util.h` gives exact-size copies of the input so a read past the end is caught) and a seed or two.

## On a device (tools, run by hand)

| Tool | Covers |
|---|---|
| `tools/web_security_check.sh` | Digest auth on every route (incl. logos), secrets never returned, tails at most 2 characters, bad JSON and path traversal |
| `tools/webui_e2e/device_test.mjs` | The web console in Chromium: admin password, profiles (and their cap), backup/restore (no secrets, no tails, logos section) |
| `tools/device_check.py` | Repeated resets: WiFi, NTP, watchdog resets, panics (over USB, or `--wifi` through the web API) |
| `tools/device_screens.py` | Screenshots of every page, tab and theme (screenshot build); the corner rule (docs/UI_GUIDE.md) |
| `tools/serial_soak.py`, `/api/status` `mem` | Long runs, heap and LVGL pool, crash backtraces |
| `tools/cycle_run.sh <minutes>` | Every screen and tab cycling can show every 10 s with `/api/status` every 2 s (the xOTA crash's trigger), serial logged when a USB port is there (otherwise the crash record from `/api/status`); restarts, aborts, download results (`[Mem] job` lines). The workload for judging memory changes (docs/MEMORY.md rule 13) |
| `-DQRP_TEST_NETLOCK_HOLD` build (`-DQRP_TEST_NETLOCK_HOLD_S=200` for the lock watch) | A task holds NetLock for 45 s at 2 minutes while weather is due: the main loop must not wait (30 s loop watchdog). Before the fix: reset reason 6; after: "Network busy", weather retries 30 s later. With 200 s: a warning at 60 s, a restart at 181 s, `mem.netlock_restart` names the task. **Never release it** |
| Stress build (`PLATFORMIO_BUILD_FLAGS=-DQRP_STRESS`) + `cycle_run.sh 60` | Downloads 10-20x as often: weather every 3 min, satellite feed every 15, solar and the update check every 10, an APRS-IS reconnect every 10 (`main.cpp`). Crashes and heap splitting show within an hour. **Never release it**; finish with an hour on the real build |

## Bug classes from the history and their cover

| Class (commits mentioning it) | Covered by | Gap |
|---|---|---|
| Out of memory, heap (21) | `/api/status` `mem`, check_size, device runs | No automated heap regression test; measured by hand per change (docs/MEMORY.md) |
| DNS / thread safety (7), network wedge | `connect_host()` by design; device runs | The wedge (no DNS while "connected", 2026-11-04) has no detector yet (docs/TASKS.md) |
| NetLock (10) | `test_lock_watch_*` (lock watch); device runs | The lock itself is FreeRTOS-bound (the quiet window was removed in v0.3.0) |
| Watchdog (11) | `device_check.py` | Manual |
| Config validation (22) | `test_config`, `test_source_tables.py` | - |
| Parsers (10) | `test_parsers` | - |
| Site and installer (39) | install/site tests, Pages build in CI | ESP Web Tools itself (third party) |
| Web security (many) | `web_security_check.sh` | Manual (needs a device) |
| LVGL / themes (17 / 9) | LVGL guard, theme table test, screenshots | Visual checks stay manual |
| LED (43) | `test_led` | - |
