"""Tests for make_pages_site.py: partition offsets, the per-version installer files and sizes.
Run: python3 -m unittest scripts/test_make_pages_site.py"""
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(__file__))
import make_pages_site as site  # noqa: E402
from pathlib import Path

NAMES = ["bootloader.bin", "partitions.bin", "boot_app0.bin", "firmware.bin", "littlefs.bin"]


class Site(unittest.TestCase):
    def test_pages_exist_and_their_scripts_are_copied(self):
        import re
        for frag, _folder, _label in site.PAGES:
            path = os.path.join(site.SITE, "pages", frag)
            self.assertTrue(os.path.exists(path), frag)
            text = Path(path).read_text(encoding="utf-8")
            for src in re.findall(r'<script src="\.\./([^"]+)"', text):
                self.assertIn(src, site.SITE_FILES + site.WWW_FILES, f"{frag} loads {src}, which the site doesn't copy")
        self.assertIn(("setup.html", "setup", "Set up"), site.PAGES)
        self.assertIn(("check.html", "check", "Check board"), site.PAGES)  # v0.3.4
        self.assertIn(("space.html", "space", None), site.PAGES)  # built, not in the menu (linked from the manual)

    def test_site_only_with_layout_a(self):
        # v0.2.0 to v0.3.x: the installer's older versions and the one Cloud OTA channel depend on these.
        a = {"nvs": (0x9000, 0x5000), "otadata": (0xE000, 0x2000), "app0": (0x10000, 0x1C0000),
             "app1": (0x1D0000, 0x1C0000), "spiffs": (0x390000, 0x70000)}
        self.assertEqual(site.LAYOUT_A, a)
        self.assertIsNone(site.layout_refusal(dict(a)))
        # v0.4's layout B (or any other) is refused until the installer and the OTA channels know it.
        self.assertIsNotNone(site.layout_refusal(site.partition_table()))  # partitions.csv: layout B since v0.4
        b = {**a, "app0": (0x10000, 0x1E0000), "app1": (0x1F0000, 0x1E0000), "spiffs": (0x3D0000, 0x30000)}
        self.assertIn("v0.3 CYDs", site.layout_refusal(b))
        self.assertIsNotNone(site.layout_refusal({**a, "spiffs": (0x390000, 0x40000)}))  # a size alone counts

    def test_check_layout_option(self):
        import subprocess
        import sys
        r = subprocess.run([sys.executable, "-I", os.path.join(os.path.dirname(os.path.abspath(__file__)),
                            "make_pages_site.py"), "--check-layout"], capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)  # layout B on this branch
        self.assertIn("not layout A", r.stderr)

    def test_write_version_manifest_and_sizes(self):
        with tempfile.TemporaryDirectory() as d:
            files = {}
            for i, name in enumerate(NAMES):
                files[name] = os.path.join(d, name)
                with open(files[name], "wb") as f:
                    f.write(bytes(1000 + i))
            inst = os.path.join(d, "install")
            entry = site.write_version(inst, "v9.9.9", files, "notes")
            self.assertEqual(entry["sizes"], {n: 1000 + i for i, n in enumerate(NAMES)})
            self.assertEqual(entry["manifest"], "v9.9.9/manifest.json")
            man = json.loads(Path(inst, "v9.9.9", "manifest.json").read_text(encoding="utf-8"))
            self.assertTrue(man["new_install_prompt_erase"])  # never erase without asking
            self.assertEqual([(p["path"], p["offset"]) for p in man["builds"][0]["parts"]], site.PARTS)

    def test_versions_and_notes(self):
        self.assertEqual(site.parse_version("v0.2.6"), (0, 2, 6))
        self.assertIsNone(site.parse_version("0.2.6"))
        with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as f:
            f.write("v0.2.6: line one\nline two\n")
        try:
            self.assertEqual(site.full_notes(f.name, "v0.2.6"), "line one\nline two")
        finally:
            os.unlink(f.name)



class OtaJson(unittest.TestCase):
    def test_names_the_default_edition(self):
        # Cloud OTA has one channel: the CYD offers it only to the edition it names (services/version.h).
        d = site.ota_doc("v0.4.0", "notes", "ab" * 32)
        self.assertEqual(d["edition"], "shack")
        self.assertEqual((d["version"], d["firmware"], d["sha256"]), ("v0.4.0", "firmware.bin", "ab" * 32))

if __name__ == "__main__":
    unittest.main()
