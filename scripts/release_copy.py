Import("env")
import os
import shutil

def after_build(source, target, env):
    # A build with extra flags (tools/edition_sizes.py: an edition minus some options) isn't a release candidate:
    # copying it would replace the edition's own files with a build that lacks features (review 2026-12-11).
    if os.environ.get("PLATFORMIO_BUILD_FLAGS", "").strip() or os.environ.get("QRP_NO_RELEASE_COPY"):
        print("[QRPickle Auto-Release] extra build flags: not copied to release/")
        return
    # release/ for the default build (cyd); release/<env>/ for the others (editions, debug and test builds), so
    # building qrpickle-mini or cyd-debug never replaces the default build's files.
    release_dir = os.path.join(env.get("PROJECT_DIR"), "release")
    if env["PIOENV"] != "cyd":
        release_dir = os.path.join(release_dir, env["PIOENV"])
    shown = os.path.relpath(release_dir, env.get("PROJECT_DIR"))
    os.makedirs(release_dir, exist_ok=True)

    # Get the path of the file that was just built (firmware.bin or littlefs.bin)
    target_path = target[0].get_abspath()
    target_name = os.path.basename(target_path)

    # Copy the main binary
    shutil.copy(target_path, os.path.join(release_dir, target_name))
    print(f"\033[92m[QRPickle Auto-Release] Copied {target_name} to {shown}/\033[0m")

    # If the firmware was just built, snag the bootloader and partition table too
    if target_name == "firmware.bin":
        build_dir = os.path.dirname(target_path)
        for extra in ["bootloader.bin", "partitions.bin"]:
            extra_path = os.path.join(build_dir, extra)
            if os.path.exists(extra_path):
                shutil.copy(extra_path, os.path.join(release_dir, extra))
                print(f"\033[92m[QRPickle Auto-Release] Copied {extra} to {shown}/\033[0m")

# Attach this script to trigger immediately after these files are compiled
env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", after_build)
env.AddPostAction("$BUILD_DIR/littlefs.bin", after_build)
