#!/usr/bin/env python3
"""Capture every screen of the CYD in every theme, as PNGs plus an HTML gallery (and a diff report).

Needs the screenshot firmware (never released): `pio run -e cyd-screens -t upload`.

    QRP_ADMIN_PW=... python3 -I tools/device_screens.py --ip 192.168.0.4 \
        --out shots/after [--compare shots/before] [--themes 0,6] [--pages 0,1]

Everything goes over WiFi (no serial: opening the port resets the board, and a weak USB cable can
drop it). The device renders a screenshot in 12 bands of 20 rows (src/core/screen_tools.h); the
tool requests and downloads each band and stitches them together.
"""
import argparse
import socket
import hashlib
import html
import http.client
import secrets
import os
import struct
import sys
import time
import re
import zlib


W, H = 320, 240
PAGES = ["dashboard", "weather", "network", "settings", "spots", "xota", "aprs", "aprs_radar",
         "aprs_msg", "band_cond", "hamalert", "cloud_ota", "satellites", "psk", "map", "system", "gps"]
THEMES = ["classic", "field_red", "slate_dark", "light", "terminal_green", "eink_light", "eink_dark"]

# Screens beyond the pages: (page, taps, settle seconds). Taps are screen coordinates (320 x 240,
# status bar included) sent to /api/debug/tap. "splash" is special (see capture_splash).
SHOTS = {
    "weather_openweather": (1, [(120, 35)], 3),  # the ONLINE tab (four tabs of 80 px since v0.3.3)
    "weather_forecast": (1, [(200, 35)], 3),
    "weather_nearby": (1, [(280, 35)], 3),
    "xota_sota": (5, [(240, 35)], 8),
    "aprs_messages": (6, [(160, 35)], 3),
    "aprs_beacon": (6, [(267, 35)], 3),
    "aprs_radar_picked": (7, [(265, 52)], 3),  # the radar's first list row (v0.4): its details
    "band_solar": (9, [(120, 36)], 3),  # four tabs of 80 px since v0.3.3
    "band_vhf": (9, [(200, 36)], 3),
    "band_guide": (9, [(280, 36)], 3),
    "satellites_pass": (12, [(100, 70)], 3),  # the first pass row
    "satellites_events": (12, [(160, 36)], 3),
    "satellites_guide": (12, [(267, 36)], 3),
    "map_greyline": (14, [(53, 36)], 3),  # the page keeps its last tab: capture each one
    "map_iss": (14, [(160, 36)], 3),  # world map tabs (v0.3.6): three of 106 px
    "map_psk": (14, [(267, 36)], 3),
    "menu": (0, [(14, 12)], 2),
    # The Status panel (v0.4): the status button, 28 px wide, 35 px left of the right edge; closed again with
    # /api/debug/close_dialogs. status_storm shows the thunderstorm row and the amber dot too.
    "status_panel": (0, [(271, 12)], 2),  # closed again with its X (CLOSE_MENU) before the next shot
    "status_panel_band": (9, [(271, 12)], 3),  # over the heaviest page (LVGL pool check, 2026-12-08)
    "network_scan": (2, [(245, 200)], 10),
    "settings_keyboard": (3, [(130, 72)], 3),
    "splash": (None, [], 0),
    # Touch calibration (v0.3.3): opened by its own debug calls (CALLS), not by taps; the screenshot build
    # opens the check step with sample taps, as real taps on the crosses can't be simulated.
    "touch_cal_cross": (None, [], 2),
    "touch_cal_check": (None, [], 2),
    "settings_touch": (None, [], 2),
    "weather_storm": (None, [], 3),  # a forced thunderstorm alert on the ONLINE tab (v0.3.3)
    "factory_reset": (None, [], 2),  # the BOOT countdown dialog over the dashboard (v0.3.3; nothing erased)
    "board_check_pattern": (None, [], 2),  # the board check's test pattern (v0.3.4; set from the USB page)
    "board_check_colours": (None, [], 2),  # and its colour squares
    "status_storm": (None, [], 3),  # the Status panel with a forced thunderstorm alert (v0.4)
    # The board check's dialogs over the dashboard (v0.3.2; opened by /api/debug/board_notice, nothing saved).
    "board_confirm": (None, [], 2),
    "board_mismatch": (None, [], 2),
    "board_report_code": (None, [], 2),
}
# Shots opened by debug calls after the theme is set (dashboard first, so Settings starts fresh).
CALLS = {
    "touch_cal_cross": ["/api/debug/touch_cal?step=cross"],
    "touch_cal_check": ["/api/debug/touch_cal?step=check"],
    "settings_touch": ["/api/debug/screen?page=3", "/api/debug/settings_touch"],
    "weather_storm": ["/api/debug/storm?state=soon", "/api/debug/screen?page=1", "/api/debug/tap?x=120&y=35"],
    "factory_reset": ["/api/debug/screen?page=0", "/api/debug/factory_reset?left=4"],
    "status_storm": ["/api/debug/storm?state=soon", "/api/debug/screen?page=0", "/api/debug/tap?x=271&y=12"],
    "board_check_pattern": ["/api/debug/screen?page=0", "/api/debug/pattern?n=0"],
    "board_check_colours": ["/api/debug/screen?page=0", "/api/debug/colours?n=0"],
    "board_confirm": ["/api/debug/screen?page=0", "/api/debug/board_notice?n=0"],
    "board_mismatch": ["/api/debug/screen?page=0", "/api/debug/board_notice?n=1"],
    "board_report_code": ["/api/debug/screen?page=0", "/api/debug/board_notice?n=2"],
}
# Calls after a CALLS shot, so later shots start clean.
CALLS_AFTER = {"weather_storm": ["/api/debug/storm?state=none"],
               "status_storm": ["/api/debug/close_dialogs", "/api/debug/storm?state=none"],
               "board_check_pattern": ["/api/debug/pattern?n=-1"],
               "board_check_colours": ["/api/debug/colours?n=-1"],
               "board_confirm": ["/api/debug/close_dialogs"],
               "board_mismatch": ["/api/debug/close_dialogs"],
               "board_report_code": ["/api/debug/close_dialogs"]}
