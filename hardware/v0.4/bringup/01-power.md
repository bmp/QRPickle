# 1. Power: battery, charger, switch, diode and battery level

The battery feeds the **charger** (CHG in the pictures): a small charge-and-boost board that charges the
battery from its USB-C port and turns 3.7 V into 5.4 V. It is a separate board from the INA219. A latching
push switch turns the station on. A diode (D1) drops the voltage to about 5 V and stops the CYD's USB
power flowing back into the charger. The INA219 sits in the battery's + wire and measures the battery's
voltage and current, charging and discharging, for the battery level.

Each part is checked on its own before it feeds the CYD. **Never plug the CYD's USB in while the
station switch is on**, and never switch on while USB is plugged in. Whether the two can safely be
joined (battery power flowing back into the computer's USB port) isn't known yet; it gets its own
test later, with a wall charger instead of a computer.

You need: the battery (BAT), the charger (CHG), the JST-SM plug pairs (J1, J2), the switch (SW1), a
1N5819 diode (D1), the INA219 board, a third JST-SM plug pair (for the INA219 adapter), header pins,
F-F, M-F and M-M jumpers, six U-wires, berg pins, heat-shrink, Kapton or insulating tape, the P5 cable from page 0, the multimeter, the USB meter, a USB
phone charger and a cable from the USB meter's output to the charger's USB-C port (without one, skip the
current reading in 1.3 step 11).

**The charger isn't filtered yet.** The final design puts a coil and two capacitors after the
charger to keep its switching noise off HF. They aren't fitted for these tests (`no_filter` in the
wiring tables), which changes nothing electrically.

## Photos needed

