#!/usr/bin/env python3
"""The web console in two files in the staged file-system image (v0.4): a file takes whole 4 KB blocks of LittleFS,
so fewer files leave more room (scripts/check_fs_budget.py).

data/www keeps the readable sources (index.html, style.css, favicon.svg, busy_retry.js, logo.js, board_report.js,
core.js, app.js, boards.json; the website and the JS tests use them as they are). stage() turns a staged copy into
(comments and indentation left out: light_js, light_css; the code itself untouched):
  index.html  with style.css inlined and the favicon as a data: URL, loading one script
  app.js      busy_retry.js + logo.js + board_report.js + core.js + the console's data (QRP_CONSOLE, from
              scripts/gen_console.py) + boards.json (QRP_BOARDS) + app.js
Called by scripts/gzip_data.py before it gzips the staged files.
"""
import json
import os
import re
import urllib.parse

SCRIPTS = ("busy_retry.js", "logo.js", "board_report.js", "core.js")
DROPPED = SCRIPTS + ("style.css", "favicon.svg", "boards.json", "console.json")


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
    return "\n".join(t for t in (line.strip() for line in text.split("\n")) if t)


def _js_value(obj):
    # JSON is valid JS; "</" is escaped so the data can never end a <script> element.
    return json.dumps(obj, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")


def stage(www, console_data):
    html = _read(www, "index.html")
    css = light_css(_read(www, "style.css"))
    icon = urllib.parse.quote(_read(www, "favicon.svg").strip(), safe=" =:/'")
    html = html.replace('<link rel="stylesheet" href="style.css">', f"<style>\n{css}</style>")
    html = html.replace('href="favicon.svg"', f'href="data:image/svg+xml,{icon}"')
    html = re.sub(r'(\s*<script src="[a-z_]+\.js"></script>)+', '\n    <script src="app.js"></script>', html)
    has_boards = os.path.exists(os.path.join(www, "boards.json"))
    boards = json.loads(_read(www, "boards.json")) if has_boards else {"boards": []}
    parts = [light_js(_read(www, n)) for n in SCRIPTS]
    parts.append(f"const QRP_CONSOLE = {_js_value(console_data)};\nconst QRP_BOARDS = {_js_value(boards)};")
    parts.append(light_js(_read(www, "app.js")))
    with open(os.path.join(www, "index.html"), "w", encoding="utf-8") as f:
        f.write(html)
    with open(os.path.join(www, "app.js"), "w", encoding="utf-8") as f:
        f.write('"use strict";\n' + "\n;\n".join(parts))
    for name in DROPPED:
        path = os.path.join(www, name)
        if os.path.exists(path):
            os.remove(path)
