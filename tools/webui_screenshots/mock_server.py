#!/usr/bin/env python3
"""Serves the web console as the CYD gets it (data/www bundled by scripts/console_bundle.py into a temporary folder)
with a mock /api (demo data, no device, no secrets).

Used by capture.mjs to regenerate docs/screenshots/. Run from the repo root:
    python3 -I tools/webui_screenshots/mock_server.py [port]
"""
import json
import math
import os
import time
import re
import shutil
import sys
import tempfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import console_bundle  # noqa: E402

# The edition the mock plays (docs/features.toml): QRP_MOCK_EDITION=<edition id>, default the default edition.
import gen_features  # noqa: E402

_FEATURES = gen_features.load()
EDITION_OPTIONS = {e["id"]: [o["id"].lower() for o in _FEATURES["option"] if e["id"] in o["editions"]]
                   for e in _FEATURES["edition"]}
EDITION = os.environ.get("QRP_MOCK_EDITION", next(e["id"] for e in _FEATURES["edition"] if e.get("default")))
if EDITION not in EDITION_OPTIONS:
    sys.exit("QRP_MOCK_EDITION: one of " + ", ".join(EDITION_OPTIONS))
import gen_console  # noqa: E402

WWW = os.path.join(tempfile.mkdtemp(prefix="qrp-mock-"), "www")
shutil.copytree(os.path.join(ROOT, "data", "www"), WWW)
console_bundle.stage(WWW, gen_console.build(ROOT))
with open(os.path.join(ROOT, "src", "core", "metadata.h"), encoding="utf-8") as f:
    FW_VERSION = re.search(r'FW_VERSION\s*=\s*"([^"]+)"', f.read()).group(1)
# What cycling can show: read from the firmware's one list (src/core/cycle_list.h), not copied here.
with open(os.path.join(ROOT, "src", "core", "cycle_list.h"), encoding="utf-8") as f:
    CYCLE_LIST = [{"id": int(i), "name": n}
                  for i, n in re.findall(r'\{(\d+), Target::\w+, -?\d+, "([^"]+)"\}', f.read())]

META = {"fw_name": "QRPickle", "fw_version": FW_VERSION, "author_call": "VU3GLJ"}
CONFIG = {
    **META,
    "callsign": "VU3GLJ", "host_name": "qrpickle", "grid": "MK82tw", "ssid": "Shack-WiFi",
    "wifi_list": [{"ssid": "Shack-WiFi", "password": "", "password_set": True},
                  {"ssid": "Phone-Hotspot", "password": "", "password_set": True}],
    # Demo tails ("xy"): the screenshots never show a real secret's ending.
    "password": "", "password_set": True, "password_tail": "xy", "apikey": "", "apikey_set": True, "apikey_tail": "xy",
    "lat": 12.92, "lon": 77.60, "offset": 5.5, "brightness": 180, "auto_bright": False,
    "theme_id": 0, "timeout": 5, "fc_slots": 15,
    "dx_url_p": "dxspider.co.uk", "dx_port_p": 7300, "dx_url_s": "gb7djk.dxcluster.net", "dx_port_s": 7300,
    "aprs_en": True, "aprs_pass": "", "aprs_pass_set": True, "aprs_ssid": 7,
    "aprs_cmt": "QRPickle on the CYD", "aprs_icn": "/[", "aprs_watch": "VU2ABC-9,VU3XYZ",
    "aprs_macros": ["QRT. Packing up gear.", "CQ POTA, spotting active now.", "All OK, monitoring frequency.",
                    "Changing bands shortly.", "Testing APRS-IS link."],
    "hamalert_pass": "", "hamalert_pass_set": True, "hamalert_pass_tail": "xy",
    "latlon_set": True, "alt_m": 920, "alt_set": True, "wx_src": 0, "tz_auto": True, "psk_en": True, "psk_win": 60,
    "band_groups": 31, "solar_url": "",
    "cycle_en": True, "cycle_screens": 0x4B, "cycle_s": 15, "cycle_order": "2,0,1,3,4,5,6",
    "space_url": "", "sat_categories": 15, "sat_min_el": 10, "pass_alert_en": True, "pass_alert_min": 30,
}
LOGOS = {"left": {"custom": True, "w": 60, "h": 45}, "right": {"custom": False}}
PROFILES = {
    "Home": {},
    "Field_Day": {"ssid": "Phone-Hotspot", "aprs_ssid": 9, "aprs_icn": "\\F", "theme_id": 1, "timeout": 2},
    "SOTA_Portable": {"ssid": "Phone-Hotspot", "aprs_ssid": 7, "aprs_icn": "/;", "theme_id": 5, "brightness": 255},
}
STATUS = {**META, "web_files": FW_VERSION,
          "tz": {"known": True, "name": "Asia/Kolkata", "offset_s": 19800, "in_use_min": 330},
          "wx": {"source": "Open-Meteo", "elevation_m": 914},
          "uptime": 5321, "heap": 95064, "rssi": -55, "ip": "192.168.1.50", "mdns_name": "qrpickle",
          "sensor_online": True,
          "temp": 28.5, "humidity": 51.7, "pressure": 913.6,
          "edition": EDITION, "options": EDITION_OPTIONS[EDITION],
          "attention": ["update"], "board": {"id": "2432S028R-2USB", "decision": "detected", "warn_mismatch": False},
          "fresh": {k: {"age_s": a, "fails": f, "state": st} for k, a, f, st in (
              ("weather", 480, 0, "FRESH"), ("solar", 720, 0, "FRESH"), ("feed", 3000, 0, "FRESH"),
              ("pota", 0, 0, "NONE"), ("sota", 0, 0, "NONE"), ("dx", 30, 0, "FRESH"),
              ("hamalert", 9000, 4, "FAILING"), ("aprs", 12, 0, "FRESH"),
              ("ota_check", 600, 0, "FRESH"), ("psk", 360, 0, "FRESH"))},
          "mem": {"heap_free": 95064, "largest_block": 61428},
          "ver_lvgl": "v9.6.0", "ver_json": "v7.4.3", "ver_core": "v3.3.13", "ver_idf": "5.5.6.261115"}
