// Unit test of data/www/core.js (the v0.4 web console's pure functions). Run: node test/js/console_test.mjs
import assert from "node:assert/strict";
import { createRequire } from "node:module";
const require = createRequire(import.meta.url);
const { normalize, search, menuFor, route, ledFor, makeStorage, needsText, ago, readMarker, newerThan, uploadQuestion, fsImageProblem,
    keepSpot, spotChoices, rating, fmtUnit, pskSorted, radarXY, radarLabels, CYD_PAGES, pageShown, dataLink, qrzUrl, cloudState, inFirmware, shotName,
    batterySummary, minutesText, gpsQuality, powerText, dewPoint, seaLevel, feelsLike, condensation, histRows, pressureChange, parseTrace, splitTrips, tripGpx, tripCsv, traceFit, traceScale } =
    require("../../data/www/core.js");

// Search: literal (no patterns), case- and accent-insensitive.
const index = [
    { kind: "setting", id: "a", label: "(É) test", words: [] },
    { kind: "setting", id: "grid", label: "Grid square", words: ["locator", "maidenhead"] },
    { kind: "page", id: "profiles", label: "Profiles", words: [] },
];
assert.deepEqual(search(index, "(é").map((r) => r.id), ["a"]);
assert.deepEqual(search(index, "*"), []); // not a pattern; doesn't throw
assert.deepEqual(search(index, "LOCATOR").map((r) => r.id), ["grid"]);
assert.deepEqual(search(index, "  "), []);
assert.deepEqual(search(index, "pro")[0], { kind: "page", id: "profiles", label: "Profiles" });
assert.equal(normalize("Ünïcödé"), "unicode");
// A label match comes before a match in the search words only.
const both = [
    { kind: "setting", id: "w", label: "Weather", words: ["grid"] },
    { kind: "setting", id: "g", label: "Grid square", words: [] },
];
assert.deepEqual(search(both, "grid").map((r) => r.id), ["g", "w"]);

// Menu: only this edition's entries, and only those with a console page.
const menu = [
    { short: "APRS", screen: "APRS" },
    { short: "PSK", screen: "PSK", option: "PSK" },
    { short: "Map", screen: "Map" },
];
const pages = { APRS: { page: "aprs", label: "APRS messages", option: "aprs_msg" }, PSK: { page: "psk" } };
let groups = menuFor(menu, ["aprs_msg", "psk"], pages);
assert.deepEqual(groups.map((g) => g.title), ["", "On the CYD", "Set up", "About"]);
assert.deepEqual(groups[1].items.map((i) => i.page), ["aprs", "psk"]);
assert.equal(groups[1].items[0].label, "APRS messages");
groups = menuFor(menu, ["aprs_msg"], pages); // no PSK in this edition
assert.deepEqual(groups[1].items.map((i) => i.page), ["aprs"]);
groups = menuFor(menu, [], pages); // no messages either: the group goes
assert.deepEqual(groups.map((g) => g.title), ["", "Set up", "About"]);
assert.deepEqual(groups[0].items.map((i) => i.page), ["dashboard"]);

// Routes.
assert.deepEqual(route(""), { page: "dashboard", arg: "" });
assert.deepEqual(route("#/settings/station"), { page: "settings", arg: "station" });
assert.deepEqual(route("#/accounts"), { page: "accounts", arg: "" });
assert.deepEqual(route("#/battery"), { page: "battery", arg: "" });
assert.deepEqual(route("#/gps"), { page: "gps", arg: "" });
assert.deepEqual(route("#/settings/services/APRS%20x"), { page: "settings", arg: "services/APRS x" });
assert.deepEqual(route("#/nope"), { page: "dashboard", arg: "" });
assert.deepEqual(route("#/settings/%E0%A4"), { page: "settings", arg: "" }); // malformed: no throw

// LEDs from the data sources' states.
assert.equal(ledFor("FRESH"), "ok");
assert.equal(ledFor("STALE"), "warn");
assert.equal(ledFor("FAILING"), "warn");
assert.equal(ledFor("NONE"), "off");
assert.equal(ledFor(undefined), "off");

