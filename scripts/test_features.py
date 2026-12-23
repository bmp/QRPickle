"""Tests for scripts/gen_features.py (the feature list from docs/features.toml)."""
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_features as g  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


class Features(unittest.TestCase):
    def test_readme_is_current(self):
        self.assertEqual(g.run(ROOT, check=True), [])

    def test_home_lists_every_feature_with_a_home_line(self):
        d = g.load(ROOT)
        out = g.home_html(d)
        n = sum("home" in i for i in d["screen"] + [i for gr in d["group"] for i in gr["item"]])
        self.assertEqual(out.count("<li>"), n)
        self.assertIn("<strong>DX Cluster:</strong>", out)
        self.assertNotIn("{{", out)

    def test_editions_table(self):
        # One row per option, a column per edition (features.toml [[edition]] order), planned options marked.
        d = g.load(ROOT)
        md = g.editions_table(d).splitlines()
        self.assertEqual(md[0], "| Feature | Shack | Portable | Mini |")
        self.assertEqual(len(md), 2 + len(d["option"]))
        row = next(r for r in md if r.startswith("| Satellite passes"))
        self.assertEqual(row.split("|")[2:5], [" ✓ ", " ✓ ", " – "])
        for option_id, planned in (("BATTERY", False), ("GPS", False), ("RTC", False), ("ACCEL", True)):
            option = next(o for o in d["option"] if o["id"] == option_id)
            self.assertEqual(bool(option.get("planned")), planned, option_id)
            row = next(r for r in md if r.startswith(f"| {option['name']} |"))
            self.assertEqual(row.split("|")[2:5], [" – ", " planned " if planned else " ✓ ", " – "])
        html = g.editions_html(d)
        self.assertIn('id="editions"', html)  # the installer links ../#editions
        # The website lists only what differs between editions (owner 2026-12-11: the ✓ rows hid the differences).
        differ = [o for o in d["option"] if len(o["editions"]) < len(d["edition"])]
        self.assertEqual(html.count("<tr>"), 1 + len(differ))
        self.assertIn("Satellite passes", html)
        self.assertNotIn("<td>DX Cluster</td>", html)
        self.assertIn("in all three editions", html)
        self.assertIn("docs/FEATURES.md#editions", html)
        self.assertIn("non-commercial", html)  # Open-Meteo's free service: said where an edition is picked

    def test_markdown_to_html(self):
        self.assertEqual(g.md_inline("a [b](https://x.y/z) **c** `d` <e> & f"),
                         'a <a href="https://x.y/z">b</a> <strong>c</strong> <code>d</code> &lt;e&gt; &amp; f')

    def test_edit_in_source_without_regenerating_fails(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "docs"))
            shutil.copy(os.path.join(ROOT, "README.md"), d)
            shutil.copy(os.path.join(ROOT, g.FEATURES_DOC), os.path.join(d, "docs"))
            with open(os.path.join(ROOT, g.SOURCE), encoding="utf-8") as f:
                src = f.read()
            with open(os.path.join(d, g.SOURCE), "w", encoding="utf-8") as f:
                f.write(src.replace("Live DX spots", "Live DX spots and more", 1))
            self.assertTrue(any("out of date" in e for e in g.run(d, check=True)))

    def test_links_relative_to_docs(self):
        # features.toml links from the repository root; docs/FEATURES.md links from docs/
        self.assertEqual(g.relink("[a](docs/X.md) [b](CONTRIBUTING.md) [c](https://e.f/g) [d](#h)", "docs"),
                         "[a](X.md) [b](../CONTRIBUTING.md) [c](https://e.f/g) [d](#h)")
        self.assertEqual(g.relink("[a](docs/X.md)", ""), "[a](docs/X.md)")

    def test_readme_summary_has_every_home_line(self):
        d = g.load(ROOT)
        n = sum("home" in i for i in d["screen"] + [i for gr in d["group"] for i in gr["item"]])
        self.assertEqual(g.summary_section(d).count("\n- **") + 1, n)

    def test_home_line_names_the_editions_it_is_in(self):
        # A feature built into only some editions says so on the home list and in the README summary.
        eds = [{"id": "shack", "name": "Shack"}, {"id": "portable", "name": "Portable"}, {"id": "mini", "name": "Mini"}]
        opts = [{"id": "SAT", "name": "s", "editions": ["shack", "portable"]},
                {"id": "SD", "name": "d", "editions": ["portable"]}, {"id": "ALL", "name": "a",
                                                                       "editions": ["shack", "portable", "mini"]}]
        d = {"edition": eds, "option": opts}
        self.assertEqual(g.edition_note(d, "SAT"), "not in Mini")
        self.assertEqual(g.edition_note(d, "SD"), "Portable only")
        self.assertEqual(g.edition_note(d, "ALL"), "")
        self.assertEqual(g.edition_note(d, None), "")
        real = g.load(ROOT)
        self.assertIn('<span class="ed">not in Mini</span>', g.home_html(real))
        self.assertIn("**Satellites** (not in Mini):", g.summary_section(real))

    def test_home_option_must_exist(self):
        d = {"intro": "", "screen": [{"name": "A", "shows": "s", "data": "d", "home": "x", "home_name": "A",
                                      "option": "NOPE"}], "group": [], "option": []}
        self.assertEqual(len(g.validate(d)), 1)

    def test_home_without_home_name_is_an_error(self):
        d = {"intro": "", "screen": [{"name": "A", "shows": "s", "data": "d", "home": "x"}], "group": []}
        self.assertEqual(len(g.validate(d)), 1)


if __name__ == "__main__":
    unittest.main()
