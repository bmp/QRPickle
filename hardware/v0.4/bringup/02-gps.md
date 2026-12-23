# 2. GPS

The GPS module (NEO-M8N with a ceramic antenna) sends its position as text lines (NMEA) on its TX
pin. The CYD listens on IO35, through its P3 socket. The CYD never talks back, so the GPS's RX pin
stays unused. The GPS runs from the 5 V rail and has its own 3.3 V regulator.

The power setup from page 1 stays on the board, and the pictures show all of it; this page's parts are
marked NEW.

You need: the GPS and its antenna, a 1 kΩ resistor (R3: brown, black, red), header pins, M-F and F-F jumpers, the **second Robu 1.25 mm
cable** (bare ends, the same make as your P5 cable; the CYD's own cable stays on CN1) for P3, a berg pin, heat-shrink, the multimeter, a magnifier, and a laptop you can take to a balcony
or outdoors.

**Power for this page:** the CYD's USB cable. It feeds the 5 V rail through the P5 cable (page 0
measured it). **Unplug the battery** (from the INA219 adapter's A-BAT half) before you start (it isn't needed,
and it keeps the switch's lugs dead); the station switch stays **off** (except in 2.3 step 7, which
runs on the battery). With the battery out, `hwtest`'s `ina219` line shows FAIL, near 0 V:
expected on this page.

## Photos needed

