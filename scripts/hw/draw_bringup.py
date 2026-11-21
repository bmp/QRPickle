#!/usr/bin/env python3
"""Check and draw the v0.4 bring-up steps on the owner's breadboard (hardware/v0.4/bringup.yaml).

    python3 scripts/hw/draw_bringup.py            write hardware/v0.4/generated/bringup/<step>.svg and .md
    python3 scripts/hw/draw_bringup.py --check    exit 1 if a step breaks a rule or a file is stale (CI)
    python3 scripts/hw/draw_bringup.py --render   also PNG previews (rsvg-convert, local only)

Every wire is checked against station.yaml before anything is drawn: the pins and holes it joins,
through the breadboard's strips and rails, must all be on one station.yaml net (bench variants
may merge two nets), and pins that station.yaml puts on one net must be joined on the board.
"""
import argparse
import os
import re
import subprocess
import sys
from html import escape

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hwlib  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
HW = os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "v0.4"))
OUT = os.path.join(HW, "generated", "bringup")
HEADER = "Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit."

COLUMNS = 60
SPLIT = 30          # rails: columns 1-30 and 31-60 are separate
RAILS = ("TP", "TN", "BP", "BN")
_HOLE = re.compile(r"^(?:(TP|TN|BP|BN)|([A-J]))(\d+)$")


class BringupError(Exception):
    pass


def parse_hole(hole):
    m = _HOLE.match(str(hole))
    if not m or not 1 <= int(m.group(3)) <= COLUMNS:
        raise BringupError(f"{hole!r} is not a hole on the board")
    return m.group(1) or m.group(2), int(m.group(3))


def hole_group(hole):
    """The set of holes a hole is joined to: a 5-hole strip (S<col>L for A-E, S<col>U for F-J) or a rail half."""
    row, col = parse_hole(hole)
    if row in RAILS:
        return f"{row}-{'L' if col <= SPLIT else 'R'}"
    return f"S{col}{'L' if row <= 'E' else 'U'}"


def is_hole(x):
    try:
        parse_hole(x)
        return True
    except BringupError:
        return False


def _aliases(step, design, variants):
    alias = {}
    for v in step.get("variants") or []:
        pins = variants[v]["same_net"]
        target = design.net_of(pins[0])
        for p in pins[1:]:
            alias[design.net_of(p)] = target
    return alias


def net(pin, design, alias):
    n = design.net_of(pin)
    return alias.get(n, n)


def check(step, design, variants):
    """Rule violations in one step (empty list: OK)."""
    errs = []
    for v in step.get("variants") or []:
        if v not in variants:
            errs.append(f"unknown variant {v}")
    if errs:
        return errs
    alias = _aliases(step, design, variants)
    placed = step.get("modules") or {}
    for mid, m in placed.items():
        if mid not in design.modules:
            errs.append(f"module {mid} is not in station.yaml")
            continue
        for p in m["pins"]:
            if p not in design.modules[mid]["pins"]:
                errs.append(f"module {mid} has no pin {p} in station.yaml")
    parent = {}

    def find(x):
        parent.setdefault(x, x)
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    def union(a, b):
        parent[find(a)] = find(b)

    wired = set()
    for w in step.get("wires") or []:
        ends = []
        for end in (w["from"], w["to"]):
            if is_hole(end):
                ends.append("G:" + hole_group(end))
                continue
            try:
                mid, name = hwlib.split_pin(end)
            except hwlib.HwError as e:
                errs.append(str(e))
                continue
            if mid not in placed or name not in placed[mid]["pins"]:
                errs.append(f"wire end {end}: pin not drawn in this step (or not in station.yaml)")
                continue
            if end not in design.pin_net:
                errs.append(f"wire end {end}: unknown pin")
                continue
            ends.append("P:" + end)
            wired.add(end)
        if "cable" in w:
            if w["cable"] not in design.cables:
                errs.append(f"wire {w['from']} -> {w['to']}: unknown cable {w['cable']}")
        elif not w.get("bench"):
            errs.append(f"wire {w['from']} -> {w['to']}: needs a cable or a bench reason")
        if len(ends) == 2:
            union(*ends)
    for mid in placed:
        for group in (design.modules.get(mid) or {}).get("joined") or []:
            for name in group[1:]:
                union(f"P:{mid}.{group[0]}", f"P:{mid}.{name}")
    if errs:
        return errs
    clusters = {}
    for node in list(parent):
        clusters.setdefault(find(node), set()).add(node)
    for nodes in clusters.values():
        nets = sorted({net(n[2:], design, alias) for n in nodes if n.startswith("P:")})
        if len(nets) > 1:
            where = ", ".join(sorted(n[2:] for n in nodes))
            errs.append(f"different nets joined ({' + '.join(nets)}): {where}")
    by_net = {}
    for pin in sorted(wired):
        by_net.setdefault(net(pin, design, alias), []).append(pin)
    for n, pins in by_net.items():
        roots = {find("P:" + p) for p in pins}
        if len(roots) > 1:
            errs.append(f"{', '.join(pins)} are on {n} but not connected on the board")
    return errs


