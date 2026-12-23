#!/usr/bin/env python3
"""Check and draw the v0.4 bring-up steps on the owner's breadboard (hardware/v0.4/bringup.yaml).

    python3 scripts/hw/draw_bringup.py            write hardware/v0.4/generated/bringup/*
    python3 scripts/hw/draw_bringup.py --check    exit 1 if a step breaks a rule or a file is stale (CI)
    python3 scripts/hw/draw_bringup.py --render   also PNG previews (rsvg-convert, local only)

Steps build on each other: `state(bring, step)` is everything on the bench at that step (a step
marked `alone` is undone at its end and isn't carried into later steps). Every wire
is checked against station.yaml before anything is drawn: the pins and holes it joins, through the
breadboard's strips and rails, must all be on one station.yaml net (bench variants may merge two
nets), and pins that station.yaml puts on one net must be joined on the board.

Per step: <step>.svg (breadboard view with part drawings and a legend), <step>-power.svg and
<step>-signals.svg (schematics, parts not on the bench yet in grey), <step>.md (wiring table).
Per figure: <figure>.svg (a close-up without the board).
"""
import argparse
import os
import re
import subprocess
import sys
from html import escape

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bringup_art  # noqa: E402
import hwlib  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
HW = os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "v0.4"))
OUT = os.path.join(HW, "generated", "bringup")
HEADER = "Generated from hardware/v0.4/bringup.yaml by scripts/hw/draw_bringup.py: do not edit."

# The owner's board (photo: hardware/v0.4/bringup/photos/breadboard.jpg), named by its printed numbers:
# 63 columns printed -1 (unlabelled), 0, 1 .. 60, 61; the guide uses 1-60. Rows A-E are the half next
# to the top rails. Rail holes come in fives with a gap: none at columns 6, 12, .. 60 (and none
# before 1 or after 59). The rails are split at column 30: 1-29 and 31-59 are separate halves.
COLUMNS = 60
FIRST_HOLE, LAST_HOLE = -1, 61   # columns drawn (holes that exist), beyond the named 1-60
SPLIT = 30          # rails: no hole at 30; columns 1-29 and 31-59 are separate
RAIL_GAP = 6        # no rail hole at multiples of 6
PRINTED_60 = 59     # the board prints "60" one hole early, over column 59 (count from 55)
RAILS = ("TP", "TN", "BP", "BN")
_HOLE = re.compile(r"^(?:(TP|TN|BP|BN)|([A-J]))(\d+)$")


class BringupError(Exception):
    pass


def parse_hole(hole):
    m = _HOLE.match(str(hole))
    if not m or not 1 <= int(m.group(3)) <= COLUMNS:
        raise BringupError(f"{hole!r} is not a hole on the board")
    if m.group(1) and not rail_hole(int(m.group(3))):
        raise BringupError(f"{hole!r}: the rails have no hole at column {m.group(3)}")
    return m.group(1) or m.group(2), int(m.group(3))


def rail_hole(col):
    """True where the rails have a hole: in fives, none at multiples of 6, none past 59."""
    return 1 <= col < COLUMNS and col % RAIL_GAP != 0


def hole_group(hole):
    """The set of holes a hole is joined to: a 5-hole strip (S<col>L for A-E, S<col>U for F-J) or a rail half."""
    row, col = parse_hole(hole)
    if row in RAILS:
        return f"{row}-{'L' if col < SPLIT else 'R'}"
    return f"S{col}{'L' if row <= 'E' else 'U'}"


def is_hole(x):
    try:
        parse_hole(x)
        return True
    except BringupError:
        return False


