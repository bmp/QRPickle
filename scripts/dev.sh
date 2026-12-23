#!/usr/bin/env bash
# Run QRPickle's checks in the development container (same tools and versions as CI).
#   scripts/dev.sh [--ubuntu 24.04|26.04] <command>
# Commands:
#   test     native unit tests            check   cppcheck (no defects allowed)
#   build    firmware + filesystem image  lint    ruff + clang-format on changed lines
#   manual   PDF manual -> release/       pages   Pages site (OTA + installer) -> release/site
#   format   clang-format changed lines   shell   interactive shell
#   hw       hardware rules, diagrams and simulations (hardware/)
#   wokwi-build  Wokwi chip models + hwtest image (then Start Simulator in VS Code)
#   all      everything above except format and shell
# Needs podman or docker. The image is built on first use (and when Containerfile changes).
set -euo pipefail
cd "$(dirname "$0")/.."

UBUNTU=26.04
if [[ "${1:-}" == "--ubuntu" ]]; then UBUNTU=$2; shift 2; fi
CMD=${1:-all}

ENGINE=$(command -v podman || command -v docker || true)
[[ -n "$ENGINE" ]] || { echo "dev.sh: podman or docker is required" >&2; exit 2; }

IMAGE="qrpickle-dev:${UBUNTU}"
HASH=$(sha256sum Containerfile | cut -c1-12)
if [[ "$("$ENGINE" image inspect --format '{{ index .Config.Labels "containerfile" }}' "$IMAGE" 2>/dev/null)" != "$HASH" ]]; then
    echo "dev.sh: building $IMAGE"
    "$ENGINE" build -q --build-arg "UBUNTU=$UBUNTU" --label "containerfile=$HASH" -t "$IMAGE" -f Containerfile . >/dev/null
fi

VERSION=$(grep FW_VERSION src/core/metadata.h | cut -d'"' -f2)
# The source is mounted with :z (shared SELinux label): with :Z every run gets a private label,
# and files copied into the cache volume (e.g. data_gz) become unreadable to the next run.
# Volumes named *3 since v0.3.0 (Arduino core 3): the core 2 caches clash with pioarduino's tools.
run() {
    "$ENGINE" run --rm -i $([[ -t 0 ]] && echo -t) \
        -v "$PWD:/src:z" \
        -v "qrpickle-workspace3-$UBUNTU:/pio-workspace" -v "qrpickle-core3-$UBUNTU:/pio-core" \
        "$IMAGE" bash -euo pipefail -c "$1"
}

steps_test='pio test -e native && python3 -m unittest scripts/test_png_to_bin_lvgl9.py'
# pioarduino (Arduino core 3) creates /pio-core/penv with a PlatformIO it then rejects; pin 6.2.0 there.
steps_prep='pio pkg install -e cyd >/dev/null && /pio-core/penv/bin/uv pip install -q -p /pio-core/penv/bin/python "platformio==6.2.0"'
steps_check='pio check -e cyd --severity=high --severity=medium --fail-on-defect=medium'
# Clean build, then fail on compiler warnings in our own code, as CI does (an incremental build
# only shows warnings for the files it recompiles).
steps_build='pio run -e cyd -t clean >/dev/null && { pio run -e cyd >/tmp/build.log 2>&1; r=$?; cat /tmp/build.log; [ $r = 0 ]; } && \
  ! grep -E "^(src|include|test)/[^:]+:[0-9]+:[0-9]+: warning:" /tmp/build.log && pio run -e cyd -t buildfs'
steps_lint="ruff check && scripts/check_format.sh && python3 scripts/release_notes.py $VERSION >/dev/null"
steps_hw='python3 -m unittest scripts/test_hardware.py scripts/test_bringup.py && python3 scripts/hw/check_hardware.py && \
  python3 scripts/hw/gen_hardware.py --render && python3 scripts/hw/draw_bringup.py --render && python3 scripts/hw/sim_hardware.py'
steps_manual="mkdir -p release && python3 scripts/build_manual.py --version $VERSION --out release/QRPickle_Documentation_${VERSION}-container.pdf"
# Every edition, as release.yml: firmware.bin is the default edition, firmware-<id>.bin the others.
steps_pages="python3 -I scripts/make_pages_site.py --check-layout && pio run -e cyd -t buildfs >/dev/null && \
  for id in \$(python3 -I scripts/make_pages_site.py --other-editions); do pio run -e qrpickle-\$id >/dev/null && \
    cp /pio-workspace/build/qrpickle-\$id/firmware.bin /pio-workspace/build/cyd/firmware-\$id.bin || exit 1; done && \
  python3 scripts/release_notes.py $VERSION > /tmp/n.txt && \
  python3 scripts/make_pages_site.py --build-dir /pio-workspace/build/cyd --out release/site --version $VERSION --notes-file /tmp/n.txt \
    --previous-dir release/previous"
# Earlier releases for the site (v0.3 CYDs' ota.json needs the last layout A one), as release.yml, fetched once
# on the host with gh into the gitignored release/previous/.
fetch_previous() {
    command -v gh >/dev/null || { echo "dev.sh: pages needs gh (earlier releases)" >&2; exit 2; }
    gh release list --limit 30 --json tagName -q '.[].tagName' | while read -r tag; do
        [[ "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ && "$tag" != "$VERSION" && ! -d "release/previous/$tag" ]] || continue
        mkdir -p "release/previous/$tag"
        if gh release download "$tag" -D "release/previous/$tag" -p bootloader.bin -p partitions.bin \
             -p boot_app0.bin -p firmware.bin -p littlefs.bin; then
            gh release view "$tag" --json body -q .body > "release/previous/$tag/notes.txt"
            gh release download "$tag" -D "release/previous/$tag" -p 'firmware-*.bin' 2>/dev/null || true
        else
            rm -rf "release/previous/$tag"   # releases before v0.2.0 lack some files
        fi
    done
}

case "$CMD" in
    test)   run "$steps_test" ;;
    check)  run "$steps_prep && $steps_check" ;;
    build)  run "$steps_prep && $steps_build" ;;
    lint)   run "$steps_lint" ;;
    format) run 'git update-index -q --refresh; git clang-format --binary "$CLANG_FORMAT" "$(git merge-base HEAD origin/main)" -- src/ test/ include/' ;;
    hw)     run "$steps_hw" ;;
    wokwi-build) run "$steps_prep && python3 scripts/hw/gen_hardware.py >/dev/null && scripts/hw/build_wokwi.sh" ;;
    manual) run "$steps_manual" ;;
    pages)  fetch_previous; run "$steps_prep && $steps_build >/dev/null && $steps_pages" ;;
    shell)  run "bash" ;;
    all)    fetch_previous; run "$steps_test && $steps_prep && $steps_check && $steps_build && $steps_lint && $steps_hw && $steps_manual && $steps_pages && echo 'dev.sh: all checks passed'" ;;
    *)      sed -n '2,10p' "$0"; exit 2 ;;
esac
