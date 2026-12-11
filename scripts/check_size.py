# PlatformIO post-build guard: static DRAM headroom and app-slot (flash) budget.
# Fails the build when static DRAM headroom < 4 KB or the image exceeds 95% of the
# OTA app slot; warns above 85%. (Review finding 6.5)
Import("env")
import os
import subprocess

DRAM_SEG_BYTES = 124580       # dram0_0_seg length (ESP32 Arduino 2.x linker script)
DRAM_MIN_HEADROOM = 4096



def app_slot_bytes(path):
    """app0's size in partitions.csv (the single source; app1 is the same size)."""
    with open(path, encoding="utf-8") as f:
        for line in f:
            c = [x.strip() for x in line.split("#", 1)[0].split(",")]
            if len(c) >= 5 and c[0] == "app0":
                return int(c[4], 0)
    raise SystemExit(f"[check_size] FAIL: no app0 row in {path}")


APP_SLOT_BYTES = app_slot_bytes(os.path.join(env.subst("$PROJECT_DIR"),
                                             env.GetProjectOption("board_build.partitions", "partitions.csv")))
FLASH_WARN, FLASH_FAIL = 0.85, 0.95

def check(source, target, env):
    elf = str(target[0])
    size_tool = env.subst("$SIZETOOL")
    out = subprocess.run([size_tool, "-A", elf], capture_output=True, text=True).stdout
    sec = {p[0]: int(p[1]) for p in (line.split() for line in out.splitlines()) if len(p) >= 2 and p[1].isdigit()}
    dram = sec.get(".dram0.data", 0) + sec.get(".dram0.bss", 0) + sec.get(".noinit", 0)
    headroom = DRAM_SEG_BYTES - dram
    print(f"[check_size] static DRAM {dram:,} B used, headroom {headroom:,} B (min {DRAM_MIN_HEADROOM:,})")
    if headroom < DRAM_MIN_HEADROOM:
        env.Exit(f"[check_size] FAIL: static DRAM headroom below {DRAM_MIN_HEADROOM} B. "
                 "Move large static buffers to the heap (see tools/dram_report.py).")

def check_bin(source, target, env):
    size = os.path.getsize(str(target[0]))
    ratio = size / APP_SLOT_BYTES
    print(f"[check_size] firmware.bin {size:,} B = {ratio:.1%} of the {APP_SLOT_BYTES:,} B app slot")
    if ratio > FLASH_FAIL:
        env.Exit(f"[check_size] FAIL: image above {FLASH_FAIL:.0%} of the OTA slot")
    if ratio > FLASH_WARN:
        print(f"[check_size] WARN: image above {FLASH_WARN:.0%} of the OTA slot")
    # The image marker (src/core/image_marker.h): uploads are checked against it before anything is written.
    import sys
    sys.path.insert(0, os.path.join(env.subst("$PROJECT_DIR"), "scripts"))
    import image_marker
    with open(str(target[0]), "rb") as f:
        head = f.read(image_marker.OFFSET + image_marker.SIZE)
    errors = image_marker.problems(head, image_marker.firmware_version(env.subst("$PROJECT_DIR")), APP_SLOT_BYTES)
    for e in errors:
        print(f"[check_size] image marker: {e}")
    if errors:
        env.Exit("[check_size] FAIL: the firmware image marker is wrong")
    print(f"[check_size] image marker: {image_marker.read(head)}")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", check)
env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", check_bin)
