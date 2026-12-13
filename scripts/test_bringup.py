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

    def test_rails_split_at_30(self):
        self.assertEqual(db.hole_group("TP1"), "TP-L")
        self.assertEqual(db.hole_group("TP29"), "TP-L")
        self.assertEqual(db.hole_group("TP31"), "TP-R")
        self.assertEqual(db.hole_group("BN59"), "BN-R")

    def test_rail_holes_come_in_fives(self):
        """The owner's board: no rail hole at 30 or at any multiple of 6, none past 59."""
        for bad in ("TP6", "TN12", "BP24", "BN30", "TP36", "BN48", "TP60"):
            with self.assertRaises(db.BringupError, msg=bad):
                db.hole_group(bad)
        for good in ("TP1", "TP5", "TP7", "TN11", "BP31", "BN59"):
            db.hole_group(good)
        self.assertEqual(db.hole_group("A60"), "S60L")  # the main rows go to 60

    def test_rows_a_to_e_are_next_to_the_top_rails(self):
        self.assertLess(db.hole_xy("E10")[1], db.hole_xy("F10")[1])
        self.assertLess(db.hole_xy("TN10")[1], db.hole_xy("A10")[1])
        self.assertLess(db.hole_xy("J10")[1], db.hole_xy("BP10")[1])

    def test_off_board(self):
        for bad in ("K10", "A0", "A61", "TP61", "XP3", "C"):
            with self.assertRaises(db.BringupError):
                db.hole_group(bad)


class Check(unittest.TestCase):
    def setUp(self):
        self.design, self.bring = load()

    def errors(self, step):
        return db.check(step, self.design, self.bring["variants"])

    def step(self, name):
        return copy.deepcopy(db.state(self.bring, name))

    def test_real_layout_passes(self):
        self.assertEqual(db.all_errors(self.design, self.bring), [])

    def test_5v_rail_onto_3v3_fails(self):
        step = self.step("b1-4-ina")
        step["wires"].append({"from": "TP5", "to": "BP40", "bench": "mistake"})
        self.assertTrue(any("different nets" in e for e in self.errors(step)))

    def test_two_nets_in_one_strip_fails(self):
        step = self.step("b1-4-ina")
        for w in step["wires"]:
            if w["from"] == "INA.SCL":
                w["to"] = "G46"  # the SDA strip
        self.assertTrue(any("different nets" in e for e in self.errors(step)))

    def test_rail_split_not_bridged_fails(self):
        step = self.step("b1-4-ina")
        for w in step["wires"]:
            if w["from"] == "INA.VCC":
                w["to"] = "BP20"  # left half: not joined to CN1's 3.3 V in BP52
        self.assertTrue(any("not connected" in e for e in self.errors(step)))

    def test_wire_needs_cable_or_bench_reason(self):
        step = self.step("b1-2-switch")
        step["wires"].append({"from": "TN10", "to": "TN11"})
        self.assertTrue(any("cable or a bench reason" in e for e in self.errors(step)))

    def test_unknown_cable_and_pin_fail(self):
        step = self.step("b1-2-switch")
        step["wires"].append({"from": "D1.K", "to": "TP13", "cable": "NOPE"})
        step["wires"].append({"from": "D1.X", "to": "TP14", "cable": "WD1"})
        errs = self.errors(step)
        self.assertTrue(any("unknown cable NOPE" in e for e in errs))
        self.assertTrue(any("D1.X" in e for e in errs))

    def test_filter_bypass_needs_the_variant(self):
        step = self.step("b1-2-switch")
        step["variants"] = []
        self.assertTrue(any("different nets" in e for e in self.errors(step)))

    def test_p5_vin_only_on_5v(self):
        step = self.step("b1-3-cyd")
        for w in step["wires"]:
            if w["from"] == "CYD.P5.VIN":
                w["to"] = "TN29"
        self.assertTrue(any("different nets" in e for e in self.errors(step)))


