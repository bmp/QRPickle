#!/usr/bin/env bash
# Build the firmware and install it over WiFi through the web console's update endpoint: no USB cable,
# so it works while the CYD runs on the battery (USB and the battery switch must never be on together).
# Usage: QRP_ADMIN_PW=<password> tools/ota_upload.sh <device-ip> [env]   (env: cyd, the default, or cyd-screens)
# Only the firmware: data/ (littlefs) changes go through the web console, which keeps profiles and logos.
# The trial-boot guard rolls a bad image back (docs/RELEASING.md); the ELF is kept in release/elf/ to
# decode a crash (CLAUDE.md, "Crashes").
set -euo pipefail
IP="${1:-${QRP_DEVICE_IP:-}}"
ENV="${2:-cyd}"
[ -n "$IP" ] || { echo "usage: QRP_ADMIN_PW=... $0 <device-ip> [env]   (or set QRP_DEVICE_IP)" >&2; exit 2; }
PW="${QRP_ADMIN_PW:?set QRP_ADMIN_PW}"
auth=(--digest -u "admin:$PW")
status() { curl -s -m 8 "${auth[@]}" "http://$IP/api/status"; }
field() { python3 -c "import json,sys; print(json.load(sys.stdin).get('$1', ''))"; }

before=$(status | field fw_version) || { echo "no answer from $IP" >&2; exit 1; }
echo "device $IP runs $before; building $ENV"
pio run -e "$ENV" >/dev/null
bin=".pio/build/$ENV/firmware.bin"
mkdir -p release/elf
cp ".pio/build/$ENV/firmware.elf" "release/elf/firmware-$(git rev-parse --short HEAD)$(git diff --quiet || echo -dirty)-$ENV.elf"

echo "uploading $(stat -c %s "$bin") bytes"
reply=$(curl -s -m 300 "${auth[@]}" -F "update=@$bin" "http://$IP/api/system/update?target=firmware")
echo "device: $reply"
case "$reply" in *failed*) exit 1 ;; esac

echo -n "waiting for the restart"
sleep 10
for _ in $(seq 1 30); do
    if s=$(status) && [ -n "$s" ]; then
        echo
        echo "$s" | python3 -c "import json,sys; d=json.load(sys.stdin); print('back: %s, uptime %s s, reset reason %s' % (d.get('fw_version'), d.get('uptime'), d.get('reset_reason')))"
        exit 0
    fi
    echo -n "."
    sleep 3
done
echo
echo "no answer after the update: check the screen (a failed image rolls back after 3 boots)" >&2
exit 1
