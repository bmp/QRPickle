#!/usr/bin/env python3
"""Tests for scripts/gen_editions.py. Run: python3 -m unittest scripts/test_gen_editions.py"""
import copy
import os
import sys
import tempfile
import shutil
import subprocess
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_editions  # noqa: E402
import gen_features  # noqa: E402

BASE = {
    "edition": [
        {"id": "lite", "name": "Lite", "purpose": "small"},
        {"id": "standard", "name": "Standard", "purpose": "most", "default": True},
        {"id": "full", "name": "Full", "purpose": "all"},
    ],
    "option": [
        {"id": "PSK", "name": "PSK", "editions": ["standard", "full"]},
        {"id": "GPS", "name": "GPS", "editions": ["full"]},
    ],
}


class Validate(unittest.TestCase):
    def test_base_is_valid(self):
        self.assertEqual(gen_editions.validate(BASE), [])

    def test_repository_source_is_valid_and_current(self):
        self.assertEqual(gen_editions.validate(gen_features.load()), [])
        self.assertEqual(gen_editions.run(check=True), [])

    def bad(self, change):
        d = copy.deepcopy(BASE)
        change(d)
        return gen_editions.validate(d)

    def test_one_default(self):
        self.assertTrue(self.bad(lambda d: d["edition"][0].update(default=True)))
        self.assertTrue(self.bad(lambda d: d["edition"][1].pop("default")))

    def test_unknown_edition(self):
        self.assertTrue(self.bad(lambda d: d["option"][0]["editions"].append("pro")))

    def test_ids(self):
        self.assertTrue(self.bad(lambda d: d["option"][0].update(id="psk")))
        self.assertTrue(self.bad(lambda d: d["edition"][0].update(id="Lite")))
        self.assertTrue(self.bad(lambda d: d["option"].append(dict(d["option"][0]))))
        self.assertTrue(self.bad(lambda d: d["edition"].append(dict(d["edition"][0], default=False))))

    def test_taken_ids_lists_and_lines(self):
        self.assertTrue(self.bad(lambda d: d["option"][0].update(editions="full")))
        self.assertTrue(self.bad(lambda d: d["edition"][0].update(purpose="two\nlines")))

    def test_control_characters(self):
        # A carriage return would end the ini comment line it is written into (editions_gen.ini).
        self.assertTrue(self.bad(lambda d: d["edition"][0].update(purpose="small\rupload_command = x")))
        self.assertTrue(self.bad(lambda d: d["edition"][0].update(name="Li\tte")))

    def test_needs(self):
        # An option that needs another is built only where that one is (APRS messages need APRS).
        def needs(d, lst):
            d["option"][1]["needs"] = lst
        self.assertFalse(self.bad(lambda d: needs(d, ["PSK"])))  # GPS (full) needs PSK (standard, full): fine
        self.assertTrue(self.bad(lambda d: (needs(d, ["PSK"]), d["option"][1]["editions"].append("lite"))))
        self.assertTrue(self.bad(lambda d: needs(d, ["NOPE"])))
        self.assertTrue(self.bad(lambda d: needs(d, "PSK")))

    def test_missing_keys(self):
        self.assertTrue(self.bad(lambda d: d["option"][0].pop("editions")))
        self.assertTrue(self.bad(lambda d: d["edition"][2].pop("purpose")))