class Outputs(unittest.TestCase):
    def setUp(self):
        self.design, self.bring = load()

    def test_steps_build_on_each_other(self):
        st = db.state(self.bring, "b3-rtc")
        self.assertEqual(st["new_modules"], ["RTC"])
        for mid in ("BAT", "CHG", "SW1", "D1", "CYD", "INA", "BME", "GPS"):
            self.assertIn(mid, st["modules"])  # everything still on the bench is drawn

    def test_a_step_removes_an_earlier_wire(self):
        """1.5 puts the INA219 adapter between J1's halves: the direct + wire leaves the bench."""
        pairs = {(w["from"], w["to"]) for w in db.state(self.bring, "b1-4-ina")["wires"]}
        self.assertNotIn(("BAT.+", "CHG.BAT+"), pairs)
        self.assertIn(("BAT.+", "INA.VIN+"), pairs)
        self.assertIn(("INA.VIN-", "CHG.BAT+"), pairs)
        before = {(w["from"], w["to"]) for w in db.state(self.bring, "b1-3-cyd")["wires"]}
        self.assertIn(("BAT.+", "CHG.BAT+"), before)

    def test_removing_a_wire_not_there_fails(self):
        bring = dict(self.bring, steps=dict(self.bring["steps"]))
        bring["steps"]["b1-4-ina"] = dict(bring["steps"]["b1-4-ina"], removes={"wires": [{"from": "X.1", "to": "Y.2"}]})
        with self.assertRaises(db.BringupError):
            db.state(bring, "b1-4-ina")

    def test_a_step_alone_is_not_carried(self):
        """0.4's measuring pins (A5, A10) come out again: page 1 doesn't show them."""
        self.assertTrue(self.bring["steps"]["b0-4-p5"].get("alone"))
        ends = {e for w in db.state(self.bring, "b1-3-cyd")["wires"] for e in (w["from"], w["to"])}
        self.assertNotIn("A5", ends)
        self.assertEqual(db.state(self.bring, "b1-3-cyd")["new_modules"], ["CYD"])

    def test_every_picture_has_a_legend_naming_its_parts(self):
        for name in self.bring["steps"]:
            st = db.state(self.bring, name)
            svg = db.render_svg(name, st, self.design, self.bring)
            self.assertTrue(svg.startswith("<svg"), name)
            self.assertIn(">Legend<", svg, name)
            for mid in st["modules"]:
                self.assertIn(self.design.modules[mid]["title"], svg, f"{name}: {mid} not in the legend")
            md = db.wiring_md(name, st, self.design, self.bring)
            self.assertIn(st["title"], md)
        for name, fig in self.bring["figures"].items():
            svg = db.render_figure(name, fig, self.design, self.bring)
            self.assertIn(">Legend<", svg, name)

    def test_hole_to_hole_wires_take_their_strips_net(self):
        st = db.state(self.bring, "b2-1-gps-power")
        bridge = {"from": "TP25", "to": "J25", "bench": "test"}  # a link out of the 5 V rail
        self.assertEqual(db.wire_net(bridge, st["wires"], self.design, {}), "BUS5V")  # 5 V, not GND
        link = next(w for w in st["wires"] if (w["from"], w["to"]) == ("TN16", "BN32"))
        self.assertEqual(db.wire_net(link, st["wires"], self.design, {}), "GND")

    def test_unwired_pins_listed(self):
        st = db.state(self.bring, "b1-3-cyd")
        self.assertIn("CYD.P5.TX", db.wiring_md("b1-3-cyd", st, self.design, self.bring))

    def test_schematics_grey_what_is_not_on_the_bench(self):
        st = db.state(self.bring, "b1-2-switch")
        sheets = db.schematics(st, self.design)
        self.assertEqual(set(sheets), {"power"})  # no signal cable on the bench yet
        self.assertIn("not on the bench yet", sheets["power"])
        self.assertIn("bench: J2 straight to SW1", sheets["power"])


class GuidePages(unittest.TestCase):
    """The hand-written pages repeat hole names and link the pictures: they must match bringup.yaml."""

    def test_holes_and_links_match(self):
        import re
        design, bring = load()
        cables = set(design.cables)  # J1, J2 ... are plugs, not holes J1, J2
        holes = {e for st in bring["steps"].values() for w in (st.get("adds") or {}).get("wires") or []
                 for e in (w["from"], w["to"]) if db.is_hole(e)}
        holes |= {h for st in bring["steps"].values() for h in (st.get("adds") or {}).get("probes") or []}
        pages = os.path.join(HW, "bringup")
        for name in sorted(f for f in os.listdir(pages) if f.endswith(".md")):
            with open(os.path.join(pages, name), encoding="utf-8") as f:
                text = f.read()
            for h in re.findall(r"\*\*((?:TP|TN|BP|BN|[A-J])\d+)\*\*", text):
                if h in cables:
                    continue
                self.assertIn(h, holes, f"{name}: hole {h} isn't wired in bringup.yaml")
            for link in re.findall(r"\]\(([^)#]+)\)", text):
                if "://" not in link:
                    self.assertTrue(os.path.exists(os.path.join(pages, link)), f"{name}: broken link {link}")

    def test_every_hole_named_exists_on_the_board(self):
        """Measuring holes in the text (TP23, E45 ..) aren't in bringup.yaml: they must still exist."""
        import re
        pages = os.path.join(HW, "bringup")
        for name in sorted(f for f in os.listdir(pages) if f.endswith(".md")):
            with open(os.path.join(pages, name), encoding="utf-8") as f:
                text = f.read()
            for h in re.findall(r"\b(?:TP|TN|BP|BN)\d+\b|\b[A-J]\d\d\b", text):
                self.assertTrue(db.is_hole(h), f"{name}: {h} is not a hole on the owner's board")

    def test_every_part_and_step_has_a_photo_listed(self):
        """Each page starts with the photos it needs: one for every part it adds (or an earlier page
        listed) and one of every finished step after the first, so the drawings can be replaced."""
        import re
        _, bring = load()
        pages = os.path.join(HW, "bringup")
        listed = {}
        for name in sorted(f for f in os.listdir(pages) if re.match(r"\d\d-.*\.md$", f)):
            with open(os.path.join(pages, name), encoding="utf-8") as f:
                text = f.read()
            self.assertIn("## Photos needed", text, name)
            section = text.split("## Photos needed", 1)[1].split("\n## ", 1)[0]
            listed[name] = set(re.findall(r"`([A-Za-z0-9-]+)\.jpg`", section))
        seen = set()
        for page in sorted(listed):
            seen |= {f.split("-")[0] for f in listed[page]} | listed[page]
            for step, st in bring["steps"].items():
                if st.get("page") != page:
                    continue
                for mid in (st.get("adds") or {}).get("modules") or []:
                    self.assertTrue(mid in seen or any(mid in f.split("-") for f in seen),
                                    f"{page}: no photo listed for {mid}")
                if step not in ("b0-board", "b1-1-charger"):
                    self.assertIn(step, listed[page], f"{page}: no photo of the finished step {step}")


if __name__ == "__main__":
    unittest.main()