def state(bring, name):
    """Everything on the bench at step `name`: the steps before it plus its own additions."""
    st = {"modules": {}, "wires": [], "variants": [], "new_modules": [], "new_wires": [],
          "covered": [], "probes": [], "new_probes": []}
    for sname, step in bring["steps"].items():
        adds = step.get("adds") or {}
        last = sname == name
        if step.get("alone") and not last:
            continue  # a check undone at its end: later steps don't carry it
        for r in (step.get("removes") or {}).get("wires") or []:
            kept = [w for w in st["wires"] if (w["from"], w["to"]) != (r["from"], r["to"])]
            if len(kept) == len(st["wires"]):
                raise BringupError(f"step {sname} removes wire {r['from']} -> {r['to']}, not on the bench")
            st["wires"] = kept
        for mid in adds.get("modules") or []:
            st["modules"][mid] = {"pins": list(bringup_art.art(mid).pins)}
            if last:
                st["new_modules"].append(mid)
        for w in adds.get("wires") or []:
            st["wires"].append(w)
            if last:
                st["new_wires"].append(w)
        st["covered"] += [dict(c, new=last) for c in adds.get("covered") or []]
        for h in adds.get("probes") or []:
            parse_hole(h)  # a probe pin must be a real hole
            st["probes"].append(h)
            if last:
                st["new_probes"].append(h)
        for v in step.get("variants") or []:
            if v not in st["variants"]:
                st["variants"].append(v)
        if last:
            st.update(title=step["title"], page=step.get("page"), show_strips=step.get("show_strips", False))
            return st
    raise BringupError(f"no step {name}")


def _aliases(st, design, variants):
    alias = {}
    for v in st.get("variants") or []:
        pins = variants[v]["same_net"]
        target = design.net_of(pins[0])
        for p in pins[1:]:
            alias[design.net_of(p)] = target
    return alias


def net(pin, design, alias):
    n = design.net_of(pin)
    return alias.get(n, n)


def check(st, design, variants):
    """Rule violations in one bench state (empty list: OK)."""
    errs = [f"unknown variant {v}" for v in st.get("variants") or [] if v not in variants]
    if errs:
        return errs
    alias = _aliases(st, design, variants)
    placed = st.get("modules") or {}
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
    for w in st.get("wires") or []:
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


def wire_kind(w, design):
    """What a wire physically is, in a few words."""
    if "kind" in w:
        return w["kind"]
    if "bench" in w:
        return "F-F jumper, berg pin in each hole (bench only)"
    c = design.cables[w["cable"]]
    kind, part = c.get("kind", ""), c.get("part")
    hole = is_hole(w["from"]) or is_hole(w["to"])
    if "JST-SM" in kind:
        return "JST-SM plug pair"
    if "half of a" in kind and "jumper" in kind:
        return "half a jumper, soldered on"
    if part == "PICO":
        return "1.25 mm cable, berg pin on the end" if hole else "1.25 mm cable + F-F jumper"
    if part == "CYD_CABLE":
        return "the CYD's cable, its end on a berg pin"
    if part in ("JFF", "JMF"):
        return "M-F jumper, female end on the module" if hole else "F-F jumper"
    if "soldered" in kind:
        return "soldered"
    return kind


# ------------------------------------------------------------------------------------------------
# Drawing

PITCH = 12
BX, BY = 60, 340            # board's top-left
W, H = 1560, 830
LEGEND_X = 1220
ROW_Y = {"TP": 0, "TN": 12, "A": 36, "B": 48, "C": 60, "D": 72, "E": 84,
         "F": 120, "G": 132, "H": 144, "I": 156, "J": 168, "BP": 192, "BN": 204}
NET_STYLE = {   # net -> (colour, label)
    "GND": ("#222222", "GND"),
    "BUS5V": ("#d62728", "5 V bus"),
    "VBOOST": ("#ff7f0e", "charger output 5.4 V"),
    "VFILT": ("#ff7f0e", "charger output 5.4 V"),
    "V3V3": ("#e6a800", "3.3 V"),
    "BME.SDA": ("#1f77b4", "SDA (I2C data)"),
    "BME.SCL": ("#17becf", "SCL (I2C clock)"),
    "VBAT": ("#9467bd", "battery +"),
    "CYD.P3.IO35": ("#2ca02c", "GPS data (R3 to IO35)"),
    "GPS.TX": ("#2ca02c", "GPS data (GPS TX to R3)"),
}
# Real insulation colours of the owner's cables (a wire's `colour` in bringup.yaml), drawn as they are.
REAL_COLOUR = {"red": "#d62728", "black": "#222222", "yellow": "#e3b505", "blue": "#1f5fd6",
               "white": "#c8c8c8", "grey": "#8a8a8a"}
