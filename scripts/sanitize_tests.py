#!/usr/bin/env python3
"""Run the native unit tests under AddressSanitizer + UndefinedBehaviorSanitizer (clang).

`pio test -e native` builds with the host gcc, whose sanitizer runtime isn't installed everywhere; this
builds each suite with clang instead. The suites (test_filter) and the host-safe sources
(build_src_filter) come from platformio.ini's [env:native], so nothing is listed twice.
Needs Unity and ArduinoJson from `pio test -e native` (run it once).

    python3 -I scripts/sanitize_tests.py [suite ...]
"""

import configparser
import glob
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, ".pio", "sanitize")
LIBS = os.path.join(ROOT, ".pio", "libdeps", "native")
FLAGS = ["-std=c++17", "-g", "-O1", "-DUNIT_TEST", "-fsanitize=address,undefined",
         "-fno-sanitize-recover=undefined", "-fno-omit-frame-pointer"]


def native_env():
    ini = configparser.ConfigParser(inline_comment_prefixes=(";",), interpolation=None)
    ini.read(os.path.join(ROOT, "platformio.ini"))
    env = ini["env:native"]
    suites = [s.strip() for s in env["test_filter"].splitlines() if s.strip()]
    sources = [os.path.join("src", s) for s in re.findall(r"\+<([^>]+)>", env["build_src_filter"])]
    return suites, sources


def main():
    cxx = os.environ.get("CXX", "clang++")
    unity, aj = os.path.join(LIBS, "Unity", "src"), os.path.join(LIBS, "ArduinoJson", "src")
    if not (os.path.isdir(unity) and os.path.isdir(aj)):
        sys.exit("Unity/ArduinoJson missing: run  pio test -e native  once first")
    suites, sources = native_env()
    if len(sys.argv) > 1:
        suites = sys.argv[1:]
    os.makedirs(BUILD, exist_ok=True)
    failed = []
    for suite in suites:
        exe = os.path.join(BUILD, suite)
        cmd = [cxx, *FLAGS, "-Isrc", "-Iinclude", f"-I{unity}", f"-I{aj}",
               *sorted(glob.glob(os.path.join("test", suite, "*.cpp"))), *sources,
               os.path.join(unity, "unity.c"), "-o", exe]
        b = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        if b.returncode:
            print(f"{suite}: BUILD FAILED\n{b.stderr[-2000:]}")
            failed.append(suite)
            continue
        r = subprocess.run([exe], cwd=ROOT, capture_output=True, text=True)
        tail = (r.stdout + r.stderr).strip().splitlines()
        if r.returncode:
            print(f"{suite}: FAILED\n" + "\n".join(tail[-40:]))
            failed.append(suite)
        else:
            print(f"{suite}: {tail[-2] if len(tail) > 1 else 'ok'}")
    print("sanitizers: " + ("FAILED " + " ".join(failed) if failed else f"all {len(suites)} suites clean"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
