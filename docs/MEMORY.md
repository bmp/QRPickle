# Memory: Budgets and Rules

The CYD's ESP32 has about 300 KB of internal RAM and **no PSRAM**. Most crashes and failed HTTPS
fetches in QRPickle's history were memory problems, so every feature has to fit the budget below
and follow the rules at the end. Measured on a CYD with v0.2.4 on 2026-10-10.

## Where the memory is

```
 static DRAM (dram0_0_seg, 180,736 B)        heap (what's left, in regions)
 ┌──────────────────────────┬─────────────┐  ┌──────────────────────────────┐
 │ .data/.bss: ~69 KB       │ heap region │  │ 0x3FFE4350: ~111 KB, empty   │
 │ (globals, static buffers,│ ~112 KB:    │  │ at boot; WiFi, lwIP, tasks,  │
 │  display draw buffer)    │ LVGL's 48KB │  │ TLS, web server live here    │
 │                          │ pool + rest │  ├──────────────────────────────┤
 └──────────────────────────┴─────────────┘  │ smaller regions (5-25 KB)    │
                                             └──────────────────────────────┘
```

Figures: core 3's `memory.ld` and the Portable build's ELF, 2026-12-22. Every build prints the current ones.

- **Static DRAM** holds globals. Anything added here is taken from the heap region next to it, where
  LVGL's pool lives. `scripts/check_size.py` reads `dram0_0_seg`'s length from the framework's
  `memory.ld` and fails the build when less than `DRAM_MIN_HEAP` of it is left for the heap (the
  limit core 2's guard gave, kept when core 3's segment grew).
- **The heap** is split into regions; a block can't span two. The big one (~111 KB) starts empty
  and is shared by everything allocated at run time.
- **8-bit vs 32-bit heap.** Part of the internal RAM (IRAM) is heap that only allows 32-bit access.
  TLS buffers, strings and most data need byte access (`MALLOC_CAP_8BIT`). `ESP.getFreeHeap()` and
  `ESP.getMaxAllocHeap()` include the IRAM part and overstate what is usable: logs in v0.2.3 showed
  a "largest block 40948 B" that was an IRAM region, while the usable largest block was ~18 KB.
  Use `heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)`.

## Budget

| User | Size | Where | Notes |
|------|------|-------|-------|
| LVGL pool (`LV_MEM_SIZE`) | 48 KB (64 until v0.2.7) | heap, once at `lv_init()` | page peaks (v0.2.8): Weather 39.3, Settings 36.8, Band 36.1, APRS 33.9, xOTA 32.9 KB; the splash preview adds ~9 KB, peak ~12.6 KB (two boxes, up to 30 labels since 2026-12-14; measured on the dashboard: 26.8 -> 35.8 KB, max 39.4 of 43.9 KB); `SPLASH_LVGL_NEED` 16 KB covers it (it opens the dashboard under it on a heavy page) |
| Web console screenshot (v0.4) | 2 x 1,280 B while one is taken | inside the pool | two bands of 2 rows (`ui/web_shot.h`), taken at the start and freed at the end (or 8 s after the browser stops reading); none from the 8-bit heap. No room in the pool: the screenshot is refused |
| LVGL image cache (`LV_CACHE_DEF_SIZE`) | up to 16 KB | inside the pool | decoded icons from LittleFS; 32 KB ran the pool out (crash) |
| LVGL layer buffer (`LV_DRAW_LAYER_SIMPLE_BUF_SIZE`) | 8 KB chunks | inside the pool | only for objects drawn through a layer (object opacity, transforms, and `clip_corner`, which the default theme gives message boxes: `msg_box::open()` turns it off, a dialog drew ~9 KB over its page before, enough to run the pool out over Band Conditions, 2026-12-08) |
| Display draw buffer | 6.4 KB | static | one `320 x 10` RGB565 strip (the flush is blocking, so a second buffer would never be used) |
| TLS session (mbedTLS) | ~40 KB in total | heap | two ~16.7 KB buffers plus contexts; certificate checks add more |
| Task stacks | 2-12 KB each | heap | sized from measurements; current sizes per job in `docs/DATA_FLOW.md` (generated from `src/services/sources.h`); AsyncTCP 6 KB, loopTask 8 KB, LED 2 KB, lwIP 3 KB, timer 2.5 KB |
| WiFi, lwIP, web server | varies | heap | buffers come and go with traffic |
| Satellites (`space_manager`) | ~3.3 KB static; ~15 KB while passes are computed | static, heap | the feed (~13 KB) lives in LittleFS (`/space.json`), read one object at a time |

