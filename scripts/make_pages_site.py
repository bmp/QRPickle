#!/usr/bin/env python3
"""Build the GitHub Pages site published by CI on each release (review 2.9, ESP Web Tools).

  <out>/ota/<edition>/ota.json + firmware.bin    -> Cloud OTA of each edition (v0.4 devices read it over WiFi)
  <out>/ota/ota.json + firmware.bin              -> the last layout A release (v0.3 devices read it)
  <out>/install/index.html + versions.json       -> browser installer (ESP Web Tools) with a version list
  <out>/install/<version>/manifest.json + *.bin  -> full-flash images at their flash addresses
  <out>/install/manifest.json + *.bin            -> the latest version (stable links)
  <out>/index.html, manual/, space/, credits/    -> the microsite: home with a screen tour, the manual
                                                     as one page, the satellite feed, every component's licence

The build dir also holds firmware-<id>.bin for each edition but the default one (--other-editions lists them).
Usage: python3 scripts/make_pages_site.py --build-dir .pio/build/cyd --out site \
           --version v0.2.1 --notes-file notes.txt [--boot-app0 PATH] [--previous-dir DIR] [--keep 5]
--previous-dir holds one folder per earlier release (v0.2.0/, ...) with the five .bin files and an
optional notes.txt; CI downloads them from GitHub Releases. Versions before MIN_VERSION, incomplete
folders and names that aren't vMAJOR.MINOR.PATCH are skipped.
The notes are read from files (never shell arguments) so commit messages can't inject commands.
"""
import argparse
import glob
import hashlib
import html
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_features  # noqa: E402  (the feature list: docs/features.toml)
import about_credits  # noqa: E402  (THIRD_PARTY_NOTICES.md's firmware table)
import image_marker  # noqa: E402  (the marker every v0.4 image carries: core/image_marker.h)
from pathlib import Path

PARTITIONS_CSV = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "partitions.csv")


def partition_table(path=PARTITIONS_CSV):
    """{name: (offset, size)} from partitions.csv (otadata, app0, spiffs, ...)."""
    out = {}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        cols = [c.strip() for c in line.split("#")[0].split(",")]
        if len(cols) >= 5 and cols[3]:
            out[cols[0]] = (int(cols[3], 0), int(cols[4], 0))
    return out


def partition_offsets(path=PARTITIONS_CSV):
    """{name: offset} from partitions.csv."""
    return {name: off for name, (off, _) in partition_table(path).items()}


# The flash layouts QRPickle has used. Layout A: every release from v0.2.0 to v0.3.x. Layout B: v0.4 on (one USB
# install per CYD; NVS and otadata stay, so settings are kept). Each version's own partitions.bin says which it is:
# the installer writes every version at its own addresses. v0.3 CYDs read ota/ota.json, so that stays the newest
# layout A release; layout B images go to ota/<edition>/ (cloud_ota.cpp). Any other table is refused until the
# installer and the OTA channels know it.
LAYOUTS = {
    "A": {"nvs": (0x9000, 0x5000), "otadata": (0xE000, 0x2000), "app0": (0x10000, 0x1C0000),
          "app1": (0x1D0000, 0x1C0000), "spiffs": (0x390000, 0x70000)},
    "B": {"nvs": (0x9000, 0x5000), "otadata": (0xE000, 0x2000), "app0": (0x10000, 0x1E0000),
          "app1": (0x1F0000, 0x1E0000), "spiffs": (0x3D0000, 0x30000)},
}


def layout_name(table):
    """"A", "B" or None for a {name: (offset, size)} table."""
    return next((k for k, v in LAYOUTS.items() if v == table), None)


def layout_refusal(table):
    """Why the site can't be built with this partition table, or None."""
    if layout_name(table):
        return None
    return ("partitions.csv is neither layout A nor B: the installer and Cloud OTA don't know where its images go "
            "(make_pages_site.py LAYOUTS)")


