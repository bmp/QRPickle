"""Schematics of the v0.4 station (schemdraw), drawn from station.yaml.

The layout (where each part sits) is written here; the wires are not: every wire of every cable in a
diagram (station.yaml `diagrams`) is drawn from the YAML between the two pins it joins, labelled with
its cable ID. `draw(design, name)` returns the SVG and the set of wires it drew, and the tests check
that set equals the YAML's, so the picture can't leave out or invent a connection.

`draw(design, name, present)` draws one bring-up step (scripts/hw/draw_bringup.py): parts and
cables not on the bench yet are grey, and the bench variant `no_filter` adds the link that stands in
for L1. Every sheet ends with a legend of its parts (station.yaml `title` and `role`).
"""
import re

import schemdraw
import schemdraw.elements as elm

schemdraw.use("svg")

# Colour per net, as in the arrival checks and the build steps.
NET_COLOUR = {"GND": "black", "VBAT": "#c00000", "VBOOST": "#c00000", "BUS5V": "#c00000",
              "V3V3": "#e07000", "TAP": "#7030a0"}
TYPE_COLOUR = {"i2c_sda": "#0050c0", "i2c_scl": "#a08000", "uart_tx": "#008000"}

SHORT = {"RTC": "DS3231 clock (ZS-042)", "BME": "BME280 sensor", "INA": "INA219 battery level"}
GREY = "#c4c4c4"

# Pin order on the I2C modules' top side, matching the rails from top to bottom.
RAIL_ORDER = ("power_in", "i2c_sda", "i2c_scl", "ground")
RAILS = {"3V3": "3V3", "SDA": "SDA (IO27)", "SCL": "SCL (IO22)", "GND": "GND"}


def _safe(name):
    """An anchor name for a pin; distinct for VIN+ and VIN- (both would otherwise become VIN_)."""
    return re.sub(r"\W", "_", name.replace("+", "_plus").replace("-", "_minus"))


def _colour(design, pin):
    net = design.net_of(pin)
    if net in NET_COLOUR:
        return NET_COLOUR[net]
    for q in design.nets[net]:
        c = TYPE_COLOUR.get(design.pin(q).get("type"))
        if c:
            return c
    return "black"


