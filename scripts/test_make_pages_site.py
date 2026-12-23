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
        self.assertIn(("setup.html", "setup", "Set up over USB"), site.PAGES)
        self.assertIn(("check.html", "check", "Check your board"), site.PAGES)  # v0.3.4
        self.assertIn(("space.html", "space", "Space feed"), site.PAGES)  # in the ☰ menu since v0.4

    def test_known_layouts(self):
        # v0.2.0 to v0.3.x: layout A; v0.4 on: layout B (partitions.csv). Any other table is refused until the
        # installer and the OTA channels know it.
        a = {"nvs": (0x9000, 0x5000), "otadata": (0xE000, 0x2000), "app0": (0x10000, 0x1C0000),
             "app1": (0x1D0000, 0x1C0000), "spiffs": (0x390000, 0x70000)}
        b = {**a, "app0": (0x10000, 0x1E0000), "app1": (0x1F0000, 0x1E0000), "spiffs": (0x3D0000, 0x30000)}
        self.assertEqual((site.LAYOUTS["A"], site.LAYOUTS["B"]), (a, b))
        self.assertEqual(site.layout_name(dict(a)), "A")
        self.assertEqual(site.layout_name(site.partition_table()), "B")
        self.assertIsNone(site.layout_refusal(site.partition_table()))
        self.assertIsNotNone(site.layout_refusal({**a, "spiffs": (0x390000, 0x40000)}))  # a size alone counts

    def test_check_layout_option(self):
        import subprocess
        import sys
        r = subprocess.run([sys.executable, "-I", os.path.join(os.path.dirname(os.path.abspath(__file__)),
                            "make_pages_site.py"), "--check-layout"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)  # layout B is known

    def test_reads_partitions_bin(self):
        # Each version's own partitions.bin says where its images go (the installer offers v0.3 and v0.4).
        table = site.read_partition_bin(partition_bin(site.LAYOUTS["A"]))
        self.assertEqual(table, site.LAYOUTS["A"])
        self.assertEqual(site.read_partition_bin(partition_bin(site.LAYOUTS["B"])), site.LAYOUTS["B"])
        self.assertEqual(site.read_partition_bin(b"\xff" * 64), {})

    def test_parts_and_areas_follow_the_layout(self):
        b = site.LAYOUTS["B"]
        self.assertEqual(site.parts_for(b), [("bootloader.bin", 0x1000), ("partitions.bin", 0x8000),
                                             ("boot_app0.bin", 0xE000), ("firmware.bin", 0x10000),
                                             ("littlefs.bin", 0x3D0000)])
        areas = {x["name"]: (x["start"], x["end"]) for x in site.areas_for(b)}
        self.assertEqual(areas["firmware slot app1"], (0x1F0000, 0x3D0000))
        self.assertEqual(areas["web console files (LittleFS)"], (0x3D0000, 0x400000))
        self.assertEqual(areas["settings (nvs)"], (0x9000, 0xE000))

    def test_write_version_manifest_and_sizes(self):
        with tempfile.TemporaryDirectory() as d:
            files = {}
            for i, name in enumerate(NAMES):
                files[name] = os.path.join(d, name)
                with open(files[name], "wb") as f:
                    f.write(bytes(1000 + i))
            inst = os.path.join(d, "install")
            files["partitions.bin"] = os.path.join(d, "partitions.bin")
            Path(files["partitions.bin"]).write_bytes(partition_bin(site.LAYOUTS["B"]))
            ed = os.path.join(d, "firmware-mini.bin")
            Path(ed).write_bytes(bytes(900))
            inst = os.path.join(d, "install")
            entry = site.write_version(inst, "v9.9.9", files, "notes", {"mini": ed})
            self.assertEqual(entry["sizes"]["firmware.bin"], 1003)
            self.assertEqual(entry["manifest"], "v9.9.9/manifest.json")
            self.assertEqual(entry["layout"], "B")
            self.assertEqual(entry["parts"][-1], {"path": "littlefs.bin", "offset": "0x3D0000",
                                                  "what": site.PART_INFO["littlefs.bin"]})
            self.assertIn({"name": "firmware slot app1", "start": 0x1F0000, "end": 0x3D0000,
                           "keep": "the second firmware slot (app1)"}, entry["areas"])
            # The default edition is firmware.bin; the others firmware-<id>.bin, with their own sizes.
            first = entry["editions"][0]
            self.assertEqual((first["id"], first["name"], first["firmware"], first["size"]),
                             ("shack", "Shack", "firmware.bin", 1003))
            self.assertTrue(first["purpose"])  # features.toml's line, shown by the installer
            mini = next(e for e in entry["editions"] if e["id"] == "mini")
            self.assertEqual((mini["firmware"], mini["size"]), ("firmware-mini.bin", 900))
            self.assertTrue(Path(inst, "v9.9.9", "firmware-mini.bin").is_file())
            man = json.loads(Path(inst, "v9.9.9", "manifest.json").read_text(encoding="utf-8"))
            self.assertTrue(man["new_install_prompt_erase"])  # never erase without asking
            self.assertEqual([(p["path"], p["offset"]) for p in man["builds"][0]["parts"]],
                             site.parts_for(site.LAYOUTS["B"]))

    def test_older_version_keeps_its_own_addresses(self):
        with tempfile.TemporaryDirectory() as d:
            files = {n: os.path.join(d, n) for n in NAMES}
            for n in NAMES:
                Path(files[n]).write_bytes(bytes(10))
            Path(files["partitions.bin"]).write_bytes(partition_bin(site.LAYOUTS["A"]))
            entry = site.write_version(os.path.join(d, "install"), "v0.3.9", files, "")
            self.assertEqual(entry["layout"], "A")
            self.assertEqual(entry["parts"][-1]["offset"], "0x390000")
            self.assertEqual([e["id"] for e in entry["editions"]], ["shack"])  # before editions: one image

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
    def test_names_its_edition(self):
        # One channel per edition (ota/<edition>/): the CYD also checks the name (services/version.h).
        d = site.ota_doc("v0.4.0", "notes", "ab" * 32, "mini")
        self.assertEqual(d["edition"], "mini")
        self.assertEqual((d["version"], d["firmware"], d["sha256"]), ("v0.4.0", "firmware.bin", "ab" * 32))

    def test_channels(self):
        # ota/<edition>/ for this version (layout B); ota/ota.json stays the newest layout A release, which v0.3
        # CYDs read: a v0.4 image there would land on layout A.
        with tempfile.TemporaryDirectory() as d:
            fw = {}
            for e in ("shack", "mini"):
                fw[e] = os.path.join(d, e + ".bin")
                Path(fw[e]).write_bytes(image(e, "v0.4.0", 0x1E0000) + e.encode())
            old = os.path.join(d, "old.bin")
            Path(old).write_bytes(image(None) + b"v039")
            out = os.path.join(d, "site")
            site.write_ota(out, "v0.4.0", "v0.4.0: new", fw, ("v0.3.9", old, "Summary line\nmore"))
            mini = json.loads(Path(out, "ota", "mini", "ota.json").read_text(encoding="utf-8"))
            self.assertEqual((mini["version"], mini["edition"], mini["notes"]), ("v0.4.0", "mini", "v0.4.0: new"))
            self.assertTrue(Path(out, "ota", "mini", "firmware.bin").read_bytes().endswith(b"mini"))
            legacy = json.loads(Path(out, "ota", "ota.json").read_text(encoding="utf-8"))
            self.assertEqual((legacy["version"], legacy["notes"]), ("v0.3.9", "v0.3.9: Summary line"))
            self.assertTrue(Path(out, "ota", "firmware.bin").read_bytes().endswith(b"v039"))
            self.assertNotIn("edition", legacy)  # as v0.3.9 published it

    def test_images_are_checked_before_they_are_published(self):
        # A mixed-up copy would be offered, downloaded, refused by the CYD and restarted, again and again.
        b = site.LAYOUTS["B"]
        self.assertIsNone(site.image_problem(image("mini", "v0.4.0", 0x1E0000), "mini", "v0.4.0", b))
        self.assertIn("edition", site.image_problem(image("shack", "v0.4.0", 0x1E0000), "mini", "v0.4.0", b))
        self.assertIn("version", site.image_problem(image("mini", "v0.3.9", 0x1E0000), "mini", "v0.4.0", b))
        self.assertIn("layout", site.image_problem(image("mini", "v0.4.0", 0x1C0000), "mini", "v0.4.0", b))
        self.assertIn("marker", site.image_problem(image(None), "mini", "v0.4.0", b))
        # ota/ota.json (v0.3 CYDs): only an image without a v0.4 marker
        self.assertIsNone(site.legacy_problem(image(None)))
        self.assertIsNotNone(site.legacy_problem(image("shack", "v0.4.0", 0x1E0000)))
        with tempfile.TemporaryDirectory() as d:
            bad = os.path.join(d, "x.bin")
            Path(bad).write_bytes(image("shack", "v0.4.0", 0x1E0000))
            with self.assertRaises(SystemExit):
                site.write_ota(os.path.join(d, "o"), "v0.4.0", "n", {"mini": bad}, None)

    def test_legacy_channel_is_required_on_layout_b(self):
        # Without a layout A release to hold ota/ota.json, v0.3 CYDs would lose their channel: refuse.
        with tempfile.TemporaryDirectory() as d:
            self.assertRaises(SystemExit, site.legacy_channel, "B", "v0.4.0", None, os.path.join(d, "none"))
            # A layout A version being built is its own legacy channel (a v0.3.x fix).
            self.assertEqual(site.legacy_channel("A", "v0.3.10", "/fw.bin", d, "Notes"),
                             ("v0.3.10", "/fw.bin", "Notes"))

    def test_newest_layout_a_release(self):
        with tempfile.TemporaryDirectory() as d:
            for name, layout in (("v0.3.8", "A"), ("v0.3.9", "A"), ("v0.4.1", "B"), ("v0.2.0", "A")):
                folder = os.path.join(d, name)
                os.makedirs(folder)
                for n in NAMES:
                    Path(folder, n).write_bytes(b"x")
                Path(folder, "partitions.bin").write_bytes(partition_bin(site.LAYOUTS[layout]))
                Path(folder, "notes.txt").write_text("Notes of " + name, encoding="utf-8")
            name, fw, notes = site.newest_layout_a(d)
            self.assertEqual(name, "v0.3.9")
            self.assertEqual(fw, os.path.join(d, "v0.3.9", "firmware.bin"))
            self.assertEqual(notes, "Notes of v0.3.9")
            self.assertIsNone(site.newest_layout_a(os.path.join(d, "none")))


def image(edition, version="v0.4.0", slot=0x1E0000):
    """The first bytes of a firmware image, with a v0.4 marker (core/image_marker.h) unless edition is None."""
    import struct
    data = bytearray(b"\xe9" + bytes(0x20 + 256 + 44 - 1))
    if edition is not None:
        data[0x120:0x120 + 44] = struct.pack("<8s12s16sII", b"QRPIMG1\0", edition.encode(), version.encode(), slot, 0)
    return bytes(data)


def partition_bin(table):
    """An ESP32 partition table image (as gen_esp32part.py writes it) for {name: (offset, size)}."""
    import struct
    kinds = {"nvs": (1, 2), "otadata": (1, 0), "app0": (0, 0x10), "app1": (0, 0x11), "spiffs": (1, 0x82)}
    out = b"".join(struct.pack("<HBBII16sI", 0x50AA, *kinds[n], off, size, n.encode(), 0)
                   for n, (off, size) in table.items())
    out += struct.pack("<H", 0xEBEB) + b"\xff" * 14 + bytes(16)  # the MD5 entry
    return out + b"\xff" * (0xC00 - len(out))

class Pages(unittest.TestCase):
    """The microsite's pages in the web console's look (owner 2026-12-11: layout A, the console's twin)."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        real, site.manual_html = site.manual_html, lambda ref: "<h1>Manual</h1>"
        try:
            site.render_pages(cls.tmp.name, "main", "v9.8.7")
        finally:
            site.manual_html = real

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def page(self, folder=""):
        return Path(os.path.join(self.tmp.name, folder, "index.html")).read_text(encoding="utf-8")

    def test_every_page_has_the_whole_menu(self):
        for _, folder, _ in site.PAGES:
            html = self.page(folder)
            root = "../" if folder else ""
            for f in ("", "install/", "setup/", "check/", "manual/", "space/", "credits/", "#editions"):
                self.assertIn(f'href="{root}{f}"', html, (folder, f))
            for _, url in site.EXTERNAL_NAV:
                self.assertIn(f'href="{url}"', html)
            self.assertEqual(html.count('class="here"'), 1, folder)

    def test_console_look(self):
        # The console's own style.css, copied next to the pages, comes before the site's additions.
        html = self.page("install")
        self.assertLess(html.index('href="../console.css"'), html.index('href="../site.css"'))
        self.assertEqual(Path(os.path.join(self.tmp.name, "console.css")).read_bytes(),
                         Path(os.path.join(site.REPO_ROOT, "data", "www", "style.css")).read_bytes())
        self.assertIn('id="ham"', html)
        self.assertIn('id="theme"', html)
        self.assertIn("v9.8.7", html)  # the release chip
        self.assertIn('<a href="../">Home</a> / Install on a CYD', html)  # where you are

    def test_credits_page_lists_the_notices(self):
        # The console's Credits page links here (data/www/app.js SITE_BASE + "credits/"): every row of the notices.
        page = self.page("credits")
        self.assertNotIn("{{", page)
        with open(os.path.join(site.REPO_ROOT, "THIRD_PARTY_NOTICES.md"), encoding="utf-8") as f:
            rows = [r for kind in site.about_credits.rows_by_kind(f.read()) for r in kind]
        self.assertGreater(len(rows), 5)
        for name, licence, holder in rows:
            self.assertIn(f"<td>{site.html.escape(name)}</td><td>{site.html.escape(licence)}</td>"
                          f"<td>{site.html.escape(holder)}</td>", page)
        self.assertIn("Bharath M. Palavalli (VU3GLJ)", page)
        self.assertEqual(page.count("<table>"), 3)

    def test_credits_tables_escape_the_notices(self):
        notices = ("## In the firmware\n\n| Component | Licence | Copyright |\n|---|---|---|\n"
                   "| Foo <b> | MIT | © A & B |\n")
        html = "".join(site.credits_tables(notices))
        self.assertIn("<td>Foo &lt;b&gt;</td><td>MIT</td><td>© A &amp; B</td>", html)
        self.assertNotIn("<b>", html)

    def test_nothing_of_the_old_site_lost(self):
        html = self.page()
        for link in ("THIRD_PARTY_NOTICES.md", 'href="licenses/"', "https://quixotic.bharathpalavalli.com/",
                     "posts/20260525174115-qrpickle/", 'id="editions"', 'src="tour.gif"'):
            self.assertIn(link, html)
        self.assertNotIn("{{", html)

if __name__ == "__main__":
    unittest.main()
