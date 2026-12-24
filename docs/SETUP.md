# First-time Setup

From a new Cheap Yellow Display to a working QRPickle in about 15 minutes. You need nothing but the
board, a USB data cable, a computer with Chrome or Edge, and your WiFi details. The optional services
need free accounts, listed first so you can get them ready.

## 1. Before you start

| Need | For | Where to get it |
| :--- | :--- | :--- |
| A "Cheap Yellow Display" from the [board list](BOARDS.md) | everything | see [Hardware and Wiring](HARDWARE.md); **check the number printed on the back of the board** |
| A USB **data** cable and Chrome or Edge on a computer | installing | some cables only charge |
| A 2.4 GHz WiFi network (name and password) | everything online | the CYD can't use 5 GHz networks |
| Your callsign and Maidenhead grid square (e.g. `MK82tw`) | spots, band conditions, satellites | |
| *Optional:* an OpenWeather API key | only to use OpenWeather instead of Open-Meteo, which needs no key; Open-Meteo's free service is for non-commercial use only, so a device sold or used commercially needs OpenWeather (its terms apply) | free account at [openweathermap.org](https://openweathermap.org); a new key can take a while (up to a couple of hours) to start working |
| *Optional:* a HamAlert account and telnet password | your own spot alerts | [hamalert.org](https://hamalert.org): set a telnet password in your account, and give your triggers the *Telnet* action |
| *Optional:* your APRS-IS passcode | APRS (beacon, messages) | a 5-digit number computed from your callsign; APRS apps and passcode generators give it |

DX cluster, POTA, SOTA, band conditions and satellites need no account.

## 2. Install QRPickle

Open the [web installer](https://quixotic.bharathpalavalli.com/QRPickle/install/), connect the CYD and choose
**Full install** (for a new board, tick **Erase device** when asked). It takes about two minutes. First
the page asks you to check the number printed on the back of the board and shows which boards are tested.

- "Failed to initialize": hold the **BOOT** button while clicking Install, and release it once installing
  starts. On Linux see [Web installer on Linux](../README.md#downloading-pre-compiled-releases).
- No browser that works? The same section shows how to flash from a terminal with `esptool`.

## 3. First start: over USB or the setup hotspot

**Over USB (quickest, v0.3.1 or newer):** with the CYD still on the USB cable, close the installer's
dialog and open the website's **[Set up over USB](https://quixotic.bharathpalavalli.com/QRPickle/setup/)**
page in the same Chrome or Edge. Fill in your callsign, grid, UTC offset, units and WiFi (up to three networks, tried in order: home, phone hotspot, a third; and the
optional keys from section 5), click **Connect and send** and pick the port. The page shows what was
saved and the admin password; the CYD restarts and joins your WiFi. Its address is then on the
**Network** screen: open it in your browser, log in as `admin`, and carry on at section 4 for the rest.
Nothing you type there leaves your computer except over the USB cable. If the page says the board
doesn't answer, close other programs using the port and try again, or use the hotspot below.

**Check the board (v0.3.2 or newer).** The start screen lists what the CYD found: board, screen answer, touch, sensor, light sensor, files and memory; anything missing is in amber. At the first start the CYD shows the board it detected and asks
whether the number printed on the back matches. The letter at the end (R or C) may be missing: an R
board's screen reacts to a fingernail or the back of a pen (resistive touch), a C board's screen needs a
fingertip (capacitive touch).

- Tap **Correct**, or **Choose another** and pick your board (the CYD restarts).
- Screen dark, white, mirrored (text backwards) or upside down, or touch not working? Some boards can't be
  told apart from another by their screen ([boards list](BOARDS.md): "chosen by hand"). When the screen
  doesn't answer, the start screen names the boards to try in amber (v0.3.6). Use the website's
  [Check your board](https://quixotic.bharathpalavalli.com/QRPickle/check/) page (v0.3.4 or newer):
  1. **Connect the CYD**: it shows the board in use and what it detected.
  2. **Backlight**: Off, Half, Full; the screen should go dark and come back (by itself after 20 seconds).
  3. **Picture**: **Show test pattern**, then **Orientation 1-4** until you can read TOP with 1 at the top
     left; **Looks right** saves it for this board.
  4. **Colours**: **Show colour squares**, then **Colours 1-4** until each square matches its name;
     **Looks right** saves it.
  5. **Touch**: **Start touch test** and tap the corners; a dot shows where the CYD reads the touch. On the
     wrong side: **Calibrate on the CYD** (below the test; the CYD shows four crosses to tap, v0.4) once the
     picture is right. **Reset to the board's values** undoes it.
  6. **LED** (on the back): each button lights one pin for 3 seconds; say what colour you saw.
  7. A check that fails lists the boards of the same size: **Try this board** (safe: QRPickle never drives
     a pin against a chip of the detected board). Or pick yours under **Board in use** and **Use this board**.
  8. **Report this board**: the answers, the saved orientation and colours are filled in.
- You can change it later on the same page: the web console's **Settings › Hardware › Board** shows the board and
  links to it (the board choice needs the USB cable).

**Calibrate the touch screen (R boards, v0.3.3 or newer).** If taps land in the wrong place, open
**Settings → Touch → Calibrate** on the CYD, or **Calibrate on the CYD** in the **Touch** step of the website's
[Check your board](https://quixotic.bharathpalavalli.com/QRPickle/check/) page (USB, v0.4 or newer). Tap the centre of each of the four crosses with a
stylus or fingernail, then the circle: the CYD shows how far off the tap was. **Save** keeps the new
values (when the tap was far off, Save is greyed: **Redo**); nothing changes unless you tap **Save**. An
untested R board offers this once at its first start, before anything else. **Reset to the board's values** on
the Check your board page undoes it.

**Report an untested board.** A board marked *untested* asks once for a short report. Use **Check, change or
report this board** in the web console (Settings › Hardware › Board: it opens the website's Check your board page with
the board's details filled in), the Board card on the Set up over USB page, or the QR code on the CYD. Answer each item (touch type; picture, colours and the rest: works, doesn't work or not
tried; the sensor also "not fitted"), then open the report: GitHub opens with the details filled in (also the touch calibration); add a photo of the back and submit.
From the QR code, type the answers on GitHub.

**Or with the setup hotspot:**

1. The CYD restarts and shows the splash screen. With no WiFi saved, it gives up after about 20 seconds
   and opens its own WiFi network, **`QRPickle-Setup`**. The status LED stays **amber** while it does
   ([LED colours](LEDColours.md)).
2. On the CYD, open the menu (top-left icon) → **Network**. It shows the **admin password**, made up on
   the first start. That password is both the hotspot's WiFi password and the web console login.
3. On your phone or computer, join `QRPickle-Setup` with that password.
4. Open **http://192.168.4.1** and log in as user **`admin`** with the same password.

## 4. Basic Settings

In the web console's **Settings** page (☰ menu → Settings; open a group with a click, or type a setting's name in
the search box at the top):

| Setting | Where | What to enter |
| :--- | :--- | :--- |
| Callsign | Station › Station | your callsign (replaces `N0CALL`) |
| Grid square | Location › Position | your 4- or 6-character locator |
| Latitude / Longitude | Location › Position | *optional*, more precise than the grid square for sunrise, band conditions and satellite passes; then set **Position from** to "Latitude and longitude" (typing them does that) |
| Position from | Location › Position | grid square (default), latitude and longitude, or in the Portable edition with a GPS, **GPS**: a live fix. With no fresh fix, **GPS fallback** uses the latest GPS position (the default since v0.4.2: kept across restarts) or your grid or manual position. **Ignore GPS in software** passes over the GPS (the receiver stays powered). APRS beacons and SD traces use only a good fix; with Position from = GPS the beacon never sends your configured position: without a recent fix it waits |
| Altitude (m) | Location › Altitude | *optional*, for your sensor's sea-level pressure (Weather NEARBY) and the altitude on Weather LOCAL; empty: estimated from the pressure |
| Time zone | Station › Time | tick **Time zone automatic from my location** (on for new installs): the time zone of your station's position from the weather service, summer time included; or untick it and type your **UTC offset**, e.g. `5.5` for India (half-hour steps; change it where clocks change) |
| Local clock | Station › Time | *optional*, 24-hour (default) or 12-hour with AM/PM for local times; UTC stays 24-hour |
| Metric | Station › Units | *optional*, ticked by default (°C, hPa, m/s, km); untick to choose °F, inHg, mph, km/h or knots, and miles |
| WiFi networks | Network › WiFi | your 2.4 GHz WiFi; up to 5 (home, phone hotspot, club), in the order the CYD tries them (↑ ↓): it joins the first one in range |

Anything still missing (WiFi, callsign, a key) is listed under **Needs you** at the top of Settings, each a link to its place. Click **Save**. The CYD restarts, joins your WiFi and closes the hotspot. From your normal network,
open **http://qrpickle.local** in your browser and log in again as `admin`. If that page doesn't open (some
Android phones), use the address on the CYD's **Network** screen instead.

### Opening the web console by name

`http://qrpickle.local` works without any setup on Windows 10 and 11, macOS, iPhone and iPad, and most Linux
desktops. The name is the **Device name** setting (Settings › Network › Device). If two CYDs on one network have the same
name, each later one adds the end of its own hardware address, for example `qrpickle-3f2a`, and keeps it on every
start; the web console's **System** page shows the address in use. Your router may
also list the CYD by that name, so `http://qrpickle/` can work on some networks.

Where the name can't work, use the address on the CYD's **Network** screen:
- **Some Android phones** don't look up `.local` names at all.
- **Flatpak browsers on Linux** (Firefox, Chromium from Flathub) can't ask Avahi from their sandbox. Let
  systemd-resolved look the names up instead (it only asks, so it doesn't clash with Avahi):
  `sudo mkdir -p /etc/systemd/resolved.conf.d`, then
  `printf '[Resolve]\nMulticastDNS=resolve\n' | sudo tee /etc/systemd/resolved.conf.d/mdns.conf`, then
  `sudo systemctl restart systemd-resolved`, and for your WiFi connection
  `nmcli connection modify "<WiFi name>" connection.mdns resolve`, then reconnect.
- **Guest and mesh WiFi networks** that keep devices apart (client isolation) block `.local` names.
- **Virtual machines** on a NAT network don't see them (bridged networking does).
- On the **setup hotspot** use `http://192.168.4.1`.

**Change the admin password** now (Settings › Login, 8-16 characters, no spaces). The
Network screen always shows the current one, so you can't lock yourself out.

## 5. Services (all optional)

Each service's password, key or passcode sits next to its other settings; the ones not set yet are under **Needs you** at the top of Settings.

| Service | In the web console (Settings › Data sources) | Notes |
| :--- | :--- | :--- |
| Weather | Weather › Weather service: Open-Meteo (no key, the default; non-commercial use only) or OpenWeather with your API token (without a token the device uses Open-Meteo: the weather tile and screen name the source in use, and the web console's System page says the key is missing); pick the forecast times | the dashboard and Weather screen fill in within a few minutes; an amber dot on the status button (top right; and an amber LED blink) can mean a thunderstorm now or soon: tap the button, then Weather in its THUNDERSTORM row, to silence the LED |
| PSKReporter | PSKReporter: the PSK screen on or off, and its window (15, 30 or 60 minutes) | the PSK screen lists who heard you; only your callsign is sent, at most every 5 minutes |
| HamAlert | HamAlert › HamAlert password | logs in with your callsign; only triggers with the *Telnet* action arrive |
| APRS | APRS: the APRS-IS connection on, passcode, SSID, map symbol and beacon comment; message macros; a watch list of callsigns you follow | on the device, APRS can also be switched on and off in Settings; watched stations are listed first with `*` and the LED blinks green when one is heard; the Weather screen's NEARBY tab compares nearby APRS weather stations with yours |
| DX cluster | DX Cluster: the servers and ports | works with the default servers (README, Features: DX Cluster); the list fills as spots arrive |
| Band conditions | Band Conditions; Settings › Screen › Dashboard › Dashboard band tile shows | solar data from HAMQSL.com by default; pick the band groups for the dashboard tile |
| Satellites | Satellites | which kinds of satellites, the minimum elevation, the LED alert before SSTV and school-contact passes |

Secrets you save (WiFi passwords, keys, passcodes) are never shown again in the console. A saved key or
passcode shows "saved, ends in ••xy" (its last 2 characters, for 6 or more), so you can tell which one is
stored; a saved WiFi password shows "saved". Leave a field empty to keep the saved value. "Clear saved
value" removes a key or passcode on the next save; for a WiFi network without a password, remove it and
add it again.

## 6. On the device

- **Menu** (top-left): every screen. The **home** button (bottom-right) returns to the dashboard.
- **Settings** (in the menu): callsign, grid, WiFi, brightness (or automatic), touch calibration (R
  boards), theme, screen sleep, power save (Off, Saver, Rover or Max; Rover keeps APRS, HamAlert and the GPS on for the road; the Portable edition steps it up when the battery is low, unless you untick Raise it on a low battery: from Rover that is GPS only, with WiFi off until you pick a level on the CYD), and APRS, screen cycling and satellite pass alerts on or off.
- **Screen cycling** (web console, Settings › Screen › Screen cycling): the ticked screens and tabs in turn, in the
  numbered order (move them with the arrows); a touch pauses it.
- The clock shows `--:--` until the CYD has set its time from the internet; UTC is always right.

## 7. Save your setup

- **Profiles** page → **Save the CYD's settings as a profile** (e.g. "Home", "Field"); switch between them
  later on the device or in the console. The CYD keeps a few profiles (the console says when it is full); delete one
  to make room.
- **Profiles → Backup and restore → Download backup** keeps all settings, profiles and splash logos in a file; tick
  **Include passwords and keys** to keep those too, encrypted with a passphrase. Make one before updating the web console
  files or installing over USB: [Back up before updating the files](#back-up-before-updating-the-files).
- Optional: **Settings › Screen › Start screen logos** puts your own logo (a club logo, your callsign badge) left and/or right of the title
  on the start screen. Any image works; a PNG with a transparent background looks best. It shows from the next restart;
  **Preview on the device** shows the start screen with your logos for 10 seconds now (tap it to close).

### Back up before updating the files

Writing the web console files (`littlefs.bin`) or installing over USB can lose your profiles, splash logos and the
passwords and keys saved in them. Make a backup first, in one of two ways:

- **Web console:** **Profiles → Backup and restore**: tick **Include passwords and keys**, type a passphrase (8-64
  characters) twice and click **Download backup**. The CYD encrypts the passwords and keys with your passphrase.
- **Over USB** (Chrome or Edge on a computer): the website's
  [Set up over USB](https://quixotic.bharathpalavalli.com/QRPickle/setup/#backup) page → **Back up over USB**: type a
  passphrase twice and click **Back up**. Your browser encrypts the passwords and keys; the passphrase never reaches the CYD.

To restore, type the file's passphrase in the same place and click **Restore from a backup…** (web console), or
choose the file under **Backup file** and click **Restore** (over USB). A file made one way restores the other way too.

- Keep the passphrase safe: without it nobody can read the passwords and keys in the file, not even you, and it can't be
  recovered.
- The web console's filesystem upload keeps profiles, their passwords and keys, and logos by itself. The backup covers
  a failed upload and USB installs, which erase them.
- Anyone with the CYD and a USB cable can read its settings over USB, as with any ESP32 board: the USB backup asks for no
  password.

## 8. Updates

- **Cloud OTA** (device: menu → Cloud OTA, or the web console's **Updates** page) checks for new releases and installs
  them over WiFi; your settings stay.
- The release notes say when a release also needs the web console files (`littlefs.bin`, **Updates** page → From a
  file). The console checks a file before sending it: another edition or an older version asks once, and a file the
  CYD couldn't start from (a v0.3 firmware, another flash layout's `littlefs.bin`) is refused before anything is written.
  [Back up](#back-up-before-updating-the-files) before uploading them.
- **From v0.3 to v0.4:** v0.4 divides the flash differently, so the move takes one **Full install** from the
  website's [installer](https://quixotic.bharathpalavalli.com/QRPickle/install/) (pick the edition; leave "Erase
  device" unticked). Settings stay; [back up](#back-up-before-updating-the-files) profiles and logos first and restore
  them afterwards. Cloud OTA on v0.3 doesn't offer v0.4; after the move it updates v0.4 as before.

## Troubleshooting

| Problem | Try |
| :--- | :--- |
| No `QRPickle-Setup` network | wait 30 seconds after a restart; the LED should be amber. It only appears when the saved WiFi can't be reached |
| Hotspot rejects the password | use the one on the device's Network screen (it changes only when you change it) |
| http://qrpickle.local doesn't open | use the address on the CYD's Network screen; why, and the fix for Flatpak browsers: "Opening the web console by name" above |
| Web console asks for login again and again | user `admin`, the password from the Network screen; try another browser if a password manager fills in an old one |
| Taps land in the wrong place | calibrate the touch screen (Settings → Touch on the CYD, or **Calibrate on the CYD** on the website's Check your board page); see "Calibrate the touch screen" above |
| Clock shows `--:--` | the CYD has no internet yet: check WiFi; it sets the time as soon as it is online |
| No weather | with OpenWeather, check the key (new keys can take a couple of hours to work), or choose Open-Meteo; Open-Meteo shown although you chose OpenWeather: no key is saved (the System page says so), so Open-Meteo is used until you add one |
| HamAlert shows nothing | check the telnet password and that your triggers have the *Telnet* action |
| Start again from scratch (forgotten settings, giving the CYD away) | **factory reset:** hold the **BOOT** button for 6 seconds. After 1 second the screen counts down from 5 ("Release BOOT to cancel"); then the settings, saved profiles (with their WiFi passwords and keys) and uploaded logos are erased and the CYD restarts as new. Firmware and web console stay. Download a backup first if you may want it back (Profiles) |
| Lost everything after a full install | restore your backup (Profiles), then enter the passwords and keys again (Profiles → Backup and restore → **Restore from a backup…**) |

More: [LED colours](LEDColours.md), [Hardware and Wiring](HARDWARE.md), and the full
[manual](https://quixotic.bharathpalavalli.com/QRPickle/manual/).
