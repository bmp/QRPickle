# Screens, Widgets and Themes

How the on-device user interface is put together, and the rules for adding a screen, a dashboard
tile or a theme. It is written for contributors; the code is in `src/ui/`. LVGL 9 draws everything,
on a 320 x 240 landscape display with touch.

The band-conditions screen and the dashboard band tile (v0.2.4) follow every rule here; use them as
worked examples (`src/ui/screens/band_cond.cpp`, `src/ui/widgets/widget_band.cpp`).

![Dashboard](pics/ui/dashboard.png) ![Band conditions](pics/ui/band-conditions.png)

## Screen geometry

All sizes come from `src/ui/layout.h`; don't write 320, 240 or 216 in a page.

```
 0                                                         319
 ┌───────────────────────────────────────────────────────────┐ 0
 │ ☰  Title                                     [wifi•]  HH:MM │ status bar
 ├───────────────────────────────────────────────────────────┤ 24
 │                                                           │
 │             page content: view_container                  │
 │             SCREEN_W x CONTENT_H = 320 x 216              │
 │                                                           │
 │                                              keep clear   │
 │                                            ┌───────────┐  │
 │                                            │        ⌂  │  │
 └────────────────────────────────────────────┴───────────┴──┘ 239
                                    home button, ~40 x 24 px
```

- **Status bar** (`status_bar.cpp`): menu button, page title, the status button ("Status button" below)
  and the clock. Pages set the title through `ui_navigate_local()`; they never draw in the bar. The
  title ends 4 px before the status button, in dots when longer. The result of a screenshot ("Screenshot saved",
  "No SD card", ...) replaces the title for 3 s (`status_bar_flash()`; on a full-screen page a bar of the same
  style shows it). Screenshots: hold the home button 2 s (below).
- **Content area**: a page gets `view_container` (320 x 216, below the bar) as its parent. Page
  coordinates start at the top-left of this area.
- **Home button** (`home_button.cpp`): a global button pinned 8 px from the bottom-right corner on
  every page, the dashboard and the full-screen pages included (not touch calibration). A tap goes home;
  holding it 2 s saves a screenshot to the SD card (`ui/screenshot.cpp`, v0.3.6). A release starts a 250 ms
  grace: a resistive panel loses contact for a moment during a firm press, so a new press within it continues
  the hold, and a tap goes home only after the grace (`ui/home_hold.h`, host-tested; touch area +5 px). Leave the bottom-right
  ~40 x 24 px empty; put page buttons left of it (the xOTA and band-conditions refresh buttons sit 40 px or
  more from the right edge).
- **Sidebar** (`sidebar.cpp`): the menu slides over the content; pages don't need to know about it.
- **Full-screen pages** (APRS radar, APRS messages, touch calibration) hide the status bar and get 320 x 240;
  the home button stays in its corner (touch calibration hides it); they must offer their own way back. The
  menu button is the shell's (`status_bar_menu_button()`, a child of the screen at the bar's top-left): the
  APRS radar keeps it, APRS messages and touch calibration hide it (`ui.cpp` `show_menu_button`).

## The shell and navigation

`ui.cpp` owns the persistent parts (status bar, sidebar, home button, `view_container`) and swaps the
page content:

```
ui_navigate_local(PAGE_X)
  └─ lv_obj_clean(view_container)   deletes the old page
  └─ status_bar_set_title("...")
  └─ draw_x_page(view_container)    the new page builds itself
```

- Pages are listed in `enum LocalPage` (`ui.h`) and drawn in the `if/else` chain of
  `ui_navigate_local()`.
- The sidebar lists menu entries (`sidebar.cpp`, `enum DestScreen`) and maps them to pages in
  `sidebar_selection_cb()`.
- Settings is the exception: it is a separate LVGL screen (`settings_create()/settings_destroy()`),
  not a page in `view_container`.
  Opening any other page closes it (`ui_navigate_local()`).
- A theme change recolours the shell built at boot with `ui_refresh_theme()` (screen background,
  status bar, home button, menu); pages are redrawn when they open.

### The corner (layout rule, owner 2026-11-04)

```
                                   x 256          x 319
 ... page content ...                |              |
 footer text, tiles, buttons    ─────┤  [⟳]   [⌂]   │ y 218
 end at x 250 (CONTENT_RIGHT)        │ x 262  x 294 │ y 239
```

- The bottom-right box (x 256-319, the bottom 22 px; `corner.h`) holds only **home** (far right,
  global, `home_button.cpp`) and, on pages that have one, **refresh** (`refresh_button_create()`,
  x 262). The same place on every page: Band Conditions, Satellites, xOTA, Cloud OTA.
- No text, icon or control of a page in that box; panel backgrounds and borders may pass under.
  Footer texts and bottom tiles end at `CONTENT_RIGHT` (x 250).
- Full-screen pages keep home in the corner (APRS Radar, APRS Messages: their own panels end above it);
  only Touch calibration hides it. The APRS Radar (v0.4) leads back with "< APRS" left of home's box
  and keeps the menu button; its list rows and buttons are 34 px tall, and a tap on the radar picks the
  station nearest the finger (`src/ui/radar_model.h`).