# ------------------------------------------------------------------------------------------------
# Drawing

PITCH = 12
BX, BY = 60, 190            # board's top-left
W, H = 1120, 640
ROW_Y = {"TP": 0, "TN": 12, "J": 36, "I": 48, "H": 60, "G": 72, "F": 84,
         "E": 120, "D": 132, "C": 144, "B": 156, "A": 168, "BP": 192, "BN": 204}
NET_STYLE = {   # net -> (colour, label)
    "GND": ("#222222", "GND"),
    "BUS5V": ("#d62728", "5 V bus"),
    "VBOOST": ("#ff7f0e", "charger output 5.4 V"),
    "VFILT": ("#ff7f0e", "charger output 5.4 V"),
    "V3V3": ("#e6a800", "3.3 V"),
    "BME.SDA": ("#1f77b4", "SDA"),
    "BME.SCL": ("#17becf", "SCL"),
    "VBAT": ("#9467bd", "battery +"),
    "TAP": ("#e377c2", "battery tap"),
    "CYD.P3.IO35": ("#2ca02c", "GPS data (GPS TX to IO35)"),
}
RAIL_COLOUR = {"TP": "#d62728", "TN": "#1f77b4", "BP": "#d62728", "BN": "#1f77b4"}


def hole_xy(hole):
    row, col = parse_hole(hole)
    return BX + 20 + (col - 1) * PITCH, BY + ROW_Y[row]


def _spacing(m):
    return max(40, 7 * max(len(p) for p in m["pins"]))


def _box(m):
    n = len(m["pins"])
    return max(120, 30 + _spacing(m) * (n - 1) + 30), 46


def pin_xy(mid, name, placed):
    m = placed[mid]
    i = m["pins"].index(name)
    return m["x"] + 30 + _spacing(m) * i, m["y"] + (0 if m.get("top") else _box(m)[1])


def _style(n):
    return NET_STYLE.get(n, ("#7f7f7f", n))


def _point(end, placed):
    if is_hole(end):
        return hole_xy(end)
    mid, name = hwlib.split_pin(end)
    return pin_xy(mid, name, placed)


def _board(out, bring, strips):
    out.append(f'<rect x="{BX}" y="{BY - 14}" width="{40 + (COLUMNS - 1) * PITCH}" height="232" rx="6" '
               'fill="#f4f1ea" stroke="#bbb"/>')
    out.append(f'<rect x="{BX}" y="{BY + 96}" width="{40 + (COLUMNS - 1) * PITCH}" height="12" fill="#e2ddd2"/>')
    x0, x1 = BX + 14, BX + 26 + (COLUMNS - 1) * PITCH
    xs = BX + 20 + (SPLIT - 0.5) * PITCH
    for r in RAILS:
        y = BY + ROW_Y[r] + (-6 if r in ("TP", "BP") else 6) * (1 if r[0] == "T" else -1)
        out.append(f'<line x1="{x0}" y1="{y}" x2="{xs - 4}" y2="{y}" stroke="{RAIL_COLOUR[r]}" stroke-width="1.5"/>')
        out.append(f'<line x1="{xs + 4}" y1="{y}" x2="{x1}" y2="{y}" stroke="{RAIL_COLOUR[r]}" stroke-width="1.5"/>')
        label = "" if strips else " " + bring["board"]["rails"][r]
        sign = "+" if r[1] == "P" else "−"
        out.append(f'<text x="{BX - 4}" y="{BY + ROW_Y[r] + 4}" text-anchor="end" font-size="10" '
                   f'fill="{RAIL_COLOUR[r]}">{sign}{escape(label)}</text>')
    out.append(f'<text x="{xs}" y="{BY + 228}" text-anchor="middle" font-size="9" fill="#a00">rails split here</text>')
    for row, dy in ROW_Y.items():
        for c in range(1, COLUMNS + 1):
            x, y = BX + 20 + (c - 1) * PITCH, BY + dy
            out.append(f'<rect x="{x - 2}" y="{y - 2}" width="4" height="4" fill="#555"/>')
        if row not in RAILS:
            out.append(f'<text x="{BX + 8}" y="{BY + dy + 3}" font-size="8" text-anchor="middle">{row}</text>')
            out.append(f'<text x="{x1 + 6}" y="{BY + dy + 3}" font-size="8" text-anchor="middle">{row}</text>')
    for c in [1] + list(range(5, COLUMNS + 1, 5)):
        x = BX + 20 + (c - 1) * PITCH
        out.append(f'<text x="{x}" y="{BY + 28}" font-size="8" text-anchor="middle">{c}</text>')
        out.append(f'<text x="{x}" y="{BY + 184}" font-size="8" text-anchor="middle">{c}</text>')
    if strips:
        for c in range(1, COLUMNS + 1):
            x = BX + 20 + (c - 1) * PITCH
            for top, bot in (("J", "F"), ("E", "A")):
                out.append(f'<line x1="{x}" y1="{BY + ROW_Y[top]}" x2="{x}" y2="{BY + ROW_Y[bot]}" '
                           'stroke="#2ca02c" stroke-width="2.5" opacity="0.45"/>')
        for r in RAILS:
            y = BY + ROW_Y[r]
            for a, b in ((1, SPLIT), (SPLIT + 1, COLUMNS)):
                xa, xb = BX + 20 + (a - 1) * PITCH, BX + 20 + (b - 1) * PITCH
                out.append(f'<line x1="{xa}" y1="{y}" x2="{xb}" y2="{y}" stroke="#2ca02c" '
                           'stroke-width="2.5" opacity="0.45"/>')