def read_partition_bin(data):
    """{name: (offset, size)} from an ESP32 partition table image (partitions.bin)."""
    import struct
    out = {}
    for i in range(0, len(data) - 31, 32):
        magic, _type, _sub, off, size, label, _flags = struct.unpack_from("<HBBII16sI", data, i)
        if magic != 0x50AA:
            break
        out[label.split(b"\0", 1)[0].decode("ascii", "replace")] = (off, size)
    return out


def parts_for(table):
    """The five images and where they go: the bootloader and the partition table at the ESP32's fixed addresses,
    the rest from the table."""
    return [("bootloader.bin", 0x1000), ("partitions.bin", 0x8000), ("boot_app0.bin", table["otadata"][0]),
            ("firmware.bin", table["app0"][0]), ("littlefs.bin", table["spiffs"][0])]


def areas_for(table):
    """The flash areas the installer names and guards (install-plan.js)."""
    def end(n):
        return table[n][0] + table[n][1]
    return [
        {"name": "bootloader", "start": 0x1000, "end": 0x8000},
        {"name": "partition table", "start": 0x8000, "end": 0x9000},
        {"name": "settings (nvs)", "start": table["nvs"][0], "end": end("nvs"),
         "keep": "your settings (WiFi, callsign, keys)", "guard": True},
        {"name": "start-slot record (otadata)", "start": table["otadata"][0], "end": end("otadata"), "guard": True,
         "owner": "boot_app0.bin"},
        {"name": "firmware slot app0", "start": table["app0"][0], "end": end("app0")},
        {"name": "firmware slot app1", "start": table["app1"][0], "end": end("app1"),
         "keep": "the second firmware slot (app1)"},
        {"name": "web console files (LittleFS)", "start": table["spiffs"][0], "end": end("spiffs"),
         "keep": "the web console files and your saved profiles"},
    ]


PARTS = parts_for(partition_table())  # this version's
NAMES = [n for n, _ in PARTS]
# What each image is, for the installer's custom mode.
PART_INFO = {"bootloader.bin": "ESP32 bootloader", "partitions.bin": "Partition table",
             "boot_app0.bin": "otadata: start from app0", "firmware.bin": "Firmware (app0)",
             "littlefs.bin": "Web console files (LittleFS); erases saved profiles"}


def editions():
    """[(id, name, purpose)] from docs/features.toml, the default edition first."""
    import tomllib
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "features.toml"), "rb") as f:
        eds = tomllib.load(f)["edition"]
    return [(e["id"], e["name"], e.get("purpose", "")) for e in sorted(eds, key=lambda e: not e.get("default"))]


# The first release with the web login and this installer; older ones are never offered.
MIN_VERSION = (0, 2, 0)
VERSION_RE = re.compile(r"^v(\d+)\.(\d+)\.(\d+)$")

def parse_version(v):
    m = VERSION_RE.match(v)
    return tuple(int(x) for x in m.groups()) if m else None

def full_notes(path, version):
    """The release notes as written (line breaks kept) for the installer page, without the
    "vX.Y.Z: " prefix that the device notes (ota.json) carry."""
    if not path or not os.path.isfile(path):
        return ""
    text = Path(path).read_text(encoding="utf-8", errors="replace").strip()
    return text[len(version) + 2:] if text.startswith(version + ": ") else text