// Storage: a browser that refuses it (private mode, blocked) falls back to defaults and never throws.
const broken = { getItem() { throw new Error("denied"); }, setItem() { throw new Error("denied"); } };
let st = makeStorage(broken);
assert.equal(st.get("qrp.theme", "auto"), "auto");
st.set("qrp.theme", "dark"); // no throw
assert.equal(makeStorage(undefined).get("x", 3), 3);
const mem = new Map();
st = makeStorage({ getItem: (k) => (mem.has(k) ? mem.get(k) : null), setItem: (k, v) => mem.set(k, v) });
st.set("qrp.counts", { a: 2 });
assert.deepEqual(st.get("qrp.counts", {}), { a: 2 });
mem.set("bad", "{not json");
assert.equal(st.get("bad", 7), 7);

// The overall line and ages.
assert.equal(needsText([]), "All well.");
assert.equal(needsText(["wifi"]), "One thing needs you.");
assert.equal(needsText(["wifi", "update"]), "2 things need you.");
assert.equal(ago(5), "just now");
assert.equal(ago(125), "2 min ago");
assert.equal(ago(7300), "2 h ago");
assert.equal(ago(200000), "2 d ago");
assert.deepEqual(gpsQuality({ has_position: true, position_usable: true, fix: false, position_age_ms: 5000 }),
    { usable: true, strict: false });
assert.deepEqual(gpsQuality({ has_position: true, position_usable: true, fix: true, position_age_ms: 5000 }),
    { usable: true, strict: true });
assert.deepEqual(gpsQuality({ has_position: true, position_usable: true, fix: true, position_age_ms: 5001 }),
    { usable: false, strict: false });
assert.deepEqual(gpsQuality({ has_position: true, position_usable: true, fix: true, position_age_ms: -1 }),
    { usable: false, strict: false });
assert.deepEqual(gpsQuality({ has_position: true, position_usable: true, fix: true, position_age_ms: null }),
    { usable: false, strict: false });
assert.deepEqual(gpsQuality({ has_position: false, position_usable: true, fix: true, position_age_ms: 0 }),
    { usable: false, strict: false });
// The firmware image marker (src/core/image_marker.h), read in the browser before an upload.
function image(edition, version, slot = 0x1e0000, first = 0xe9) {
    const b = new Uint8Array(0x200);
    b[0] = first;
    const put = (at, text) => [...text].forEach((c, i) => (b[at + i] = c.charCodeAt(0)));
    put(0x120, "QRPIMG1");
    put(0x128, edition);
    put(0x134, version);
    new DataView(b.buffer).setUint32(0x144, slot, true);
    return b;
}
assert.deepEqual(readMarker(image("lite", "v0.4.0")), { edition: "lite", version: "v0.4.0", slot: 0x1e0000 });
assert.equal(readMarker(image("lite", "v0.4.0", 0x1e0000, 0x00)), null); // littlefs.bin and other files
assert.equal(readMarker(image("lite", "v0.4.0").slice(0, 300)), null); // too short
const noMagic = image("lite", "v0.4.0");
noMagic[0x120] = 0x58;
assert.equal(readMarker(noMagic), null); // a v0.3 image

assert.equal(newerThan("v0.4.1", "v0.4.0"), true);
assert.equal(newerThan("v0.4.0", "v0.4.0"), false);
assert.equal(newerThan("v0.3.10", "v0.4.0"), false);
assert.equal(newerThan("v0.10.0", "v0.9.9"), true);

const editions = [
    { id: "lite", name: "Lite", options: [] },
    { id: "standard", name: "Standard", options: ["PSK", "SATELLITES"] },
];
const names = { PSK: "PSK screen", SATELLITES: "Satellite passes" };
const running = { edition: "standard", version: "v0.4.0", slot: 0x1e0000 };
assert.equal(uploadQuestion(running, { ...running }, editions, names), null); // the same: no question
assert.equal(uploadQuestion(running, { ...running, version: "v0.4.1" }, editions, names), null); // newer: none
assert.equal(uploadQuestion(running, { ...running, version: "v0.3.9" }, editions, names),
    "This file is v0.3.9, older than the running v0.4.0. Install it anyway?");
assert.equal(uploadQuestion(running, { ...running, edition: "lite" }, editions, names),
    "This file is the Lite edition; the CYD runs Standard. Lite has no PSK screen or Satellite passes; " +
    "their settings stay saved. Install it?");
