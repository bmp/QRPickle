#!/usr/bin/env python3
"""Tests for scripts/check_board_report.py. Run: python3 -I scripts/test_check_board_report.py"""

import json
import os
import re
import subprocess
import sys
import unittest
from urllib.parse import parse_qs, urlparse

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_board_report as c  # noqa: E402

ROOT = c.ROOT
FORM = os.path.join(ROOT, ".github", "ISSUE_TEMPLATE", "board_report.yml")

# Issue #30 exactly as GitHub stored it (the form before v0.3.3).
ISSUE_30 = """### Number printed on the back

ESP322432So32

### What works

picture, colours, touch, backlight, led

### Notes and photo

i dont have sensor presently, may next week i will get and respond, rest working fine

### Firmware version (filled in by the board)

v0.3.2

### Board QRPickle used (filled in)

2432S032R

### Screen ID answers (filled in)

000000-000000-000000

### How the board was chosen (filled in)

chosen

### Touch probes (filled in)

-1.-1.-1"""

GOOD = {
    c.BACK: "ESP32-2432S032",
    c.TOUCH_TYPE: "resistive",
    "Picture": "works", "Colours": "works", "Right way up": "doesn't work", "Touch": "works",
    "Backlight": "works", "LED": "not tried", "Sensor": "not tried",
    "GPS": "not tried", "Battery": "not tried", "RTC": "not tried", "SD card": "not tried",
    "Notes and photo": "upside down",
    c.FW: "v0.3.3", c.BOARD: "2432S032R", c.IDS: "000000-000000-000000", c.DECISION: "chosen", c.PROBES: "-1.-1.-1",
}


def body(fields):
    """The issue body as GitHub writes it for an issue form: ### label, blank line, answer."""
    return "\n\n".join(f"### {k}\n\n{v if v != '' else c.NO_RESPONSE}" for k, v in fields.items())


def form_labels():
    with open(FORM, encoding="utf-8") as f:
        return [m.strip().strip('"') for m in re.findall(r"^\s+label:\s*(.+)$", f.read(), flags=re.M)]


def form_fields():
    """[(id, label)] of the form's fields, in order (markdown blocks have no id)."""
    with open(FORM, encoding="utf-8") as f:
        blocks = re.split(r"^  - type: ", f.read(), flags=re.M)[1:]
    out = []
    for b in blocks:
        fid = re.search(r"^    id: *(\S+)", b, flags=re.M)
        label = re.search(r"^      label: *(.+)$", b, flags=re.M)
        if fid and label:
            out.append((fid.group(1), label.group(1).strip().strip('"')))
    return out


def link_from_page(user, touch_cal=None):
    """The link data/www/board_report.js builds (web console and Set up over USB), or the QR link."""
    js = ("const r = require(process.argv[1]); const a = r.autoFromBoard(JSON.parse(process.argv[2])); "
          "const u = JSON.parse(process.argv[3]); console.log(u ? r.reportUrl(a, u) : r.qrUrl(a));")
    board = {"id": "2432S032R", "fw": "v0.3.3", "rddid": "000000", "rdid4": "000000", "rdid4_indexed": "000000",
             "decision_code": "chosen", "probes": {}}
    if touch_cal is not None:
        board["touch_cal"] = touch_cal
    out = subprocess.run(["node", "-e", js, os.path.join(ROOT, "data", "www", "board_report.js"), json.dumps(board),
                          json.dumps(user)], capture_output=True, text=True, check=True)
    return out.stdout.strip()


def body_from_link(url):
    """What GitHub stores when the form is opened from url and submitted unchanged."""
    q = {k: v[0] for k, v in parse_qs(urlparse(url).query, keep_blank_values=True).items()}
    return body({label: q.get(fid, "") for fid, label in form_fields()})


