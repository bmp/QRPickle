#!/usr/bin/env python3
"""The firmware image marker (src/core/image_marker.h), read from a built firmware.bin.

scripts/check_size.py (post-build) fails the build when the marker is missing from its fixed place (the linker
dropped or moved it), or its slot size or version differ from partitions.csv and metadata.h. An upload is checked
against this marker before anything is written, so an image without it could never be installed over WiFi.
Run: python3 -I scripts/image_marker.py <firmware.bin>
"""
import os
import re
import struct
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OFFSET = 0x20 + 256  # after the image and segment headers and esp_app_desc_t
MAGIC = b"QRPIMG1\0"
SIZE = 44


def _text(raw):
    return raw.split(b"\0", 1)[0].decode("ascii", "replace") if b"\0" in raw else None


def read(data):
    """(edition, version, slot_size) of an image's first bytes, or None when it has no marker."""
    if len(data) < OFFSET + SIZE or data[0] != 0xE9:
        return None
    m = data[OFFSET:OFFSET + SIZE]
    if m[:8] != MAGIC:
        return None
    edition, version = _text(m[8:20]), _text(m[20:36])
    if edition is None or version is None:
        return None
    return edition, version, struct.unpack("<I", m[36:40])[0]


def problems(data, version, slot):
    found = read(data)
    if not found:
        return [f"no marker at 0x{OFFSET:x} (src/core/image_marker.cpp: was the section dropped or moved?)"]
    edition, got_version, got_slot = found
    out = []
    if not edition:
        out.append("the marker has no edition")
    if got_slot != slot:
        out.append(f"the marker has slot 0x{got_slot:x}, partitions.csv has 0x{slot:x}")
    if got_version != version:
        out.append(f"the marker has version {got_version}, metadata.h has {version}")
    return out


def firmware_version(root=ROOT):
    with open(os.path.join(root, "src/core/metadata.h"), encoding="utf-8") as f:
        return re.search(r'FW_VERSION\s*=\s*"([^"]+)"', f.read()).group(1)


if __name__ == "__main__":
    with open(sys.argv[1], "rb") as f:
        print(read(f.read(OFFSET + SIZE)))