RAIL_COLOUR = {"TP": "#d62728", "TN": "#1f77b4", "BP": "#d62728", "BN": "#1f77b4"}
DIRS = {"u": (0, -1), "d": (0, 1), "l": (-1, 0), "r": (1, 0)}


def col_x(col):
    return BX + 20 + (col - FIRST_HOLE) * PITCH


def hole_xy(hole):
    row, col = parse_hole(hole)
    return col_x(col), BY + ROW_Y[row]


def _style(n):
    return NET_STYLE.get(n, ("#7f7f7f", n))


def _end(end, places, scale=1):
    """(x, y, direction) of a wire end."""
    if is_hole(end):
        x, y = hole_xy(end)
        return x, y, None
    mid, name = hwlib.split_pin(end)
    px, py = places[mid]
    x, y, d = bringup_art.art(mid).pins[name]
    return px + x * scale, py + y * scale, d


def _curve(a, b):
    """A cubic path leaving each pin in its direction (holes: towards the other end); also its midpoint."""
    dist = ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5
    k = max(25, min(170, 0.4 * dist))

    def ctrl(p, q):
        d = p[2] or ("u" if q[1] < p[1] else "d")
        dx, dy = DIRS[d]
        return p[0] + dx * k, p[1] + dy * k

    c1, c2 = ctrl(a, b), ctrl(b, a)
    mid = ((a[0] + 3 * c1[0] + 3 * c2[0] + b[0]) / 8, (a[1] + 3 * c1[1] + 3 * c2[1] + b[1]) / 8)
    return f"M{a[0]},{a[1]} C{c1[0]},{c1[1]} {c2[0]},{c2[1]} {b[0]},{b[1]}", mid


def _board(out, bring, strips):
    width = 40 + (LAST_HOLE - FIRST_HOLE) * PITCH
    out.append(f'<rect x="{BX}" y="{BY - 14}" width="{width}" height="232" rx="6" fill="#f4f1ea" stroke="#bbb"/>')
    out.append(f'<rect x="{BX}" y="{BY + 96}" width="{width}" height="12" fill="#e2ddd2"/>')
    x0, x1 = col_x(1) - 6, col_x(COLUMNS - 1) + 6
    xs = col_x(SPLIT)
    for r in RAILS:
        y = BY + ROW_Y[r] + (-6 if r in ("TP", "BP") else 6) * (1 if r[0] == "T" else -1)
        for xa, xb in ((x0, xs - 8), (xs + 8, x1)):
            out.append(f'<line x1="{xa}" y1="{y}" x2="{xb}" y2="{y}" stroke="{RAIL_COLOUR[r]}" stroke-width="1.5"/>')
        label = "" if strips else " " + bring["board"]["rails"][r]
        sign = "+" if r[1] == "P" else "−"
        out.append(f'<text x="{BX - 4}" y="{BY + ROW_Y[r] + 4}" text-anchor="end" font-size="10" '
                   f'fill="{RAIL_COLOUR[r]}">{sign}{escape(label)}</text>')
    out.append(f'<text x="{xs}" y="{BY + 228}" text-anchor="middle" font-size="9" fill="#a00">rails split here</text>')
    xl, xr = col_x(FIRST_HOLE), col_x(LAST_HOLE)
    for row, dy in ROW_Y.items():
        for c in range(FIRST_HOLE, LAST_HOLE + 1):
            if row in RAILS and not rail_hole(c):
                continue
            x, y = col_x(c), BY + dy
            out.append(f'<rect x="{x - 2}" y="{y - 2}" width="4" height="4" fill="#555"/>')
        if row not in RAILS:
            out.append(f'<text x="{xl - 12}" y="{BY + dy + 3}" font-size="8" text-anchor="middle">{row}</text>')
            out.append(f'<text x="{xr + 12}" y="{BY + dy + 3}" font-size="8" text-anchor="middle">{row}</text>')
    for c in range(0, COLUMNS + 1, 5):   # printed like the board: 0, 5 .. 55, and 60 over column 59
        x = col_x(PRINTED_60 if c == 60 else c)
        out.append(f'<text x="{x}" y="{BY + 28}" font-size="8" text-anchor="middle">{c}</text>')
        out.append(f'<text x="{x}" y="{BY + 184}" font-size="8" text-anchor="middle">{c}</text>')
    if strips:
        for c in range(FIRST_HOLE, LAST_HOLE + 1):
            x = col_x(c)
            for top, bot in (("A", "E"), ("F", "J")):
                out.append(f'<line x1="{x}" y1="{BY + ROW_Y[top]}" x2="{x}" y2="{BY + ROW_Y[bot]}" '
                           'stroke="#2ca02c" stroke-width="2.5" opacity="0.45"/>')
        for r in RAILS:
            y = BY + ROW_Y[r]
            for a, b in ((1, SPLIT - 1), (SPLIT + 1, COLUMNS - 1)):
                out.append(f'<line x1="{col_x(a)}" y1="{y}" x2="{col_x(b)}" y2="{y}" stroke="#2ca02c" '
                           'stroke-width="2.5" opacity="0.45"/>')


