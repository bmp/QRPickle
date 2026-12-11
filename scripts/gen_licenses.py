#!/usr/bin/env python3
"""LICENSES/: the licence text of every third-party component in the firmware, copied from the component itself.

The sources are the libraries PlatformIO fetched (.pio/libdeps/cyd), the toolchain and the frameworks
(~/.platformio/packages, or $PLATFORMIO_CORE_DIR/packages). A component without a licence file of its own gets its
licence header; TFT_eSPI's text is kept in the repository (only its start-up list is copied, the library isn't
fetched). LICENSES/README.md lists each file with the component's version and where its exact source is (the LGPL
components' source offer).

`--check` (scripts/check_licenses.py, before every build and in CI) fails when a file is missing, differs from its
source, or a fetched library has no entry. Sources that aren't on this machine are skipped (a lint-only run).

Run: python3 -I scripts/gen_licenses.py [--check]
"""
import json
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = "LICENSES"
LIBDEPS = os.path.join(".pio", "libdeps", "cyd")
MANAGED = "managed_components"  # ESP-IDF components the hybrid build fetches (LittleFS)
TEST_ONLY = {"Unity"}  # native unit tests only, never in the firmware


def packages_dir():
    core = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
    return os.path.join(core, "packages")


TOOLCHAIN = "toolchain-xtensa-esp-elf/share/licenses"
IDF = "framework-espidf"
IDF_VERSION = ("pkg", "framework-arduinoespressif32-libs")  # the precompiled ESP-IDF the firmware links

# (file in LICENSES/, component, where: "lib" = .pio/libdeps/cyd, "pkg" = PlatformIO packages, "mc" =
# managed_components/, "kept" = only in
# LICENSES/, source path, "header" = take the file's leading comment, version from (lib folder or package))
ENTRIES = [
    ("LVGL-MIT.txt", "LVGL", "lib", "lvgl/LICENCE.txt", False, ("lib", "lvgl")),
    ("qrcodegen-MIT.txt", "qrcodegen (in LVGL)", "lib", "lvgl/src/libs/qrcode/LICENSE.txt", False,
     ("lib", "lvgl")),
    ("ArduinoJson-MIT.txt", "ArduinoJson", "lib", "ArduinoJson/LICENSE.txt", False, ("lib", "ArduinoJson")),
    ("AsyncTCP-LGPL-3.0.txt", "AsyncTCP", "lib", "AsyncTCP/LICENSE", False, ("lib", "AsyncTCP")),
    ("ESPAsyncWebServer-LGPL-3.0.txt", "ESPAsyncWebServer", "lib", "ESPAsyncWebServer/LICENSE", False,
     ("lib", "ESPAsyncWebServer")),
    ("GPL-3.0.txt", "GNU GPL 3.0 (the LGPL 3.0 builds on it)", "pkg", f"{TOOLCHAIN}/gcc/COPYING3", False, None),
    ("Adafruit-BME280-BSD.txt", "Adafruit BME280 Library", "lib", "Adafruit BME280 Library/LICENSE", False,
     ("lib", "Adafruit BME280 Library")),
    ("Adafruit-Unified-Sensor-Apache-2.0.txt", "Adafruit Unified Sensor", "lib",
     "Adafruit Unified Sensor/LICENSE.txt", False, ("lib", "Adafruit Unified Sensor")),
    ("Adafruit-BusIO-MIT.txt", "Adafruit BusIO", "lib", "Adafruit BusIO/LICENSE", False, ("lib", "Adafruit BusIO")),
    ("XPT2046_Touchscreen-MIT.txt", "XPT2046_Touchscreen", "lib", "XPT2046_Touchscreen/XPT2046_Touchscreen.h", True,
     ("lib", "XPT2046_Touchscreen")),
    ("Sgp4-MIT.txt", "Sgp4", "lib", "Sgp4/LICENSE", False, ("lib", "Sgp4")),
    ("TFT_eSPI.txt", "TFT_eSPI 2.5.43 (its ILI9341_2 start-up list only)", "kept", "TFT_eSPI/license.txt", False,
     None),
    ("Arduino-ESP32-LGPL-2.1.txt", "Arduino-ESP32 core", "pkg", f"{TOOLCHAIN}/gcc/COPYING.LIB", False,
     ("pkg", "framework-arduinoespressif32")),
    ("ESP-IDF-Apache-2.0.txt", "ESP-IDF", "pkg", f"{IDF}/LICENSE", False, IDF_VERSION),
    ("FreeRTOS-MIT.txt", "FreeRTOS (in ESP-IDF)", "pkg", f"{IDF}/components/freertos/FreeRTOS-Kernel/LICENSE.md", False,
     IDF_VERSION),
    ("lwIP-BSD.txt", "lwIP (in ESP-IDF)", "pkg", f"{IDF}/components/lwip/lwip/COPYING", False, IDF_VERSION),
    ("mbedTLS-Apache-2.0.txt", "mbedTLS (in ESP-IDF)", "pkg", f"{IDF}/components/mbedtls/mbedtls/LICENSE", False,
     IDF_VERSION),
    ("littlefs-BSD-3-Clause.txt", "littlefs (file system, in esp_littlefs)", "mc",
     "joltwallet__littlefs/src/littlefs/LICENSE.md", False,
     ("mc", "joltwallet__littlefs")),
    ("esp_littlefs-MIT.txt", "esp_littlefs (littlefs for ESP-IDF)", "mc", "joltwallet__littlefs/LICENSE", False,
     ("mc", "joltwallet__littlefs")),
    ("newlib.txt", "newlib C library (toolchain)", "pkg", f"{TOOLCHAIN}/newlib/COPYING.NEWLIB", False,
     ("pkg", "toolchain-xtensa-esp-elf")),
    ("GCC-Runtime-Exception.txt", "GCC runtime libraries (libgcc, libstdc++; GPL-3.0 with this exception)", "pkg",
     f"{TOOLCHAIN}/gcc/COPYING.RUNTIME", False, ("pkg", "toolchain-xtensa-esp-elf")),
]