BOARD = {"id": "2432S028R-2USB", "model": "ESP32-2432S028R", "name": "ESP32-2432S028R (2.8\", USB-C + micro-USB)",
         "status": "tested", "decision": "detected", "decision_code": "detected", "setting": "2432S028R-2USB",
         "setting_unknown": False, "warn_mismatch": False, "readable": True, "rddid": "8181B3", "rdid4": "FFFFFF",
         "rdid4_indexed": "FFFFFF", "probes": {"i2c": -1, "xpt_own": -1, "xpt_shared": -1},
         "candidates": ["2432S028R-2USB"], "backlight_on": True, "touch_on": True, "sensors_on": True,
         "touch_note": "", "fw": FW_VERSION, "sensor": "bme280-76",
         # v0.3.3: a calibrated resistive screen (the Touch calibration card)
         "touch_cal": {"resistive": True, "calibrated": True, "code": "3815.287.214.3792.0",
                       "x_min": 3815, "x_max": 287, "y_min": 214, "y_max": 3792, "swap": False}}
CLOUD_OTA = {"available": False, "latest_ver": FW_VERSION, "notes": "", "local_ver": FW_VERSION}
# The CYD's screen pages (v0.4 phase 2, /api/screen; shapes: src/services/web_data.cpp). Placeholder calls only.
BAND_RATINGS = [("160m", 1, 2), ("80m", 1, 3), ("60m", 2, 3), ("40m", 2, 3), ("30m", 3, 3), ("20m", 3, 3),
                ("17m", 3, 2), ("15m", 3, 2), ("12m", 2, 1), ("10m", 2, 1), ("6m", 4, 5)]