CLOSE_MENU = (310, 14)  # the menu's X
# Pages whose tab (or state) the shots change: reset afterwards so later captures start clean.
RESETS = [(1, (53, 35)), (5, (80, 35)), (6, (53, 35)), (9, (53, 36)), (12, (53, 36))]
BAND_ROWS, BANDS = 8, 30  # must match src/core/screen_tools.h


class Device:
    """HTTP client for the CYD that logs in once (Digest auth computed locally and sent with every
    request, so there's no 401 round trip), paces its requests and counts them.

    Gentle on purpose: ~1,200 rapid unauthenticated-then-authenticated requests wedged the CYD's
    network stack once (docs/TASKS.md, "Network stack wedge")."""

    def __init__(self, ip, password, pause=0.08, max_requests=3000):
        self.ip, self.password, self.pause, self.max_requests = ip, password, pause, max_requests
        self.requests = 0
        self.realm = self.nonce = self.opaque = None
        self.nc = 0

    def _challenge(self):
        conn = http.client.HTTPConnection(self.ip, timeout=10)
        conn.request("GET", "/api/status")
        r = conn.getresponse()
        r.read()
        conn.close()
        h = r.getheader("WWW-Authenticate", "")
        p = dict(re.findall(r'(\w+)="?([^",]+)"?', h))
        self.realm, self.nonce, self.opaque, self.nc = p.get("realm"), p.get("nonce"), p.get("opaque"), 0

    def _auth(self, method, path):
        if not self.nonce:
            self._challenge()
        self.nc += 1
        nc, cnonce = f"{self.nc:08x}", secrets.token_hex(8)
        # HTTP Digest auth (RFC 7616) requires MD5: the device's web server speaks Digest MD5 only.
        # Nothing is stored; this only answers the login challenge.
        md5 = lambda x: hashlib.md5(x.encode()).hexdigest()  # noqa: E731
        ha1 = md5(f"admin:{self.realm}:{self.password}")
        resp = md5(f"{ha1}:{self.nonce}:{nc}:{cnonce}:auth:{md5(f'{method}:{path}')}")
        return (f'Digest username="admin", realm="{self.realm}", nonce="{self.nonce}", uri="{path}", '
                f'algorithm=MD5, qop=auth, nc={nc}, cnonce="{cnonce}", response="{resp}"'
                + (f', opaque="{self.opaque}"' if self.opaque else ""))

    def call(self, path, method="GET"):
        """(status, body). A 401 refreshes the nonce once. A 503 or a closed connection (the web server is
        holding back while a download runs, v0.3.6) is asked again a moment later, as the browser does."""
        for attempt in range(10):
            try:
                status, body = self._call(path, method)
            except (ConnectionResetError, http.client.RemoteDisconnected):
                if method != "GET":  # a POST (a tap, a screenshot) may have run: never send it twice
                    raise
                status, body = 503, b""
            if status != 503 or attempt == 9:
                return status, body
            time.sleep(1)
        return status, body

    def _call(self, path, method):
        if self.requests >= self.max_requests:
            raise RuntimeError(f"request budget of {self.max_requests} used up")
        for _ in range(2):
            self.requests += 1
            time.sleep(self.pause)
            conn = http.client.HTTPConnection(self.ip, timeout=10)
            conn.request(method, path, body=b"" if method == "POST" else None,
                         headers={"Authorization": self._auth(method, path)})
            r = conn.getresponse()
            body = r.read()
            conn.close()
            if r.status != 401:
                return r.status, body
            self.nonce = None
        return r.status, body

    def healthy(self):
        try:
            return self.call("/api/status")[0] == 200
        except OSError:
            return False


