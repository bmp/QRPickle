#!/usr/bin/env python3
"""Writes docs/DEBUGGING.md's "TLS error codes" table from mbedTLS's own headers.

The firmware is built without mbedTLS's error texts (CONFIG_MBEDTLS_ERROR_STRINGS=n in platformio.ini, -16 KB
of flash), so it shows TLS errors as codes ("TLS -0x2700", src/services/tls_error.h). The meaning of every code
comes from the headers of the framework the firmware is built with: each `#define MBEDTLS_ERR_<NAME> -0x<code>`
and the `/** ... */` comment before it.

    python3 -I scripts/gen_tls_errors.py          # rewrite the table
    python3 -I scripts/gen_tls_errors.py --check  # exit 1 when it is out of date (scripts/check_tls_errors.py)
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOC = "docs/DEBUGGING.md"
BEGIN = "<!-- BEGIN generated: tls-errors (scripts/gen_tls_errors.py from mbedTLS's headers) -->"
END = "<!-- END generated: tls-errors -->"
DEFINE = re.compile(r"^[ \t]*#define[ \t]+MBEDTLS_ERR_(?P<name>\w+)[ \t]+-0x(?P<code>[0-9A-Fa-f]+)"
                    r"[ \t]*(?:/\*\*<(?P<after>.*?)\*/)?", re.M)


def header_dir():
    """mbedTLS's include folder in PlatformIO's framework package (None if it isn't installed)."""
    core = os.environ.get("PLATFORMIO_CORE_DIR", os.path.expanduser("~/.platformio"))
    hits = glob.glob(os.path.join(core, "packages", "framework-arduinoespressif32-libs", "esp32", "include",
                                  "mbedtls", "mbedtls", "include", "mbedtls"))
    return hits[0] if hits else None


def clean(doc):
    return " ".join(doc.replace("*", " ").split())


def comment_before(text, pos):
    """The /** ... */ comment ending right before pos (only whitespace between), unless it is a group heading."""
    head = text[:pos].rstrip()
    if not head.endswith("*/"):
        return ""
    start = head.rfind("/**")
    if start < 0 or head[start:].startswith("/**<"):
        return ""
    body = head[start + 3:-2]
    if "*/" in body or "\\name" in body or "\\{" in body or "\\}" in body:
        return ""
    return clean(body)


def codes(text):
    """(code, NAME, meaning) for every error define in one header's text. The meaning is the /**< ... */ after
    the define on its line, else the /** ... */ right above it (mbedTLS uses both; review 2026-12-06)."""
    out = []
    for m in DEFINE.finditer(text):
        doc = clean(m.group("after")) if m.group("after") else comment_before(text, m.start())
        out.append((int(m.group("code"), 16), m.group("name"), doc))
    return out


def table(rows):
    lines = ["| Code | Name (`MBEDTLS_ERR_…`) | Meaning |", "|---|---|---|"]
    seen = set()
    for code, name, doc in sorted(rows, key=lambda r: (r[0], r[1])):
        if (code, name) in seen:
            continue
        seen.add((code, name))
        lines.append(f"| -0x{code:04X} | {name} | {doc.replace('|', '/')} |")
    return "\n".join(lines)


def render(text, body):
    i, j = text.find(BEGIN), text.find(END)
    if i < 0 or j < i:
        return None
    return text[:i + len(BEGIN)] + "\n" + body + "\n" + text[j:]


def run(root=ROOT, check=False, headers=None):
    """Errors (empty = up to date / written)."""
    headers = headers or header_dir()
    if not headers:
        return ["mbedTLS headers not found (build once so PlatformIO installs the framework)"]
    rows = []
    for h in sorted(glob.glob(os.path.join(headers, "*.h"))):
        with open(h, encoding="utf-8", errors="replace") as f:
            rows += codes(f.read())
    if not rows:
        return [f"no MBEDTLS_ERR_ codes in {headers}"]
    path = os.path.join(root, DOC)
    with open(path, encoding="utf-8") as f:
        text = f.read()
    new = render(text, table(rows))
    if new is None:
        return [f"{DOC}: markers for 'tls-errors' missing"]
    if new == text:
        return []
    if check:
        return [f"{DOC}: the TLS error table is out of date: run python3 -I scripts/gen_tls_errors.py"]
    with open(path, "w", encoding="utf-8") as f:
        f.write(new)
    return []


if __name__ == "__main__":
    errs = run(check="--check" in sys.argv)
    for e in errs:
        print(f"[gen_tls_errors] {e}")
    sys.exit(1 if errs else 0)
