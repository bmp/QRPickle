# 2. GPS

The GPS module (NEO-M8N with a ceramic antenna) sends its position as text lines (NMEA) on its TX
pin. The CYD listens on IO35, through its P3 socket. The CYD never talks back, so the GPS's RX pin
stays unused. The GPS runs from the 5 V rail and has its own 3.3 V regulator.

The power setup from page 1 stays on the board, and the pictures show all of it; this page's parts are
marked NEW.

You need: the GPS and its antenna, header pins, M-F and F-F jumpers, the second 1.25 mm 4-pin cable
(for P3), a berg pin, heat-shrink, the multimeter, a magnifier, and a laptop you can take to a balcony
or outdoors.

**Power for this page:** the CYD's USB cable. It feeds the 5 V rail through the P1 cable (page 0
measured it). The station switch stays **off** the whole time.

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
   note it, or send a photo. **Wait for the answer before 2.3:** the regulator must be confirmed to
   take at least 5.5 V, or the 5 V rail destroys the GPS.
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
   GND ends ("covered end" in the README): don't cut them. IO21 drives the backlight, and IO22 is the I2C clock.

## 2.3 Power, with TX still free

![GPS on the 5 V rail, its TX still free](../generated/bringup/b2-1-gps-power.svg)

Schematic, power:

![GPS on the 5 V rail, its TX still free: power schematic](../generated/bringup/b2-1-gps-power-power.svg)

Schematic, signals:

![GPS on the 5 V rail, its TX still free: signals schematic](../generated/bringup/b2-1-gps-power-signals.svg)

Wiring table, every wire: [b2-1-gps-power](../generated/bringup/b2-1-gps-power.md)

1. Power off. **The GPS's power switch:** an F-F jumper with a berg pin in each end, from **TP20**
   to **J20**. To restart the GPS later you lift this jumper's female end off J20's pin: no live pin
   ever comes loose.
2. Three M-F jumpers, female end on the GPS: VCC → **H20** (the strip the switch feeds), GND →
   **TN19**, TX → **H45** (an empty strip: TX is measured there on its own).
3. Beep tests: top + rail to top − rail: silent (a short chirp is the CYD's capacitors). Top + rail
   to bottom + rail: **silent** (5 V and 3.3 V apart). GPS VCC pin to the top + rail: beep. Column 45
   to anything else: silent.
4. Power on (USB). The GPS's power LED lights.
5. DC volts (20 V range), black probe in the top − rail, red probe on a berg pin in **J20**'s strip:
   **4.6 to 5.3 V**.
6. Black probe still in the − rail, red probe on a berg pin in column 45 (F to J): **2.8 to 3.6 V**,
   flickering slightly as the GPS sends. **Above 3.6 V: stop.** Don't connect IO35: it would be damaged.
7. Power off.

## 2.4 TX to IO35

![GPS TX to the CYD's IO35](../generated/bringup/b2-2-gps-tx.svg)

Schematic, power:

![GPS TX to the CYD's IO35: power schematic](../generated/bringup/b2-2-gps-tx-power.svg)

Schematic, signals:

![GPS TX to the CYD's IO35: signals schematic](../generated/bringup/b2-2-gps-tx-signals.svg)

Wiring table, every wire: [b2-2-gps-tx](../generated/bringup/b2-2-gps-tx.md)

1. The CYD runs `hwtest` (page 0, step 0.6).
2. Power off. Plug the P3 cable into P3 and push its IO35 berg pin into **J45**, the strip GPS TX
   is in.
3. Power on, then run `pio device monitor`.
4. Expected, as the GPS starts (your numbers differ):

   ```
   HWTEST gps_txt $GNTXT,01,01,02,u-blox AG - www.u-blox.com*4E
   HWTEST gps_txt $GNTXT,01,01,02,HW UBX-M8030 00080000*60
   ...
   HWTEST gps PASS 52 good / 0 bad sentences; no fix yet; version: HW UBX-M8030 00080000 FWVER=SPG 3.01 (an M8 chip)
   ```

   The version lines come only when the GPS powers up. If you missed them, with the monitor running:
   lift the GPS power switch's **female end off J20's pin** for 2 seconds, then push it back onto the
   same pin. Nothing else sits near that pin, so it can't land on the wrong one. **Never pull a male
   end out of the board while it's powered.**

**If it fails:**
- `gps SKIP no valid NMEA on IO35`: TX isn't reaching IO35. Check that the GPS's TX jumper is in
  column 45 and the P3 cable's IO35 pin in J45 (2.2).
- `gps FAIL ... bad sentences`: loose contact on TX or GND.
- `gps FAIL ... (NOT an M8 chip)`: the module isn't the NEO-M8N it was sold as. Note the version
  line and stop: it's a return.

## 2.5 A position fix

A first fix needs open sky and can take up to 15 minutes; indoors it may never come. Unplug USB
(and J1) before you move the bench: jumpers can shake loose on the way. Carry the breadboard flat
with the CYD, the laptop and the GPS to a balcony or outdoors, check every jumper is seated, then
plug in USB and start the monitor. Antenna face up.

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
