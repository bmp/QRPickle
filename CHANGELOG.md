# Changelog

User-facing changes per release, newest first. Each section is also the release commit message (see `docs/RELEASING.md`).

## [Unreleased]

Before you update
- Update both parts, firmware first, then `littlefs.bin` through the web console's filesystem upload: the GPS page's
  trips are in the web console's files.

Added
- GPS (Portable): the TRACES tab lists your trips from the SD card; tap one to see it drawn with its distance, times
  and top speed, and tap the route for a point's time and speed. The web console's GPS page draws the trips too and
  saves one as GPX (map apps such as OsmAnd or gpx.studio) or CSV.

## v0.4.2 (2026-12-24)

GPS fixes like other trackers, the last fix kept across restarts, no home-position beacons in GPS mode (Portable)

Before you update
- Update both parts, firmware first (Cloud OTA or the web console's firmware upload), then, once it has run a
  minute with WiFi, `littlefs.bin` through the web console's filesystem upload (it keeps profiles and logos; a
  USB install erases them: back up first). The new GPS wording and setting help are in the web files.
- Portable edition with a GPS: in v0.4.1 the GPS page never showed a fix, so SD traces, the APRS beacon from the
  GPS and the movement state never started (your grid or manual position was used instead; nothing wrong was
  sent). After this update they start once the GPS has a good fix, outdoors or by a window.
- Portable edition, Position from › GPS: the APRS beacon no longer sends your configured (home) position when the
  GPS has no fix. It sends the live fix, or the last fix for up to 10 minutes while you are parked; otherwise it
  waits until the GPS has a fix again.
- Portable edition: the GPS counts you as moving (SD trace points, the faster moving beacon rate) only with 6 or
  more satellites in use. With fewer, under trees or in a closed box, it stays on the still rate.
- **GPS fallback** now defaults to **Latest GPS position**, kept across restarts (saved after you move about a
  kilometre; a factory reset erases it). A saved choice of "Configured grid / manual position" stays as it was:
  change it in Settings › Location › Position if you want the new behaviour.

Changed
- GPS (Portable): QRPickle now trusts the receiver's own fix, as other GPS projects and APRS trackers do: a fix
  with at least 4 satellites shows as a fix (grid square, weather and other lookups), and the APRS beacon and SD
  traces also need HDOP 5 or better. v0.4.1 also required 4 satellites at 20 dB-Hz and HDOP 3, which hid real
  fixes indoors, in the box and under trees. The GPS page says "Fix, HDOP high" when only the first holds.
- The GPS's last good fix is kept across restarts, so after a restart away from home the grid square, weather and
  APRS distances stay where you are until the next fix.

Fixed
- GPS (Portable): the receiver sends one satellite list per system (GPS, then GLONASS). v0.4.1 kept only the last
  one, so it counted only the GLONASS satellites, missed the strong GPS ones and never reported a fix. Every
  system's satellites are now kept (up to 32), "in view" counts them all, and an extra field newer receivers add
  at the end of a list is no longer read as a satellite.
- GPS (Portable): a box standing still under a weak sky could write points to the SD movement trace: with only 4-5
  satellites the receiver's speed and position wander together. Movement (the trace and the moving beacon rate)
  now needs at least 6 satellites in use.
- Web console GPS page: it said GPS time doesn't set the clock; it does when there's no NTP.
- Web console: a status or settings reply that didn't fit in memory at that moment was sent cut short (the page
  then showed nothing for that refresh); it now answers "busy" and the page tries again.

## v0.4.1 (2026-12-24)

Settings sorted into groups, a Battery page, GPS position, GPS page and GPS time (Portable), battery time-left fix

Before you update
- Update both parts, firmware first: the firmware (Cloud OTA or the web console's firmware upload), then, once
  it has run a minute with WiFi, `littlefs.bin`. The firmware and the web files go together: the new Battery page and the new Settings need
  both.
- Install the web files through the web console's filesystem upload: it keeps profiles and logos. A USB
  install erases saved profiles and uploaded logos: back up first.
- The web console's Settings are sorted again: every setting is in one place, in its group. The Accounts and keys
  page and the Common and Most changed lists are gone. Settings opens with **Needs you**: the accounts and keys
  not set yet, each a link to its place. Old `#/accounts` links open Settings.
- Grid square, latitude, longitude and altitude are now in Settings › Location. **Position from** (grid square,
  latitude and longitude, or GPS in the Portable edition) replaces the "Use latitude and longitude" tick box; your
  choice carries over.
- The web console's Board report (Settings › Hardware) now opens the website's Check your board page with the
  board's details filled in; the answers are given there (it needs internet, as GitHub does).
- The board choice and the touch calibration moved from the web console to the website's Check your board page
  (USB cable, Chrome or Edge): Settings › Hardware › Board now shows the board and links there, where there are
  also **Calibrate on the CYD** and **Reset to the board's values**. The Credits page moved to the website too
  (the console keeps the licence line and a link). The Battery page shows the readings without the 24-hour
  charts.
- Screen cycling can now include the GPS screen (Portable). If the firmware rolls back to v0.4.0 and you then
  restore a profile or backup saved with this version, check Screen cycling: the older firmware ticks every
  screen.
- The admin password is now in Settings › Login, and Services is now called Data sources.
- Portable edition with a GPS: positions for weather, band conditions, satellites and the other lookups can come
  from the GPS. If you choose **Position from** › GPS, the APRS beacon and SD traces only use a good fix and
  otherwise your grid or manual position (GPS fallback); nothing is sent from a poor GPS position.
- Portable edition with a battery monitor: below 30 % battery the CYD steps up to power save Saver, below 15 % to
  Max by itself (APRS and HamAlert stop, the status button shows the amber dot). Pick a level in the Status panel
  to keep your own, or turn it off: Settings › Raise it on a low battery.
- Power save Rover (Portable): if you pick Rover, below 15 % battery the CYD switches to **GPS only** by itself:
  WiFi off, so the web console can't be reached until you pick a level on the CYD's own screen.

New
- Web console, Weather › Local: the sensor's dew point, feels-like, a condensation warning (gear brought in from the
  cold), sea-level pressure and its change over 12 hours, and charts of the last 12 hours
  (temperature with dew point, humidity, pressure; one reading every 15 minutes, kept since the last restart).