def screens():
    now = int(time.time())
    spots = [["dx", "01:42", "N1CALL", 14074.0, "FT8", "", "CQ DX", "N2CALL", 6400, "20m"],
             ["pota", "01:41", "N3CALL", 14285.0, "SSB", "US-0001", "QRP", "", 1240, "20m"],
             ["sota", "01:39", "N4CALL", 7032.0, "CW", "W0/XX-001", "", "", -1, "40m"],
             ["ha", "01:38", "N5CALL", 21074.0, "FT8", "DXCC", "your trigger", "", 8100, "15m"],
             ["dx", "01:36", "N6CALL", 18100.0, "FT4", "", "", "N7CALL", 3900, "17m"],
             ["pota", "01:33", "N8CALL", 7145.0, "SSB", "US-0002", "", "", 820, "40m"]]
    now_wx = {"t": 24.1, "h": 61, "p": 1011.0, "ws": 3.2, "wd": 315, "cl": 40, "d": "Partly cloudy", "loc": "",
              "rise": now - 20000, "set": now + 22000, "at": now - 480}
    forecast = [[now + 3 * 3600 * (i + 1), 24 + i % 5, (i * 13) % 70, 2.0 + i, "02d"] for i in range(8)]
    near = [["N0CALL-13", 6.2, 300, 26.0, 58, 1010.2, 2.5, 270],
            ["N1CALL-13", 14.8, 900, None, None, 1008.9, None, None]]
    vhf = [["6m Es Europe", "Band Closed"], ["2m Es North America", "Band Closed"]]
    solar = {"sfi": 162, "ssn": 128, "a": 8, "k": 2, "aurora": 1, "wind": 412, "bz": -1.2, "xray": "B5.4",
             "geomag": "QUIET", "noise": "S1-S2", "muf": "NoRpt", "updated": now - 3600, "vhf": vhf}
    psk = [["N1CALL", "20m", "FT8", -18, 11240, now - 240], ["N2CALL", "20m", "FT8", -9, 6820, now - 360],
           ["N3CALL", "15m", "FT8", -12, 6410, now - 720], ["N4CALL", "20m", "FT8", -21, 9050, now - 1200]]
    passes = [["ISS", now + 3600, now + 3900, now + 4200, 63, 225, 45, 0],
              ["SO-50", now + 7000, now + 7350, now + 7700, 34, 180, 20, 0],
              ["AO-91", now + 12000, now + 12270, now + 12540, 18, 300, 120, 0]]
    events = [[1, now + 86400, now + 3 * 86400, "ISS SSTV event", "PD120 images", 145800000, "SSTV", True]]
    stations = [["N0CALL-9", "car", 12.6, 35, "45 km/h", "mobile", 120, True],
                ["N1CALL", "house", 14.8, 250, "", "home station", 300, False],
                ["N2CALL-7", "handheld", 21.3, 120, "", "", 540, False]]
    # Weather › Local's 12 h (one row per 15 min, oldest first; tenths of °C, % and hPa): a warm afternoon cooling off
    hist = [[round(10 * (24 + 5 * math.sin(i / 47 * math.pi))), round(10 * (60 - 10 * math.sin(i / 47 * math.pi))),
             round(10 * (909.5 - 1.5 * i / 47))] for i in range(48)]
    return {
        "spots": {"dx": 4, "pota": {"at": 95, "failed": False}, "sota": True, "ha": True, "rows": spots},
        "weather": {"local": {"t": 28.5, "h": 52, "p": 908.4}, "alt": 914, "src": "Open-Meteo", "now": now_wx,
                    "fc": forecast, "near": near, "hist": hist, "hist_age": 300},
        "bands": {"has": True, "own": False, "at": now - 720, "failed": 0, "next_sun": now + 22000, "rising": False,
                  "storm": False, "bands": [list(b) for b in BAND_RATINGS], "groups": [], "solar": solar},
        "psk": {"has": True, "n": 23, "capped": False, "countries": 14, "fetching": False, "refused": False,
                "failed": False, "next": 180, "rows": psk},
        "sats": {"feed": True, "at": now - 3000, "failed": 0, "gen": now - 9000, "passes_at": now - 600,
                 "computing": False, "passes": passes, "events": events},
        "aprs": {"on": True, "st": stations},
    }


# The Battery page (/api/battery; shape: src/services/web_server.cpp), 12 h of readings on the 2.5 Ah test pack.
BATTERY = {"fitted": True, "history_available": True, "mv": 3912, "ma10": 3415, "percent": 68, "minutes_left": 262,
           "lowest_mv": 3896, "lowest_ago_s": 2400, "used_mah": 1180, "charged_mah": 410, "slot_s": 300,
           "newest_age_s": 120, "slots_mv": [4100 - 2 * i for i in range(144)], "slots_ma10": [3400] * 144}

APRS_MESSAGES = [{"from": "N0CALL-9", "text": "QSY to 145.500, see you there"},
                 {"from": "N0CALL-7", "text": "Activating VU/KA-001 at 0600z"}]
TYPES = {".html": "text/html", ".js": "application/javascript", ".css": "text/css", ".json": "application/json"}