def write_version(inst, version, files, notes, edition_files=None):
    """install/<version>/: the five images (firmware.bin = the default edition), the other editions'
    firmware-<id>.bin and an ESP Web Tools manifest, at the addresses of the version's own partitions.bin."""
    vdir = os.path.join(inst, version)
    os.makedirs(vdir)
    table = read_partition_bin(Path(files["partitions.bin"]).read_bytes())
    layout = layout_name(table)
    if not layout:
        raise SystemExit(f"{version}: its partitions.bin is neither layout A nor B")
    parts = parts_for(table)
    for name, _ in parts:
        shutil.copy(files[name], os.path.join(vdir, name))
    with open(os.path.join(vdir, "manifest.json"), "w") as f:
        json.dump({"name": "QRPickle", "version": version, "new_install_prompt_erase": True,
                   "builds": [{"chipFamily": "ESP32", "parts": [{"path": n, "offset": o} for n, o in parts]}]},
                  f, indent=2)
    # Sizes let the installer's custom mode check that images don't overlap or leave the flash.
    sizes = {name: os.path.getsize(os.path.join(vdir, name)) for name, _ in parts}
    eds = []
    for i, (eid, ename, purpose) in enumerate(editions()):
        if i == 0:
            eds.append({"id": eid, "name": ename, "purpose": purpose, "firmware": "firmware.bin",
                        "size": sizes["firmware.bin"]})
        elif edition_files and eid in edition_files:
            fname = f"firmware-{eid}.bin"
            shutil.copy(edition_files[eid], os.path.join(vdir, fname))
            size = os.path.getsize(os.path.join(vdir, fname))
            eds.append({"id": eid, "name": ename, "purpose": purpose, "firmware": fname, "size": size})
    return {"version": version, "manifest": f"{version}/manifest.json", "notes": notes, "sizes": sizes,
            "layout": layout, "parts": [{"path": n, "offset": f"0x{o:X}", "what": PART_INFO[n]} for n, o in parts],
            "areas": areas_for(table), "editions": eds}


def find_boot_app0(explicit):
    if explicit:
        return explicit
    core = os.environ.get("PLATFORMIO_CORE_DIR", os.path.expanduser("~/.platformio"))
    hits = glob.glob(os.path.join(core, "packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"))
    if not hits:
        raise SystemExit("boot_app0.bin not found; pass --boot-app0")
    return hits[0]

SITE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "web-installer")
REPO_ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
# The microsite's pages: (fragment in web-installer/pages, output folder, the name where you are and in the menu).
PAGES = [("home.html", "", "Home"), ("install.html", "install", "Install on a CYD"),
         ("setup.html", "setup", "Set up over USB"), ("check.html", "check", "Check your board"),
         ("manual.html", "manual", "Manual"), ("space.html", "space", "Space feed"),
         ("credits.html", "credits", "Credits")]
# The ☰ menu, grouped as in the web console (owner 2026-12-11: website layout A, the console's twin):
# page folders, "#..." anchors on Home, or full addresses (EXTERNAL_NAV).
MENU = [("Start", ["", "install", "setup", "check"]), ("Read", ["manual", "#editions", "space", "credits"])]
ANCHORS = {"#editions": "Editions"}
# Files next to the pages (web-installer/), copied as they are; pages load them as "../<name>".
SITE_FILES = ("site.css", "site.js", "install-plan.js", "setup-usb.js", "backup-crypto.js")
WWW_FILES = ("board_report.js", "boards.json")  # shared with the web console (data/www)
CONSOLE_CSS = "console.css"  # the web console's data/www/style.css: the site's look is the console's
# mailto with the address as HTML entities, as on bharathpalavalli.com (fewer harvesters).
CONTACT = "".join(f"&#{ord(c)};" for c in "mailto:vu3glj@disroot.org")
EXTERNAL_NAV = [("Source", "https://github.com/bmp/QRPickle"),
                ("Getting On The Air", "https://ham.bharathpalavalli.com/"),
                ("Contact", CONTACT)]


def absolute_repo_links(html, ref):
    """Relative links and images (README.md, docs/...) point at the repository as of `ref`."""
    raw = f"https://raw.githubusercontent.com/bmp/QRPickle/{ref}/"
    blob = f"https://github.com/bmp/QRPickle/blob/{ref}/"

    def absolute(m):
        attr, url = m.group(1), m.group(2)
        if re.match(r"^(https?:|mailto:|#|/|&#)", url):
            return m.group(0)
        return f'{attr}="{(raw if attr == "src" else blob) + url}"'
    return re.sub(r'\b(src|href)="([^"]*)"', absolute, html)


