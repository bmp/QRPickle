#!/usr/bin/env python3
"""Logs the station's battery to a CSV file for the power budget (hardware/v0.4/bringup/05-power-budget.md).

Asks the CYD's /api/status every few seconds and appends one row per answer: the PC's time, the CYD's
uptime, the battery's volts and current (the INA219, Portable edition; + discharging, - charging; blank
when the CYD has no reading under 6 s old), the backlight (only with Auto brightness on: blank otherwise,
not off), WiFi signal, page and free memory. A restart shows as uptime going back down. Stop with Ctrl+C.

    QRP_ADMIN_PW=... python3 -I tools/battery_log.py --ip 192.168.1.4 --out power.csv \
        [--every 10] [--state "2 full backlight"]

--state labels the rows with the power-budget row being measured; run it again with a new label for the next.
"""
import argparse
import csv
import http.client
import json
import os
import sys
import time
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from device_screens import Device  # noqa: E402  (Digest auth, gentle pacing)

FIELDS = ["time", "state", "uptime_s", "battery_v", "battery_ma", "reading_age_ms", "backlight",
          "rssi", "ui_page", "heap_free"]


def row(status, state):
    bat = status.get("battery") or {}
    light = status.get("light") or {}
    return {
        "time": datetime.now().isoformat(timespec="seconds"),
        "state": state,
        "uptime_s": status.get("uptime"),
        "battery_v": bat.get("v"),
        "battery_ma": bat.get("ma"),
        "reading_age_ms": bat.get("age_ms"),
        "backlight": light.get("backlight"),
        "rssi": status.get("rssi"),
        "ui_page": status.get("ui_page"),
        "heap_free": (status.get("mem") or {}).get("heap_free"),
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--ip", required=True)
    ap.add_argument("--out", required=True, help="CSV file; rows are appended, the header written once")
    ap.add_argument("--every", type=float, default=10.0, help="seconds between readings (default 10, at least 2)")
    ap.add_argument("--state", default="", help="label for the rows, e.g. the power-budget row number")
    args = ap.parse_args()
    password = os.environ.get("QRP_ADMIN_PW")
    if not password:
        sys.exit("set QRP_ADMIN_PW to the web console's admin password")
    every = max(args.every, 2.0)  # the CYD takes a new reading every 2 s

    dev = Device(args.ip, password, max_requests=10**9)
    out = Path(args.out)
    new = not out.exists() or out.stat().st_size == 0
    with out.open("a", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS)
        if new:
            w.writeheader()
        missing_warned = False
        while True:
            started = time.monotonic()
            try:
                status_code, body = dev.call("/api/status")
                if status_code == 200:
                    status = json.loads(body)
                    if "battery" not in status and not missing_warned:
                        print("no battery reading: a Portable build with the INA219 fitted?", file=sys.stderr)
                        missing_warned = True
                    r = row(status, args.state)
                    w.writerow(r)
                    f.flush()
                    print(f'{r["time"]}  {r["battery_v"]} V  {r["battery_ma"]} mA  up {r["uptime_s"]} s')
                else:
                    print(f"HTTP {status_code}", file=sys.stderr)
            # the CYD off, restarting or out of WiFi (also mid-answer: a cut or garbled reply): keep trying
            except (OSError, http.client.HTTPException, ValueError) as e:
                print(f"no answer: {e}", file=sys.stderr)
                dev.nonce = None
            time.sleep(max(0.0, every - (time.monotonic() - started)))


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