def capture(dev):
    """One screenshot as RGB565 bytes (W*H*2), or None if a band couldn't be fetched."""
    fb = bytearray()
    for n in range(BANDS):
        dev.call(f"/api/debug/band?n={n}", "POST")
        for _ in range(40):                      # rendering takes a few ms on the main loop
            status, data = dev.call(f"/api/debug/band?n={n}")
            if status == 200:
                break
            time.sleep(0.1)
        else:
            return None
        if len(data) != W * BAND_ROWS * 2:
            return None
        fb += data
    return bytes(fb)


def write_png(path, rgb565):
    raw = bytearray()
    for y in range(H):
        raw.append(0)
        for x in range(W):
            (v,) = struct.unpack_from("<H", rgb565, (y * W + x) * 2)
            r, g, b = (v >> 11) & 0x1F, (v >> 5) & 0x3F, v & 0x1F
            raw += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)
    with open(path[:-4] + ".rgb565", "wb") as f:   # raw copy for exact comparisons
        f.write(rgb565)


def compare(a_dir, b_dir, name):
    """Number of differing pixels between two captures (None if one is missing)."""
    try:
        with open(os.path.join(a_dir, name + ".rgb565"), "rb") as f:
            a = f.read()
        with open(os.path.join(b_dir, name + ".rgb565"), "rb") as f:
            b = f.read()
    except OSError:
        return None
    return sum(1 for i in range(0, len(a), 2) if a[i:i + 2] != b[i:i + 2])


def capture_splash(dev, theme):
    """Reboot into a held splash (/api/debug/splash), capture it, then let startup continue. The
    splash shows the saved theme (a preview theme does not survive the restart)."""
    dev.call(f"/api/debug/screen?page=0&theme={theme}", "POST")  # the theme used while booting
    time.sleep(1)
    try:
        dev.call("/api/debug/splash", "POST")
    except OSError:
        pass  # the device restarts right after answering
    time.sleep(15)
    for _ in range(30):  # wait for WiFi and the web server
        if dev.healthy():
            break
        time.sleep(3)
    dev.nonce = None  # new boot: new Digest nonce
    time.sleep(2)
    px = capture(dev)
    dev.call("/api/debug/splash?release=1", "POST")
    time.sleep(8)
    return px



