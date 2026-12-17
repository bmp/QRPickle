#!/usr/bin/env bash
# Black-box security checks against a running QRPickle web console (review area 1).
# Usage: QRP_ADMIN_PW=<password> tools/web_security_check.sh <device-ip>   (or set QRP_DEVICE_IP)
# The password is on the device's Network screen and in the boot log. The IP comes from DHCP and
# changes, so it is required rather than defaulted (boot log: "[Wi-Fi] Network Link Stable! ... IP:").
set -u
IP="${1:-${QRP_DEVICE_IP:-}}"
[ -n "$IP" ] || { echo "usage: QRP_ADMIN_PW=... $0 <device-ip>   (or set QRP_DEVICE_IP)" >&2; exit 2; }
B="http://$IP"; PW="${QRP_ADMIN_PW:?set QRP_ADMIN_PW}"
pass=0; fail=0
check() { if [ "$2" = "$3" ]; then echo "PASS  $1"; pass=$((pass+1)); else echo "FAIL  $1 (got $2, want $3)"; fail=$((fail+1)); fi; }
code() { curl -s -o /dev/null -m 10 -w '%{http_code}' "$@"; }
auth=(--digest -u "admin:$PW")

check "GET / requires auth"                      "$(code "$B/")" 401
check "GET /api/config requires auth"            "$(code "$B/api/config")" 401
check "wrong password rejected"                  "$(code --digest -u admin:wrong-pw "$B/api/config")" 401
check "POST /api/config/save requires auth"      "$(code -X POST -H 'Content-Type: application/json' -d '{"callsign":"N0BAD"}' "$B/api/config/save")" 401
check "POST /api/system/reboot requires auth"    "$(code -X POST "$B/api/system/reboot")" 401
check "POST /api/system/update requires auth"    "$(code -X POST -F 'f=@/dev/null' "$B/api/system/update?target=firmware")" 401
check "POST /api/cloud_ota/flash requires auth"  "$(code -X POST "$B/api/cloud_ota/flash")" 401
check "POST /api/profiles/delete requires auth" "$(code -X POST "$B/api/profiles/delete?name=x")" 401
check "POST /api/backup/secrets requires auth"  "$(code -X POST -H 'Content-Type: application/json' -d '{"passphrase":"xxxxxxxx"}' "$B/api/backup/secrets")" 401
check "POST /api/backup/restore requires auth" "$(code -X POST -H 'Content-Type: application/json' -d '{}' "$B/api/backup/restore")" 401
check "GET /api/logos requires auth"             "$(code "$B/api/logos")" 401
check "GET /api/logos/get requires auth"         "$(code "$B/api/logos/get?side=left")" 401
check "POST /api/logos/upload requires auth"     "$(code -X POST -F 'f=@/dev/null' "$B/api/logos/upload?side=left")" 401
check "POST /api/logos/delete requires auth"     "$(code -X POST "$B/api/logos/delete?side=left")" 401
check "POST /api/splash/preview requires auth"   "$(code -X POST "$B/api/splash/preview")" 401
check "GET /api/board requires auth"             "$(code "$B/api/board")" 401
check "GET /api/cycle_list requires auth"        "$(code "$B/api/cycle_list")" 401
check "POST /api/board requires auth"            "$(code -X POST -H 'Content-Type: application/json' -d '{"board":"auto"}' "$B/api/board")" 401
check "POST /api/touch/calibrate requires auth"  "$(code -X POST "$B/api/touch/calibrate")" 401
check "POST /api/touch/reset requires auth"      "$(code -X POST "$B/api/touch/reset")" 401
# The edition's options (/api/status "options", features.toml [[option]] ids in lower case): routes of an
# option the edition leaves out aren't registered at all (404), so their checks only run where it's built in.
OPTS=$(curl -s -m 10 "${auth[@]}" "$B/api/status" | python3 -c 'import json,sys; print(" ".join(json.load(sys.stdin).get("options", [])))' 2>/dev/null)
has() { [[ " $OPTS " == *" $1 "* ]]; }
check "GET /api/status lists the edition's options" "$([ -n "$OPTS" ] && echo yes || echo no)" yes
if has sd; then
    check "GET /api/sd requires auth"                "$(code "$B/api/sd")" 401
    check "GET /api/sd/list requires auth"           "$(code "$B/api/sd/list")" 401
    check "GET /api/sd/file requires auth"           "$(code "$B/api/sd/file?name=SCR0001.BMP")" 401
    check "POST /api/sd/screenshot requires auth"    "$(code -X POST "$B/api/sd/screenshot")" 401
    check "POST /api/sd/clear requires auth"         "$(code -X POST "$B/api/sd/clear")" 401
    check "GET /api/sd/file refuses other names"     "$(code "${auth[@]}" "$B/api/sd/file?name=..%2Fconfig.json")" 400
