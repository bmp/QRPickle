#!/usr/bin/env python3
"""Reads THIRD_PARTY_NOTICES.md's "In the firmware" table for the web console's Credits page
(scripts/gen_console.py), so the two can't drift."""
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
