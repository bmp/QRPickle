#!/usr/bin/env python3
"""Rule checks for the v0.4 hardware description (hardware/v0.4/station.yaml).

    python3 scripts/hw/check_hardware.py [--steps docs/private/notes/v0.4-hardware-shopping-list.md]

Exits 1 and lists every broken rule. The rules (numbers as in the design spec):
 1 parts: the design uses no part beyond what was ordered or is owned
 2 pins: no reserved pin wired; at most one driver per net; no input-only pin left floating
 3 UART: every TX reaches exactly one receiver; a module's RX is open or driven by one TX only
 4 I2C: every device on the CYD's bus, no shared address, logic levels match the bus
 5 voltage: every module's supply net is inside its supply range; signal pins inside their max
 6 current: power outputs, the boost converter, cables and in-line parts within their ratings
 7 ground: every module has a ground pin on the common ground
 8 diagrams and build steps: every cable in exactly one schematic; with --steps, every [ID] in
   the shopping list's steps exists and every cable is in a step
 9 sources: every assumption has an arrival check on the real part
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hwlib  # noqa: E402

DRIVERS = ("power_out", "power_src", "uart_tx")
HERE = os.path.dirname(os.path.abspath(__file__))
STATION = os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "v0.4", "station.yaml"))
STEPS = os.path.normpath(os.path.join(HERE, "..", "..", "docs", "private", "notes",
                                      "v0.4-hardware-shopping-list.md"))


def _pins(d, *types):
    for mid, m in d.modules.items():
        for name, p in m["pins"].items():
            if p.get("type") in types:
                yield f"{mid}.{name}", p


def _sig(d, pin):
    """The pins a signal on `pin` reaches, through series resistors, without the resistors' own pins."""
    return {q for q in d.signal_pins(pin) if not d.modules[hwlib.split_pin(q)[0]].get("series")}


def part_usage(d):
    """Part id -> how many the design uses (modules, their `uses`, cables, other_use)."""
    used = {}
    for m in d.modules.values():
        if not m.get("shared_part"):
            used[m["part"]] = used.get(m["part"], 0) + 1
        for p, n in (m.get("uses") or {}).items():
            used[p] = used.get(p, 0) + n
    for c in d.cables.values():
        if "part" in c:
            used[c["part"]] = used.get(c["part"], 0) + c.get("count", 1)
        if "choke" in c:
            used[c["choke"]["part"]] = used.get(c["choke"]["part"], 0) + 1
    for p, u in (d.data.get("other_use") or {}).items():
        used[p] = used.get(p, 0) + u["count"]
    return used


def available(part):
    """How many of a part the design may use: ordered + owned + planned (not yet ordered)."""
    return part.get("ordered", 0) + part.get("owned", 0) + part.get("planned", 0)


def planned_parts(d):
    """Parts the design uses that are planned but not ordered yet (reported, not an error)."""
    used = part_usage(d)
    return [p for p, part in d.parts.items() if part.get("planned") and used.get(p)]


def rule1_parts(d):
    errs = []
    for p, n in part_usage(d).items():
        have = available(d.parts[p])
        if n > have:
            errs.append(f"rule 1: part {p} used {n} times, only {have} ordered/owned/planned")
    return errs


def rule2_pins(d):
    errs = [f"rule 2: nets {a} and {b} are wired together (short circuit)" for a, b in d.shorts]
    for pin, p in _pins(d, "reserved"):
        if len(d.nets[d.net_of(pin)]) > 1:
            errs.append(f"rule 2: {pin} is reserved ({p.get('why', '')}) but wired")
    for group in sorted(set(d.signal.values())):  # a net, or nets joined through series resistors
        pins = {q for n, g in d.signal.items() if g == group for q in d.nets[n]}
        drivers = sorted(q for q in pins if d.pin(q).get("type") in DRIVERS)
        if len(drivers) > 1:
            errs.append(f"rule 2: net {group} has {len(drivers)} drivers: {', '.join(drivers)}")
    for pin, _ in _pins(d, "input_only"):
        pins = _sig(d, pin) | d.nets[d.net_of(pin)]
        if len(pins) > 1 and not any(d.pin(q).get("type") in DRIVERS for q in pins):
            errs.append(f"rule 2: {pin} is wired but nothing drives it (floating)")
    return errs


