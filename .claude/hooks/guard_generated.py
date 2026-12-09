#!/usr/bin/env python3
"""PreToolUse hook (Edit|Write): stop hand edits to generated files.

Single source of truth (CLAUDE.md): a generated file or section is changed by
editing its source and running its generator, never by hand. This hook denies:
  - edits to whole generated files (a "Generated ... do not edit" header in the
    first lines, or a path listed below for files that carry no header), and
  - edits that touch a <!-- BEGIN generated: ... --> ... <!-- END generated --> block.
The reason names the source and the command, so the edit can be redone there.
Anything else (or any error in this script) lets the edit through.
"""

import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# Generated files that have no header to recognise them by: (path regex, what to do instead).
PATHS = [
    (r"^data/www/boards\.json$", "edit boards/boards.toml, then run: python3 -I scripts/gen_boards.py"),
    (r"^src/ui/fonts/.*_raw\.c$", "change assets/fonts/ or scripts/build_fonts.sh, then run scripts/build_fonts.sh"),
    (r"^src/ui/img/.*\.c$", "change assets/img/*.png, then run scripts/img_to_c.py (docs/AssetGenerationPipeline.md)"),
    (r"^data/img/.*\.bin$", "change assets/img/*.png, then run scripts/png_to_bin_lvgl9.py"),
    (r"^LICENSES/", "run: python3 -I scripts/gen_licenses.py (licence texts are copied from the components)"),
    (r"^hardware/v0\.4/generated/",
     "edit hardware/v0.4/station.yaml or bringup.yaml, then run scripts/hw/gen_hardware.py"),
    (r"\.gz$", "edit the plain file in data/; scripts/gzip_data.py makes the .gz at build time (never commit .gz)"),
]

HEADER = re.compile(r"^[\s/*#<!-]*generated (by|from)", re.I | re.M)  # a header line, not a mention
NO_EDIT = re.compile(r"(do not|don't|never) edit", re.I)
BLOCK = re.compile(r"<!-- BEGIN generated: ([^>]*?)-->(.*?)<!-- END generated: [^>]*-->", re.S)


def deny(reason):
    print(json.dumps({"hookSpecificOutput": {
        "hookEventName": "PreToolUse",
        "permissionDecision": "deny",
        "permissionDecisionReason": "Generated content (single source of truth, CLAUDE.md). " + reason,
    }}))
    sys.exit(0)


def blocks(text):
    """[(label, start, end)] for every generated block in text."""
    return [(m.group(1).strip(), m.start(), m.end()) for m in BLOCK.finditer(text)]


def main():
    data = json.load(sys.stdin)
    tool = data.get("tool_name", "")
    inp = data.get("tool_input", {})
    path = inp.get("file_path", "")
    if not path:
        return
    rel = os.path.relpath(os.path.abspath(path), ROOT)
    if rel.startswith(".."):
        return
    rel = rel.replace(os.sep, "/")

    for pattern, todo in PATHS:
        if re.search(pattern, rel):
            deny(f"{rel} is generated: {todo}.")

    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            current = f.read()
    except OSError:
        return  # new file: nothing generated yet

    head = "\n".join(current.splitlines()[:5])
    if HEADER.search(head) and NO_EDIT.search(head):
        first = next((ln for ln in current.splitlines()[:5] if HEADER.search(ln)), "").strip(" /*#<!->")
        deny(f"{rel} is generated ({first}). Edit its source and run the generator.")

    found = blocks(current)
    if not found:
        return

    if tool == "Edit":
        old = inp.get("old_string", "")
        if not old:
            return
        spans = []
        start = current.find(old)
        while start != -1:
            spans.append((start, start + len(old)))
            if not inp.get("replace_all"):
                break
            start = current.find(old, start + 1)
        for s, e in spans:
            for label, bs, be in found:
                if s < be and e > bs:  # overlaps the block, markers included
                    deny(f"This edit touches the generated block '{label}' in {rel}. "
                         "Edit the source named there and run that script; edit only outside the markers.")
    elif tool == "Write":
        new = inp.get("content", "")
        if [current[bs:be] for _, bs, be in found] != [new[bs:be] for _, bs, be in blocks(new)]:
            deny(f"This write changes or removes a generated block in {rel}. "
                 "Keep the BEGIN/END blocks as they are and change their sources instead.")


if __name__ == "__main__":
    try:
        main()
    except SystemExit:
        raise
    except Exception:  # never block work because the guard itself failed
        sys.exit(0)
