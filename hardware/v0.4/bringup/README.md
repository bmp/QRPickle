# v0.4 bring-up: build and test one module at a time

This guide adds the v0.4 modules to the CYD one at a time. Each module is checked with a multimeter
before power goes on, then tested. Nothing is soldered between modules: they join on a breadboard
with jumper wires, so every step can be undone.

The design itself (every part, pin and wire) is [`../station.yaml`](../station.yaml). The pictures
and wiring tables in this guide are drawn from [`../bringup.yaml`](../bringup.yaml) by
`scripts/hw/draw_bringup.py`, which refuses to draw a wire that disagrees with the design.

| Page | What you do | Ends when |
|---|---|---|
| [0. The CYD and the bench](00-cyd-and-bench.md) | Learn the breadboard, measure the CYD, prepare the P5 cable, run the test firmware | You have the CYD's readings and `bme280 PASS` |
| [1. Power](01-power.md) | Battery, charger, switch and diode, the CYD on the battery, the INA219 battery level | The CYD runs on the battery and `ina219 PASS` |
| [Soldering session](soldering.md) | Every joint for pages 1 to 3 at once (INA219 and GPS pins, the clock's charging part, the P3 cable, the INA219 adapter), after 1.4e | All five joints done and beep-tested |
| [2. GPS](02-gps.md) | Check the TX voltage, wire TX to IO35, get a fix outdoors | `gps PASS` with "(an M8 chip)"; a fix |
| [3. Real-time clock](03-rtc.md) | Remove the charging resistor, check it's gone, fit the coin cell | `rtc PASS`; keeps time with the power off |
| 4. microSD card | (to come) | |
| [5. Power budget](05-power-budget.md) | Measure what the whole station draws in each state and what charging puts back | The table filled in; `station.yaml`'s assumed loads replaced |

## What you need

Only these. If a step seems to need something else, stop and ask.

| Item | Used for |
|---|---|
| The CYD (ESP32-2432S028R), its USB cable, a computer with PlatformIO | Running the test firmware |
| A full-size breadboard (830 holes: columns printed 0-60, rows A-J, a + and a − rail along each side, split in the middle) | Joining modules without solder |
| A multimeter with DC volts, resistance, a continuity beep and a 10 A socket | Every check before power |
| A USB meter that plugs in between a USB port and a device | The CYD's current |
| Soldering iron and stand, solder, flux, desoldering wick, tweezers, side cutter, wire stripper, a small flat screwdriver, heat-shrink | Header pins, cable ends, the charger's trimmer |
| The v0.4 parts (`../generated/parts.md`, the *ordered* ones) | |

## Words used in this guide

- **Beep test:** the multimeter on its continuity setting (the one with a sound-wave or diode symbol).
  Touch the two probes to two points: a beep means they're joined.
- **Rail:** the long rows along the board's edges, marked + (red) and − (blue). Their holes come in
  groups of five; each rail is split in the middle (column 30), so it is two separate halves.
- **Column numbers:** use the numbers printed along rows **A-E** (0 at the 5V/GND label's end) for the
  whole board. The F-J half prints its numbers upside down, counting from the other end: its "20" is
  column 40.
- **Strip:** five holes in one column (A-E, or F-J) that are joined inside the board.
- **Berg pin:** one pin snapped off a 2.54 mm male header strip: the black plastic strip of 40 pins
  (sold in India as a "berg strip", elsewhere as a "pin header"). Snap off as many as you need. Soldered
  onto a module, they let jumpers plug on; pushed loose into a hole, one gives a jumper's female end or
  a multimeter probe something to hold.
- **U-wire:** a short piece of solid wire, pre-bent into a U, from the box of them. It lies flat on the
  board and joins two holes, nothing else.
- **M-M jumper:** a jumper wire with a pin at each end; one end into a cable's socket, the other into a hole.
- **M-F jumper:** a jumper wire with a pin (male) at one end and a socket (female) at the other.
- **Multimeter leads:** black always in **COM**; red in **VΩmA** for volts, resistance and beep tests
  (the 10A socket only where a step measures current).
- **Multimeter settings** (the MAS830L picks no range by itself): DC volts on the **20 V** range,
  resistance on **2k** (2000 Ω), the diode/beep setting for beep tests and diodes (it shows millivolts).
- **Covered end:** a cable end not used: slide heat-shrink on so it sticks out 5 mm past the end,
  pinch the open end shut with pliers while it's still hot (or fold the wire back first), so no metal shows.

## Safety

- **LiPo battery:** never short its wires, never pierce or bend it, never charge it unattended or
  on anything that burns. If it swells, gets hot or smells, unplug it and put it outside on a
  non-flammable surface. The battery and the charger never go on the breadboard.
- **Multimeter current socket:** after measuring current, move the red lead back to the V socket
  **before** you measure anything else. Left in the 10 A socket, it shorts whatever you touch.
- **Power off before you change any wire:** station switch off, the CYD's USB unplugged, and J1
  unplugged when you work near the battery or the charger. No step changes a wire with power on.
- **Never USB and battery together:** don't plug the CYD's USB in while the station switch is on, and
  don't switch on while USB is plugged in. Battery power could flow back into the computer's USB port.
- **Move the bench only unpowered:** USB and J1 unplugged; check every jumper is still seated before
  powering it again.
- **Never pull a jumper's male end out of a powered board.** A loose live pin can touch the 3.3 V rail
  or the I2C bus strips, and 5 V there destroys the sensors and the CYD's pins. Lift the female end off the
  module instead.
- **Beep tests only on an unpowered circuit:** switch off, USB unplugged, J1 unplugged.
- **Measure against a rail, not a neighbouring pin:** black probe in a − rail hole, red probe on the one
  pin you're measuring. A slipped probe between two pins can short them.
- **Probe a spare berg pin, not a wire's pin:** a pin soldered to a wire has its top under heat-shrink.
  To measure a strip or rail, push a spare berg pin into another hole of it and probe that. The two
  pins of a measuring pair sit **at least 5 columns apart**, never side by side on neighbouring rails.
- **Beep tests on a module pin with a jumper on it:** touch the probe to the pin's solder joint on the
  underside of the module.
- **Label the cables:** tape flags "P5" and "P3" on the two 1.25 mm cables, and read the socket's
  printed label before every plug-in. The plugs fit each other's sockets, and 5 V in P3 destroys IO21.
- **J1 only when the battery is needed:** unplug J1 whenever a step doesn't use the battery (pages 2
  and 3 run on USB). If the station button gets pressed while USB is in: unplug USB at once.
- **Label the rails** with tape in step 0.1 (5V, GND, 3V3, GND; after 0.2, tape over the holes of the four unused rail halves),
  and before every power-on that uses both rails, check that the top + rail and the bottom + rail
  don't beep: 5 V on the 3.3 V rail destroys every I2C module.
- **Use an anti-static mat** and touch it before handling the boards.

## Photos

Each page starts with a **Photos needed** list. Take those photos as you reach each step and send
them in. They replace the drawings in the pictures, so the guide ends up showing the real parts.

- **Parts:** from directly above (phone held flat, a step back, zoomed in a little), on a plain
  background, a ruler beside the part in the same plane, the printed pin labels readable. Front and back.
- **Finished steps:** from above, the whole bench, after the step's test has passed.
- **File names** as listed (for example `CHG-front.jpg`). They go in
  [`photos/`](photos/README.md), published under CC BY 4.0 with the rest of the guide.

## How the pictures work

Every step has three pictures, all drawn from the design so they can't disagree with it:

- **Breadboard view:** everything on the bench at that step. Parts added in the step have an orange
  dashed box marked NEW; parts and wires from earlier steps are faint. Each new cable has a tag
  saying what it is (JST-SM plug, M-F jumper, soldered, ...). Each wire ends at a labelled pin or at
  a hole, circled and named: row + column (`H40`), or a rail + column (`TP26` = top + rail, column 26).
  Dashed wires exist only on the bench.
- **Schematics** (power and signals): the circuit with standard symbols. Parts not on the bench yet are grey.
- **Wiring table:** every wire with both ends, what it physically is and its line.

Every picture has a **legend** naming each part (its ID, what it is and what it does), the wire colours
and the line styles. The parts are drawings until your photos replace them: match pins by the
**labels printed on your part**, not by their position in the picture.

The IDs are this guide's own. The CYD prints its own part labels (D1, R2, C1 ... on its back): those
are different parts, never the ones in this table.

| ID | Part |
|---|---|
| BAT | LiPo battery, 3.7 V 2500 mAh |
| CHG | Charger / boost module: charges the battery from USB-C, boosts it to 5.4 V. **Not** the INA219. |
| SW1 | Power switch: 16 mm latching push button |
| D1 | Diode 1N5819 |
| INA | INA219 board (CJMCU-219): measures the battery's voltage and current |
| INAB | The INA219 adapter: a JST-SM plug pair with the INA219 in its + wire, between J1's halves |
| BME | BME280 sensor |
| GPS | GPS module NEO-M8N with its ceramic antenna |
| RTC | Real-time clock DS3231 (ZS-042 board) |
| CYD | The display board |
