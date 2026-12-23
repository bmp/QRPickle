"""Placeholder drawings of the v0.4 parts for the bring-up pictures (scripts/hw/draw_bringup.py).

Each drawing looks enough like the real part to find it on the bench (shape, colour, connectors) and
marks every pin the wiring uses. A photo of the owner's part replaces a drawing: the cleaned photo
goes in hardware/v0.4/bringup/photos/<ID>-*.jpg (metadata stripped, cropped to the part, straightened),
a small copy in photos/art/ is embedded in the SVG (fixed bytes, so the output is reproducible), and
the pin positions are measured on the photo and kept here.

`art(mid)` returns an Art: size, SVG body (local coordinates, 0,0 top-left) and pins
{name: (x, y, direction)}; the direction ('u', 'd', 'l', 'r') is where a wire leaves the pin.
The CYD is the owner's board (USB-C + micro-USB version), seen from the back: P5 (power, printed P1
on single-USB CYDs) on the left edge, CN1 and P3 on the bottom edge.
"""
import base64
import os
from dataclasses import dataclass
from html import escape

PHOTOS = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "hardware",
                                       "v0.4", "bringup", "photos"))


def _photo(name, w, h):
    """An embedded photo from photos/art/ (a data URI: GitHub doesn't load images linked from an SVG)."""
    with open(os.path.join(PHOTOS, "art", name), "rb") as f:
        data = base64.b64encode(f.read()).decode("ascii")
    return (f'<image href="data:image/jpeg;base64,{data}" x="0" y="0" width="{w}" height="{h}" '
            'preserveAspectRatio="none"/>')


def _tag(x, y, text, size=7, anchor="middle", rotate=None):
    """A label on a photo: dark text on a white box."""
    tw, th = 0.62 * size * len(text) + 3, size + 2
    bx = x - tw / 2 if anchor == "middle" else x - 1.5 if anchor == "start" else x - tw + 1.5
    rot = f' transform="rotate({rotate} {x} {y})"' if rotate is not None else ""
    return (f'<g{rot}><rect x="{bx}" y="{y - size}" width="{tw}" height="{th}" rx="1.5" fill="#fff" '
            f'opacity="0.85"/>{_t(x, y, text, size, anchor, weight="bold")}</g>')


@dataclass
class Art:
    w: int
    h: int
    body: str
    pins: dict


def _t(x, y, text, size=9, anchor="middle", colour="#111", weight="normal", rotate=None):
    rot = f' transform="rotate({rotate} {x} {y})"' if rotate is not None else ""
    return (f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}" fill="{colour}" '
            f'font-weight="{weight}"{rot}>{escape(text)}</text>')


def _r(x, y, w, h, fill, stroke="#333", rx=3, sw=1):
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{stroke}" '
            f'stroke-width="{sw}"/>')


def _header(names, x0, y, step, side="u", label_colour="#fff"):
    """A row of header pins along a board edge at height y; labels on the board side."""
    out, pins = [], {}
    for i, n in enumerate(names):
        x = x0 + i * step
        out.append(_r(x - 3.5, y - 3.5, 7, 7, "#d4a017", "#7a5c00", rx=1))
        ly = y + 14 if side == "u" else y - 8
        out.append(_t(x, ly, n, 8, colour=label_colour, weight="bold"))
        pins[n] = (x, y, side)
    return out, pins


def _note(x, y, text):
    return _t(x, y, text, 7, anchor="start", colour="#eee")


def bat():
    b = [_r(0, 8, 112, 64, "#c9cdd2", rx=6),
         _t(56, 34, "LiPo 3.7 V", 10, weight="bold"), _t(56, 48, "2500 mAh"),
         _r(112, 18, 10, 44, "#2e7d32", rx=1), _t(117, 80, "protection", 7),
         '<path d="M122,32 C130,32 128,28 136,28" stroke="#d00" stroke-width="2.5" fill="none"/>',
         '<path d="M122,50 C130,50 128,52 136,52" stroke="#111" stroke-width="2.5" fill="none"/>',
         _r(136, 18, 18, 44, "#fafafa", rx=2), _t(145, 14, "J1", 8, weight="bold")]
    return Art(160, 84, "".join(b), {"+": (154, 28, "r"), "-": (154, 52, "r")})


# Measured on photos/CHG-front.jpg (868 x 637 px, the board edge to edge, USB-C at the bottom): x 200/868.
CHG_W, CHG_H = 200, 147
_CHG_K = CHG_W / 868
CHG_PADS = {"BAT+": (484, 66, "u"), "BAT-": (720, 64, "u"), "VOUT+": (64, 589, "d"), "VOUT-": (244, 589, "d")}


