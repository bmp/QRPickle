# v0.4 bring-up: build and test one module at a time

This guide adds the v0.4 modules to the CYD one at a time. Each module is checked with a multimeter
before power goes on, then tested. Nothing is soldered between modules: they join on a breadboard
with jumper wires, so every step can be undone.

The design itself (every part, pin and wire) is [`../station.yaml`](../station.yaml). The pictures
and wiring tables in this guide are drawn from [`../bringup.yaml`](../bringup.yaml) by
`scripts/hw/draw_bringup.py`, which refuses to draw a wire that disagrees with the design.

| Page | What you do | Ends when |
|---|---|---|
| [0. The CYD and the bench](00-cyd-and-bench.md) | Learn the breadboard, measure the CYD, prepare the P1 cable, run the test firmware | You have the CYD's readings and `bme280 PASS` |
| [1. Power](01-power.md) | Battery, charger, switch and diode, the CYD on the battery, the INA219 battery level | The CYD runs on the battery and `ina219 PASS` |
| [2. GPS](02-gps.md) | Check the regulator and TX voltage, wire TX to IO35, get a fix outdoors | `gps PASS` names an M8 chip; a fix |
| [3. Real-time clock](03-rtc.md) | Remove the charging resistor, check it's gone, fit the coin cell | `rtc PASS`; keeps time with the power off |
| 4. microSD card | (to come) | |

## What you need

Only these. If a step seems to need something else, stop and ask.

| Item | Used for |
|---|---|
| The CYD (ESP32-2432S028R), its USB cable, a computer with PlatformIO | Running the test firmware |
| A full-size breadboard (columns 1-60, rows A-J, a + and a − rail along each side) | Joining modules without solder |
| A multimeter with DC volts, resistance, a continuity beep and a 10 A socket | Every check before power |
| A USB meter that plugs in between a USB port and a device | The CYD's current |
| Soldering iron and stand, solder, flux, desoldering wick, tweezers, side cutter, wire stripper, a small flat screwdriver, heat-shrink | Header pins, cable ends, the charger's trimmer |
| The v0.4 parts (`../generated/parts.md`, the *ordered* ones) | |

## Words used in this guide

- **Beep test:** the multimeter on its continuity setting (the one with a sound-wave or diode symbol).
  Touch the two probes to two points: a beep means they're joined.
- **Rail:** the long rows along the board's edges, marked + (red) and − (blue).
- **Strip:** five holes in one column (A-E, or F-J) that are joined inside the board.
- **Berg pin:** one pin snapped off a 2.54 mm male header strip: the black plastic strip of 40 pins
  (sold in India as a "berg strip", elsewhere as a "pin header"). Snap off as many as you need. Soldered
  onto a module, they let jumpers plug on; pushed loose into a hole, one gives a jumper's female end or
  a multimeter probe something to hold.
- **M-F jumper:** a jumper wire with a pin (male) at one end and a socket (female) at the other.

## Safety

- **LiPo battery:** never short its wires, never pierce or bend it, never charge it unattended or
  on anything that burns. If it swells, gets hot or smells, unplug it and put it outside on a
  non-flammable surface. The battery and the charger never go on the breadboard.
- **One power source at a time:** while the CYD's USB cable is plugged in, the station switch stays
  off. The only exception is a measured test at the end of page 1.
- **Multimeter current socket:** after measuring current, move the red lead back to the V socket
  **before** you measure anything else. Left in the 10 A socket, it shorts whatever you touch.

## How the pictures work

Modules are drawn as boxes beside the board; each wire goes from a labelled pin to a hole. Match the
pins by the **labels printed on your module**, not by their position: the order on your board may
differ from the picture. Hole names are row + column (`C40`), or a rail + column (`TP26` = top +
rail, column 26). Dashed wires exist only on the bench. Photos of the real modules replace the
boxes as each step is tested.