def manual_html(ref):
    """The manual (scripts/build_manual.py) as one HTML page."""
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "manual.html")
        subprocess.run([sys.executable, os.path.join(REPO_ROOT, "scripts", "build_manual.py"),
                        "--version", ref, "--html-out", out], check=True)
        return absolute_repo_links(Path(out).read_text(encoding="utf-8"), ref)



def menu_html(root, here):
    """The ☰ menu of a page (root "../" below Home); the page itself is marked "here"."""
    names = {f: label for _, f, label in PAGES}
    out = []
    for group, items in MENU:
        out.append(f"    <h4>{group}</h4>")
        for item in items:
            if item.startswith("#"):
                out.append(f'    <a href="{root}{item}">{ANCHORS[item]}</a>')
            else:
                mark = ' class="here"' if item == here else ""
                out.append(f'    <a href="{root}{item + "/" if item else ""}"{mark}>{names[item]}</a>')
    out.append("    <h4>Elsewhere</h4>")
    out += [f'    <a href="{url}">{label}</a>' for label, url in EXTERNAL_NAV]
    return "\n".join(out)


def credits_tables(notices):
    """The Credits page's three tables (data; fonts and images; software) from THIRD_PARTY_NOTICES.md's firmware
    table, as HTML."""
    def table(rows):
        body = "".join("<tr>" + "".join(f"<td>{html.escape(c)}</td>" for c in r) + "</tr>" for r in rows)
        return f"<table><tr><th>What</th><th>Licence</th><th>By</th></tr>{body}</table>"
    return [table(rows) for rows in about_credits.rows_by_kind(notices)]


def render_pages(out, ref, version):
    """Every page = web-installer/layout.html around a fragment from web-installer/pages."""
    layout = Path(os.path.join(SITE, "layout.html")).read_text(encoding="utf-8").replace("{{VERSION}}", version)
    # The subtitle is the README's first "## " heading, as on the manual's cover (Home's lead).
    readme = Path(os.path.join(REPO_ROOT, "README.md")).read_text(encoding="utf-8")
    subtitle = re.search(r"(?m)^## (.+)$", readme).group(1).strip()
    for frag, folder, label in PAGES:
        text = Path(os.path.join(SITE, "pages", frag)).read_text(encoding="utf-8")
        title = re.search(r"<!-- title: (.*?) -->", text).group(1)
        text = re.sub(r"<!-- title: .*? -->\n", "", text)
        head = ""
        m = re.search(r"<!-- head -->\n(.*?)<!-- /head -->\n", text, re.S)
        if m:
            head, text = m.group(1).rstrip(), text.replace(m.group(0), "")
        body, _, scripts = text.partition("<!-- scripts -->\n")
        if "{{FEATURES}}" in body:  # the feature list's single source: docs/features.toml
            feats = gen_features.load(REPO_ROOT)
            listing = gen_features.home_html(feats) + "\n" + gen_features.editions_html(feats)
            body = body.replace("{{FEATURES}}", listing)
        if "{{MANUAL}}" in body:
            body = body.replace("{{MANUAL}}", manual_html(ref))
        if "{{CREDITS_INTRO}}" in body:  # intro: docs/features.toml [credits]; rows: THIRD_PARTY_NOTICES.md
            feats = gen_features.load(REPO_ROOT)
            notices = Path(os.path.join(REPO_ROOT, "THIRD_PARTY_NOTICES.md")).read_text(encoding="utf-8")
            body = body.replace("{{CREDITS_INTRO}}", html.escape(feats.get("credits", {}).get("intro", "")))
            for key, table in zip(("DATA", "FONTS", "SOFTWARE"), credits_tables(notices), strict=True):
                body = body.replace("{{CREDITS_%s}}" % key, table)
        body = body.replace("{{SUBTITLE}}", subtitle)
        root = "../" if folder else ""
        crumb = label if not folder else f'<a href="{root}">Home</a> / {label}'
        page = (layout.replace("{{TITLE}}", title).replace("{{ROOT}}", root).replace("{{HEAD}}", head)
                .replace("{{CRUMB}}", crumb).replace("{{NAV}}", menu_html(root, folder))
                .replace("{{BODY}}", body.rstrip())
                .replace("{{SCRIPTS}}", scripts.rstrip()))
        dest = os.path.join(out, folder) if folder else out
        os.makedirs(dest, exist_ok=True)
        with open(os.path.join(dest, "index.html"), "w", encoding="utf-8") as f:
            f.write(page)
    for name in SITE_FILES:
        shutil.copy(os.path.join(SITE, name), os.path.join(out, name))
    # v0.3.2: the board list, report links and board photos (Set up over USB, Install)
    for name in WWW_FILES:
        shutil.copy(os.path.join(REPO_ROOT, "data", "www", name), os.path.join(out, name))
    shutil.copy(os.path.join(REPO_ROOT, "data", "www", "style.css"), os.path.join(out, CONSOLE_CSS))
    os.makedirs(os.path.join(out, "boards"), exist_ok=True)
    for name in sorted(os.listdir(os.path.join(REPO_ROOT, "boards", "img"))):
        if name.endswith(".jpg"):
            shutil.copy(os.path.join(REPO_ROOT, "boards", "img", name), os.path.join(out, "boards", name))
    shutil.copy(os.path.join(REPO_ROOT, "docs", "pics", "qrpickle-tour.gif"), os.path.join(out, "tour.gif"))
    copy_licences(out)