def chg():
    k = _CHG_K
    b = [_photo("CHG-front-400.jpg", CHG_W, CHG_H), _r(0, 0, CHG_W, CHG_H, "none", "#555", rx=3),
         _tag(100, 60, "CHARGER / BOOST (J5019): photo", 6.5),
         _tag(95, 128, "IN+ / IN-: never the battery", 5.5, "start")]
    pins = {}
    for name, (x, y, d) in CHG_PADS.items():
        px, py = round(x * k, 1), round(y * k, 1)
        pins[name] = (px, py, d)
        # Top pads: tag below the hole. Bottom pads: tag on the outer side of each hole (the row of
        # small holes is above them, and a tag between the two would point at both).
        if d == "u":
            b.append(_tag(px, py + 14, name, 6))
        elif name == "VOUT+":
            b.append(_tag(px - 7, py + 2, name, 6, "end"))
        else:
            b.append(_tag(px + 7, py + 2, name, 6, "start"))
    return Art(CHG_W, CHG_H, "".join(b), pins)


def sw1():
    b = [_r(20, 0, 70, 70, "#555", rx=35), '<circle cx="55" cy="35" r="26" fill="#d32f2f" stroke="#7f0000"/>',
         _t(55, 39, "SW1", 9, colour="#fff", weight="bold")]
    # The owner's R16-503AD: two lugs, moulded + and - (no LED: the marks mean nothing electrically).
    for x, n, dx in ((35, "+", -12), (75, "−", 12)):
        b.append(_r(x - 4, 74, 8, 18, "#c0c0c0", rx=1))
        b.append(_t(x + dx, 88, n, 13, weight="bold"))   # beside the lug: the wire leaves downwards
    return Art(110, 120, "".join(b), {"+": (35, 92, "d"), "-": (75, 92, "d")})


def d1():
    b = ['<line x1="0" y1="20" x2="34" y2="20" stroke="#888" stroke-width="2"/>',
         '<line x1="86" y1="20" x2="120" y2="20" stroke="#888" stroke-width="2"/>',
         _r(34, 10, 52, 20, "#222", rx=4), _r(76, 10, 6, 20, "#ccc", rx=0),
         _t(10, 12, "A", 9, weight="bold"), _t(110, 12, "K", 9, weight="bold"), _t(60, 44, "stripe = K", 7)]
    return Art(120, 46, "".join(b), {"A": (0, 20, "l"), "K": (120, 20, "r")})


def r3():
    # 1 kOhm resistor, legs bent down into the breadboard.
    b = ['<path d="M6,44 L6,28 L30,28" stroke="#888" stroke-width="2" fill="none"/>',
         '<path d="M104,44 L104,28 L80,28" stroke="#888" stroke-width="2" fill="none"/>',
         _r(30, 18, 50, 20, "#e8d5a8", rx=8)]
    for x, c in ((40, "#7b4a12"), (50, "#111"), (60, "#c62828"), (72, "#c9a227")):
        b.append(f'<rect x="{x}" y="18" width="5" height="20" fill="{c}"/>')
    b.append(_t(55, 10, "1 kOhm: brown black red", 7))
    b += [_t(14, 42, "1", 8, weight="bold"), _t(96, 42, "2", 8, weight="bold")]
    return Art(110, 46, "".join(b), {"1": (6, 44, "d"), "2": (104, 44, "d")})


# Measured on photos/INA-front.jpg (900 x 816 px, the board edge to edge, header row at the bottom): x 150/900.
INA_W, INA_H = 150, 136
_INA_K = INA_W / 900
# VIN+ and VIN- are the two big holes on the top edge (no screw terminal fitted): the battery's + lead.
INA_PINS = {"VCC": (272, 683, "d"), "GND": (352, 683, "d"), "SCL": (432, 683, "d"), "SDA": (513, 683, "d"),
            "VIN-": (368, 150, "u"), "VIN+": (477, 150, "u")}
INA_EMPTY = ((595, 683), (683, 683))  # the header's own Vin- and Vin+ holes: left without pins


def ina():
    k = _INA_K
    b = [_photo("INA-front-300.jpg", INA_W, INA_H), _r(0, 0, INA_W, INA_H, "none", "#555", rx=4),
         _tag(INA_W / 2, round(INA_H * 0.55), "INA219: photo", 6)]
    pins = {}
    for i, (name, (x, y, d)) in enumerate(INA_PINS.items()):
        px, py = round(x * k, 1), round(y * k, 1)
        pins[name] = (px, py, d)
        # Header tags staggered in two rows (the holes are closer than a tag is wide).
        b.append(_tag(px, py + 14 if d == "u" else py - 8 - 9 * (i % 2), name, 5.5))
    for x, y in INA_EMPTY:
        px, py = round(x * k, 1), round(y * k, 1)
        b.append(f'<line x1="{px - 4}" y1="{py - 4}" x2="{px + 4}" y2="{py + 4}" stroke="#d00" stroke-width="1.5"/>'
                 f'<line x1="{px - 4}" y1="{py + 4}" x2="{px + 4}" y2="{py - 4}" stroke="#d00" stroke-width="1.5"/>')
    ex = round(sum(x for x, _ in INA_EMPTY) / 2 * k, 1)
    b.append(_tag(ex, round(INA_EMPTY[0][1] * k) - 9, "no pins", 5.5))
    return Art(INA_W, INA_H, "".join(b), pins)


