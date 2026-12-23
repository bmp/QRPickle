# Development Container

`scripts/dev.sh` runs every check in a container with the same tools and versions as CI, so
"works on my machine" and "works in CI" are the same thing. It needs podman or docker; the image is
built from `Containerfile` on first use (a few minutes) and rebuilt when `Containerfile` changes.

```bash
scripts/dev.sh all        # everything below; ends with "dev.sh: all checks passed"
scripts/dev.sh test       # native unit tests
scripts/dev.sh check      # cppcheck (no defects allowed)
scripts/dev.sh build      # firmware + LittleFS image (size, secret and licence guards run here)
scripts/dev.sh lint       # ruff, clang-format on changed lines, CHANGELOG section for FW_VERSION
scripts/dev.sh format     # apply clang-format (CI's version) to the lines you changed
scripts/dev.sh manual     # PDF manual -> release/QRPickle_Documentation_<version>-container.pdf
scripts/dev.sh pages      # GitHub Pages site (Cloud OTA + installer) -> release/site
scripts/dev.sh shell      # a shell inside the container
scripts/dev.sh --ubuntu 24.04 all   # the same on another Ubuntu (default 26.04, like CI)
```

What's inside (pinned in `Containerfile`, the same as in `.github/workflows/`): Ubuntu 26.04,
PlatformIO 6.2.0, clang-format 19.1.7, ruff 0.16.10, Typst 0.15.1, and Ubuntu's pandoc and
ImageMagick (the versions the CI runner installs).

Notes:
- Build output and PlatformIO's packages live in podman/docker volumes
  (`qrpickle-workspace3-<ubuntu>`, `qrpickle-core3-<ubuntu>`; the volumes without the 3 hold core 2 builds of v0.2.x), not in the source tree, so the
  container never mixes with a local `pio` build. Remove them to start clean:
  `podman volume rm qrpickle-workspace3-26.04 qrpickle-core3-26.04`.
- The source is mounted with `:z` (SELinux shared label). With `:Z` every run gets a private
  label and files copied into the cache volume become unreadable to the next run.
- Flashing and device tests run on the host, over USB or WiFi: `pio run -t upload` or
  `tools/ota_upload.sh`, `tools/device_check.py` (`--wifi` without a cable), `tools/web_security_check.sh`,
  `tools/webui_e2e/`.
- Verified on 2026-10-10: `all` passes on Ubuntu 24.04 and 26.04 and both produce the same
  firmware SHA-256 as each other.
- CI moved to the `ubuntu-26.04` runner in v0.2.3 (GitHub's `ubuntu-latest` switches from 19 October 2026).

## Building without the container (Arduino core 3)

Since v0.3.0 the firmware builds on Arduino core 3.3 / ESP-IDF 5.5 through the pioarduino
platform (pinned in `platformio.ini`). Three things differ from the old espressif32 platform:

- **Python 3.14 or older, one that system updates don't replace.** pioarduino doesn't run on 3.15
  yet. A `pio` installed on the system or Homebrew Python breaks when that Python is upgraded
  (2026-11-20: Fedora and Homebrew moved to 3.15 and both `pio` and `~/.platformio/penv` stopped
  with "bad interpreter" / "Python version must be 3.10 ... 3.14"). Use a Python that `uv` manages:

  ```bash
  uv python install 3.14
  uv tool install --python 3.14 "platformio==6.2.0"   # puts pio in ~/.local/bin
  rm -rf ~/.platformio/penv                            # only if it points at a Python that is gone
  pio pkg install -e cyd                               # pioarduino recreates penv with the same Python
  ```

  Both environments then point at `~/.local/share/uv/python/cpython-3.14-*` (a link to the newest
  3.14 patch release that `uv` installed), which system and Homebrew upgrades don't touch.
- **Node.js and npm** (since v0.4). The build makes the web console smaller with terser
  (`scripts/console_bundle.py`); the first build installs it into `tools/minify/node_modules`
  from `tools/minify/package-lock.json` (`npm ci --prefix tools/minify` does the same by hand).
  The web console's tests (`test/js/`) need Node too. The container has both.
- **PlatformIO 6.2.0 in pioarduino's own environment.** pioarduino creates `~/.platformio/penv`
  with a PlatformIO version it then rejects (`IncompatiblePlatform ... 6.2.0-post.1`). Once, after
  `pio pkg install -e cyd`: `~/.platformio/penv/bin/uv pip install -p ~/.platformio/penv/bin/python "platformio==6.2.0"`.
  CI and `scripts/dev.sh` do this for you.
- **VS Code's PlatformIO extension** uses the same `~/.platformio/penv`. Set both in the VS Code
  user settings:

  ```json
  "platformio-ide.useBuiltinPIOCore": true,
  "platformio-ide.customPATH": "/home/<you>/.local/share/uv/python/cpython-3.14-linux-x86_64-gnu/bin"
  ```

  With `useBuiltinPIOCore` off the extension looks for `pio` on its own PATH, which usually lacks
  `~/.local/bin` ("Could not find compatible PlatformIO Core"). Without `customPATH` it picks the
  first `python3` on the PATH (Homebrew or Fedora, 3.15). The extension also expects a
  `penv/state.json`, which pioarduino doesn't write; when it is missing, the extension deletes
  `penv` and rebuilds it with that Python, and the build then fails with "Python version must be
  3.10 ... 3.14" (2026-12-09). After recreating `penv` as above, write the file once:

  ```bash
  ~/.platformio/penv/bin/python -I -c 'import json,os,platform,time; t=int(time.time()); print(json.dumps({"created_on":t,"python":{"path":os.path.expanduser("~/.platformio/penv/bin/python"),"version":platform.python_version()},"installer_version":"1.2.2","platform":{"platform":platform.platform(),"release":platform.release()},"last_piocore_version_check":t}))' > ~/.platformio/penv/state.json
  ```

  Then reload the VS Code window (Ctrl+Shift+P, "Developer: Reload Window").
- **The first build rebuilds the framework** (~7 minutes) because `custom_sdkconfig` changes it,
  and writes `.dummy/`, `managed_components/`, `sdkconfig.*`, `CMakeLists.txt` and
  `dependencies.lock` into the project root (gitignored). A build after a settings change may
  stop once with `FileNotFoundError: .pio/build/cyd`; run it again.

- **`setTimeout()` on a network client takes milliseconds on core 3** (it falls through to
  `Stream::setTimeout()`); core 2's `WiFiClient::setTimeout()` took seconds. A leftover
  `setTimeout(10)` made the SOTA login wait 10 ms (found by the v0.3.0 stress run).

A PlatformIO folder shared with older projects on core 2 can break their toolchain; use a separate
one if you need both (`PLATFORMIO_CORE_DIR=/path/to/other pio run`).