def render_svg(name, step, design, bring):
    alias = _aliases(step, design, bring["variants"])
    placed = step.get("modules") or {}
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
           'font-family="sans-serif">', f"<!-- {HEADER} -->",
           f'<rect width="{W}" height="{H}" fill="white"/>',
           f'<text x="20" y="22" font-size="15" font-weight="bold">{escape(name)}: {escape(step["title"])}</text>']
    if step.get("board", True):
        _board(out, bring, step.get("show_strips"))
    if step.get("show_strips"):
        out.append(f'<text x="20" y="{H - 30}" font-size="12">Green: holes joined inside the board. Each column\'s '
                   'A-E is one strip, F-J another; each rail is joined along its half only.</text>')
    used = set()
    for w in step.get("wires") or []:
        a, b = _point(w["from"], placed), _point(w["to"], placed)
        pin = next((e for e in (w["from"], w["to"]) if not is_hole(e)), None)
        n = net(pin, design, alias) if pin else "GND"
        colour, _ = _style(n)
        used.add(n)
        mid = (a[1] + b[1]) / 2
        if not is_hole(w["from"]) and not is_hole(w["to"]) and abs(a[1] - b[1]) < 5:
            # two modules side by side: loop away from them, deeper for longer wires, so nested pairs don't cross
            up = placed[hwlib.split_pin(w["from"])[0]].get("top")
            mid = a[1] + (-1 if up else 1) * (24 + 0.35 * abs(a[0] - b[0]))
        dash = ' stroke-dasharray="5 3"' if w.get("bench") else ""
        out.append(f'<path d="M{a[0]},{a[1]} C{a[0]},{mid} {b[0]},{mid} {b[0]},{b[1]}" fill="none" '
                   f'stroke="{colour}" stroke-width="2.5"{dash}/>')
        for end, (x, y) in ((w["from"], a), (w["to"], b)):
            if is_hole(end):
                out.append(f'<circle cx="{x}" cy="{y}" r="4.5" fill="none" stroke="{colour}" stroke-width="2"/>')
                ty = y + 15 if parse_hole(end)[0] in ("TN", "BN") else y - 6
                out.append(f'<text x="{x + 6}" y="{ty}" font-size="9" font-weight="bold" '
                           f'fill="{colour}">{end}</text>')
    for mid_, m in placed.items():
        w_, h_ = _box(m)
        out.append(f'<rect x="{m["x"]}" y="{m["y"]}" width="{w_}" height="{h_}" rx="5" fill="#fffbe6" '
                   'stroke="#333" stroke-width="1.2"/>')
        out.append(f'<text x="{m["x"] + w_ / 2}" y="{m["y"] + h_ / 2 + 4}" text-anchor="middle" '
                   f'font-size="12" font-weight="bold">{escape(mid_)}</text>')
        for p in m["pins"]:
            x, y = pin_xy(mid_, p, placed)
            out.append(f'<circle cx="{x}" cy="{y}" r="3.5" fill="#333"/>')
            ty = y - 7 if m.get("top") else y + 13
            out.append(f'<text x="{x}" y="{ty}" text-anchor="middle" font-size="9">{escape(p)}</text>')
    ly = H - 14
    lx = 20
    for n in sorted(used, key=lambda n: _style(n)[1]):
        colour, label = _style(n)
        out.append(f'<line x1="{lx}" y1="{ly - 4}" x2="{lx + 18}" y2="{ly - 4}" stroke="{colour}" stroke-width="3"/>')
        out.append(f'<text x="{lx + 22}" y="{ly}" font-size="10">{escape(label)}</text>')
        lx += 34 + 7 * len(label)
    if any(w.get("bench") for w in step.get("wires") or []):
        out.append(f'<text x="{W - 20}" y="{ly}" font-size="10" text-anchor="end">dashed: bench only</text>')
    out.append("</svg>")
    return "\n".join(out) + "\n"


