---
name: release-prep
description: Prepare a QRPickle release branch for its pull request - walks docs/RELEASING.md steps 1 to 2 (checks, features/screens/website checklist, size review, CHANGELOG with "Before you update", FW_VERSION) and reports what is done and what is missing. Stops before merging, tagging or pushing.
disable-model-invocation: true
argument-hint: "[vX.Y.Z]"
---

# Release prep (QRPickle)

The procedure is `docs/RELEASING.md`. Read it now, in full: it changes between releases and wins
over anything here. This skill only makes sure every step is walked and reported.

**Never** merge, push, tag or create a GitHub release here. Those are the owner's steps and need
explicit confirmation each time (CLAUDE.md "Release process").

## 0. Where we are

- Version: the argument, else ask. Check the branch is `release/<version>` from `main`.
- Last tag: `git describe --tags --abbrev=0 origin/main`; the change set: `git log <last>..HEAD --oneline`
  and `git diff --stat <last>..HEAD`.
- From the diff, note which areas changed: `src/`, `data/` (filesystem update needed), `partitions.csv`
  (forbidden in a Cloud OTA release), screens in `src/ui/screens/`, `src/services/sources.h`,
  settings (`config_json`), libraries (`platformio.ini`), `boards/boards.toml`.

## 1. Checks (RELEASING.md step 1)

Use the build-verify skill (build with no warnings, `pio check`, size, lint, buildfs), plus
`pio test -e native`. Device steps (`-t upload`, `device_check.py`, `web_security_check.sh`,
`webui_e2e`) need the owner's board: list them with the exact commands and ask before running any
upload. Confirm that no test flag or `cyd-debug` is in the release build.

## 2. Checklist (RELEASING.md 1b and 1c)

Go through every box in 1b and 1c. For each one, mark it **done** (with the evidence: file, commit, command
output), **missing** (what to do) or **n/a** (why, from the diff). Use the diff to decide: e.g. a
new screen means screenshots, the `FEATURES.md` gallery and the tour GIF; changed settings mean `SETUP.md`;
a changed feature means `features.toml` + `gen_features.py`. For new or changed screens, remind the owner
of the mockup approval and the cycling question (auto memory).

## 3. Changelog and version (RELEASING.md step 2)

- `CHANGELOG.md`: a section for the version, with a summary line of 127 characters or fewer. Draft from the log, written
  for users, not developers.
- **Before you update**: check each case RELEASING.md lists against the diff (`data/` changed ->
  update order and filesystem rules; moved controls; defaults or data sources that change by
  themselves; use limits; settings reset or migrated). Missing lines are the most common miss: say
  which commits need one.
- `FW_VERSION` in `src/core/metadata.h` equals the version (editing it asks for permission).
- `python3 -I scripts/release_notes.py <version>` prints the section (CI's check, `ci.yml`).

## 4. Report

A table of every step: done / missing / n/a with evidence, then the remaining owner actions in order
(device checks, merge the PR, then the tag command from RELEASING.md step 3, to be run only on request).