Send these as you go (how: [README](README.md#photos)). They replace the drawings of these parts.

| File | What | When |
|---|---|---|
| `GPS-front.jpg`, `GPS-back.jpg` | The GPS module (GPS) with its antenna, both sides; the regulator by VCC readable | Sent (2026-12-08: GY-GPS6MV2 with a u-blox NEO-M8N-0-10, VCC RX TX GND holes, a 5-legged regulator by VCC; its marking can't be read, and doesn't need to be) |
| `P3-cable.jpg` | The P3 cable after 2.2: one berg pin, three covered ends | Sent (2026-12-13) |
| `b2-1-gps-power.jpg` | The bench after 2.3 | Not taken: 2.4 followed at once (2026-12-14); `b2-2-gps-tx.jpg` shows it |
| `b2-2-gps-tx.jpg` | The bench after 2.4 (R3 visible) | Taken 2026-12-14, from the row A side (the clock in place) |
| `R3.jpg` | Not needed: R3 is one of the 1 kΩ resistors already in `D1-R2.jpg` (page 1) | - |

## 2.1 Prepare the GPS

1. Look at the GPS's connections: it needs **holes** marked VCC, RX, TX and GND for header pins. A small
   plug socket instead (with or without a cable): **stop and ask**, with a photo.
2. Your board has its regulator (the small black part with 5 legs next to the VCC row, seen in your
   photo), so it runs from the 5 V rail, as GY-GPS6MV2 boards commonly do from an Arduino's 5 V. Its
   marking isn't needed: 2.3 measures what the GPS sends, on USB and on the battery, before it ever
   reaches the CYD.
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

1. Everything unpowered: CYD USB unplugged, station switch off, the battery unplugged. Flag this cable **P3**
   with tape and plug it into the socket printed **P3**.
2. Beep test from each bare end to the spare pin in BN47 (the GND rail, from page 1): the one that beeps is **GND**.
3. Beep test from each other bare end to the spare pin in I40 (the SCL strip, joined to the CN1 cable's IO22, from page 1):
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

1. Power off. Hold the breadboard with the "5V GND" label upright at the top left and use the numbers above
   row A (as in 1.5c). Three M-F jumpers, female end on the GPS: VCC → **TP20**, GND → **TN19**, TX → **C47**
   (an empty strip: TX is measured there on its own, and R3 links it to IO35's strip in 2.4). Push a spare berg pin
   into **B47** (the same strip) to measure on. Keep the GPS beside the board, its antenna facing up.
2. Beep tests: TP25's spare pin to TN11's: silent (a short chirp is the CYD's capacitors). TP25's
   to BP55's: **silent** (5 V and 3.3 V apart). GPS VCC pin (its solder joint) to TP25's spare pin: beep. GPS GND pin to TN11's spare pin: beep.
   GPS TX pin to B47's pin: beep. B47's pin to TP25's, BP55's, TN11's and BN47's spare pins: silent.
3. Power on (USB). This board has no power LED: its one LED is the fix LED, dark until it has a fix
   (then it blinks once a second, also indoors near a window).
4. DC volts (20 V range), black probe on the spare pin in TN11, red probe on the spare pin in TP25:
   **4.4 to 5.3 V** (the 5 V rail the GPS is on; on USB it is lower than on the battery: yours
   read 4.67 V at P5 without the GPS, in 0.4). **Below 4.4 V: power off and ask.**
5. Red probe on B47's pin (row B, not the BN47 rail): it flickers as the GPS sends, and the meter averages the
   bursts, so watch for a few seconds: the **highest** reading is **2.8 to 3.6 V** (dips to about 1.9 V in between
   are normal). **Above 3.6 V:
   stop**: IO35 must never see it. Highest reading below 2.8 V: stop and ask.
6. Power off: unplug USB.
7. **The same on the battery** (its 5 V rail is higher than USB's, up to about 5.35 V): plug the
   battery into A-BAT, switch **on** (USB stays unplugged). Black probe on TN11's spare pin, red on
   TP25's: **4.6 to 5.4 V** (above that, switch off and ask); then red on B47's pin: the same as in step 5 again. Switch **off** and unplug the battery.

## 2.4 TX to IO35

![GPS TX to the CYD's IO35](../generated/bringup/b2-2-gps-tx.svg)

Schematic, power:

![GPS TX to the CYD's IO35: power schematic](../generated/bringup/b2-2-gps-tx-power.svg)

Schematic, signals:

![GPS TX to the CYD's IO35: signals schematic](../generated/bringup/b2-2-gps-tx-signals.svg)

Wiring table, every wire: [b2-2-gps-tx](../generated/bringup/b2-2-gps-tx.md)

1. The CYD runs `hwtest` (left on since 1.5). If it shows the dashboard, flash it: `pio run -e hwtest -t upload`.
2. Power off. **R3** (1 kΩ: brown, black, red; no direction): push one leg into **D47** (the strip
   GPS TX is in) and the other into **D51**. Push a spare berg pin into **B51** to measure on (row B: the
   clock in 3 overhangs row E). Beep test B47's pin to B51's pin: **silent** (a meter on resistance reads about 1 kΩ: 0.93 to 1.07).
3. Plug the cable flagged **P3** into the socket printed **P3** and push its IO35 berg pin into
   **A51**, the strip R3's other leg is in (never into column 47: TX must reach IO35 only through R3). Look
   before power: the P3 pin and C47's jumper are 4 columns apart, R3 between them, lying flat with its legs
   pushed fully in.
   Columns 51 in rows A to E and F to J are separate strips: A51 isn't on the SDA strip (G51). Beep test
   B51's pin to G51's pin: **silent**.
4. Power on, then run `pio device monitor`.
5. Expected (your numbers differ):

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
  jumper is in C47, R3 in D47 and D51, and the P3 cable's IO35 pin in A51 (2.4).
- `gps FAIL ... bad sentences`: loose contact on TX or GND.
- `gps FAIL ... (NOT an M8 chip)`: the module isn't the NEO-M8N it was sold as. Note the version
  line and stop: it's a return.

## 2.5 A position fix

A first fix needs open sky and can take up to 15 minutes; indoors it may never come. Unplug USB
(and J1) before you move the bench: jumpers can shake loose on the way. Carry the breadboard flat
with the CYD, the laptop and the GPS to a balcony or outdoors, check every jumper is seated, then
plug in USB and start the monitor. Antenna face up. The `ina219` line shows FAIL, near 0 V, out there:
that's expected with the battery unplugged.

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
5. Switch **off**, unplug the battery.

Restarts under this load are checked later with the dashboard (its uptime), once page 3 is done.


## Readings to record

| Reading | Value |
|---|---|
| GPS VCC (V) | 5 V rail 4.74 at TP25 with the GPS on (CYD running; battery with the wall charger in) (2026-12-14) |
| GPS TX before connecting (V) | 1.87 to 3.24, flickering (the meter averages the bursts; never above 3.6), at B47 with TX in C47 (the bench layout of 1.5c and 2.3) (2026-12-14). Power LED: none lit (the board's one LED is the fix LED). The CYD's reset reason after switching on with the GPS: 9, brown-out (once; later power-ons: 1) |
| On the battery (2.3 step 7): rail / GPS TX (V) | 4.74 / 1.87-3.24 flickering, battery with the wall charger in (2026-12-14); battery alone: not yet |
| Rail with CYD + GPS on the battery, start / 10 min (V) | |
| TX on IO35 through R3 (2.4), dashboard firmware over WiFi | GPS "searching", 2-3 satellites indoors; about 13 good lines a second, 0 bad (2 at start, a sentence cut by the start); the same after a WiFi restart (2026-12-14) |
| Version line (HW ... / FWVER ...) | |
| First fix: where, how long | |
| Second fix: how long | |