def _module(out, mid, x, y, new, faded, scale=1):
    a = bringup_art.art(mid)
    op = ' opacity="0.45"' if faded else ""
    out.append(f'<g transform="translate({x},{y}) scale({scale})"{op}>{a.body}</g>')
    if new:
        out.append(f'<rect x="{x - 5}" y="{y - 5}" width="{a.w * scale + 10}" height="{a.h * scale + 10}" rx="8" '
                   'fill="none" stroke="#ff6f00" stroke-width="2.5" stroke-dasharray="7 4"/>')
        out.append(f'<text x="{x + a.w * scale + 8}" y="{y + 6}" font-size="10" font-weight="bold" '
                   'fill="#ff6f00">NEW</text>')
    out.append(f'<text x="{x}" y="{y + a.h * scale + 18}" font-size="10" font-weight="bold"{op}>'
               f'{escape(mid)}</text>')


def wire_net(w, wires, design, alias):
    """The net a wire carries: from its pin end, or (hole to hole) from a pin in the same strip or rail half."""
    pin = next((e for e in (w["from"], w["to"]) if not is_hole(e)), None)
    if pin:
        return net(pin, design, alias)
    groups = {hole_group(e) for e in (w["from"], w["to"])}
    for other in wires:
        ends = (other["from"], other["to"])
        p = next((e for e in ends if not is_hole(e)), None)
        if p and any(is_hole(e) and hole_group(e) in groups for e in ends):
            return net(p, design, alias)
    raise BringupError(f"wire {w['from']} -> {w['to']}: no pin on its strips, so its net is unknown")


def _wire(out, w, places, design, alias, new, scale=1, wires=()):
    a, b = _end(w["from"], places, scale), _end(w["to"], places, scale)
    n = wire_net(w, wires or [w], design, alias)
    colour = REAL_COLOUR[w["colour"]] if w.get("colour") else _style(n)[0]
    path, mid = _curve(a, b)
    dash = ' stroke-dasharray="6 4"' if w.get("bench") else ""
    op = "" if new else ' opacity="0.3"'
    if w.get("colour") == "white":   # a white wire on a white page: a dark edge so it shows
        out.append(f'<path d="{path}" fill="none" stroke="#777" stroke-width="{4.6 if new else 3.6}"{dash}{op}/>')
    out.append(f'<path d="{path}" fill="none" stroke="{colour}" stroke-width="{3 if new else 2.2}"{dash}{op}/>')
    for end, p in ((w["from"], a), (w["to"], b)):
        if is_hole(end):
            row = parse_hole(end)[0]
            # rails: label above/below the rail; main rows: beside the hole, on its own line (rows are close)
            ty = p[1] + 15 if row in ("TN", "BN") else p[1] - 6 if row in RAILS else p[1] + 3
            out.append(f'<circle cx="{p[0]}" cy="{p[1]}" r="4.5" fill="none" stroke="{colour}" '
                       f'stroke-width="2"{op}/>')
            tc = "#555" if w.get("colour") == "white" else colour
            out.append(f'<text x="{p[0] + 7}" y="{ty}" font-size="9" font-weight="bold" fill="{tc}" '
                       f'stroke="#fff" stroke-width="3" paint-order="stroke"{op}>'
                       f'{end}</text>')
    return n, mid, colour


