"""Wokwi diagram for the v0.4 station, generated from station.yaml (written by gen_hardware.py).

Wokwi's CYD part (board-esp32-2432s028r) has its edge pins as printed on the board; each module
model (hardware/v0.4/wokwi/chips) is wired straight to the CYD pin its net reaches in station.yaml.
Bus boards, plugs and the power path are not simulated (the simulator powers the board), so a
module pin is connected to the CYD pin on the same net. Pins on no CYD net (the GPS's RX, the
INA219's VIN+/VIN-, the RTC's 32K/SQW) stay unconnected; the INA219 model's slider stands in for
the battery in its + lead.
"""
import json

# station.yaml CYD pin -> Wokwi board pin. CN1's IO22 isn't a separate pin on the Wokwi board;
# it is the same signal as P3's IO22.
CYD_PINS = {
    "P5.VIN": "VIN", "P5.TX": "TX", "P5.RX": "RX", "P5.GND": "GND.1",
    "P3.IO21": "IO21", "P3.IO22": "IO22", "P3.IO35": "IO35", "P3.GND": "GND.2",
    "CN1.3V3": "3.3V", "CN1.IO27": "IO27", "CN1.IO22": "IO22", "CN1.GND": "GND.3",
}
# station.yaml module -> (Wokwi chip type, position).
CHIPS = {
    "GPS": ("chip-neo-m8n", -150, 330),
    "RTC": ("chip-ds3231", -40, 330),
    "BME": ("chip-bme280", 70, 330),
    "INA": ("chip-ina219", 180, 330),
}
# Extra models for a module: the ZS-042 (RTC) carries an AT24C32 EEPROM too, a separate model
# wired to the same pins as the clock.
EXTRA = {"RTC": [("RTC_EE", "chip-at24c32", -40, 400, ("VCC", "GND", "SDA", "SCL"))]}
COLOURS = {"power_in": "red", "ground": "black", "i2c_sda": "blue", "i2c_scl": "gold", "uart_tx": "green"}


def _cyd_pin(design, pin):
    """The Wokwi CYD pin on the same net as `pin`, or None. Prefers the connector the module uses."""
    on_net = sorted(p for p in design.signal_pins(pin) if p.startswith("CYD."))  # through series resistors
    if not on_net:
        return None
    if design.pin(pin).get("type") == "ground":
        return "GND.3"
    return CYD_PINS[on_net[0][4:]]


def diagram(design):
    parts = [{"type": "board-esp32-2432s028r", "id": "esp", "top": 0, "left": 0, "rotate": 90, "attrs": {}}]
    connections = [["esp:TX", "$serialMonitor:RX", "", []], ["esp:RX", "$serialMonitor:TX", "", []]]
    for mid, (chip, top, left) in CHIPS.items():
        parts.append({"type": chip, "id": mid, "top": top, "left": left, "attrs": {}})
        for name, p in design.modules[mid]["pins"].items():
            target = _cyd_pin(design, f"{mid}.{name}")
            if target:
                connections.append([f"esp:{target}", f"{mid}:{name}", COLOURS.get(p.get("type"), "gray"), []])
        for xid, xchip, xtop, xleft, xpins in EXTRA.get(mid, []):
            parts.append({"type": xchip, "id": xid, "top": xtop, "left": xleft, "attrs": {}})
            for name in xpins:
                target = _cyd_pin(design, f"{mid}.{name}")
                p = design.modules[mid]["pins"][name]
                connections.append([f"esp:{target}", f"{xid}:{name}", COLOURS.get(p.get("type"), "gray"), []])
    return {
        "version": 1,
        "author": "QRPickle (generated from hardware/v0.4/station.yaml by scripts/hw/gen_hardware.py)",
        "editor": "wokwi",
        "parts": parts,
        "connections": connections,
        "serialMonitor": {"display": "terminal", "newline": "lf", "convertEol": True},
        "dependencies": {},
    }


def diagram_json(design):
    return json.dumps(diagram(design), indent=2) + "\n"