Measured after 2 minutes of normal running in v0.2.4: about 98 KB free, the largest 8-bit block
swinging between 19 and 35 KB, the lowest free heap since boot 0.1-1.8 KB, and the Cloud OTA check
failing for memory. In v0.2.5 (tasks parked, stacks sized from measurements): about 114 KB free,
the largest block a steady 45 KB, the lowest since boot 4.4 KB, and the check passing 6 of 6
(2026-10-11).

Stack use: `/api/status` → `mem.stack_free` reports the bytes each task never used (lowest seen).
Size every stack from it with ~1.5 KB to spare. The current sizes of the download and connection
tasks are in the jobs table of `docs/DATA_FLOW.md`, which the build checks against the code.

## Rules

1. **No large static buffers.** Static DRAM is nearly full and takes from the heap region beside
   it. Allocate at init instead (the LVGL pool does).
2. **Long-lived tasks are created once and parked, never deleted** (HamAlert, APRS: on `stop()`
   they close the socket and wait; `start()` wakes them). Deleting and re-creating them moved their
   stacks around the heap on every stop. **Size every stack from `mem.stack_free`** with
   ~1.5-2 KB to spare, and add new tasks to `mem_stats` (`watch_stack` or `note_stack`).
3. **Allocate long-lived memory early, once.** Every allocation made at run time, and every task
   that is stopped and restarted, can land somewhere new and split the big region. Prefer one
   buffer kept for the device's lifetime over repeated allocate/free. Exception (v0.3.0): the POTA,
   SOTA lists (3.4 KB each) are freed when no screen shows them and cycling doesn't come back to them
   (`services/list_release.h`): with DX's they held ~11 KB for good once opened. Since v0.3.7 the DX list
   (3.8 KB) is a static array in RTC slow memory (8 KB beside the heap; crash log, solar cache and stuck-task
   name use ~0.3 KB, the ULP reserve 0.5 KB), so it costs no heap and is kept between visits. The POTA and
   SOTA lists are allocated only while no download runs (`net_lock_busy()`), so they don't land in
   the middle of a TLS session's space; the DX list is allocated when its page opens.
4. **The main loop never waits for NetLock** (`NetLock lock(0)`, retry later): a task download can
   hold it for 20 s or more, and the loop watchdog fires at 30 s (weather reset the board this way,
   2026-11-06).
4a. **One network session at a time:** `services::NetLock` (`net_lock.h`) around every connect or
   HTTP(S) request. Two TLS sessions never fit together.
5. **HamAlert and APRS stay connected during downloads** (since v0.2.8). Stopping them for each
   TLS session and reconnecting afterwards put their new socket buffers (1,436 B each plus lwIP
   records) in the middle of the space TLS had just freed, which split the largest block every
   time. The quiet window that did this (`services::quiet`) was removed in v0.3.0; xOTA had kept
   waiting for it and never loaded POTA when opened by hand (v0.2.8 bug).
6. **Check the 8-bit heap**, not `ESP.getMaxAllocHeap()` (above). Log the largest 8-bit block when a
   TLS request fails.
7. **Don't start heavy work in the first seconds after boot.** WiFi, NTP, the solar fetch and the
   telnet connects already crowd them. The automatic Cloud OTA check starts 2 minutes after boot
   and retries every 10 minutes until it succeeds.
8. **LVGL:** fade with `bg_opa`/`text_opa`, not object opacity on objects with children (that
   renders through a layer buffer). Show only the open tab's objects (`lv_obj_clean` on tab
   change). Keep the number of distinct images on a page small (the image cache is 16 KB).
9. **Measure before and after** a change that adds memory (below). The LVGL pool is sized from
   the highest page peak + 25 % + allocator overhead; a new or heavier page needs a new
   measurement (`mem.lvgl_page_peak`), and if it passes ~44 KB the pool must grow.
10. **Bulky data goes to LittleFS, not RAM.** Holding the satellite feed in RAM (10 KB) was enough
    to make the Cloud OTA certificate check fail on every boot (2026-10-12, A/B tested). Stream
    downloads to a file and keep only what screens show; read the rest on demand.
