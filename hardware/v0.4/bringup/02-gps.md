# 2. GPS

The GPS module (NEO-M8N with a ceramic antenna) sends its position as text lines (NMEA) on its TX
pin. The CYD listens on IO35, through its P3 socket. The CYD never talks back, so the GPS's RX pin
stays unused. The GPS runs from the 5 V rail and has its own 3.3 V regulator.

The power setup from page 1 stays on the board, and the pictures show all of it; this page's parts are
marked NEW.

You need: the GPS and its antenna, header pins, M-F and F-F jumpers, the **second Robu 1.25 mm
cable** (bare ends, the same make as your P5 cable; the CYD's own cable stays on CN1) for P3, a berg pin, heat-shrink, the multimeter, a magnifier, and a laptop you can take to a balcony
or outdoors.

**Power for this page:** the CYD's USB cable. It feeds the 5 V rail through the P5 cable (page 0
measured it). **Unplug J1** before you start (the battery isn't needed, and it keeps the switch's lugs
dead); the station switch stays **off**. With J1 out, `hwtest`'s `ina219` line shows FAIL, near 0 V:
expected on this page.

## Photos needed

Send these as you go (how: [README](README.md#photos)). They replace the drawings of these parts.

| File | What | When |
|---|---|---|
| `GPS-front.jpg`, `GPS-back.jpg` | The GPS module (GPS) with its antenna, both sides; the regulator by VCC readable | Sent (2026-12-08: GY-GPS6MV2 with a u-blox NEO-M8N-0-10, VCC RX TX GND holes; the regulator's marking is too small in the photo: read it with the magnifier) |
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
3. (Skip if done in the [soldering session](soldering.md).) Solder header pins into the GPS's VCC, RX, TX and GND holes, pins pointing up. Beep test each
   pin to its pad: beep. Each pin to its neighbour: silent. If the board also has SDA and SCL holes
   (a compass on the board), leave them empty.
4. Press the antenna's tiny round plug onto the GPS's socket until it clicks. It comes off easily.
   Keep the antenna's flat ceramic face pointing up.


## 2.2 Prepare the P3 cable

Done in the [soldering session](soldering.md) (its step 4)? Skip to 2.3.

![The CYD's sockets, seen from the back](../generated/bringup/cyd-sockets.svg)

P3 is the CYD's 4-pin socket at the bottom right (seen from the back), labelled **IO21, IO22, IO35,
GND**. **IO35 is the pin next to GND.** Only IO35 is used. Confirm the wires by measuring, not by colour.
On the owner's cables the colours run yellow, blue, red, black from one end, so in P3 the **red** wire
is probably **IO35** (the GPS signal here, not power). Go by the beep tests:

1. Everything unpowered: CYD USB unplugged, station switch off, J1 unplugged. Flag this cable **P3**
   with tape and plug it into the socket printed **P3**.
2. Beep test from each bare end to the spare pin in BN47 (the GND rail, from page 1): the one that beeps is **GND**.
3. Beep test from each other bare end to the spare pin in G40 (the SCL strip with the CN1 cable's IO22, from page 1):
   the one that beeps is **IO22**. The CYD joins them inside.
4. **IO35** is the wire next to GND in the plug, the one that isn't IO22. Mark it. The last wire is IO21.
   Take a photo of the plug in P3 with the print readable (`P3-cable.jpg`) and check the marked wire
   sits beside the printed **IO35**. Never flash the dashboard until `gps PASS`: a GPS on IO21 by
   mistake would fight the backlight.
5. Unplug the cable. Solder a berg pin to the IO35 end, with heat-shrink. Cover the IO22, IO21 and
   GND ends ("covered end" in the README): don't cut them. IO21 drives the backlight, and IO22 is the I2C clock.

## 2.3 Power, with TX still free

![GPS on the 5 V rail, its TX still free](../generated/bringup/b2-1-gps-power.svg)

Schematic, power:

![GPS on the 5 V rail, its TX still free: power schematic](../generated/bringup/b2-1-gps-power-power.svg)

Schematic, signals:

![GPS on the 5 V rail, its TX still free: signals schematic](../generated/bringup/b2-1-gps-power-signals.svg)

Wiring table, every wire: [b2-1-gps-power](../generated/bringup/b2-1-gps-power.md)

1. Power off. Three M-F jumpers, female end on the GPS: VCC → **TP20**, GND → **TN19**, TX → **C45**
   (an empty strip: TX is measured there on its own, and IO35 joins it in 2.4). Push a spare berg pin
   into E45 (the same strip) to measure on.
2. Beep tests: TP25's spare pin to TN11's: silent (a short chirp is the CYD's capacitors). TP25's
   to BP55's: **silent** (5 V and 3.3 V apart). GPS VCC pin (its solder joint) to TP25's spare pin: beep. E45's pin
   to TP25's, BP55's, TN11's and BN47's spare pins: silent.
3. Power on (USB). The GPS's power LED lights.
4. DC volts (20 V range), black probe on the spare pin in TN11, red probe on the spare pin in TP25:
   **4.4 to 5.3 V** (the 5 V rail the GPS is on; on USB it is lower than on the battery: yours
   read 4.67 V at P5 without the GPS, in 0.4). **Below 4.4 V: power off and ask.**
5. Red probe on E45's pin: **2.8 to 3.6 V**, flickering slightly as the GPS sends. **Above 3.6 V:
   stop**: IO35 must never see it. Below 2.8 V: stop and ask.
6. Power off.

## 2.4 TX to IO35

![GPS TX to the CYD's IO35](../generated/bringup/b2-2-gps-tx.svg)

Schematic, power:

![GPS TX to the CYD's IO35: power schematic](../generated/bringup/b2-2-gps-tx-power.svg)

Schematic, signals:

![GPS TX to the CYD's IO35: signals schematic](../generated/bringup/b2-2-gps-tx-signals.svg)

Wiring table, every wire: [b2-2-gps-tx](../generated/bringup/b2-2-gps-tx.md)

1. The CYD runs `hwtest` (left on since 1.5). If it shows the dashboard, flash it: `pio run -e hwtest -t upload`.
2. Power off. Plug the cable flagged **P3** into the socket printed **P3** and push its IO35 berg
   pin into **A45**, the strip GPS TX is in.
3. Power on, then run `pio device monitor`.
4. Expected (your numbers differ):

   ```
   HWTEST gps PASS 52 good / 0 bad sentences; no fix yet; version: HW UBX-M8030 00080000 FWVER=SPG 3.01 (saved at an earlier GPS power-up) (an M8 chip)
   ```

   **Pass needs "(an M8 chip)" in that line.** A PASS without a version line isn't finished: see below.

   The GPS sends its version lines once, when it powers up, which is when you plug in USB. Opening
   the monitor restarts the CYD but not the GPS, so `hwtest` saves the lines when it sees them and
   shows the saved copy, marked "(saved at an earlier GPS power-up)". If the `gps` line says "no
   version lines yet": close the monitor, unplug USB, wait 5 seconds, plug it back in, then open the
   monitor again. Never unplug a jumper to restart the GPS.

**If it fails:**
- `gps SKIP no valid NMEA on IO35`: TX isn't reaching IO35. With power off, check that the GPS's TX
  jumper is in column 45 and the P3 cable's IO35 pin in A45 (2.4).
- `gps FAIL ... bad sentences`: loose contact on TX or GND.
- `gps FAIL ... (NOT an M8 chip)`: the module isn't the NEO-M8N it was sold as. Note the version
  line and stop: it's a return.

## 2.5 A position fix

A first fix needs open sky and can take up to 15 minutes; indoors it may never come. Unplug USB
(and J1) before you move the bench: jumpers can shake loose on the way. Carry the breadboard flat
with the CYD, the laptop and the GPS to a balcony or outdoors, check every jumper is seated, then
plug in USB and start the monitor. Antenna face up. The `ina219` line shows FAIL, near 0 V, out there:
that's expected with J1 unplugged.

Expected: the `gps` line changes from `no fix yet` to `FIX: $GNRMC,...,A,...` with your latitude and
longitude in it. Many of these boards also blink an LED once a second when they have a fix.

Note how long it took. A second fix soon after should take under a minute.

## 2.6 The CYD and the GPS together on the battery

Pages 1 and 2 never ran the CYD and the GPS from the battery at the same time. Back at the bench:

1. Unpowered: **USB unplugged**, switch off. Plug J1 in.
2. Switch **on**: the CYD (running `hwtest`, screen dark) and the GPS both run from the battery. The
   GPS's power LED lights.
3. DC volts, red on TP25's spare pin, black on TN11's: **4.6 V or more**. Note it.
4. Leave it 10 minutes and read it again: still **4.6 V or more**. The switch, the diode, the charger
   and the battery aren't warm.
5. Switch **off**, unplug J1.

Restarts under this load are checked later with the dashboard (its uptime), once page 3 is done.


## Readings to record

| Reading | Value |
|---|---|
| Regulator marking | |
| GPS VCC (V) | |
| GPS TX before connecting (V) | |
| Rail with CYD + GPS on the battery, start / 10 min (V) | |
| Version line (HW ... / FWVER ...) | |
| First fix: where, how long | |
| Second fix: how long | |
