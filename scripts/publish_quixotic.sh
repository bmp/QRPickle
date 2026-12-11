#!/usr/bin/env bash
# Publish the built site (./site) to Quixotic Pursuits (repo bmp/quixotic, branch qrpickle-site) and make sure
# it went live. Used by .github/workflows/release.yml and pages.yml (one copy of the steps).
#
# bmp/quixotic's Pages workflow builds the site only when asked (the branch has no workflow), and its deploy
# step once failed on GitHub's side ("No artifacts named github-pages", v0.3.6, 2026-12-05) while this step
# reported success. So: ask for the build, wait for that run, re-run its failed jobs once, and with
# EXPECT_VERSION set, wait until the live site's installer (install/versions.json "latest") shows that version (fails the step otherwise).
#
# Env: QUIXOTIC_TOKEN (fine-grained, bmp/quixotic: Contents and Actions read/write), FW_VERSION (commit message),
# EXPECT_VERSION (optional, e.g. v0.3.7).
set -euo pipefail

REPO=bmp/quixotic
API="https://api.github.com/repos/${REPO}"
# Not ota/ota.json: since v0.4 it stays the last layout A release (v0.3 CYDs read it; make_pages_site.py).
SITE_VERSIONS="https://quixotic.bharathpalavalli.com/QRPickle/install/versions.json"
auth=(-H "Authorization: Bearer ${QUIXOTIC_TOKEN}" -H "Accept: application/vnd.github+json")

latest_run() {  # id, status, conclusion of the newest dispatched Pages run
  curl -fsS "${auth[@]}" "${API}/actions/workflows/pages.yml/runs?event=workflow_dispatch&per_page=1" |
    python3 -c 'import json,sys; r=json.load(sys.stdin)["workflow_runs"]; r=r[0] if r else {}; print(r.get("id",0), r.get("status",""), r.get("conclusion") or "")'
}

run_attempt() {  # $1: run id
  curl -fsS "${auth[@]}" "${API}/actions/runs/$1" | python3 -c 'import json,sys; print(json.load(sys.stdin).get("run_attempt",1))'
}

wait_run() {  # $1: run id; prints its conclusion when done (10 min at most)
  for _ in $(seq 60); do
    read -r _id status conclusion < <(curl -fsS "${auth[@]}" "${API}/actions/runs/$1" |
      python3 -c 'import json,sys; r=json.load(sys.stdin); print(r["id"], r["status"], r.get("conclusion") or "")')
    if [ "$status" = completed ]; then echo "$conclusion"; return; fi
    sleep 10
  done
  echo timed_out
}

# 1. Push the site as the branch's only commit (installer images don't pile up in history).
cd site
git init -q -b qrpickle-site
git config user.name "github-actions[bot]"
git config user.email "41898333+github-actions[bot]@users.noreply.github.com"
git add -A
git commit -q -m "QRPickle ${FW_VERSION:-site} site"
git push -f "https://x-access-token:${QUIXOTIC_TOKEN}@github.com/${REPO}.git" qrpickle-site
rm -rf .git
cd ..

# 2. Ask for the build and find that run (the newest dispatched one, newer than before the request).
read -r before _ _ < <(latest_run)
curl -fsS -X POST "${auth[@]}" "${API}/actions/workflows/pages.yml/dispatches" -d '{"ref":"main"}'
run=0
for _ in $(seq 30); do
  sleep 5
  read -r run _ _ < <(latest_run)
  [ "$run" != "$before" ] && [ "$run" != 0 ] && break
done
if [ "$run" = "$before" ] || [ "$run" = 0 ]; then
  echo "::error::The Quixotic Pursuits build didn't start (bmp/quixotic, workflow Pages)."
  exit 1
fi

# 3. Wait for it; re-run its failed jobs once (GitHub's artifact hand-over between upload and deploy fails now
#    and then).
result=$(wait_run "$run")
if [ "$result" != success ]; then
  echo "::warning::Quixotic Pursuits build ${run}: ${result}; re-running its failed jobs once."
  attempt=$(run_attempt "$run")
  curl -fsS -X POST "${auth[@]}" "${API}/actions/runs/${run}/rerun-failed-jobs"
  # Until GitHub registers the re-run, the run still reads "completed" from the first attempt.
  for _ in $(seq 30); do
    sleep 5
    [ "$(run_attempt "$run")" -gt "$attempt" ] && break
  done
  result=$(wait_run "$run")
fi
if [ "$result" != success ]; then
  echo "::error::Quixotic Pursuits build ${run} failed twice (${result}): https://github.com/${REPO}/actions/runs/${run}"
  exit 1
fi

# 4. Release: the live site serves this version.
if [ -n "${EXPECT_VERSION:-}" ]; then
  for _ in $(seq 40); do
    got=$(curl -fsS "${SITE_VERSIONS}?t=$(date +%s)" | python3 -c 'import json,sys; print(json.load(sys.stdin).get("latest",""))' || true)
    if [ "$got" = "$EXPECT_VERSION" ]; then echo "Quixotic Pursuits serves ${got}."; exit 0; fi
    sleep 15
  done
  echo "::error::quixotic.bharathpalavalli.com still serves ${got:-nothing} instead of ${EXPECT_VERSION} after 10 minutes."
  exit 1
fi
echo "Quixotic Pursuits build ${run}: success."