assert.match(uploadQuestion({ ...running, edition: "lite" }, running, editions, names), /Standard edition; the CYD runs Lite\. Install it\?$/);
// A littlefs.bin: LittleFS, and the size of this CYD's file system (a v0.3 one would overwrite it and fail).
function fsImage(blocks, blockSize = 4096) {
    const b = new Uint8Array(64);
    b.set([...("littlefs")].map((c) => c.charCodeAt(0)), 8);
    const v = new DataView(b.buffer);
    v.setUint32(24, blockSize, true);
    v.setUint32(28, blocks, true);
    return b;
}
assert.equal(fsImageProblem(fsImage(0x30), 0x30000, 0x30000), null);
assert.match(fsImageProblem(fsImage(0x70), 0x70000, 0x30000), /another flash layout/i); // v0.3's 448 KiB image
assert.match(fsImageProblem(fsImage(0x30), 0x31000, 0x30000), /another flash layout/i); // not the size it says
assert.match(fsImageProblem(new Uint8Array(64), 0x30000, 0x30000), /not a QRPickle/i); // partitions.bin or other
assert.match(fsImageProblem(fsImage(0x30).slice(0, 20), 0x30000, 0x30000), /not a QRPickle/i);

// Menu: several CYD screens on one console page (DX Cluster, xOTA, HamAlert: Spots) give one entry.
const spotMenu = [{ short: "DX Cluster" }, { short: "xOTA" }, { short: "APRS" }, { short: "HamAlert" }];
const spotPages = { "DX Cluster": { page: "spots", label: "Spots" }, xOTA: { page: "spots", label: "Spots" },
    HamAlert: { page: "spots", label: "Spots" }, APRS: { page: "aprs", label: "APRS" } };
assert.deepEqual(menuFor(spotMenu, [], spotPages)[1].items.map((i) => i.page), ["spots", "aprs"]);

// Spots (web_data.cpp rows: source, time, call, kHz, mode, ref, note, spotter, km, band): the filters.
const rows = [["dx", "01:42", "JA1XYZ", 14074, "FT8", "", "", "VU2AAA", 6400, "20m"],
    ["pota", "01:41", "W1ABC", 7144, "SSB", "US-1234", "", "", -1, "40m"],
    ["ha", "01:30", "EA8ZZ", 50313, "FT8", "DXCC", "", "", -1, "6m"],
    ["sota", "01:20", "VK2QQ", 144300, "SSB", "VK2/SM-012", "", "", -1, "2m"],
    ["dx", "01:10", "4X6AB", 1, "CW", "", "", "", -1, ""]];
const all = { off: {}, band: "", mode: "" };
assert.equal(rows.filter((r) => keepSpot(r, all)).length, 5);
assert.deepEqual(rows.filter((r) => keepSpot(r, { off: { dx: true }, band: "", mode: "" })).map((r) => r[2]), ["W1ABC", "EA8ZZ", "VK2QQ"]);
assert.deepEqual(rows.filter((r) => keepSpot(r, { off: {}, band: "20m", mode: "" })).map((r) => r[2]), ["JA1XYZ"]);
assert.deepEqual(rows.filter((r) => keepSpot(r, { off: {}, band: "", mode: "SSB" })).map((r) => r[2]), ["W1ABC", "VK2QQ"]);
// Choices: bands longest first (2m after 6m, no empty), modes in alphabetical order.
assert.deepEqual(spotChoices(rows, 9), ["40m", "20m", "6m", "2m"]);
assert.deepEqual(spotChoices([["", "", "", 0, "", "", "", "", 0, "70cm"], ["", "", "", 0, "", "", "", "", 0, "160m"]], 9), ["160m", "70cm"]);
assert.deepEqual(spotChoices(rows, 4), ["CW", "FT8", "SSB"]);

// Band ratings (bands::Rating): words beside the LED.
assert.deepEqual(rating(3), { text: "Good", led: "ok" });
assert.deepEqual(rating(1), { text: "Poor", led: "warn" });
assert.deepEqual(rating(0), { text: "--", led: "off" });
assert.deepEqual(rating(99), { text: "--", led: "off" });

