#!/usr/bin/env python3
"""Tests for scripts/gen_editions.py. Run: python3 -m unittest scripts/test_gen_editions.py"""
import copy
import os
import sys
import tempfile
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
        self.assertTrue(self.bad(lambda d: d["edition"][0].update(id="debug")))
        self.assertTrue(self.bad(lambda d: d["option"][0].update(editions="full")))
        self.assertTrue(self.bad(lambda d: d["edition"][0].update(purpose="two\nlines")))

    def test_missing_keys(self):
        self.assertTrue(self.bad(lambda d: d["option"][0].pop("editions")))
        self.assertTrue(self.bad(lambda d: d["edition"][2].pop("purpose")))


class Generate(unittest.TestCase):
    def test_ini_builds_the_others_only(self):
        ini = gen_editions.ini(BASE)
        self.assertIn("[env:cyd-lite]", ini)
        self.assertIn("[env:cyd-full]", ini)
        self.assertNotIn("[env:cyd-standard]", ini)
        self.assertIn("-DQRP_EDITION_FULL", ini)

    def test_header_flags_per_edition(self):
        h = gen_editions.header(BASE)
        lite = h.split("#if defined(QRP_EDITION_LITE)\n")[1].split("#elif")[0]
        full = h.split("#elif defined(QRP_EDITION_FULL)")[1].split("#else")[0]
        std = h.split("#else  // Standard (default)")[1].split("#endif")[0]
        self.assertIn("QRP_FEAT_PSK 0", lite)
        self.assertIn("QRP_FEAT_GPS 0", lite)
        self.assertIn("QRP_FEAT_PSK 1", std)
        self.assertIn("QRP_FEAT_GPS 0", std)
        self.assertIn("QRP_FEAT_GPS 1", full)
        self.assertIn('{"gps", QRP_HAS(GPS) != 0},', h)
        self.assertIn("more than one QRP_EDITION_* is set", h)

    def test_every_option_in_every_branch(self):
        h = gen_editions.header(BASE)
        for o in BASE["option"]:
            self.assertEqual(h.count(f"#define QRP_FEAT_{o['id']} "), len(BASE["edition"]))

    def test_default_only(self):
        d = {"edition": [BASE["edition"][1]], "option": [dict(BASE["option"][0], editions=["standard"])]}
        self.assertEqual(gen_editions.validate(d), [])
        h = gen_editions.header(d)
        self.assertNotIn("#if defined", h)
        self.assertNotIn("#endif", h)
        self.assertIn("QRP_FEAT_PSK 1", h)
        self.assertNotIn("[env:", gen_editions.ini(d))


class Source(unittest.TestCase):
    def problems(self, code):
        with tempfile.TemporaryDirectory() as root:
            os.makedirs(os.path.join(root, "src"))
            with open(os.path.join(root, "src", "a.cpp"), "w") as f:
                f.write(code)
            return gen_editions.source_problems(root, BASE)

    def test_known_option(self):
        self.assertEqual(self.problems("#if QRP_HAS(PSK)\n#endif\n"), [])

    def test_misspelt_option(self):
        self.assertEqual(len(self.problems("#if QRP_HAS(PKS)\n#endif\n")), 1)

    def test_feat_macro_used_directly(self):
        self.assertEqual(len(self.problems("#ifdef QRP_FEAT_PSK\n#endif\n")), 1)

    def test_repository_code(self):
        self.assertEqual(gen_editions.source_problems(gen_editions.ROOT, gen_features.load()), [])


if __name__ == "__main__":
    unittest.main()
