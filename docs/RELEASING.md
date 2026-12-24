# Releasing a New Firmware Version

Releases are created by GitHub Actions (`.github/workflows/release.yml`) **only when you push a version tag**. Pushing ordinary commits to `main` never publishes anything.

Devices on the field pick up new releases through **Cloud OTA** (sidebar menu → **Cloud OTA** → ↻ to check → **INITIATE FIRMWARE FLASH**), so every tag you push ships firmware to users.

## One-time GitHub setup (before the first Pages release)

Releases also publish to **GitHub Pages**: Cloud OTA files under `/ota/` and the browser installer under `/install/` (https://bmp.github.io/QRPickle/install/, also at https://quixotic.bharathpalavalli.com/QRPickle/install/, the address the README gives).

The same site is also published to **Quixotic Pursuits** (https://quixotic.bharathpalavalli.com/QRPickle/, repo `bmp/quixotic`): the release workflow force-pushes it as the single commit of that repo's `qrpickle-site` branch and asks its Pages workflow to rebuild. The step is skipped until the `QUIXOTIC_TOKEN` secret exists (fine-grained token, repository `bmp/quixotic` only, permissions Contents and Actions: read and write). Devices keep using `bmp.github.io/QRPickle/ota/`, so both sites stay.

**Site or docs only (no firmware change):** merge to `main`; `.github/workflows/pages.yml` rebuilds the site (home, Install, Manual, Space feed) from `main` around the latest release's files, which stay byte-identical, and publishes both sites. It runs on pushes that touch `web-installer/`, `README.md`, `docs/` or the two site scripts, or by hand (Actions → Pages → Run workflow). No version bump or tag.
1. Repository **Settings → Pages → Build and deployment → Source: GitHub Actions**.
2. **Settings → Environments → github-pages → Deployment branches and tags → Add rule → Tag, pattern `v*`.** By default only the default branch may deploy, and releases run from tags.

## Version numbers

- The version lives in one place: `FW_VERSION` in `src/core/metadata.h`, e.g. `"v0.1.12"`.
- The format is `vMAJOR.MINOR.PATCH`. Devices compare these numerically and only offer **newer** versions, so `v0.1.10` counts as newer than `v0.1.9`.
- The git tag must be **exactly** the same string as `FW_VERSION`. CI refuses to release if they differ.

| Change | Bump | Example |
|---|---|---|
| Bug fixes only | PATCH | `v0.1.11` → `v0.1.12` |
| New features, settings stay compatible | MINOR | `v0.1.12` → `v0.2.0` |
| Breaking change (partition table, NVS keys, flashing procedure) | MAJOR | `v0.2.0` → `v1.0.0` |

**Never change `partitions.csv` in a Cloud OTA release.** OTA does not rewrite the partition table, so deployed devices would break. Partition changes need a USB flash and a MAJOR bump, with clear release notes.

## Step by step

### 0. Branch
Work on one branch per release, made from `main`: `git switch -c release/v0.2.2 origin/main` (or `feat/<topic>` for a single change). Push it and open a pull request into `main`; CI runs on the pull request and on each later push to it (a pushed branch without a pull request isn't checked). Nothing private is ever committed: personal notes live in the gitignored `docs/private/`.

### 1. Verify on hardware first
On your release branch:
```bash
pio test -e native                 # unit tests
pio check -e cyd --severity=high --severity=medium   # expect "No defects found"
pio run && pio run -t buildfs      # check_size / check_secrets / check_licenses guards run here
pio run -t upload && pio run -t uploadfs
~/.platformio/penv/bin/python -I tools/device_check.py --cycles 10   # expect PASS, wdt=0
```
No cable (the CYD in its box, on the battery or its own supply), all over WiFi:
```bash
QRP_ADMIN_PW=... tools/ota_upload.sh qrpickle.local <env>    # the firmware; <env>: the CYD's edition (cyd, qrpickle-portable, ...)
# then the web files: the web console's filesystem upload (keeps profiles and logos), after the firmware has
# run a minute with WiFi (the trial-boot guard)
QRP_ADMIN_PW=... python3 -I tools/device_check.py --wifi --cycles 10 --secs 120   # expect PASS, wdt=0
```
If the web console changed, also run `QRP_ADMIN_PW=<pw> tools/web_security_check.sh <device-ip>` (expect `fail=0`) and the browser end-to-end test `tools/webui_e2e/device_test.mjs` (expect `fail=0`; see its README).

If the web console's look changed, regenerate the screenshots in `docs/screenshots/` (see `tools/webui_screenshots/README.md`) after the version bump, so they show the new version.

**Device validation gate (owner 2026-12-24, after v0.4.1 shipped a GPS bug):** a release that changes a feature
which reads hardware (GPS, clock, battery monitor, sensor, SD) or depends on one is tagged only when:
- [ ] the feature's own result has been seen on the CYD, not just its part "found": a GPS **fix** on the GPS page
  outdoors, the clock keeping time with WiFi off, the battery level against a meter, a trace written to SD;
- [ ] its parser's tests include lines or readings recorded from the real part (e.g. `test_nmea_real_m8n_second`),
  and a reading that looks odd on the device was compared with the raw data before blaming the hardware;
- [ ] no item for it in `docs/TASKS.md` or the handoff still says validation is open;
- [ ] the full checks ran after the last commit (`scripts/dev.sh all`), and an independent review ran or the owner
  was told it didn't.
If one can't be done, stop and ask the owner; an approval that depends on a result ("if the GPS works") is not
an approval until that result is shown.

The release build must **not** use the `cyd-debug` environment, `-DQRP_TEST_CRASH_AT_BOOT`, `-DQRP_TEST_NETLOCK_HOLD`, `-DQRP_TEST_BAD_FIRST_ADDR`, `-DQRP_STRESS` or `-DQRP_GPS_RAW`.

### 1b. Features, screenshots and the website
Nothing here is automatic; tick each one that applies before the version bump.

**Single source of truth** (AGENTS.md lists the sources):
- [ ] Changed facts were edited only at their source and regenerated (`gen_boards.py`, `gen_flash_docs.py`, `gen_data_flow.py`, `gen_features.py`); the build's checks pass.
- [ ] No doc or website page repeats a generated fact by hand (tested boards, versions, addresses, sizes); it links instead.

**Features** (whenever one is added, changed or removed in this release):
- [ ] `docs/features.toml`: the screen's row (what it shows, where its data comes from) or the feature's bullet, and its `home` line for the website. Then `python3 -I scripts/gen_features.py`; the README section, the manual and the website's home list all follow (the build checks the README).
- [ ] `docs/SETUP.md` (**First-time Setup**, also a manual chapter): new or changed settings, accounts a service needs, first-start steps, menu or button names, and the troubleshooting table.
- [ ] A changed download, background job, list or screen visit: `src/services/sources.h` and `docs/DATA_FLOW.md` (`python3 -I scripts/gen_data_flow.py`; the build checks they match).
- [ ] A new data source or library: `THIRD_PARTY_NOTICES.md` (the build's licence check catches libraries, not web services).
- [ ] `web-installer/pages/install.html` → **What you need**, only if the hardware changes.

**Screenshots** (only new or changed screens, docs/UI_GUIDE.md):
- [ ] Capture them: `pio run -e cyd-screens -t upload`, then `tools/device_screens.py --themes 0 --pages … --shots …` (flash `cyd` back afterwards).
- [ ] Copy the chosen ones into `docs/pics/screens/` (same file name to replace one), and add a row or cell to the **Device Interface** gallery in `docs/FEATURES.md` for a new screen.
- [ ] Rebuild the website's screen tour: `python3 scripts/make_screens_gif.py` (add a new screen's file name to its `ORDER` list), and commit `docs/pics/qrpickle-tour.gif`.

**Website**
- [ ] After the release: both sites show the new version (`/QRPickle/install/` lists it, `ota/<edition>/ota.json` has it for every edition; `ota/ota.json` stays v0.3.9 for v0.3 CYDs).
- [ ] Publishing to Quixotic Pursuits works: the release run's "Publish to Quixotic Pursuits" step is green, not skipped with a warning. Since v0.3.7 the step (`scripts/publish_quixotic.sh`) waits for bmp/quixotic's build, re-runs its failed jobs once (GitHub's artifact hand-over failed once, v0.3.6) and fails unless the live site serves the new version.

### 1c. Size review (every release, owner 2026-12-03)
Look for ways to make the firmware and the code smaller without giving up a feature, a check or a safety
margin. Record the numbers and what was done in `docs/TASKS.md` under the release.
- [ ] Firmware: image size and its share of the OTA slot (`check_size.py`), the largest contributors from a
  map file (`PLATFORMIO_BUILD_FLAGS='-Wl,-Map,${BUILD_DIR}/firmware.map' pio run`, `tools/dram_report.py`
  for DRAM), library and framework parts the firmware doesn't use, duplicated tables and strings.
- [ ] Code: duplicated logic (one source per fact, e.g. `core/geo.h`), dead code, modules that grew past one
  purpose.
- [ ] Each candidate measured before and after; nothing merged that changes behaviour without tests showing
  it doesn't.

### 2. Update the changelog and bump the version
Summarise what changed since the last release for users: `git log <last tag>..HEAD --oneline`. Add a section at the top of `CHANGELOG.md`:
```markdown
## v0.2.2 (2026-10-12)

One-line summary of the release (devices show "v0.2.2: <this line>", at most 127 characters with the version: the summary at most 119; `release_notes.py` checks it from v0.4.0)

Before you update
- ...

Fixed
- ...
```
**Before you update (owner rule 2026-12-08):** whenever a release changes something a user must know before or
right after updating, the section starts (after the summary line) with a **Before you update** list, in plain words
for users. It covers, when they apply:
- which parts to update and in what order: upload firmware first; keep Wi-Fi active and verify authenticated
  `GET /api/status` checks for at least 60 seconds after its restart; only then upload `littlefs.bin` if `data/`
  changed. The filesystem update restarts the device, and restarting before the trial boot passes can roll back the
  firmware. Also explain the filesystem rules in "What devices do with a release" below (web console upload keeps
  profiles and logos, a USB install erases them, back up first with the manual link);
- what a rollback to the previous version would show with the new files (e.g. pictures it can't find);
- anything the user has to do afterwards (reload the web console, re-enter a key, recalibrate touch);
- controls that moved or disappeared (where to find them now);
- behaviour that changes without the user doing anything (a data source switched, a default changed), and any use
  limits that come with it (a non-commercial service);
- settings that are reset, renamed or migrated, and partition or USB-only changes.
Write it while working on the change, not at release time: each commit that brings such a change adds its line.

**This section is the release notes**: the release workflow extracts it with `scripts/release_notes.py` for the GitHub Release and the Cloud OTA notes, and fails if it's missing. CI also checks on every pull request that the section for the current `FW_VERSION` exists.

Then edit `src/core/metadata.h`:
```cpp
constexpr const char* FW_VERSION     = "v0.2.2";
```
and commit both, e.g. `git commit -am "v0.2.2: changelog and version"`. Push the branch.

### 3. Merge the PR, then tag `main`
Merge the pull request on GitHub (any merge style works, since the notes don't come from a commit message). Then tag `main`:
```bash
git fetch origin
git tag v0.2.2 origin/main
git push origin v0.2.2
```
Only the **tag push** starts the release. CI checks that the tag equals `FW_VERSION`.

### 4. Watch CI
On GitHub → **Actions** → "Auto-Build and Release":
1. Checks that the tag matches `FW_VERSION`.
2. Runs the unit tests.
3. Builds the firmware and filesystem.
4. Builds the PDF manual.
5. Publishes the release with these files:
   - `firmware.bin`, `firmware.bin.sha256`, `littlefs.bin` (`firmware.bin` is the default edition)
   - `firmware-<id>.bin` and `firmware-<id>.bin.sha256` for each other edition (`make_pages_site.py --other-editions`)
   - `bootloader.bin`, `partitions.bin`, `boot_app0.bin` (for the installer's version list)
   - a ZIP containing everything, plus the licence texts
6. Downloads the images of earlier releases (v0.2.0 and later) and publishes **GitHub Pages**: `ota/<edition>/ota.json` + `firmware.bin` for every edition (what v0.4 devices update from; `ota/ota.json` stays the last layout A release, which v0.3 devices read), the `install/` page with a version list, and the microsite pages (built by `scripts/make_pages_site.py`).

Merging the release PR also starts `pages.yml` (site-only rebuilds); it sees that `main` already says the new version and skips itself ("the release workflow publishes the site"), so it can't publish the old release over the new one.

### 5. Verify the release on a device
On a CYD running the previous version, open the sidebar menu → **Cloud OTA**, tap ↻, then **INITIATE FIRMWARE FLASH**. On the serial log, expect:
```
[OTA Worker] SHA-256 verified.
[OTA Guard] Armed: 3 trial boots, fallback slot app0
[OTA Guard] Trial boot of new image, 2 attempt(s) left after this one
[OTA Guard] New image healthy (60 s with WiFi); rollback disarmed.
```
The **"New image healthy"** line has to appear. If the new firmware can't run for 60 seconds with WiFi within 3 boots, the device **rolls back to the previous version automatically**.

## What devices do with a release

| Step | Behaviour |
|---|---|
| Check | Reads `https://bmp.github.io/QRPickle/ota/<edition>/ota.json` (with HamAlert/APRS paused for memory); offers it only if newer and it has a valid SHA-256 |
| Download | Streams `firmware.bin` into the inactive app slot |
| Integrity | Compares against the SHA-256 in `ota.json`; refuses on mismatch, and never flashes a release without one |
| Safety net | Trial-boot guard: no healthy boot within 3 tries → previous version restored |

Cloud OTA updates **firmware only**. If `data/` changed (web console files), users must also upload `littlefs.bin` (web console → **Updates** → From a file), or flash it by USB. Writing the filesystem erases profiles and splash logos. The web console's filesystem upload (since v0.2.6) reads them first and writes them back after the restart, since v0.3.7 with the passwords and keys saved in profiles; installing over USB (website installer, esptool) erases them with nothing kept. Backups (Profiles → Download Backup, or the website's Back up over USB) hold settings, profiles and logos, and with a passphrase the passwords and keys. **Every release that changes `data/` says in its notes:** upload `littlefs.bin`, back up first with a link to the manual section [Back up before updating the files](https://quixotic.bharathpalavalli.com/QRPickle/manual/#back-up-before-updating-the-files), and a USB install erases profiles and logos.

## When something goes wrong

**CI says "Tag vX != FW_VERSION vY":** you tagged before bumping, or the strings differ. Delete the tag, fix it, re-tag:
```bash
git tag -d v0.1.12
git push origin :refs/tags/v0.1.12
# fix metadata.h, commit, then tag and push again
```

**A bad release is already out:**
- Devices that couldn't boot it have already rolled back by themselves.
- To stop new installs, publish a fixed **higher** version (e.g. `v0.1.13`). Devices never install an older version, so don't re-release the old number.
- Don't overwrite or force-push tags. The workflow intentionally can't.

**A test build reached a device:** reflash over USB (`pio run -t upload`), or upload a good `firmware.bin` through the web console.

## Users without Cloud OTA

**Easiest:** open https://quixotic.bharathpalavalli.com/QRPickle/install/ in Chrome or Edge, pick a version, connect the CYD by USB and click **Install** (ESP Web Tools). It writes the firmware and the filesystem (erasing saved profiles); settings in NVS are kept unless the user ticks "Erase device".

The version list holds the newest 5 releases from v0.2.0 on. CI downloads the earlier ones' five images from their GitHub releases, so **don't delete release assets** of versions that should stay installable. Older versions are a way to roll back by hand; Cloud OTA never downgrades.

Pre-built files are also attached to every GitHub release. The USB and web-flasher instructions in the README ("Easy Web Installation") use these offsets:

<!-- BEGIN generated: flash offsets (scripts/gen_flash_docs.py from partitions.csv) -->
| File | Offset |
|---|---|
| `bootloader.bin` | `0x1000` |
| `partitions.bin` | `0x8000` |
| `boot_app0.bin` | `0xE000` |
| `firmware.bin` | `0x10000` |
| `littlefs.bin` | `0x3D0000` |
<!-- END generated: flash offsets -->
