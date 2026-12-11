#!/usr/bin/env python3
"""Print the CHANGELOG.md section for a version (the release notes), without its '## vX.Y.Z' line.

    python3 scripts/release_notes.py v0.2.2 > release_notes.txt

Exits with an error if the section is missing or empty, so a release can't go out without notes.
The first line of the section is the one-line summary devices show as "vX.Y.Z: <summary>" (Cloud OTA's
ota.json, at most 127 characters, so the summary gets 127 minus the prefix). A dated section must start with
a summary that fits; a section headed "(not released)" is still being written and isn't checked.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def notes_for(version, changelog):
    m = re.search(rf"(?ms)^## {re.escape(version)}\b[^\n]*\n(.*?)(?=^## v|\Z)", changelog)
    return m.group(1).strip() if m else ""


DEVICE_NOTES_MAX = 127  # make_pages_site.py's ota.json notes and the CYD's update text
CHECKED_FROM = (0, 4, 0)  # v0.3.9's summary went out cut ("...reloads when"); earlier ones as released


def _ver(version):
    m = re.match(r"^v(\d+)\.(\d+)\.(\d+)$", version)
    return tuple(int(x) for x in m.groups()) if m else (0, 0, 0)


def summary_problem(version, heading, notes):
    """Why the section's summary line can't go to devices, or None."""
    if "(not released)" in heading or _ver(version) < CHECKED_FROM:  # published notes stay as they went out
        return None
    first = notes.split("\n", 1)[0].strip()
    if not first or first.lower().startswith("before you update") or first.startswith("- "):
        return "starts without a one-line summary (devices show it after the version)"
    line = f"{version}: {first}"
    if len(line) > DEVICE_NOTES_MAX:
        return (f"summary too long for devices: '{version}: ' + summary is {len(line)} characters, at most "
                f"{DEVICE_NOTES_MAX} (the summary at most {DEVICE_NOTES_MAX - len(version) - 2})")
    return None


def heading_for(version, changelog):
    m = re.search(rf"(?m)^## {re.escape(version)}\b[^\n]*", changelog)
    return m.group(0) if m else ""


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: release_notes.py vX.Y.Z")
    version = sys.argv[1]
    with open(os.path.join(ROOT, "CHANGELOG.md"), encoding="utf-8") as f:
        changelog = f.read()
    notes = notes_for(version, changelog)
    if not notes:
        sys.exit(f"CHANGELOG.md has no section '## {version}': add the release notes first")
    problem = summary_problem(version, heading_for(version, changelog), notes)
    if problem:
        sys.exit(f"CHANGELOG.md, {version}: {problem}")
    print(notes)


if __name__ == "__main__":
    main()
