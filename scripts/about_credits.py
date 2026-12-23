#!/usr/bin/env python3
"""Reads THIRD_PARTY_NOTICES.md's "In the firmware" table for the website's Credits page
(scripts/make_pages_site.py), so the two can't drift."""
import re

def _plain(cell):
    cell = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", cell)  # [text](url) -> text
    return cell.replace("`", "").replace("**", "").strip()


def firmware_rows(notices):
    """(component, licence, holder) for each row of the "In the firmware" table."""
    section = notices.split("## In the firmware", 1)[1].split("\n## ", 1)[0] if "## In the firmware" in notices else ""
    rows = []
    for line in section.splitlines():
        if not line.startswith("| ") or line.startswith("| Component") or line.startswith("|---"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split(" | ")]
        if len(cells) >= 3:
            rows.append((_plain(cells[0]), _plain(cells[1]), _plain(cells[2])))
    return rows


def _kind(name):
    n = name.lower()
    if "data" in n or "fetched at run time" in n:
        return 0
    if any(k in n for k in ("font", "icon", "symbol", "logo", "image", "land polygons")):
        return 1
    return 2


def rows_by_kind(notices):
    """The firmware rows in three lists, in this order: data, fonts and images, software."""
    out = ([], [], [])
    for row in firmware_rows(notices):
        out[_kind(row[0])].append(row)
    return out
