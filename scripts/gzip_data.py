# PlatformIO pre-build script: build the LittleFS image from a staged copy of data/ in which
# the web console (www/*.html|js|css|svg) is gzip-compressed (56 KB -> ~13 KB). ESPAsyncWebServer
# serves "x.gz" with "Content-Encoding: gzip" when "x" is requested and absent, and browsers
# decompress transparently. The sources in data/ stay plain text; nothing compressed is committed.
Import("env")
import gzip
import json
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.join(env.subst("$PROJECT_DIR"), "scripts"))
import check_fs_budget  # noqa: E402  (the console's blocks and the reserve)
import about_credits  # noqa: E402  (the About tab's software list, from THIRD_PARTY_NOTICES.md)
import gen_console  # noqa: E402  (the web console's data, from docs/settings.toml and features.toml)

COMPRESS = (".html", ".js", ".css", ".svg", ".json")

src = env.subst("$PROJECT_DATA_DIR")
dst = os.path.join(env.subst("$BUILD_DIR"), "data_gz")

if os.path.isdir(src):
    shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(src, dst)
    # The files' version stamp (the web console and the CYD compare it with the firmware's: core/web_files_rule.h).
    with open(os.path.join(env.subst("$PROJECT_DIR"), "src", "core", "metadata.h"), encoding="utf-8") as f:
        fw_version = re.search(r'FW_VERSION\s*=\s*"([^"]+)"', f.read()).group(1)
    if os.path.isdir(os.path.join(dst, "www")):
        with open(os.path.join(dst, "www", "version.txt"), "w", encoding="utf-8") as f:
            f.write(fw_version + "\n")
        # The console's data (v0.4): built from its sources at every build, never committed.
        with open(os.path.join(dst, "www", "console.json"), "w", encoding="utf-8") as f:
            json.dump(gen_console.build(env.subst("$PROJECT_DIR")), f, ensure_ascii=False, separators=(",", ":"))
    about = os.path.join(dst, "about.txt")
    if os.path.isfile(about):
        with open(os.path.join(env.subst("$PROJECT_DIR"), "THIRD_PARTY_NOTICES.md"), encoding="utf-8") as f:
            credits = about_credits.credits_section(f.read())
        with open(about, "a", encoding="utf-8") as f:
            f.write(credits)
    before = after = 0
    for root, _, files in os.walk(os.path.join(dst, "www")):
        for name in files:
            if not name.endswith(COMPRESS):
                continue
            path = os.path.join(root, name)
            with open(path, "rb") as f:
                raw = f.read()
            # mtime=0 keeps the image byte-identical between builds of the same sources
            with open(path + ".gz", "wb") as f:
                f.write(gzip.compress(raw, compresslevel=9, mtime=0))
            os.remove(path)
            before += len(raw)
            after += os.path.getsize(path + ".gz")
    env.Replace(PROJECT_DATA_DIR=dst)
    # A warning until the v0.4 console replaces today's (console phase 1, Task 9 makes it an error).
    if check_fs_budget.run(dst, env.subst("$PROJECT_DIR")):
        print("[fs_budget] WARNING: over budget (an error once the v0.4 console lands)")
    print(f"[gzip_data] web console {before:,} B -> {after:,} B gzipped; filesystem built from {dst}")