// Units (config::TEMP_*, PRES_*, WIND_*, DIST_*): readings are metric, the setting picks what is shown.
assert.equal(fmtUnit("temp", 28.5, 0), "28.5 °C");
assert.equal(fmtUnit("temp", 0, 1), "32.0 °F");
assert.equal(fmtUnit("pres", 1013.25, 0), "1013 hPa");
assert.equal(fmtUnit("pres", 1013.25, 1), "29.92 inHg");
assert.equal(fmtUnit("wind", 10, 0), "10.0 m/s");
assert.equal(fmtUnit("wind", 10, 1), "36 km/h");
assert.equal(fmtUnit("wind", 10, 2), "22 mph");
assert.equal(fmtUnit("wind", 10, 3), "19 kn");
assert.equal(fmtUnit("dist", 100, 0), "100 km");
assert.equal(fmtUnit("dist", 100, 1), "62 mi");
assert.equal(fmtUnit("dist", -1, 0), "--");
assert.equal(fmtUnit("temp", null, 0), "--");

// PSK rows (call, band, mode, snr, km, heard): newest, closest, farthest; unknown distances last.
const psk = [["A", "20m", "FT8", -10, 500, 100], ["B", "20m", "FT8", -5, -1, 300], ["C", "40m", "FT8", 0, 9000, 200]];
assert.deepEqual(pskSorted(psk, "new").map((r) => r[0]), ["B", "C", "A"]);
assert.deepEqual(pskSorted(psk, "near").map((r) => r[0]), ["A", "C", "B"]);
assert.deepEqual(pskSorted(psk, "far").map((r) => r[0]), ["C", "A", "B"]);
assert.equal(psk[0][0], "A"); // a sorted copy

// Radar: north up, east right; beyond the range: on the edge.
const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-9, `${a} != ${b}`);
let [x, y] = radarXY(10, 0, 20, 100);
near(x, 0); near(y, -50);
[x, y] = radarXY(20, 90, 20, 100);
near(x, 100); near(y, 0);
[x, y] = radarXY(80, 180, 20, 100);
near(x, 0); near(y, 100);

// Editions (owner 2026-12-11): Lite shows no CYD screen in the console; Standard PSK, Satellites and APRS; Full all.
// Options as /api/status gives them (docs/features.toml [[option]] editions, lower case).
// The editions as /api/status gives their options (docs/features.toml, owner 2026-12-11).
const ALL_DATA = ["weather", "openweather", "bands", "dx", "xota", "hamalert", "aprs", "aprs_msg", "psk", "map"];
const MINI = ALL_DATA.concat(["setup_usb", "cloud_ota", "profiles", "backup", "mdns", "club_logo", "bme280", "web_shot"]),
    SHACK = MINI.concat(["satellites", "web_spots", "web_weather", "web_bands", "web_psk", "web_sats", "web_aprs"]),
    PORTABLE = SHACK.concat(["sd", "gps", "rtc", "battery", "accel", "sd_cache"]);
const cydMenu = ["Dashboard", "Weather", "Network", "Settings", "DX Cluster", "xOTA", "APRS", "Bands", "HamAlert",
    "Satellites", "PSK", "Map", "GPS", "System"].map((short) => ({ short, option: { PSK: "PSK", Satellites: "SATELLITES", GPS: "GPS" }[short] }));
