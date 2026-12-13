# Soldering session: every joint for pages 1 to 3 in one sitting

Pages 1 to 3 each have a few joints. This page does all of them while the iron is hot once. Do it
**after page 1's step 1.4e (charging)** and before 1.5c. Afterwards the pages skip the steps done here
(each says so).

| # | Joint | Instead of |
|---|---|---|
| 1 | INA219: header pins (Vcc, Gnd, Scl, Sda only) | 1.5a |
| 2 | GPS: header pins (VCC, RX, TX, GND) | 2.1 step 3 |
| 3 | Clock (DS3231): the charging part off, header pins if it has none | 3.2, 3.3 |
| 4 | P3 cable: find the IO35 wire, a berg pin on it, the other three ends covered | 2.2 |
| 5 | The INA219 adapter: a JST-SM pair with the INA219 in its + wire | 1.5b |

You need: the INA219, the GPS (antenna **off**), the clock module (**no coin cell** in it), the second
Robu 1.25 mm cable (for P3), a new JST-SM plug pair (the adapter), header pins, berg pins, heat-shrink, Kapton or insulating tape, flux, the iron, tweezers,
desoldering wick, a side cutter, a magnifier, the multimeter.

## Before the session

The photos are in and answered (2026-12-08): the GPS has VCC, RX, TX and GND holes and its own
regulator; the clock is a DS3231SN, and the part that comes off is the resistor printed **201**, below
the POWER light; the clock's 6-pin side already has pins; the INA219 has Vin+ and Vin− as two big holes
by its R100, for the green screw terminal that came with it.

**Which side to solder:** a header pin strip goes in with its **long ends up** on the printed side (the
side with the labels), the plastic spacer against the board, and is soldered **underneath**, where the
short ends poke through. The INA219's terminal the same way: on the printed side, wire openings facing
outwards, soldered underneath.

## Power: everything off and unplugged

Switch **off**. **J1 unplugged** (the battery's plug free, taped). The CYD's **USB unplugged**, and nothing in the charger's USB-C port. The P5 cable
may stay in P5: nothing on this page is powered. Anti-static mat; touch it before handling a board.

## 1. INA219 header pins (four only)

1. Header pins into **Vcc, Gnd, Scl and Sda** only (break a 6-pin strip down to 4: pull the last two
   pins off with pliers). **Leave the header's Vin− and Vin+ holes empty**: they carry the battery's
   voltage in this design, and Vin− sits next to Sda (a jumper on the wrong pin could damage the CYD).
   Tape over those two holes on both sides afterwards.
2. The green terminal into the two big holes by the R100, wire openings facing outwards, away from the
   board. Solder both legs underneath.
3. Beep test each pin to its pad: beep. Each pin to its neighbour: silent.
4. Look at the A0 and A1 pads: **no solder bridge** (that keeps its address at 0x40).
5. Beep test the terminal's two screws: **beep** (the R100 joins them). Silent: stop and ask. A screw
   to the Gnd pin: silent.

## 2. GPS header pins

1. Antenna off (its tiny plug stays off until page 2).
2. Solder header pins into the GPS's **VCC, RX, TX and GND** holes, pins pointing up. If the board also
   has SDA and SCL holes (a compass on the board), leave them empty.
3. Beep test each pin to its pad: beep. Each pin to its neighbour: silent.

## 3. Clock: the charging part off, then pins

The resistor printed **201**, below the POWER light, comes off (from your photo, 2026-12-08). No coin
cell in the holder.

1. Flux on the part.
2. Put a blob of solder across the whole part so both ends melt together, then slide it off with
   the tweezers. Or heat one end, then the other, lifting a little each time.
3. Clean the pads with the desoldering wick. Check with the magnifier that no solder joins
   neighbouring pads.
4. If it won't come off cleanly, removing the diode does the same job (page 3's step 3.5 checks it
   either way, with power on).
5. Pins: if the 6-pin side (32K, SQW, SCL, SDA, VCC, GND) already has pins (yours does), skip this. Otherwise solder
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

## 5. The INA219 adapter (last)

Follow page 1's [step 1.5b](01-power.md#b-build-the-adapter), steps 1 to 9, with the INA219 from
joint 1, with the battery unplugged throughout. Stop if any check in its step 9 differs.

Iron off.

## After the session: photos

| File | What |
|---|---|
| `INAB-adapter.jpg`, `INAB-back.jpg` | The finished adapter, from the printed side and from underneath (taped) |
| `RTC-front-after.jpg` | The clock's chip side after the part came off |
| `P3-cable.jpg` | The P3 cable: one berg pin, three covered ends (taken in step 4) |

Then go on with page 1, step 1.5c.

## Readings to record

| Reading | Value |
|---|---|
| Clock chip marking | DS3231SN (photo, 2026-12-08) |
| Clock part removed (resistor or diode) | resistor 201 (2026-12-13) |
| P3 cable: colour of IO35, IO22, IO21, GND | red, blue, yellow, black (beep tests and plug order, 2026-12-13) |
| Adapter: all checks in 1.5b step 9 as expected (yes/no) | yes (2026-12-13; BAT+ to BAT− checked as BAT+ to VOUT−, silent) |
