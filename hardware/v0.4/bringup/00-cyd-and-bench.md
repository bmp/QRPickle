# 0. The CYD and the bench

Before any module: learn how the breadboard is joined inside, measure what the CYD draws, prepare
the cable that will feed it from the battery, and run the test firmware once.

You need: the CYD and its USB cable, the USB meter, the multimeter, the breadboard, a few berg pins (single pins snapped off
the 2.54 mm male header strip, also called a pin header),
the 1.25 mm 4-pin cable for P1 (the CYD's power socket), heat-shrink, the microSD card.

## Photos needed

Send these as you go (how: [README](README.md#photos)). They replace the drawings of these parts.

| File | What | When |
|---|---|---|
| `breadboard.jpg` | The breadboard from above, ruler beside it | Already sent (2026-11-21) |
| `CYD-front.jpg` | The CYD, screen side | Before 0.3 |
| `CYD-back.jpg` | The CYD's back: P1, P3, CN1, USB and the card slot, labels readable | Before 0.3 |
| `P1-cable.jpg` | The P1 cable after 0.5: two berg pins, two covered ends, the VIN/GND marks | After 0.5 |

## 0.1 Hold the board the right way up

![How the breadboard is connected](../generated/bringup/b0-board.svg)

Turn the board so it looks like the picture: a red + line along the **outer** edge at the top, the
groove across the middle, rows J to F above it and E to A below it, column 1 on the left.

Some boards print the letters and numbers twice, once for each way up. Use the set that reads the
right way up when the board is held like this. If the numbers next to rows A-E don't run 1 to 60
from left to right, count holes from the left end instead: in this guide, column 1 is always the
leftmost hole.

## 0.2 Find what's joined, with the beep test

Push a berg pin into each hole you test and touch the probes to the pins.

| Probe on | Probe on | Expected |
|---|---|---|
| A10 | E10 | beep (one strip) |
| E10 | F10 | silent (the groove separates them) |
| A10 | A11 | silent (different columns) |
| Top + rail, column 2 | Top + rail, column 29 | beep (one rail half) |
| Top + rail, column 29 | Top + rail, column 32 | **silent: the rails are split after column 30** |
| Top + rail | Top − rail | silent |

If the split rail beeps, your board isn't split: note it, nothing else changes.

## 0.3 What the CYD draws (USB meter)

Plug the USB meter between the computer and the CYD, running the normal QRPickle firmware.

| Condition | Volts | Amps |
|---|---|---|
| Just after a restart (WiFi connecting, downloads starting), backlight full | | |
| Running, backlight full | | |
| Running, backlight at its lowest setting | | |
| Screen asleep (Settings: shortest sleep time, wait for it) | | |

Expected: under 0.400 A in every row. First reading (2026-11-21, v0.3.1 dashboard): 5.07 V, 0.178 A.

## 0.4 3.3 V on CN1

CN1 is the 4-pin socket the BME280 plugs into. With the CYD running, put the multimeter on DC volts
and touch the probes to the BME280's **VIN** (red probe) and **GND** (black probe) pins.

Expected: 3.2 to 3.4 V.

## 0.5 Prepare the P1 cable and find its wires

![The CYD's sockets, seen from the back](../generated/bringup/cyd-sockets.svg)

P1 is the CYD's 4-pin power socket on its left edge (seen from the back), labelled **VIN, TX, RX,
GND** from the top. Its cable has bare ends. The measurements below confirm which wire is which:
don't go by colour.

1. Plug the cable into P1.
2. With the CYD on USB, put the multimeter on DC volts and try pairs of bare ends (don't let them
   touch each other). If one pair reads about **+5 V**, the end on the red probe is **VIN** and the end on
   the black probe is **GND**. Note "P1 VIN live on USB: yes".
3. If no pair reads 5 V, note "P1 VIN live on USB: no". Unplug the USB cable, then use the beep
   test from each bare end to the BME280's **GND** pin (the CYD joins all its grounds): the one that
   beeps is **GND**. **VIN** is the wire at the other end of the plug.
4. Mark VIN (red tape or marker) and GND (black).
5. Unplug the cable from P1. Solder a berg pin to the VIN end and to the GND end, with heat-shrink
   over each joint. Cover the TX and RX ends with heat-shrink: don't cut them.
6. Beep test: each berg pin to the matching wire's contact in the plug: beep. VIN pin to GND pin: silent.

TX and RX stay unused: they are the CYD's USB serial lines, used for flashing and logs.

## 0.6 Run the test firmware

The test firmware (`hwtest`) checks each module and prints one line per check: PASS, FAIL, or SKIP
for a module that isn't fitted yet. Your settings survive it.

1. With the CYD unplugged, put the microSD card in its slot.
2. Plug in USB, then from the QRPickle folder:

   ```bash
   pio run -e hwtest -t upload
   pio device monitor
   ```

3. Expected now (a run repeats every 20 seconds; your numbers differ):

   ```
   HWTEST i2c_scan PASS found: 0x76      (or 0x77)
   HWTEST bme280 PASS 26.1 C 55 % 912 hPa
   HWTEST rtc SKIP not on the bus
   HWTEST ina219 SKIP not on the bus
   HWTEST gps SKIP no data on IO35
   HWTEST sd PASS 15193 MB card, type 3, write/read/delete ok
   ```

4. Leave `hwtest` on the CYD for page 1 (step 1.5 uses it). Before step 1.4, put the dashboard back
   with `pio run -e cyd -t upload`.

**If it fails:** `sd SKIP` with a card in: the card isn't FAT32. Format it FAT32 on the computer and
retry. `bme280 FAIL ... 0x58`: the module is a BMP280, which has no humidity sensor.

## Readings to record

| Reading | Value |
|---|---|
| Board's rails split after column 30 (yes/no) | |
| CYD current table (0.3) | |
| CN1 3.3 V | |
| P1 VIN live on USB (yes/no), volts | |
| `hwtest` lines | |
