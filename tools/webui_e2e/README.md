# Web console end-to-end test (on a device)

`device_test.mjs` drives the real web console of a connected CYD in a headless Chromium page and cross-checks every step through the REST API:
- **Admin password:** mismatched or short inputs are rejected; a valid change applies, the old password is refused, and it's changed back through the UI.
- **Profiles:** save a new profile; edit it in the settings form (banner, "Save to Profile", admin fields hidden); the device settings stay unchanged; apply it, and WiFi stays up.
- **Display units:** untick Metric, choose °F/inHg/mph/miles/12-hour, save, reload (kept, box unticked); tick Metric, save, reload (four units metric, clock unchanged, box ticked).
- **Station altitude:** -430 m saved and shown after reload; 12000 m refused by the device; an empty field means not entered.
- **Weather source and time zone:** OpenWeather with a manual offset, then Open-Meteo with the automatic time zone (manual offset greyed out after reload); the device's own choice is put back.
- **Web console files:** stamped with the firmware's version (no banner); the banner's texts for older, unstamped and newer files.
- **WiFi networks:** the list editor shows the device's networks without passwords; saving an unchanged list doesn't restart the CYD.
- **Backup and restore:** the backup contains no secrets; delete, then restore.

At the end it restores the device's settings and admin password exactly, and deletes its test profile (`E2E_Test`). It changes the theme on the device for a few seconds while it runs.

Needs Node 22+ and a Chromium-based browser started with remote debugging. From the repo root:

```bash
chromium --headless=new --remote-debugging-port=9223 --user-data-dir="$(mktemp -d)" about:blank &
QRP_ADMIN_PW=<admin password> node tools/webui_e2e/device_test.mjs <device-ip> 9223
kill %1
```

(Flatpak Ungoogled Chromium: see `tools/webui_screenshots/README.md`.) The password comes only from the environment. Expect `RESULT pass=83 fail=0` (85 with `QRP_LITTLEFS`, 2026-12-10).
A console that doesn't load within 15 s counts as a FAIL: the test prints what the page got and what the CYD was
doing (uptime, refused requests, screen, last jobs), then reloads once so the other checks still run.
