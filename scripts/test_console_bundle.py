#!/usr/bin/env python3
"""Tests for scripts/console_bundle.py. Run: python3 -m unittest scripts/test_console_bundle.py"""
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import console_bundle  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def staged():
    d = tempfile.mkdtemp()
    shutil.copytree(os.path.join(ROOT, "data", "www"), os.path.join(d, "www"))
    return os.path.join(d, "www")


class Bundle(unittest.TestCase):
    def setUp(self):
        self.www = staged()
        console_bundle.stage(self.www, {"settings": [], "note": "</script> stays text"}, minify=False)

    def read(self, name):
        with open(os.path.join(self.www, name), encoding="utf-8") as f:
            return f.read()

    def test_only_the_shell_files_are_left(self):
        self.assertEqual(sorted(os.listdir(self.www)), ["app.js", "index.html"])

    def test_index_inlines_style_and_icon_and_loads_one_script(self):
        html = self.read("index.html")
        self.assertNotIn('href="style.css"', html)
        self.assertIn("<style>", html)
        self.assertIn('href="data:image/svg+xml,', html)
        self.assertEqual(html.count("<script src="), 1)
        self.assertIn('<script src="app.js"></script>', html)
        self.assertLess(html.index('id="busy-reload"'), html.index("<style>"))

    def test_app_js_has_every_part_in_order(self):
        js = self.read("app.js")
        parts = ["function withBusyRetry", "function logoFitBox", "function autoFromBoard", "function search(",
                 "const QRP_CONSOLE =", "const QRP_BOARDS =", "const PAGE = {}"]
        at = [js.index(p) for p in parts]
        self.assertEqual(at, sorted(at))

    def test_data_cannot_close_a_script(self):
        self.assertNotIn("</script>", self.read("app.js"))

    def test_comments_and_indentation_go_code_stays(self):
        js = console_bundle.light_js('// a comment\n    const a = "x // y";\n\n    // more\n    f(a);\n')
        self.assertEqual(js, 'const a = "x // y";\nf(a);')
        css = console_bundle.light_css("/* note */\n  a > b, c { d: 0 auto; e: calc(1px + 2px); }\n\n")
        self.assertEqual(css, "a>b,c{d:0 auto;e:calc(1px + 2px);}")

    def test_index_fits_one_block(self):
        # LittleFS gives each file whole 4 KB blocks: the shell page stays in one (owner 2026-12-11).
        import gzip
        self.assertLess(len(gzip.compress(self.read("index.html").encode(), 9)), 4096)
        self.assertNotIn("// ", self.read("index.html"))  # inline scripts' comments go too

    def test_inline_scripts_in_any_case_lose_comments(self):
        # HTML tags are case-insensitive: <SCRIPT> is an inline script too (CodeQL py/bad-tag-filter, PR #43).
        www = staged()
        path = os.path.join(www, "index.html")
        with open(path, encoding="utf-8") as f:
            html = f.read()
        with open(path, "w", encoding="utf-8") as f:
            f.write(html.replace("</body>", "<SCRIPT>\n// gone\nf();\n</Script >\n"
                                 "<script>\n// also gone\ng();\n</script\t\n bar>\n</body>"))
        console_bundle.stage(www, {"settings": []}, minify=False)
        with open(path, encoding="utf-8") as f:
            out = f.read()
        self.assertNotIn("// gone", out)
        self.assertNotIn("// also gone", out)
        self.assertIn("f();", out)
        self.assertIn("g();", out)

    def test_screen_styles_travel_in_app_js(self):
        # The CYD screen pages' styles (screens.css) aren't in the shell page: it stays in one block.
        js, html = self.read("app.js"), self.read("index.html")
        self.assertIn("const QRP_SCREENS_CSS =", js)
        self.assertIn("svg.radar", js)
        self.assertNotIn("svg.radar", html)
        self.assertLess(js.index("const QRP_SCREENS_CSS ="), js.index("const PAGE = {}"))

    def test_bundle_is_strict(self):
        self.assertTrue(self.read("app.js").startswith('"use strict";\n'))

    def test_multiline_template_is_refused(self):
        # light_js reads line by line: a "// ..." line inside a multi-line string would be cut silently.
        with self.assertRaises(ValueError):
            console_bundle.light_js("const a = `one\n// two`;\n")

    def test_css_cannot_close_the_style(self):
        with self.assertRaises(ValueError):
            console_bundle.light_css("a::after { content: '</style>'; }")

    def test_minified_bundle_is_smaller_strict_and_valid(self):
        import subprocess
        plain = self.read("app.js")
        www = staged()
        console_bundle.stage(www, {"settings": [], "note": "</script> stays text"})
        with open(os.path.join(www, "app.js"), encoding="utf-8") as f:
            js = f.read()
        self.assertLess(len(js), len(plain) * 0.9)
        self.assertTrue(js.startswith('"use strict";'))
        self.assertNotIn("</script", js)
        r = subprocess.run(["node", "--check", os.path.join(www, "app.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_bundle_is_valid_js(self):
        import subprocess
        r = subprocess.run(["node", "--check", os.path.join(self.www, "app.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_website_files_stay_in_data(self):
        # web-installer/check.html uses data/www/board_report.js and boards.json (make_pages_site.py): sources stay.
        self.assertTrue(os.path.isfile(os.path.join(ROOT, "data", "www", "board_report.js")))


if __name__ == "__main__":
    unittest.main()
