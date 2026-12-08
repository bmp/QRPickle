# Soldering session: every joint for pages 1 to 3 in one sitting

Pages 1 to 3 each have a few joints. This page does all of them while the iron is hot once. Do it
**after page 1's step 1.4 is finished** (1.4c, d and e) and before 1.5b. Afterwards the pages skip
the steps done here (each says so).

| # | Joint | Instead of |
|---|---|---|
| 1 | INA219: header pins | 1.5a steps 1-3 |
| 2 | GPS: header pins (VCC, RX, TX, GND) | 2.1 step 3 |
| 3 | Clock (DS3231): the charging part off, header pins if it has none | 3.2, 3.3 |
| 4 | P3 cable: find the IO35 wire, a berg pin on it, the other three ends covered | 2.2 |
| 5 | R2 on the charger's BAT+ pad, with a female jumper half | 1.5a steps 4-5 |

You need: the INA219, the GPS (antenna **off**), the clock module (**no coin cell** in it), the second
Robu 1.25 mm cable (for P3), R2 (1 kΩ: brown, black, red), a jumper to cut in half (one female end),
header pins, berg pins, heat-shrink, tape, flux, the iron, tweezers, desoldering wick, a side cutter,
a magnifier, the multimeter.

## Before the session: photos, and wait for the answer

Send these first and **wait for the answer before the iron goes on**, so nothing stops halfway:

| File | What | Why |
|---|---|---|
| `GPS-front.jpg`, `GPS-back.jpg` | The GPS module, both sides; the small black part next to VCC readable | Confirms the regulator takes at least 5.5 V (2.1 step 2) |
| `RTC-front-before.jpg`, `RTC-back.jpg` | The clock module, both sides; the big chip's marking readable | Confirms the chip (3.1) and which tiny part comes off (3.2) |

Also look at the GPS now: it needs **holes** marked VCC, RX, TX and GND. A small plug socket instead:
stop and ask, with a photo.

And at the INA219, before soldering: **VIN+ and VIN− must be holes on the header row**,
not only on the blue screw terminal. Only on the terminal: stop and ask (the wiring changes).

## Power: everything off and unplugged

Switch **off**. **J1 unplugged** (R2's pad is dead only then). The CYD's **USB unplugged**, and nothing in the charger's USB-C port. The P5 cable
may stay in P5: nothing on this page is powered. Anti-static mat; touch it before handling a board.

## 1. INA219 header pins

1. Solder header pins to the INA219, pins pointing up (jumpers plug onto them).
2. Beep test each pin to its pad: beep. Each pin to its neighbour: silent.
3. Look at the A0 and A1 pads: **no solder bridge** (that keeps its address at 0x40).
4. Beep test VIN+ to VIN−: **beep** (the board's 0.1 Ω shunt joins them). Silent: stop and ask.

## 2. GPS header pins

1. Antenna off (its tiny plug stays off until page 2).
2. Solder header pins into the GPS's **VCC, RX, TX and GND** holes, pins pointing up. If the board also
   has SDA and SCL holes (a compass on the board), leave them empty.
3. Beep test each pin to its pad: beep. Each pin to its neighbour: silent.

## 3. Clock: the charging part off, then pins

Only the part named in the answer to your photos comes off (usually a tiny resistor marked **201**
on the chip side, near the 6-pin header, with a small diode beside it). No coin cell in the holder.

1. Flux on the part.
2. Put a blob of solder across the whole part so both ends melt together, then slide it off with
   the tweezers. Or heat one end, then the other, lifting a little each time.
3. Clean the pads with the desoldering wick. Check with the magnifier that no solder joins
   neighbouring pads.
4. If it won't come off cleanly, removing the diode does the same job (page 3's step 3.5 checks it
   either way, with power on).
5. Pins: if the 6-pin side (32K, SQW, SCL, SDA, VCC, GND) already has pins, skip this. Otherwise solder
   header pins there, on the chip side. Beep test each pin to its pad: beep. Each pin to its
   neighbour: silent. The 4-pin side stays empty.

## 4. The P3 cable

P3 is the CYD's 4-pin socket at the bottom right (seen from the back), labelled **IO21, IO22, IO35,
GND**. **IO35 is the pin next to GND.** Only IO35 is used. Go by beep tests, not colours (on your
cables **red** is probably IO35).

1. Still unpowered (CYD USB out, switch off, J1 out). Flag the cable **P3** with tape and plug it into
   the socket printed **P3**. Read the print: P5 takes the same plug.
2. Beep test from each bare end to the **BME280's GND pin** (its solder joint; the BME280 is still on
   the CYD's own cable on CN1): the one that beeps is **GND**.
3. Beep test from each other bare end to the **BME280's SCL pin** (its solder joint: CN1's IO22): the
   one that beeps is **IO22**. The CYD joins them inside.
4. **IO35** is the wire next to GND in the plug, the one that isn't IO22. Mark it. The last wire is
   IO21. Take `P3-cable.jpg`: the plug in P3 with the print readable; check the marked wire sits beside
   the printed **IO35**. Never flash the dashboard until `gps PASS` (page 2): a GPS on IO21 by mistake
   would fight the backlight.
5. Unplug the cable from P3. Solder a berg pin to the IO35 end, with heat-shrink over the joint. Cover
   the IO22, IO21 and GND ends ("covered end" in the README): don't cut them. IO21 drives the
   backlight, and IO22 is the I2C clock.

## 5. R2 on the charger's BAT+ pad (last)

**ON HOLD: don't solder this joint** (owner 2026-12-08). The INA219 will measure the battery's current
too, through its own shunt, which changes how the battery reaches it; R2 may not be needed at all. This
step is rewritten, simulated and reviewed before it is used. Stop after joint 4.

1. Check again: **J1 unplugged**.
2. Solder one leg of R2 to the charger's **BAT+** pad, next to the J1 wire, **leg cut short and
   sleeved with heat-shrink right up to the pad**: bare, it could touch BAT− and short the battery.
3. Cut a jumper in the middle. Solder the half with the **female** end to R2's other leg. Heat-shrink
   that joint. Tape the female end shut: from now on it carries battery voltage (through 1 kΩ)
   whenever J1 is plugged in, until it goes on the INA219's VIN− in 1.5b.
4. Resistance from the BAT+ pad to the jumper's end: **0.95 to 1.05 kΩ**. Beep test BAT+ to BAT−:
   **silent**.
5. The J1 joint next to it was heated too: beep test J1's **marked +** pin (in the plug) to the BAT+
   pad: **beep**. Tug the J1 wire gently: it holds.

Iron off.

## After the session: photos

| File | What |
|---|---|
| `INA-front.jpg`, `INA-back.jpg` | The INA219, both sides, pins soldered |
| `RTC-front-after.jpg` | The clock's chip side after the part came off |
| `P3-cable.jpg` | The P3 cable: one berg pin, three covered ends (taken in step 4) |

Then go on with page 1, step 1.5b.

## Readings to record

| Reading | Value |
|---|---|
| GPS regulator marking | |
| Clock chip marking | |
| Clock part removed (resistor or diode) | |
| P3 cable: colour of IO35, IO22, IO21, GND | |
| R2 (kΩ) | |