const cyd = (opts) => (menuFor(cydMenu, opts, CYD_PAGES).find((g) => g.title === "On the CYD") || { items: [] }).items.map((i) => i.page);
assert.deepEqual(cyd(MINI), []);
assert.deepEqual(cyd(SHACK), ["weather", "spots", "aprs", "bands", "sats", "psk"]);
assert.deepEqual(cyd(PORTABLE), cyd(SHACK).concat("gps"));
// A page this edition doesn't show (typed address, old bookmark); every page with an older firmware (no options).
assert.equal(pageShown("spots", MINI), false);
assert.equal(pageShown("aprs", SHACK), true);
assert.equal(pageShown("settings", MINI), true);
assert.equal(pageShown("spots", null), true);
// A page needs the feature it shows too (an edition with the page option but not the data).
assert.equal(pageShown("psk", ["web_psk"]), false);
assert.equal(pageShown("psk", ["web_psk", "psk"]), true);
assert.equal(pageShown("spots", ["web_spots", "hamalert"]), true);
// Profiles is an option too: an edition without it has no Profiles page or menu entry.
const setUp = (opts) => menuFor(cydMenu, opts, CYD_PAGES).find((g) => g.title === "Set up").items.map((i) => i.page);
// No options known (an older firmware, or the status not here yet): every page, as before editions.
assert.deepEqual(cyd(null), cyd(PORTABLE));
assert.deepEqual(setUp(null), ["settings", "profiles", "updates"]);  // Accounts and keys went into Settings (2026-12-14)
assert.ok(setUp(MINI).includes("profiles"));
assert.deepEqual(setUp(MINI.filter((o) => o !== "profiles")), ["settings", "updates"]);
assert.equal(pageShown("profiles", MINI.filter((o) => o !== "profiles")), false);
assert.equal(pageShown("profiles", MINI), true);
// The Dashboard's data rows open the source's console page where the edition shows it.
assert.equal(dataLink("solar", SHACK), "#/bands");
assert.equal(dataLink("solar", MINI), "");
assert.equal(dataLink("pota", PORTABLE), "#/spots");
assert.equal(dataLink("feed", SHACK), "#/sats");
assert.equal(dataLink("ota_check", SHACK), "");
// Cloud OTA: an update for another edition is never offered; the page says to update from a file.
assert.deepEqual(cloudState({ available: true, latest_ver: "v0.4.1" }, "Shack"), { install: true, text: "" });
assert.deepEqual(cloudState({ available: false, latest_ver: "v0.4.0" }, "Shack"), { install: false, text: "You run the latest version." });
const other = cloudState({ available: false, other_edition: true, latest_ver: "v0.4.1" }, "Mini");
assert.equal(other.install, false);
assert.match(other.text, /Mini.*from a file/);
// Web files newer than the firmware (unknown_and_missing_keys): a setting /api/config doesn't return shows
// "not in this firmware" instead of an empty value; secrets count by their _set flag; widgets draw themselves.
const cfgOld = { callsign: "VU3GLJ", apikey_set: true, wifi_list: [] };
assert.equal(inFirmware({ key: "callsign", type: "text" }, cfgOld), true);
assert.equal(inFirmware({ key: "psk_win", type: "choice" }, cfgOld), false);
assert.equal(inFirmware({ key: "apikey", type: "secret" }, cfgOld), true);
assert.equal(inFirmware({ key: "hamalert_pass", type: "secret" }, cfgOld), false);
assert.equal(inFirmware({ key: "altitude", type: "widget" }, cfgOld), true);
assert.equal(inFirmware({ key: "psk_win", type: "choice" }, null), true); // not loaded yet: as before
// The web console's screenshot: named like the SD card's (qrpickle-<local time>-<version>), as a PNG.
assert.equal(shotName(new Date(2026, 11, 4, 20, 9, 3), "v0.4.0"), "qrpickle-20261204T200903-v0.4.0.png");
assert.equal(shotName(new Date(2026, 0, 1, 0, 0, 0), ""), "qrpickle-20260101T000000.png"); // version unknown
assert.equal(shotName(new Date(2026, 0, 1, 0, 0, 0), "v1/../x"), "qrpickle-20260101T000000-v1x.png"); // a safe name
// The Battery page: a menu entry after System only where the edition has the battery.
const about = (opts) => menuFor(cydMenu, opts, CYD_PAGES).find((g) => g.title === "About").items.map((i) => i.page);
assert.deepEqual(about(["battery"]), ["system", "battery", "credits"]);
assert.deepEqual(about(["battery", "gps"]), ["system", "battery", "gps", "credits"]);
assert.deepEqual(about(["gps"]), ["system", "gps", "credits"]);
assert.deepEqual(about([]), ["system", "credits"]);
assert.deepEqual(about(null), ["system", "battery", "gps", "credits"]);
assert.equal(pageShown("battery", []), false);
// Its summary: charging, in use and idle by the current's sign; time left; lowest; the day's totals.
const clock = (ago) => `-${ago}s`;
const bat = { fitted: true, mv: 4117, ma10: -341, percent: 88, minutes_left: -1, lowest_mv: 3650, lowest_ago_s: 600,
    used_mah: 2010, charged_mah: 2400, slot_s: 300, newest_age_s: 10, slots_mv: Array(288).fill(4000), slots_ma10: Array(288).fill(0) };