def resolve(host):
    """The CYD's IPv4 address, looked up once: a lookup per request can stall for seconds (no AAAA)."""
    try:
        return socket.gethostbyname(host)
    except OSError:
        raise SystemExit(f"{host} doesn't resolve; give the CYD's IP with --ip") from None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ip", default="qrpickle.local", help="the CYD (default: its mDNS name)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--compare", help="directory of an earlier capture to diff against")
    ap.add_argument("--themes", default=",".join(str(i) for i in range(len(THEMES))))
    # Settings (3) opens a separate LVGL screen that stays on top of the main one, so pages captured
    # after it would show a stale screen: capture it last.
    ap.add_argument("--pages", default=",".join(str(i) for i in [0, 1, 2] + list(range(4, len(PAGES))) + [3]))
    ap.add_argument("--settle", type=float, default=3.0, help="seconds to wait after opening a page")
    ap.add_argument("--shots", default="", help="extra screens: comma-separated names from SHOTS, or 'all' "
                    "(only for new or changed screens; docs/UI_GUIDE.md)")
    ap.add_argument("--max-requests", type=int, default=3000, help="stop after this many HTTP requests")
    a = ap.parse_args()
    password = os.environ.get("QRP_ADMIN_PW") or sys.exit("set QRP_ADMIN_PW")
    os.makedirs(a.out, exist_ok=True)

    a.ip = resolve(a.ip)
    dev = Device(a.ip, password, max_requests=a.max_requests)

    results = []
    shots = list(SHOTS) if a.shots == "all" else [s for s in a.shots.split(",") if s]
    for s in shots:
        if s not in SHOTS:
            sys.exit(f"unknown shot {s}; known: {', '.join(SHOTS)}")
    pages = [int(x) for x in a.pages.split(",")] if a.pages else []
    for t in (int(x) for x in a.themes.split(",")):
        for s in shots:
            name = f"{t}_{THEMES[t]}__x_{s}"
            page, taps, settle = SHOTS[s]
            px = None
            for attempt in range(1, 4):
                if not dev.healthy():  # busy (xOTA downloads) or rebooting: wait, as for pages
                    time.sleep(30)
                    if not dev.healthy():
                        continue
                try:
                    if s == "splash":
                        px = capture_splash(dev, t)
                    elif s in CALLS:
                        dev.call(f"/api/debug/screen?page=0&theme={t}", "POST")
                        time.sleep(a.settle)
                        for url in CALLS[s]:
                            dev.call(url, "POST")
                            time.sleep(settle)
                        px = capture(dev)
                        for url in CALLS_AFTER.get(s, []):
                            dev.call(url, "POST")
                        dev.call("/api/debug/screen?page=0", "POST")  # leave calibration / Settings
                        time.sleep(1)
                    else:
                        dev.call(f"/api/debug/screen?page={page}&theme={t}", "POST")
                        time.sleep(a.settle)
                        for x, y in taps:
                            dev.call(f"/api/debug/tap?x={x}&y={y}", "POST")
                            time.sleep(settle)
                        px = capture(dev)
                        if s == "menu":  # the menu stays open across page changes: close it
                            dev.call(f"/api/debug/tap?x={CLOSE_MENU[0]}&y={CLOSE_MENU[1]}", "POST")
                            time.sleep(1)
                        if s.startswith("status_panel"):  # a dialog stays over every page: close it
                            dev.call("/api/debug/close_dialogs", "POST")
                        overlay = s in ("menu", "network_scan", "settings_keyboard") or s.startswith("status_panel")
                        if overlay:  # close overlays
                            dev.call("/api/debug/screen?page=0", "POST")
                            time.sleep(1)
                except OSError as e:
                    print(f"  {name}: {e}; retry {attempt}", flush=True)
                    time.sleep(20)
                if px:
                    break
            if px:
                write_png(os.path.join(a.out, name + ".png"), px)
                results.append((name, True, compare(a.compare, a.out, name) if a.compare else None))
                print(name, flush=True)
            else:
                print(f"FAILED {name}", flush=True)
                results.append((name, None, None))
        if shots:
            for page, (x, y) in RESETS:
                dev.call(f"/api/debug/screen?page={page}", "POST")
                time.sleep(1.5)
                dev.call(f"/api/debug/tap?x={x}&y={y}", "POST")
                time.sleep(1)
        for p in pages:
            name = f"{t}_{THEMES[t]}__{p:02d}_{PAGES[p]}"
            if not dev.healthy():                 # never keep hammering a device that stopped answering
                time.sleep(60)
                if not dev.healthy():
                    sys.exit(f"device stopped answering after {dev.requests} requests; stopping at {name}")
            for attempt in range(1, 4):
                try:
                    dev.call(f"/api/debug/screen?page={p}&theme={t}", "POST")
                    time.sleep(a.settle)
                    px = capture(dev)
                except OSError as e:   # WiFi hiccup or device reboot: wait and retry
                    print(f"  {name}: {e}; retrying", flush=True)
                    time.sleep(10)
                    px = None
                if px:
                    write_png(os.path.join(a.out, name + ".png"), px)
                    break
                print(f"  {name}: incomplete capture, retry {attempt}", flush=True)
            else:
                print(f"FAILED {name}", flush=True)
                results.append((name, None, None))
                continue
            diff = compare(a.compare, a.out, name) if a.compare else None
            results.append((name, True, diff))
            print(f"{name}" + (f"  diff={diff} px" if a.compare else ""), flush=True)
    # back to the dashboard in the saved theme
    dev.call("/api/debug/screen?page=0", "POST")

    rows = []
    for name, _ok, diff in results:
        cells = f'<td><img src="{html.escape(name)}.png" width="320"></td>'
        if a.compare:
            cells = (f'<td><img src="{html.escape(os.path.relpath(os.path.join(a.compare, name + ".png"), a.out))}" '
                     f'width="320"></td>' + cells)
        rows.append(f"<tr><th>{html.escape(name)}<br>{'' if diff is None else str(diff) + ' px differ'}"
                    f"</th>{cells}</tr>")
    head = "<tr><th>screen</th>" + ("<th>before</th>" if a.compare else "") + "<th>capture</th></tr>"
    with open(os.path.join(a.out, "index.html"), "w") as f:
        f.write("<!doctype html><meta charset=utf-8><title>QRPickle screens</title>"
                "<style>body{font-family:sans-serif}th{text-align:left;vertical-align:top;padding:4px}"
                "img{border:1px solid #888}</style><table>" + head + "".join(rows) + "</table>")
    failed = sum(1 for _, ok, _ in results if not ok)
    changed = sum(1 for _, ok, d in results if ok and d)
    print(f"DONE: {len(results) - failed} captured, {failed} failed, {dev.requests} requests"
          + (f", {changed} differ from {a.compare}" if a.compare else "") + f" -> {a.out}/index.html")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