def grid6(lat, lon):
    """Maidenhead locator, 6 characters (as sun::latlon_to_grid)."""
    lon, lat = lon + 180, lat + 90
    return (chr(65 + int(lon // 20)) + chr(65 + int(lat // 10)) + str(int(lon % 20 // 2)) + str(int(lat % 10))
            + chr(97 + int(lon % 2 * 12)) + chr(97 + int(lat % 1 * 24)))


def demo_trace():
    """The SD movement trace (gps_trace.cpp's columns): a made-up walk, then a drive two hours later, near Nandi
    Hills (the screenshot build's demo trips, gps_trace.cpp): nowhere near anyone's home station."""
    lines, t, up = ["uptime_s,utc,lat,lon,grid,speed_kn,course_deg"], 1797408000, 600
    lat, lon = 13.3702, 77.6835
    for i in range(12):  # a walk, 30 s apart
        lat, lon = lat + 0.00012, lon + 0.00008 * (1 if i % 4 < 2 else -1)
        lines.append(f"{up},{t},{lat:.6f},{lon:.6f},{grid6(lat, lon)},{2.5 + i % 3 * 0.4:.1f},{30 + i * 5 % 40:.1f}")
        t, up = t + 30, up + 30
    t, up = t + 7200, up + 7200
    lat, lon = 13.2600, 77.5900
    for i in range(80):  # a drive, 30 s apart, bending north-east
        a = i / 80 * 1.2
        lat, lon = lat + 0.0012 * math.cos(a), lon + 0.0012 * math.sin(a) + (0.0003 if i % 7 == 3 else 0)
        lines.append(f"{up},{t},{lat:.6f},{lon:.6f},{grid6(lat, lon)},{18 + (i * 7) % 22:.1f},{math.degrees(a):.1f}")
        t, up = t + 30, up + 30
    return "\n".join(lines) + "\n"


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, body, ctype="application/json", code=200):
        data = body if isinstance(body, bytes) else (body if isinstance(body, str) else json.dumps(body)).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        url = urlparse(self.path)
        q = parse_qs(url.query)
        routes = {
            "/api/config": lambda: CONFIG,
            "/api/status": lambda: STATUS,
            "/api/profiles": lambda: list(PROFILES),
            "/api/cloud_ota/check": lambda: CLOUD_OTA,
            "/api/aprs/messages": lambda: APRS_MESSAGES,
            "/api/logos": lambda: LOGOS,
            "/api/board": lambda: BOARD,
            "/api/cycle_list": lambda: CYCLE_LIST,
            "/api/battery": lambda: BATTERY,
            "/api/gps/traces": lambda: {"state": "waiting for movement", "motion": "still", "writes": 0, "failures": 0,
                                        "path": "/qrpickle/gps_trace.csv", "trip_gap_s": 600, "recent": []},
            # SD card (v0.3.6): a 32 GB card with a few screenshots (System Info)
            "/api/sd": lambda: {"slot": True, "present": True, "fat": "FAT32", "total_mb": 30436, "free_mb": 30412,
                                "files": 12, "last": "qrpickle-20261205T091530-v0.3.6.bmp", "last_ok": True},
            "/api/sd/list": lambda: {"files": [f"qrpickle-20261205T0{9 + i // 6}{i % 6}{i % 6}12-v0.3.6.bmp"
                                               for i in range(12)], "total": 12},
        }
        if url.path in routes:
            return self.send(routes[url.path]())
        if url.path == "/api/sd/file" and q.get("name", [""])[0] == "gps_trace.csv":
            return self.send(demo_trace(), "text/csv")
        if url.path == "/api/screen":
            page = screens().get(q.get("id", [""])[0])
            return self.send(page) if page is not None else self.send({"status": "not_found"}, code=404)
        if url.path == "/api/profiles/get":
            name = q.get("name", [""])[0]
            if name in PROFILES:
                return self.send({k: v for k, v in {**CONFIG, **PROFILES[name]}.items() if k not in META})
            return self.send({"status": "not_found"}, code=404)
        path = os.path.normpath(os.path.join(WWW, "index.html" if url.path == "/" else url.path.lstrip("/")))
        if path.startswith(WWW) and os.path.isfile(path):
            with open(path, "rb") as f:
                return self.send(f.read(), TYPES.get(os.path.splitext(path)[1], "application/octet-stream"))
        self.send({"status": "not_found"}, code=404)

    def do_POST(self):
        self.send({"status": "success"})


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
