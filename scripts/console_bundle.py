#!/usr/bin/env python3
"""The web console in two files in the staged file-system image (v0.4): a file takes whole 4 KB blocks of LittleFS,
so fewer files leave more room (scripts/check_fs_budget.py).

data/www keeps the readable sources (index.html, style.css, favicon.svg, busy_retry.js, logo.js, board_report.js,
core.js, app.js, boards.json; the website and the JS tests use them as they are). stage() turns a staged copy into
(comments and indentation left out: light_js, light_css; the code itself untouched):
  index.html  with style.css inlined and the favicon as a data: URL, loading one script
  app.js      busy_retry.js + logo.js + board_report.js + core.js + the console's data (QRP_CONSOLE, from
              scripts/gen_console.py) + boards.json (QRP_BOARDS) + screens.css (QRP_SCREENS_CSS: the CYD screen
              pages' styles, added when one opens; the shell page stays in one block) + app.js
Then terser (build-only, pinned in tools/minify/package.json; owner 2026-12-11) makes app.js about a tenth
smaller compressed: one block of LittleFS. It is installed from the lock file on first use.
Called by scripts/gzip_data.py before it gzips the staged files.
"""
import json
import os
import re
import subprocess
import urllib.parse

MINIFY = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "minify")
TERSER = os.path.join(MINIFY, "node_modules", "terser", "bin", "terser")
SCRIPTS = ("busy_retry.js", "logo.js", "board_report.js", "core.js")
DROPPED = SCRIPTS + ("style.css", "screens.css", "favicon.svg", "boards.json", "console.json")


def _read(www, name):
    with open(os.path.join(www, name), encoding="utf-8") as f:
        return f.read()


def light_js(text):
    """Full-line comments, blank lines and indentation out; code untouched (gzip does the rest). The console's
    scripts have no multi-line strings, so no line of a string can start a line here."""
    for n, line in enumerate(text.split("\n"), 1):
        if line.count("`") % 2:
            raise ValueError(f"line {n}: a template string over several lines (light_js reads line by line)")
    return "\n".join(t for t in (line.strip() for line in text.split("\n")) if t and not t.startswith("//"))


def light_css(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    if "</" in text:
        raise ValueError('style.css has "</": inlined, it would end the <style> element')
    text = "\n".join(t for t in (line.strip() for line in text.split("\n")) if t)
    return re.sub(r"\s*([{};:,>])\s*", r"\1", text)  # no spaces around punctuation (calc's "+" keeps them)


def _js_value(obj):
    # JSON is valid JS; "</" is escaped so the data can never end a <script> element.
    return json.dumps(obj, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")


def minify_js(path):
    """terser in place: compress, and short names for everything inside the bundle (--toplevel: no other script
    uses its names). It keeps "use strict" first and escapes "</script"."""
    if not os.path.exists(TERSER):
        print("[console_bundle] installing terser (tools/minify/package-lock.json)")
        subprocess.run(["npm", "ci", "--no-audit", "--no-fund", "--prefix", MINIFY], check=True)
    subprocess.run(["node", TERSER, path, "-c", "-m", "--toplevel", "-o", path], check=True)


def stage(www, console_data, minify=True):
    html = _read(www, "index.html")
    css = light_css(_read(www, "style.css"))
    icon = urllib.parse.quote(_read(www, "favicon.svg").strip(), safe=" =:/'")
    html = html.replace('<link rel="stylesheet" href="style.css">', f"<style>\n{css}</style>")
    html = html.replace('href="favicon.svg"', f'href="data:image/svg+xml,{icon}"')
    html = re.sub(r'(\s*<script src="[a-z_]+\.js"></script>)+', '\n    <script src="app.js"></script>', html)
    # The inline scripts (busy reload, theme) lose their comments too: the page stays in one 4 KB block.
    # Tags in any case, and an end tag with anything before its ">" ("</script >", "</script\t\n bar>"): browsers
    # end a script at all of them (CodeQL py/bad-tag-filter).
    html = re.sub(r"(<script\b[^>]*>)(.*?)(</script\b[^>]*>)", lambda m: m[1] + light_js(m[2]) + m[3], html,
                  flags=re.S | re.I)
    has_boards = os.path.exists(os.path.join(www, "boards.json"))
    boards = json.loads(_read(www, "boards.json")) if has_boards else {"boards": []}
    parts = [light_js(_read(www, n)) for n in SCRIPTS]
    parts.append(f"const QRP_CONSOLE = {_js_value(console_data)};\nconst QRP_BOARDS = {_js_value(boards)};")
    has_screens = os.path.exists(os.path.join(www, "screens.css"))
    screens_css = light_css(_read(www, "screens.css")) if has_screens else ""
    parts.append(f"const QRP_SCREENS_CSS = {_js_value(screens_css)};")
    parts.append(light_js(_read(www, "app.js")))
    with open(os.path.join(www, "index.html"), "w", encoding="utf-8") as f:
        f.write(html)
    with open(os.path.join(www, "app.js"), "w", encoding="utf-8") as f:
        f.write('"use strict";\n' + "\n;\n".join(parts))
    if minify:
        minify_js(os.path.join(www, "app.js"))
    for name in DROPPED:
        path = os.path.join(www, name)
        if os.path.exists(path):
            os.remove(path)
