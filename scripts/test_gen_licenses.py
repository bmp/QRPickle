"""Tests for gen_licenses.py: header extraction, missing and out-of-date texts, unlisted libraries.
Run: python3 -m unittest scripts/test_gen_licenses.py"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(__file__))
import gen_licenses as g  # noqa: E402


class GenLicenses(unittest.TestCase):
    def test_leading_comment(self):
        text = "/* Library\n * Copyright (c) 2015, A\n *\n * MIT text\n */\n#ifndef X\n"
        self.assertEqual(g.leading_comment(text), "Library\nCopyright (c) 2015, A\n\nMIT text\n")
        self.assertIsNone(g.leading_comment("#include <x>\n"))

    def test_repository_folder_is_current(self):
        root = os.path.join(os.path.dirname(__file__), "..")
        self.assertEqual(g.run(os.path.abspath(root), check=True), [])

    def test_missing_changed_and_unlisted(self):
        with tempfile.TemporaryDirectory() as root:
            lib = os.path.join(root, g.LIBDEPS)
            os.makedirs(os.path.join(lib, "lvgl"))
            os.makedirs(os.path.join(lib, "NewLib"))
            with open(os.path.join(lib, "lvgl", "LICENCE.txt"), "w") as f:
                f.write("MIT licence\n")
            errors = g.run(root, check=True)
            self.assertTrue(any("NewLib has no licence text" in e for e in errors), errors)
            self.assertTrue(any("LVGL-MIT.txt is out of date" in e for e in errors), errors)
            self.assertTrue(any("TFT_eSPI.txt is missing" in e for e in errors), errors)
            g.run(root)  # writes what it can
            with open(os.path.join(root, g.OUT, "LVGL-MIT.txt")) as f:
                self.assertEqual(f.read(), "MIT licence\n")


if __name__ == "__main__":
    unittest.main()
