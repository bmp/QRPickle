# 2. GPS

The GPS module (NEO-M8N with a ceramic antenna) sends its position as text lines (NMEA) on its TX
pin. The CYD listens on IO35, through its P3 socket. The CYD never talks back, so the GPS's RX pin
stays unused. The GPS runs from the 5 V rail and has its own 3.3 V regulator.

The power setup from page 1 stays on the board, and the pictures show all of it; this page's parts are
marked NEW.

You need: the GPS and its antenna, header pins, M-F and F-F jumpers, the second 1.25 mm 4-pin cable
(for P3), a berg pin, heat-shrink, the multimeter, a magnifier, and a laptop you can take to a balcony
or outdoors.

**Which power source.** Page 0 told you whether P1 VIN is live on USB.
- **Yes:** the CYD's USB cable powers the 5 V rail through the P1 cable. Keep the station switch **off**.
- **No:** the rail needs the battery. Switch **on** with USB plugged in, but **only if step 1.4f
  passed** (the USB meter showed current).

## Photos needed

Send these as you go (how: [README](README.md#photos)). They replace the drawings of these parts.

| File | What | When |
|---|---|---|
| `GPS-front.jpg`, `GPS-back.jpg` | The GPS module (GPS) with its antenna, both sides; the regulator by VCC readable | 2.1 |
| `P3-cable.jpg` | The P3 cable after 2.2: one berg pin, three covered ends | After 2.2 |
| `b2-1-gps-power.jpg` | The bench after 2.3 | After 2.3 |
| `b2-2-gps-tx.jpg` | The bench after 2.4 | After 2.4 |

## 2.1 Prepare the GPS

1. Look at the GPS's connections: it needs **holes** marked VCC, RX, TX and GND for header pins. A small
   plug socket instead (with or without a cable): **stop and ask**, with a photo.
2. Look next to the VCC pin for a small black part with 3 or 5 legs: the regulator. **No regulator:
   stop and ask** (the module would need 3.3 V, not 5 V). Read its marking with the magnifier and
   note it. A photo is enough if you can't read it.
3. Solder header pins into the GPS's VCC, RX, TX and GND holes, pins pointing up. Beep test each
   pin to its pad: beep. Each pin to its neighbour: silent. If the board also has SDA and SCL holes
   (a compass on the board), leave them empty.
4. Press the antenna's tiny round plug onto the GPS's socket until it clicks. It comes off easily.
   Keep the antenna's flat ceramic face pointing up.


## 2.2 Prepare the P3 cable

![The CYD's sockets, seen from the back](../generated/bringup/cyd-sockets.svg)

P3 is the CYD's 4-pin socket at the bottom right (seen from the back), labelled **IO21, IO22, IO35,
GND**. **IO35 is the pin next to GND.** Only IO35 is used. Confirm the wires by measuring, not by colour:

1. Everything unpowered: CYD USB unplugged, station switch off. Plug the cable into P3.
2. Beep test from each bare end to the BME280's **GND** pin: the one that beeps is **GND**.
3. Beep test from each other bare end to the berg pin in **A40** (the CN1 cable's IO22, from page 1):
   the one that beeps is **IO22**. The CYD joins them inside.
4. **IO35** is the wire next to GND in the plug, the one that isn't IO22. Mark it. The last wire is IO21.
5. Unplug the cable. Solder a berg pin to the IO35 end, with heat-shrink. Cover the IO22, IO21 and
   GND ends with heat-shrink: don't cut them. IO21 drives the backlight, and IO22 is the I2C clock.

## 2.3 Power, with TX still free

![GPS on the 5 V rail, its TX still free](../generated/bringup/b2-1-gps-power.svg)

Schematic, power:

![GPS on the 5 V rail, its TX still free: power schematic](../generated/bringup/b2-1-gps-power-power.svg)

Schematic, signals:

![GPS on the 5 V rail, its TX still free: signals schematic](../generated/bringup/b2-1-gps-power-signals.svg)

Wiring table, every wire: [b2-1-gps-power](../generated/bringup/b2-1-gps-power.md)

1. Power off. Two M-F jumpers, female end on the GPS: VCC → **TP20**, GND → **TN19**.
2. Beep tests: top + rail to top − rail: silent (a short chirp is the CYD's capacitors). Top + rail
   to bottom + rail: **silent** (5 V and 3.3 V apart).
3. Power on (see "Which power source" above). The GPS's power LED lights.
4. DC volts, black probe in the top − rail, red probe on the GPS's VCC pin: **4.6 to 5.3 V**.
5. Black probe still in the − rail, red probe on the GPS's **TX** pin only (the pins are close
   together: don't let the probe slip onto VCC): **2.8 to 3.6 V**, flickering slightly as it sends. **Above 3.6 V:
   stop.** Don't connect TX: it would damage the CYD's IO35.
6. Power off.

## 2.4 TX to IO35

![GPS TX to the CYD's IO35](../generated/bringup/b2-2-gps-tx.svg)

Schematic, power:

![GPS TX to the CYD's IO35: power schematic](../generated/bringup/b2-2-gps-tx-power.svg)

Schematic, signals:

![GPS TX to the CYD's IO35: signals schematic](../generated/bringup/b2-2-gps-tx-signals.svg)

Wiring table, every wire: [b2-2-gps-tx](../generated/bringup/b2-2-gps-tx.md)

1. The CYD runs `hwtest` (page 0, step 0.6).
2. Plug the P3 cable into P3. Run an F-F jumper from the GPS's **TX** pin to the cable's IO35 berg
   pin. This wire doesn't go into the breadboard.
3. Power on, then run `pio device monitor`.
4. Expected, as the GPS starts (your numbers differ):

   ```
   HWTEST gps_txt $GNTXT,01,01,02,u-blox AG - www.u-blox.com*4E
   HWTEST gps_txt $GNTXT,01,01,02,HW UBX-M8030 00080000*60
   ...
   HWTEST gps PASS 52 good / 0 bad sentences; no fix yet; version: HW UBX-M8030 00080000 FWVER=SPG 3.01 (an M8 chip)
   ```

   The version lines come only when the GPS powers up. If you missed them, lift the VCC jumper's
   **female end off the GPS's VCC pin** for 2 seconds and push it back on, while the monitor runs.
   **Never pull the jumper's male end out of the board while it's powered**: that loose pin carries 5 V.

**If it fails:**
- `gps SKIP no data on IO35`: TX isn't reaching IO35. Check the F-F jumper, and that the berg pin is
  on the IO35 wire (2.2).
- `gps FAIL ... bad sentences`: loose contact on TX or GND.
- `gps FAIL ... (NOT an M8 chip)`: the module isn't the NEO-M8N it was sold as. Note the version
  line and stop: it's a return.

## 2.5 A position fix

A first fix needs open sky and can take up to 15 minutes; indoors it may never come. Take the CYD
and the laptop to a balcony or outdoors with the monitor running, antenna face up.

Expected: the `gps` line changes from `no fix yet` to `FIX: $GNRMC,...,A,...` with your latitude and
longitude in it. Many of these boards also blink an LED once a second when they have a fix.

Note how long it took. A second fix soon after should take under a minute.


## Readings to record

| Reading | Value |
|---|---|
| Regulator marking | |
| GPS VCC (V) | |
| GPS TX before connecting (V) | |
| Version line (HW ... / FWVER ...) | |
| First fix: where, how long | |
| Second fix: how long | |
