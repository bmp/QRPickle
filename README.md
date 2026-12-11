# QRPickle

## A lightweight, opinionated, field-friendly HAM Clock

**QRPickle** is a simple, lightweight dashboard designed for portable, QRP, and field-day amateur radio operations. Built to run on a standard ESP32 Cheap Yellow Display (CYD) with no external PSRAM, it consolidates real-time tracking data and tools into a clean, easy-to-use touchscreen interface.

This project is inspired by [cburns42/HamClockCYD](https://github.com/cburns42/HamClockCYD) and [SP3KON/ESP32-HAM-CLOCK](https://github.com/SP3KON/ESP32-HAM-CLOCK), which resulted in a group build at [BARC](https://barc.in/) with VU3GWN forking it to ([coffeedev/BARC-HAM-CLOCK](https://github.com/coffeedev/BARC-HAM-CLOCK)).

<p align="center"><img src="docs/pics/qrpickle-tour.gif" alt="A tour of QRPickle's screens" width="320"></p>

> ⚠ **Developed with a large language model (LLM).** The firmware, its architecture and its docs were designed and written with an LLM, then tested on real boards.

## What it shows

<!-- BEGIN generated: feature summary (scripts/gen_features.py from docs/features.toml) -->
- **DX Cluster:** live spots from DX cluster servers, filtered by band and mode.
- **POTA and SOTA:** activators on air, filtered by band, mode and QRP, with the age of the list.
- **HamAlert:** spots matching your own triggers.
- **APRS:** stations heard (list and radar), messages and your position beacon, over APRS-IS.
- **Band conditions:** 11 bands rated for day and night at your location, greyline and sunrise/sunset, from HAMQSL.com solar data.
- **Satellites** (not in Mini): the next passes of popular amateur satellites over your station, ISS SSTV events and school contacts, with an LED reminder.
- **PSK:** who hears your signal right now, from PSKReporter: band, mode, signal report and distance.
- **World map:** the greyline, the ISS track and who heard you, on one world map.
- **Weather and clock:** local and UTC time with the time zone set from your location, an optional sensor, current weather and forecast (no key needed), nearby APRS weather stations to compare, in metric or your own units (°F, inHg, mph, miles) and a 12- or 24-hour clock.
- **Made for the field:** screen cycling in your order, 7 themes including red and E-Ink styles, automatic brightness, a status LED.
- **CYD boards:** detects the board from its screen or lets you choose it; untested boards ask for a short report, filled in for you ([board list](https://github.com/bmp/QRPickle/blob/main/docs/BOARDS.md)).
- **Screenshots:** one tap in the web console saves what the CYD shows as a PNG; the Portable edition also saves them on an SD card.
- **Private and open:** passes and band ratings are worked out on the device, your location stays there; MIT-licensed, [source on GitHub](https://github.com/bmp/QRPickle).
- **Your own logos:** a club logo or callsign badge on the start screen, uploaded in the web console and previewed on the device.
- **Easy to run:** set up over USB right after installing, a web console for every setting, up to 5 WiFi networks (joins the one in range), profiles for home and field, updates over WiFi.
<!-- END generated: feature summary -->

Every screen, its data sources and screenshots: **[Features and screens](docs/FEATURES.md)**; what each edition (Shack, Portable, Mini) builds in: **[Editions](docs/FEATURES.md#editions)**.

## Install in two minutes

1. Open the **[web installer](https://quixotic.bharathpalavalli.com/QRPickle/install/)** in Chrome or Edge, connect the CYD with a USB data cable, pick the edition (Shack is the usual one) and click **Install**.
2. Enter your WiFi, callsign and location on the **[Set up over USB](https://quixotic.bharathpalavalli.com/QRPickle/setup/)** page, or join the `QRPickle-Setup` hotspot the CYD opens.
3. Open the address shown on the CYD's Network screen in your browser: that's the web console.

Which boards work: **[board list](docs/BOARDS.md)**. Step by step: **[first-time setup](docs/SETUP.md)**.

## Learn more

- **[Manual](https://quixotic.bharathpalavalli.com/QRPickle/)** (the website, also as one page)
- **[Features and screens](docs/FEATURES.md)**: every screen, data sources, the web console
- **[Installing, updating and building](docs/INSTALL.md)**: releases, flashing by hand, the flash layout, building from source
- **[Hardware and wiring](docs/HARDWARE.md)**: the sensor and other parts
- **[All guides](docs/README.md)**: LED colours, memory, releasing, debugging

## Contributing

Bug reports, ideas and pull requests are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md) and the
[Code of Conduct](CODE_OF_CONDUCT.md). Report security problems privately ([SECURITY.md](SECURITY.md)).
What helps with accessibility and what doesn't yet: [ACCESSIBILITY.md](ACCESSIBILITY.md).

## Licence

QRPickle's own code is MIT-licensed, © 2026 Bharath M. Palavalli (VU3GLJ) (see [`License`](License)). The fonts, libraries and images it uses, with their licences: **[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)**; each release zip includes it.

"QRPickle" and its logo name this project. If you fork it, please give your version a different name and say it is based on QRPickle. This is a request, not a licence condition.

The splash screen's Bangalore Amateur Radio Club logo is used with the club's permission to this project only. Forks and anyone selling devices must build without it: add `-DQRP_NO_CLUB_LOGO` to `build_flags` (details: [`assets/img/SOURCES.md`](assets/img/SOURCES.md)).