def bme():
    names = ["VIN", "GND", "SCL", "SDA"]
    b = [_r(0, 0, 110, 80, "#4a148c", rx=4), _r(42, 36, 22, 22, "#cfd8dc", rx=2),
         _t(55, 72, "BME280", 9, colour="#fff", weight="bold")]
    hb, pins = _header(names, 22, 0, 22)
    return Art(110, 80, "".join(b + hb), pins)


def rtc():
    names = ["32K", "SQW", "SCL", "SDA", "VCC", "GND"]
    b = [_r(0, 0, 240, 110, "#1565c0", rx=4),
         '<circle cx="190" cy="62" r="36" fill="#9e9e9e" stroke="#333"/>', _t(190, 66, "CR2032", 9, colour="#fff"),
         _r(30, 40, 44, 34, "#222", rx=2), _t(52, 61, "DS3231", 8, colour="#fff"),
         _r(108, 70, 12, 7, "#111", rx=0),
         '<circle cx="114" cy="73" r="11" fill="none" stroke="#ff5252" stroke-width="2"/>',
         _t(114, 92, "201: remove (3.2), position varies", 7, colour="#fff"), _t(52, 100, "ZS-042", 8, colour="#fff"),
         _note(150, 106, "cell holder: usually on the underside")]
    hb, pins = _header(names, 16, 0, 26)
    return Art(240, 110, "".join(b + hb), pins)


def gps():
    names = ["VCC", "RX", "TX", "GND"]
    b = [_r(0, 0, 130, 104, "#0d47a1", rx=4), _r(30, 34, 60, 50, "#b0bec5", rx=2),
         _t(60, 62, "NEO-M8N", 9, weight="bold"), _t(60, 98, "regulator by VCC", 7, colour="#fff"),
         '<circle cx="124" cy="60" r="4" fill="#d4a017"/>',
         '<path d="M124,60 C150,60 150,40 170,40" stroke="#333" stroke-width="1.5" fill="none"/>',
         _r(170, 10, 70, 70, "#e0c9a6", rx=3), _r(190, 30, 30, 30, "#bdbdbd", rx=2),
         _t(205, 94, "antenna, face up", 7)]
    hb, pins = _header(names, 22, 0, 26)
    return Art(240, 104, "".join(b + hb), pins)


# Measured on photos/CYD-back.jpg (1720 x 1000 px, the board edge to edge, 86 x 50 mm): pixels x 420/1720.
CYD_W, CYD_H = 420, 244
_CYD_K = CYD_W / 1720
CYD_SOCKETS = {  # pin -> y on the left edge (P5), or x on the bottom edge (CN1, P3), in photo pixels
    "P5.VIN": 254, "P5.TX": 278.5, "P5.RX": 305, "P5.GND": 331,
    "CN1.3V3": 1067.5, "CN1.IO27": 1094, "CN1.IO22": 1120, "CN1.GND": 1146,
    "P3.IO21": 1370, "P3.IO22": 1396, "P3.IO35": 1422.5, "P3.GND": 1449,
}


def cyd():
    w, h, k = CYD_W, CYD_H, _CYD_K
    b = [_photo("CYD-back-640.jpg", w, h), _r(0, 0, w, h, "none", "#555", rx=8),
         _tag(210, 14, "CYD, back (screen facing down): photo", 8),
         _tag(30, 52, "P5", 8, "start"), _tag(273, 196, "CN1", 8), _tag(347, 196, "P3", 8)]
    pins = {}
    for pin, v in CYD_SOCKETS.items():
        name = pin.split(".", 1)[1]
        if pin.startswith("P5."):
            pins[pin] = (0, round(v * k, 1), "l")
            b.append(_tag(30, round(v * k, 1) + 2, name, 5.5, "start"))
        else:
            x = round(v * k, 1)
            pins[pin] = (x, h, "d")
            b.append(_tag(x + 2, 222, name, 5.5, "start", rotate=-90))
    return Art(w, h, "".join(b), pins)


ART = {"BAT": bat, "CHG": chg, "SW1": sw1, "D1": d1, "R3": r3, "INA": ina, "BME": bme, "RTC": rtc,
       "GPS": gps, "CYD": cyd}


def art(mid):
    if mid not in ART:
        raise KeyError(f"no drawing for {mid}")
    return ART[mid]()