class CheckBoardReport(unittest.TestCase):
    def test_labels_match_the_form(self):
        labels = form_labels()
        for label in [c.BACK, c.TOUCH_TYPE, *c.WORKS, c.FW, c.BOARD, c.IDS, c.DECISION, c.PROBES]:
            self.assertIn(label, labels, f"'{label}' is not a label in board_report.yml")

    def test_complete_report_passes(self):
        self.assertEqual(c.check(body(GOOD)), (True, []))

    def test_answers_tolerate_case_spaces_and_apostrophes(self):
        f = dict(GOOD, **{"Picture": "  Works ", "Colours": "Doesn’t  work", "Touch": "doesnt work",
                          "LED": "NOT TRIED", c.TOUCH_TYPE: "Don’t know"})
        self.assertEqual(c.check(body(f)), (True, []))

    def test_vague_answers_are_rejected(self):
        for bad in ["yes", "ok", "fine", "works mostly", "y", "✓", "no"]:
            ok, problems = c.check(body(dict(GOOD, Touch=bad)))
            self.assertTrue(ok)
            self.assertEqual(len(problems), 1, bad)
            self.assertIn("**Touch**", problems[0])
            self.assertIn("works, doesn't work, not tried", problems[0])

    def test_not_fitted_only_for_the_fittable_parts(self):
        for label in ["Sensor", "GPS", "Battery", "RTC", "SD card"]:
            self.assertEqual(c.check(body(dict(GOOD, **{label: "Not fitted"}))), (True, []), label)
            _, problems = c.check(body(dict(GOOD, **{label: "none"})))
            self.assertIn("not fitted", problems[0], "the list of answers names not fitted")
        _, problems = c.check(body(dict(GOOD, Touch="not fitted")))
        self.assertEqual(len(problems), 1)
        self.assertIn("**Touch**", problems[0])

    def test_touch_type_must_be_exact(self):
        for bad in ["R", "resistive?", "touch", "capacitve"]:
            _, problems = c.check(body(dict(GOOD, **{c.TOUCH_TYPE: bad})))
            self.assertEqual(len(problems), 1, bad)
            self.assertIn("**Touch type**", problems[0])

    def test_every_missing_answer_is_named(self):
        f = {k: ("" if k in (c.TOUCH_TYPE, *c.WORKS) else v) for k, v in GOOD.items()}
        _, problems = c.check(body(f))
        self.assertEqual(len(problems), 1 + len(c.WORKS))
        for label in [c.TOUCH_TYPE, *c.WORKS]:
            self.assertTrue(any(p.startswith(f"**{label}**: missing") for p in problems), label)

    def test_number_on_the_back_needed(self):
        for bad in ["", "abc", "?"]:
            _, problems = c.check(body(dict(GOOD, **{c.BACK: bad})))
            self.assertEqual(len(problems), 1, bad)

    def test_filled_in_facts_keep_their_format(self):
        cases = {
            c.FW: ["0.3.2", "latest", "v0.3"],
            c.BOARD: ["2432S032", "ESP32-2432S032R", "my board"],
            c.IDS: ["000000", "000000-000000", "GGGGGG-000000-000000", "0"],
            c.DECISION: ["auto", "Chosen by me"],
            c.PROBES: ["-1,-1,-1", "0.2.1", "none"],
        }
        for label, bads in cases.items():
            for bad in bads:
                _, problems = c.check(body(dict(GOOD, **{label: bad})))
                self.assertEqual(len(problems), 1, f"{label}={bad}")
                self.assertIn("don't change", problems[0])

    def test_filled_in_facts_accept_what_boards_send(self):
        for ids, probes, dec, fw in [("8181B3-FFFFFF-000000", "0.1.-1", "detected", "v0.3.2"),
                                     ("-------858552-000000",  # RDDID not read (------), then two IDs
                                      "93.-1.0", "ambiguous", "v0.3.3-rc1")]:
            f = dict(GOOD, **{c.IDS: ids, c.PROBES: probes, c.DECISION: dec, c.FW: fw})
            self.assertEqual(c.check(body(f)), (True, []), ids)
        for bid in c.board_ids():
            self.assertEqual(c.check(body(dict(GOOD, **{c.BOARD: bid}))), (True, []), bid)

    def test_touch_calibration_fact(self):
        # v0.3.3: web console and USB reports carry it; QR links and older firmware leave it empty.
        for ok in ["board", "none", "3800.300.200.3790.1", "-12.4000.250.3900.0", ""]:
            self.assertEqual(c.check(body(dict(GOOD, **{c.CAL: ok}))), (True, []), ok)
        self.assertEqual(c.check(body(GOOD)), (True, []), "a report without the field")
        for bad in ["3800,300,200,3790", "x", "1.2.3.4.2", "1.2.3.4"]:
            _, problems = c.check(body(dict(GOOD, **{c.CAL: bad})))
            self.assertEqual(len(problems), 1, bad)
            self.assertIn("don't change", problems[0])

    def test_sensor_found_fact(self):
        for ok in ["bme280-76", "bme280-77", "none", ""]:
            self.assertEqual(c.check(body(dict(GOOD, **{c.SENSOR_FOUND: ok}))), (True, []), ok)
        for bad in ["bme280", "BME280 76", "yes"]:
            _, problems = c.check(body(dict(GOOD, **{c.SENSOR_FOUND: bad})))
            self.assertEqual(len(problems), 1, bad)
            self.assertIn("don't change", problems[0])

    def test_addon_found_facts(self):
        good = {c.GPS_FOUND: "fix", c.BATTERY_FOUND: "ina219-40", c.RTC_FOUND: "ds3231-68", c.SD_FOUND: "noslot"}
        self.assertEqual(c.check(body(dict(GOOD, **good))), (True, []))
        for label in good:
            self.assertEqual(c.check(body(dict(GOOD, **{label: ""}))), (True, []), "empty from the QR code")
            _, problems = c.check(body(dict(GOOD, **{label: "yes"})))
            self.assertEqual(len(problems), 1, label)
            self.assertIn("don't change", problems[0])

    def test_orientation_fact(self):
        # v0.3.4 board check: 0 = as the board list says, 1-3 = mirrored; empty from QR links and older firmware
        for ok in ["0", "1", "2", "3", ""]:
            self.assertEqual(c.check(body(dict(GOOD, **{c.ORIENT: ok}))), (True, []), ok)
        for bad in ["4", "-1", "mirrored", "01"]:
            _, problems = c.check(body(dict(GOOD, **{c.ORIENT: bad})))
            self.assertEqual(len(problems), 1, bad)
            self.assertIn("don't change", problems[0])

    def test_colour_fact(self):
        for ok in ["0", "1", "2", "3", ""]:
            self.assertEqual(c.check(body(dict(GOOD, **{c.COLOUR: ok}))), (True, []), ok)
        for bad in ["4", "red", "1.0"]:
            _, problems = c.check(body(dict(GOOD, **{c.COLOUR: bad})))
            self.assertEqual(len(problems), 1, bad)
            self.assertIn("don't change", problems[0])

    def test_link_carries_the_calibration(self):
        b = body_from_link(link_from_page({"works": {}}, touch_cal={"resistive": True, "code": "3800.300.200.3790.1"}))
        self.assertIn(f"### {c.CAL}\n\n3800.300.200.3790.1", b)
        self.assertNotIn("cal=", link_from_page(None, touch_cal={"resistive": True, "code": "board"}),
                         "the QR link stays short")

    def test_empty_filled_in_fields_point_to_the_board(self):
        _, problems = c.check(body(dict(GOOD, **{c.FW: "", c.BOARD: ""})))
        self.assertEqual(len(problems), 2)
        self.assertTrue(all("QR code" in p for p in problems))

    def test_issue_30_and_other_issues_are_not_checked(self):
        self.assertEqual(c.check(ISSUE_30), (False, []))
        self.assertEqual(c.check("### Describe the bug\n\nIt crashes"), (False, []))
        self.assertEqual(c.check(""), (False, []))

    def test_typed_text_is_quoted_as_code(self):
        _, problems = c.check(body(dict(GOOD, Touch="@someone `x` [link](http://e.x)\nmore")))
        self.assertIn("`@someone 'x' [link](http://e.x) more`", problems[0])

    def test_link_from_the_pages_passes_unchanged(self):
        user = {"back": "ESP32-2432S032", "touch_type": "resistive", "notes": "fine",
                "works": {"picture": "works", "colours": "works", "orientation": "broken", "touch": "works",
                          "backlight": "works", "led": "untried", "sensor": "absent", "gps": "works",
                          "battery": "broken", "rtc": "absent", "sd": "untried"}}
        b = body_from_link(link_from_page(user))
        self.assertIn("### Sensor\n\nnot fitted", b)
        self.assertIn("### RTC\n\nnot fitted", b)
        self.assertIn("### Battery\n\ndoesn't work", b)
        self.assertIn("### Right way up\n\ndoesn't work", b)
        self.assertIn("### Touch probes (filled in)\n\n-1.-1.-1", b)
        self.assertEqual(c.check(b), (True, []))

    def test_qr_link_leaves_every_answer_to_type(self):
        _, problems = c.check(body_from_link(link_from_page(None)))
        missing = [p.split("**")[1] for p in problems]
        self.assertEqual(missing, [c.BACK, c.TOUCH_TYPE, *c.WORKS], "the board's own facts pass, every answer is asked")

    def test_every_form_field_the_link_fills_exists(self):
        ids = {fid for fid, _ in form_fields()}
        url = link_from_page({"works": {}})
        sent = set(parse_qs(urlparse(url).query, keep_blank_values=True)) - {"template", "labels"}
        self.assertEqual(sent - ids, set(), "the link fills fields the form doesn't have")

    def test_comment_has_marker_and_each_problem(self):
        _, problems = c.check(body(dict(GOOD, Touch="yes", LED="")))
        text = c.comment(problems)
        self.assertTrue(text.startswith(c.MARKER))
        self.assertIn("**Touch**", text)
        self.assertIn("**LED**", text)
        self.assertTrue(c.comment([]).startswith(c.MARKER))

    def test_command_line_exit_codes(self):
        script = os.path.join(ROOT, "scripts", "check_board_report.py")
        run = lambda text: subprocess.run([sys.executable, "-I", script], input=text, text=True,  # noqa: E731
                                          capture_output=True).returncode
        self.assertEqual(run(body(GOOD)), 0)
        self.assertEqual(run(body(dict(GOOD, Touch="yes"))), 1)
        self.assertEqual(run(ISSUE_30), 2)


if __name__ == "__main__":
    unittest.main(verbosity=1)