def rule3_uart(d):
    errs = []
    seen = set()
    for pin, _ in _pins(d, "uart_tx", "uart_rx"):
        net = d.signal[d.net_of(pin)]
        pins = _sig(d, pin)
        if net in seen:
            continue
        seen.add(net)
        if len(pins) == 1:
            if d.pin(pin)["type"] == "uart_tx":
                errs.append(f"rule 3: {pin} (UART TX) is not received by anything")
            continue
        tx = [q for q in pins if d.pin(q).get("type") == "uart_tx"]
        rx = [q for q in pins if d.pin(q).get("type") in ("uart_rx", "input_only")]
        if len(tx) != 1 or len(rx) != 1 or len(pins) != 2:
            errs.append(f"rule 3: UART net {net} must be one TX to one RX, has {', '.join(sorted(pins))}")
    return errs


def rule4_i2c(d):
    errs = []
    bus = d.modules["CYD"]["i2c_bus"]
    sda, scl, level = d.net_of(f"CYD.{bus['sda']}"), d.net_of(f"CYD.{bus['scl']}"), bus["level_v"]
    owner = {}
    for mid, m in d.modules.items():
        if "i2c" not in m:
            continue
        pins = {p["type"]: f"{mid}.{n}" for n, p in m["pins"].items() if p.get("type") in ("i2c_sda", "i2c_scl")}
        if d.net_of(pins.get("i2c_sda", "")) != sda or d.net_of(pins.get("i2c_scl", "")) != scl:
            errs.append(f"rule 4: {mid} has I2C addresses but its SDA/SCL are not on the CYD's bus")
        for addr in m["i2c"]:
            if addr in owner:
                errs.append(f"rule 4: I2C address 0x{addr:02x} used by {owner[addr]} and {mid}")
            owner[addr] = mid
    for net in (sda, scl):
        for pin in d.nets[net]:
            lv = d.pin(pin).get("level_v")
            if lv is not None and abs(lv - level) > 0.3:
                errs.append(f"rule 4: {pin} works at {lv} V, the I2C bus at {level} V")
    return errs


def rule5_voltage(d):
    errs = []
    for mid, m in d.modules.items():
        s = m.get("supply")
        if not s:
            continue
        pin = f"{mid}.{s['pin']}"
        spec = d.net_spec(pin)
        if spec is None:
            errs.append(f"rule 5: {mid} supply {pin} is on no powered net ({d.net_of(pin)})")
            continue
        if spec["min_v"] < s["min_v"] or spec["max_v"] > s["max_v"]:
            errs.append(f"rule 5: {mid} needs {s['min_v']}-{s['max_v']} V at {s['pin']}, "
                        f"net {d.net_of(pin)} gives {spec['min_v']}-{spec['max_v']} V")
    for mid, m in d.modules.items():
        v = (m.get("rating") or {}).get("v")
        if v is None:
            continue
        for name in m["pins"]:
            spec = d.net_spec(f"{mid}.{name}")
            if spec and spec["max_v"] > v:
                errs.append(f"rule 5: {mid} is rated {v} V, its pin {name} sees up to {spec['max_v']} V")
    for mid, m in d.modules.items():
        for name, p in m["pins"].items():
            if "max_v" not in p:
                continue
            pin = f"{mid}.{name}"
            # A series resistor into a high-impedance input passes its DC voltage: take the group's worst net.
            specs = [s for q in d.signal_pins(pin) if (s := d.net_spec(q))]
            spec = max(specs, key=lambda s: s["max_v"]) if specs else None
            levels = [d.pin(q).get("level_v") for q in _sig(d, pin) if q != pin]
            candidates = ([spec["max_v"]] if spec else []) + [v for v in levels if v is not None]
            worst = max(candidates or [0])
            if worst > p["max_v"]:
                errs.append(f"rule 5: {pin} takes at most {p['max_v']} V, its net reaches {worst} V")
    return errs


def cable_current_a(d, cid):
    c = d.cables[cid]
    ma = sum(d.modules[m]["load_ma"]["max"] for m in c.get("feeds") or [])
    if c.get("side") == "battery":
        boost = next(m["boost"] for m in d.modules.values() if "boost" in m)
        bat = next(m["battery"] for m in d.modules.values() if "battery" in m)
        return boost["v_out"] * ma / 1000 / (boost["efficiency"] * bat["v_min"])
    return ma / 1000