let t = batterySummary(bat, clock);
assert.equal(t.now, "4.12 V, about 88 %, charging 34 mA");
assert.equal(t.left, "-- while charging");
assert.equal(t.lowest, "3.65 V at -600s");
assert.equal(t.day, "2,010 mAh used, 2,400 mAh charged");
t = batterySummary({ ...bat, ma10: 1800, minutes_left: 125 }, clock);
assert.equal(t.now, "4.12 V, about 88 %, in use 180 mA");
assert.equal(t.left, "about 2 h 05 min");
assert.equal(batterySummary({ ...bat, mv: undefined, ma10: undefined, minutes_left: 125 }, clock).left, "-- (no current reading)");
assert.equal(batterySummary({ ...bat, ma10: 1800 }, clock).left, "-- (no reliable discharge trend)");
assert.equal(batterySummary({ ...bat, ma10: -341, minutes_left: 125 }, clock).left, "-- while charging");
assert.equal(batterySummary({ ...bat, ma10: 30 }, clock).now, "4.12 V, about 88 %, idle, 3 mA");
assert.match(batterySummary({ ...bat, slots_mv: [4000, 4000] }, clock).day, /the last <1 h/);
assert.equal(batterySummary({ fitted: false }, clock).now, "No battery monitor (INA219) found");
assert.equal(batterySummary({ fitted: true, open: true, history_available: true }, clock).now, "No battery connected to the INA219");
assert.equal(batterySummary(null, clock).left, "--");
assert.equal(minutesText(45), "45 min");

// Power save: shown only when Saver or Max; auto is flagged.
assert.equal(powerText({ level: "off", auto: false }), null);
assert.equal(powerText(undefined), null);
assert.deepEqual(powerText({ level: "saver", auto: false }), { text: "Saver", auto: false });
assert.deepEqual(powerText({ level: "max", auto: true }), { text: "Max", auto: true });
assert.deepEqual(powerText({ level: "rover", auto: false }), { text: "Rover", auto: false });
assert.deepEqual(powerText({ level: "gps_only", auto: true }), { text: "GPS only", auto: true });
assert.equal(powerText({ level: "nonsense" }), null);
console.log("console_test: OK");

// qrz.com keeps "/" in a callsign literal (%2F breaks its page).
assert.equal(qrzUrl("JS6UHQ/6"), "https://www.qrz.com/db/JS6UHQ/6");
assert.equal(qrzUrl("JA9OJM/9"), "https://www.qrz.com/db/JA9OJM/9");
assert.equal(qrzUrl("JG3AGB/P"), "https://www.qrz.com/db/JG3AGB/P");
assert.equal(qrzUrl("VU3GLJ"), "https://www.qrz.com/db/VU3GLJ");

// APRS radar labels: nearest first, 14 px apart, the selected one always.
const pts = [{ id: "A", x: 0, y: 5 }, { id: "B", x: 4, y: 5 }, { id: "C", x: 40, y: 0 }, { id: "D", x: 42, y: 2 }];
assert.deepEqual(radarLabels(pts, "", 14), ["A", "C"]);
assert.deepEqual(radarLabels(pts, "B", 14), ["B", "C"]);

// Weather, Local: the shack's air.
const close = (a, b, d = 0.1) => assert.ok(Math.abs(a - b) <= d, `${a} vs ${b}`);
close(dewPoint(25, 57), 15.98);
close(dewPoint(30, 80), 26.17);
assert.equal(dewPoint(25, 0), null);
close(seaLevel(913.2, 880, 25), 1009.14, 0.01);  // as src/core/units.cpp
assert.equal(seaLevel(913.2, null, 25), 913.2);
assert.equal(feelsLike(25, 57), 25);  // under 80 °F: the air temperature
close(feelsLike(35, 60), 45.1, 0.6);  // NWS table: 95 °F, 60 % -> 113 °F
assert.equal(condensation(25, 24).level, "likely");
assert.equal(condensation(25, 21).level, "close");
assert.equal(condensation(25, 16).level, "dry");
let hr = histRows([[253, 571, 9132], [null], [250, 560, 9130]], 120);
assert.deepEqual(hr[0], { ago: 1920, t: 25.3, h: 57.1, p: 913.2 });
assert.equal(hr[1], null);
assert.equal(hr[2].ago, 120);
assert.deepEqual(histRows(null, 5), []);
assert.deepEqual(histRows([[1, 2]], 5), [null]);
assert.equal(pressureChange(hr, 880), null);  // under 11 h
const day = histRows(Array.from({ length: 48 }, (_, i) => [250, 570, 9100 + i]), 0);
const pd = pressureChange(day, null);
close(pd.change, 4.7, 0.01);
assert.equal(pd.trend, "rising");
console.log("console_test (weather): OK");

