#!/usr/bin/env python3
"""Check a board report issue (.github/ISSUE_TEMPLATE/board_report.yml) for exact, usable answers.

GitHub's issue form can only pre-fill text fields from a link (dropdowns stay empty: tested
2026-11-30), so the answers are text and a reporter can type anything. This check accepts only the
allowed answers and the formats the board fills in, and lists what to fix.

    python3 -I scripts/check_board_report.py < body.md        # the issue body on stdin
    python3 -I scripts/check_board_report.py --comment out.md < body.md

Exit 0 = complete, 1 = something to fix (the comment says what), 2 = not a board report or one from
the earlier form (a single "What works" line), which editing can't fix.
Used by .github/workflows/board-report.yml; tests: scripts/test_check_board_report.py.
"""

import argparse
import os
import re
import sys
import tomllib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MARKER = "<!-- qrpickle-board-report-check -->"
NO_RESPONSE = "_No response_"

# Labels exactly as in board_report.yml (GitHub writes each answer under "### <label>").
BACK = "Number printed on the back"
TOUCH_TYPE = "Touch type"
WORKS = ["Picture", "Colours", "Right way up", "Touch", "Backlight", "LED", "Sensor",
         "GPS", "Battery", "RTC", "SD card"]
FW = "Firmware version (filled in by the board)"
BOARD = "Board QRPickle used (filled in)"
IDS = "Screen ID answers (filled in)"
DECISION = "How the board was chosen (filled in)"
PROBES = "Touch probes (filled in)"
CAL = "Touch calibration (filled in)"  # v0.3.3; empty from the QR code and older firmware
ORIENT = "Screen orientation (filled in)"  # v0.3.4 board check; empty from the QR code and older firmware
COLOUR = "Screen colours (filled in)"  # v0.3.4 board check
SENSOR_FOUND = "Sensor found (filled in)"  # v0.3.3 (hw/inventory); empty from the QR code and older firmware
GPS_FOUND = "GPS found (filled in)"  # v0.4 add-ons: empty from the QR code and firmware without the part
BATTERY_FOUND = "Battery found (filled in)"
RTC_FOUND = "RTC found (filled in)"
SD_FOUND = "SD card found (filled in)"
# label -> what hw::board::to_json can say (board.cpp; data/www/board_report.js autoFromBoard)
ADDON_FOUND = {GPS_FOUND: "off|none|nmea|fix", BATTERY_FOUND: "ina219-40|none", RTC_FOUND: "ds3231-68|none",
               SD_FOUND: "card|none|noslot"}

ANSWERS = ["works", "doesn't work", "not tried"]
FITTED_ANSWERS = ANSWERS + ["not fitted"]  # many boards come without the BME280 and the v0.4 add-ons
FITTABLE = ["Sensor", "GPS", "Battery", "RTC", "SD card"]
TOUCH_TYPES = ["resistive", "capacitive", "don't know"]
DECISIONS = ["detected", "chosen", "anyway", "mismatch", "upgrade", "ambiguous", "unknown"]  # hw::rules::decision_code


def board_ids():
    with open(os.path.join(ROOT, "boards", "boards.toml"), "rb") as f:
        return [b["id"] for b in tomllib.load(f)["board"]]


def sections(body):
    """{label: answer} from GitHub's rendered issue form ("### label" then the answer)."""
    out = {}
    parts = re.split(r"^### +(.+?) *$", body.replace("\r\n", "\n"), flags=re.M)
    for i in range(1, len(parts) - 1, 2):
        out[parts[i].strip()] = parts[i + 1].strip()
    return out


def norm(s):
    """Lower case, one space, plain apostrophe: 'Doesn’t  Work' -> "doesn't work"."""
    return re.sub(r"\s+", " ", s.replace("’", "'").replace("`", "'")).strip().lower()


def one_of(value, allowed):
    v = norm(value)
    for a in allowed:
        if v == a or v == a.replace("'", ""):  # "doesnt work", "dont know"
            return a
    return None


def quote(v):
    """What the reporter typed, shown back as code: no @mentions, links or formatting from it."""
    return "`" + re.sub(r"\s+", " ", v[:40]).replace("`", "'") + "`"


