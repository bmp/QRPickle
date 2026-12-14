# 3. Real-time clock (DS3231)

The DS3231 module keeps the time while the station is off, so QRPickle knows the time before WiFi or
the GPS do. A CR2032 coin cell keeps it running. It stands in the breadboard on the I2C bus with the BME280 and the INA219.

The module comes with a charging circuit meant for rechargeable cells. Fed into a CR2032, which
can't be recharged, it pushes up to 0.7 mA into the cell. So the charging part comes off **before**
the coin cell goes in.

You need: the DS3231 module, a CR2032, header pins, two U-wires, flux, the iron, tweezers, desoldering
wick, a magnifier, the multimeter.

**Power for this page:** the CYD's USB cable, as on page 2. **Unplug the battery** (from the INA219
adapter's A-BAT half) before you start and keep the station switch **off** throughout. With the battery
out, `hwtest`'s `ina219` line shows FAIL, near 0 V:
expected on this page.

## Photos needed

Send these as you go (how: [README](README.md#photos)). They replace the drawings of these parts.

| File | What | When |
|---|---|---|
| `RTC-front-before.jpg` | The clock module (RTC), the side with the big chip, before 3.2 | Sent (2026-12-08: DS3231SN, the accurate one; the 201 resistor is below the POWER LED) |
| `RTC-back.jpg` | The other side (usually the coin-cell holder) | Sent (2026-12-08; cell: Duracell CR2032, not rechargeable) |
| `RTC-front-after.jpg` | The chip side after the part came off | Sent (2026-12-13) |
| `b3-rtc.jpg` | The bench after 3.7 | Taken 2026-12-14: the whole bench from above |
| `b3-rtc-pins.jpg` | The clock's pins in row F, columns 48-53, with the U-wires at 52 and 53 | Taken 2026-12-14, from the row J side |

## 3.1 Look at the chip

With the magnifier, read the large chip: **DS3231SN** is the accurate one. **DS3231M** is less
accurate (it still works: note it). Anything else: stop, it's a return.

## 3.2 Remove the charging resistor

Done in the [soldering session](soldering.md) (its step 3, with 3.3)? Skip to 3.4.

On the usual ZS-042 board the coin-cell holder is on the **underside**, and the charging parts are
on the **chip side, near the 6-pin header**: a tiny resistor marked **201** (200 Ω) with a small diode
beside it. Boards differ, and the drawing in this guide is only a stand-in: **send both photos and
wait for the part to be confirmed before you remove anything.**

1. Flux on the resistor.
2. Put a blob of solder across the whole part so both ends melt together, then slide it off with
   the tweezers. Or heat one end, then the other, lifting a little each time.
3. Clean the pads with the desoldering wick. Check with the magnifier that no solder joins
   neighbouring pads.

If the resistor won't come off cleanly, removing the diode does the same job. Step 3.5 checks it either way.


## 3.3 Pins

If the 6-pin side (32K, SQW, SCL, SDA, VCC, GND) already has pins (ZS-042 boards usually come with
angled ones fitted), skip the soldering. Otherwise solder **angled** header pins there, on the chip side
(3.4 stands the module upright on them). Beep
test each pin to its pad: beep. Each pin to its neighbour: silent. The 4-pin side stays empty.

## 3.4 Wire it

![DS3231 real-time clock on the I2C bus](../generated/bringup/b3-rtc.svg)

The drawing shows the clock beside the board, with its four used pins as wires; on the bench it stands in
row F itself, as step 2 below says. 32K and SQW sit in holes of their own and carry nothing.

Schematic, power:

![DS3231 real-time clock on the I2C bus: power schematic](../generated/bringup/b3-rtc-power.svg)

Schematic, signals:

![DS3231 real-time clock on the I2C bus: signals schematic](../generated/bringup/b3-rtc-signals.svg)

Wiring table, every wire: [b3-rtc](../generated/bringup/b3-rtc.md)

Power off: CYD USB unplugged, station switch off, the battery unplugged (this page runs on USB). No coin cell yet.

1. Board as in 1.5c: the "5V GND" label upright at the top left, the numbers above row A. Two U-wires:
   **J52 → BP52** (3.3 V) and **J53 → BN53** (GND).
2. Stand the clock upright and push its six pins straight into row F, columns 48 to 53, in their printed
   order: 32K in column 48, SQW in column 49, then SCL **F50**, SDA **F51**, VCC **F52**, GND **F53**. The printed side faces row J, the
   coin-cell holder faces row A, over the A-E strips (that is why the probes there sit in row B). 32K and
   SQW are in strips nothing else uses. SCL and SDA land on columns 50 and 51, the bus the CYD's cable is on
   (1.5c). The INA219 and the GPS stay where they are. Look along row E: nothing metal (R3's legs, the
   probe pins) under the coin-cell holder.

Beep tests, each to a fixed spare pin: BP55's spare pin to BN47's: silent. G51's spare pin to I40's: silent.
TP25's spare pin to BP55's: **silent** (5 V and 3.3 V apart). The clock's VCC pin (its solder joint) to BP55's
spare pin: beep; to TP25's: **silent** (not on 5 V). Its GND pin to BN47's: beep. Its SCL pin to I40's: beep.
Its SDA pin to G51's: beep. B51's pin (IO35, page 2) to G51's: **silent**. A short chirp is the CYD's
capacitors; a steady beep is a short.

## 3.5 Check the charging path is gone

1. Power on (USB). Flash a fresh `hwtest`, so the clock starts close to the right time in 3.6:

   ```bash
   touch tools/hw_bringup/main.cpp && pio run -e hwtest -t upload
   ```

   (Without the `touch`, PlatformIO reuses the old build and its old time.)
2. DC volts, black probe on the spare pin in BN47 (page 1, 1.5c), red probe on the coin-cell
   holder's **+** contact (the metal clip that presses on top of the cell), with no cell fitted:
   **below 0.5 V** (with no cell the pin floats, so a few hundred millivolts is normal).
3. About 2.5 to 3.3 V means the charging path is still there. Power off and finish step 3.2.
   Anything between 0.5 and 2.5 V: stop and ask.
4. Power off.

## 3.6 Coin cell

Power off. Hold the clock's base down with one hand and push the CR2032 into the holder with the other,
**+ side (the flat side with the writing) facing away from the clock's own circuit board, towards row A**.
Then repeat the beep tests of 3.4: pushing the cell can lever the clock one column over, which would put
its GND on 3.3 V. Power on (USB). At this power-on `hwtest` finds the clock's "time was lost" flag and
sets it to the time of the build in 3.5. DC volts from the spare pin in BN47 (black probe) to the
holder's top clip (red): **2.9 to 3.3 V**.

## 3.7 Test

Run `pio device monitor` (it restarts the CYD). Expected:

```
HWTEST i2c_scan PASS found: 0x40 0x57 0x68 0x76
HWTEST rtc PASS 2026-11-22 10:18:05 advanced 2 s in 2.1 s
```

0x68 is the clock, and 0x57 is a small memory chip on the same module. The `ina219` line shows FAIL,
near 0 V: expected with the battery unplugged. The time is a few minutes
after you ran the build in 3.5 (QRPickle sets the real time later). If the line says "time was lost"
again, the coin cell isn't making contact.

**If it fails:**
- `rtc SKIP not on the bus`: power off and check the clock's pins sit in F50 to F53 and the two U-wires
  in J52/BP52 and J53/BN53 (the beep tests of 3.4).
- `rtc FAIL ... advanced 0 s`: the clock isn't running. Check the chip's marking (3.1).

## 3.8 Keeps time with the power off

1. Note the time on an `rtc` line, and your phone's time at that moment.
2. Unplug USB (and switch off) for **2 minutes**.
3. Power on. The first `rtc` line shows a time about 2 minutes later, **without** "time was lost".

"Time was lost" again means the coin cell isn't making contact, or it's flat.

## 3.9 Drift over a day

Note the difference between the `rtc` time and your phone's time, to the second. A day later, note
it again. A DS3231SN drifts by well under a second a day: **a change of 2 seconds or more** means a
poor chip.

## Readings to record

| Reading | Value |
|---|---|
| Chip marking | |
| Part removed (resistor or diode) | |
| Found at 0x68 by the dashboard firmware (upright in row F, columns 48-53) | yes, on power-on and after a WiFi restart; POWER light on (2026-12-14) |
| Holder + with no cell, powered (V) | not measured: the clip is hard to reach with the clock upright (201 removed 2026-12-13); checked by touch instead: neither the coin cell nor the battery warm after it went in (2026-12-14) |
| Coin cell (V) | fitted 2026-12-14, not measured; clock found again after power-on with it in |
| After 2 min off: time kept? | |
| Offset to phone: day 1, day 2 (s) | |