// GPS trips (the same rule and numbers as test/test_trips: src/services/gps_trips.h).
const H = "uptime_s,utc,lat,lon,grid,speed_kn,course_deg";
const L = (utc, lat, kn = "5.0", grid = "MK82tw") => `100,${utc},${lat.toFixed(6)},77.599073,${grid},${kn},45.0`;
let pt = parseTrace(`${H}\r\n${L(1766570000, 12.921494, "6.4")}\r\nbad,line\n3600,1766570000,91.0,77.5,MK82tw,6.4,45.0\n${"1".repeat(200)}\n`);
assert.equal(pt.header, H);
assert.equal(pt.rows.length, 1);
assert.equal(pt.skipped, 3);
assert.equal(pt.rows[0].utc, 1766570000);
close(pt.rows[0].lat, 12.921494, 1e-9);
close(pt.rows[0].kn, 6.4, 1e-9);
assert.equal(pt.rows[0].grid, "MK82tw");
assert.equal(pt.rows[0].line, L(1766570000, 12.921494, "6.4"));
assert.equal(parseTrace(`${H}\n${L(1766570000, 12.9)}\n100,17665`).rows.length, 1);  // a cut-off last line
const s0 = 1766570000;
let tr = splitTrips(parseTrace([H, L(s0, 12.9), L(s0 + 30, 12.901), L(s0 + 60, 12.902), L(s0 + 661, 12.903), L(s0 + 691, 12.904)].join("\n") + "\n").rows, 600);
assert.equal(tr.length, 2);
assert.equal(tr[0].rows.length, 2);  // newest first
assert.equal(tr[1].rows.length, 3);
assert.equal(splitTrips(parseTrace([L(s0, 12.9), L(s0 + 600, 12.901)].join("\n") + "\n").rows, 600).length, 1);  // exactly the gap: one trip
assert.equal(splitTrips(parseTrace([L(0, 12.9), L(s0, 12.9), L(s0 + 2000, 12.901), L(0, 12.9), L(s0 + 2030, 12.902)].join("\n") + "\n").rows, 600).length, 1);
const two = parseTrace([H, L(s0, 12.9), L(s0 + 30, 12.901)].join("\n") + "\n" + [H, L(s0 + 60, 12.902)].join("\n") + "\n");
assert.equal(splitTrips(two.rows, 600)[0].rows.length, 3);  // across the two files
const sum = splitTrips(parseTrace([L(s0, 12.90, "4.0"), L(s0 + 60, 12.91, "9.5"), L(s0 + 120, 12.92, "3.0", "MK82ua")].join("\n") + "\n").rows, 600)[0];
close(sum.km, 2.22, 0.05);
close(sum.topKn, 9.5, 1e-9);
assert.equal(sum.startUtc, s0);
assert.equal(sum.endUtc, s0 + 120);
const gpx = tripGpx(sum, "Today 09:12");
assert.equal((gpx.match(/<trkpt /g) || []).length, 3);
assert.ok(gpx.startsWith('<?xml version="1.0" encoding="UTF-8"?>'));
assert.ok(gpx.includes('<gpx version="1.1"'));
assert.ok(gpx.includes(`<time>${new Date(s0 * 1000).toISOString().replace(".000Z", "Z")}</time>`));
assert.ok(!tripGpx({ rows: [{ lat: 1, lon: 2, utc: s0, line: "" }] }, "<&>").includes("<&>"));  // the name is escaped
const csv = tripCsv(H, sum);
assert.equal(csv.split("\n")[0], H);
assert.equal(csv.trim().split("\n").length, 4);
const fp = traceFit([{ lat: 12.9, lon: 77.5 }, { lat: 12.9, lon: 77.5 }], 580, 360);
assert.ok(fp.every((q) => Number.isFinite(q.x) && Number.isFinite(q.y)));
assert.deepEqual(fp[0], { x: 290, y: 180 });
const fn = traceFit([{ lat: 12.9, lon: 77.5 }, { lat: 12.90009, lon: 77.5 }], 186, 158);
assert.ok(fn[1].y < fn[0].y);  // north is up
// The scale bar: a round step in the user's unit, labelled with its own decimals (0.05 km, not "0.1 km").
assert.deepEqual(traceScale(2000, false, 140), { px: 100, text: "0.05 km" });
assert.deepEqual(traceScale(1000, false, 140), { px: 100, text: "0.1 km" });
assert.deepEqual(traceScale(1000, true, 140), { px: 80, text: "0.05 mi" });
assert.equal(traceScale(0, false, 140), null);
console.log("console_test (trips): OK");
