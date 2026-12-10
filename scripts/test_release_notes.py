"""Tests for scripts/release_notes.py: the summary line devices show.

Run: python3 -m unittest scripts/test_release_notes.py
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_notes as rn  # noqa: E402


class Summary(unittest.TestCase):
    def test_fits(self):
        s = "x" * (127 - len("v0.4.0: "))
        self.assertIsNone(rn.summary_problem("v0.4.0", "## v0.4.0 (2027-01-01)", s + "\n\nBefore you update\n- a"))

    def test_too_long_with_the_prefix(self):
        # v0.3.9's summary (123 characters) fitted 127 alone but was cut on devices after "v0.3.9: ".
        s = "x" * 123
        self.assertIn("131 characters", rn.summary_problem("v0.4.0", "## v0.4.0 (2027-01-01)", s))

    def test_published_notes_are_not_checked(self):
        self.assertIsNone(rn.summary_problem("v0.3.9", "## v0.3.9 (2026-12-10)", "x" * 123))

    def test_missing_summary(self):
        self.assertIn("without a one-line summary",
                      rn.summary_problem("v0.4.0", "## v0.4.0 (2027-01-01)", "Before you update\n- a"))
        self.assertIn("without a one-line summary", rn.summary_problem("v0.4.0", "## v0.4.0 (2027-01-01)", "- a"))

    def test_not_released_yet_is_not_checked(self):
        self.assertIsNone(rn.summary_problem("v0.4.0", "## v0.4.0 (not released)", "Before you update\n- a"))

    def test_released_sections_since_v0_3_9_fit(self):
        with open(os.path.join(rn.ROOT, "CHANGELOG.md"), encoding="utf-8") as f:
            text = f.read()
        for v in ["v0.3.9", "v0.4.0"]:
            self.assertIsNone(rn.summary_problem(v, rn.heading_for(v, text), rn.notes_for(v, text)))


if __name__ == "__main__":
    unittest.main()
