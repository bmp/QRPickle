# Hardware

Designs for add-on hardware around the CYD. Today: the **v0.4 portable station** (battery, GPS,
real-time clock, battery-level sensor, microSD card), now in bench validation rather than design-only.

## Current v0.4 status

The battery/charger, GPS, RTC and INA219 have been ordered and brought onto the bench. Tests so far
include the power path, INA219 readings against a meter, indoor GPS reception and RTC detection.
The bench battery is a 2.5 Ah test pack; the 10 Ah field pack is still planned, as are the L1/C1/C2
filter parts and microSD integration.

Firmware support is partial: the Portable edition reports battery readings, GPS NMEA position/fix
data is available to status and the System screen, and the RTC is detected but not yet used for
timekeeping. Remaining physical checks include the GPS outdoor fix and signal-level verification,
battery-only power/runtime and charge-end measurements, and RTC holdover/drift. See
[`docs/TASKS.md`](../docs/TASKS.md) for the open firmware and validation work.

The GPS TX check in the generated arrival checklist has a one-slice manual clarification for the
recorded meter reading; `station.yaml` remains unchanged and authoritative for generation. Reconcile
that source criterion and regenerate the checklist in a later hardware-design change.

## v0.4: how it fits together

[`v0.4/station.yaml`](v0.4/station.yaml) is the only place the design is written: every part (with
store, price and how many were ordered), every pin, wire, plug, voltage, current and I2C address.
Each rating says where it comes from (a datasheet, a store listing, a measurement, or "assumed" with
a check to do on the real part). Everything else is generated from it or checked against it:

| What | Where | Made by |
|---|---|---|
| Schematics | [power](v0.4/generated/schematic-power.svg), [signals](v0.4/generated/schematic-signals.svg) (`.png` previews locally) | `scripts/hw/draw_schematic.py` (schemdraw): part positions written there, every wire drawn from the YAML |
| Block diagram | [blocks](v0.4/generated/blocks.svg) | `scripts/hw/draw_blocks.py`: box positions written there, one line per cable from the YAML (ground not drawn) |
| Parts list (ordered, used, spare) | [`v0.4/generated/parts.md`](v0.4/generated/parts.md) | `scripts/hw/gen_hardware.py` |
| Connection list | [`v0.4/generated/connections.md`](v0.4/generated/connections.md) | `scripts/hw/gen_hardware.py` |
| Checks on the real parts | [`v0.4/generated/arrival-checks.md`](v0.4/generated/arrival-checks.md) | `scripts/hw/gen_hardware.py` |
| Pins and addresses for firmware | [`v0.4/generated/hw_pins.h`](v0.4/generated/hw_pins.h) | `scripts/hw/gen_hardware.py` |

## The checks

```bash
scripts/dev.sh hw      # all of the below in the dev container (schemdraw, ngspice, rsvg-convert)
```

1. **Rules** (`scripts/hw/check_hardware.py`): no part used beyond what was ordered; no reserved CYD
   pin wired (backlight, USB serial); one driver per wire; the GPS's data reaches IO35; no two I2C
   devices share an address; every module's supply voltage inside its range; currents within the
   ratings of the boost converter, CN1's 3.3 V, every plug and wire; every module grounded; every
   assumption has an arrival check. Each rule has a test that breaks the design on purpose
   (`scripts/test_hardware.py`).
2. **Schematics and lists** (`scripts/hw/gen_hardware.py`): regenerated from the YAML; the drawing
   must contain exactly the YAML's wires; CI fails when a generated file is stale (`--check`).
3. **Simulations** (`scripts/hw/sim_hardware.py`, ngspice, netlists in `v0.4/sim/`): voltage at the
   CYD after the switch, diode and wires (full and light load); current back into the boost with USB
   plugged in; current into the RTC's coin cell; the INA219's shunt in the battery's + lead (range, heat, the charge it
   leaves in the cell at cut-off, the end of charge); runtime.
4. **Bring-up firmware** (`tools/hw_bringup`, env `hwtest`): checks each module on the real board
   and prints `HWTEST <name> PASS|FAIL|SKIP`; a module not fitted yet is SKIP. It uses QRPickle's
   partition table, so settings survive; flash the `cyd` build again afterwards.

```bash
pio run -e hwtest -t upload && pio device monitor   # then: pio run -e cyd -t upload
```

## Building it: the bring-up guide

[`v0.4/bringup/`](v0.4/bringup/README.md) adds the modules to the CYD one at a time on a breadboard,
with multimeter checks before power and a `hwtest` result after each step. Its pictures and wiring
tables are drawn from [`v0.4/bringup.yaml`](v0.4/bringup.yaml) by `scripts/hw/draw_bringup.py`,
which fails when a bench wire disagrees with `station.yaml` (in `scripts/dev.sh hw` and CI).

## Simulation in Wokwi (VS Code)

`hardware/v0.4/wokwi/`: Wokwi's CYD part (`board-esp32-2432s028r`, with the display and touch) plus
our models of the NEO-M8N, DS3231, AT24C32, BME280 and INA219 (`chips/*.chip.c`), wired as
`station.yaml` says (`diagram.json` is generated). It runs the same `hwtest` firmware as the real board.

```bash
scripts/dev.sh wokwi-build   # chips (clang, WebAssembly) + the merged hwtest image
```

Then in VS Code: F1 → "Wokwi: Select Config File" → `hardware/v0.4/wokwi/wokwi.toml`, F1 → "Wokwi:
Start Simulator". Keep the tab visible (it pauses when hidden). Expected: 5 PASS, `sd` SKIP (no SD slot
on Wokwi's CYD). The INA219 has a battery-voltage slider; the GPS a fix switch. The serial port is also
on `rfc2217://localhost:4000` while it runs.

## Changing the design

Edit `v0.4/station.yaml`, run `scripts/dev.sh hw`, fix what fails, commit the YAML together with the
regenerated files. Never edit files in `generated/` by hand.
