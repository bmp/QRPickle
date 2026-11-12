#!/usr/bin/env python3
"""Generate the v0.4 hardware documents from hardware/v0.4/station.yaml.

    python3 scripts/hw/gen_hardware.py            write hardware/v0.4/generated/*
    python3 scripts/hw/gen_hardware.py --check    exit 1 if a generated text file is stale (CI)
    python3 scripts/hw/gen_hardware.py --render   also draw the diagram with WireViz (dev container)

Text outputs (checked in CI): wiring-<diagram>.yml (WireViz input, one per `diagrams` entry),
parts.md, connections.md, arrival-checks.md, hw_pins.h. Rendered by WireViz (not diff-checked:
Graphviz output can vary): wiring-<diagram>.svg/.bom.tsv (committed), .png/.html (local only).
"""
import argparse
import os
import subprocess
import sys

import yaml

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hwlib  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
HW = os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "v0.4"))
OUT = os.path.join(HW, "generated")
HEADER = "Generated from hardware/v0.4/station.yaml by scripts/hw/gen_hardware.py: do not edit."

# Wire colours in the diagram by the net a wire is on (IEC 60757 codes, as WireViz uses).
NET_COLOUR = {"GND": "BK", "VBAT": "RD", "VBOOST": "RD", "BUS5V": "RD", "V3V3": "OG", "TAP": "VT"}


def _colour(d, pin):
    net = d.net_of(pin)
    if net in NET_COLOUR:
        return NET_COLOUR[net]
    types = {d.pin(p).get("type") for p in d.nets[net]}
    if "i2c_sda" in types:
        return "BU"
    if "i2c_scl" in types:
        return "YE"
    if "uart_tx" in types:
        return "GN"
    return "WH"


def _mod(pin):
    return hwlib.split_pin(pin)[0]


def _pin_no(d, pin):
    mod, name = hwlib.split_pin(pin)
    return list(d.modules[mod]["pins"]).index(name) + 1


def _short(name):
    return name.split(" (")[0]


def wireviz_data(d, diagram):
    """WireViz input for one diagram of station.yaml's `diagrams`: its cables and the modules they join."""
    spec = d.data["diagrams"][diagram]
    used = []
    for cid in spec["cables"]:
        for a, b in d.cables[cid]["wires"]:
            for pin in (a, b):
                mid = hwlib.split_pin(pin)[0]
                if mid not in used:
                    used.append(mid)
    connectors = {}
    for mid in used:
        m = d.modules[mid]
        connectors[mid] = {
            "type": _short(d.parts[m["part"]]["name"]),
            "pinlabels": list(m["pins"]),
            "hide_disconnected_pins": True,
        }
        if m.get("note"):
            connectors[mid]["notes"] = m["note"]
    cables = {}
    connections = []
    for cid in spec["cables"]:
        c = d.cables[cid]
        cables[cid] = {
            "wirecount": len(c["wires"]),
            "gauge": f"{c['awg']} AWG",
            "length": round(c["length_mm"] / 1000, 3),
            "colors": [_colour(d, a) for a, _ in c["wires"]],
            "notes": c["kind"],
        }
        for i, (a, b) in enumerate(c["wires"], start=1):
            # Pin numbers, not names: WireViz reads "VIN-" or "5V.1-..." as ranges.
            connections.append([{_mod(a): [_pin_no(d, a)]}, {cid: [i]}, {_mod(b): [_pin_no(d, b)]}])
    return {"metadata": {"title": spec["title"]}, "connectors": connectors, "cables": cables,
            "connections": connections}


def _have(part):
    return part.get("ordered", part.get("owned", 0))


def parts_md(d):
    from check_hardware import part_usage  # noqa: E402 (sibling module)
    used = part_usage(d)
    rows = [f"<!-- {HEADER} -->", "# v0.4 parts", "",
            "| ID | Part | Store | Price (INR) | Ordered | Used | Spare |", "|---|---|---|---|---|---|---|"]
    for pid, p in d.parts.items():
        name = f"[{p['name']}]({p['url']})" if p.get("url") else p["name"]
        store = p.get("store", "owned")
        price = p.get("price_inr", "-")
        have, n = _have(p), used.get(pid, 0)
        spare = "-" if p.get("consumable") else have - n
        rows.append(f"| {pid} | {name} | {store} | {price} | {have} | {n} | {spare} |")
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
    gps_rx = d.pin(next(p for p in d.nets[d.net_of("GPS.TX")] if p.startswith("CYD.")))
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
        out[f"wiring-{name}.yml"] = f"# {HEADER}\n" + yaml.safe_dump(
            wireviz_data(d, name), sort_keys=False, allow_unicode=True, width=200)
    out.update({"parts.md": parts_md(d), "connections.md": connections_md(d),
                "arrival-checks.md": arrival_md(d), "hw_pins.h": pins_h(d)})
    return out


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
    if stale:
        for p in stale:
            print(f"gen_hardware: {os.path.relpath(p)} is stale; run scripts/hw/gen_hardware.py")
        return 1
    if args.render:
        for name in d.data["diagrams"]:
            subprocess.run(["wireviz", "-f", "hpst", "-o", args.out, os.path.join(args.out, f"wiring-{name}.yml")],
                           check=True)
    print("gen_hardware: up to date" if args.check else f"gen_hardware: wrote {os.path.relpath(args.out)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