class Sheet:
    """A drawing plus the anchor point of every YAML pin placed on it."""

    def __init__(self, design, diagram, present=None):
        self.d = design
        self.diagram = diagram
        self.present = present  # None (the full design) or (modules, cables, variants) on the bench
        self.draw = schemdraw.Drawing(show=False)
        self.draw.config(unit=2.5, fontsize=10, lw=1.4)
        self.at = {}       # "MOD.PIN" -> (x, y)
        self.drawn = set()  # (pin_a, pin_b, cable)
        self.rail_label = "left"

    def add(self, e):
        self.draw.add(e)
        return e

    def has(self, mid):
        return self.present is None or mid in self.present[0] or mid in ("BUSP", "BUSI")

    def has_cable(self, cid):
        return self.present is None or cid in self.present[1]

    def box(self, mid, x, y, left=(), right=(), top=(), bottom=(), label=None, w=None, anchor="center",
            pinspacing=0.9):
        """An IC-style box for module `mid`; pins named as in station.yaml."""
        m = self.d.modules[mid]
        pins = []
        # Pins are listed bottom-to-top on the left/right sides, left-to-right on top/bottom.
        for side, names in (("L", left), ("R", right), ("T", top), ("B", bottom)):
            for n in names:
                pins.append(elm.IcPin(name=n, side=side, anchorname=_safe(n)))
        names = [_safe(n) for n in (*left, *right, *top, *bottom)]
        if len(set(names)) != len(names):
            raise ValueError(f"{mid}: two pins share an anchor name: {names}")
        name = label or f"{mid}\n{SHORT.get(mid, self.d.parts[m['part']]['name'].split(' (')[0][:28])}"
        kw = {"pins": pins, "pinspacing": pinspacing, "edgepadH": 0.5, "edgepadW": 0.6, "leadlen": 0.5,
              "label": name, "lsize": 9, "plblsize": 9}
        if w:
            kw["size"] = w
        # theta(0): an element otherwise takes the drawing's last direction (e.g. "up" after the battery).
        ic = elm.Ic(**kw).theta(0).at((x, y)).anchor(_safe(anchor) if anchor != "center" else "center")
        ic = self.add(ic if self.has(mid) else ic.color(GREY))
        for n in (*left, *right, *top, *bottom):
            self.at[f"{mid}.{n}"] = ic.absanchors[_safe(n)]
        return ic

    def two_pin(self, mid, element, start, direction, pins, length=2.0, label=None):
        """A two-terminal part (battery, switch, diode, resistor): pins[0] at start, pins[1] at end."""
        e = getattr(element.at(start), direction)().length(length)
        e = e.label(label or mid, fontsize=9)
        e = self.add(e if self.has(mid) else e.color(GREY))
        self.at[f"{mid}.{pins[0]}"] = e.absanchors["start"]
        self.at[f"{mid}.{pins[1]}"] = e.absanchors["end"]
        return e

    def rail(self, pins, y, x0, x1, label, colour):
        """A bus-board row drawn as a rail; `pins` maps each row pin to its x position."""
        line = elm.Line().at((x0, y)).to((x1, y)).color(colour).linewidth(3)
        self.add(line.label(label, loc=self.rail_label, fontsize=9))
        for p, x in pins.items():
            self.at[p] = (x, y)

    def wire(self, a, b, cable, shape="-|", dot_b=False, label=True):
        """One YAML wire from pin a to pin b."""
        on = self.has_cable(cable)
        w = elm.Wire(shape).at(self.at[a]).to(self.at[b]).color(_colour(self.d, a) if on else GREY)
        if label:
            w = w.label(cable, fontsize=8, color="#555555" if on else GREY, loc="bottom")
        self.add(w)
        if dot_b:
            self.add(elm.Dot(radius=0.08).at(self.at[b]))
        self.drawn.add((a, b, cable))

    def legend(self):
        """A list of the parts on this sheet under the drawing."""
        mids = sorted({k.split(".", 1)[0] for k in self.at} & set(self.d.modules))
        lines = ["Parts:"]
        for mid in mids:
            m = self.d.modules[mid]
            mark = "" if self.has(mid) else "  [grey: not on the bench yet]"
            lines.append(f"{mid}: {m.get('title', mid)} - {m.get('role', '')}{mark}")
        if self.present is not None:
            lines.append("Grey wires: not fitted yet. "
                         "BUSP = breadboard top rails, BUSI = bottom rails + columns 40/46.")
        bb = self.draw.get_bbox()
        self.add(elm.Label().at((bb.xmin, bb.ymin - 0.6)).label("\n".join(lines), fontsize=9, halign="left",
                                                                 valign="top"))

    def svg(self):
        self.legend()
        data = self.draw.get_imagedata("svg")
        return data.decode() if isinstance(data, bytes) else data


def _yaml_wires(design, diagram):
    return {(a, b, cid) for cid in design.data["diagrams"][diagram]["cables"]
            for a, b in design.cables[cid]["wires"]}


