#!/usr/bin/env python3
"""The feature list, from docs/features.toml (the single source).

  docs/FEATURES.md    the full "Features and data sources" section (screens table and groups)
  README.md           the short "What it shows" list (each feature's home_name and home line)
  docs/FEATURES.md    the editions table (one row per [[option]], a column per [[edition]])
  website home page   home_html() and editions_html(), called by scripts/make_pages_site.py ({{FEATURES}})

`--check` (also scripts/check_features.py, before every build and in CI) fails when a generated
section is out of date. Run: python3 -I scripts/gen_features.py [--check]
"""
import html
import os
import re
import sys
import tomllib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SOURCE = "docs/features.toml"
README = "README.md"
FEATURES_DOC = "docs/FEATURES.md"
BEGIN = "<!-- BEGIN generated: {} (scripts/gen_features.py from docs/features.toml) -->"
END = "<!-- END generated: {} -->"


def load(root=ROOT):
    with open(os.path.join(root, SOURCE), "rb") as f:
        return tomllib.load(f)


def readme_section(d):
    out = [d["intro"], "", "| Screen | What it shows | Data from |", "| :--- | :--- | :--- |"]
    out += [f"| **{s['name']}** | {s['shows']} | {s['data']} |" for s in d["screen"]]
    for g in d["group"]:
        out += ["", f"**{g['title']}**"]
        out += [f"* **{i['name']}:** {i['text']}" if "name" in i else f"* {i['text']}" for i in g["item"]]
    return "\n".join(out)


def relink(text, from_dir):
    """Links in features.toml are relative to the repository root; for a file in from_dir ("docs")
    they become relative to that folder (docs/X -> X, other files -> ../X)."""
    if not from_dir:
        return text

    def fix(m):
        target = m.group(2)
        if re.match(r"[a-z]+:|#", target):
            return m.group(0)
        prefix = from_dir.rstrip("/") + "/"
        target = target[len(prefix):] if target.startswith(prefix) else "../" + target
        return f"[{m.group(1)}]({target})"
    return re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", fix, text)


def summary_section(d):
    items = d["screen"] + [i for g in d["group"] for i in g["item"]]
    return "\n".join(f"- **{i['home_name']}:** {i['home']}" for i in items if "home" in i)


def md_inline(text):
    """The Markdown the list uses (links, **bold**, `code`) as HTML; everything else escaped."""
    t = html.escape(text, quote=False)
    t = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", lambda m: f'<a href="{html.escape(m.group(2))}">{m.group(1)}</a>', t)
    t = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", t)
    return re.sub(r"`([^`]+)`", r"<code>\1</code>", t)


def home_html(d):
    items = d["screen"] + [i for g in d["group"] for i in g["item"]]
    lines = ['<ul class="features">']
    lines += [f"  <li><strong>{md_inline(i['home_name'])}:</strong> {md_inline(i['home'])}</li>"
              for i in items if "home" in i]
    return "\n".join(lines + ["</ul>"])


def editions_table(d):
    """Markdown: one row per option, a column per edition; planned options say so."""
    eds = d["edition"]
    out = ["| Feature | " + " | ".join(e["name"] for e in eds) + " |", "| :--- |" + " :---: |" * len(eds)]
    for o in d["option"]:
        mark = "planned" if o.get("planned") else "✓"
        out.append(f"| {o['name']} | " + " | ".join(mark if e["id"] in o["editions"] else "–" for e in eds) + " |")
    return "\n".join(out)


def editions_html(d):
    """The website's editions section (id "editions": the installer links to it)."""
    eds = d["edition"]
    rows = ["<tr><th>Feature</th>" + "".join(f"<th>{html.escape(e['name'])}</th>" for e in eds) + "</tr>"]
    for o in d["option"]:
        mark = "planned" if o.get("planned") else "✓"
        rows.append(f"<tr><td>{md_inline(o['name'])}</td>" +
                    "".join(f"<td>{mark if e['id'] in o['editions'] else '–'}</td>" for e in eds) + "</tr>")
    purposes = "".join(f"<li><strong>{html.escape(e['name'])}:</strong> {md_inline(e.get('purpose', ''))}</li>"
                       for e in eds)
    return "\n".join(['<section id="editions"><h3>Editions</h3>', f"<p>{md_inline(d['editions_intro'])}</p>",
                      f'<ul class="editions">{purposes}</ul>', '<table class="editions">', *rows,
                      "</table></section>"])


def validate(d):
    errors = []
    for s in d.get("screen", []):
        errors += [f"screen '{s.get('name')}': '{k}' missing" for k in ("name", "shows", "data") if k not in s]
    for g in d.get("group", []):
        errors += [f"group '{g.get('title')}': item without text" for i in g.get("item", []) if "text" not in i]
    for i in d.get("screen", []) + [i for g in d.get("group", []) for i in g.get("item", [])]:
        if ("home" in i) != ("home_name" in i):
            errors.append(f"'{i.get('name')}': home and home_name go together")
    return errors


def targets(d):
    """(file, marker key, body) for every generated section."""
    return [(FEATURES_DOC, "features", relink(readme_section(d), "docs")),
            (FEATURES_DOC, "editions", d["editions_intro"] + "\n\n" + editions_table(d)),
            (README, "feature summary", summary_section(d))]


def run(root=ROOT, check=False):
    d = load(root)
    errors = validate(d)
    if errors:
        return errors
    for name, key, body in targets(d):
        path = os.path.join(root, name)
        with open(path, encoding="utf-8") as f:
            text = f.read()
        b, e = BEGIN.format(key), END.format(key)
        if b not in text or e not in text:
            errors.append(f"{name}: '{key}' markers missing")
            continue
        head, rest = text.split(b, 1)
        new = head + b + "\n" + body + "\n" + e + rest.split(e, 1)[1]
        if new != text:
            if check:
                errors.append(f"{name}: '{key}' out of date (edit {SOURCE}, run python3 -I scripts/gen_features.py)")
            else:
                with open(path, "w", encoding="utf-8") as f:
                    f.write(new)
    return errors


if __name__ == "__main__":
    errs = run(check="--check" in sys.argv)
    for e in errs:
        print(f"[features] {e}", file=sys.stderr)
    sys.exit(1 if errs else 0)
