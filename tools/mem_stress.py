#!/usr/bin/env python3
"""Memory stress run on a CYD (normal `cyd` build), to compare builds by numbers, not one boot.

Restarts the board over USB (to record every boot download's heap figures from the serial log), turns
on screen cycling through every cycled screen at the shortest dwell with the screen kept awake, and for
the given minutes also starts the update check (a verified HTTPS session), keeps the web console
busy (no splash preview: on the CYD it looks like a restart) and, every ~3 minutes, makes a backup with
passwords and keys and restores it (same values; v0.3.7: PBKDF2 and AES-GCM on the CYD). At the end it
puts the cycling and screen timeout settings back and prints a summary: the lowest free heap and largest
block per download, the lowest overall, each page's LVGL peak, task stack headroom, and any crash. Run
several times per build and compare the medians.

  QRP_ADMIN_PW=... ~/.platformio/penv/bin/python -I tools/mem_stress.py --ip 192.168.0.4 \\
      --port /dev/ttyUSB0 --minutes 5 [--json out.json] [--log serial.log]

The admin password comes from the environment only; it is never printed or written.
"""
import argparse
import socket
import json
import os
import re
import secrets
import sys
import threading
import time
import urllib.error
import urllib.request

import serial  # PlatformIO's Python has pyserial

JOB = re.compile(r"\[Mem\] job (\w+): \d+ ms, free \d+ -> min (\d+) -> \d+, largest \d+ -> min (\d+)")
CRASH = re.compile(r"Guru Meditation|Backtrace|abort\(\)|rst:0x|CRASHLOG\] previous|restart")
CYCLE_KEYS = ("cycle_en", "cycle_screens", "cycle_s", "cycle_order", "timeout")  # restored at the end


class Device:
    def __init__(self, ip, pw):
        self.base = f"http://{ip}"
        mgr = urllib.request.HTTPPasswordMgrWithDefaultRealm()
        mgr.add_password(None, self.base, "admin", pw)
        self.opener = urllib.request.build_opener(urllib.request.HTTPDigestAuthHandler(mgr))

    # The web console answers 503 while a download leaves too little memory (v0.3.6): ask again, as the
    # browser does.
    def _open(self, req, timeout, tries=10):
        for i in range(tries):
            try:
                with self.opener.open(req, timeout=timeout) as r:
                    return r.read()
            except urllib.error.HTTPError as e:
                if e.code != 503 or i == tries - 1:
                    raise
                time.sleep(1)

    def get(self, path, timeout=10):
        body = self._open(self.base + path, timeout)
        return json.loads(body) if body[:1] in (b"{", b"[") else body

    def post(self, path, payload=None, timeout=15):
        data = json.dumps(payload).encode() if payload is not None else b""
        req = urllib.request.Request(self.base + path, data=data, method="POST",
                                     headers={"Content-Type": "application/json"})
        return self._open(req, timeout)


def read_serial(port, lines, stop):
    # DTR/RTS low BEFORE opening: on the CYD they drive EN and IO0 (BOOT), and BOOT held 5 s at start is
    # QRPickle's factory reset (a capture with DTR left on erased the owner's settings, 2026-12-04).
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.3
    s.dtr = False
    s.rts = False
    s.open()
    s.rts = True  # reset: EN low
    time.sleep(0.1)
    s.rts = False
    buf = b""
    while not stop.is_set():
        buf += s.read(4096)
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            lines.append(line.decode("utf-8", "replace").rstrip())
    s.close()


def wait_up(dev, seconds=90):
    end = time.time() + seconds
    while time.time() < end:
        try:
            return dev.get("/api/status", timeout=5)
        except Exception:
            time.sleep(2)
    raise SystemExit("the CYD didn't answer after the restart")



