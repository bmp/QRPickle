# 0. The CYD and the bench

Before any module: learn how the breadboard is joined inside, measure what the CYD draws, prepare
the cable that will feed it from the battery, and run the test firmware once.

You need: the CYD and its USB cable, the USB meter, the multimeter, the breadboard, a few berg pins (single pins snapped off
the 2.54 mm male header strip, also called a pin header),
the 1.25 mm 4-pin cable for P5 (the CYD's power socket), heat-shrink, the microSD card.

## Photos needed

Send these as you go (how: [README](README.md#photos)). They replace the drawings of these parts.

| File | What | When |
|---|---|---|
| `breadboard.jpg` | The breadboard from above, ruler beside it | Sent (2026-11-22, rails taped) |
| `CYD-front.jpg` | The CYD, screen side | Sent (2026-11-22) |
| `CYD-back.jpg` | The CYD's back: P5, P3, CN1, USB and the card slot, labels readable | Sent (2026-11-22) |
| `b0-4-p5.jpg` | The bench at 0.4 step 6: pins in A5 and A10, spare pins in E5 and E10 (USB unplugged) | Skipped (0.4 done 2026-11-22) |
| `P5-cable.jpg` | The P5 cable after 0.4: two berg pins, two covered ends, the VIN/GND marks | Sent (2026-11-22) |

## 0.1 Hold the board the right way up

![How the breadboard is connected](../generated/bringup/b0-board.svg)

Turn the board so it looks like the picture: a red + line along the **outer** edge at the top, the
groove across the middle, rows A to E above it and F to J below it, the printed numbers reading
0 to 60 from left to right.

**Columns are the numbers printed on the board.** The board prints letters and numbers twice, once
for each way up: use the set that reads the right way up. The guide uses columns 1 to 60 only (the
unnumbered column left of 0 and the last one on the right stay empty). **One misprint:** the "60"
stands one hole early, over column 59. Count on from the nearest number up to 55 instead (column
57 is two holes right of the "55"). The rails have fewer holes: they
come in groups of five, with no rail hole at column 30 or at any multiple of 6 (6, 12, 18 ...).

Then **label the rails with small pieces of tape**, as the guide uses them:

| Rail | Left half (columns 1-29) | Right half (columns 31-59) |
|---|---|---|
| Top + (TP) | **5V** | unused |
| Top − (TN) | **GND** | unused |
| Bottom + (BP) | unused | **3V3** |
| Bottom − (BN) | unused | **GND** |

Nothing ever goes into an "unused" half. 5 V in the 3.3 V rail would destroy the I2C modules.
Go by the **+ and − lines printed on your board**: if the picture shows the rails in a different
order (+ outside, − inside), your board's print is what counts.

This guide is drawn for the owner's board (photo: [`photos/breadboard.jpg`](photos/breadboard.jpg)).
A board with other numbering, other row order or rail holes in other places needs the guide
redrawn first (`bringup.yaml`): **stop and ask**.

## 0.2 Find what's joined, with the beep test

Push a berg pin into each hole you test and touch the probes to the pins.

| Probe on | Probe on | Expected |
|---|---|---|
| A10 | E10 | beep (one strip) |
| E10 | F10 | silent (the groove separates them) |
| A10 | A11 | silent (different columns) |
| Top + rail, column 3 | Top + rail, column 29 | beep (one rail half) |
| Top + rail, column 29 | Top + rail, column 31 | **silent: the rails are split at column 30** |
| Top + rail | Top − rail | silent |

If the split rail beeps, your board isn't split: **stop and ask**. The guide relies on the unused
halves being dead.

Then **cover the holes of the four unused rail halves with tape**, so nothing can be plugged in there.

Done 2026-11-22 on the owner's board: the rails are split at 30.

## 0.3 What the CYD draws (USB meter)

Plug the USB meter between the computer and the CYD, running the normal QRPickle firmware.

| Condition | Volts | Amps |
|---|---|---|
| Just after a restart (WiFi connecting, downloads starting), backlight full | 5.07-5.10 | 0.238 (highest seen) |
| Running, backlight full | 5.07-5.10 | 0.23 |
| Running, backlight at its lowest setting | 5.07-5.10 | 0.138 |
| Screen asleep (Settings: shortest sleep time, wait for it) | 5.07-5.10 | 0.13 |

Expected: under 0.400 A in every row. First reading (2026-11-21, v0.3.1 dashboard): 5.07 V, 0.178 A.
The table: 2026-11-22, v0.3.1 dashboard: 5.07 to 5.10 V throughout, all under 0.400 A.

## 0.4 Prepare the P5 cable and find its wires

![The CYD's sockets, seen from the back](../generated/bringup/cyd-sockets.svg)

P5 is the CYD's 4-pin power socket on its left edge (seen from the back), labelled **VIN, TX, RX,
GND** from the top. (CYDs with only a micro-USB port print the same socket **P1**; the owner's CYD,
with USB-C and micro-USB, prints **P5**.) The cable has a 1.25 mm plug at one end. Its other end is
either **female jumper ends** (the cable that comes with the CYD) or **bare wires**. Step 6 proves
which wire is which: until then, don't trust the colours.

**Never touch a free end while the CYD has power:** VIN carries 5 V, and 5 V on TX or RX destroys
the CYD's serial pins. Only the VIN and GND ends ever go on the board.

1. **CYD unplugged** (no USB). Plug the cable into the socket printed **P5** (not P3: it takes the same plug).
2. Find VIN and GND at the plug: the wire that enters next to the printed **VIN** is VIN, the one
   next to **GND** is GND (the order is VIN, TX, RX, GND). **Colours differ between cables**: the
   owner's P5 cable (1.25 mm, bare ends) is yellow VIN, blue TX, red RX, black GND, so red is
   *not* VIN there; the CYD's own cable is red, yellow, blue, black from the VIN end.
3. Mark VIN (red tape or marker) and GND (black), and flag the cable itself **P5** with a piece of tape.
4. Give the VIN and GND ends a pin, and cover TX and RX ("covered end" in the README), each separately:
   - **Female ends:** push a berg pin into the VIN end and one into the GND end. Wrap the TX and RX
     ends in tape (or heat-shrink) so they can't be pushed onto a pin. Nothing to cut or solder.
   - **Bare wires:** unplug the cable, solder a berg pin to the VIN end and to the GND end, with
     heat-shrink over each joint. Don't cut TX and RX: cover their ends. (Pins on all four, as the
     owner did, is fine too: then cover the TX and RX pin tips separately, tape folded over the tip
     or heat-shrink pinched shut, so they can't be pushed into a hole, and mark them.)
   - Either way, beep each pin to its contact in the plug: a steady beep (the joint is good).

   From here on, "the VIN pin" and "the GND pin" mean these two pins, with their ends on them.
5. Beep test: VIN pin to GND pin: silent.
6. On the breadboard (picture below): push the VIN pin into hole **A5** and the GND pin into hole
   **A10** (columns are the printed numbers), straight down and fully in: two strips that touch
   nothing else. Push spare berg pins into E5 and E10 (the same strips). Check that the
   TX and RX ends are covered and off the board.
   Multimeter: black lead in **COM**, red lead in **VΩmA** (never 10A), dial on DC volts **20**.
   Plug the cable into P5 if it isn't, then the CYD's USB. Red probe on E5's pin, black on E10's:
   - **+4.6 to 5.3 V**: right. Note the reading.
   - **anything else** (0 V, about 3.3 V, a negative reading): **stop**. Unplug USB. The marks are on
     the wrong wires (3.3 V means a TX or RX wire) or a contact is open. Start 0.4 again from step 1.

   ![Which P5 cable wire is VIN: measured on the breadboard](../generated/bringup/b0-4-p5.svg)

   A5 to E5 is one strip (column 5, rows A-E), and A10 to E10 another, so the spare pins in E5 and
   E10 carry the same voltage as the cable's pins: the probes touch only the spare pins, never the
   cable's. Wiring table: [b0-4-p5](../generated/bringup/b0-4-p5.md).

   Owner's reading (2026-11-22): **4.67 V** with both cables, about 0.4 V below the USB meter's
   5.07-5.10 V. Measured on USB-C (black probe on E10): the CYD's own D1 (next to USB-C) reads
   5.03 V on its end towards the micro-USB and 4.67 V on its end towards P5, the same as VIN. So D1
   is a Schottky diode from USB-C's 5 V to the CYD's 5 V supply, and VIN joins that supply after
   D1, through a part that doesn't beep unpowered (probably Q1). D1 blocks current from VIN back
   into USB-C. The guide still never uses USB and the battery together (micro-USB's path not measured).
7. Unplug USB, then take the two pins out of the board (keep berg pins in any female ends). The
   P5 cable stays flagged for page 1; the CYD's own cable goes back on CN1 with the BME280.

TX and RX stay unused: they are the CYD's USB serial lines, used for flashing and logs.

## 0.5 Run the test firmware

The test firmware (`hwtest`) checks each module and prints one line per check: PASS, FAIL, or SKIP
for a module that isn't fitted yet. Your settings survive it.

1. With the CYD unplugged, put the microSD card in its slot.
2. Plug in USB. First back up the CYD's whole flash (it holds your settings; this takes a few minutes; the port may be ttyUSB1).
   Then flash the test firmware. From the QRPickle folder:

   ```bash
   ~/.platformio/penv/bin/python -m esptool --port /dev/ttyUSB0 read-flash 0 0x400000 release/backups/cyd-before-hwtest.bin
   pio run -e hwtest -t upload
   pio device monitor
   ```

   The screen stays dark while `hwtest` runs: that's normal (it doesn't drive the backlight).

3. Expected now (a run repeats every 20 seconds; your numbers differ):

   ```
   HWTEST i2c_scan PASS found: 0x76      (or 0x77)
   HWTEST bme280 PASS 26.1 C 55 % 912 hPa
   HWTEST rtc SKIP not on the bus
   HWTEST ina219 SKIP not on the bus
   HWTEST gps SKIP no valid NMEA on IO35 (0 noise lines)
   HWTEST sd PASS 15193 MB card, type 3, write/read/delete ok
   ```

4. Flash the dashboard back now: `pio run -e cyd -t upload`. Step 1.4 needs the screen; step 1.5
   flashes `hwtest` again.

**If it fails:** `sd SKIP` with a card in: the card isn't FAT32. Format it FAT32 on the computer and
retry. `bme280 FAIL ... 0x58`: the module is a BMP280, which has no humidity sensor.

## Readings to record

| Reading | Value |
|---|---|
| Board's rails split at column 30 (yes/no) | yes (2026-11-22) |
| CYD current table (0.3) | 0.13 to 0.238 A (2026-11-22, table in 0.3) |
| P5 VIN to GND on USB (V) | 4.67 (2026-11-22) |
| `hwtest` lines | 2026-11-22: i2c_scan PASS (0x76), bme280 PASS 27.2 C 48 % 916 hPa, sd PASS 15193 MB (type 3), rtc/ina219/gps SKIP: pass=3 fail=0 |