def copy_licences(out):
    """licenses/: QRPickle's licence, the notices and every component's licence text (LICENSES/), so firmware
    installed from this site or by Cloud OTA has them a link away (the About tab points here)."""
    dest = os.path.join(out, "licenses")
    os.makedirs(dest, exist_ok=True)
    names = sorted(n for n in os.listdir(os.path.join(REPO_ROOT, "LICENSES")) if n.endswith(".txt"))
    for name in names:
        shutil.copy(os.path.join(REPO_ROOT, "LICENSES", name), os.path.join(dest, name))
    shutil.copy(os.path.join(REPO_ROOT, "License"), os.path.join(dest, "License.txt"))
    shutil.copy(os.path.join(REPO_ROOT, "THIRD_PARTY_NOTICES.md"), os.path.join(dest, "THIRD_PARTY_NOTICES.md"))
    items = "\n".join(f'<li><a href="{n}">{n}</a></li>' for n in ["License.txt", "THIRD_PARTY_NOTICES.md"] + names)
    with open(os.path.join(dest, "index.html"), "w", encoding="utf-8") as f:
        f.write('<!doctype html><meta charset="utf-8"><title>QRPickle licences</title>\n'
                "<h1>QRPickle licences</h1><p>QRPickle is MIT-licensed; the components it includes keep their own "
                "licences.</p>\n<ul>\n" + items + "\n</ul>\n")


def ota_doc(version, notes, sha, edition):
    """ota.json of one edition's channel (ota/<edition>/; the CYD also checks the name: services/version.h)."""
    return {"version": version, "notes": notes, "firmware": "firmware.bin", "sha256": sha, "edition": edition}


def device_notes(version, text):
    """What a CYD shows: "vX.Y.Z: <first line>", at most 127 characters."""
    first = text.strip().split("\n", 1)[0]
    first = first[len(version) + 2:] if first.startswith(version + ": ") else first
    return " ".join(f"{version}: {first}".split())[:127]


def image_problem(data, edition, version, table):
    """Why an image can't be published as `edition` `version` for this layout, or None (its marker decides:
    a mixed-up copy would be offered, downloaded, refused by the CYD and retried)."""
    found = image_marker.read(data)
    if not found:
        return "no image marker (not a v0.4 firmware)"
    got_ed, got_ver, slot = found
    if got_ed != edition:
        return f"the image is edition {got_ed!r}, not {edition!r}"
    if got_ver != version:
        return f"the image is version {got_ver}, not {version}"
    if slot != table["app0"][1]:
        return f"the image is for another flash layout (slot 0x{slot:X})"
    return None