def source_path(root, where, rel):
    if where == "lib":
        return os.path.join(root, LIBDEPS, rel)
    if where == "pkg":
        return os.path.join(packages_dir(), rel)
    if where == "mc":
        return os.path.join(root, MANAGED, rel)
    return None


def leading_comment(text):
    """The licence header of a source file: its first /* ... */ comment, without the comment markers."""
    m = re.match(r"\s*/\*(.*?)\*/", text, re.S)
    if not m:
        return None
    lines = [re.sub(r"^\s*\* ?", "", line) for line in m.group(1).strip("\n").splitlines()]
    return "\n".join(lines).strip() + "\n"


def read_source(root, entry):
    """The licence text from the component, or None when it isn't on this machine."""
    _, _, where, rel, header, _ = entry
    path = source_path(root, where, rel)
    if not path or not os.path.isfile(path):
        return None
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    return leading_comment(text) if header else text


def idf_version(libs_dir, pkg_version):
    """The precompiled ESP-IDF's version from its esp_idf_version.h; package.json's only if that is missing.
    pioarduino 55.03.313's package.json says 5.5.0 for ESP-IDF 5.5.6, and sdkconfig's CONFIG_IDF_INIT_VERSION is
    the version a config was first made with (5.5.5 in the dio_qspi variant the CYD links), not the one built."""
    h = os.path.join(libs_dir, "esp32", "include", "esp_common", "include", "esp_idf_version.h")
    if os.path.isfile(h):
        with open(h, encoding="utf-8") as f:
            text = f.read()
        parts = [re.search(rf"(?m)^#define ESP_IDF_VERSION_{p}\s+(\d+)", text) for p in ("MAJOR", "MINOR", "PATCH")]
        if all(parts):
            return ".".join(m.group(1) for m in parts)
    return pkg_version.split("+", 1)[0]