- Power save (Status panel › POWER SAVE, Settings, web console): Off, Saver (backlight up to 50 %, sleep after
  5 min) or Max (backlight 25 %, sleep after 1 min, no screen cycling, WiFi modem sleep, weather 3x less often,
  APRS and HamAlert stopped).
- Power save Rover, for the road: backlight up to 50 %, sleep after 1 min, no screen cycling, WiFi modem sleep,
  weather 3x less often; APRS, HamAlert and the GPS stay on, and the APRS beacon goes every 5 min while the GPS
  says you are moving (30 min when parked). Below 15 % battery it becomes GPS only: WiFi off, the GPS keeps the
  clock and the trace.
- A battery monitor with no battery on it now shows "not connected" instead of a reading, and no longer steps
  power save up by itself.
- Web console: the APRS page has tabs, Radar, Stations and Messages, with one line of details for the station
  you pick (QRZ, Message); names on the radar no longer overlap.
- Web console: a Battery page (Portable): the reading now (voltage, level, current), the time left, the lowest
  level and the charge used and charged over the last 24 hours, from the battery monitor.
- GPS (Portable): the CYD reads the position, speed and course. A GPS page on the CYD lists satellites in view,
  the last position and its age, and movement. The System screen shows the grid square in use and whether it is live,
  last known, a fallback or ignored.
