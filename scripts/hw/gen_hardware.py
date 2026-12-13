#!/usr/bin/env python3
"""Generate the v0.4 hardware documents from hardware/v0.4/station.yaml.

    python3 scripts/hw/gen_hardware.py            write hardware/v0.4/generated/*
    python3 scripts/hw/gen_hardware.py --check    exit 1 if a generated text file is stale (CI)
    python3 scripts/hw/gen_hardware.py --render   also PNG previews of the schematics (dev container)

Outputs (all checked in CI): schematic-<diagram>.svg (schemdraw, one per `diagrams` entry; every
wire drawn from the YAML), blocks.svg (block diagram, one line per cable),
parts.md, connections.md, arrival-checks.md, hw_pins.h. --render also
writes schematic-<diagram>.png previews with rsvg-convert (local only).
"""
import argparse
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import draw_blocks  # noqa: E402
import draw_schematic  # noqa: E402
import gen_wokwi  # noqa: E402
import hwlib  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
HW = os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "v0.4"))
OUT = os.path.join(HW, "generated")
HEADER = "Generated from hardware/v0.4/station.yaml by scripts/hw/gen_hardware.py: do not edit."

def _have(part):
    return part.get("ordered", 0) + part.get("owned", 0)


def parts_md(d):
    from check_hardware import part_usage  # noqa: E402 (sibling module)
    used = part_usage(d)
    rows = [f"<!-- {HEADER} -->", "# v0.4 parts", "",
            "Planned: designed in and simulated, not ordered yet.", "",
            "| ID | Part | Store | Price (INR) | Ordered | Planned | Used | Spare |",
            "|---|---|---|---|---|---|---|---|"]
    for pid, p in d.parts.items():
        name = f"[{p['name']}]({p['url']})" if p.get("url") else p["name"]
        store = p.get("store", "owned") + (f" (SKU {p['sku']})" if p.get("sku") else "")
        price = p.get("price_inr", "-")
        have, planned, n = _have(p), p.get("planned", 0), used.get(pid, 0)
        spare = "-" if p.get("consumable") else have + planned - n
        rows.append(f"| {pid} | {name} | {store} | {price} | {have} | {planned or '-'} | {n} | {spare} |")
    return "\n".join(rows) + "\n"


def connections_md(d):
    rows = [f"<!-- {HEADER} -->", "# v0.4 connections", "",
            "| Cable | What | From | To | Net |", "|---|---|---|---|---|"]
    for cid, c in d.cables.items():
        for a, b in c["wires"]:
            rows.append(f"| {cid} | {c['kind']} | {a} | {b} | {d.net_of(a)} |")
    rows += ["", "Not connected (ends covered, not cut):", ""]
    for _net, pins in sorted(d.nets.items()):
        if len(pins) == 1:
            pin = next(iter(pins))
            if hwlib.split_pin(pin)[0] in ("CYD", "GPS", "RTC"):
                rows.append(f"- {pin}")
    return "\n".join(rows) + "\n"


def arrival_md(d):
    rows = [f"<!-- {HEADER} -->", "# v0.4 arrival checks", "",
            "Checks on the real parts that no simulation can make. Do them in build order.", ""]
    for kind, items in (("Module", d.modules), ("Cable", d.cables)):
        for i, obj in items.items():
            for a in obj.get("arrival") or []:
                rows.append(f"- [ ] **{kind} {i}:** {a}")
    return "\n".join(rows) + "\n"


def pins_h(d):
    cyd = d.modules["CYD"]
    gps_rx = d.pin(next(p for p in d.signal_pins("GPS.TX") if p.startswith("CYD.")))  # through R3
    bus, sd = cyd["i2c_bus"], cyd["sd_slot"]
    sda, scl = cyd["pins"][bus["sda"]]["gpio"], cyd["pins"][bus["scl"]]["gpio"]
    rtc, bme = d.modules["RTC"]["i2c"], d.modules["BME"]["i2c"]
    lines = [f"// {HEADER}", "#pragma once", "",
             f"#define HW_GPS_RX_PIN {gps_rx['gpio']}",
             f"#define HW_GPS_BAUD {d.pin('GPS.TX')['baud']}",
             f"#define HW_I2C_SDA {sda}",
             f"#define HW_I2C_SCL {scl}",
             f"#define HW_ADDR_INA219 0x{d.modules['INA']['i2c'][0]:02x}",
             f"#define HW_ADDR_DS3231 0x{rtc[0]:02x}",
             f"#define HW_ADDR_AT24C32 0x{rtc[1]:02x}",
             f"#define HW_ADDR_BME280_A 0x{bme[0]:02x}",
             f"#define HW_ADDR_BME280_B 0x{bme[1]:02x}",
             f"#define HW_SD_CS {sd['cs']}",
             f"#define HW_SD_SCK {sd['sck']}",
             f"#define HW_SD_MISO {sd['miso']}",
             f"#define HW_SD_MOSI {sd['mosi']}",
             ""]
    return "\n".join(lines)


def write_or_check(path, content, check):
    """Write `content` to `path`; with check=True only compare. Returns the stale paths."""
    old = None
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            old = f.read()
    if old == content:
        return []
    if check:
        return [path]
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(content)
    return []


def outputs(d):
    out = {}
    for name in d.data["diagrams"]:
        svg, drawn, wires = draw_schematic.draw(d, name)
        if drawn != wires:
            raise hwlib.HwError(f"schematic {name}: drawn wires differ from station.yaml: "
                                f"missing {sorted(wires - drawn)}, extra {sorted(drawn - wires)}")
        out[f"schematic-{name}.svg"] = svg
    out["blocks.svg"] = draw_blocks.draw(d)[0]
    out.update({"parts.md": parts_md(d), "connections.md": connections_md(d),
                "arrival-checks.md": arrival_md(d), "hw_pins.h": pins_h(d)})
    return out


WOKWI = os.path.join(HW, "wokwi")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--station", default=os.path.join(HW, "station.yaml"))
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--render", action="store_true")
    args = ap.parse_args()
    d = hwlib.load(args.station)
    stale = []
    for name, content in outputs(d).items():
        stale += write_or_check(os.path.join(args.out, name), content, args.check)
    stale += write_or_check(os.path.join(WOKWI, "diagram.json"), gen_wokwi.diagram_json(d), args.check)
    if stale:
        for p in stale:
            print(f"gen_hardware: {os.path.relpath(p)} is stale; run scripts/hw/gen_hardware.py")
        return 1
    if args.render:  # PNG previews (local only, gitignored)
        for name in d.data["diagrams"]:
            base = os.path.join(args.out, f"schematic-{name}")
            subprocess.run(["rsvg-convert", "-b", "white", "-z", "2", "-o", base + ".png", base + ".svg"], check=True)
        base = os.path.join(args.out, "blocks")
        subprocess.run(["rsvg-convert", "-b", "white", "-o", base + ".png", base + ".svg"], check=True)
    print("gen_hardware: up to date" if args.check else f"gen_hardware: wrote {os.path.relpath(args.out)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