def resolve(host):
    """The CYD's IPv4 address, looked up once: a lookup per request can stall for seconds (no AAAA)."""
    try:
        return socket.gethostbyname(host)
    except OSError:
        raise SystemExit(f"{host} doesn't resolve; give the CYD's IP with --ip") from None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ip", default="qrpickle.local", help="the CYD (default: its mDNS name)")
    ap.add_argument("--port", required=True)
    ap.add_argument("--minutes", type=float, default=5)
    ap.add_argument("--json")
    ap.add_argument("--log", help="the whole serial log")
    ap.add_argument("--mask", type=lambda v: int(v, 0), default=0xFFFFFFFF,
                    help="cycle_screens for the run (bit i = cycle_list id i; default: every one the CYD has)")
    a = ap.parse_args()
    pw = os.environ.get("QRP_ADMIN_PW")
    if not pw:
        raise SystemExit("set QRP_ADMIN_PW")
    a.ip = resolve(a.ip)
    dev = Device(a.ip, pw)
    saved = {k: v for k, v in dev.get("/api/config").items() if k in CYCLE_KEYS}

    lines, stop = [], threading.Event()
    t = threading.Thread(target=read_serial, args=(a.port, lines, stop), daemon=True)
    t.start()
    time.sleep(3)
    wait_up(dev)
    low = {"heap_free": 1 << 30, "largest_block": 1 << 30}
    by_page = {}  # ui_page -> lowest heap_free / largest_block seen while it was open
    try:
        # cycling stops while the screen sleeps: no sleep during the run (timeout 0 = manual sleep only)
        dev.post("/api/config/save", {"cycle_en": True, "cycle_screens": a.mask, "cycle_s": 10, "timeout": 0})
        start = time.time()
        end = start + a.minutes * 60
        n = 0
        backup_at = []  # uptime (s) at each backup step, to match against heap_min_where
        backup_pw = "stress " + secrets.token_hex(6)  # a throwaway passphrase for the backup step
        while time.time() < end:
            n += 1
            try:
                st = dev.get("/api/status")
                m = st.get("mem", {})
                for k in low:
                    if k in m:
                        low[k] = min(low[k], m[k])
                page = by_page.setdefault(str(st.get("ui_page")), {"samples": 0, "heap_free": 1 << 30,
                                                                  "largest_block": 1 << 30})
                page["samples"] += 1
                for k in ("heap_free", "largest_block"):
                    if k in m:
                        page[k] = min(page[k], m[k])
                if n % 3 == 0:
                    dev.get("/api/config")
                    dev.get("/api/cycle_list")
                if n % 15 == 0:
                    dev.get("/api/cloud_ota/check", timeout=30)
                if n % 80 == 0:  # ~3 minutes
                    backup_at.append(st.get("uptime"))
                    env = json.loads(dev.post("/api/backup/secrets", {"passphrase": backup_pw}, 30))["secrets"]
                    r = json.loads(dev.post("/api/backup/restore", {"passphrase": backup_pw, "secrets": env}, 30))
                    if r.get("status") != "success":
                        lines.append(f"[stress] backup restore answered {r.get('status')}")
            except Exception as e:  # a refused request under load is data too
                lines.append(f"[stress] request failed: {e}")
            time.sleep(2)
    finally:
        try:
            dev.post("/api/config/save", saved)
        except Exception as e:
            print(f"WARNING: cycling settings not restored ({e}); they were {saved}", file=sys.stderr)
    time.sleep(3)
    final = dev.get("/api/status")
    stop.set()
    t.join(2)
    if a.log:
        with open(a.log, "w") as f:
            f.write("\n".join(lines) + "\n")

    jobs = {}
    for line in lines:
        m = JOB.search(line)
        if m:
            j = jobs.setdefault(m.group(1), {"runs": 0, "min_free": 1 << 30, "min_largest": 1 << 30})
            j["runs"] += 1
            j["min_free"] = min(j["min_free"], int(m.group(2)))
            j["min_largest"] = min(j["min_largest"], int(m.group(3)))
    mem = final.get("mem", {})
    out = {
        "minutes": a.minutes,
        "backup_at_s": backup_at,
        "jobs": jobs,
        "polled_low": low,
        "by_page": by_page,  # ui::LocalPage numbers (src/ui/ui.h)
        "heap_min_free": mem.get("heap_min_free"),  # the lowest measured (v0.4; before: heap_min_worst's figure)
        "heap_min_worst": mem.get("heap_min_worst"),  # ESP-IDF's per-region sum: a worst case only
        "alloc_failed": mem.get("alloc_failed"),
        "heap_min_where": mem.get("low"),  # when, on which page, during which job and NetLock holder
        "largest_block_min": mem.get("largest_block_min"),
        "lvgl_max_used": mem.get("lvgl_max_used"),
        "lvgl_total": mem.get("lvgl_total"),
        "lvgl_page_peak": mem.get("lvgl_page_peak"),
        "stack_free": mem.get("stack_free"),
        "web_refused": mem.get("web_refused"),
        # every reset after the one at the start, and panics
        "crashes": [line for line in lines if CRASH.search(line)][1:],
        "failed_requests": [line for line in lines if line.startswith("[stress]")],
        "restored": saved,
    }
    print(json.dumps(out, indent=1))
    if a.json:
        with open(a.json, "w") as f:
            json.dump(out, f, indent=1)


if __name__ == "__main__":
    main()