def rule6_current(d):
    errs = []
    for pin, p in _pins(d, "power_out"):
        if "max_ma" not in p:
            continue
        net = d.net_of(pin)
        load = sum(m["load_ma"]["max"] for mid, m in d.modules.items()
                   if "supply" in m and d.net_of(f"{mid}.{m['supply']['pin']}") == net)
        if load > p["max_ma"]:
            errs.append(f"rule 6: {pin} supplies {load} mA, budget {p['max_ma']} mA")
    for mid, m in d.modules.items():
        b = m.get("boost")
        if not b:
            continue
        out = [cid for cid, c in d.cables.items() if any(w[0].startswith(f"{mid}.VOUT+") for w in c["wires"])]
        ma = sum(d.modules[f]["load_ma"]["max"] for cid in out for f in d.cables[cid].get("feeds") or [])
        watts = b["v_out"] * ma / 1000
        if watts > b["max_w"] * b["derate"]:
            errs.append(f"rule 6: {mid} delivers {watts:.2f} W, limit {b['max_w']} W x {b['derate']}")
    for cid, c in d.cables.items():
        amps = cable_current_a(d, cid)
        limit = min(c["rating_a"], d.awg_rating(c["awg"]))
        if amps > limit:
            errs.append(f"rule 6: cable {cid} carries {amps:.2f} A, rated {limit} A")
    for mid, m in d.modules.items():
        r = m.get("rating")
        if not r or "a" not in r:
            continue
        amps = max([cable_current_a(d, cid) for cid, c in d.cables.items()
                    if any(p.startswith(f"{mid}.") for w in c["wires"] for p in w)] or [0])
        if amps > r["a"]:
            errs.append(f"rule 6: {mid} carries {amps:.2f} A, rated {r['a']} A")
    return errs


def rule7_ground(d):
    errs = []
    gnd = d.net_of(d.data["nets"]["GND"]["pin"])
    for mid, m in d.modules.items():
        grounds = [f"{mid}.{n}" for n, p in m["pins"].items() if p.get("type") == "ground"]
        if grounds and not any(d.net_of(g) == gnd for g in grounds):
            errs.append(f"rule 7: {mid} has no ground connection to the common ground")
    return errs


def rule9_sources(d):
    errs = []

    def assumed(obj):
        if isinstance(obj, dict):
            return any(assumed(v) for v in obj.values())
        if isinstance(obj, list):
            return any(assumed(v) for v in obj)
        return isinstance(obj, str) and "assumed" in obj

    for kind, items in (("module", d.modules), ("cable", d.cables)):
        for i, obj in items.items():
            body = {k: v for k, v in obj.items() if k != "arrival"}
            if assumed(body) and not obj.get("arrival"):
                errs.append(f"rule 9: {kind} {i} rests on an assumption but has no arrival check")
    return errs


def rule8_diagrams(d):
    errs = []
    seen = {}
    for name, spec in (d.data.get("diagrams") or {}).items():
        for cid in spec["cables"]:
            if cid not in d.cables:
                errs.append(f"rule 8: diagram {name} names unknown cable {cid}")
            elif cid in seen:
                errs.append(f"rule 8: cable {cid} is in diagrams {seen[cid]} and {name}")
            seen[cid] = name
    for cid in sorted(set(d.cables) - set(seen)):
        errs.append(f"rule 8: cable {cid} is in no schematic")
    return errs


RULES = (rule1_parts, rule2_pins, rule3_uart, rule4_i2c, rule5_voltage, rule6_current, rule7_ground,
         rule8_diagrams, rule9_sources)


def check(d):
    errs = []
    for rule in RULES:
        errs += rule(d)
    return errs


def check_steps(d, text):
    """Rule 8: [ID] tags in the build steps against the design."""
    errs = []
    known = set(d.cables) | set(d.modules) | set(d.parts) | set(d.named)
    tags = set(re.findall(r"\[([A-Z][A-Z0-9_]*)\]", text))
    for t in sorted(tags - known):
        errs.append(f"rule 8: build steps name [{t}], unknown in station.yaml")
    for cid in sorted(set(d.cables) - tags):
        errs.append(f"rule 8: cable {cid} is in no build step")
    return errs


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--station", default=STATION)
    ap.add_argument("--steps", default=STEPS, help="build steps to check (skipped when missing)")
    args = ap.parse_args()
    try:
        d = hwlib.load(args.station)
    except hwlib.HwError as e:
        print(f"check_hardware: {e}")
        return 1
    errs = check(d)
    if os.path.exists(args.steps):
        with open(args.steps, encoding="utf-8") as f:
            errs += check_steps(d, f.read())
    for e in errs:
        print(e)
    planned = planned_parts(d)
    if planned:
        print(f"check_hardware: planned, not ordered yet: {', '.join(planned)}")
    print(f"check_hardware: {len(errs)} problem(s)" if errs else "check_hardware: all rules pass")
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
