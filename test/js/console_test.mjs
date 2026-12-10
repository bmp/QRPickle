// Unit test of data/www/core.js (the v0.4 web console's pure functions). Run: node test/js/console_test.mjs
import assert from "node:assert/strict";
import { createRequire } from "node:module";
const require = createRequire(import.meta.url);
const { normalize, search, menuFor, route, ledFor, makeStorage, needsText, ago, readMarker, newerThan, uploadQuestion, fsImageProblem } =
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
groups = menuFor(menu, [], pages); // Lite: no messages either: the group goes
assert.deepEqual(groups.map((g) => g.title), ["", "Set up", "About"]);
assert.deepEqual(groups[0].items.map((i) => i.page), ["dashboard"]);

// Routes.
assert.deepEqual(route(""), { page: "dashboard", arg: "" });
assert.deepEqual(route("#/settings/station"), { page: "settings", arg: "station" });
assert.deepEqual(route("#/accounts"), { page: "accounts", arg: "" });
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
console.log("console_test: OK");
