"""Tests for scripts/hw/draw_bringup.py: the breadboard model and the checks against station.yaml.

    python3 -m unittest scripts/test_bringup.py
"""
import copy
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "hw"))
import draw_bringup as db  # noqa: E402
import hwlib  # noqa: E402

HW = os.path.join(HERE, "..", "hardware", "v0.4")


def load():
    design = hwlib.load(os.path.join(HW, "station.yaml"))
    bring = hwlib.read_yaml(os.path.join(HW, "bringup.yaml"))
    return design, bring


class HoleGroup(unittest.TestCase):
    def test_strips(self):
        self.assertEqual(db.hole_group("C10"), "S10L")
        self.assertEqual(db.hole_group("A10"), "S10L")
        self.assertEqual(db.hole_group("E10"), "S10L")
        self.assertEqual(db.hole_group("F10"), "S10U")
        self.assertEqual(db.hole_group("J60"), "S60U")

    def test_rails_split_after_30(self):
        self.assertEqual(db.hole_group("TP1"), "TP-L")
        self.assertEqual(db.hole_group("TP30"), "TP-L")
        self.assertEqual(db.hole_group("TP31"), "TP-R")
        self.assertEqual(db.hole_group("BN45"), "BN-R")

    def test_off_board(self):
        for bad in ("K10", "A0", "A61", "TP61", "XP3", "C"):
            with self.assertRaises(db.BringupError):
                db.hole_group(bad)


class Check(unittest.TestCase):
    def setUp(self):
        self.design, self.bring = load()

    def errors(self, step):
        return db.check(step, self.design, self.bring["variants"])

    def test_real_layout_passes(self):
        for name, step in self.bring["steps"].items():
            self.assertEqual(self.errors(step), [], name)

    def test_5v_rail_onto_3v3_fails(self):
        step = copy.deepcopy(self.bring["steps"]["b1-4-ina"])
        step["wires"].append({"from": "TP5", "to": "BP40", "bench": "mistake"})
        self.assertTrue(any("different nets" in e for e in self.errors(step)))

    def test_two_nets_in_one_strip_fails(self):
        step = copy.deepcopy(self.bring["steps"]["b1-4-ina"])
        for w in step["wires"]:
            if w["from"] == "INA.SCL":
                w["to"] = "D46"  # the SDA strip
        self.assertTrue(any("different nets" in e for e in self.errors(step)))

    def test_rail_split_not_bridged_fails(self):
        step = copy.deepcopy(self.bring["steps"]["b1-4-ina"])
        for w in step["wires"]:
            if w["from"] == "INA.VCC":
                w["to"] = "BP20"  # left half: not joined to CN1's 3.3 V in BP52
        self.assertTrue(any("not connected" in e for e in self.errors(step)))

    def test_wire_needs_cable_or_bench_reason(self):
        step = copy.deepcopy(self.bring["steps"]["b1-2-switch"])
        step["wires"].append({"from": "TN10", "to": "TN11"})
        self.assertTrue(any("cable or a bench reason" in e for e in self.errors(step)))

    def test_unknown_cable_and_pin_fail(self):
        step = copy.deepcopy(self.bring["steps"]["b1-2-switch"])
        step["wires"].append({"from": "D1.K", "to": "TP12", "cable": "NOPE"})
        step["wires"].append({"from": "D1.X", "to": "TP13", "cable": "WD1"})
        errs = self.errors(step)
        self.assertTrue(any("unknown cable NOPE" in e for e in errs))
        self.assertTrue(any("D1.X" in e for e in errs))

    def test_filter_bypass_needs_the_variant(self):
        step = copy.deepcopy(self.bring["steps"]["b1-2-switch"])
        step["variants"] = []
        self.assertTrue(any("different nets" in e for e in self.errors(step)))

    def test_p1_vin_only_on_5v(self):
        step = copy.deepcopy(self.bring["steps"]["b1-3-cyd"])
        for w in step["wires"]:
            if w["from"] == "CYD.P1.VIN":
                w["to"] = "TN29"
        self.assertTrue(any("different nets" in e for e in self.errors(step)))


class Outputs(unittest.TestCase):
    def test_render_and_table(self):
        design, bring = load()
        for name, step in bring["steps"].items():
            svg = db.render_svg(name, step, design, bring)
            self.assertTrue(svg.startswith("<svg"), name)
            md = db.wiring_md(name, step, design, bring)
            self.assertIn(step["title"], md)
        md = db.wiring_md("b1-3-cyd", bring["steps"]["b1-3-cyd"], design, bring)
        self.assertIn("CYD.P1.TX", md)  # listed as not connected


class GuidePages(unittest.TestCase):
    """The hand-written pages repeat hole names and link the pictures: they must match bringup.yaml."""

    def test_holes_and_links_match(self):
        import re
        _, bring = load()
        holes = {e for st in bring["steps"].values() for w in st.get("wires") or []
                 for e in (w["from"], w["to"]) if db.is_hole(e)}
        pages = os.path.join(HW, "bringup")
        for name in sorted(os.listdir(pages)):
            text = open(os.path.join(pages, name), encoding="utf-8").read()
            for h in re.findall(r"\*\*((?:TP|TN|BP|BN|[A-J])\d+)\*\*", text):
                self.assertIn(h, holes, f"{name}: hole {h} isn't wired in bringup.yaml")
            for link in re.findall(r"\]\(([^)#]+)\)", text):
                if "://" not in link:
                    self.assertTrue(os.path.exists(os.path.join(pages, link)), f"{name}: broken link {link}")


if __name__ == "__main__":
    unittest.main()