def legacy_problem(data):
    """ota/ota.json is read by v0.3 CYDs (layout A): only an image without a v0.4 marker may go there."""
    return "a v0.4 image (it has a marker) can't go to the v0.3 channel" if image_marker.read(data) else None


def legacy_channel(layout, version, firmware, previous_dir, notes=""):
    """(version, firmware, notes) for ota/ota.json: this version when it is layout A (a v0.3.x fix), else the newest
    layout A release; none found on layout B is an error (v0.3 CYDs would lose their update channel)."""
    if layout == "A":
        return version, firmware, notes
    found = newest_layout_a(previous_dir)
    if not found:
        raise SystemExit("make_pages_site: no layout A release in --previous-dir for ota/ota.json (v0.3 CYDs read it)")
    return found


def write_ota(out, version, notes, firmware, legacy):
    """ota/<edition>/ota.json + firmware.bin for each {edition: path}; ota/ota.json + firmware.bin = legacy
    (version, firmware path, release notes) or nothing: the channel v0.3 CYDs read stays at the last layout A
    release."""
    ota = os.path.join(out, "ota")
    table = partition_table()
    for eid, path in firmware.items():
        why = image_problem(Path(path).read_bytes()[:4096], eid, version, table)
        if why:
            raise SystemExit(f"make_pages_site: ota/{eid}/: {why} ({path})")
    if legacy and legacy_problem(Path(legacy[1]).read_bytes()[:4096]):
        raise SystemExit(f"make_pages_site: ota/ota.json: {legacy_problem(Path(legacy[1]).read_bytes()[:4096])}")
    for eid, path in firmware.items():
        os.makedirs(os.path.join(ota, eid), exist_ok=True)
        shutil.copy(path, os.path.join(ota, eid, "firmware.bin"))
        sha = hashlib.sha256(Path(path).read_bytes()).hexdigest()
        with open(os.path.join(ota, eid, "ota.json"), "w") as f:
            json.dump(ota_doc(version, notes, sha, eid), f)
    if legacy:
        name, path, text = legacy
        os.makedirs(ota, exist_ok=True)
        shutil.copy(path, os.path.join(ota, "firmware.bin"))
        sha = hashlib.sha256(Path(path).read_bytes()).hexdigest()
        with open(os.path.join(ota, "ota.json"), "w") as f:
            json.dump({"version": name, "notes": device_notes(name, text), "firmware": "firmware.bin",
                       "sha256": sha}, f)


def newest_layout_a(previous_dir):
    """(version, firmware path, notes) of the newest layout A release in previous_dir, or None."""
    if not previous_dir or not os.path.isdir(previous_dir):
        return None
    found = []
    for name in os.listdir(previous_dir):
        folder = os.path.join(previous_dir, name)
        ver = parse_version(name)
        pbin, fw = os.path.join(folder, "partitions.bin"), os.path.join(folder, "firmware.bin")
        if ver and os.path.isfile(pbin) and os.path.isfile(fw) and \
                layout_name(read_partition_bin(Path(pbin).read_bytes())) == "A":
            notes = os.path.join(folder, "notes.txt")
            found.append((ver, name, fw, Path(notes).read_text(encoding="utf-8", errors="replace")
                          if os.path.isfile(notes) else ""))
    if not found:
        return None
    _, name, fw, notes = max(found)
    return name, fw, notes