def _tags(out, wires, mids, design):
    """One tag per cable added in this step (e.g. 'RTCW: 4 M-F jumpers'), at the middle of its wires."""
    groups, placed = {}, []
    for w, (mid, colour) in zip(wires, mids, strict=True):
        key = w.get("cable") or f"bench {w['from']}-{w['to']}"
        groups.setdefault(key, []).append((w, mid, colour))
    for key, items in groups.items():
        kind = wire_kind(items[0][0], design).split(",")[0]
        n = len(items)
        name = "bench" if key.startswith("bench ") else key
        tag = f"{name}: {kind}" if n == 1 else f"{name}: {n} wires, {kind}"
        x = sum(m[0] for _, m, _ in items) / n
        y = sum(m[1] for _, m, _ in items) / n
        if not any(is_hole(e) for w, _, _ in items for e in (w["from"], w["to"])):
            y += 30  # part to part: below the wires, clear of the plug or joint
        tw = 5.2 * len(tag) + 8
        while any(abs(x - px) < (tw + pw) / 2 + 4 and abs(y - py) < 16 for px, py, pw in placed):
            y += 16   # a tag never covers another tag
        placed.append((x, y, tw))
        out.append(f'<rect x="{x - tw / 2}" y="{y - 8}" width="{tw}" height="13" rx="3" fill="#fff" '
                   f'stroke="{items[0][2]}" opacity="0.95"/>')
        out.append(f'<text x="{x}" y="{y + 2}" font-size="8.5" text-anchor="middle">{escape(tag)}</text>')


def _wrap(text, n):
    lines, cur = [], ""
    for word in text.split():
        if cur and len(cur) + 1 + len(word) > n:
            lines.append(cur)
            cur = word
        else:
            cur = f"{cur} {word}".strip()
    return lines + ([cur] if cur else [])


def _legend(out, x, y, design, mids, new_mids, nets, bench, note, figure=False):
    """The legend panel: every part on the picture (ID, name, what it does), wire colours, line styles."""
    yy = y

    def text(s, size=9.5, bold=False, dx=0, colour="#111"):
        nonlocal yy
        weight = ' font-weight="bold"' if bold else ""
        out.append(f'<text x="{x + dx}" y="{yy}" font-size="{size}" fill="{colour}"{weight}>{escape(s)}</text>')

    text("Legend", 13, True)
    yy += 20
    if mids:
        text("Parts" if figure else "Parts (NEW = added in this step)", 10.5, True)
        yy += 14
        for mid in mids:
            m = design.modules[mid]
            text(f"{'NEW  ' if mid in new_mids else ''}{mid}: {m.get('title', mid)}", 10, True,
                 colour="#ff6f00" if mid in new_mids else "#111")
            yy += 12
            for part in _wrap(m.get("role", ""), 54):
                text(part, 9, dx=10, colour="#444")
                yy += 11
            yy += 3
    if nets:
        yy += 4
        text("Wire colours", 10.5, True)
        yy += 14
        for n in sorted(nets, key=lambda n: _style(n)[1]):
            colour, label = _style(n)
            out.append(f'<line x1="{x}" y1="{yy - 4}" x2="{x + 22}" y2="{yy - 4}" stroke="{colour}" '
                       'stroke-width="3"/>')
            text(label, 10, dx=28)
            yy += 13
    yy += 4
    text("Lines and marks", 10.5, True)
    yy += 14
    keys = ["thick wire = added in this step; faint = from earlier steps",
            "tag on a new wire = its cable ID and what it is",
            "orange dashed box = part added in this step",
            "circle + name = the hole a wire goes into"]
    if figure:
        keys = ["tag on a wire = its cable ID and what it is", "coloured stub = a wire that continues elsewhere"]
    if bench:
        keys.append("dashed wire = exists only on the bench")
    for s in keys + note:
        for part in _wrap(s, 58):
            text(part)
            yy += 12
    return yy


NOTE = ["Parts without a photo yet are drawings: match each pin by the label printed on your part, "
        "not by its position."]


