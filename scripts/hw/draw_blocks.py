"""Block diagram of the v0.4 station, drawn from station.yaml.

One box per module (L1, C1 and C2 together as the RF filter), one line per cable between two boxes,
labelled with the cable's ID and what it carries. Where each box sits is written here; the lines are
not: they come from the YAML's cables, so the picture can't show a link the design doesn't have.
Ground is not drawn (every part shares one ground; the schematics show each ground wire). A cable
whose only wire between two boxes is ground (J1's −, J2's −) adds no line.

`draw(design)` returns (svg, links): links is the set of (box, box, cable) drawn, for the tests.
"""
from html import escape

GROUPS = {"L1": "FILTER", "C1": "FILTER", "C2": "FILTER", "R3": "GPS"}  # R3 sits in the GPS's TX line
W, H = 170, 60
# Top-left corner of each box (px). Power runs left to right along the top; the I2C bus below.
PLACE = {
    "BAT": (20, 50), "CHG": (400, 50), "FILTER": (670, 50), "SW1": (940, 50), "D1": (1210, 50),
    "BUSP": (1480, 50), "CYD": (1760, 50), "INA": (210, 240), "GPS": (1480, 260),
    "BUSI": (1480, 460), "RTC": (1210, 640), "BME": (1760, 640),
}
SIZE = {"CYD": (200, 300)}
LABEL = {  # (title, second line) per box
    "BAT": ("LiPo battery", "BAT"), "CHG": ("Charger / boost", "CHG, set to 5.4 V"),
    "FILTER": ("RF filter", "L1 C1 C2 (planned)"), "SW1": ("Power switch", "SW1"), "D1": ("Diode", "D1 1N5819"),
    "BUSP": ("Power bus", "BUSP: 5 V, GND rows"), "CYD": ("CYD display", "P5 power, P3 GPS, CN1 I2C"),
    "INA": ("INA219", "INA: battery V and A"), "GPS": ("GPS NEO-M8N", "GPS; R3 1 kOhm in TX"),
    "BUSI": ("I2C bus", "BUSI: 3.3 V SDA SCL GND"), "RTC": ("Clock DS3231", "RTC"), "BME": ("BME280 sensor", "BME"),
}
NET_WORDS = {"VBAT": ("battery +", "#c00000"), "VBOOST": ("5.4 V", "#c00000"), "VFILT": ("5.4 V", "#c00000"),
             "BUS5V": ("5 V", "#c00000"), "V3V3": ("3.3 V", "#e07000")}
TYPE_WORDS = {"i2c_sda": ("I2C", "#0050c0"), "i2c_scl": ("I2C", "#0050c0"), "uart_tx": ("GPS data", "#008000")}


def box_of(mid):
    return GROUPS.get(mid, mid)


def _what(design, pin):
    """(words, colour) for the net a wire is on; None for ground."""
    net = design.net_of(pin)
    if net == "GND":
        return None
    if net in NET_WORDS:
        return NET_WORDS[net]
    for q in design.nets[net]:
        t = TYPE_WORDS.get(design.pin(q).get("type"))
        if t:
            return t
    return (net, "#555555")


def links(design):
    """{(box_a, box_b, cable): [(words, colour), ...]} for every cable wire between two boxes, not ground."""
    out = {}
    for cid, c in design.cables.items():
        for a, b in c["wires"]:
            ba, bb = box_of(a.split(".", 1)[0]), box_of(b.split(".", 1)[0])
            what = _what(design, a)
            if ba == bb or what is None:
                continue
            out.setdefault((ba, bb, cid), [])
            if what not in out[(ba, bb, cid)]:
                out[(ba, bb, cid)].append(what)
    return out


def _rect(b):
    x, y = PLACE[b]
    w, h = SIZE.get(b, (W, H))
    return x, y, w, h


def _centre(b):
    x, y, w, h = _rect(b)
    return x + w / 2, y + h / 2


def _edge(b, towards):
    """The point of box b's outline nearest to the point `towards`."""
    x, y, w, h = _rect(b)
    tx, ty = towards
    return min(max(tx, x), x + w), min(max(ty, y), y + h)


def _text(x, y, s, size=12, weight="normal", colour="#111", anchor="middle"):
    return (f'<text x="{x:.0f}" y="{y:.0f}" font-size="{size}" font-weight="{weight}" fill="{colour}" '
            f'text-anchor="{anchor}" font-family="sans-serif">{escape(s)}</text>')


def draw(design):
    found = links(design)
    boxes = sorted({b for k in found for b in k[:2]} | {box_of(m) for m in design.modules})
    missing = [b for b in boxes if b not in PLACE]
    if missing:
        raise ValueError(f"no place in the block diagram for {missing}")
    width, height = 1980, 790
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
           f'viewBox="0 0 {width} {height}">', f'<rect width="{width}" height="{height}" fill="#fff"/>']
    labels = []
    for (a, b, cid), whats in sorted(found.items()):
        (x1, y1), (x2, y2) = _edge(a, _centre(b)), _edge(b, _centre(a))
        colour = whats[0][1]
        out.append(f'<line x1="{x1:.0f}" y1="{y1:.0f}" x2="{x2:.0f}" y2="{y2:.0f}" stroke="{colour}" '
                   f'stroke-width="3"/>')
        words = f"{cid}: " + " + ".join(dict.fromkeys(w for w, _ in whats))
        mx, my = (x1 + x2) / 2, (y1 + y2) / 2
        tw = 7 * len(words) + 10
        labels.append(f'<rect x="{mx - tw / 2:.0f}" y="{my - 11:.0f}" width="{tw:.0f}" height="18" rx="4" '
                      f'fill="#fff" stroke="{colour}"/>' + _text(mx, my + 3, words, 11, colour=colour))
    for b in boxes:
        x, y = PLACE[b]
        w, h = SIZE.get(b, (W, H))
        title, sub = LABEL.get(b) or (design.modules[b].get("title", b), b)
        dash = ' stroke-dasharray="6 4"' if b == "FILTER" else ""  # planned, not fitted yet
        out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="#f4f6fa" stroke="#333" '
                   f'stroke-width="1.5"{dash}/>')
        out.append(_text(x + w / 2, y + h / 2 - 3, title, 13, "bold"))
        out.append(_text(x + w / 2, y + h / 2 + 14, sub, 11, colour="#444"))
    out += labels
    notes = ["Ground is not drawn: every part shares one ground (the battery's − goes straight to the",
             "charger's BAT−; the schematics show every ground wire). Dashed box: planned, not fitted yet.",
             "Each line is one cable (its ID in hardware/v0.4/station.yaml); the INA219 adapter (INAB) plugs",
             "between the halves of J1, so the INA219 sits in the battery's + lead."]
    for i, n in enumerate(notes):
        out.append(_text(20, height - 70 + 16 * i, n, 12, anchor="start", colour="#333"))
    out.append(_text(20, 22, "QRPickle v0.4 station: block diagram", 16, "bold", anchor="start"))
    out.append("</svg>")
    return "\n".join(out) + "\n", set(found)