def main():
    if sys.argv[1:] == ["--other-editions"]:  # release.yml and dev.sh build qrpickle-<id> for each
        print(" ".join(e[0] for e in editions()[1:]))
        return
    if sys.argv[1:] == ["--check-layout"]:  # release.yml runs this before it creates the GitHub Release
        refusal = layout_refusal(partition_table())
        raise SystemExit(f"make_pages_site: {refusal}" if refusal else 0)
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--version", required=True)
    ap.add_argument("--notes-file", required=True)
    ap.add_argument("--boot-app0")
    ap.add_argument("--previous-dir")
    ap.add_argument("--ref", help="git ref for the manual's images and links (default: --version)")
    ap.add_argument("--keep", type=int, default=5, help="versions offered by the installer, incl. this one")
    a = ap.parse_args()
    refusal = layout_refusal(partition_table())
    if refusal:
        raise SystemExit(f"make_pages_site: {refusal}")
    if parse_version(a.version) is None:
        raise SystemExit(f"--version must look like v1.2.3, got {a.version!r}")

    shutil.rmtree(a.out, ignore_errors=True)
    inst = os.path.join(a.out, "install")
    os.makedirs(inst)

    # Devices show "vX.Y.Z: <summary>": the first line only (release_notes.py checks that it fits in 127).
    notes = device_notes(a.version, Path(a.notes_file).read_text(encoding="utf-8", errors="replace"))
    current = {name: os.path.join(a.build_dir, name) for name in NAMES}
    current["boot_app0.bin"] = find_boot_app0(a.boot_app0)
    # Every edition is built and published: firmware.bin is the default edition, firmware-<id>.bin the others.
    eds = editions()
    edition_files = {eid: os.path.join(a.build_dir, f"firmware-{eid}.bin") for eid, _, _ in eds[1:]}
    for path in list(current.values()) + list(edition_files.values()):
        if not os.path.isfile(path):
            raise SystemExit(f"missing {path}")
    firmware = {eds[0][0]: current["firmware.bin"], **edition_files}
    if layout_name(partition_table()) == "A":  # a v0.3.x fix: before editions, ota/ota.json only
        firmware = {}
    write_ota(a.out, a.version, notes, firmware,
              legacy_channel(layout_name(partition_table()), a.version, current["firmware.bin"], a.previous_dir, notes))
    entries = [write_version(inst, a.version, current, full_notes(a.notes_file, a.version), edition_files)]

    previous = []
    if a.previous_dir and os.path.isdir(a.previous_dir):
        for name in os.listdir(a.previous_dir):
            ver = parse_version(name)
            folder = os.path.join(a.previous_dir, name)
            files = {p: os.path.join(folder, p) for p in NAMES}
            if ver is None or ver < MIN_VERSION or name == a.version:
                continue
            if not all(os.path.isfile(f) for f in files.values()):
                print(f"skipping {name}: incomplete")
                continue
            eds_prev = {eid: os.path.join(folder, f"firmware-{eid}.bin") for eid, _, _ in eds[1:]}
            eds_prev = {k: v for k, v in eds_prev.items() if os.path.isfile(v)}
            previous.append((ver, name, files, full_notes(os.path.join(folder, "notes.txt"), name), eds_prev))
    for _, name, files, pnotes, eds_prev in sorted(previous, reverse=True)[:max(a.keep - 1, 0)]:
        entries.append(write_version(inst, name, files, pnotes, eds_prev))
    entries[1:] = sorted(entries[1:], key=lambda e: parse_version(e["version"]), reverse=True)

    with open(os.path.join(inst, "versions.json"), "w") as f:
        json.dump({"latest": a.version, "versions": entries}, f, indent=2)
    # Stable links to the latest version (install/manifest.json and its files).
    for name in os.listdir(os.path.join(inst, a.version)):
        shutil.copy(os.path.join(inst, a.version, name), os.path.join(inst, name))
    # The microsite pages (home, install, manual, space); images come from this ref.
    render_pages(a.out, a.ref or a.version, a.version)
    open(os.path.join(a.out, ".nojekyll"), "w").close()
    print(f"site: {a.out}  version {a.version}  editions " + ", ".join(e[0] for e in eds))
    print("installer versions: " + ", ".join(e["version"] for e in entries))

if __name__ == "__main__":
    main()