- Position from › GPS uses a live position. When there is no fresh fix, the **GPS fallback** is your grid or manual
  position, or the latest GPS position of this start (kept in memory only; it isn't saved).
- **Ignore GPS in software** makes the CYD pass over the GPS. It doesn't switch the receiver off or save power.
- GPS movement traces: while you move with a good fix, points are written to `/qrpickle/gps_trace.csv` on the SD
  card, at a limited rate. Standing still or a weak signal writes nothing. A full trace (64 KB) is kept as
  `gps_trace.1.csv` when a new one starts.
- Time from the GPS and the clock module: the CYD takes the time from NTP first, then the GPS, then the clock
  module's backup. The Status panel, the System screen and `/api/status` show the source.
- The System screen updates every 5 seconds and redraws only the boxes that changed.
- The splash shows the CYD's own parts and the optional ones side by side; the web console's System page also
  lists the battery, clock and GPS.

Fixed
- Battery: the time left is no longer shown from old readings when the monitor has stopped answering.
- Battery page: when the history can't be copied (low memory), it still shows the monitor and its current reading.
- Uploading the web files soon after a firmware update no longer rolls the new firmware back: a restart you ask for
  (web files, Reboot, a new WiFi network) no longer counts as a failed start.
- The GPS page's text has more contrast.
- The temperature sensor is read on the main loop only and set up with a time limit, and a missing one is retried
  (`/api/board` says why it is missing).

## v0.4.0 (2026-12-11)

Three editions, a new web console that also shows the CYD's screens, more room for firmware (one USB install from v0.3)

Before you update
- v0.4 changes how the CYD's flash is divided (more room for the firmware, less for files), so updating from
  v0.3 takes one install over USB from the website; don't use Cloud OTA or the web console's firmware upload
  for it. Your settings, WiFi and passwords stay (don't tick "Erase device"); saved profiles and uploaded logos are
  erased: download a backup first (Profiles → Backup and Restore, with "Include passwords and keys") and
  restore it afterwards. A v0.3 CYD's Cloud OTA keeps saying v0.3.9 is the newest: v0.4 is only on the website's
  installer, which now asks for the edition (Shack is the usual one). If a v0.4 firmware does reach a v0.3 CYD
  (the old web console's upload), it runs and its Status panel says "FLASH LAYOUT: old": install over USB once.
- Auto brightness now works the right way round: brighter in a bright room, dim in the dark (until v0.3.8 the
  screen got brighter in the dark). If you set it to suit the old behaviour, check it once after updating.
- The CYD keeps at most 6 profiles (the space for files is smaller in this version). Restoring a backup with
  more restores the first 6 and names the rest, which stay in the backup file; delete profiles you no longer
  need before making that backup, or choose which to restore later by deleting others first.
- The APRS radar has a new layout: the radar with the nearest stations listed beside it; tap a row, or the radar
  near a station, for its details. "< APRS" (bottom right, beside home) goes back to the APRS screens, and the
  menu button stays at the top left.
- The web console is new: a Dashboard, then pages for Accounts and keys, Settings (grouped and searchable, the
  common ones first), Profiles, Updates, System and Credits, opened from the ☰ menu; light or dark. Settings
  have moved from the old tabs: Settings › Network holds WiFi, the device name and the admin password; Settings ›
  Screen › Start screen logos the splash logos; System the SD card screenshots. The USB install above brings
  the new web files; a CYD updated by firmware alone keeps the old console until its web files are updated.
- The web console also shows the CYD's screens (☰ → On the CYD): Spots (DX Cluster, POTA, SOTA and HamAlert in one
  table), Weather, Band conditions, PSK, Satellites and APRS, in the Shack and Portable editions. While its Spots page is open, the CYD keeps the DX Cluster connected and downloads POTA
  every 2 minutes even when it shows another screen (SOTA spots come from the xOTA screen); while its PSK page is
  open, PSK downloads at most every 5 minutes. They stop about a minute after the page is closed.
- Three editions, by use: **Shack** (the usual one, a plain CYD at home), **Portable** (with the v0.4 add-on
  modules) and **Mini** (the smallest: no satellites and none of the CYD's screens in the web console). A screen
  or setting an edition leaves out isn't shown; its settings stay stored, so switching editions keeps them.
- SD card screenshots are now in the Portable edition only. In Shack (the usual edition) and Mini, holding the home
  button goes home like a tap, and System shows the SD card as "not in this edition"; screenshots you took stay
  on the card. Take screenshots from the web console instead: its 📷 button (at the top of every page, and on
  System) saves what the CYD shows as a PNG in your downloads, in every edition.
- The web console checks a file before installing it: another edition or an older version asks once, and a v0.3
  firmware or a v0.3 `littlefs.bin` (another flash layout) is refused before anything is written.
- Building QRPickle yourself now needs Node.js and npm (the web console is made smaller at build time;
  docs/DEVELOPMENT.md).
- For your own tools reading `/api/status`: `mem.heap_min_free` is now the lowest free memory actually measured.
  The figure it showed before (ESP-IDF's worst case, which could read a few hundred bytes while the real lowest
  was ~18 KB) is `mem.heap_min_worst`, and `mem.alloc_failed` counts memory requests that really failed.

## v0.3.9 (2026-12-10)

Newer ESP32 framework (Arduino core 3.3.13), quicker PSK Reporter downloads, DX memory freed, web console reloads when busy

Before you update
- Update both parts, firmware first: the firmware (Cloud OTA or the web console's firmware upload), then, once
  the CYD has run for a minute with WiFi, `littlefs.bin`. The files bring the web console's reload while
  the CYD is busy (below), their version and the About tab's software list; until they are updated, the
  start-up and System screens show their version in amber.
- Install `littlefs.bin` through the web console's filesystem upload (System Info, Wireless Maintenance): it
  keeps profiles and logos. A USB install from the website erases saved profiles and uploaded logos (settings
  stay unless "Erase device" is ticked): back up first, see
  [Back up before updating the files](https://quixotic.bharathpalavalli.com/QRPickle/manual/#back-up-before-updating-the-files).
- After the file upload, reload the web console (Ctrl+F5, or Cmd+Shift+R on a Mac) so the browser doesn't
  show the old page.
- If the new firmware fails its start-up check and goes back to v0.3.8 after the new files were installed,
  the start-up and System screens show the files' version in amber and the web console asks to update the
  firmware; everything else works. Updating the firmware first avoids this.
- Coming from v0.3.7 or older: also read the "Before you update" lists of the releases you skip, in the
  [changelog](https://github.com/bmp/QRPickle/blob/main/CHANGELOG.md) (v0.3.8 moved Settings to the menu and
  shows Open-Meteo weather when OpenWeather has no key; v0.3.7 brought backups with passwords and keys).

Changed
- The firmware runs on Arduino core 3.3.13 / ESP-IDF 5.5.6 (was 3.3.12), with the framework's latest fixes.

Fixed
- PSK Reporter: a download takes about 2 seconds instead of 5. The end of the reply wasn't noticed, so each
  download waited 3 seconds more, writing "Bad file number" lines to the USB log, and other downloads waited
  for it.
- DX cluster: when the cluster closed the connection, the connection and its memory stayed open until the DX
  page was opened again.
- Web console: opened while the CYD was downloading (for example its update check 2 minutes after a start), it
  could stay blank until reloaded by hand (since v0.3.7). The page now waits and reloads by itself; for the
  console's own files this needs the new `littlefs.bin`.

## v0.3.8 (2026-12-08)

One status button, a System screen, weather without an OpenWeather key, icons in the theme's colours, two restart fixes

Before you update
- Update both parts, firmware first: the firmware (Cloud OTA or the web console's firmware upload), then, once
  the CYD has run for a minute with WiFi, `littlefs.bin` (the web console files changed: icons, About,
  System Info). Until the files are updated, the start-up and System screens show their version in amber.
- Install `littlefs.bin` through the web console's filesystem upload (System Info, Wireless Maintenance): it
  keeps profiles and logos. A USB install from the website erases saved profiles and uploaded logos (settings
  stay unless "Erase device" is ticked): back up first, see
  [Back up before updating the files](https://quixotic.bharathpalavalli.com/QRPickle/manual/#back-up-before-updating-the-files).
- After the file upload, reload the web console (Ctrl+F5, or Cmd+Shift+R on a Mac) so the browser doesn't
  show the old page.
- If the new firmware fails its start-up check and goes back to v0.3.7 after the new files were installed,
  the weather icons show blank on v0.3.7. Updating the firmware first avoids this.
- Settings has moved: the gear in the top bar is gone. Open Settings from the menu, or tap the status button
  left of the clock.
- OpenWeather chosen without a key now shows weather from Open-Meteo. Open-Meteo's free service is for
  non-commercial use only: a device sold or used commercially should add its own OpenWeather key.

New
- One status button in the top bar, left of the clock, instead of the settings, WiFi, thunderstorm, sleep,
  cycling and update icons. It shows WiFi, and an amber dot when something needs a look (no WiFi, a
  thunderstorm, a firmware update). Tap it for the Status panel: WiFi (Network), a thunderstorm (Weather,
  which silences the LED), an update (Cloud OTA), screen cycling (Pause or Resume), and Sleep, Settings and
  Close.
- System screen (menu, System): the sensor, SD card, screen, touch, the weather service in use (amber when
  OpenWeather is chosen without a key), uptime, the last restart's reason, memory and the web console files.
  The v0.4 parts (battery, clock, GPS) are listed as "not checked yet". The web console's System Info tab
  gains a Weather Source card.
- After a crash, the device's status data (`/api/status`) shows where the firmware stopped, so a restart
  can be traced without a USB cable.

Changed
- OpenWeather chosen without a key: the weather now comes from Open-Meteo instead of staying empty. The
  weather tile and the Weather screen name the source in use; the web console's System Info tab (Weather
  Source) and the start-up screen say the key is missing.
- Open-Meteo's free service is for non-commercial use only: a CYD sold or used commercially should use
  OpenWeather with its own key (web console, setup guide, README).
- Screen cycling: Resume in the Status panel starts cycling at once (before, the tap itself paused it for 2
  minutes).
- Licences: the copyright line carries the owner's full name (licence, About, website). Every component's
  licence text is now in `LICENSES/`, which the release zip and the website (licenses/) include, with where
  to find the LGPL libraries' exact sources. TFT_eSPI's licence is corrected (FreeBSD and MIT), and newlib,
  the GCC runtime libraries and LittleFS are listed. The manual links to the CYD pinout picture instead of including
  it (its licence doesn't allow that). Forks and resellers build without the Bangalore Amateur Radio Club
  logo (`-DQRP_NO_CLUB_LOGO`); pull requests from others wait for a contributor agreement (CONTRIBUTING).
- Weather icons: Erik Flowers' Weather Icons (open licence) replace OpenWeather's pictures. They follow the
  theme's colours like the rest of the screen (Field Red and E-Ink included), as do the weather tile's sensor
  and globe icons (they were dark blue and hard to see) and the splash screen's amateur radio symbol. The
  icons are now built into the firmware: the files partition holds 80 KB less.
- Start-up screen: the weather line says "no key" when OpenWeather has no key (it was cut off).

Fixed
- Restarts when opening a dialog (the new status panel most often) over a busy screen such as Band
  Conditions: dialogs no longer draw through an 8 KB buffer, and the page under the status panel isn't
  redrawn while it is open.
- Restarts after scanning for WiFi networks: the list stayed in memory after leaving the Network screen,
  and each scan added another. The list now closes with the screen and shows the strongest 10 networks.
- Settings: the tick boxes and the Calibrate button follow the theme (they were blue in every theme; E-Ink
  Dark showed ticked boxes empty).
- Dialog buttons in E-Ink themes were blank.
- Settings: tapping Settings in the Status panel while Settings was open built a second copy over the first
  (a restart was likely); the panel now also hides Settings underneath it, as it does other screens.
- Screen cycling: Resume no longer makes cycling leave Settings, the menu or APRS messages (unsaved edits
  in Settings were lost).
- The crash record now also keeps watchdog crashes.
- System screen: the uptime counts past 49 days.

## v0.3.7 (2026-12-07)

Open the web console at http://qrpickle.local, more memory for downloads, HTTPS errors as codes

Update with Cloud OTA or the web console; your settings stay. Also update the web console files (littlefs.bin,
System Info tab) for the Device Name setting, the busy retries and backups with passwords and keys. Back up
first: [Back up before updating the files](https://quixotic.bharathpalavalli.com/QRPickle/manual/#back-up-before-updating-the-files). For this update: install the firmware first, then
back up over USB (the website's Set up over USB page), then upload littlefs.bin. The older web console doing
this upload keeps profiles and logos but not the passwords and keys saved in profiles: restore them from the
backup (Profiles tab, with its passphrase). Installing over USB erases profiles and logos.

New
- Backups with passwords and keys, encrypted with a passphrase: in the web console (Profiles, Backup and Restore,
  "Include passwords and keys"; the CYD encrypts them) or over USB on the website's Set up over USB page (your
  browser encrypts them; the passphrase never reaches the CYD). Files work both ways. The web console's
  filesystem upload now keeps the passwords and keys saved in profiles too. Needs the web console files.
- Open the web console at http://qrpickle.local on most computers and many phones, instead of typing the
  address (the address on the Network screen still works everywhere). It shows up in network device lists
  (Bonjour, Avahi) as a web page, and costs 6 KB and no memory while running. The CYD also tells your router
  its name. Where `.local` can't work (some Android phones, Flatpak browsers): the setup guide.
- Device Name (Basic Settings): your own name instead of qrpickle, for example shack-cyd. Two CYDs with the
  same name on one network sort it out: each later one adds the end of its hardware address, for example
  qrpickle-3f2a, the same on every start (System Info shows the address in use).
  Profiles keep each CYD's own name.

Changed
- The Network screen shows the address to open (http://qrpickle.local, or the CYD's address until the name
  is confirmed), with the web login in the box's title.
- More memory for downloads while screens cycle: the DX cluster connection closes whenever the DX page goes,
  cycling included, and its list is kept in a separate memory, so the page still shows the last spots at once
  on the next visit.
- HTTPS errors show mbedTLS's code, for example "TLS -0x2700" (certificate check failed), instead of a
  sentence: the texts took 16 KB of the firmware. Every code is listed in the debugging guide.
- Text is drawn with 4 shades per letter edge instead of 16: 14 KB smaller firmware (room for later
  features), hardly visible on the screen.

Fixed
- The satellite feed no longer fails for days when one of GitHub's addresses is unreachable from your internet
  provider: each name lookup now returns up to four addresses, and the next one is tried.
- The web console asks again by itself when the CYD is busy with a download (it answers "busy" more often now:
  the satellite feed's download needs more memory than allowed for). Needs the web console files (littlefs.bin).
- A theme chosen in the web console or by a profile now recolours the page on the screen too, not only the top bar
  and menu.

## v0.3.6 (2026-12-05)

Screenshots to the SD card, a world map, one look on every screen, steadier memory during downloads

Update with Cloud OTA or the web console; your settings stay. The web console's new SD card section also needs
the web console files (littlefs.bin, System Info tab).

New
- Screenshots to the SD card: hold the home button for 2 seconds on any page, or use the web console's System
  Info tab (Take screenshot, Download latest, List). They are saved as
  /qrpickle/screenshots/qrpickle-20261204T200923-v0.3.6.bmp (local time) on the card (FAT32).
- World map (menu Map): night and twilight, the sun and your station (GREYLINE), the ISS's track for the
  next 90 minutes and its next pass (ISS), and the stations that heard you on PSKReporter by band (PSK).
  The land outlines come from Natural Earth and are built in: no card needed.
- When the screen doesn't answer its ID read, the start screen, the web console and the Check your board page
  name the boards to try.
- The board list names who reported each board first.

Changed
- One look on every screen: the same tabs, table header buttons, striped rows and footer (what and where on
  the left, how old on the right). The Network screen shows its details in boxes; HamAlert and Cloud OTA say
  plainly what is happening ("No alerts yet", "Up to date", "Install update").
- Screen titles are the menu's names (APRS, HamAlert, Cloud OTA, PSK, Bands, Map).
- The home button is on every page, the dashboard, the APRS radar and APRS messages included, always in the
  same corner.
- Screen cycling waits while a download is running, then moves on.

Fixed
- The web console no longer lets a request in just as a download starts when the download would then run
  short of memory (the update check fell below 1 KB in a stress test); it answers "busy" and the browser asks
  again. The satellite feed waits for more free memory before it starts.

## v0.3.5 (2026-12-04)

Weather without a key (Open-Meteo), automatic time zone, PSK "who hears me", several WiFi networks, DX spots at once

Update with Cloud OTA or the web console; your settings stay. The web console's new settings (weather source,
time zone, WiFi networks, PSK) also need the web console files (littlefs.bin, System Info tab): the Cloud
Updates screen now says when those files are older than the firmware.

New
- Weather from Open-Meteo, no API key needed (the default for new installs; a CYD that already uses an
  OpenWeather key keeps it). The forecast starts at the current hour.
- Time zone from your location, summer time included (web console: Automatic from my location; on for new
  installs). Offsets like +5:45 work.
- Station altitude (web console, Station): your sensor's sea-level pressure on Weather NEARBY and the altitude
  on LOCAL; when empty, the ground height from Open-Meteo.
- PSK screen (menu): who heard your signal on PSKReporter in the last 15, 30 or 60 minutes, with band, mode,
  signal report, distance and age. Only your callsign is sent, at most every 5 minutes.
- Up to 5 WiFi networks (home, phone hotspot, club): the CYD joins the first one in range, in your order, and
  moves on when one refuses the password.
- The DX list fills with the cluster's latest spots (up to 2 hours old) as soon as it connects.
- The web console warns when its files don't match the firmware.
- Board list: the ESP32-2432S028R with only a USB-C port, e.g. Elegoo's (issues #31, #34; it reads like the
  original, so choose it on the Check your board page).
- The start screen shows the screen controller QRPickle drives (PANEL), with "?" when the screen doesn't
  answer, so a wrong board choice is easier to spot.

Fixed
- Weather for a station set up with a grid square only used the factory position (Bengaluru).
- A thunderstorm forecast 2 hours ahead could raise the alert as "now".
- The start screen said "SCREEN no answer" for ILI9341 screens, which answer only one of the three ID reads.
- Capacitive touch (GT911 boards): the touch test on the Check your board page works now, and touch follows the
  chip's own range and the orientation saved for the picture (issue #30; not yet tried on such a board: please
  report how it behaves).

Changed
- About 42 KB smaller firmware (C++ exceptions off), leaving room for the new features.

## v0.3.4 (2026-12-04)

Check your board from the website: backlight, picture, colours, touch and LED, with a fix for mirrored or miscoloured screens

Update with Cloud OTA or the web console. The checks run from the website's Check your board page with the CYD
connected by USB (Chrome or Edge). The web console's board report includes the orientation once its files
are updated too (littlefs.bin, System Info tab).

New
- Check your board (a new page on the website, next to Set up over USB): switch the backlight off and on; show a test pattern and try
  the four orientations until TOP reads right, then save it for the board (fixes a mirrored or upside-down
  picture); colour squares with four colour settings (red and blue swapped, inverted), saved the same way;
  a touch test shows where the CYD reads each tap; each LED pin lit on its own. A failed check lists the
  boards of the same size to try. The board report includes the answers and the saved settings.
- Factory reset clears the saved orientation and colours too.

## v0.3.3 (2026-12-03)

Spots sorted by distance, nearby APRS weather, thunderstorm alerts, touch calibration, more memory and a factory reset

Update with Cloud OTA or the web console; your settings, profiles and logos
stay. The web console's new cycling list and touch calibration card also need
the web console files (littlefs.bin, System Info tab).

New
- DX, POTA, HamAlert and APRS lists sort NEW (newest first) or CLOSE
  (closest first). POTA lists the 30 newest spots.
- SOTA fills its list with the spots of the last 2 hours as soon as it
  connects, instead of waiting for new ones.
- APRS watch list: callsigns you follow are listed first, heard from
  anywhere, and the LED blinks green when one is heard.
- Weather NEARBY tab: the nearest APRS weather stations next to your sensor
  and the online weather.
- Thunderstorm alert: a lightning icon in the status bar and an amber LED
  blink when a storm is reported or expected soon; tap the icon to silence it.
- Band Conditions VHF tab (aurora, E-skip), with whether HAMQSL covers your
  area.
- Doppler in the satellite pass details: what to tune at rise, overhead and
  set, and now during a pass.
- Touch calibration for resistive boards: Settings, Touch, Calibrate, or the
  web console; untested boards offer it at their first start.
- Screen cycling can show every screen and tab (HamAlert, APRS stations,
  Satellites, each Weather and Band Conditions tab).
- Factory reset: hold the BOOT button; a 5-second countdown on screen
  (release to cancel), then settings, profiles and logos are erased.
- The start screen lists the hardware it found, and the screens adapt to it
  (no sensor, no light sensor).
- The LCDWIKI E32R28T (ESP32-32E 2.8") is in the board list; choose it on the
  Set up over USB page (it reads like the ESP32-2432S028R).
- The menu has three columns; Propagation is now Bands.

Fixes
- Opening Settings, or switching Weather tabs, could restart the board (out
  of display memory).
- More free memory during downloads (IPv6 off, TLS buffers allocated as
  needed, smaller file buffers), so downloads fail less on a busy CYD.
- APRS: a long station list could crash the board; positions set by grid
  square only were ignored for distances and the range filter; 9-character
  calls were cut; the RADIOS filter never matched.
- The fallback DX cluster (dxc.w6bgr.com) no longer exists: devices still
  using it switch to gb7djk.dxcluster.net.
- A watch list or location change reaches APRS-IS at once.
- The APRS beacon no longer sends empty sensor values without a sensor.
- Compass directions between 341 and 348 degrees were wrong.

## v0.3.2 (2026-11-25)

QRPickle knows which CYD it runs on: one board list, detection at start-up or your choice, reports for untested boards

Update with Cloud OTA or the web console; your settings, profiles and logos
stay, and the 2.8" board looks exactly as before. On the first start it asks
once whether the detected board matches the number printed on the back. The
web console's new Board section also needs the web console files
(littlefs.bin, System Info tab).

New
- Boards: QRPickle reads the screen's ID at start-up and drives that board's
  own pins: tested on the ESP32-2432S028R (2.8"), and listed from the makers'
  data for the 2.8" one-USB and ST7789 versions, the 2.4" and 3.2" CYDs (R and
  C), the 3.5" ESP32-3248S035 (R and C) and the Guition JC2432W328C. Bigger
  screens show the dashboard centred. The board list: docs/BOARDS.md.
- Choose the board yourself (check the number on the back): in the web
  console (System Info, Board), on the website's Set up over USB page, or on
  the CYD when it asks. If your choice doesn't match the screen, QRPickle warns
  and lets you keep it.
- Untested boards ask once for a short report: the web console, the Set up
  over USB page or a QR code on the CYD opens GitHub's board report form with
  the board's details filled in.
- The installer asks you to check the number on the back before installing.
- The SOTA tab says it's live and waiting for spots (the SOTA cluster only
  sends spots posted after you open the tab).
- The web console's About tab lists the software QRPickle is built from.

Fixes
- With the screen timeout at 0 (manual sleep only), automatic brightness from
  the light sensor never ran.
- No stripes or leftover pictures on the screen while the CYD starts.
- The original one-USB 2.8" CYD gets its own colour settings: v0.3.1 used
  the USB-C version's inverted colours on every board.

## v0.3.1 (2026-11-20)

Set up over USB, your own units and clock (°F, inHg, mph or knots, miles, 12-hour time), accented names

Update with Cloud OTA or the web console; your settings, profiles and logos
stay, and the display stays metric until you change it. The web console's
new settings also need the web console files (littlefs.bin, System Info tab).

New
- Units (asked for in issue #25): temperature in °C or °F, pressure in hPa
  or inHg, wind in m/s, km/h, mph or knots, distance in km or miles, set in
  the web console (Basic Settings; untick "Metric units" to choose). Every
  screen and the web console's System tab follow them; profiles keep them.
- Local clock in 12- or 24-hour form (web console). UTC stays 24-hour. In
  12-hour form the status bar shows "2:05" and the clock tile "2:05 PM".
- Set up over USB: right after installing, the website's "Set up over USB"
  page (Chrome or Edge) sends your callsign, location, units, WiFi and keys
  to the board over the USB cable, without joining its setup hotspot.

Fixes
- Accented letters (É, ñ, ü) in park, city and ARISS event names showed as
  boxes ("□cole"); the text fonts now include them.
- The OpenWeather tab's temperature unit no longer overlaps three-digit or
  negative temperatures.
- New WiFi details now take effect at once: saving them (web console,
  device Settings or a profile) restarts the board so it joins the network.
  At first setup the board used to stay in its hotspot until restarted.
- An accented letter cut off at the end of a long name or comment no longer
  shows as a box.
- After a restart, a router that refused the first connection attempts no
  longer leaves the board waiting 20 seconds and then opening its setup
  hotspot: it tries again every few seconds until the router accepts it.
- An own satellite feed (web console, Satellites) written with spaces after
  ':' (valid JSON, e.g. "sats": [) was rejected; the device now reads it.

## v0.3.0 (2026-11-08)

New platform with security updates, POTA spots load again when you open xOTA, faster WiFi recovery, and data that says how old it is

Update with Cloud OTA (from v0.2.8) or the web console; your settings,
profiles and logos stay. This release moves to a newer platform (Arduino
core 3 / ESP-IDF 5): going back to v0.2.x needs a web console upload of
that version.

New
- Weather (OpenWeather tab) and xOTA (POTA tab) say how old their data is
  ("updated 5 min ago"), in the warning colour when it is stale.
- The firmware runs on Arduino core 3.3.12 / ESP-IDF 5.5, which still gets
  security fixes (TLS included); v0.2.x used a platform that no longer
  does.

Fixes
- Opening xOTA by hand never loaded POTA spots while HamAlert or APRS-IS
  was on (since v0.2.8; screen cycling still worked).
- Leaving xOTA no longer reconnects the DX cluster in the background
  (it held about 5 KB of memory for nothing).
- After a missed WiFi connect at start-up the device tries the saved
  network every 15 seconds for 5 minutes (was every minute), and the log
  says why the connection failed.
- HamAlert, APRS-IS and the DX and SOTA clusters notice a dead connection
  (after a router restart, for example) and reconnect, instead of looking
  connected with no data. The Spots page reconnects DX while it is open.
- More free memory for downloads: unused spot lists are freed, task stacks
  are sized from measurements, and downloads no longer start while
  another one is running.
- The satellite feed download can no longer hang (it waited for the
  server to close the connection).
- When a server has several addresses and one doesn't answer from your
  network, the device tries the next one. The satellite feed failed now
  and then because one of GitHub's addresses was unreachable from some
  networks; Cloud OTA and every other download now do the same.

For developers
- /api/status: `fresh` (age, failures and state per data source); free
  stack of the network and timer tasks.
- docs/DATA_FLOW.md lists every download and background job; its table is
  generated from src/services/sources.h and checked by the build.
- Building needs Python 3.14 or older and PlatformIO 6.2.0, also inside
  pioarduino's own environment (docs/DEVELOPMENT.md).

## v0.2.8 (2026-11-07)

Downloads work while screens cycle, no crash on the xOTA screen, and a splash logo preview

Update with Cloud OTA (from v0.2.7) or the web console. The web console
files changed (the preview button): also upload littlefs.bin in the web
console, which keeps your profiles and logos.

New
- Web console, Splash Logos: "Preview on the device" shows the start screen
  with your logos for 10 seconds (or until you tap it), without a restart.
- GitHub: security policy (report vulnerabilities privately), contributing
  guide, code of conduct, accessibility notes, and issue and pull request
  templates.

Fixes
- The device could restart on the xOTA screen while the web console was
  open: the web server ran out of memory during the login. It now turns a
  request away when memory is low instead.
- While screens cycle, POTA spots, the satellite feed and the update check
  download again (they all failed for memory, also in v0.2.7). Measured on
  the device over 2 x 30 minutes of cycling: every download OK (was none).
- Turning cycling off while the DX cluster was connected in the background
  left it running unread, and its spots filled the memory (20 KB within
  minutes). It now disconnects.
- HamAlert and APRS-IS stay connected during downloads instead of
  reconnecting after each one (the reconnects split the free memory).
- xOTA and APRS lists use less screen memory (xOTA 49.5 -> 33.5 KB,
  APRS 44.1 -> 33.9 KB), so the screen memory pool is 16 KB smaller and that
  memory goes to downloads.
- The device could restart (watchdog) when a weather update was due while
  another download was running: the screen waited for the network for up to
  40 seconds. Weather now tries again 30 seconds later instead.
- A firmware or filesystem upload in the web console failed ("Could Not
  Activate The Firmware" or "SESSION_ABORTED") when the upload before it had
  been cut off. Each upload now starts clean.
- Switching APRS-IS on or off in the web console (or with a profile) takes
  effect at once; it used to wait for a restart.
- A download that never finishes can no longer keep the device off the
  network: after 3 minutes the device restarts and /api/status names the
  task that was stuck.
- The log no longer reports a skipped weather update as "OK".

For developers
- /api/status: memory per download job, fragmentation, screen memory per
  page, refused web requests, the reset reason, the background connections
  (links), and the task behind a network-lock restart; [HEAP] lines trace
  the boot.

## v0.2.7 (2026-11-04)

Cloud OTA can install updates again

Updating from v0.2.6 or earlier: upload firmware.bin in the web console
(System Info, firmware); settings are kept. Cloud OTA on those versions finds
the update but can't install it (this release fixes that). From v0.2.7 on,
Cloud OTA installs updates by itself. The web console files are unchanged
(no littlefs.bin needed).

Fixes
- Cloud OTA: installing an update failed right after the download started
  ("No Error"): with the HTTPS connection open, the device had no 4 KB left
  for the updater. The updater now reserves its memory first. Checked on the
  device: download, SHA-256 check, install and restart into the new version.
- No error lines in the log when no custom splash logo is set.

## v0.2.6 (2026-11-04)

Your own splash logos, cycling order, saved-secret hints, a lighter DX page; theme and LED fixes

Updating from v0.2.5: Cloud OTA (device or web console) or upload firmware.bin;
settings are kept. Then upload littlefs.bin (web console: System Info, "LittleFS
Storage Image") for the new web console. Download a backup first (Profiles,
Backup and Restore): this first update still runs from the old console, which
erases profiles. From v0.2.6 on, the console keeps them. On v0.2.5 the update
check often fails (fixed in v0.2.6) but retries every 10 minutes until it gets
through; uploading firmware.bin in the web console works at once.

New
- Splash logos: your own logo left and/or right of the title on the start
  screen (a club logo, a callsign badge). Upload any image in the web console
  (System Info, Splash Logos); it is scaled into 60 x 60 in the browser, with a
  preview. Kept across updates and included in backups. A PNG with a
  transparent background looks best.
- Screen cycling in your order: the web console lists the screens with up and
  down arrows.
- Saved passwords and keys show their last 2 characters in the web console
  ("saved, ends in ••4f"; only for 6 or more characters), and each has a
  Clear button. Backups still contain no secrets.

Changes
- A filesystem update in the web console keeps your profiles and logos: it
  saves them first and writes them back after the restart (profiles without
  their own passwords and keys, as with a backup).
- Backups include your splash logos.
- The weather icons are 36 x 36 (were 40 x 40): each fits one 4 KB block of
  the filesystem, which frees 72 KB.
- The DX Cluster page says what it is doing ("CONNECTED: waiting for
  spots...") instead of showing an empty list, and needs much less memory
  (one line per spot).
- Home and refresh are in the same place on every page (bottom right), and
  nothing else sits under them.
- The satellite feed is retried after 2 and 5 minutes when a download fails
  (it waited 15); its sources are a list (AMSAT orbits when CelesTrak is down).

Fixes
- Cloud OTA can check for updates again: the certificate check ran out of
  memory during the connection and failed almost every time (also on v0.2.5).
  The certificate is now checked between two connections, with the memory
  free; the security is the same.
- Changing the theme now recolours the whole screen at once: the background,
  the home button and the menu kept the old theme until a restart (in E-Ink
  Light the home icon was faint and the Network page unreadable).
- The status LED stays amber while the setup hotspot is up, as documented; it
  used to go dark at the end of the start-up.
- Opening a page while Settings was open left Settings on top.

## v0.2.5 (2026-10-12)

Satellites and SSTV, screen cycling, more settings on the device; more free memory

Updating from v0.2.4: Cloud OTA (device or web console) or upload firmware.bin;
settings are kept. The new web console settings (screen cycling, satellites)
also need littlefs.bin (web console: System Info, "LittleFS Storage Image").
Writing the filesystem erases profiles, so back them up first (Profiles,
Backup and Restore).

New
- Satellites screen: the next passes of popular amateur satellites over your
  station (FM, linear, SSTV, voice beacons, optionally APRS), with times,
  directions and frequencies; ISS SSTV events and ARISS school contacts, with
  whether the ISS is above your horizon for a contact. Passes are computed on
  the device from orbits updated every 6 hours; your location is not sent.
- The status LED blinks purple before an ISS SSTV or school-contact pass (30
  minutes ahead by default) and breathes during it. Configurable in the web
  console, switchable on the device.
- Screen cycling: chosen screens in turn (10 seconds each by default). A touch
  pauses it; it resumes after 2 minutes. An icon in the status bar shows it
  and pauses or resumes it.
- Device Settings: APRS, screen cycling and pass alerts on/off.
- Web console: automatic brightness (light sensor) on/off.
- A page about the satellite feed on the project site.

Fixed
- The automatic update check failed for lack of memory; about 16 KB more
  memory is free while running.
- APRS sent a position beacon on every reconnect.
- xOTA showed an empty POTA list without a word when the download failed.
- The APRS beacon tab's status line ran into the beacon count.



Real band conditions from HAMQSL.com, privacy masks, screenshots; memory and crash fixes

Updating from v0.2.3: Cloud OTA (device or web console) or upload firmware.bin;
settings are kept. The new web console settings (own solar data source, band
groups on the dashboard, "use latitude/longitude") and the About credits also
need littlefs.bin (web console: System Info, "LittleFS Storage Image").
Writing the filesystem erases profiles, so back them up first (Profiles,
Backup and Restore). Without it the device works; those settings are missing.

Fixed
- The device could restart after opening Weather and then DX Cluster (the
  display library ran out of memory).
- The automatic update check often failed at boot and was not tried again
  until the next restart; it now starts 2 minutes after boot and retries
  every 10 minutes.
- A failed OpenWeather update was retried after 2 hours; now after 5 minutes.
- Forecast temperatures were nearly invisible.
- Downloads could fail when HamAlert and APRS were restarted in the middle of
  another download.

New
- Real solar data (SFI, K, A, X-ray, solar wind, Bz, noise) from HAMQSL.com,
  courtesy of N0NBH, every 3 hours (hourly in storms), or from your own source.
  Before, the screens showed fixed start-up values.
- Band conditions for 11 bands (160 m to 6 m), day and night at your location,
  with greyline and the next sunrise or sunset. The screen has three tabs:
  BANDS, SOLAR (each indicator with a scale and what it means) and GUIDE.
- Dashboard band tile: choose which band groups it shows (web console).
- Your latitude/longitude (or the grid square) set day and night.
- Privacy: the admin password is masked on the Network screen (tap the eye
  to show it for 10 seconds) and in the serial log.

Changed
- The firmware is 66 KB smaller (81.9 % of the update slot).
- The web console shows latitude and longitude side by side.

For developers
- docs/UI_GUIDE.md (also a manual appendix) and docs/MEMORY.md.
- tools/device_screens.py captures every screen, tabs and menu included;
  screenshot builds hide network names, addresses and positions.
- scripts/dev.sh format; /api/status reports memory figures.

## v0.2.3 (2026-10-10)

Updated LVGL and web server libraries; web console icon

Updating from v0.2.2: Cloud OTA (device or web console) or upload firmware.bin.
Settings and profiles are kept. The new browser icon also needs littlefs.bin
(web console: System Info, "LittleFS Storage Image"). Writing the filesystem
erases profiles, so back them up first (Profiles, Backup and Restore).
Without it everything works; the tab just has no icon.

New
- The web console shows the International amateur radio symbol as its
  browser tab icon.

Changed
- Display library LVGL 9.6 (from 9.5) and web server libraries
  ESPAsyncWebServer 3.12.1 / AsyncTCP 3.5.0 (from 3.11.0 / 3.4.10). Screens
  look the same; the WiFi network list is drawn without LVGL's list widget.

For developers
- CI and scripts/dev.sh run on Ubuntu 26.04.
- espressif32 7.1.3 was evaluated and not adopted (same Arduino core 2.0.17
  as 6.13.0; see docs/TASKS.md).

## v0.2.2 (2026-10-10)

Verified Cloud OTA downloads, theme fixes, correct APRS positions; container-based development

Updating from v0.2.1: Cloud OTA (device or web console) or upload firmware.bin.
No filesystem update is needed; settings and profiles are kept.

Fixed
- Cloud OTA could restart the device mid-download when the download took more
  than 30 seconds (the main-loop watchdog wasn't fed while waiting).
- Crash or dead network ("connected" but unreachable) when opening xOTA or
  during other HTTPS downloads (unsafe DNS lookups).
- APRS position: near a whole degree the minutes became "60.00" (an invalid
  position); now rounded correctly.
- "E-Ink Monochrome Dark" can be chosen in the web console and profiles
  (it was saved as E-Ink Light).
- DX cluster calls of 12 characters kept their last character; long APRS
  payloads and comments are no longer cut short on screen.
- Colours that ignored the selected theme (status dots, buttons, splash
  screen, list rows) now follow it; the Classic theme looks the same.

New
- Cloud OTA verifies the HTTPS certificate of the update server, in addition
  to the SHA-256 check.

For developers
- scripts/dev.sh runs every check in a container with CI's exact tools
  (Ubuntu 24.04 and 26.04).
- Compiler warnings are enabled for QRPickle's code, and CI fails on any.
- tools/device_screens.py captures every screen in every theme.

## v0.2.1 (2026-10-10)

Fixes the Cloud OTA update check; manual with images and appendices; restyled installer

Updating from v0.2.0 (once, by hand): v0.2.0's update check can't follow
the redirect to the release site, so its Cloud OTA won't find v0.2.1.
1. Web console → System Info → upload firmware.bin (target: firmware).
   No filesystem update is needed: settings and profiles are kept.
From v0.2.1 on, Cloud OTA finds new releases again.
Updating from v0.1.x: as for v0.2.0 (firmware.bin, then littlefs.bin),
or use the one-click installer.

Fixed
- Cloud OTA update check follows redirects (v0.2.0 reported "check failed").
- PDF manual: all screenshots and photos are included, sized to the page.
- Release ZIP holds only the release files.

New
- Manual: cover page, appendices (LED colours, flash memory map, building
  from source, libraries, third-party notices), header and footer, and an
  accessible tagged PDF.
- Installer page styled like ham.bharathpalavalli.com, with a link to the
  QRPickle article.
- Status LED: writes only when its colour changes.

## v0.2.0 (2026-10-09)

Web login, full profiles with backup, Cloud OTA via GitHub Pages

Updating from v0.1.x (once, by hand; Cloud OTA works from v0.2.0 on):
1. Note down any saved profiles: the new filesystem image erases them.
2. Web console → System Info → upload firmware.bin (target: firmware).
   The device restarts into v0.2.0.
3. Log in again: user "admin", password on the device's Network screen.
4. System Info → upload littlefs.bin (target: filesystem).
Or use the one-click installer: https://bmp.github.io/QRPickle/install/
(pick a version; "Erase device" clears all settings).

New
- Web console and setup hotspot are password-protected; change the
  password under Basic Settings.
- Profiles hold every setting; edit them in the settings form, delete
  them, and download/restore a backup.
- Cloud OTA downloads from GitHub Pages and verifies SHA-256; a release
  that doesn't boot healthily is rolled back automatically.
- One-click browser installer with a version picker.
- Status LED gives a faint cyan blink when new data arrives (APRS, DX
  and SOTA spots, POTA, propagation, weather).
- Hardware and wiring guide with the optional BME280 sensor.

Fixed
- APRS symbol chosen on the web page is now saved.
- Boot-time freezes (DNS), DX cluster connecting off the main loop,
  DX filters, SOTA spots from the SOTA cluster, and many smaller fixes.
- About tab credits the icons, logos and fonts QRPickle actually uses;
  licences are listed in THIRD_PARTY_NOTICES.md.
