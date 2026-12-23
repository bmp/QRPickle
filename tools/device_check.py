#!/usr/bin/env python3
"""Automated on-device health check for QRPickle: N restarts, each checked for boot, WiFi, NTP, watchdog, panic.

USB (default): resets the board through the serial port (RTS -> EN, DTR high = normal boot), captures the
serial log for each boot (secrets masked; survives USB re-enumeration). Needs pyserial (bundled with
PlatformIO: ~/.platformio/penv/bin/python).
WiFi (--wifi, no cable, e.g. a CYD in its box on the battery): restarts it with POST /api/system/reboot and
reads /api/status after each boot: answered = WiFi up, time_source NTP, reset_reason (software expected;
watchdog, panic or brownout fail), no crash record. QRP_ADMIN_PW in the environment.

Usage: python3 -I tools/device_check.py [--port /dev/ttyUSB0] [--cycles 5] [--secs 40]
                                        [--log out.log] [--max-wdt N]
       QRP_ADMIN_PW=... python3 -I tools/device_check.py --wifi [--host qrpickle.local] [--cycles 5] [--secs 90]
Exit code 0 = pass (no panics, WDT resets <= --max-wdt, every boot reached WiFi).
"""
import argparse
import json
import os
import re
import socket
import sys
import time
import urllib.request

MASK = re.compile(r'(appid=|pass(?:word|code)?\s*[:=]\s*)(?!\*\*\*\*)[^ &\s]+', re.I)
CHECKS = {
    'boot': re.compile(r'All operational tasks successfully scheduled'),
    'wifi': re.compile(r'\[Wi-Fi\] Network Link Stable'),
    'ntp':  re.compile(r'NTP Synchronization Successful'),
    'wdt':  re.compile(r'rst:0x(?:7|8|f) '),          # TG0WDT, TG1WDT, RTCWDT
    'panic': re.compile(r'Guru Meditation|Backtrace:|abort\(\) was called|Stack canary|stack overflow'),
    'brownout': re.compile(r'Brownout detector'),
}

def open_port(port):
    import serial  # only the USB mode needs pyserial
    for _ in range(40):
        try:
            # DTR/RTS low BEFORE opening: on the CYD they drive EN and IO0 (BOOT), and BOOT held 5 s at start
            # is QRPickle's factory reset (a capture with DTR left on erased the owner's settings, 2026-12-04).
            s = serial.Serial()
            s.port, s.baudrate, s.timeout = port, 115200, 0.2
            s.dtr = False
            s.rts = False
            s.open()
            return s
        except Exception:
            time.sleep(0.5)
    sys.exit(f'port {port} unavailable')

# esp_reset_reason_t (ESP-IDF esp_system.h)
RST_SW, RST_PANIC, RST_WDT, RST_BROWNOUT = 3, 4, (5, 6, 7), 9


def wifi_check(a):
    pw = os.environ.get('QRP_ADMIN_PW') or sys.exit('set QRP_ADMIN_PW')
    try:
        ip = socket.getaddrinfo(a.host, 80, socket.AF_INET)[0][4][0]  # resolved once: per-request lookups stall
    except OSError:
        sys.exit(f"{a.host} doesn't resolve; give --host <ip>")
    mgr = urllib.request.HTTPPasswordMgrWithDefaultRealm()
    mgr.add_password(None, f'http://{ip}/', 'admin', pw)
    op = urllib.request.build_opener(urllib.request.HTTPDigestAuthHandler(mgr))

    def status():
        try:
            with op.open(f'http://{ip}/api/status', timeout=8) as r:
                return json.load(r)
        except (OSError, ValueError):
            return None

    rows = []
    for c in range(1, a.cycles + 1):
        asked = time.time()
        try:
            op.open(urllib.request.Request(f'http://{ip}/api/system/reboot', method='POST', data=b''), timeout=8)
        except OSError:
            pass  # it may drop the connection while restarting
        time.sleep(8)
        r = {'boot': 0, 'wifi': 0, 'ntp': 0, 'wdt': 0, 'panic': 0, 'brownout': 0}
        end = time.time() + a.secs
        while time.time() < end:
            d = status()
            # a new boot only: up for less time than since the request (an ignored request must not pass)
            if d and d.get('uptime', 1e9) <= time.time() - asked + 2:
                r['boot'] = r['wifi'] = 1
                rr = d.get('reset_reason')
                r['wdt'] = int(rr in RST_WDT)
                r['panic'] = int(rr == RST_PANIC or bool(d.get('crash')))
                r['brownout'] = int(rr == RST_BROWNOUT)
                if d.get('time_source') == 'NTP' and d.get('time_valid'):
                    r['ntp'] = 1
                    break
            time.sleep(3)
        rows.append(r)
        print(f'cycle {c}: {r}', flush=True)
    return rows, 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--wifi', action='store_true', help='restart and check over WiFi instead of USB')
    ap.add_argument('--host', default='qrpickle.local')
    ap.add_argument('--port', default='/dev/ttyUSB0')
    ap.add_argument('--cycles', type=int, default=5)
    ap.add_argument('--secs', type=float, default=40)
    ap.add_argument('--log', default='device_check.log')
    ap.add_argument('--max-wdt', type=int, default=None, help='default: cycles // 3')
    a = ap.parse_args()
    max_wdt = a.cycles // 3 if a.max_wdt is None else a.max_wdt
    if a.wifi:
        results, glitches = wifi_check(a)
        report(results, glitches, max_wdt)
    s = open_port(a.port)
    results, glitches, t0 = [], 0, time.time()
    with open(a.log, 'w', buffering=1) as f:  # line-buffered: readable while running
        for c in range(1, a.cycles + 1):
            s.dtr = False; s.rts = True; time.sleep(0.1); s.rts = False
            f.write(f'===== CYCLE {c} =====\n')
            counts = {k: 0 for k in CHECKS}
            end, buf = time.time() + a.secs, b''
            while time.time() < end:
                try:
                    buf += s.read(4096)
                except Exception:
                    glitches += 1
                    f.write('===== USB GLITCH, reopening =====\n')
                    try: s.close()
                    except Exception: pass
                    time.sleep(1); s = open_port(a.port); continue
                *lines, buf = buf.split(b'\n')
                for ln in lines:
                    txt = MASK.sub(r'\1<MASKED>', ln.decode('utf-8', 'replace').rstrip('\r'))
                    f.write(f'{time.time()-t0:7.1f} {txt}\n')
                    for k, rx in CHECKS.items():
                        if rx.search(txt): counts[k] += 1
            f.flush()
            results.append(counts)
    s.close()
    report(results, glitches, max_wdt)


def report(results, glitches, max_wdt):
    print(f'{"boot":>4} {"ok":>3} {"wifi":>4} {"ntp":>3} {"wdt":>3} {"panic":>5}')
    for i, r in enumerate(results, 1):
        print(f'{i:>4} {r["boot"]:>3} {r["wifi"]:>4} {r["ntp"]:>3} {r["wdt"]:>3} {r["panic"]:>5}')
    wdt = sum(r['wdt'] for r in results); panics = sum(r['panic'] for r in results)
    no_wifi = sum(1 for r in results if r['wifi'] == 0)
    brown = sum(r['brownout'] for r in results)
    ok = panics == 0 and wdt <= max_wdt and no_wifi == 0
    print(f'TOTAL wdt={wdt} (max {max_wdt}) panics={panics} boots_without_wifi={no_wifi} '
          f'brownouts={brown} usb_glitches={glitches} -> {"PASS" if ok else "FAIL"}')
    sys.exit(0 if ok else 1)

if __name__ == '__main__':
    main()
