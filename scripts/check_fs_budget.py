#!/usr/bin/env python3
"""The LittleFS budget (v0.4): the web console in at most 10 blocks of 4 KB, and 4 blocks kept free.

Layout B's files partition (partitions.csv) holds the shipped files (data/, staged by scripts/gzip_data.py),
fixed costs measured on the CYD and MAX_PROFILES profiles (src/services/profile_cap.h). A file takes whole blocks.
The reserve is room for the v0.4 add-on hardware's files (owner 2026-12-10). gzip_data.py runs this on the staged
image at every build. Run: python3 -I scripts/check_fs_budget.py <staged data dir> [--strict]
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
BLOCK = 4096
CONSOLE_MAX = 14  # 9 planned; 10 with terser; 14 with the CYD screen pages (owner 2026-12-11: the most left after
# the fixed costs, 6 profiles and the 4-block reserve: 48 - 24 - 6 - 4)
RESERVE = 4
CAP = "src/services/profile_cap.h"
COST_NAMES = ("DIRECTORY_BLOCKS", "LOGO_BLOCKS", "FEED_BLOCKS", "SPARE_BLOCKS", "TEMP_BLOCKS", "PROFILE_BLOCKS",
              "MAX_PROFILES")


def blocks(size):
    return -(-size // BLOCK)


def budget(staged):
    console = total = 0
    for root, _, files in os.walk(staged):
        for name in files:
            n = blocks(os.path.getsize(os.path.join(root, name)))
            total += n
            if os.path.relpath(root, staged).split(os.sep)[0] == "www":
                console += n
    return {"console_blocks": console, "total_blocks": total}


def fs_blocks(root=ROOT):
    sys.path.insert(0, os.path.join(root, "scripts"))
    import gen_flash_docs
    return {n: s for n, _o, s in gen_flash_docs.layout(root)}["spiffs"] // BLOCK


def costs(root=ROOT):
    with open(os.path.join(root, CAP), encoding="utf-8") as f:
        text = f.read()
    out = {}
    for name in COST_NAMES:
        m = re.search(rf"constexpr size_t {name} = (\d+);", text)
        if not m:
            raise SystemExit(f"[fs_budget] {CAP} has no {name}")
        out[name] = int(m.group(1))
    return out


def problems(b, c, fs_blocks):
    out = []
    if b["console_blocks"] > CONSOLE_MAX:
        out.append(f"the web console takes {b['console_blocks']} blocks, the target is {CONSOLE_MAX}")
    fixed = sum(c[k] for k in COST_NAMES if k not in ("PROFILE_BLOCKS", "MAX_PROFILES"))
    used = b["total_blocks"] + fixed + c["PROFILE_BLOCKS"] * c["MAX_PROFILES"]
    free = fs_blocks - used
    if free < RESERVE:
        out.append(f"{free} free of {fs_blocks} blocks (files {b['total_blocks']}, fixed {fixed}, profiles "
                   f"{c['PROFILE_BLOCKS'] * c['MAX_PROFILES']}): below the {RESERVE}-block reserve")
    return out


def run(staged, root=ROOT):
    b = budget(staged)
    errs = problems(b, costs(root), fs_blocks(root))
    print(f"[fs_budget] web console {b['console_blocks']} blocks, all files {b['total_blocks']}")
    for e in errs:
        print(f"[fs_budget] {e}")
    return errs


if __name__ == "__main__":
    sys.exit(1 if run(sys.argv[1]) and "--strict" in sys.argv else 0)
