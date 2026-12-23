#!/bin/bash
# Cycling test (docs/TESTING.md): every screen and tab cycling can show (core/cycle_list.h, all 16 since v0.3.5)
# every 10 s for $1 minutes, /api/status polled every 2 s, serial logged when a USB port is there (WiFi alone works).
# Reports restarts (uptime going back), aborts, refusals, LVGL peak; restores the owner's settings.
# Usage: QRP_ADMIN_PW=... [QRP_IP=<host>, default qrpickle.local] QRP_SETTINGS=<saved.json> tools/cycle_run.sh <minutes>
# Exit 0 when there was no restart, no abort and cycling really switched screens (a sleeping screen pauses
# cycling: two runs on 2026-12-09 showed one page for 30 min and still passed). Download results: grep the log
# for "[Mem] job". Cycling starts 2 minutes after the wake-up: runs of 2 minutes or less always fail.
MIN=$1; A="--digest -u admin:$QRP_ADMIN_PW"; IP=$(getent ahostsv4 "${QRP_IP:-qrpickle.local}" | awk 'NR==1{print $1}'); [ -n "$IP" ] || { echo "the CYD's name doesn't resolve; set QRP_IP" >&2; exit 2; }; P=$(ls /dev/ttyUSB* 2>/dev/null | head -1); LOG=${QRP_LOG_DIR:-release/logs}/cycle-$MIN.log; SAVED=${QRP_SETTINGS:?set QRP_SETTINGS to a JSON file with the settings to restore (cycle_en, cycle_screens, cycle_s, cycle_order, timeout)}
mkdir -p "$(dirname "$LOG")"; : > $LOG
# No USB (the CYD in its box, on WiFi only): no serial log; aborts then come from /api/status crash below.
[ -n "$P" ] && { stty -F $P 115200 -hupcl raw -echo; (timeout $((MIN*60+60)) cat $P > $LOG 2>&1 &); }
curl -s -m 10 $A -X POST -H "Content-Type: application/json" -d '{"cycle_en":true,"cycle_screens":4294967295,"cycle_s":10,"cycle_order":"","timeout":0}' -o /dev/null http://$IP/api/config/save
# Timeout 0 only stops the screen falling asleep; one already asleep (a restored timeout) stays dark and
# cycling stays paused. The splash preview wakes it; cycling starts 2 minutes later (the touch pause).
sleep 2; curl -s -m 10 $A -X POST -o /dev/null http://$IP/api/splash/preview
prev=0; restarts=0; ok=0; miss=0; pages=""; end=$(( $(date +%s) + MIN*60 ))
while [ $(date +%s) -lt $end ]; do
  s=$(curl -s -m 5 $A http://$IP/api/status | python3 -c "import json,sys; d=json.load(sys.stdin); print(d['uptime'], d.get('ui_page', ''))" 2>/dev/null)
  u=${s%% *}; pg=${s#* }
  if [ -n "$u" ]; then ok=$((ok+1)); [ "$u" -lt "$prev" ] && restarts=$((restarts+1)); prev=$u; pages="$pages $pg"; else miss=$((miss+1)); fi
  sleep 2
done
npages=$(echo $pages | tr ' ' '\n' | sort -u | grep -c .)
for i in 1 2 3 4 5; do curl -s -m 10 $A -X POST -H "Content-Type: application/json" -d "$(cat "$SAVED")" -o /dev/null -w "%{http_code}" http://$IP/api/config/save | grep -q 200 && { echo "settings restored"; break; }; sleep 10; done
sleep 60
m=$(curl -s -m 8 $A http://$IP/api/status | python3 -c "import json,sys; d=json.load(sys.stdin); m=d['mem']; print('uptime',d['uptime'],'min_free',m['heap_min_free'],'min_worst',m.get('heap_min_worst'),'alloc_failed',(m.get('alloc_failed') or {}).get('count'),'largest',m['largest_block'],'largest_min',m['largest_block_min'],'lvgl_max',m['lvgl_max_used'],'refused',m['web_refused'],'stacks',m['stack_free'])" 2>/dev/null)
cause=$(tr -cd '\11\12\15\40-\176' < $LOG | grep -m1 -E "abort\(\) was called|Guru Meditation|panic" )
[ -n "$cause" ] || cause=$(curl -s -m 8 $A http://$IP/api/status | python3 -c "import json,sys; c=json.load(sys.stdin).get('crash'); print('crash record: '+json.dumps(c)[:200] if c else '')" 2>/dev/null)
echo "cycling $MIN min: polls ok $ok, no answer $miss, restarts $restarts, pages shown $npages | ${cause:-no abort}"
[ "$npages" -ge 2 ] || echo "NOT CYCLING: fewer than 2 pages shown (screen asleep, cycling paused or no status answers); the run is invalid"
echo "after: $m"
tr -cd '\11\12\15\40-\176' < $LOG | grep -E "\[Mem\] job" | tail -8
# Freshness per source (/api/status "fresh"): any FAILING source fails the run.
fresh=$(curl -s -m 8 $A http://$IP/api/status | python3 -c "import json,sys; f=json.load(sys.stdin).get('fresh',{}); print(' '.join(k+'='+v['state']+('/'+str(v['age_s'])+'s' if 'age_s' in v else '')+('/f'+str(v['fails']) if v['fails'] else '') for k,v in f.items()))" 2>/dev/null)
echo "fresh: ${fresh:-n/a}"
[ $restarts = 0 ] && [ -z "$cause" ] && [ "$npages" -ge 2 ] && ! echo "$fresh" | grep -q FAILING