def power(design, present=None):
    s = Sheet(design, "power", present)
    # Battery on the left, + at the top; the charge module beside it.
    s.two_pin("BAT", elm.Battery(), (0, 0), "up", ["-", "+"], length=3, label="BAT LiPo\n3.0-4.2 V\n+ top")
    s.box("CHG", 5.5, 1.5, left=["BAT-", "BAT+"], right=["VOUT-", "VOUT+"], w=(3.6, 3.0), pinspacing=2.0,
          label="CHG\ncharge + boost\nset to 5.4 V")
    y_out = s.at["CHG.VOUT+"][1]
    # RF filter in the shielded compartment: L1 in series, C1 and C2 down to VOUT-.
    xl = s.at["CHG.VOUT+"][0] + 1.5
    s.two_pin("L1", elm.Inductor2(loops=3), (xl, y_out), "right", ["1", "2"], length=2, label="L1 22 µH")
    # C1 and C2 stand between the + line (after L1) and the VOUT- line, as in any filter schematic.
    y_minus = s.at["CHG.VOUT-"][1]
    span = y_out - y_minus
    s.two_pin("C1", elm.Capacitor(polar=True), (xl + 3.0, y_out), "down", ["+", "-"], length=span,
              label="C1 100 µF")
    s.two_pin("C2", elm.Capacitor(), (xl + 4.8, y_out), "down", ["1", "2"], length=span, label="C2 0.1 µF")
    x = xl + 6.5
    s.two_pin("SW1", elm.Switch(), (x, y_out), "right", ["COM", "NO"], length=2, label="SW1 power")
    s.two_pin("D1", elm.Diode(), (x + 3.5, y_out), "right", ["A", "K"], length=2, label="D1 1N5819")
    # Power bus board: the 5V row level with the diode, the GND row below.
    s.rail_label = "top"
    xb = x + 7.5
    y_gnd = s.at["CHG.VOUT-"][1] - 2.0
    s.box("CYD", xb + 8.5, y_out, left=["P5.GND", "P5.VIN"], w=(4.0, 2.4), anchor="P5.VIN",
          label="CYD\nP5 power input")
    s.box("GPS", xb + 8.5, y_gnd - 2.5, left=["GND", "VCC"], w=(4.0, 2.4), anchor="VCC", label="GPS\nNEO-M8N")
    s.rail({"BUSP.5V.1": xb, "BUSP.5V.2": xb + 4, "BUSP.5V.3": xb + 2.5, "BUSP.5V.4": xb + 3.2},
           y_out, xb, xb + 4, "BUSP 5V row", NET_COLOUR["BUS5V"])
    s.rail({"BUSP.GND.1": xb, "BUSP.GND.2": xb + 4, "BUSP.GND.3": xb + 3, "BUSP.GND.4": xb + 3.6},
           y_gnd, xb, xb + 4, "BUSP GND row", "black")
    shapes = {
        ("BAT.+", "CHG.BAT+"): "-|", ("BAT.-", "CHG.BAT-"): "-|",
        ("CHG.VOUT+", "L1.1"): "-", ("L1.2", "SW1.COM"): "-", ("CHG.VOUT-", "BUSP.GND.1"): "-|",
        ("L1.2", "C1.+"): "-", ("L1.2", "C2.1"): "-", ("C1.-", "CHG.VOUT-"): "-", ("C2.2", "CHG.VOUT-"): "-",
        ("SW1.NO", "D1.A"): "-", ("D1.K", "BUSP.5V.1"): "-",
        ("BUSP.5V.2", "CYD.P5.VIN"): "-", ("BUSP.GND.2", "CYD.P5.GND"): "|-",
        ("BUSP.5V.3", "GPS.VCC"): "|-", ("BUSP.GND.3", "GPS.GND"): "|-",
    }
    for a, b, cid in sorted(_yaml_wires(design, "power")):
        s.wire(a, b, cid, shapes.get((a, b), "-|"), label=cid not in ("WC1", "WC2"))
    for a in ("C1.+", "C1.-", "C2.1", "C2.2"):
        dot = elm.Dot(radius=0.08).at(s.at[a])
        s.add(dot if s.has(a.split(".")[0]) else dot.color(GREY))
    if present is not None and "no_filter" in present[2] and not s.has("L1") and s.has_cable("J2"):
        # On the bench J2 runs from VOUT+ straight to the switch: a link over the missing filter.
        a, b = s.at["CHG.VOUT+"], s.at["L1.2"]
        top = a[1] + 1.2
        link = elm.Wire("|-").at(a).to((b[0] + 0.6, top)).color(NET_COLOUR["VBOOST"])
        s.add(link.label("bench: J2 straight to SW1 (L1, C1, C2 not fitted)", fontsize=8, loc="top"))
        s.add(elm.Wire("|-").at((b[0] + 0.6, top)).to((b[0] + 0.6, b[1])).color(NET_COLOUR["VBOOST"]))
    for a in ("BUSP.5V.1", "BUSP.5V.2", "BUSP.5V.3", "BUSP.GND.1", "BUSP.GND.2", "BUSP.GND.3"):
        s.add(elm.Dot(radius=0.08).at(s.at[a]))
    return s