def _svg_open(w, h):
    return [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" '
            'font-family="sans-serif">', f"<!-- {HEADER} -->", f'<rect width="{w}" height="{h}" fill="white"/>']


def render_svg(name, st, design, bring):
    alias = _aliases(st, design, bring["variants"])
    places = bring["place"]
    out = _svg_open(W, H)
    out.append(f'<text x="20" y="20" font-size="15" font-weight="bold">{escape(name)}: {escape(st["title"])}</text>')
    _board(out, bring, st.get("show_strips"))
    note = list(NOTE)
    if st.get("show_strips"):
        note = ["Green: holes joined inside the board. Each column's A-E is one strip, F-J another; each rail "
                "is joined along its half only (columns 1-29 and 31-59: split at 30).",
                "Columns are the numbers printed on the board. The rails have no hole at 30 and at "
                "every sixth column (6, 12, 18 ..), so rail holes come in groups of five. The board prints 60 one "
                "hole early, over column 59: count on from 55."]
    for mid in st["modules"]:
        new = mid in st["new_modules"]
        _module(out, mid, *places[mid], new, not new)
    nets, new_mids = set(), []
    for w in st["wires"]:
        n, mid, colour = _wire(out, w, places, design, alias, w in st["new_wires"], wires=st["wires"])
        if not w.get("colour"):
            nets.add(n)   # the colour key lists only wires drawn in their net's colour
        if w in st["new_wires"]:
            new_mids.append((mid, colour))
    _tags(out, st["new_wires"], new_mids, design)
    _covered(out, st["covered"], places)
    _probes(out, st["probes"], st["new_probes"])
    for v in st["variants"]:
        note.append(f"Bench variant {v}: {bring['variants'][v]['why']}.")
    real = {}
    for w in st["wires"]:
        if w.get("colour"):
            real.setdefault(w.get("cable", "bench"), []).append(f"{w['colour']} {w['from'].split('.')[-1]}")
    if real:
        note.append("Your cables are drawn in their real colours: " + "; ".join(
            f"{cable} {', '.join(v)}" for cable, v in real.items()) + ".")
    if st["covered"]:
        note.append("Short stub with a grey end = a wire of that cable that is taped off and stays off the board.")
    if st["probes"]:
        note.append("Small square + 'probe' = a spare berg pin pushed in only to measure on.")
    _legend(out, LEGEND_X, 50, design, list(st["modules"]), st["new_modules"], nets,
            any(w.get("bench") for w in st["wires"]), note)
    out.append("</svg>")
    return "\n".join(out) + "\n"


def _covered(out, covered, places):
    """Taped-off wires: a short stub in the wire's real colour, a grey taped end, one label per group."""
    labels = {}
    for c in covered:
        x, y, d = _end(c["pin"], places)
        dx, dy = DIRS[d]
        ex, ey = x + dx * 24, y + dy * 24
        op = "" if c["new"] else ' opacity="0.35"'
        out.append(f'<line x1="{x}" y1="{y}" x2="{ex}" y2="{ey}" stroke="{REAL_COLOUR[c["colour"]]}" '
                   f'stroke-width="2.5"{op}/>')
        out.append(f'<rect x="{ex - 5}" y="{ey - 3}" width="10" height="6" rx="1" fill="#9e9e9e"{op}/>')
        labels.setdefault(c["label"], []).append((ex, ey, op))
    for text, ends in labels.items():   # one label under the lowest stub of the group, clear of other parts
        x, y, op = max(ends, key=lambda e: e[1])
        out.append(f'<text x="{x + 6}" y="{y + 26}" font-size="8" text-anchor="end"{op}>{escape(text)}</text>')


def _probes(out, probes, new):
    for h in probes:
        x, y = hole_xy(h)
        op = "" if h in new else ' opacity="0.35"'
        out.append(f'<rect x="{x - 3.5}" y="{y - 3.5}" width="7" height="7" fill="#fff" stroke="#6a1b9a" '
                   f'stroke-width="1.5"{op}/>')
        row = parse_hole(h)[0]
        ty = y + 15 if row in ("TN", "BN") else y - 6 if row in RAILS else y + 3
        out.append(f'<text x="{x - 6}" y="{ty}" font-size="7.5" fill="#6a1b9a" text-anchor="end" stroke="#fff" '
                   f'stroke-width="2.5" paint-order="stroke"{op}>'
                   f'{h} probe</text>')


