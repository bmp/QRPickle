---
name: crash-decode
description: Use when a QRPickle device crashed, panicked, rebooted by itself, hit a watchdog or shows a crash in /api/status (crash.backtrace, crash_steps) or [CRASHLOG] lines on serial; decodes the backtrace with the matching ELF and explains where it stopped.
---

# Crash decode (QRPickle)

Turn a crash record into source lines. A backtrace decoded with the wrong ELF gives confident,
wrong answers, so matching the build comes first.

## 1. Get the record

Prefer the web API (no serial: opening the port can reset the board, and DTR held is the factory
reset, CLAUDE.md "Device checks"):

```bash
curl -s --digest -u "admin:$QRP_ADMIN_PW" "http://<ip>/api/status" \
  | jq '{fw_version, reset_reason, crash, crash_steps}'
```

Never print or log the password; if `QRP_ADMIN_PW` isn't set, ask the owner to export it. The IP:
the device's Network screen, or `qrpickle.local`. If the board is only on USB, use the
`[CRASHLOG]` lines from a running capture (`tools/serial_soak.py`, or `stty -F <port> -hupcl raw; cat`).

No `crash` key means the last reset wasn't a recorded panic. Reset reasons and their meaning:
`docs/DEBUGGING.md` ("Reset reasons"). A watchdog reset has breadcrumbs but may have no backtrace.

## 2. Find the exact ELF

The ELF has to be the one that was flashed:
- `release/elf/` (gitignored) holds copies: `tools/ota_upload.sh` names them
  `firmware-<sha>[-dirty]-<env>.elf`; older ones have hand-picked names. Match by the git sha, env and
  time of the flash. Ask the owner if more than one could fit; don't guess.
- `.pio/build/<env>/firmware.elf` only if nothing was built since that flash.
- A published release: CI doesn't publish the ELF. Say so; a rebuild from the tag is only
  trustworthy if the decoded frames make sense (step 3).

## 3. Decode

```bash
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32-elf-addr2line -pfiaC -e <elf> <addr> <addr> ...
```

Sanity check: frames should resolve to real functions that can call each other. Many `??` or
unrelated functions mean the ELF doesn't match: stop and say so.

## 4. Read the breadcrumbs

`crash_steps` gives each task's last `crashlog::mark(slot, step)`. Find the meaning with
`grep -rn "SLOT_<NAME>, <step>" src/` (slot names: `src/core/crashlog.h`). Steps 101-105 come from
`connect_host()`; see `docs/DEBUGGING.md` for the documented ones.

## 5. Report

- The decoded stack, top frame first, as `file:line function`.
- Which task was running (core, breadcrumbs) and what each task was doing.
- The likely cause, tied to the bug classes in `docs/MEMORY.md` "Rules" and CLAUDE.md (heap/TLS
  out of memory, `lv_*` from a task, DNS, NetLock, a stack overflow) - marked as a hypothesis until
  checked. Then use superpowers:systematic-debugging before proposing a fix.
- Which ELF you used and why it matches.
