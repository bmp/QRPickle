#!/usr/bin/env python3
"""Serves the web console as the CYD gets it (data/www bundled by scripts/console_bundle.py into a temporary folder)
with a mock /api (demo data, no device, no secrets).

Used by capture.mjs to regenerate docs/screenshots/. Run from the repo root:
    python3 -I tools/webui_screenshots/mock_server.py [port]
"""
import json
import os
import re
import shutil
import sys
import tempfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import console_bundle  # noqa: E402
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
          "edition": "standard", "options": ["openweather", "aprs_msg", "psk", "satellites", "bme280", "sd"],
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
APRS_MESSAGES = [{"from": "N0CALL-9", "text": "QSY to 145.500, see you there"},
                 {"from": "N0CALL-7", "text": "Activating VU/KA-001 at 0600z"}]
TYPES = {".html": "text/html", ".js": "application/javascript", ".css": "text/css", ".json": "application/json"}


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
            # SD card (v0.3.6): a 32 GB card with a few screenshots (System Info)
            "/api/sd": lambda: {"slot": True, "present": True, "fat": "FAT32", "total_mb": 30436, "free_mb": 30412,
                                "files": 12, "last": "qrpickle-20261205T091530-v0.3.6.bmp", "last_ok": True},
            "/api/sd/list": lambda: {"files": [f"qrpickle-20261205T0{9 + i // 6}{i % 6}{i % 6}12-v0.3.6.bmp"
                                               for i in range(12)], "total": 12},
        }
        if url.path in routes:
            return self.send(routes[url.path]())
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
