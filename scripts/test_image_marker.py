#!/usr/bin/env python3
"""Tests for scripts/image_marker.py. Run: python3 -m unittest scripts/test_image_marker.py"""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image_marker  # noqa: E402

SLOT = 0x1E0000


def image(edition=b"standard", version=b"v0.4.0", slot=SLOT, magic=b"QRPIMG1\0", first=0xE9):
    head = bytearray(0x200)
    head[0] = first
    m = magic + edition.ljust(12, b"\0") + version.ljust(16, b"\0") + struct.pack("<II", slot, 0)
    head[0x120:0x120 + len(m)] = m
    return bytes(head)


class Problems(unittest.TestCase):
    def test_good_image(self):
        self.assertEqual(image_marker.problems(image(), "v0.4.0", SLOT), [])

    def test_read_returns_fields(self):
        self.assertEqual(image_marker.read(image()), ("standard", "v0.4.0", SLOT))

    def test_missing_marker(self):
        out = image_marker.problems(image(magic=b"XXXXXXX\0"), "v0.4.0", SLOT)
        self.assertTrue(out and "no marker" in out[0], out)

    def test_not_an_app_image(self):
        out = image_marker.problems(image(first=0x00), "v0.4.0", SLOT)
        self.assertTrue(out and "no marker" in out[0], out)

    def test_wrong_slot(self):
        out = image_marker.problems(image(slot=0x1C0000), "v0.4.0", SLOT)
        self.assertIn("slot 0x1c0000, partitions.csv has 0x1e0000", out[0])

    def test_wrong_version(self):
        out = image_marker.problems(image(version=b"v0.3.9"), "v0.4.0", SLOT)
        self.assertIn("version v0.3.9, metadata.h has v0.4.0", out[0])

    def test_empty_edition(self):
        out = image_marker.problems(image(edition=b""), "v0.4.0", SLOT)
        self.assertIn("no edition", out[0])

    def test_firmware_version_from_metadata(self):
        self.assertRegex(image_marker.firmware_version(), r"^v\d+\.\d+\.\d+")


if __name__ == "__main__":
    unittest.main()