else
    echo "SKIP  SD card checks (not in this edition)"
fi
check "GET /api/config with auth"                "$(code "${auth[@]}" "$B/api/config")" 200
check "GET /api/screen requires auth"            "$(code "$B/api/screen?id=spots")" 401
check "GET /api/screen refuses unknown pages"    "$(code "${auth[@]}" "$B/api/screen?id=..%2Fconfig")" 404
# A screen page: 202 until the main loop has built its snapshot, then valid JSON.
for p in spots weather bands sats aprs; do
    has "web_$p" || { echo "SKIP  /api/screen?id=$p (not in this edition)"; continue; }
    s=202
    for _ in 1 2 3 4 5 6 7 8 9 10; do
        s=$(curl -s -m 10 "${auth[@]}" -o /tmp/qrp_screen.json -w '%{http_code}' "$B/api/screen?id=$p")
        [ "$s" = 202 ] || [ "$s" = 503 ] || break  # 202: being built; 503: busy for now (the console retries too)
        sleep 0.5
    done
    if [ "$s" = 200 ] && python3 -I -m json.tool /tmp/qrp_screen.json >/dev/null 2>&1; then s=json; fi
    check "GET /api/screen?id=$p answers JSON"     "$s" json
done
rm -f /tmp/qrp_screen.json

cfg=$(curl -s -m 10 "${auth[@]}" "$B/api/config")
check "secrets not returned (password empty)"    "$(echo "$cfg" | python3 -c 'import sys,json;d=json.load(sys.stdin);print(all(d.get(k,"")=="" for k in ("password","apikey","aprs_pass","hamalert_pass")))')" True
check "secret tails at most 2 characters"      "$(echo "$cfg" | python3 -c 'import sys,json;d=json.load(sys.stdin);print(all(len(v)<=2 for k,v in d.items() if k.endswith("_tail")))')" True
check "set-flags present"                        "$(echo "$cfg" | python3 -c 'import sys,json;d=json.load(sys.stdin);print("password_set" in d and "apikey_set" in d)')" True
# --digest shows the 401 challenge and the 200 response headers; CSP must be on the final one.
check "CSP header present"                       "$(curl -s -m 10 -D - -o /dev/null "${auth[@]}" "$B/api/status" | grep -ci '^content-security-policy:' | awk '{print ($1>0)?"yes":"no"}')" yes

up1=$(curl -s -m 10 "${auth[@]}" "$B/api/status" | python3 -c 'import sys,json;print(json.load(sys.stdin)["uptime"])')
check "non-string JSON accepted without crash"   "$(code "${auth[@]}" -X POST -H 'Content-Type: application/json' -d '{"callsign":5,"grid":[1],"password":7}' "$B/api/config/save")" 200
sleep 3
up2=$(curl -s -m 10 "${auth[@]}" "$B/api/status" | python3 -c 'import sys,json;print(json.load(sys.stdin)["uptime"])' 2>/dev/null || echo 0)
check "device did not reboot after bad JSON"     "$([ "${up2:-0}" -ge "${up1:-0}" ] && echo yes || echo no)" yes
check "path-traversal profile name rejected"     "$(code "${auth[@]}" "$B/api/profiles/get?name=../www/app")" 404
check "markup profile name rejected"             "$(code "${auth[@]}" -X POST -H 'Content-Type: application/json' -d '{"name":"<img src=x>","config":{}}' "$B/api/profiles/save")" 400
check "unknown board rejected"                   "$(code "${auth[@]}" -X POST -H 'Content-Type: application/json' -d '{"board":"<x>"}' "$B/api/board")" 400
check "non-string board rejected"                "$(code "${auth[@]}" -X POST -H 'Content-Type: application/json' -d '{"board":5}' "$B/api/board")" 400
check "board not in /api/config"                 "$(echo "$cfg" | python3 -c 'import sys,json;print("board" not in json.load(sys.stdin))')" True
check "touch_cal not in /api/config"             "$(echo "$cfg" | python3 -c 'import sys,json;print("touch_cal" not in json.load(sys.stdin))')" True
check "path-traversal profile delete rejected"  "$(code "${auth[@]}" -X POST "$B/api/profiles/delete?name=..%2Fwww%2Findex.html")" 404
echo "RESULT pass=$pass fail=$fail"; [ "$fail" -eq 0 ]
