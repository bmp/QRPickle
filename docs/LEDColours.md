# QRPickle RGB LED Telemetry Status Guide

The Cheap Yellow Display (CYD) features a rear-mounted SMD RGB LED. The QRPickle firmware utilizes this hardware to provide immediate, unobtrusive background telemetry without requiring the operator to wake the LCD screen during field operations.

## 1. Boot Sequence (Initialization Phase)
During a cold boot or hardware reset, the LED acts as a progressive loading indicator.

* **Solid Amber:** Hardware Initialization. (Mounting NVS, checking I2C sensors, allocating display canvas).
* **Solid Blue:** Network Search. (Connecting to the configured Wi-Fi network.)
* **Solid Amber (stays on):** Setup Hotspot. No network is configured or it couldn't be reached, so the device runs the `QRPickle-Setup` hotspot. The LED stays amber until it joins a network.
* ~~**Breathing Cyan:** Services Sync.~~ *Disabled in firmware: the LED stays off during NTP/GitHub sync.*
* **Dim Green (1 Second):** System Ready. (All boot checks passed, handing execution to the dashboard).
* **Off:** Standby. (Normal operation, conserving power).

## 2. Network Status
* ~~**Breathing Magenta:** Link Lost.~~ *Disabled in firmware: the LED stays off while Wi-Fi reconnects; the status bar shows the link state.*

## 3. Live Data Traffic
* **Crisp Dim Cyan Pulse (30ms):** Data Ingress. New data arrived and was parsed: an APRS station position, a DX cluster spot, a SOTA cluster spot, a POTA spot list, propagation (solar) data, or a weather update. Faint to prevent blinding the operator in tactical/low-light environments, and skipped while the display is asleep.
* **White & Magenta Strobe (3 Seconds):** High-Priority Alert. A HamAlert filter was triggered, or a direct peer-to-peer APRS message was received.
* **Amber Blink (every 5 s):** a thunderstorm alert (when it is raised: the Weather row of the README's features). The status button (top right) gets an amber dot; in its panel, the THUNDERSTORM row's Weather button silences the LED and opens the weather. It stops by itself when the storm has passed; an old weather report no longer counts. The blink shows between the other signals, so a pass alert or a fault still shows during a storm alert.
* **Green Triple Blink (once):** a station on your APRS watch list was heard (web console, APRS). At most once every 10 minutes per station, so a station beaconing every minute doesn't keep the LED busy.

## 4. Hardware Faults
* **Purple Double Blink (every 10 s):** Satellite pass alert. An ISS pass with an ARISS SSTV event or a school contact starts within the alert lead time (default 30 minutes; web console, Satellites; off on the device Settings screen with "Pass alerts").
* **Purple Breathing (4 s):** That pass is under way (until the ISS sets). HamAlert strobes and data pulses still show on top.
* **Triple Red Flash:** Critical System Fault. Repeated 3-second cycle indicating a severe blockage (e.g., flash memory corruption or continuous socket failures).

---
**Hardware Note:** The CYD RGB LED (R = GPIO4, G = GPIO16, B = GPIO17) is **common anode**, so the PWM duty is inverted: `0` is full brightness and `255` is off. An idle channel is driven at duty 255 (off).

**Tests:** the colours and timings above live in `src/hw/led_pattern.cpp` and are checked by the host unit tests in `test/test_led` (run in CI). `test/test_hw_led/` is an optional on-device sketch that cycles through every state with the same code, for checking by eye.
