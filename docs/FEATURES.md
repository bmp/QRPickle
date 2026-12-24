# Features and screens

What QRPickle shows, how it looks, and where its data comes from. Back to the [README](../README.md); installing: [INSTALL.md](INSTALL.md).

## Features and data sources

<!-- BEGIN generated: features (scripts/gen_features.py from docs/features.toml) -->
What each screen shows and where its data comes from. Accounts and keys are entered in the web console's Settings and stay on the device.

| Screen | What it shows | Data from |
| :--- | :--- | :--- |
| **Dashboard** | Local and UTC time, indoor sensor and weather, band conditions for your chosen band groups | the screens below |
| **DX Cluster** | Live DX spots (the latest from the last 2 hours as soon as it connects), filtered by band and mode, newest or closest first (distance from the cluster's grid or zone for each spot) | DX cluster over telnet (default `dxspider.co.uk:7300`, fallback `gb7djk.dxcluster.net:7300`; both configurable) |
| **xOTA** | POTA and SOTA activators on air, filtered by band, mode and QRP; POTA newest or closest first (from each park's position); says how old the POTA list is | [POTA](https://pota.app) (`api.pota.app`); [SOTA cluster](https://www.sota.org.uk) (`cluster.sota.org.uk`, telnet) |
| **HamAlert** | Spots matching your own triggers, newest or closest first (distance estimated from the CQ zone) | [HamAlert](https://hamalert.org) (your account, telnet) |
| **APRS** | Stations heard (list and radar), newest or closest first, messages, your position beacon; a watch list of callsigns you follow (listed first, LED blink) | [APRS-IS](https://www.aprs-is.net) (`rotate.aprs.net`; your callsign and passcode) |
| **Band Conditions** | 11 bands (160 m to 6 m) rated for day and night at your location, greyline, next sunrise/sunset, solar indicators explained, VHF conditions (aurora, E-skip; Europe and North America, with whether they cover your location) ([how bands are rated](BAND_RATING.md)) | [HAMQSL.com](https://www.hamqsl.com/solar.html) solar data, courtesy of N0NBH (every 3 hours, hourly in storms), or your own source |
| **Satellites** | The next passes over your station of popular amateur satellites (FM, linear, SSTV, voice beacons, optionally APRS) with times, directions and frequencies, and the Doppler shift to tune for (at rise, overhead, set and during the pass); ISS SSTV events and ARISS school contacts | A feed built every 6 hours from [SatNOGS DB](https://db.satnogs.org) (CC BY-SA 4.0), [CelesTrak](https://celestrak.org) orbits and [ARISS](https://www.ariss.org) ([about the feed](https://quixotic.bharathpalavalli.com/QRPickle/space/)); passes computed on the device, your location is never sent |
| **PSK** | Who heard your signal in the last 15, 30 or 60 minutes: their call, band, mode, signal report, distance and how long ago, newest or closest first, with the number of reports and countries | [PSKReporter](https://pskreporter.info) (Philip Gladstone, N1DQ): only your callsign is sent, at most every 5 minutes while the screen shows |
| **Map** | A world map with night and twilight shaded and the sun and your station marked (GREYLINE), the ISS's track for the next 90 minutes and its next pass (ISS), and the stations that heard you on PSKReporter, coloured by band (PSK, in the editions with the PSK screen) | Land outlines from [Natural Earth](https://www.naturalearthdata.com) (public domain), built into the firmware; the sun worked out on the device; ISS and PSK from the Satellites and PSK screens' data |
| **Weather** | Sensor temperature, humidity and pressure (indoors at home, outdoors in the field); in the web console also its dew point, feels-like, a condensation warning for gear, sea-level pressure and its change over 12 hours, and charts of the last 12 hours; current conditions (with their age) and a 24-hour forecast; nearby APRS weather stations side by side with the sensor and the online weather; a thunderstorm alert (an amber dot on the status button, a row in its panel, and the LED) when one is reported now or expected within 3 hours | BME280 sensor (optional, [wiring](HARDWARE.md)); [Open-Meteo](https://open-meteo.com/) (no key; weather data by Open-Meteo.com, CC BY 4.0; non-commercial use only) or [OpenWeather](https://openweathermap.org) (your free API key; needed on a device sold or used commercially; without a key the device uses Open-Meteo); nearby stations from APRS-IS (needs APRS on) |
| **Network, Settings, Cloud OTA** | WiFi, station and display settings on the device; updates | [GitHub Pages](https://bmp.github.io/QRPickle/ota/shack/ota.json) for updates (one channel per edition); time from `pool.ntp.org` |
| **System** | what the CYD has and how it is set up: sensor, SD card, screen, touch, the weather service in use (and a missing OpenWeather key), uptime, the last restart's reason, memory and the web console files; the v0.4 parts where the edition has them: the battery's volts and current, the clock found or not, and the GPS's selected Maidenhead grid with live, last-known, fallback or ignored state | the CYD itself (menu, System) |
| **GPS** | the receiver state and last GPS position with age, selected station position and fallback, satellites in view, movement state, and the trips on the SD card: tap one to see it drawn with its distance, times and top speed (the web console draws it too and saves it as GPX or CSV) | checked NMEA sentences from the receive-only GPS UART; movement traces are rate-limited to the SD card |

**On the device**
* **Screen cycling:** chosen screens and tabs in turn, in your order (10 s each by default); a touch pauses it; the status button's panel shows it and pauses or resumes it.
* **Status LED:** setup and network states, a faint pulse when data arrives, a strobe for HamAlert or APRS messages, and a purple signal before ISS SSTV and school-contact passes ([LED Colours](LEDColours.md)).
* **Themes:** 7 themes in LVGL 9, including Tactical Field Red, Terminal Green and two E-Ink styles.
* **Display:** sleep timeout, manual or automatic brightness (light sensor); power save levels Off, Saver, Rover (APRS, HamAlert and GPS stay on; faster beacons while moving) and Max, stepped up automatically when the battery runs low (from Rover to GPS only: WiFi off, GPS trace on).
* **Boards:** detects which CYD it runs on, or you choose it; the start screen lists what it found (touch, sensor, light sensor, files, memory) and the screens adapt to it; resistive touch screens can be calibrated on the device; the website's [Check your board](https://quixotic.bharathpalavalli.com/QRPickle/check/) page checks the backlight, the picture and its colours (and fixes a mirrored, upside-down or wrongly coloured one), touch and the LED. When the screen doesn't answer, the start screen, the web console and that page name the boards to try. Untested boards ask once for a short report ([board list](BOARDS.md)).
* **Screenshots:** the web console's 📷 button (at the top of every page, and on System) shows what the CYD's screen shows and saves it as a PNG in your downloads. The Portable edition also saves them on the SD card (FAT32): hold the home button for 2 seconds on any page, or use System, for /qrpickle/screenshots/qrpickle-<date and time>-<version>.bmp; the web console lists and downloads them.
* **Units and clock:** metric by default, or your own choice of °F, inHg, mph, km/h or knots and miles, and a 12- or 24-hour local clock (web console); UTC always stays 24-hour. Accented names (É, ñ, ü) in park, city and event names show as they should.
* **Privacy:** passwords and network details are masked on screen and in the serial log.
* **Factory reset:** hold the BOOT button: a 5-second countdown on screen (release to cancel), then settings, profiles and logos are erased.
* **Splash logos:** your own logos left and right of the title on the start screen (uploaded in the web console, scaled into 60 x 60; kept across updates and in backups; "Preview on the device" shows the start screen for 10 seconds without a restart).

**Web console and updates**
* **Web console:** a dashboard of what the CYD has downloaded and how fresh it is; every setting in one place, grouped and searchable, with what still needs setting up at the top; profiles (save and switch complete setups for home, mobile and field; download/restore a backup, with passwords and keys encrypted by a passphrase if you like; a filesystem update from the web console keeps profiles, their passwords and keys, and logos; saved keys and passcodes show their last 2 characters and can be cleared), APRS messaging, updates and system information; light or dark, on a phone or a computer. Open it at `http://qrpickle.local` (most computers and many phones; your own Device Name if you set one, and it shows up in network device lists) or the address on the Network screen. Digest login; the setup hotspot (`192.168.4.1`) takes over when no network is reachable.
* **Set up over USB:** right after installing, the website's [Set up over USB](https://quixotic.bharathpalavalli.com/QRPickle/setup/) page sends your callsign, location, units, WiFi and keys to the board over the USB cable (Chrome or Edge), without joining its hotspot. Its Back up over USB section saves and restores everything, passwords and keys encrypted in your browser.
* **Updates:** firmware or web files upload in the web console, which checks the file first (another edition or an older version asks once; a file that would leave the CYD unable to start, such as v0.3's or another flash layout's, is refused before anything is written), or **Cloud OTA** from GitHub Pages with a mandatory SHA-256 and verified HTTPS. A new image that doesn't come up healthy within 3 boots is rolled back. First installs: the [web installer](https://quixotic.bharathpalavalli.com/QRPickle/install/).

**How it fits on an ESP32 without PSRAM**
* One network session at a time and streamed JSON parsing keep HTTPS (about 40 KB per session) within memory; long-running work runs in background tasks, never in the UI loop ([memory budget](MEMORY.md)).
* WiFi transmit power is capped (15 dBm) to avoid brownouts on the CYD's regulator.
* Guides for hardware, releasing, debugging and assets: [docs/](README.md).
<!-- END generated: features -->

## Editions

<!-- BEGIN generated: editions (scripts/gen_features.py from docs/features.toml) -->
Three editions, by use; each builds in only what it needs, and settings are the same in all of them, so switching is another install. Weather comes from Open-Meteo's free service (non-commercial use only) unless you add your own OpenWeather key in any edition. Features marked planned may have partial code or hardware detection, but remain planned until their open milestone work is complete.

| Feature | Shack | Portable | Mini |
| :--- | :---: | :---: | :---: |
| Weather screen, forecast and thunderstorm alert (Open-Meteo) | ✓ | ✓ | ✓ |
| Weather from OpenWeather (your own key) | ✓ | ✓ | ✓ |
| Band conditions (solar data, day and night ratings) | ✓ | ✓ | ✓ |
| DX Cluster | ✓ | ✓ | ✓ |
| xOTA (POTA and SOTA) | ✓ | ✓ | ✓ |
| HamAlert | ✓ | ✓ | ✓ |
| APRS (stations heard, radar, beacon, APRS weather nearby) | ✓ | ✓ | ✓ |
| APRS messaging | ✓ | ✓ | ✓ |
| PSK screen and the map's PSK tab (PSKReporter) | ✓ | ✓ | ✓ |
| Satellite passes, ISS events and the map's ISS tab | ✓ | ✓ | – |
| World map (greyline) | ✓ | ✓ | ✓ |
| Set up over USB | ✓ | ✓ | ✓ |
| Cloud OTA (updates over WiFi from the website) | ✓ | ✓ | ✓ |
| Profiles (home, mobile and field setups) | ✓ | ✓ | ✓ |
| Backup and restore in the web console | ✓ | ✓ | ✓ |
| The qrpickle.local address | ✓ | ✓ | ✓ |
| BARC logo on the start screen (your own logos stay) | ✓ | ✓ | ✓ |
| Indoor sensor (BME280) | ✓ | ✓ | ✓ |
| Web console: Spots page (DX Cluster, POTA, SOTA, HamAlert) | ✓ | ✓ | – |
| Web console: Weather page | ✓ | ✓ | – |
| Web console: Band conditions page | ✓ | ✓ | – |
| Web console: PSK page | ✓ | ✓ | – |
| Web console: Satellites page | ✓ | ✓ | – |
| Web console: APRS page (radar and stations heard) | ✓ | ✓ | – |
| Web console: screenshot of the CYD's screen | ✓ | ✓ | ✓ |
| SD card (screenshots and GPS movement traces; backups planned) | – | ✓ | – |
| GPS (position, time and movement trace on the SD card) | – | ✓ | – |
| Clock module (DS3231) | – | ✓ | – |
| Battery monitor (INA219) | – | ✓ | – |
| Motion sensor | – | planned | – |
| Offline cache on the SD card | – | planned | – |
<!-- END generated: editions -->

## Device Interface

| Boot & Splash | Main Dashboard | App Menu |
| :---: | :---: | :---: |
| <img src="pics/screens/splash.png" alt="Boot & Splash" width="250"> | <img src="pics/screens/dashboard.png" alt="Main Dashboard" width="250"> | <img src="pics/screens/menu.png" alt="App Menu" width="250"> |
| **DX Cluster** | **POTA Spots** | **SOTA Spots** |
| <img src="pics/screens/dx-cluster.png" alt="DX Cluster" width="250"> | <img src="pics/screens/pota.png" alt="POTA Spots" width="250"> | <img src="pics/screens/sota.png" alt="SOTA Spots" width="250"> |
| **Band Conditions** | **Solar Indicators** | **Reading the Indicators** |
| <img src="pics/screens/band-conditions.png" alt="Band Conditions" width="250"> | <img src="pics/screens/band-solar.png" alt="Solar Indicators" width="250"> | <img src="pics/screens/band-guide.png" alt="Reading the Indicators" width="250"> |
| **VHF Conditions** | **PSK: Who Hears Me** | **World Map** |
| <img src="pics/screens/band-vhf.png" alt="VHF conditions from HAMQSL, and whether they cover your area" width="250"> | <img src="pics/screens/psk.png" alt="PSK: who heard your signal on PSKReporter (made-up stations in screenshots)" width="250"> | <img src="pics/screens/map-greyline.png" alt="World map: night and twilight, the sun; the ISS track and PSK stations on its other tabs" width="250"> |
| **Satellite Passes** | **A Pass** | **SSTV & School Contacts** |
| <img src="pics/screens/satellites.png" alt="Satellite Passes" width="250"> | <img src="pics/screens/satellites-pass.png" alt="A Satellite Pass" width="250"> | <img src="pics/screens/satellites-events.png" alt="SSTV Events and School Contacts" width="250"> |
| **APRS Traffic** | **APRS Radar** | **APRS Messages** |
| <img src="pics/screens/aprs-traffic.png" alt="APRS Traffic" width="250"> | <img src="pics/screens/aprs-radar.png" alt="APRS Radar" width="250"> | <img src="pics/screens/aprs-messages.png" alt="APRS Messages" width="250"> |
| **APRS Quick Messages** | **APRS Beacon** | **HamAlert** |
| <img src="pics/screens/aprs-compose.png" alt="APRS Quick Messages" width="250"> | <img src="pics/screens/aprs-beacon.png" alt="APRS Beacon" width="250"> | <img src="pics/screens/hamalert.png" alt="HamAlert" width="250"> |
| **Local Sensor** | **Online Weather** | **Forecast** |
| <img src="pics/screens/weather-local.png" alt="Local Sensor" width="250"> | <img src="pics/screens/weather-online.png" alt="Online weather" width="250"> | <img src="pics/screens/forecast.png" alt="Forecast" width="250"> |
| **Nearby Weather (APRS)** | **Thunderstorm Alert** | |
| <img src="pics/screens/weather-nearby.png" alt="Nearby weather: the sensor, online and APRS weather stations side by side" width="250"> | <img src="pics/screens/weather-storm.png" alt="Thunderstorm alert: the time on the Online tab (the status button gets an amber dot)" width="250"> | |
| **GPS Trips (Portable)** | **A Trip** | |
| <img src="pics/screens/gps-traces.png" alt="GPS trips on the SD card, newest first (made-up trips in screenshots)" width="250"> | <img src="pics/screens/gps-trip.png" alt="A trip drawn north up with its distance, times and top speed; a tapped point shows its time and speed" width="250"> | |
| **Network** | **WiFi Scan** | **Cloud Updates** |
| <img src="pics/screens/network.png" alt="Network" width="250"> | <img src="pics/screens/wifi-scan.png" alt="WiFi Scan" width="250"> | <img src="pics/screens/cloud-ota.png" alt="Cloud Updates" width="250"> |
| **On-Device Settings** | **On-Screen Keyboard** |   |
| <img src="pics/screens/settings.png" alt="On-Device Settings" width="250"> | <img src="pics/screens/keyboard.png" alt="On-Screen Keyboard" width="250"> |   |
| **Status Panel** | **Status Panel, Thunderstorm** | **System** |
| <img src="pics/screens/status-panel.png" alt="Status panel from the status button: WiFi, Sleep, Settings, Close" width="250"> | <img src="pics/screens/status-storm.png" alt="Status panel with a thunderstorm row: Weather silences the LED" width="250"> | <img src="pics/screens/system.png" alt="System: sensor, SD card, screen, touch, weather service, uptime, last reset, memory, files; battery, clock and GPS not checked yet" width="250"> |
| **Board Check (first start)** | **Board Doesn't Match the Screen** | **Report an Untested Board** |
| <img src="pics/screens/board-confirm.png" alt="Board check at the first start" width="250"> | <img src="pics/screens/board-check.png" alt="Board choice doesn't match the screen" width="250"> | <img src="pics/screens/board-report-code.png" alt="QR code to report a board" width="250"> |
| **Touch Calibration** | **Check Before Saving** | **Settings: Time Zone and Touch** |
| <img src="pics/screens/touch-cal.png" alt="Touch calibration: tap the cross" width="250"> | <img src="pics/screens/touch-cal-check.png" alt="Touch calibration: check the tap, then save" width="250"> | <img src="pics/screens/settings-touch.png" alt="Settings: the automatic time zone and Touch, Calibrate" width="250"> |
| **Factory Reset (hold BOOT)** | **Board Check: Picture** | **Board Check: Colours** |
| <img src="pics/screens/factory-reset.png" alt="Factory reset: a countdown while BOOT is held; release to cancel" width="250"> | <img src="pics/screens/board-check-pattern.png" alt="Board check test pattern: TOP, an arrow and 1 to 4 in the corners" width="250"> | <img src="pics/screens/board-check-colours.png" alt="Board check colour squares: red, green, blue, white and black" width="250"> |

Screenshots are taken on the device (`tools/device_screens.py`, Classic theme); network names, addresses and positions are replaced or hidden in them. **Smart sleep:** after the screen timeout the backlight turns off; a touch wakes it (the first touch only wakes).

## Web Console

When on the same network, open `http://qrpickle.local` or the device's IP address (Network screen) to open the web console (log in as `admin`, see below). It works on a phone or a computer, light or dark, and talks to the CYD through its REST API (`/api/...`).

| **Dashboard** | **Settings** |
| :---: | :---: |
| <img src="screenshots/Dashboard.png" alt="Dashboard: what needs you, each data source and how fresh it is, the hardware" width="400"> | <img src="screenshots/Settings.png" alt="Settings, grouped and searchable" width="400"> |
| **Battery (Portable)** | **Profiles, backup and restore** |
| <img src="screenshots/Battery.png" alt="Battery: the reading now, time left, lowest level and the last 24 hours" width="400"> | <img src="screenshots/Profiles.png" alt="Profiles, backup and restore" width="400"> |
| **Updates** | **System** |
| <img src="screenshots/Updates.png" alt="Updates: Cloud OTA and file uploads" width="400"> | <img src="screenshots/System.png" alt="System information, screenshot and restart" width="400"> |
| **Spots (Shack and Portable)** | **APRS messages** |
| <img src="screenshots/Spots.png" alt="Spots: DX Cluster, POTA, SOTA and HamAlert in one table" width="400"> | <img src="screenshots/APRS_Msg.png" alt="APRS messages" width="400"> |
| **Weather › Local** | **GPS (Portable)** |
| <img src="screenshots/Weather.png" alt="Weather: the sensor's dew point, feels-like, condensation warning and 12-hour charts" width="400"> | <img src="screenshots/GPS.png" alt="GPS: the receiver, satellites and a trip drawn from the SD trace with GPX and CSV downloads (a made-up trip)" width="400"> |

The pictures are taken from the web console's files with demo data (`tools/webui_screenshots`).

## Web Console Login

The web console and the `QRPickle-Setup` hotspot are password-protected.

- **Username:** `admin`
- **Password:** generated on first boot. It's shown on the device's **Network** screen (the serial boot log masks it). The same password is the WPA2 key for the setup hotspot.
- **Changing it:** **Settings › Login** → **Admin password** (8-16 characters, no spaces), then **Save**. The browser then asks you to log in again, and the setup hotspot uses the new password.

Saved secrets (WiFi password, API keys, passcodes) are never shown again in the web console. Leave those fields blank to keep the stored values.

**Note:** saved profiles store their WiFi credentials on the device's filesystem, so they can switch networks. The flash is not encrypted. A profile without a stored password or key keeps the device's current one when applied. Backups contain passwords and keys only when you give a passphrase, and then encrypted (AES-256-GCM).

## Time Zone Note

With **Time zone automatic from my location** ticked (web console, Settings › Station › Time; on for new installs), QRPickle takes the UTC offset of your station's position from the weather service, summer time included. Unticked, it uses the offset you type (half-hour steps): where clocks change, change it twice a year. Most ham-radio activity is logged in UTC, which is always shown correctly.