11. **Verify TLS certificates outside the handshake** when the chain needs RSA-4096 checks (Let's
   Encrypt's roots): inside it, the two 16 KB TLS buffers, the parsed CA bundle and the signature
   checks don't fit together and mbedTLS reports a failed signature, not "out of memory"
   (`services::TwoStepTlsClient`, Cloud OTA, 2026-11-04).
12. **The web server refuses rather than crashes when memory is low:** a middleware refuses the request
   when the 8-bit heap has less than 12 KB free or no 6 KB block, twice that while a
   download holds NetLock (its TLS session grows after a request was let in; v0.3.5 stress runs: download
   lows 1-3 KB -> 7-15 KB) (`mem::web_can_serve`, counted in `mem.web_refused`). Since v0.3.6 the check
   during a download also counts what will be left at the session's peak (the heap when it took NetLock minus
   `mem::SESSION_PEAK`, 52 KB since v0.3.7: the satellite feed's GitHub handshake took 52-55 KB, traced per
   step with no request in between): the update check fell to 0.6 KB without it. A refused request gets a small 503
   while a reply still fits, and is closed only below the plain limits (closing raced AsyncTCP's queued
   receive events: a panic in `tcp_recved`, stress run 2026-12-04). Firmware and filesystem
   uploads pass: the check runs after their data is written. An allocation failure inside the web
   library's Digest login aborted the device (xOTA, 2026-11-06).
