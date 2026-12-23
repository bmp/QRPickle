"""Load and validate hardware/v0.4/station.yaml; compute its nets.

`load(path)` returns a `Design`. Every pin is named MODULE.PIN (a CYD pin is CYD.<connector>.<pin>).
Nets are the union of each cable's wires and each module's internally `joined` pins. The loader
rejects unknown modules, pins and parts, and any rating without a `source`, so a typo can't
silently create a new net.
"""
from dataclasses import dataclass, field

import yaml


class HwError(Exception):
    pass


class _UniqueKeyLoader(yaml.SafeLoader):
    """SafeLoader that rejects a key written twice in one mapping (PyYAML keeps the last silently)."""

    def construct_mapping(self, node, deep=False):
        seen = set()
        for key_node, _ in node.value:
            key = self.construct_object(key_node, deep=deep)
            if key in seen:
                raise HwError(f"line {key_node.start_mark.line + 1}: key {key!r} written twice")
            seen.add(key)
        return super().construct_mapping(node, deep=deep)


def read_yaml(path):
    with open(path, encoding="utf-8") as f:
        return yaml.load(f, Loader=_UniqueKeyLoader)  # noqa: S506 (a SafeLoader subclass)


@dataclass
class Design:
    data: dict
    parts: dict
    modules: dict
    cables: dict
    nets: dict = field(default_factory=dict)        # net name -> set of pins
    pin_net: dict = field(default_factory=dict)     # pin -> net name
    named: dict = field(default_factory=dict)       # declared net name (VBAT ...) -> its spec
    shorts: list = field(default_factory=list)      # pairs of declared nets wired together
    signal: dict = field(default_factory=dict)      # net name -> its signal group (nets joined by series resistors)

    def net_of(self, pin):
        if pin not in self.pin_net:
            raise HwError(f"unknown pin {pin}")
        return self.pin_net[pin]

    def signal_pins(self, pin):
        """Every pin a signal on `pin` reaches: its net, plus nets joined through a series resistor (a module
        with `series: true`, e.g. R3 between the GPS's TX and IO35). Used by the signal rules (2, 3, 5)."""
        group = self.signal[self.net_of(pin)]
        return {p for n, g in self.signal.items() if g == group for p in self.nets[n]}

    def pin(self, pin):
        mod, name = split_pin(pin)
        return self.modules[mod]["pins"][name]

    def net_spec(self, pin):
        """The declared voltage range of the net `pin` is on, or None."""
        return self.named.get(self.net_of(pin))

    def awg_rating(self, awg):
        return self.data["awg_rating_a"][str(awg)]

    def awg_ohm(self, awg):
        return self.data["awg_ohm_per_m"][str(awg)]


def split_pin(pin):
    if "." not in pin:
        raise HwError(f"pin {pin!r} must be MODULE.PIN")
    mod, name = pin.split(".", 1)
    return mod, name


def _need_source(where, spec):
    if isinstance(spec, dict) and not spec.get("source"):
        raise HwError(f"{where}: rating without a source")


def _validate(data):
    parts = data.get("parts") or {}
    modules = data.get("modules") or {}
    cables = data.get("cables") or {}
    for mid, m in modules.items():
        if m.get("part") not in parts:
            raise HwError(f"module {mid}: unknown part {m.get('part')}")
        for p in (m.get("uses") or {}):
            if p not in parts:
                raise HwError(f"module {mid}: uses unknown part {p}")
        for key in ("supply", "load_ma", "rating", "battery", "boost"):
            if key in m:
                _need_source(f"module {mid} {key}", m[key])
        for name, pin in m["pins"].items():
            if any(k in pin for k in ("max_v", "max_ma", "level_v")) and pin.get("type") != "reserved":
                if pin.get("type") in ("i2c_sda", "i2c_scl") and mid != "CYD":
                    continue  # module I2C levels follow its supply; checked by rule 4
                _need_source(f"module {mid} pin {name}", pin)
        if "supply" in m and m["supply"]["pin"] not in m["pins"]:
            raise HwError(f"module {mid}: supply pin {m['supply']['pin']} not in its pins")
        for group in m.get("joined") or []:
            for name in group:
                if name not in m["pins"]:
                    raise HwError(f"module {mid}: joined pin {name} not in its pins")
    for cid, c in cables.items():
        if "part" in c and c["part"] not in parts:
            raise HwError(f"cable {cid}: unknown part {c['part']}")
        if not c.get("rating_source"):
            raise HwError(f"cable {cid}: rating without a source")
        if str(c.get("awg")) not in data["awg_rating_a"]:
            raise HwError(f"cable {cid}: no rating for {c.get('awg')} AWG")
        if "choke" in c and c["choke"]["part"] not in parts:
            raise HwError(f"cable {cid}: unknown choke part {c['choke']['part']}")
        for m in c.get("feeds") or []:
            if m not in modules:
                raise HwError(f"cable {cid}: feeds unknown module {m}")
        for a, b in c["wires"]:
            for pin in (a, b):
                mod, name = split_pin(pin)
                if mod not in modules or name not in modules[mod]["pins"]:
                    raise HwError(f"cable {cid}: unknown pin {pin}")
    for use in (data.get("other_use") or {}):
        if use not in parts:
            raise HwError(f"other_use: unknown part {use}")


def _compute_nets(design):
    parent = {}

    def find(x):
        parent.setdefault(x, x)
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    def union(a, b):
        parent[find(a)] = find(b)

    for mid, m in design.modules.items():
        for name in m["pins"]:
            find(f"{mid}.{name}")
        for group in m.get("joined") or []:
            for name in group[1:]:
                union(f"{mid}.{group[0]}", f"{mid}.{name}")
    for c in design.cables.values():
        for a, b in c["wires"]:
            union(a, b)

    groups = {}
    for pin in parent:
        groups.setdefault(find(pin), set()).add(pin)
    # Name a net after its declared name if it has one, else after its smallest pin.
    declared = {}
    for name, spec in (design.data.get("nets") or {}).items():
        if spec["pin"] not in parent:
            raise HwError(f"net {name}: unknown pin {spec['pin']}")
        root = find(spec["pin"])
        design.named[name] = spec
        if root in declared:
            design.shorts.append((declared[root], name))  # reported by rule 2
            design.named[name] = None
            continue
        declared[root] = name
    for root, pins in groups.items():
        name = declared.get(root) or min(pins)
        design.nets[name] = pins
        for pin in pins:
            design.pin_net[pin] = name
    # Signal groups: nets joined through series resistors count as one signal path.
    sig = {n: n for n in design.nets}

    def sfind(n):
        while sig[n] != n:
            sig[n] = sig[sig[n]]
            n = sig[n]
        return n

    for mid, m in design.modules.items():
        if m.get("series"):
            if len(m["pins"]) != 2:
                raise HwError(f"module {mid}: series: true needs exactly 2 pins, has {len(m['pins'])}")
            a, b = (design.pin_net[f"{mid}.{p}"] for p in m["pins"])
            sig[sfind(a)] = sfind(b)
    design.signal = {n: sfind(n) for n in design.nets}


def build(data):
    _validate(data)
    d = Design(data=data, parts=data["parts"], modules=data["modules"], cables=data["cables"])
    _compute_nets(d)
    return d


def load(path):
    return build(read_yaml(path))