def signals(design, present=None):
    s = Sheet(design, "signals", present)
    cyd = ["CN1.GND", "CN1.IO22", "CN1.IO27", "CN1.3V3", "P3.IO35"]
    s.box("CYD", 0, 0, right=cyd, label="CYD\nP3 and CN1", w=(5.0, 5.6))
    rail_y = {"3V3": 3.0, "SDA": 2.2, "SCL": 1.4, "GND": 0.6}
    x0 = s.at["CYD.CN1.3V3"][0] + 4
    # I2C modules below the rails, pins on top in rail order.
    xs = {"RTC": x0 + 4, "BME": x0 + 10, "INA": x0 + 16}
    for mid, x in xs.items():
        pins = s.d.modules[mid]["pins"]
        top = [n for t in RAIL_ORDER for n, p in pins.items() if p.get("type") == t]
        bottom = ["VIN+", "VIN-"] if mid == "INA" else []
        s.box(mid, x, -3.5, top=top, bottom=bottom, w=(4.6, 2.4))
    # Rails: BUSI row pin .1 where CN1C arrives, .2-.4 above each module's pin.
    for row, y in rail_y.items():
        pins = {f"BUSI.{row}.1": x0}
        for cid in ("RTCW", "BMEW", "INAW"):
            for a, b in design.cables[cid]["wires"]:
                if a.startswith(f"BUSI.{row}."):
                    pins[a] = s.at[b][0]
        colour = {"3V3": NET_COLOUR["V3V3"], "SDA": TYPE_COLOUR["i2c_sda"], "SCL": TYPE_COLOUR["i2c_scl"],
                  "GND": "black"}[row]
        s.rail(pins, y, x0 - 0.3, xs["INA"] + 2.5, f"BUSI {RAILS[row]}", colour)
    # GPS above, its TX to IO35.
    s.box("GPS", x0 + 7, 6.0, left=["TX"], label="GPS\nNEO-M8N", w=(3.2, 1.6))
    # Battery-level tap: CHG BAT+ -> R2 -> INA VIN-; VIN+ joined to VIN-.
    s.box("CHG", x0 + 2, -8.0, right=["BAT+"], label="CHG\nbattery +", w=(3.4, 1.4))
    s.two_pin("R2", elm.Resistor(), (s.at["CHG.BAT+"][0] + 1.5, s.at["CHG.BAT+"][1]), "right", ["1", "2"],
              length=2.5, label="R2 1 kΩ")
    shapes = {("GPS.TX", "CYD.P3.IO35"): "-|", ("CHG.BAT+", "R2.1"): "-", ("R2.2", "INA.VIN-"): "-|"}
    s.add(elm.Label().at((s.at["CYD.P3.IO35"][0] + 0.9, 4.2)).label("P3C", fontsize=8, color="#555555"))
    for a, b, cid in sorted(_yaml_wires(design, "signals")):
        if (a, b) == ("INA.VIN+", "INA.VIN-"):
            pa, pb = s.at[a], s.at[b]
            y = pa[1] - 0.8
            s.add(elm.Line().at(pa).to((pa[0], y)).color(NET_COLOUR["TAP"]))
            jumper = elm.Line().at((pa[0], y)).to((pb[0], y)).color(NET_COLOUR["TAP"])
            s.add(jumper.label(cid, loc="bottom", fontsize=8))
            s.add(elm.Line().at((pb[0], y)).to(pb).color(NET_COLOUR["TAP"]))
            s.drawn.add((a, b, cid))
            continue
        if a.startswith("BUSI.") and b.startswith(("RTC.", "BME.", "INA.")):
            s.wire(b, a, cid, "-", dot_b=True, label=False)
            s.drawn.discard((b, a, cid))
            s.drawn.add((a, b, cid))
            continue
        s.wire(a, b, cid, shapes.get((a, b), "-"), dot_b=False, label=cid != "P3C")
    for row in ("3V3", "SDA", "SCL", "GND"):
        s.add(elm.Dot(radius=0.08).at(s.at[f"BUSI.{row}.1"]))
    # Cable labels for the three module jumper sets, once each.
    for cid, mid in (("RTCW", "RTC"), ("BMEW", "BME"), ("INAW", "INA")):
        s.add(elm.Label().at((xs[mid] - 2.3, -1.9)).label(f"{cid} (4 jumpers)", fontsize=8, color="#555555"))
    return s


SHEETS = {"power": power, "signals": signals}


def draw(design, diagram, present=None):
    """(svg text, set of drawn wires, the YAML's wires) for one diagram; `present` = (modules, cables,
    variants) on the bench for a bring-up step, None for the full design."""
    s = SHEETS[diagram](design, present)
    return s.svg(), s.drawn, _yaml_wires(design, diagram)