class Generate(unittest.TestCase):
    def test_ini_builds_every_edition(self):
        ini = gen_editions.ini(BASE)
        for e in ("lite", "standard", "full"):
            self.assertIn(f"[env:qrpickle-{e}]", ini)
            self.assertIn(f"-DQRP_EDITION_{e.upper()}", ini)

    def test_header_flags_per_edition(self):
        h = gen_editions.header(BASE)
        lite = h.split("#if defined(QRP_EDITION_LITE)\n")[1].split("#elif")[0]
        full = h.split("#elif defined(QRP_EDITION_FULL)")[1].split("#else")[0]
        std = h.split("#else  // Standard (default)")[1].split("\n#endif\n\n#define QRP_HAS")[0]
        self.assertIn("QRP_FEAT_PSK 0", lite)
        self.assertIn("QRP_FEAT_GPS 0", lite)
        self.assertIn("QRP_FEAT_PSK 1", std)
        self.assertIn("QRP_FEAT_GPS 0", std)
        self.assertIn("QRP_FEAT_GPS 1", full)
        self.assertIn('{"gps", QRP_HAS(GPS) != 0},', h)
        self.assertIn("more than one QRP_EDITION_* is set", h)

    def test_default_edition_id_for_every_build(self):
        self.assertIn('#define QRP_DEFAULT_EDITION_ID "standard"', gen_editions.header(BASE))

    def test_every_option_in_every_branch(self):
        h = gen_editions.header(BASE)
        for o in BASE["option"]:
            self.assertEqual(h.count(f"#define QRP_FEAT_{o['id']} "), len(BASE["edition"]))

    def test_a_build_flag_overrides_an_option(self):
        """-DQRP_FEAT_<ID>=0|1 wins over the edition (one build per feature measures its cost; an all-off build
        checks that every feature can be left out)."""
        cc = shutil.which("cpp") or shutil.which("gcc")
        if not cc:
            self.skipTest("no C preprocessor")
        with tempfile.TemporaryDirectory() as t:
            path = os.path.join(t, "edition_gen.h")
            with open(path, "w") as f:
                f.write(gen_editions.header(BASE) + "\nGPS=QRP_HAS(GPS) PSK=QRP_HAS(PSK)\n")
            args = [cc, "-E", "-P", "-x", "c++"] if cc.endswith("gcc") else [cc, "-P", "-x", "c++"]

            def run(*flags):
                return subprocess.run(args + list(flags) + [path], capture_output=True, text=True, check=True).stdout

            self.assertIn("GPS=(1) PSK=(1)", run("-DQRP_EDITION_FULL"))
            self.assertIn("GPS=(0) PSK=(1)", run("-DQRP_EDITION_FULL", "-DQRP_FEAT_GPS=0"))
            self.assertIn("GPS=(1) PSK=(0)", run("-DQRP_EDITION_LITE", "-DQRP_FEAT_GPS=1"))

    def test_default_only(self):
        d = {"edition": [BASE["edition"][1]], "option": [dict(BASE["option"][0], editions=["standard"])]}
        self.assertEqual(gen_editions.validate(d), [])
        h = gen_editions.header(d)
        self.assertNotIn("#if defined", h)
        self.assertNotIn("#elif", h)
        self.assertNotIn("#else", h)
        self.assertIn("QRP_FEAT_PSK 1", h)
        self.assertIn("[env:qrpickle-standard]", gen_editions.ini(d))


class Source(unittest.TestCase):
    def problems(self, code, top="src"):
        with tempfile.TemporaryDirectory() as root:
            os.makedirs(os.path.join(root, top))
            with open(os.path.join(root, top, "a.cpp"), "w") as f:
                f.write(code)
            return gen_editions.source_problems(root, BASE)

    def test_known_option(self):
        self.assertEqual(self.problems("#if QRP_HAS(PSK)\n#endif\n"), [])

    def test_misspelt_option(self):
        self.assertEqual(len(self.problems("#if QRP_HAS(PKS)\n#endif\n")), 1)

    def test_feat_macro_used_directly(self):
        self.assertEqual(len(self.problems("#ifdef QRP_FEAT_PSK\n#endif\n")), 1)

    def test_an_override_like_a_build_flag(self):
        # A test leaves an option out the way -DQRP_FEAT_<ID>=0 does; the id must exist. Only in test/: in src/ a
        # stray define would silently override the edition.
        self.assertEqual(self.problems("#define QRP_FEAT_PSK 0\n", "test"), [])
        self.assertEqual(len(self.problems("#define QRP_FEAT_PKS 0\n", "test")), 1)
        self.assertEqual(len(self.problems("#define QRP_FEAT_PSK 0\n")), 1)

    def test_repository_code(self):
        self.assertEqual(gen_editions.source_problems(gen_editions.ROOT, gen_features.load()), [])


if __name__ == "__main__":
    unittest.main()