def _where(end, bring):
    if not is_hole(end):
        return f"`{end}`"
    row, col = parse_hole(end)
    if row in RAILS:
        half = "left" if col <= SPLIT else "right"
        return f"hole **{end}** ({bring['board']['rails'][row]} rail, {half} half)"
    return f"hole **{end}** (column {col}, row {row})"


def wiring_md(name, step, design, bring):
    alias = _aliases(step, design, bring["variants"])
    placed = step.get("modules") or {}
    rows = [f"<!-- {HEADER} -->", f"# {name}: {step['title']}", "", f"![{step['title']}]({name}.svg)", ""]
    wires = step.get("wires") or []
    if wires:
        rows += ["| # | From | To | Stands for | Net |", "|---|---|---|---|---|"]
        wired = set()
        for i, w in enumerate(wires, 1):
            pin = next((e for e in (w["from"], w["to"]) if not is_hole(e)), None)
            n = _style(net(pin, design, alias))[1] if pin else "GND"
            what = (f"{w['cable']}: {design.cables[w['cable']]['kind']}" if "cable" in w
                    else f"bench only: {w['bench']}")
            rows.append(f"| {i} | {_where(w['from'], bring)} | {_where(w['to'], bring)} | {what} | {n} |")
            wired.update(e for e in (w["from"], w["to"]) if not is_hole(e))
        loose = [f"{m}.{p}" for m, mm in placed.items() for p in mm["pins"] if f"{m}.{p}" not in wired]
        if loose:
            rows += ["", "Not connected in this step (cover bare ends, don't cut them): "
                     + ", ".join(f"`{p}`" for p in loose)]
    for v in step.get("variants") or []:
        rows += ["", f"Bench variant `{v}`: {bring['variants'][v]['why']}."]
    return "\n".join(rows) + "\n"


def outputs(design, bring):
    files = {}
    for name, step in bring["steps"].items():
        files[f"{name}.svg"] = render_svg(name, step, design, bring)
        files[f"{name}.md"] = wiring_md(name, step, design, bring)
    return files


def _read(path):
    if not os.path.exists(path):
        return None
    with open(path, encoding="utf-8") as f:
        return f.read()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--render", action="store_true")
    args = ap.parse_args(argv)
    design = hwlib.load(os.path.join(HW, "station.yaml"))
    bring = hwlib.read_yaml(os.path.join(HW, "bringup.yaml"))
    b = bring["board"]
    if b["columns"] != COLUMNS or b["split_after"] != SPLIT:
        print("draw_bringup: board in bringup.yaml doesn't match the drawing (columns/split)")
        return 1
    bad = 0
    for name, step in bring["steps"].items():
        for e in check(step, design, bring["variants"]):
            print(f"draw_bringup: {name}: {e}")
            bad += 1
    if bad:
        return 1
    files = outputs(design, bring)
    if args.check:
        stale = [f for f, text in files.items() if _read(os.path.join(OUT, f)) != text]
        extra = sorted(set(os.listdir(OUT)) - set(files) - {".gitignore"} - {f[:-4] + ".png" for f in files}) \
            if os.path.isdir(OUT) else []
        for f in stale + extra:
            print(f"draw_bringup: stale or extra: {f} (run scripts/hw/draw_bringup.py)")
        return 1 if stale or extra else 0
    os.makedirs(OUT, exist_ok=True)
    for f, text in files.items():
        with open(os.path.join(OUT, f), "w", encoding="utf-8") as fh:
            fh.write(text)
        if args.render and f.endswith(".svg"):
            subprocess.run(["rsvg-convert", "-o", os.path.join(OUT, f[:-4] + ".png"), os.path.join(OUT, f)], check=True)
    print(f"draw_bringup: wrote {len(files)} files to {os.path.relpath(OUT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