def check(body, ids=None):
    """Return (is_board_report, problems); each problem is one line for the comment."""
    s = sections(body)
    if BACK not in s and BOARD not in s:
        return False, []
    if "What works" in s and not any(label in s for label in WORKS):
        return False, []  # the form before v0.3.3 (one "What works" line): can't be fixed by editing
    ids = ids if ids is not None else board_ids()
    problems = []

    def answer(label):
        v = s.get(label)
        return None if v is None or v == NO_RESPONSE or v == "" else v

    back = answer(BACK)
    if not back or len(re.sub(r"[^0-9A-Za-z]", "", back)) < 6:
        problems.append(f"**{BACK}**: type the number printed on the back of the board, e.g. ESP32-2432S032.")

    tt = answer(TOUCH_TYPE)
    if tt is None:
        problems.append(f"**{TOUCH_TYPE}**: missing. Answer one of: {', '.join(TOUCH_TYPES)}.")
    elif not one_of(tt, TOUCH_TYPES):
        problems.append(f"**{TOUCH_TYPE}**: {quote(tt)} isn't one of: {', '.join(TOUCH_TYPES)}.")

    for label in WORKS:
        v = answer(label)
        allowed = FITTED_ANSWERS if label in FITTABLE else ANSWERS
        if v is None:
            problems.append(f"**{label}**: missing. Answer one of: {', '.join(allowed)}.")
        elif not one_of(v, allowed):
            problems.append(f"**{label}**: {quote(v)} isn't one of: {', '.join(allowed)}.")

    # Filled in by the board: a different format means it was edited or the report didn't come from a board.
    filled = [
        (FW, r"v\d+\.\d+\.\d+\S*", "a version like v0.3.2"),
        (BOARD, "|".join(re.escape(i) for i in ids), "a board id from the board list"),
        (IDS, r"(?:[0-9A-Fa-f]{6}|-{6})(?:-(?:[0-9A-Fa-f]{6}|-{6})){2}",
         "three 6-digit IDs, e.g. 8181B3-FFFFFF-000000"),
        (DECISION, "|".join(DECISIONS), "one of " + ", ".join(DECISIONS)),
        (PROBES, r"(?:-1|\d{1,3})\.(?:-1|0|1)\.(?:-1|0|1)", "three numbers, e.g. -1.-1.-1"),
    ]
    for label, pattern, what in filled:
        v = answer(label)
        if v is None:
            problems.append(f"**{label}**: empty. Please open the report from the web console, Set up over USB "
                            f"or the CYD's QR code, which fill it in.")
        elif not re.fullmatch(pattern, v):
            problems.append(f"**{label}**: {quote(v)} should be {what}. Please don't change the filled-in values.")
    cal = answer(CAL)
    if cal is not None and not re.fullmatch(r"board|none|-?\d{1,5}(?:\.-?\d{1,5}){3}\.[01]", cal):
        problems.append(f"**{CAL}**: {quote(cal)} should be board, none or five numbers like 3800.300.200.3790.1. "
                        f"Please don't change the filled-in values.")
    orient = answer(ORIENT)
    if orient is not None and not re.fullmatch(r"[0-3]", orient):
        problems.append(f"**{ORIENT}**: {quote(orient)} should be 0, 1, 2 or 3. "
                        f"Please don't change the filled-in values.")
    colour = answer(COLOUR)
    if colour is not None and not re.fullmatch(r"[0-3]", colour):
        problems.append(f"**{COLOUR}**: {quote(colour)} should be 0, 1, 2 or 3. "
                        f"Please don't change the filled-in values.")
    found = answer(SENSOR_FOUND)
    if found is not None and not re.fullmatch(r"none|bme280-7[67]", found):
        problems.append(f"**{SENSOR_FOUND}**: {quote(found)} should be none, bme280-76 or bme280-77. "
                        f"Please don't change the filled-in values.")
    for label, values in ADDON_FOUND.items():
        v = answer(label)
        if v is not None and not re.fullmatch(values, v):
            problems.append(f"**{label}**: {quote(v)} should be {', '.join(values.split('|'))}. "
                            f"Please don't change the filled-in values.")
    return True, problems


def comment(problems):
    if not problems:
        return f"{MARKER}\nThanks! Every answer is complete."
    lines = [MARKER, "Thanks for the report! A few answers need fixing before it can be used. "
             "Please **edit the issue** (the ··· menu, Edit) and change:", ""]
    lines += [f"- {p}" for p in problems]
    lines += ["", "This comment updates itself when you save the edit."]
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--comment", help="write the comment for the issue to this file")
    args = ap.parse_args()
    is_report, problems = check(sys.stdin.read())
    if not is_report:
        print("[check_board_report] not a board report from the current form: not checked")
        return 2
    if args.comment:
        with open(args.comment, "w", encoding="utf-8") as f:
            f.write(comment(problems) + "\n")
    print(f"[check_board_report] {'OK' if not problems else f'{len(problems)} to fix'}")
    for p in problems:
        print("  " + p)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
