#!/usr/bin/env python3
"""The web console's data (v0.4), from its single sources:

  docs/settings.toml   every setting: group, section, label, search words, control, help (checked against the
                       firmware's field table, src/config/config_json.cpp: every key in one, every key in both)

The data is written into the staged file-system image by scripts/gzip_data.py (inlined into app.js as
QRP_CONSOLE); nothing generated is committed here. `--check` (pre-build and CI) fails when the source breaks a
rule. Run: python3 -I scripts/gen_console.py [--check] [--out <file.json>]
"""
import json
import os
import re
import sys
import tomllib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_features  # noqa: E402  (features.toml loader: option ids)

SOURCE = "docs/settings.toml"
FIELDS = "src/config/config_json.cpp"
GROUPS = {"station": "Station", "screen": "Screen", "services": "Services", "hardware": "Hardware",
          "network": "Network"}
TYPES = ("text", "secret", "number", "bool", "choice", "bits", "widget")
# What the console gets of each entry (the rest is for the check).
KEEP = ("key", "group", "section", "label", "words", "type", "choices", "min", "max", "help", "option", "account",
        "device_only", "widget", "part_of", "api_only")
PANEL_KEEP = ("id", "group", "section", "label", "words", "help", "option")


def load_settings(root=ROOT):
    with open(os.path.join(root, SOURCE), "rb") as f:
        return tomllib.load(f)


def firmware_keys(root=ROOT):
    """The keys of config_json's field table (one FIELD(...) or SECRET(...) per line)."""
    with open(os.path.join(root, FIELDS), encoding="utf-8") as f:
        return re.findall(r'^\s*(?:FIELD|SECRET)\("([a-z0-9_]+)"', f.read(), re.M)


def option_ids(root=ROOT):
    return {o["id"] for o in gen_features.load(root).get("option", [])}


def _group_problem(name, g):
    if g not in GROUPS:
        return f"{name}: group '{g}' is not one of {', '.join(GROUPS)}"
    return None


def problems(doc, keys, options):
    """Every way docs/settings.toml disagrees with the firmware's keys or breaks a rule."""
    out = []
    entries = doc.get("setting", [])
    names = [s.get("key", "") for s in entries]
    seen = set()
    for s in entries:
        k = s.get("key", "?")
        if k in seen:
            out.append(f"{k}: listed twice")
        seen.add(k)
        for field in ("group", "section", "label", "type"):
            if not s.get(field):
                out.append(f"{k}: needs {field}")
        p = _group_problem(k, s.get("group"))
        if p and s.get("group"):
            out.append(p)
        t = s.get("type")
        if t and t not in TYPES:
            out.append(f"{k}: type '{t}' is not one of {', '.join(TYPES)}")
        if t in ("choice", "bits") and not s.get("choices"):
            out.append(f"{k}: a {t} needs choices")
        if t == "widget" and not s.get("widget"):
            out.append(f'{k}: a widget needs widget = "<name>"')
        if t == "secret" and "default" in s:
            out.append(f"{k}: a secret has no default")
        for o in [s.get("option")] + [c.get("option") for c in s.get("choices", [])]:
            if o and o not in options:
                out.append(f"{k}: option '{o}' is not a features.toml [[option]]")
        if s.get("part_of") and s["part_of"] not in names:
            out.append(f"{k}: part_of '{s['part_of']}' is not an entry")
    for k in keys:
        if k not in seen:
            out.append(f"{k}: in config_json, not in {SOURCE}")
    for s in entries:
        if s.get("key") not in keys and not s.get("api_only"):
            out.append(f"{s.get('key')}: in {SOURCE}, not in config_json")
    for p in doc.get("panel", []):
        name = p.get("id", "?")
        g = _group_problem(name, p.get("group"))
        if g:
            out.append(g)
        if p.get("option") and p["option"] not in options:
            out.append(f"{name}: option '{p['option']}' is not a features.toml [[option]]")
    return out


def settings_data(doc):
    """The console's settings part: groups in their fixed order, entries in file order inside each group."""
    order = list(GROUPS)
    entries = sorted(doc.get("setting", []), key=lambda s: order.index(s["group"]))  # stable: file order kept
    return {
        "groups": [{"id": g, "label": GROUPS[g]} for g in order],
        "settings": [{f: s[f] for f in KEEP if f in s} for s in entries],
        "panels": [{f: p[f] for f in PANEL_KEEP if f in p} for p in doc.get("panel", [])],
    }


def build(root=ROOT):
    return settings_data(load_settings(root))


def run(root=ROOT, check=False):
    return problems(load_settings(root), firmware_keys(root), option_ids(root))


if __name__ == "__main__":
    errs = run(check="--check" in sys.argv)
    for e in errs:
        print(f"[console] {e}", file=sys.stderr)
    if not errs and "--out" in sys.argv:
        with open(sys.argv[sys.argv.index("--out") + 1], "w", encoding="utf-8") as f:
            json.dump(build(), f, ensure_ascii=False, separators=(",", ":"))
    sys.exit(1 if errs else 0)