Send these as you go (how: [README](README.md#photos)). They replace the drawings of these parts.

| File | What | When |
|---|---|---|
| `BAT-front.jpg`, `BAT-back.jpg` | The battery (BAT), both sides, the protection board end visible | Sent (2026-11-22) |
| `CHG-front.jpg`, `CHG-back.jpg` | The charger (CHG), both sides: pad labels, trimmer, USB-C, any button | Sent (2026-11-22) |
| `SW1-lugs.jpg` | The switch (SW1) from the side, its lugs visible | Sent (2026-11-22) |
| `D1-R2.jpg` | The diode (D1) and the 1 kΩ resistor (R2) side by side | Sent (2026-11-22) |
| `switch-assembly.jpg` | The switch with D1, J2 and the jumper half soldered on | Sent (2026-11-23, before taping) |
| `b1-2-switch.jpg` | The bench after 1.3 | Skipped (owner, 2026-11-23): the drawing stays |
| `b1-3-cyd.jpg` | The bench with the CYD running on the battery | Sent (2026-11-24, interim: during 1.4, before 1.4c-e) |
| `INA-front.jpg`, `INA-back.jpg` | The INA219 board (INA), both sides | Sent before soldering (2026-12-08: Vin+ and Vin− on the header row and as two big holes on the top edge; 0.1 Ω shunt R100; address 0x40; 2026-12-13: a green 2-pin screw terminal came with it, for the big holes) |
| `INAB-adapter.jpg`, `INAB-back.jpg` | The finished adapter: the INA219 with its two plug halves, from the printed side and from underneath (taped) | Sent (2026-12-13; INAB-back before the terminal joints were taped) |
| `BME-front.jpg`, `BME-back.jpg` | The BME280 sensor (BME), both sides | Sent (2026-12-08: 7SEMI board, 3V3 GND SDA SCL) |
| `b1-4-ina.jpg` | The bench after 1.5 | Not taken: the bench was rebuilt (2026-12-14); `b3-rtc.jpg` shows the final layout |

## 1.1 The battery

1. Look: the pack is flat (not swollen), and there's a small circuit board under the tape where the
   wires leave the pack. That's the protection board. **No protection board: stop.** The pack needs
   one before use.
2. DC volts across the plug's two contacts (red probe on the red wire): **3.6 to 4.2 V**.
   **Below 3.0 V: stop.** A LiPo that low isn't safe to charge. 3.0 to 3.6 V is fine: the pack is just
   low, and you charge it in 1.3 step 11 before the CYD runs on it.
3. Take a JST-SM pair and plug its two halves together. Beep test red wire to red wire: **beep**.
   If black beeps to red instead, the colours cross over: mark which wire continues the red one.
   Unplug the halves.
4. Fit the plug, **one wire at a time** (cutting both at once can short the pack):
   1. On the battery goes the half with **sockets (holes)**, not pins, so nothing live can be touched.
   2. Cut the red wire only, just behind the old plug. Strip 5 mm, slide on heat-shrink, solder it to
      the plug half's red wire, shrink it.
   3. Then the black wire the same way.
5. DC volts at the new plug: the same reading as step 2, **red positive**.


## 1.2 The charger and its plugs (no power yet)

![Battery and charger, on their own](../generated/bringup/b1-1-charger.svg)

Schematic, power:

![Battery and charger, on their own: power schematic](../generated/bringup/b1-1-charger-power.svg)

Wiring table, every wire: [b1-1-charger](../generated/bringup/b1-1-charger.md)

Before you start, look at the charger and its photo ([`CHG-front.jpg`](photos/CHG-front.jpg); the
owner's board has the chip J5019). Its pads, as printed:

| Printed | Where (USB-C at the bottom) | Used for |
|---|---|---|
| **BAT+**, **BAT−** | the two big holes along the top edge: BAT+ the left one (label on its left), BAT− the right one | the battery (J1) |
| **VOUT+**, **VOUT−** | the two big holes at the bottom-left: VOUT+ the hole in the very corner, VOUT− the next big hole to its right, beside the printed VOUT− | the boosted output (J2) |
| **IN+**, **IN−** | either side of the USB-C socket | **nothing**: a second charging input. Never the battery |

The row of three small holes just above the two VOUT holes stays empty. The **trimmer** is the small round part with a cross
slot, beside the resistor printed 222. **A board without a trimmer, or with a 5 V / 9 V selector
instead: stop and ask.** The steps below depend on setting 5.4 V.

1. **Find J1's + wire before it touches the charger.** Plug the other half of J1 (the half with pins,
   its wires still free) onto the battery's plug. Keep its two bare ends apart (tape one). DC volts
   (20 V range) across the two ends: the end under the red probe when it reads **+3.0 to 4.2 V** (the
   same as in 1.1) is **+**. Mark it, then unplug.
2. Solder that half to the charger's battery pads: the marked + wire to **BAT+**, the other to **BAT−**.
3. Battery unplugged, beep tests: BAT+ to BAT−: **silent**. BAT− to VOUT−: **beep** (the design relies on
   it; silent: stop and ask). Then check the soldered J1 half the right way round: its **marked +**
   pin (in the plug) to VOUT−: **silent**; its other pin to VOUT−: **beep**. Otherwise the wires are
   swapped on the pads: re-solder before J1 is ever plugged (a battery the wrong way round damages
   the charger).

The charger gets its first power in 1.3, once the switch and diode give a safe place to measure.

## 1.3 Switch and diode to the 5 V rail

![Switch and diode to the 5 V rail](../generated/bringup/b1-2-switch.svg)

Schematic, power:

![Switch and diode to the 5 V rail: power schematic](../generated/bringup/b1-2-switch-power.svg)

Wiring table, every wire: [b1-2-switch](../generated/bringup/b1-2-switch.md)

![The switch assembly: SW1 with D1 soldered to its − lug](../generated/bringup/switch-assembly.svg)

1. **Check the switch** (SW1, the red R16-503AD). It has two lugs, moulded **+** and **−** on its
   back. The marks belong to the version with a light; this one has none, so they say nothing about
   polarity: the guide uses them only as names. Beep test **+ lug to − lug**: **silent** with the
   button out, **beep** with it latched in. Anything else: stop and ask.
2. **J2**, battery unplugged: plug its two halves together and beep red to red, as for J1. Whatever
   the colours, call the wire that continues the socket half's red **the charger wire**, and the
   other **the ground wire**; tag them. Solder the half with **sockets** to the charger's VOUT pads (the
   two big holes at the bottom-left corner, not IN+/IN−): red to **VOUT+**, black to **VOUT−**. Beep test VOUT+ to VOUT−: **silent**.
   **J2's pin half:** the charger wire to the switch's **+** lug (leave the tip of the lug bare, so it
   can be measured; cap it with a short piece of heat-shrink, not shrunk, whenever you're not measuring). The ground wire: solder a berg pin to its end (heat-shrink): it goes into the
   top − rail.
3. **D1:** the stripe end is the cathode (K). Solder the other leg (anode, A) to the switch's **−** lug.
   Solder half of a jumper (cut it in the middle) to the cathode: a half with a **pin** end (from an
   M-M or M-F jumper, as the owner did) goes straight into the board; a female half needs a berg pin.
   Keep D1's legs short and cover them with heat-shrink from the lug to the jumper: bare, they carry
   5.4 V next to the ground wire's pin.
   Heat-shrink both joints.
4. **Check D1 as fitted**, with the multimeter's diode setting (the ▶| symbol): red probe on the
   switch's **−** lug, black on the pin at the end of D1's jumper (with a female end: push a spare
   berg pin into it). About **100 to 350** (millivolts; some meters show 0.100 to 0.350). Swapped
   round: "1" or OL. A reading the other way round means D1 is soldered backwards: fix it now.
   Owner's D1, 2026-11-23: 0.143 and "1".
5. Battery unplugged, switch off: D1's jumper into **TP26** (a pin end straight in; a female end
   onto a berg pin pushed into TP26). Push the
   ground wire's pin into **TN22**. Push a spare berg pin into TN11 and one into TP25, to measure on
   (14 columns apart, so a slipped probe can't bridge them).
6. Beep test: TP25's spare pin to TN11's: **silent**.
7. **First power, and set 5.4 V.** Switch **off**. Take the cap off the + lug. Plug J1 and J2. DC volts (20 V range): black
   probe on the spare pin in TN11, red probe on the bare tip of the switch's **+** lug (that's the
   charger's VOUT+). Away from the charger's pads, a slipped probe can't short anything.
   - A negative reading: **unplug J1 at once**. J2's wires are crossed.
   - Turn the trimmer slowly until it reads **5.40 V**, a few degrees at a time. Anything from
     **5.37 to 5.46** is fine (simulated at 5.46 V, 2026-11-23: every power-path case passes; the
     owner's trimmer stopped at 5.46). Don't chase it exactly: these trimmers are coarse. The output
     can creep up after setting (owner's: 5.46 V rose to 5.52 V in 2 minutes): set it near 5.40 and
     judge it by the reading after 2 minutes (step 8). A small round trimmer like the owner's turns less than one turn: it may have stops (never
     force past one) or turn freely, and then the reading can jump past the gap: if it jumps,
     turn back (a multi-turn one may need many turns). Use a screwdriver whose shaft is covered (heat-shrink or tape up to the tip) and touch
     nothing but the trimmer. **Above 5.5 V, don't connect anything.**
   - About 3.6 to 4.2 V, or 0 V: the charger's output is off. It may need a press on its button (if
     it has one). If that doesn't help, stop and ask.
8. Wait 2 minutes and read it again. If it fell to the battery's voltage (about 4 V) or to 0 V, the
   charger switches itself off when nothing draws current: note how long it took (step 1.4d tests it
   with the CYD), and wake it again before step 9.
9. Switch **on**. DC volts, red probe on the spare pin in TP25, black on TN11's: **+5.0 to 5.4 V**
   (the diode drops little with nothing connected). Anything else: switch off and stop. (About 4 V or
   0 V: the charger switched itself off, see step 8.)
10. Switch off. Put the cap back on the + lug.
11. **If the pack read under 3.6 V in 1.1, charge it now, before the CYD runs on it.** Switch off. Plug
    a USB phone charger into the charger's USB-C port through the USB meter (you need a cable from
    the meter's output to a USB-C plug; without one, plug the phone charger in directly and skip the
    reading). The meter shows the current going in at 5 V: **above 1.1 A, unplug and stop** (that's
    more than about 1.25 A into this 2500 mAh pack, too fast). Charge only while you're there to
    watch, on a surface that doesn't burn, until the pack reads 3.9 V or more (unplug the phone charger, then
    J1, and measure at the battery's plug as in 1.1).

Re-measure at the switch's + lug at the start of **every** session that uses the battery: the trimmer moves when
it's bumped. Switch **off**, USB unplugged, J1 plugged; measure as in step 7; above 5.46 V, turn it
back to about 5.40 V before switching on.

## 1.4 The battery feeds the CYD

![The battery feeds the CYD through P5](../generated/bringup/b1-3-cyd.svg)

Schematic, power:

![The battery feeds the CYD through P5: power schematic](../generated/bringup/b1-3-cyd-power.svg)

Wiring table, every wire: [b1-3-cyd](../generated/bringup/b1-3-cyd.md)

The owner's bench at this step (2026-11-24, the CYD running on the battery, no USB cable):

![The owner's bench during 1.4: the CYD runs on the battery through P5](photos/b1-3-cyd.jpg)

### a. Connect

1. The CYD runs the normal dashboard firmware (page 0, step 0.5.4), so you can see it working.
2. **Unplug the CYD's USB cable** and **J1**. Switch off.
3. **Polarity against the CYD** (unpowered): plug the cable flagged **P5** into the socket printed
   **P5** (P3 takes the same plug: check the print every time). Beep test from its **GND**
   pin to the BME280's GND pin (the BME280 is still on the CN1 cable from page 0): **beep**. From its **VIN** pin to the BME280's GND pin: **no steady
   beep** (a short chirp is the CYD's capacitors charging). Unplug the cable from P5.
4. Pins into the board, cable **not** in P5 yet: VIN pin into **TP29**, GND pin into **TN28**.
5. Plug J1 back in. Switch on. DC volts, red probe on the spare pin in TP25, black on TN11's: **+5.0 to 5.4 V**. Switch off.
6. Plug the P5 cable into the socket printed **P5**.

### b. First power

Switch on. The CYD should start as it does on USB. If the screen stays dark or flickers, switch
off at once and note what you saw.

### c. Under load: done

Done on 2026-12-08: at full backlight the CYD ran 15 minutes, and 1 hour 3 minutes in all, on the
battery without a restart (uptime over WiFi), and nothing got warm. The CYD's input read 4.86-4.90 V on
2026-11-23 (it needs at least 4.6 V). Nothing to repeat: a part-used battery doesn't change it.

### d. Screen asleep: done

Done on 2026-12-08: the CYD kept running with the screen asleep and woke at once on touch.

### e. Charging (do this next)

This checks that the charger charges the battery and stops when it's full, and it fills the battery
for the tests after it. Charge only while you're there, on a surface that doesn't burn.

1. Switch **off**. The CYD's USB unplugged. J1 plugged in.
2. Plug a USB **wall** phone charger (never the computer) into the USB meter, and the USB meter into the
   charger module's USB-C port with a USB-A to USB-C cable (a C-to-C cable may give nothing on this
   board).
3. After 1 minute, read the USB meter: **under 1.1 A** (about 1.25 A into this 2500 mAh pack is too
   fast). Above 1.1 A: unplug and stop. Note the current and which of the charger's two small lights is on.
4. Let it charge. Every half hour, touch the battery and the charger board: warm is fine, too hot to
   keep a finger on is not (unplug and stop).
5. When the light changes (full), note the time and the mAh the USB meter counted. Unplug the phone
   charger, then J1. DC volts at the battery's plug, as in 1.1: **4.15 to 4.20 V**. **Above 4.20 V:
   stop and ask** (the charger doesn't stop where it should).
6. **Charging while running:** J1 back in, the phone charger plugged in again, then switch **on**. The
   CYD runs while the battery charges. Leave it a few minutes: it must not restart (uptime in the web
   console). If it does, the rule becomes "charge with the station off". Switch off, then unplug the
   phone charger.

## 1.5 Battery level: the INA219 in the battery's + wire

![INA219 in the battery's + wire, on the I2C bus](../generated/bringup/b1-4-ina.svg)

Schematic, power:

![INA219 in the battery's + wire: power schematic](../generated/bringup/b1-4-ina-power.svg)

Schematic, signals:

![INA219 on the I2C bus: signals schematic](../generated/bringup/b1-4-ina-signals.svg)

Wiring table, every wire: [b1-4-ina](../generated/bringup/b1-4-ina.md). The whole station as blocks:
[block diagram](../generated/blocks.svg).

The INA219 measures the battery's voltage and its current, charging and discharging. Its 0.1 Ω resistor
(printed **R100**) sits in the battery's **+** wire. For that, it is built into an **adapter** (INAB): a
JST-SM plug pair with the INA219 in its + wire, plugged between the two halves of J1. The battery's
− passes straight through. Take the adapter out and J1 plugs together as before: the station then
runs without the battery level.

**The terminal** is the green 2-pin screw terminal that came with the INA219. It sits in the two big holes
on the edge by the R100, printed **Vin−** and **Vin+** (not the four corner mounting holes), with its
wire openings facing **outwards**, away from the board. Its **Vin+ side** is the one by the printed
**Vin+**; its **Vin− side** the one by **Vin−**.

**The adapter's + side is live whenever the battery is plugged in**, with the switch on or off. So:
build and check it with the battery unplugged; plug the battery in **last** and unplug it **first**.

### a. The INA219's pins

Done in the [soldering session](soldering.md) (joint 1)? Do the beep tests in step 3 again, then go on
with 1.5b.

1. Solder header pins into **Vcc, Gnd, Scl and Sda** only: the long ends up, on the printed side; solder
   underneath. Break or pull the last two pins off a 6-pin strip. Solder the **terminal** into the two big
   holes the same way: openings facing outwards, solder underneath. **Leave the header's Vin−
   and Vin+ holes empty**: in this design they carry the battery's voltage (up to 4.2 V), and Vin− sits
   next to Sda. A jumper put on the wrong pin there could damage the CYD, whose pins take at most 3.6 V.
   Put a small piece of Kapton or tape over those two empty holes, on both sides of the board.
2. Look at the A0 and A1 pads: no solder bridge (that keeps its address at 0x40).
3. Beep tests:

   | Probe on | Probe on | Expected |
   |---|---|---|
   | the terminal's **Vin+** screw | its **Vin−** screw | beep (the R100 joins them) |
   | the terminal's **Vin+** screw | the **Gnd** pin | silent |
   | the terminal's **Vin+** screw | the **Sda** pin | silent |
   | each header pin | its neighbour | silent |

### b. Build the adapter

Done in the [soldering session](soldering.md) (joint 5)? Do the checks in step 9 again, then go on
with 1.5c.

**J1 unplugged** all through this step, the station switch off, the CYD's USB unplugged: the battery's
plug stays free (tape over it). Nothing here needs the battery.

1. Take a new JST-SM pair. Plug its two halves together and beep test red wire to red wire: **beep**.
   If black beeps to red instead, the colours cross over: note it. Unplug the halves.
2. Tag the half with **pins** "**A-BAT**" (it takes the battery's plug) and the half with **sockets**
   "**A-CHG**" (the charger's J1 half plugs into it).
3. **The charger's + on A-CHG:** plug the charger's J1 half (pins) into A-CHG. Beep from the charger's
   **BAT+** pad to each free end of A-CHG: the end that beeps is **+**. Mark it, then unplug.
4. **The battery's + on A-BAT:** A-BAT has the same pins as the charger's J1 half, so the pin that sits
   where the charger's + pin sits meets the battery's +. Plug A-BAT into A-CHG (the two halves of the
   new pair) and beep from A-CHG's marked **+** end to each free end of A-BAT: the end that beeps is
   **A-BAT's +**. Mark it and unplug. Then beep from that marked end to each of A-BAT's two pins: put a
   dot of marker on the housing beside the pin that beeps: that is **A-BAT's + pin**.
5. Strip 6 mm off the two **+** ends and twist the strands tight (don't tin them: solder in a screw
   terminal loosens over time). Open the terminal's screws. A-BAT's **+** into the terminal's **Vin+**
   side, A-CHG's **+** into its **Vin−** side, no bare copper showing outside; tighten. Tug each wire:
   it holds. (Swapped, nothing is harmed: both sides are battery +; the current would only read with
   the wrong sign in 1.5e.)
6. The two **−** wires: strip 5 mm, slide heat-shrink over one, twist the bare ends together, solder, and
   shrink the heat-shrink over the joint.
7. Cover the terminal's two solder joints underneath the INA219 with Kapton or tape (they'll carry the
   battery's +), and check the tape from 1.5a still covers the header's two empty Vin holes.
8. Twist each half's + and − wires loosely together.
9. Checks, battery still unplugged:

   | Probe on | Probe on | Expected |
   |---|---|---|
   | A-BAT's **+** pin (the marked one) | the terminal's **Vin+** screw | beep |
   | A-BAT's **+** pin | A-BAT's other pin | silent |
   | A-BAT's other pin (−) | the terminal's **Vin+** screw | silent |
   | the terminal's **Vin+** screw | the INA219's **Gnd** pin | silent |

   Then plug the charger's J1 half into A-CHG and go on:

   | Probe on | Probe on | Expected |
   |---|---|---|
   | the charger's **BAT+** pad | the terminal's **Vin−** screw | beep |
   | the charger's **BAT+** pad | A-BAT's **+** pin | beep (through the R100) |
   | the charger's **BAT−** pad | A-BAT's other pin (−) | beep |
   | the charger's **BAT+** pad | A-BAT's other pin (−) | **silent** (a short chirp is the charger's capacitors; a steady beep is a short) |

   Anything else: stop and don't plug the battery in. Swapped + and − would damage the charger.

Leave A-CHG plugged onto the charger's J1 half. Send `INAB-adapter.jpg` and `INAB-back.jpg`.

### c. Wire the I2C side

Switch off, the CYD's USB unplugged, **the battery unplugged** (all of 1.5c and 1.5d are unpowered).
Hold the breadboard so the handwritten "5V GND" label reads upright at the top left, and use the column
numbers printed above row A. The bus runs along columns **40 (SCL)** and **41 (SDA)**, and two U-wires carry
it to columns **50** and **51**, where the CYD (and later the clock) plug in. Leave A to E, columns 36 to 45,
empty.

1. U-wires (the solid ones from the box), each pressed flat onto the board:
   **J38 → BP38** (3.3 V), **J39 → BN39** (GND), **J40 → J50** (SCL), **I41 → I51** (SDA).
2. INA219 beside the board, four M-F jumpers (female end on the module, by the labels printed on it):
   **Vcc → F38**, **Gnd → F39**, **Scl → F40**, **Sda → F41**.
3. BME280, four M-F jumpers: **VIN → BP57**, **GND → BN58**, **SCL → H40**, **SDA → H41**.
4. The CYD's own cable is on the BME280 today, and that works. **Before unplugging it, tag each of
   its four ends** with the BME280 pin it sits on (VIN, GND, SCL, SDA). Then unplug it, push four
   M-M jumpers into **BP46, BN46, H50, H51** and put the ends on them by those tags:
   VIN → BP46 (3.3 V), GND → BN46, SCL → H50, SDA → H51.
5. Spare berg pins, only to measure on: **I40** and **G50** (SCL, either side of its U-wire), **G51** (SDA),
   **BP55** (3.3 V), **BN47** (GND).
   Every check below ends on one of these or on TP25 / TN11, never on the far end of the wire it checks:
   that way it also proves the wire's hole is the right one.
6. Ground link (bench only): an M-M jumper from **TN16** to **BN32**.

### d. Check before power

| Probe on | Probe on | Expected |
|---|---|---|
| BP55's spare pin | BN47's spare pin | silent (3.3 V not shorted) |
| TP25's spare pin | TN11's spare pin | silent |
| **TP25's spare pin** | **BP55's spare pin** | **silent (5 V and 3.3 V apart)** |
| INA219's Vcc pin (its solder joint) | BP55's spare pin | beep (on 3.3 V) |
| INA219's Vcc pin (its solder joint) | TP25's spare pin | **silent** (not on 5 V) |
| INA219's Gnd pin (its solder joint) | BN47's spare pin | beep |
| INA219's Scl pin (its solder joint) | I40's spare pin | beep |
| INA219's Sda pin (its solder joint) | G51's spare pin | beep (through the SDA U-wire) |
| BME280's VIN pin (its solder joint) | BP55's spare pin | beep |
| BME280's VIN pin (its solder joint) | TP25's spare pin | **silent** |
| BME280's GND pin (its solder joint) | BN47's spare pin | beep |
| BME280's SCL pin (its solder joint) | I40's spare pin | beep |
| BME280's SDA pin (its solder joint) | G51's spare pin | beep |
| G50's spare pin | I40's spare pin | beep (the SCL U-wire) |
| G50's spare pin | G51's spare pin | silent (SCL and SDA apart at the CYD end) |
| G51's spare pin | I40's spare pin | silent (SDA and SCL apart) |
| G51's spare pin | BP55's spare pin | silent (SDA not on 3.3 V) |
| I40's spare pin | BN47's spare pin | silent (SCL not on ground) |
| TN11's spare pin | BN47's spare pin | beep (the ground link) |
| the terminal's **Vin+** screw | BN47's spare pin | **silent** (the battery's + not on ground) |

"Silent" with the CYD connected can start with a short chirp: that's its capacitors charging. A steady
beep is a short.

### e. Test the current (station on, the Portable edition)

1. Plug the **battery into A-BAT** (last). Measure at the switch's + lug as at the start of every session
   (5.37 to 5.46 V).
2. Switch **on** (the CYD's USB stays unplugged). The CYD starts as before and joins WiFi.
3. The battery level is built only into the **Portable** edition. Claude puts it on the CYD over WiFi now
   (`tools/ota_upload.sh <ip> qrpickle-portable`; the settings stay); the CYD restarts by itself.
4. Set the backlight to full. Open **Menu → System**: the **BATTERY** box shows about **3.6 to 4.2 V** and
   a **positive** current of a few hundred mA. Then restart it once more from the web console (System →
   Restart, no touching the bench) and look again: the INA219 and the BME280 are looked for only at start, so
   a jumper that only just touches shows as **not fitted** after one restart and not after the next.
5. DC volts, **200 mV** range, the red lead in the meter's **V** socket (never 10 A here): red probe on
   the terminal's **Vin+** screw, black probe on its **Vin−** screw. They sit 0.1 Ω apart, so a slip
   between them does nothing; keep both probes on the screws, well away from the header pins at the
   other edge. The reading in mV times 10 is the current in mA:
   it agrees with the BATTERY box within **10 %**. Note both.
6. **Only if 1.4e step 6 passed** (no restart while charging and running): plug the wall phone charger
   into the charger module's USB-C port. Within 10 seconds the BATTERY current drops by the charging
   current, usually below zero (minus = the battery is charging). Unplug the phone charger. If 1.4e
   step 6 failed, switch off first: the CYD then can't show it, so skip this check.
7. Switch **off**.

### f. Test the voltage and the I2C bus (`hwtest`)

1. Switch **off**, the battery in A-BAT. Plug the CYD into USB and flash the test firmware:
   `pio run -e hwtest -t upload`. Then `pio device monitor`. (The switch stays off: USB powers the CYD.)
2. Expected:

   ```
   HWTEST i2c_scan PASS found: 0x40 0x76
   HWTEST bme280 PASS ...
   HWTEST ina219 PASS 3.912 V (LiPo 3.0-4.25 V)
   ```

3. DC volts (20 V range, the red lead in the **V** socket), black probe on the spare pin in TN11, red
   probe on the terminal's **Vin+** screw: it agrees with the
   `ina219` line within **0.05 V**. Probe there, never on the charger's pads: BAT+ and BAT− sit side by
   side, and a slip between them shorts the battery.
4. The 3.3 V rail: DC volts from BN47's spare pin (black) to BP55's (red): **3.2 to 3.4 V**.

**If it fails:**
- `ina219 SKIP`: check the INA219's Sda, Scl, Vcc and Gnd jumpers, and that its A0/A1 pads are open.
- `ina219 FAIL 0.000 V`: the battery isn't plugged into A-BAT, or a + wire of the adapter is loose.
- `i2c_scan FAIL unexpected`: an address bridge on the INA219.
- The current in 1.5e is **negative while discharging**: the adapter's + wires are in the wrong big
  holes. Nothing is damaged; swap them (battery unplugged).

When it passes, leave `hwtest` on: pages 2 and 3 use it. Unplug USB, then the battery.


## Readings to record

| Reading | Value |
|---|---|
| Battery on arrival (V) | 3.89 (2026-11-22) |
| Charger output at the switch's + lug, set to (V); after 2 min | 5.46 rose to 5.52; reset to 5.42, steady at 5.41-5.42 (2026-11-23) |
| 5 V rail, switch on, nothing connected (V) | 5.26 before setting; 5.35 at 5.42 V (2026-11-23) |
| CYD input on the battery at full backlight (V), restarts in 10 min | 4.86-4.90 V across brightness levels, first run 2026-11-23; no restart: 15 min at backlight 255 and 1 h 3 min in all, no crash (2026-12-08, uptime over WiFi; rail not read with the meter during it) |
| Screen asleep 5 min: still running? | Yes: kept running asleep, woke at once on touch (2026-12-08) |
| Charging current, station off, after 1 minute (A); which light | 1.0 falling to 0.9 A at 5.6-5.7 V (5-6 W), USB meter; light: red (2026-12-13); 0.61 A at 5.56 V (3.41 W), CYD on its own USB, not on the battery (2026-12-14) |
| Full: time taken, mAh counted, battery at its plug (V) | not yet: first session 2026-12-13 23:57 to 2026-12-14 ~01:25 (stopped, still red), 1180 mAh counted (USB meter), current 1.0 falling to 0.38 A at 5.48 V; battery 3.93 V at its plug after (still in the constant-current stage: the falling current was the chip's heat limit); second session 2026-12-14 (meter not cleared): 0.61 falling smoothly to 0.26 A at 5.42 V, stopped by hand at 1736 mAh counted in all, light still red; battery 4.08 V at its plug after; plugged back in at 0.25 A: light **green**, 0.00 A at 5.21 V, **1894 mAh** counted in all (2026-12-14); battery at its plug: **4.10 V** (MAS830L 20 V range, just after unplugging; under the expected 4.15, never above 4.20: recheck with the INA219 at the next full charge) |
| Charging while running: restarted? (yes/no) | No: 327 s up, reset reason power-on (2026-12-14, `/api/status`); 0.625 A at 5.569 V (3.49 W) on the USB meter; the charger's light turned red again and stays red while the CYD runs (the load passes through the battery's side, so it doesn't see "full") |
| INA219 current: BATTERY box vs multimeter (mA) | multimeter −21.4 mV across Vin+/Vin− = −214 mA, while the INA219 went from −228 to −198 mA (charging, current falling); within 10 %, PASS (2026-12-14) |
| INA219 current while charging (mA) | −228 to −230 mA, battery 4.109 V, no restart (uptime 371→382 s); wall in 5.572 V 0.553 A 3.05 W (2026-12-14, /api/status) |
| `ina219` reading vs multimeter (V) | INA219 3.84-3.85 V (`/api/status`, +344-351 mA running on the battery) vs multimeter 3.84-3.85 V from TN11 to the Vin− screw; PASS (2026-12-14, over WiFi, not `hwtest`) |
| 3.3 V rail (V) | 3.33 at BP55, 3.34 at the INA219's Vcc; 5 V rail 4.64 at TP25 (battery, CYD running) (2026-12-14) |
