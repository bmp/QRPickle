#!/usr/bin/env python3
"""Logs the CYD's battery and power save state every minute to a CSV (a battery run; docs/TESTING.md).

QRP_ADMIN_PW=... python3 -I tools/battery_log.py <ip> <out.csv> [seconds]
"""
import csv
import json
import os
import sys
import time
import urllib.request


def get(ip, path):
    pm = urllib.request.HTTPPasswordMgrWithDefaultRealm()
    pm.add_password(None, f"http://{ip}/", "admin", os.environ["QRP_ADMIN_PW"])
    op = urllib.request.build_opener(urllib.request.HTTPDigestAuthHandler(pm))
    with op.open(f"http://{ip}{path}", timeout=10) as r:
        return json.load(r)


def main():
    ip, out = sys.argv[1], sys.argv[2]
    every = int(sys.argv[3]) if len(sys.argv) > 3 else 60
    new = not os.path.exists(out)
    with open(out, "a", newline="") as f:
        w = csv.writer(f)
        if new:
            w.writerow(["time", "uptime_s", "mv", "ma", "percent", "level", "auto", "time_source", "holdover",
                        "rtc_off_s", "gps", "gps_sats", "aprs_age_s", "hamalert_age_s", "heap_free", "largest_block",
                        "alloc_failed", "attention"])
        while True:
            try:
                b, s = get(ip, "/api/battery"), get(ip, "/api/status")
                p, g, fr, m = s.get("power") or {}, s.get("gps") or {}, s.get("fresh") or {}, s.get("mem") or {}
                w.writerow([time.strftime("%H:%M:%S"), s.get("uptime"), b.get("mv"), (b.get("ma10") or 0) / 10,
                            b.get("percent"), p.get("level"), p.get("auto"), s.get("time_source"),
                            s.get("time_holdover"), s.get("rtc_off_s"), g.get("state"), g.get("sats"),
                            (fr.get("aprs") or {}).get("age_s"), (fr.get("hamalert") or {}).get("age_s"),
                            m.get("heap_free"), m.get("largest_block"), (m.get("alloc_failed") or {}).get("count"),
                            "|".join(s.get("attention") or [])])
            except Exception as e:  # the CYD restarting or its WiFi off: a gap, not the end
                w.writerow([time.strftime("%H:%M:%S")] + [""] * 16 + [f"unreachable: {type(e).__name__}"])
            f.flush()
            time.sleep(every)


if __name__ == "__main__":
    main()