def render_figure(name, fig, design, bring):
    """A close-up of a few parts, twice the size, with a legend."""
    scale = 2
    places, x = {}, 40
    for mid in fig["modules"]:
        places[mid] = tuple(fig.get("place", {}).get(mid, (x, 80)))
        x = max(x, places[mid][0]) + bringup_art.art(mid).w * scale + 80
    height = max(420, max(places[m][1] + bringup_art.art(m).h * scale for m in fig["modules"]) + 170)
    out = _svg_open(x + 420, height)
    out.append(f'<text x="20" y="26" font-size="15" font-weight="bold">{escape(fig["title"])}</text>')
    for mid, (px, py) in places.items():
        _module(out, mid, px, py, False, False, scale)
    nets, mids = set(), []
    for w in fig.get("wires") or []:
        n, mid, colour = _wire(out, w, places, design, {}, True, scale)
        nets.add(n)
        mids.append((mid, colour))
    _tags(out, fig.get("wires") or [], mids, design)
    for c in fig.get("callouts") or []:
        px, py, d = _end(c["pin"], places, scale)
        dx, dy = DIRS[d]
        ex, ey = px + dx * c.get("length", 70), py + dy * c.get("length", 70)
        colour = _style(net(c["pin"], design, {}))[0]
        out.append(f'<line x1="{px}" y1="{py}" x2="{ex}" y2="{ey}" stroke="{colour}" stroke-width="4"/>')
        anchor = "end" if dx < 0 else "start"
        tx = ex + (6 if dx >= 0 else -6)
        for i, part in enumerate(_wrap(c["text"], 34)):
            out.append(f'<text x="{tx}" y="{ey + 4 + 13 * i + (14 if dy > 0 else 0)}" font-size="11" '
                       f'text-anchor="{anchor if dx else "middle"}">{escape(part)}</text>')
    note = NOTE + [str(n) for n in fig.get("notes") or []]
    _legend(out, x + 10, 50, design, fig["modules"], [], nets, False, note, figure=True)
    out.append("</svg>")
    return "\n".join(out) + "\n"


def present(st):
    return set(st["modules"]), {w["cable"] for w in st["wires"] if "cable" in w}, set(st["variants"])


def schematics(st, design):
    """{sheet: svg} for the sheets that have at least one cable on the bench at this step."""
    import draw_schematic  # noqa: E402 (needs schemdraw: only when drawing)
    p = present(st)
    out = {}
    for sheet in ("power", "signals"):
        if set(design.data["diagrams"][sheet]["cables"]) & p[1]:
            out[sheet] = draw_schematic.draw(design, sheet, p)[0]
    return out


def _where(end, bring):
    if not is_hole(end):
        return f"`{end}`"
    row, col = parse_hole(end)
    if row in RAILS:
        half = "left" if col < SPLIT else "right"
        return f"hole **{end}** ({bring['board']['rails'][row]} rail, {half} half)"
    return f"hole **{end}** (column {col}, row {row})"