- **Status button** (owner 2026-12-08, v0.3.8; it replaced the row of settings, WiFi, thunderstorm, sleep,
  cycling and update icons): one button left of the clock, the WiFi glyph (connected: `BAND_GOOD`, else
  muted) in the default font like the menu icon, and a 6 px amber dot when something needs a look
  (`status::attention()` in `status_summary.h`, host-tested in `test_status`: no WiFi, a thunderstorm whose
  LED isn't silenced, a firmware update, web files that need a littlefs.bin upload (v0.4)). The facts are read
  in one place (`status_facts.cpp`), which `/api/status` "attention" also uses, so the web console's status
  strip shows the same. A tap opens the **Status panel** (`status_panel.cpp`, the
  message-box style) over any page: one row per item with its own button (WiFi -> Network, thunderstorm
  -> Weather, which silences the LED, update -> Cloud OTA, web files: no button, the fix is an upload;
  screen cycling -> Pause/Resume), plus a read-only TIME SOURCE row (NTP, GPS, RTC or none; marked
  holdover when that source has no fresh input) and an always-shown POWER SAVE row (Change > opens the
  picker: each level's settings, one button per level; amber with "(battery low)" and the dot when the
  battery stepped it up), then Sleep,
  Settings and Close. When many rows apply, the panel keeps its footer visible and scrolls the rows.
  **A new status item is a panel row (and, if the owner should look, part of
  `attention()`), never another bar icon.** Measured 2026-12-08: the icons and the text are centred within
  1 px of the bar's middle in every theme.
- Check: enlarged crops of the corner from a capture of every page and tab (`device_screens.py`).

## Pages

A page is one function, `void draw_x_page(lv_obj_t* parent)`, in `src/ui/screens/x.cpp` with a
header `x.h`. It creates all its objects as children of `parent`.

**Lifecycle.** The page lives until the next `ui_navigate_local()` cleans the container. Anything the
page keeps outside LVGL's object tree must be released when its root object is deleted:

```cpp
s.timer = lv_timer_create(
    [](lv_timer_t*) { refresh(false); }, 2000, nullptr);
lv_obj_add_event_cb(s.root, [](lv_event_t*) {
    if (s.timer) lv_timer_delete(s.timer);  // not a child object
    s = Screen{};  // drop pointers to deleted objects
}, LV_EVENT_DELETE, nullptr);
```

Keep a page's state in one `static` struct (`Screen s;`), reset at the start of `draw_x_page()` and on
delete. A stale pointer to a deleted label is the classic crash.

**Data.** Data comes from a manager in `src/services/`, never from the network directly:

- The UI runs only on the main loop (LVGL isn't thread-safe). Never call `lv_*` from a FreeRTOS task
  or a network callback.
- Background tasks hand results to the main loop; the manager publishes them, and the page polls with
  an LVGL timer (1-5 s). The band screen compares `PropagationManager::get_view().version` with the
  version it last drew, so several screens can follow the same data without clearing each other's
  "dirty" flag (older managers use `is_dirty()/clear_dirty()`).
- A list that a background task writes and a page reads needs a lock around both (e.g.
  `services::AprsManager::Lock` for the APRS stations); a page orders its rows in its own index array
  instead of sorting the shared list.
- Redraw only what changed: update label texts and colours; don't rebuild the page on every tick.
- Show temperatures, pressures, wind speeds, distances and local times through `core/units.h`
  (`fmt_temp`, `fmt_pres`, `fmt_wind`, `fmt_dist`, `fmt_clock`, `utc_to_local`) with the user's
  settings, never as hard-coded `°C`/`hPa`/`km`/`HH:MM`; give local times a 12-byte buffer
  ("11:59 PM"). A view that redraws only on new data also redraws when
  `config::display_units_key()` changes. Check the longest form fits ("29.92 inHg", "-40.0°F").

**Text and fonts.** Use the fonts in `fonts.h`; their glyphs are ASCII (0x20-0x7E) plus, in the
text fonts, the Latin-1 letters U+00C0-00FF (É, ñ, ü) for names from downloads; JetBrains Mono 24
(numbers only) is ASCII plus the degree sign (U+00B0), so "25.7°C" is one size. The
fallback is an icons-only font (`font_symbols_10/14`, from Font Awesome 5) holding exactly the
`LV_SYMBOL_*` icons in use plus the degree sign and the bullet. A new `LV_SYMBOL_` (in our code or a
newly enabled LVGL widget) needs its code point added to `scripts/build_fonts.sh` and the fonts
regenerated, or it renders as nothing. Don't use other Unicode characters (☀, ⚠, ·): use words
("DAY", "GREYLINE") or an `LV_SYMBOL_`.

| Font | Use |
|------|-----|
| `font_jetbrains_10` | dense tables and status lines (monospace: columns line up) |
| `font_jetbrains_14` | larger table text (the tile with 3 groups or fewer) |
| `font_jetbrains_24` | big numbers (clock) |
| `font_atkinson_10/14` | prose, buttons, titles (`font_atkinson_14` is LVGL's default) |

At 10 px a JetBrains Mono character is about 6 px wide: a 320 px line holds about 50 characters.
Count before adding text to a crowded row; the band screen's footer keeps each half under 25.

**Touch.** Make tap targets at least ~28 x 16 px. Badges, labels and decorations inside a tappable
tile must not swallow the tap: `lv_obj_set_clickable(obj, false)` and
`lv_obj_set_event_bubble(obj, true)` (see `band_badge_create()`).

## Page parts

Every page builds its tabs, table headers, rows and footer from `src/ui/page_parts.h` (owner-approved
mockups, 2026-12-04), so all screens look the same in every theme. Pages never restyle these parts.

| Part | Rule | Code |
|---|---|---|
| Title | the menu's name for the page (APRS, HamAlert, Cloud OTA, PSK, Bands, Map); the dashboard shows `CALL @ GRID` | `menu_label()` (`sidebar.h`) |
| Tabs | 24 px bar in `COLOR_BG_PANEL`, Atkinson 14 in muted text; the selected tab in accent text with a 2 px accent underline, never filled | `parts::tab_style()`, `parts::tabview_style()` (LVGL's tabview otherwise fills it blue) |
| Table header | 20 px row, column names in JetBrains 10 muted; sort and filter buttons 18 px with a 1 px border over their column; filters say what they filter (`FREQ: ALL`, `MODE: ALL` where the column is wide enough), the sort button says `NEW` or `CLOSE` (`sort_label()`, short so it fits every list) | `parts::header_button()` |
| Rows | 20 px each in JetBrains 10, no gaps; every second row `COLOR_BG_PANEL` (`COLOR_BG_SUNKEN` is too close to the page in the dark themes) | `parts::row_bg()`, `parts::ROW_H` |
| Footer | 20 px strip with a 1 px line above: left, what and where (source, count, state; amber when stale or failing); right, the age, as wide as its text (the left text gets the rest); both end at `CONTENT_RIGHT`, before the corner (refresh if the page fetches, home). Every page's footer, Band Conditions, Satellites, Map and Weather included, comes from here | `parts::footer_create()`, `parts::footer_set()` (set the age through it: it sizes the right text) |
| Home | the same button in the same corner on every page, full-screen ones included (not touch calibration); hold 2 s for a screenshot | `home_button_create()` |
| Hints | "tap a row ..." belongs in the empty-list text or the GUIDE tab, not the footer | |
| Wording | plain words in empty states and buttons ("No alerts yet", "Up to date", "Install update") | |

## LVGL: what is switched on

To save flash, QRPickle builds only the LVGL parts it uses (`include/lv_conf.h`).
`scripts/check_lvgl_usage.py` runs before every build and stops it when code uses a part that is
switched off, or an `LV_SYMBOL_*` the icons font lacks.

| Available | Switched off |
|---|---|
| label, button, image, textarea, keyboard (+ buttonmatrix), dropdown, checkbox, slider (+ bar), msgbox, tabview, QR code (+ canvas) | arc, spinner, switch, list, menu, win, tileview, LED, line, span, imagebutton, animimg, arclabel, chart, scale, calendar, table, roller, spinbox |
| flex layout | grid layout, observer (subjects) |
| fonts in `fonts.h` + icons-only fallback (`font_symbols_10/14`) | LVGL's Montserrat fonts |
| RGB565 screen, RGB565A8 images, A8 masks | other colour formats (ARGB8888 layers among them) |
| image cache 16 KB, layer buffer 8 KB | larger caches |

**Before using a switched-off part:** set its `LV_USE_*` to 1 in `include/lv_conf.h`, run
`pio run -t clean`, then check the flash size (`check_size.py`) and the LVGL peak on the device
(`/api/status` → `mem`, `docs/MEMORY.md`). A widget often brings theme styles and icons with it:
the guard tells you which icons to add to `scripts/build_fonts.sh`. Prefer composing the
available parts (a "switch" can be a checkbox; a "list" a flex column of buttons, as the WiFi scan does).

## Dialogs

Every dialog uses `src/ui/msg_box.h` (sleep, Cloud OTA, the board notices, the factory reset countdown of
`src/ui/factory_reset.cpp`) (one style: theme colours, black dimming overlay, 290 px wide;
buttons Neutral = `COLOR_BG_BUTTON` with a 1 px border, Primary = accent, Alert = red). It remembers the open dialogs so a page that must be on
top (touch calibration) can close them; `close_after()` closes a dialog on a board without touch.

## Board notices

On the splash, when the screen didn't answer its ID read and the board wasn't chosen by hand, two amber lines
under the details box name up to two boards to try (`hw::board::unread_alternatives()`, the same list as
`/api/board` `unread_try`) and the Check your board page; the box shrinks to 113 px to make room.

Shown once after the splash, when needed (`src/ui/board_notice.cpp`):

| Screen | When | Buttons |
|---|---|---|
| **Board** | first start, board detected | Correct · Choose another |
| **Board check** | the chosen board doesn't match the screen | Use it anyway · Use detected |
| **Untested board** | once per firmware version on an untested board | Show report code · Later |
| **Report code** | from the untested-board notice or the Network screen | tap to close |
| **Touch calibration** | first start of an untested resistive board, once (before the board questions and the untested-board notice: their buttons may be out of reach) | four crosses, then Save · Redo · Cancel |

Boards without touch get the text only. Untested boards also show a "tap to report" line on the Network screen.

## Touch calibration

Resistive (XPT2046) boards only; a capacitive chip reports pixels itself. `src/ui/screens/touch_cal.cpp`
(page `PAGE_TOUCH_CAL`, full screen), maths in `src/hw/touch_cal.cpp` (host-tested in `test/test_boards`).

- Opened from Settings (Touch → Calibrate), the website's Check your board page (USB: `QRPSETUP TEST TOUCHCAL`;
  the web console has no button) or, once, the
  first start of an untested resistive board. It returns to the page it came from. Opening it closes any
  dialog and the menu (`msg_box::close_all()`): nothing may cover the crosses or the buttons.
- Four crosses, 20 px inside the UI's corners (on a bigger panel, inside the centred 320 x 240 area). Each
  tap is the median of the readings while pressed. While the crosses show, LVGL sees no presses
  (`touch_set_capture`), so a tap never presses anything behind them.
- `solve()` finds the four raw limits and whether the raw axes are exchanged; taps too close together or
  out of line start again from the first cross.
- Check step: the new values are tried (`touch_set_trial`) for the circle tap and the buttons; the screen
  shows how far off the tap was (up to `kGoodPx`: good; beyond `kSaveMaxPx` **Save** is disabled, so a tap
  aimed at Redo can't store unusable values). **Save** writes the setting `touch_cal` (NVS only, per board:
  not in profiles, backups or `/api/config`); **Redo** starts again; **Cancel** keeps the old values.
- Without a touch for `kCrossTimeoutMs` (crosses) or `kCheckTimeoutMs` (check step) it leaves: nothing is
  saved. The texts on the screen are built from these constants (`touch_cal.cpp`), the docs don't repeat them.
- Screen cycling never leaves this page. Opening it counts as activity, the screen doesn't sleep while it is
  being tapped, and a tap on a sleeping screen only wakes it.

## Dashboard and tiles

The dashboard (`screens/dashboard.cpp`) places tiles from `src/ui/widgets/`. A tile is
`lv_obj_t* widget_x_create(lv_obj_t* parent, WidgetSize size)`:

```
 ┌────────────────┬────────────────┐
 │ clock          │ band           │  QUARTER    160 x 108 (154 x 104)
 │ QUARTER        │ HALF_VERT      │  HALF_VERT  160 x 216 (154 x 212)
 ├────────────────┤                │  FULL       320 x 216
 │ sensor/weather │                │
 │ QUARTER        │                │  4 px gaps around and between
 └────────────────┴────────────────┘
```

`WidgetSize` values are `WIDGET_SIZE_QUARTER`, `WIDGET_SIZE_HALF_VERT` and `WIDGET_SIZE_FULL`; the
sizes in brackets are what the tiles draw inside the gaps.

Tile rules:

- Panel style: `COLOR_BG_PANEL` background, 1 px `COLOR_BORDER`, radius 6.
- Tapping a tile opens its page (`ui_navigate_local(PAGE_X)`); everything inside bubbles the tap.
- A tile owns a refresh timer and deletes it on `LV_EVENT_DELETE`, like a page.
- If the user can choose what a tile shows, keep the choice in `config::Config` (for example
  `band_groups`), offer it in the web console, and let the tile spread the chosen rows over its
  height (the band tile uses taller rows and the 14 px font for three groups or fewer).

## Screen cycling

Cycling holds the current screen while a download has the network (`net_lock_busy()`): opening PSK or DX takes
14-16 KB of heap (their task, list and connection), which a TLS session in progress needs (2026-12-05).

`src/ui/screen_cycle.cpp` shows the screens and tabs chosen in the settings (`cycle_enabled`,
`cycle_screens`, `cycle_order`, `cycle_seconds`; default off, the seven screens cycling had before v0.3.3,
10 s) one after another. **What can cycle is one list, `src/core/cycle_list.h`**: the settings, cycling
and the web console (`GET /api/cycle_list`) all use it.

- It pauses while LVGL has seen a touch in the last 2 minutes (`lv_display_get_inactive_time()`;
  at boot this also means it starts 2 minutes after the UI), while the backlight sleeps, and while
  Settings, the menu or APRS messages are open. The Status panel's SCREEN CYCLING row says "on,
  every N s" with Pause, or "paused" with Resume: Pause holds the current screen until Resume; Resume
  starts cycling at once and closes the panel (the tap itself doesn't count as the touch that pauses; a
  later touch does, `screen_cycle.cpp`).
- **A screen that starts network work on open uses one rule for both kinds of visit**, with only
  the age limit differing (xOTA: `src/ui/xota_fetch.h`, tested in `test_parsers`). A cycling visit
  shows the data already held and refreshes only old data; DX connects on every visit and closes when
  the page goes (its list stays in RTC memory). Test both a visit by hand and a cycling visit: v0.2.8 shipped a
  bug only the visit by hand had. When, how and how often each screen's data refreshes:
  `docs/DATA_FLOW.md`.
- **A new screen or tab: ask the owner whether it cycles** (owner 2026-12-03). If so, add one entry to
  `cycle_list.h` with the next free id (ids are stored: never renumber), a `Target` case in `show()` if it
  is a new page, and a passive visit if the screen fetches or connects when opened. Nothing else lists the
  screens: the web console and the settings follow the table.

## Satellites screen

`src/ui/screens/satellites.cpp` (menu: Satellites, `PAGE_SATELLITES`), laid out like Band Conditions:
tabs PASSES / EVENTS / GUIDE, a 172 px body and a footer (satellites and passes held, feed age,
refresh).

- **PASSES:** up to 9 rows in `font_jetbrains_10`, one label each: local rise time (`NOW` while
  up, accent colour), name (12 characters), highest elevation, compass directions at rise and set,
  minutes above the horizon, and `SSTV` / `ARISS` (amber) for ISS passes during an event. A
  geostationary satellite (QO-100) gets one line with its elevation. Tapping a row shows that pass:
  times, directions and the frequencies, read from the cached feed file on the tap
  (`SpaceManager::load_sat()`); tapping the text goes back.
- **EVENTS:** ISS SSTV events and school contacts as one wrapped label; for a contact, whether the
  ISS is above the horizon then. Ends with the data credit (SatNOGS DB is CC BY-SA: keep it).
- Data: `services::SpaceManager` (`view().version`); hold `lock()` while reading the arrays, with a
  short timeout (never block the main loop on it).
- LVGL pool on any tab or the pass view: 33-38 % (measured 2026-10-12).

## GPS screen

`src/ui/screens/gps.cpp` (menu: GPS, `PAGE_GPS`; Portable only; cycling entry 16) is laid out like Weather
(owner 2026-12-17: bigger text, there is little to show): tabs STATUS / SATELLITES / TRACES and the footer (the
state on the left, the GPS position's age on the right). **STATUS**: value boxes (`parts::value_box`, four rows
ending above the corner's band): receiver (full fix, usable fix or the receiver state) and satellites used with
HDOP; position (or the last one); grid and where the position comes from; speed (the wind unit setting), course
and altitude (m, like the Location setting). **SATELLITES**: a header and the seven strongest satellites in
view as striped 20 px rows in JetBrains 14 (number, height and direction in degrees, signal); the footer counts
those in view and used. **TRACES**: the trips on the SD card (`src/services/gps_trips.h`: a pause over
`TRIP_GAP_S` ends a trip; the newest `TRIPS_MAX`), newest first, as 36 px rows ("Today 09:12", "Yesterday 17:40",
"13 Dec 06:10"; distance and duration) that scroll; `TRIP_SLOTS` row objects are reused as the list scrolls, as a
row per trip would outgrow LVGL's pool. The footer counts them or says why there are none (no card, card busy:
it tries again every `TRACE_RETRY_MS`). **A trip** (tap a row) covers the tabs: the route north up in a box on
the left (at most `TRIP_DRAW_MAX` points, green start, amber end, a scale bar with a round distance in the
distance unit, "N"), drawn in the box's `LV_EVENT_DRAW_POST`; on the right DISTANCE, FROM, TO, TOP SPEED and
"< TRACES", clear of the home corner; the title reads "GPS: <start>". A tap on the route labels the nearest point
within `radar::REACH_PX` with its time and speed; a tap elsewhere in the box clears it.
The screen polls the published GPS snapshot on an LVGL timer. It reads the card only when TRACES opens and when a
trip opens (both trace files, on the main loop, never while a download holds the network: `read_ms` in
`/api/gps/traces` is the latest read's time); the trip buffers are on the heap and freed when the screen closes.
The web console's GPS page reads `/api/status`, the authenticated, read-only `/api/gps/traces` endpoint and the
trace files (`/api/sd/file`), draws the chosen trip (no map underneath) and saves it as GPX or CSV.
Screenshots never show a real trace: the screen-tools build's `POST /api/debug/demo_trace?on=1` puts made-up trips
on TRACES (generated in memory, nothing written to the card; `on=0` reads the card again), and the console's
mock server has its own made-up trace (`tools/webui_screenshots`).

Display and location lookups use a usable position (`position_usable`); the strict `fix` needs more
(rules and constants: docs/DEBUGGING.md, "GPS data (NMEA)").
The GPS screen distinguishes a usable position from a strict fix. APRS beacon positions and SD traces
continue to require the strict fix. Movement requires repeated high-speed fixes and real displacement
before a trace can start, and trace points are written only while movement is confirmed. Stationary
readings and weak or incomplete signal data do not create trace points.

Position source/fallback and the one-time “Use the GPS position now” copy action are in the web
console's Location settings. Software ignore stops consumers and trace logging from using GPS but does
not power down the receiver or save power. The last strict fix is saved to NVS only after moving
`gps_last::SAVE_MIN_KM` from the last save (docs/DEBUGGING.md, "GPS data (NMEA)").

## Map screen

`src/ui/screens/world_map.cpp` (menu: Map, `PAGE_MAP`; not in cycling), laid out like Band Conditions: tabs
GREYLINE / ISS / PSK (an edition without an option leaves its tab out and the others share the width:
`TAB_BUILT`), a 320 x 160 map (1.125 degrees a pixel, equirectangular) and a footer line ending before
the corner; the PSK tab adds a band legend above it.

- The land is 803 horizontal runs built into the firmware (`src/ui/world_map_data.cpp` from
  `scripts/gen_world_map.py`, Natural Earth 1:110m), drawn as rectangles in `COLOR_TEXT_MUTED` at half opacity
  over a `COLOR_BG_SUNKEN` sea: every theme colours it, and no image buffer is needed. (A 1-bit LVGL image would be
  decoded to ARGB8888, which `lv_conf.h` leaves out.) The panel is drawn in strips and the draw event runs
  once per strip, so rectangles outside the strip are skipped before LVGL makes a task of them.
- Night (sun more than 6 degrees down) and twilight are shaded in 4 px columns, worked out once a minute
  (`services::sun::subsolar()`); the sun is an amber dot, the station a cross (hidden in screenshots).
- ISS: a dot every 2 minutes for the next 90 minutes and a larger dot where it is now, from the track the pass
  run keeps (`SpaceManager::iss_track()`); the footer gives the next pass.
- PSK: one dot per station that heard you, in six band colours (160-60, 40, 30-20, 17-15, 12-10, 6+;
  hidden in screenshots); the tab keeps the PSK list and its 5-minute downloads like the PSK screen.
- Everything on the map is drawn in its `LV_EVENT_DRAW_POST` from a ~1.3 KB model in the LVGL pool: no
  object per dot. Nothing but the land shows until the clock is set.

## PSK screen

`src/ui/screens/psk_view.cpp` (menu: PSK, `PAGE_PSK`, cycling id 15; only in the editions with the PSK option,
`docs/features.toml`), laid out like the DX list: a summary
line ("HEARD YOU (60 min): 23 reports, 14 countries"; "N+" when the reply was longer than the firmware
reads), a 24 px column header with the SORT button over the distance column (NEW / CLOSE), up to 20 rows
of one `font_jetbrains_10` label each (CALL, BAND, MODE, SNR, distance, AGE) and a footer with the source
and its age ("pskreporter.info, updated ..."), ending before the corner.

- When the list is empty the screen says why: off in Settings, no callsign, asking, refused (HTTP 429, with
  the wait), unreachable, waiting for the next update (PSKReporter's 5 minutes), or nobody heard you.
- Data: `services::PskManager` (`copy_rows()` under its lock, `is_dirty()`); the list is freed when no
  screen shows it, the 5-minute spacing stays.
- The screenshot build fills an empty list with made-up stations and hides distances.
- LVGL pool: about 30 KB at its peak, like the DX list (32 KB; measured 2026-12-04).

## Splash logos

- The splash shows a custom logo (`/logos/left.bin`, `/logos/right.bin`, uploaded in the web console)
  when the file passes `core::logo::header_valid`, else the built-in C array. A custom logo is
  centred where the built-in one is centred (left 50 x 50, right 30 x 60) and fits a 60 x 60 box.
- The browser converts (`data/www/logo.js`, same bytes as `png_to_bin_lvgl9.py --fit 60x60`); the
  device only checks and stores. LittleFS is mounted in `core::lvgl_fs_init()`, before the UI.
- Logos without transparency show their background as a box (checked 2026-11-04 with four club logos).
- **Preview** (v0.2.8): "Preview on the device" (`POST /api/splash/preview`) draws the same splash on
  `lv_layer_top()` for 10 s or until tapped, without a restart; cycling waits while it shows. When the
  LVGL pool has no 16 KB block (Weather, Settings), the dashboard opens underneath first.

## Themes

Every colour comes from the theme: `theme_color(TOKEN)` (`theme.h`). Never write `lv_color_hex()`
in a page or tile.

![Band conditions in Classic, Field Red, Terminal Green and E-Ink Light](pics/ui/band-conditions-themes.png)

There are two kinds of tokens:

- **Palette tokens** (`COLOR_BG_APP` ... `COLOR_BAND_DOWN`): each theme defines all of them in the
  `switch` in `theme.cpp`.
- **Semantic tokens** (`COLOR_TEXT_ON_ACCENT`, `COLOR_STATUS_OK`, `COLOR_BG_BUTTON`, ...): the
  `SEMANTIC[]` table gives Classic's exact colour and, for every other theme, the palette token to
  reuse. Add a semantic token when a new kind of element needs a colour none of the existing ones
  describes, not for a single widget.

| Use | Token |
|-----|-------|
| page background, tile background, borders | `COLOR_BG_APP`, `COLOR_BG_PANEL`, `COLOR_BORDER` |
| text, secondary text | `COLOR_TEXT_MAIN`, `COLOR_TEXT_MUTED` |
| highlight (current column, selected tab) | `COLOR_ACCENT_PRIMARY` |
| good / fair / poor (ratings, value quality) | `COLOR_BAND_GOOD`, `COLOR_BAND_FAIR`, `COLOR_BAND_POOR` |
| text on a coloured badge or button | `COLOR_TEXT_ON_ACCENT` (or the more readable of it and `COLOR_TEXT_MAIN`, see below) |
| neutral button, "no data" badge | `COLOR_BG_BUTTON` |
| status dots | `COLOR_STATUS_OK/ERROR/WARN/BUSY` |

Rules that keep all seven themes readable:

- **Contrast.** One text colour can't suit every badge in every theme (E-Ink Light's "poor" badge is
  light grey). `band_badge.cpp` picks whichever of `COLOR_TEXT_ON_ACCENT` and `COLOR_TEXT_MAIN` has
  the larger luminance difference from the badge.
- **Emphasis without new colours.** To de-emphasise, lower the opacity (`lv_obj_set_style_opa`, 60 %
  stays readable in the dark single-colour themes); to emphasise, underline with
  `COLOR_ACCENT_PRIMARY`.
- **Classic stays identical.** Classic is the reference look; a refactor must not change it (compare
  screenshots, see below).
- **Check every theme.** Capture the page in all seven themes before committing (below).

**Adding a theme:** add it to `enum ThemeId` before `THEME_COUNT`; raise `config::THEME_ID_MAX`
(a `static_assert` in `theme.cpp` reminds you); give it a `case` with every palette token in
`theme_color()` and a name in `theme_get_name()`; add the `<option>` to the theme list in
`data/www/index.html`; add it to `THEMES` in `tools/device_screens.py`; capture all pages.

## Privacy

Screens are photographed and shared. Never show a secret (admin password, WiFi password, API keys,
APRS passcode) in clear: show `******` and reveal it only on a tap, hiding it again after a few
seconds. Treat the WiFi name, IP and MAC address the same way on screens that are likely to be
shared. (The Network screen gets this in v0.2.4.)

## Screenshots

`tools/device_screens.py` captures pages over WiFi from a `cyd-screens` build (debug only, never
released). Its `PAGES` list must match `enum LocalPage` in order.

**Capture only new or changed screens**, in the themes the change affects (all seven when colours or
layout changed), and replace just those images in `docs/pics/` and the README. A full capture of
every screen is needed only when something shared changes (the shell, fonts, a theme's palette).

```bash
pio run -e cyd-screens -t upload
QRP_ADMIN_PW=... python3 -I tools/device_screens.py \
    --ip <device-ip> --out release/shots/now \
    --themes 0,1,2,3,4,5,6 --pages 0,9 \
    [--compare release/shots/before]
```

The `cyd-screens` build takes a 5 KB band buffer from the heap at the first capture (kept until
the next restart) and skips the automatic update check, which ran it out of memory (a manual check
still works). It has a little less heap than a release build once capturing: judge network
behaviour on the `cyd` build. The splash shot restarts the device and always shows the saved theme,
so take it once, not per theme.

## Web console

The console in the browser (v0.4; `data/www`, bundled at build time by `scripts/console_bundle.py`). The
owner's layout decisions (2026-12-10 and 2026-12-11):

- **One width.** The header, the bar under it, the menu and every page share one column (`44rem`); nothing
  runs to the window's edges except the header's background. Below 600 px the column is the screen.
- **Header:** ☰ (left), **QRPickle** (centred, large), search and the light/dark switch (right). Under it a
  bar: where you are (Dashboard › page) on the left, the CYD's status on the right, always shown ("All well"
  or a chip per thing that needs you, from `/api/status` `attention`).
- **Menu:** drops down under the header at the column's left edge, as tall as its entries. Its entries come
  from `docs/features.toml` (`[[menu]]` short names, the same as the CYD's menu) plus the fixed pages.
- **Settings:** generated from `docs/settings.toml`; a new setting goes there (and in `config_json`), never
  hand-written in `app.js`. Each setting has one control, in its group (owner 2026-12-14): **Needs you** first (the
  accounts and keys not set yet, settings.toml `account`, each a link), then Station, Location, Screen, Data sources,
  Network, Hardware, Login; every group folds, and a group's sections fold on their own. Secrets show "saved, ends in ••xy", never the value.
  Hardware holds one **Board** panel: the detected board's name and a link to the website's Check your board page
  (board choice, touch calibration and the report live there, over USB; the link carries the board's facts).
- **Battery and Credits** (owner 2026-12-17, to save LittleFS blocks): Battery shows the readings only, no charts;
  Credits is two lines and a link to the website's Credits page (`web-installer/pages/credits.html`, built from
  `THIRD_PARTY_NOTICES.md`), so the console carries no component list.
- **Footer:** QRPickle (repository) | version (its release) | the author's callsign (author's page).
- **Look:** light and dark (the browser's choice, or the switch), the colours in `style.css` `:root`.
- **The CYD's screens** (☰ → On the CYD; owner 2026-12-11): Spots (DX Cluster, POTA, SOTA and HamAlert in one
  table, filtered by source, band and mode), Weather, Band conditions, PSK (a table only: the map stays on the
  CYD), Satellites, APRS (tabs Radar | Stations (n) | Messages (n, where the edition has them); a click marks a station in
  every tab, a details line under the radar and the list shows it with QRZ and Message links; radar labels
  keep 14 px apart, nearest first, the marked one always).
  GPS is a separate status view backed by `/api/status` and `/api/gps/traces`. The data pages are read-only,
  from `GET /api/screen?id=` (`src/services/web_data.cpp`: the main loop builds each page's JSON; the
  row layouts are in its comments). Readings come metric and the console shows them in the CYD's units; times
  are the browser's. Their styles are `screens.css`, carried inside `app.js`, so the shell page stays small.
  Which edition shows which page: its option in `docs/features.toml` ([[option]] `WEB_*`, `PSK`, `SATELLITES`;
  `CYD_PAGES` in `core.js`). A page the edition doesn't have isn't in the menu or search, its Dashboard row links to
  settings instead, its address shows "Not in this edition", and `/api/screen` answers 404.
- **Screenshot** (📷 in the header, and a section on System; owner 2026-12-11, mockup B; option `WEB_SHOT`):
  `GET /api/screenshot` sends what the CYD shows as a 320 x 240 BMP, redrawn band by band as the browser reads it
  (`src/ui/web_shot.h`, 1.3-2.6 s); the browser saves it as a PNG named like the SD card's. Nothing is stored
  on the CYD. One at a time (503 while one runs). The SD card's own screenshots stay in the Portable edition.
- **Links:** a Dashboard row has one target, the whole row, named in its right-hand text ("2 min ago · Weather ›");
  no link points to the page you are on (a status chip there is plain text). Battery and GPS rows go to their own pages.
  Callsign links to qrz.com use `qrzUrl()` (keeps "/" literal). Long lists (APRS stations) scroll in their own box.
- **Size:** LittleFS gives each file whole 4 KB blocks. The console is two files: `index.html` under 4 KB
  compressed (`scripts/test_console_bundle.py`) and `app.js`; together at most 14 blocks
  (`scripts/check_fs_budget.py` fails the build). Measure before adding a page.
- A new console page needs a mockup and the owner's OK first, like a new CYD screen.

## Checklists

**Mockup of a new or changed screen** (before any code; owner 2026-12-03)
1. Draw it at 320 x 240 on the current screen (from its screenshot), then check it against this guide:
   glyphs (ASCII, Latin-1 letters, `LV_SYMBOL_` icons in the icons font only), the corner (nothing in
   x 256-319 of the bottom 22 px; footers end at x 250), about 50 characters per JetBrains 10 line,
   new status items are Status panel rows (not bar icons), header buttons in the page's own style, values through `core/units.h`
   (units in headers where space is short), tabs at least as wide as their longest label, privacy in
   screenshots.
2. Show it to the owner with the checks listed; build only after the owner's approval.
3. When it is built: screenshots of the new or changed screens, the README gallery and the screen tour
   (`docs/RELEASING.md` step 1b) in the same change.

**New page**
1. `src/ui/screens/x.{h,cpp}` with `draw_x_page(parent)`; state in one static struct; timers deleted
   on `LV_EVENT_DELETE`.
2. Add `PAGE_X` to `enum LocalPage` (after the last page, before `PAGE_TOUCH_CAL`, which tools open by
   name: the screenshot tool uses the numbers) and a branch
   with a title in `ui_navigate_local()`.
3. If it belongs in the menu: `DEST_X` in `sidebar.h`, an entry in `sidebar.cpp`, a case in
   `sidebar_selection_cb()`.
4. Data through a manager; no `lv_*` outside the main loop.
5. Keep the bottom-right corner free for the home button.
6. Add it to `PAGES` in `tools/device_screens.py`; capture it in all themes; add the screenshot to
   the README table. Later changes to the page: recapture only this page.

**New tile**
1. `src/ui/widgets/widget_x.{h,cpp}` with `widget_x_create(parent, size)`, panel style as above.
2. Place it in `draw_dashboard_page()`; tap opens its page.
3. Timer and pointers released on `LV_EVENT_DELETE`.
4. A user choice of content goes in `config::Config` + the web console (see `config_json.cpp`).

**New colour need**
1. Use an existing token if one describes the element.
2. Otherwise add a semantic token (Classic value + the palette token other themes reuse).
3. Capture all seven themes.
