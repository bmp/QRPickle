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

    def test_idf_version_from_its_version_header(self):
        # pioarduino 55.03.313's framework-arduinoespressif32-libs/package.json says 5.5.0 for ESP-IDF 5.5.6, and
        # sdkconfig's CONFIG_IDF_INIT_VERSION is the version a config was first made with (5.5.5 in dio_qspi):
        # esp_idf_version.h is the ESP-IDF the firmware links.
        with tempfile.TemporaryDirectory() as libs:
            self.assertEqual(g.idf_version(libs, "5.5.0+sha.a45de8ccca1"), "5.5.0")  # no header: package.json
            d = os.path.join(libs, "esp32", "include", "esp_common", "include")
            os.makedirs(d)
            with open(os.path.join(d, "esp_idf_version.h"), "w") as f:
                f.write("#define ESP_IDF_VERSION_MAJOR   5\n#define ESP_IDF_VERSION_MINOR   5\n"
                        "#define ESP_IDF_VERSION_PATCH   6\n")
            self.assertEqual(g.idf_version(libs, "5.5.0+sha.a45de8ccca1"), "5.5.6")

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

    def test_second_copy_with_version_is_the_same_library(self):
        # PlatformIO keeps a second copy of a library as "<name>@<version>" (seen in CI on PR #43): it is listed.
        with tempfile.TemporaryDirectory() as root:
            lib = os.path.join(root, g.LIBDEPS)
            os.makedirs(os.path.join(lib, "Adafruit Unified Sensor@1.1.15"))
            os.makedirs(os.path.join(lib, "NewLib@2.0.0"))
            errors = g.run(root, check=True)
            self.assertFalse(any("Adafruit Unified Sensor" in e for e in errors), errors)
            self.assertTrue(any("NewLib@2.0.0 has no licence text" in e for e in errors), errors)

    def test_build_check_takes_a_versioned_copy_for_the_library(self):
        # check_licenses.py (before every build) reads the same folder: "<name>@<version>" is that library.
        import check_licenses
        repo = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
        with tempfile.TemporaryDirectory() as root:
            for name in os.listdir(repo):
                if name != ".pio":
                    os.symlink(os.path.join(repo, name), os.path.join(root, name))
            lib = os.path.join(root, ".pio", "libdeps", "cyd")
            for name in ("Adafruit Unified Sensor@1.1.15", "NewLib@2.0.0"):
                os.makedirs(os.path.join(lib, name))
            errors = check_licenses.check(root)
            self.assertFalse(any("Adafruit Unified Sensor" in e for e in errors), errors)
            self.assertTrue(any("NewLib@2.0.0" in e for e in errors), errors)


if __name__ == "__main__":
    unittest.main()