def wiring_md(name, st, design, bring, sheets=()):
    alias = _aliases(st, design, bring["variants"])
    rows = [f"<!-- {HEADER} -->", f"# {name}: {st['title']}", "", f"![{st['title']}]({name}.svg)", ""]
    for sheet in sheets:
        rows += [f"Schematic, {sheet}: [{name}-{sheet}.svg]({name}-{sheet}.svg)", ""]
    if st["modules"]:
        rows += ["| Part | What it is | |", "|---|---|---|"]
        for mid in st["modules"]:
            m = design.modules[mid]
            new = "**new**" if mid in st["new_modules"] else ""
            rows.append(f"| {mid} | {m.get('title', mid)}: {m.get('role', '')} | {new} |")
        rows.append("")
    if st["wires"]:
        rows += ["| # | From | To | What it is | Net | |", "|---|---|---|---|---|---|"]
        wired = set()
        for i, w in enumerate(st["wires"], 1):
            n = _style(wire_net(w, st["wires"], design, alias))[1]
            what = f"{w['cable']}: {wire_kind(w, design)}" if "cable" in w else f"bench only: {w['bench']}"
            if w.get("colour"):
                what += f" ({w['colour']} wire)"
            new = "**new**" if w in st["new_wires"] else ""
            rows.append(f"| {i} | {_where(w['from'], bring)} | {_where(w['to'], bring)} | {what} | {n} | {new} |")
            wired.update(e for e in (w["from"], w["to"]) if not is_hole(e))
        taped = {c["pin"] for c in st["covered"]}
        if taped:
            rows += ["", "Taped off, off the board: " + ", ".join(
                f"`{c['pin']}` ({c['colour']} wire)" for c in st["covered"])]
        if st["probes"]:
            rows += ["", "Probe pins (spare berg pins, only to measure on): "
                     + ", ".join(f"**{h}**" for h in st["probes"])]
        loose = [f"{m}.{p}" for m, mm in st["modules"].items() for p in mm["pins"]
                 if f"{m}.{p}" not in wired and f"{m}.{p}" not in taped]
        if loose:
            rows += ["", "Not used at this step (nothing goes on these pins yet): "
                     + ", ".join(f"`{p}`" for p in loose)]
    for v in st["variants"]:
        rows += ["", f"Bench variant `{v}`: {bring['variants'][v]['why']}."]
    return "\n".join(rows) + "\n"


def outputs(design, bring):
    files = {}
    for name in bring["steps"]:
        st = state(bring, name)
        files[f"{name}.svg"] = render_svg(name, st, design, bring)
        sheets = schematics(st, design)
        for sheet, svg in sheets.items():
            files[f"{name}-{sheet}.svg"] = svg
        files[f"{name}.md"] = wiring_md(name, st, design, bring, sheets)
    for name, fig in (bring.get("figures") or {}).items():
        files[f"{name}.svg"] = render_figure(name, fig, design, bring)
    return files


def all_errors(design, bring):
    errs = []
    for mid in bring["place"]:
        if mid not in bringup_art.ART:
            errs.append(f"place: no drawing for {mid}")
    if errs:
        return errs
    for name in bring["steps"]:
        errs += [f"{name}: {e}" for e in check(state(bring, name), design, bring["variants"])]
    for name, fig in (bring.get("figures") or {}).items():
        st = {"modules": {m: {"pins": list(bringup_art.art(m).pins)} for m in fig["modules"]},
              "wires": fig.get("wires") or [], "variants": []}
        errs += [f"figure {name}: {e}" for e in check(st, design, bring["variants"])]
    return errs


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
    if (b["columns"], b["rail_split_at"], b["rail_gap_every"]) != (COLUMNS, SPLIT, RAIL_GAP):
        print("draw_bringup: board in bringup.yaml doesn't match the drawing (columns/split/gaps)")
        return 1
    errs = all_errors(design, bring)
    for e in errs:
        print(f"draw_bringup: {e}")
    if errs:
        return 1
    files = outputs(design, bring)
    if args.check:
        stale = [f for f, text in files.items() if _read(os.path.join(OUT, f)) != text]
        have = set(os.listdir(OUT)) if os.path.isdir(OUT) else set()
        extra = sorted(have - set(files) - {".gitignore"} - {f[:-4] + ".png" for f in files})
        for f in stale + extra:
            print(f"draw_bringup: stale or extra: {f} (run scripts/hw/draw_bringup.py)")
        return 1 if stale or extra else 0
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.endswith((".svg", ".md", ".png")) and f not in files and f[:-4] + ".svg" not in files:
            os.remove(os.path.join(OUT, f))
    for f, text in files.items():
        with open(os.path.join(OUT, f), "w", encoding="utf-8") as fh:
            fh.write(text)
        if args.render and f.endswith(".svg"):
            png = os.path.join(OUT, f[:-4] + ".png")
            subprocess.run(["rsvg-convert", "-o", png, os.path.join(OUT, f)], check=True)
    print(f"draw_bringup: wrote {len(files)} files to {os.path.relpath(OUT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
