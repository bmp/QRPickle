#!/usr/bin/env bash
# Fuzz the parsers that read outside input (test/fuzz/README.md), on the host with libFuzzer,
# AddressSanitizer and UndefinedBehaviorSanitizer. Needs clang and ArduinoJson from `pio test -e native`.
#   scripts/fuzz.sh [seconds per target, default 60] [target ...]   e.g. scripts/fuzz.sh 300 config mdns
# A crash stops that target and leaves crash-* in .pio/fuzz/<target>/; replay it with
#   .pio/fuzz/<target>/fuzz <crash file>
set -u
cd "$(dirname "$0")/.."
SECS=${1:-60}
shift || true
CXX=${CXX:-clang++}
AJ=.pio/libdeps/native/ArduinoJson/src
[ -d "$AJ" ] || { echo "ArduinoJson missing: run  pio test -e native  once first" >&2; exit 2; }
command -v "$CXX" >/dev/null || { echo "$CXX not found (needs clang with libFuzzer)" >&2; exit 2; }

targets=("$@")
if [ ${#targets[@]} -eq 0 ]; then
  for f in test/fuzz/fuzz_*.cpp; do t=${f##*/fuzz_}; targets+=("${t%.cpp}"); done
fi

fail=0
for t in "${targets[@]}"; do
  out=.pio/fuzz/$t
  mkdir -p "$out/corpus"
  [ -d "test/fuzz/seeds/$t" ] && cp -n test/fuzz/seeds/"$t"/* "$out/corpus/" 2>/dev/null
  if ! "$CXX" -std=c++17 -g -O1 -DUNIT_TEST -DFUZZ \
      -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer \
      -Isrc -Itest/fuzz -I"$AJ" "test/fuzz/fuzz_$t.cpp" -o "$out/fuzz" 2>"$out/build.log"; then
    echo "[$t] BUILD FAILED (see $out/build.log)"; tail -5 "$out/build.log"; fail=1; continue
  fi
  echo "[$t] fuzzing ${SECS}s"
  if (cd "$out" && ./fuzz -max_total_time="$SECS" -max_len=4096 -timeout=10 -rss_limit_mb=1024 \
        -print_final_stats=1 corpus >run.log 2>&1); then
    echo "[$t] ok: $(grep -m1 -oE 'stat::number_of_executed_units: *[0-9]+' "$out/run.log" | grep -oE '[0-9]+') runs," \
         "corpus $(ls "$out/corpus" | wc -l)"
  else
    echo "[$t] FOUND A PROBLEM: $(grep -m1 -E 'ERROR: |runtime error:|SUMMARY:' "$out/run.log")"
    ls "$out"/crash-* "$out"/leak-* "$out"/timeout-* "$out"/oom-* 2>/dev/null | sed 's/^/    /'
    fail=1
  fi
done
exit $fail
