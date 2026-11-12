#!/usr/bin/env bash
# Build everything the Wokwi simulation needs (run in the dev container: scripts/dev.sh wokwi-build):
# the chip models (hardware/v0.4/wokwi/chips/*.chip.c -> .wasm, clang + WASI) and the hwtest
# firmware as one merged image (QRPickle's own partition table needs bootloader + table + app).
set -euo pipefail
cd "$(dirname "$0")/../.."
W=hardware/v0.4/wokwi
for c in "$W"/chips/*.chip.c; do
    # -Wno-unused-function: wokwi-api.h defines static helpers a chip may not use.
    clang --target=wasm32-wasi -nostartfiles -Wl,--import-memory -Wl,--export-table -Wl,--no-entry \
        -O2 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Werror -o "${c%.c}.wasm" "$c"
    echo "build_wokwi: ${c%.c}.wasm"
done
pio run -e hwtest >/dev/null
B=${PLATFORMIO_WORKSPACE_DIR:-.pio}/build/hwtest
APP0=$(find "${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages" -name boot_app0.bin | head -1)
ESPTOOL=$(ls -d "${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"/packages/tool-esptoolpy*/ | head -1)
mkdir -p "$W/build"
"${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/penv/bin/python" "$ESPTOOL/esptool.py" --chip esp32 merge-bin \
    -o "$W/build/hwtest.merged.bin" --flash-mode dio --flash-size 4MB \
    0x1000 "$B/bootloader.bin" 0x8000 "$B/partitions.bin" 0xe000 "$APP0" 0x10000 "$B/firmware.bin" >/dev/null
cp "$B/firmware.elf" "$W/build/hwtest.elf"
echo "build_wokwi: $W/build/hwtest.merged.bin"