13. **Measure downloads under cycling.** An HTTPS download takes ~52-57 KB while it runs (TLS,
   parsing, its task's stack). Cycling holds ~14 KB more than the dashboard alone: the POTA, SOTA
   and DX spot lists (3.4-3.8 KB each, kept once allocated) and the DX connection. With the LVGL
   pool at 56 KB, POTA and feed downloads failed for memory while cycling (0/5, 0/4, also on
   v0.2.7); at 48 KB, with POTA's stack 8 -> 6 KB, all succeeded in 2 x 30 min (2026-11-06).
   Judge memory changes by download success in that workload (`tools/cycle_run.sh`), on a normal
   build, from a fresh boot, over at least two runs; the largest block varies 33-55 KB by uptime.
   Make sure the screens really change (the display asleep pauses cycling).
14. **Permanent task stacks cost every TLS session.** A network worker (one 12 KB, then 8 KB task for
   all downloads, instead of short-lived tasks) was built and measured in v0.2.8 and dropped: later
   downloads started with 3-9 KB less free heap, weather failed twice and the lowest free heap fell
   to 72 B (7.8 KB before). The code is on the `wip/net-worker` branch for v0.3.

## Core 3 settings (v0.3.0)

Measured on the CYD with `release/logs/p3_measure.sh` (steady free 8-bit heap, one boot each).
Kept (in `platformio.ini` `custom_sdkconfig`): Bluetooth off; WiFi RX buffers 6 static / 16
dynamic; TLS out buffer 4 KB; lwIP task stack 3 KB and timer task 2.5 KB (core 3 defaults are
4 KB each; measured use ~1.2 / ~0.8 KB, `mem.stack_free` `tcpip`/`timer`; +2.2 KB); unused bundled
components removed and the error-name table off (flash). Not pursued: fewer sockets and a smaller
AsyncTCP queue (a few hundred bytes), 5 static WiFi RX buffers (1.6 KB, slower downloads incl.
Cloud OTA), a smaller TLS receive buffer (servers send 16 KB records), dynamic TLS buffers
(fragmented the heap in the platform spike).

## Flash (v0.4, 2026-12-11)

The edition with everything (then called Full), one build per step (`firmware.bin`, app slot 1,966,080 B):

| Step | Image | Saved |
|---|---|---|
| Before | 1,723,536 B (87.7%) | |
| mbedTLS client only, unused key exchanges, ciphers and curves off (`custom_sdkconfig`) | 1,689,504 B | 34,032 B |
| LVGL's string and `sprintf` functions from the C library (`lv_conf.h`) | 1,685,584 B | 3,920 B |
| Link-time optimisation (`build_unflags = -fno-lto`, the platform's switch) | 1,589,136 B (80.8%) | 96,448 B |

Then every feature became an option (`QRP_HAS`, docs/features.toml; 2026-12-11): Shack 1,558,720 B (79.3%),
Portable 1,589,344 B (80.8%), Mini 1,482,704 B (75.4%); every option off 1,222,608 B (62.2%), what the shell,
board support, WiFi, LVGL, the web console's own pages and the libraries take. What each option costs:
`python3 -I tools/edition_sizes.py` (Portable minus one option each), shown in `tools/editions_editor.py`.
Checked on the CYD (the TLS and LTO steps): IRAM code unchanged
(68,015 B: nothing that must run from RAM moved), the panic hook still wraps `esp_panic_handler`,
`new (std::nothrow)` still only calls `malloc`, every HTTPS download and the certificate-checked
Cloud OTA check work, WiFi and the sensor as before. PSK stays on (plain PSK only): Arduino's
`ssl_client.cpp` refuses to build without it. LVGL itself (169 KB) is nearly all in use; its checks
and logs were already off. Where the flash goes: a link map (`-Wl,-Map`) split by library and
source file; string literals are merged into one block filed under the first object that has one.

## Measuring

- `/api/status` → `mem`: `heap_min_free` (since v0.4 the lowest free heap measured: every main-loop pass and
  every 50 ms during a job; `low` says when, on which page, in which job; a short dip between samples on another
  task, e.g. a web request or an APRS reconnect, can be missed: `alloc_failed` is the backstop), `heap_min_worst` (ESP-IDF's
  `heap_caps_get_minimum_free_size()`: each region's own lowest added up, reached at different times, so it can
  read a few hundred bytes while the measured lowest is ~18 KB; a worst case, never a reading; it was
  `heap_min_free` until v0.4, so older figures here are this one), `alloc_failed` (allocations the heap couldn't
  meet: count, last size, capabilities and time; some are handled, e.g. a download put off), `largest_block`
  (8-bit, now and lowest since boot),
  `frag_pct` (how much of the free heap is outside the largest block), `lvgl_used`,
  `lvgl_max_used`, `lvgl_page_peak` (per page), `web_refused`, `stack_free`, and `jobs`: the last
  downloads with their duration and free/largest before, lowest during (sampled every 50 ms) and
  after. Serial prints the same as `[Mem] job ...` lines, and `[HEAP]` lines trace the boot.
  `reset_reason` (top level) tells a crash (4) from a restart (3) or power-on (1).
- **Heap map** (what sits between the free areas): a temporary probe allocates the largest free
  block repeatedly, records each area's address and size, frees them, and prints the heap headers
  (`0xabba1234` + size, with heap poisoning) in the gap with their first bytes. That identified the
  HamAlert/APRS receive buffers (`# logresp`, `# aprsc`) splitting the heap. `heap_caps_dump()`
  crashed the device (it prints while holding the heap lock); don't use it. The probe itself briefly
  takes all free memory, so judge stability on a build without it.
- LVGL peak over all pages: flash the `cyd-screens` build and open each page with
  `POST /api/debug/screen?page=N` (or `tools/device_screens.py`), reading `/api/status` after each.
- Heap regions: a temporary `heap_caps_print_heap_info(MALLOC_CAP_8BIT)` prints every region's
  free space, largest block and block count (remove it before committing).
- Static DRAM: `check_size.py` on every build; `tools/dram_report.py <map>` lists the largest users.
- The `cyd-screens` build has less free heap than a release build; judge HTTPS behaviour on `cyd`.

## Flash (firmware size)

The app slot's size is in `partitions.csv`; `check_size.py` warns above `FLASH_WARN` of it and fails above `FLASH_FAIL`. The partition
layout can't grow without breaking OTA for deployed devices, so size is managed in the code. v0.2.4
went from 85.5 % to 81.9 % (66 KB):

- **No `sscanf`** (~10 KB of scanf code): parse with `strtol`/`strtof` (`version.h`, `solar_parse`,
  `hamalert_parse`). The libc time-zone code keeps the integer-only scanf engine anyway.
- **No TFT_eSPI drawing (v0.3.2):** LVGL draws everything and `src/hw/display.cpp` sends the pixels
  (`writePixels`), so TFT_eSPI's fonts and drawing code are gone (-10.7 KB with the earlier font trim);
  the board list, detection, dialogs and the QR code (+canvas) came on top (v0.3.2: 1,649,312 B).
- **Unused LVGL widgets off** (`include/lv_conf.h`, ~17 KB): enable a widget there before using it.
- **Icons-only fallback font** instead of Montserrat 10/14 (~20 KB, see `docs/UI_GUIDE.md`).

In reserve: TLS errors as numeric codes instead of mbedTLS's 15 KB text table (codes are
standardised in mbedTLS's headers; document the common ones in `docs/DEBUGGING.md`), and link-time
optimisation with a newer toolchain (Arduino core 3 / ESP-IDF 5, `docs/TASKS.md`). Compressing the
splash logos was measured and dropped (2026-11-04): RLE makes them larger, LZ4 saves 1.7 KB net.

**Budget review (2026-11-04, v0.2.6 work, 1,580,704 B = 86.1 %):** flash by library, from a linker map:

| KB | What | Can it shrink? |
|---:|---|---|
| ~275 | WiFi stack (net80211, pp, wpa_supplicant, phy) | no (prebuilt) |
| 164 | LVGL | widgets already trimmed; fonts are ours (below) |
| 149 | mbedTLS (crypto + TLS) | prebuilt; the server handshake (7 KB) is linked although QRPickle is only a client: needs a custom sdkconfig (port) |
| 105 | lwIP | no |
| 97 | libc | printf twice (`_vfprintf_r` 12 KB, `_svfprintf_r` 12 KB) and the scanf engine (8 KB, kept by the framework/time-zone code, not by QRPickle) |
| 43 | SGP4 (satellites) | `sgp4init` 17 KB, `sgp4` 8 KB: needed |
| 43 | ESPAsyncWebServer | no |
| 30 | `web_server.cpp` | the inline fallback page is 1.7 KB; the rest is routes |
| 29 | LittleFS | no |
| 15 | `cloud_ota.cpp` | includes the ISRG root certificates (needed) |
| 13 | splash logos (C arrays) | measured: compression doesn't pay |

Headroom to the 95 % limit: 162 KB. Nothing large is removable on this platform without a port; the
candidates for the platform spike are the TLS server code, the duplicate printf and the error texts
(together ~30-40 KB).

## Planning: what is left for new features (2026-12-04)

Measured on v0.3.5 unless marked *estimate*. Flash is the image's share of the 1,835,008 B app slot (the build
fails at 95 %; new work stays under 94 %). Heap: free 8-bit heap on the dashboard, and the lowest free / largest
block during downloads in a 10-minute cycling run (`tools/mem_stress.py`); these swing by several KB between
runs, so compare runs, not single numbers.

| Item | Flash | Static DRAM | Heap | Source |
|---|---|---|---|---|
| v0.3.5 as released | 1,630,096 B (88.8 %) | 63,284 B | dashboard 60.0 KB; POTA low 15.7 / 13.8 KB; PSK 18.7 / 17.4 KB; lowest since start 7.3 KB | measured |
| v0.3.6 (SD card, screenshots, board suggestion, map, web admission fix) | 1,672,143 B (91.1 %) | 64,332 B | 10-min stress runs, web console busy (2 runs): update check 22.4 / 16 KB, feed 11.3 / 4.5, POTA 14.5 / 12.5, PSK 14.5 / 12.5; lowest since start 2.2-5.1 KB (the feed writing its file) | measured 2026-12-04 |
| Backups with passwords and keys (v0.3.7: console routes, the filesystem upload's keep, USB `EXPORT`/`PUT`) | 1,649,248 -> 1,667,839 B (+18.6 KB: PBKDF2/GCM from mbedTLS, base64, the routes, the USB protocol; 90.9 %) | 65,676 -> 65,708 B (+32 B) | nothing while unused. Lowest free heap inside each call (a temporary build with `heap_caps_monitor_local_minimum_free_size_*`, 3 calls each from ~73 KB free): console backup -5.1 KB, restore -5.3 KB, the upload's keep and restore about the same, USB export -3.3 KB, USB restore -6.9 KB; none set a new low after the boot downloads (2 runs). PBKDF2-SHA256 20,000 iterations: 2.0 s on async_tcp (10,000: 1.0 s; a file may ask for at most 40,000, about 4 s in which the web console answers nothing else (async_tcp has no watchdog; the main loop's is 30 s)); AES-GCM under 1 ms. 10-min stress run with a backup and restore every ~3.5 min: 0 crashes, lowest 4.7 KB in the feed job (as the runs before), not at a backup | measured 2026-12-07 |
| `qrpickle.local` by our own responder (v0.3.7, kept) | +2.0 KB; with the review's additions (Device name, reverse lookup, DNS-SD service, probing, conflicts, name compression) the module is 5.7 KB of code | +0.36 KB; then 0.9 KB (in 512 B, out 400 B) | no task; 10-min stress runs with and without (2026-12-05): dashboard 29.2 / 30.0 KB, lowest since start 9.5 / 4.6 KB: no difference beyond noise; with the additions (2026-12-06) lowest 8.9 KB (the feed), 0 crashes; lwIP thread's free stack 1.88 -> 1.47 KB (packets are parsed there) | measured (`services/mdns_lite`) |
| mDNS on v0.3.6, not kept | +35.5 KB (93.1 %) | +2.1 KB | same run: update check 6.6 / 4.5 KB, POTA 5.9 / 4.2, PSK 10.6 / 9.5; lowest since start 1.7 KB (the update check); 16 web requests refused (9 without) | measured 2026-12-04 (the owner decides) |
| mDNS (`qrpickle.local`), not kept | +35.2 KB (90.8 %) | +2.1 KB | dashboard -4.4 KB; largest block -13 KB; POTA and PSK lows -7 to -8 KB; lowest since start 1.3 KB | measured (the owner decides after v0.3.6) |
| SD card + screenshots (v0.3.6) | +32.8 KB (90.6 % with the board suggestion) | +112 B | ~14 KB in one block while mounted (FAT work area with a 4 KB sector, two file slots) + 4 KB per open file; mounted only for a screenshot, a list or a download, refused below 40 KB free / 20 KB block (`hw::sdcard::MIN_FREE`) | measured 2026-12-04 (flash, static); heap from the IDF build settings (`CONFIG_FATFS_SECTOR_4096`, review 2026-12-04) |
| World map (v0.3.6) | +8.6 KB (91.1 %) | +0.5 KB (the ISS track) | ~1.3 KB of the LVGL pool while the page is open; the land is 803 runs in flash (3.5 KB), drawn without an image buffer; +484 B heap during the pass run | measured 2026-12-04 |
| GPS NEO-M8N (v0.4): UART, no task, small parser | +10 KB | small | +1-2 KB | *estimate* (memory audit 2026-11-05) |
| RTC DS3231 (v0.4): I2C, shared with the BME280 | +2 KB | small | < 0.2 KB | *estimate* |
| Battery INA219 + level on screen (v0.4) | +3-5 KB | small | < 0.3 KB | *estimate* |
| v0.4 screens: hardware check, time source, offline state | +15-25 KB | small | inside the LVGL pool | *estimate* |
| **v0.3.6 + v0.4 together** | **+70-100 KB (93-94 %)** | | **-7 to -11 KB** | *estimate* |

So v0.3.6 and v0.4 fit within the 94 % line without mDNS, with little room left; mDNS on top passes 95 %.

**Ways to save memory or make room**

| Option | Gain | Cost | State |
|---|---|---|---|
| C++ exceptions off | -42.5 KB flash | none (`new (std::nothrow)` replaced) | done in v0.3.5 |
| Web console waits while a download holds the network | download lows +7-13 KB (stress build) | the browser retries a second later | done in v0.3.5 |
| The satellite feed download's low (1.28 KB at boot) | the lowest point of the day | find the cause first | v0.3.6 |
| Task stacks to measured use + ~1.5 KB | 0.5-1 KB each | needs `mem.stack_free` per task | per release |
| LVGL pool 48 -> 44 KB (heaviest page 37.8 KB) | +4 KB heap | crashed: Band Conditions BANDS reached 38.8 KB and drawing needs pool room on top (a draw task allocation failed, StoreProhibited, every cycle round) | tried 2026-12-05, not kept |
| mbedTLS error texts off (`CONFIG_MBEDTLS_ERROR_STRINGS=n`) | -16.0 KB flash, no heap or static RAM difference (idle heap 76-79 KB either way, 2 boots each) | errors show as codes (`TLS -0x2700`), listed in docs/DEBUGGING.md (generated from mbedTLS's headers) | done in v0.3.7 |
| DX list in RTC slow memory, connection closed when the page goes | the dashboard's low 30 -> 60 KB, POTA 9.5 -> 12 KB, PSK 16 -> 20 KB (10-min stress runs) | a cycling visit logs in again: up to 30 logins an hour with 12 screens at 10 s (a 2-minute round; 3 in a 10-minute stress run, as cycling waits during downloads); a list kept over 2 hours is dropped on the next visit | done in v0.3.7 |
| Fonts with fewer grey levels (measured 2026-12-07, xtensa build of each lv_font_conv variant) | flash only: the fonts are `const` (42.5 KB in flash, 0 static RAM, 0 heap); a label draws through one glyph-sized A8 buffer from LVGL's pool (~0.3 KB at 24 px), whatever the bpp. All five text fonts 39.1 KB at 4 bpp -> 30.3 KB at 3 bpp compressed (-8.8 KB, needs `LV_USE_FONT_COMPRESSED` and decompresses each glyph) -> 25.3 KB at 2 bpp (-13.8 KB); JetBrains 24 alone 10.2 -> 5.6 KB at 2 bpp | rougher edges on the small text (4 grey levels instead of 16) | 2 bpp done in v0.3.7 (owner chose it from side-by-side screenshots, 2026-12-07): firmware 1,663,008 -> 1,649,248 B (-13.8 KB, 89.9 %), static RAM unchanged |
| TLS client only | -9 KB flash | the update check's heap dips got worse | tried, not kept |
| mbedTLS dynamic buffers, free config data and CA after the handshake, 4 KB send buffer | Espressif: a session ~42 -> ~22 KB | the framework is rebuilt (`custom_sdkconfig` in `platformio.ini`) | done since v0.3.3 (checked 2026-12-04: a test env that replaced the list instead of adding to it turned Bluetooth, exceptions and IPv6 back on, +188 KB) |
| Don't keep the peer certificate (`CONFIG_MBEDTLS_SSL_KEEP_PEER_CERTIFICATE`) | ~3.5 KB per session | Cloud OTA reads the certificate after the handshake to verify and pin it (`two_step_tls.cpp`) | kept on purpose |
| Drop LVGL (draw with a plain graphics library) | LVGL is 166 KB flash (map file 2026-12-04; our UI 117 KB, fonts 42 KB) and a 44 KB pool + ~6 KB draw strip on the heap: perhaps 120-150 KB flash and 40-50 KB heap net | every screen, the keyboard, scrolling lists, dialogs, themes and touch rewritten (months, new bugs) | not worth it (owner asked 2026-12-04); shrink the pool instead |
| Hold reserve blocks from boot, free them just before a TLS session | keeps a contiguous block for the handshake as the heap fragments | the reserve is unusable heap the rest of the time; cyd-dashboard holds 12 + 6 KB and restarts when TLS is starved 12 times running | to consider if fragmentation still blocks downloads after the rebuild |
| Flash layout: files partition 448 -> 320 or 192 KB (the image uses 76 KB since v0.3.8's icon font, about 110 KB on a device with the satellite feed and folders, 2026-12-08). App slots start on 64 KB boundaries (ESP-IDF `gen_esp32part.py`), so both slots grow in 64 KB steps: 256 KB gives no more than 320 KB | 320 KB: +64 KB per firmware slot (91.3 % -> 88.2 %); 192 KB: +128 KB per slot (-> 85.2 %, files about 80 KB free; needs a limit on saved profiles: `src/services/profile_cap.h`) | every device reinstalls over USB once; profiles and logos backed up and restored | decided 2026-12-10: 192 KB (layout B), profile cap 6 (`partitions.csv`, `src/services/profile_cap.h`) |
| Leave out always-running extras (mDNS) | the mDNS rows above | none since v0.3.7: our own responder answers `qrpickle.local` only (A record), from lwIP's thread | the ESP-IDF component stays out |

## Next

A memory and network coordinator is planned for v0.2.5 (`docs/TASKS.md`): fixed stacks for the
long-running tasks (no restart churn), one gate for TLS that checks the 8-bit heap before
connecting, and a boot schedule that starts services one after another.
