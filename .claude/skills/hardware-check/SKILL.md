---
name: hardware-check
description: Use when changing QRPickle's add-on hardware (battery, GPS, RTC, INA219, SD, cables, parts lists, wiring docs, hardware/ folder, docs/private/notes/v0.4-hardware-*), when recommending or replacing a part, or when asked whether a wiring or power design will work.
---

# Hardware check

The design lives in `hardware/v0.4/station.yaml`. Schematics (`scripts/hw/draw_schematic.py`: layout only, wires from the YAML), parts list, connection list, arrival
checks and `hw_pins.h` are generated from it (`hardware/README.md`).

## Every hardware change

1. **Edit `station.yaml` first.** Never edit `hardware/v0.4/generated/*` or draw ASCII wiring by hand. A new cable goes into one
   `diagrams` entry; place new parts in `draw_schematic.py` and look at the PNG preview before committing.
2. **Parts match what the owner ordered.** A change that needs a new or different part says so plainly,
   updates `parts` (store, URL, price, quantity, date) and is confirmed by the owner before buying.
3. **Every rating has a `source`:** datasheet or listing (with URL), "measured ...", or
   "assumed: ..." plus an `arrival` check that confirms it on the real part.
4. **Run `scripts/dev.sh hw`** (tests, rules, generation, simulations). Fix every failure; never
   loosen a threshold or a rating to make a check pass without a source for the new value.
5. **Build steps** in the private shopping list name cables and modules as `[ID]` tags (rule 8).
6. **Commit the YAML with the regenerated files.**

## Recommending parts

- Stores: Robu, Probots and MakerBazar for every part (MakerBazar search:
  `https://makerbazar.in/search/suggest.json?q=...&resources%5Btype%5D=product`); others only when none has it.
- Low cost, nothing unneeded (no crimp tools); plugs between modules (JST-SM, 1.25 mm PicoBlade, Dupont),
  no glue; field use: low power, nothing protruding.
- Check connector families exactly: 1.25 mm PicoBlade/MX1.25/MH1.25 fits the CYD; JST-GH (same pitch),
  JST-SH (1.0 mm), PH (2.0 mm) and XH (2.54 mm) don't.
- Say when a combination has no published project behind it; prefer proven ones.

## On the real board

- `pio run -e hwtest -t upload` (QRPickle's partition table: settings survive). Back up the flash first
  (`esptool read_flash 0 0x400000 release/backups/...`), tell the owner it reboots the CYD, and flash
  the `cyd` build again afterwards; confirm `/api/status` answers with the same settings.
- The host's PlatformIO may run on a too-new Python: build and flash in the dev container with
  `--device /dev/ttyUSB0 --group-add keep-groups --security-opt label=disable`.