def version_and_url(root, ref):
    """(version, repository URL) from the library's library.json / library.properties or the package.json."""
    if not ref:
        return None
    where, name = ref
    base = {"lib": os.path.join(root, LIBDEPS, name), "mc": os.path.join(root, MANAGED, name)}.get(
        where, os.path.join(packages_dir(), name))
    j = os.path.join(base, "package.json" if where == "pkg" else "library.json")
    if os.path.isfile(j):
        with open(j, encoding="utf-8") as f:
            d = json.load(f)
        repo = d.get("repository") or {}
        url = repo.get("url", "") if isinstance(repo, dict) else str(repo)
        version, url = d.get("version", ""), re.sub(r"\.git$", "", url)
        y = os.path.join(base, "idf_component.yml")  # managed components: the repository is in the manifest
        if not url and os.path.isfile(y):
            with open(y, encoding="utf-8") as f:
                m = re.search(r"(?m)^url:\s*(\S+)", f.read())
            url = m.group(1) if m else ""
        if name == "framework-arduinoespressif32-libs":  # ESP-IDF, precompiled (package.json may be wrong)
            version, url = "ESP-IDF " + idf_version(base, version), "https://github.com/espressif/esp-idf"
        return version, url
    p = os.path.join(base, "library.properties")
    if os.path.isfile(p):
        with open(p, encoding="utf-8") as f:
            kv = dict(line.rstrip("\n").split("=", 1) for line in f if "=" in line)
        return kv.get("version", ""), re.sub(r"\.git$", "", kv.get("url", ""))
    return None


def readme(root):
    rows = []
    for entry in ENTRIES:
        dest, component, _, _, _, ref = entry
        vu = version_and_url(root, ref)
        if ref and vu is None:
            return None  # a source isn't on this machine: can't build the index
        src = f"{vu[0]}, [{vu[1].split('//', 1)[-1]}]({vu[1]})" if vu and vu[1] else (vu[0] if vu else "")
        rows.append(f"| {component} | [`{dest}`]({dest.replace(' ', '%20')}) | {src} |")
    return (
        "# Licence texts\n\n"
        "<!-- Generated by scripts/gen_licenses.py from the components themselves; don't edit. -->\n\n"
        "The licence text of every third-party component in QRPickle's firmware, copied from the component. What each "
        "component is and its copyright line: [`THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md). QRPickle's own "
        "licence: [`License`](../License).\n\n"
        "| Component | Licence text | Version and source |\n|---|---|---|\n" + "\n".join(rows) + "\n\n"
        "**Source code (LGPL):** the firmware links the Arduino-ESP32 core (LGPL-2.1), AsyncTCP and ESPAsyncWebServer "
        "(LGPL-3.0). Their exact sources are the versions above, from the repositories listed; QRPickle's complete "
        "source, with the build files that pin those versions (`platformio.ini`), is at "
        "[github.com/bmp/QRPickle](https://github.com/bmp/QRPickle), so the firmware can be rebuilt and relinked with "
        "modified versions of these libraries.\n"
    )


def run(root, check=False):
    errors = []
    out = os.path.join(root, OUT)
    want = {}
    for entry in ENTRIES:
        dest, _, where, _, _, _ = entry
        if where == "kept":
            if not os.path.isfile(os.path.join(out, dest)):
                errors.append(f"{OUT}/{dest} is missing (kept in the repository; no source to copy from)")
            continue
        text = read_source(root, entry)
        if text is not None:
            want[dest] = text
        elif not os.path.isfile(os.path.join(out, dest)):
            errors.append(f"{OUT}/{dest} is missing and its source isn't on this machine (build once)")
    index = readme(root)
    if index is not None:
        want["README.md"] = index
    libdeps = os.path.join(root, LIBDEPS)
    if os.path.isdir(libdeps):
        covered = {e[3].split("/", 1)[0] for e in ENTRIES if e[2] == "lib"}
        for name in sorted(os.listdir(libdeps)):
            # A second copy of a library is kept as "<name>@<version>": the same library, the same licence.
            if os.path.isdir(os.path.join(libdeps, name)) and name.split("@", 1)[0] not in covered | TEST_ONLY:
                errors.append(f"library {name} has no licence text: add it to ENTRIES in scripts/gen_licenses.py")
    for dest, text in want.items():
        path = os.path.join(out, dest)
        current = None
        if os.path.isfile(path):
            with open(path, encoding="utf-8", errors="replace") as f:
                current = f.read()
        if current == text:
            continue
        if check:
            errors.append(f"{OUT}/{dest} is out of date (run: python3 -I scripts/gen_licenses.py)")
        else:
            os.makedirs(out, exist_ok=True)
            with open(path, "w", encoding="utf-8") as f:
                f.write(text)
            print(f"[gen_licenses] wrote {OUT}/{dest}")
    return errors


if __name__ == "__main__":
    errs = run(os.path.abspath(ROOT), check="--check" in sys.argv[1:])
    for e in errs:
        print(f"[gen_licenses] {e}")
    sys.exit(1 if errs else 0)
