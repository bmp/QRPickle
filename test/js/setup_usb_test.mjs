// Unit test of web-installer/setup-usb.js (Setup over USB: settings, chunks, protocol).
// Run: node test/js/setup_usb_test.mjs
import assert from "node:assert/strict";
import { createRequire } from "node:module";
const require = createRequire(import.meta.url);
const { buildSettings, chunks, parseReply, runSetup, MAX_DATA, openLinePort, closeLinePort, resultText, settingsError } =
    require("../../web-installer/setup-usb.js");
const { serialSupport, readBoard, boardTest, couldMatch, checkPins, touchCalText, touchCalAnswer } = require("../../web-installer/setup-usb.js");

const bytes = s => new TextEncoder().encode(s).length;

// ---- buildSettings: only filled fields; units and clock always ---------------------------------
let s = buildSettings({ callsign: " vu2abc ", grid: "", ssid: "Home", password: "", lat: "12.9", lon: "",
                        offset: "5.5", clock_12h: true, metric: true, unit_temp: "1" });
assert.deepEqual(s, { callsign: "vu2abc", ssid: "Home", offset: 5.5, clock_12h: true,
                      unit_temp: 0, unit_pres: 0, unit_wind: 0, unit_dist: 0 });
s = buildSettings({ lat: "12.9", lon: "77.6", metric: false, unit_temp: "1", unit_pres: "1", unit_wind: "2",
                    unit_dist: "1", clock_12h: false, apikey: "k" });
assert.deepEqual(s, { lat: 12.9, lon: 77.6, latlon_set: true, apikey: "k", wx_src: 1, clock_12h: false,
                      unit_temp: 1, unit_pres: 1, unit_wind: 2, unit_dist: 1 });

// ---- chunks: at most 160 bytes, whole UTF-8 letters, rejoin exactly ---------------------------
const ssid = "x".repeat(150) + "é€" + "y".repeat(400);  // "é" sits across the first 160-byte boundary
const json = JSON.stringify({ ssid });
const parts = chunks(json);
assert.ok(parts.every(p => bytes(p) <= MAX_DATA), "every chunk fits");
assert.equal(parts.join(""), json, "chunks rejoin to the JSON");
assert.ok(parts.length >= 4);
assert.deepEqual(chunks("{}"), ["{}"]);

// ---- parseReply ---------------------------------------------------------------------------------
assert.deepEqual(parseReply("QRPSETUP READY v0.3.1"), { type: "ready", version: "v0.3.1" });
assert.deepEqual(parseReply("QRPSETUP ACK BEGIN"), { type: "ack", seq: "BEGIN" });
assert.deepEqual(parseReply("QRPSETUP ACK 3"), { type: "ack", seq: "3" });
assert.deepEqual(parseReply("QRPSETUP ERR busy"), { type: "err", code: "busy" });
assert.deepEqual(parseReply("QRPSETUP SAVED callsign,ssid KEPT grid ADMIN abcd2345"),
                 { type: "saved", saved: ["callsign", "ssid"], kept: ["grid"], admin: "abcd2345" });
assert.deepEqual(parseReply("QRPSETUP SAVED - KEPT - ADMIN abcd2345"),
                 { type: "saved", saved: [], kept: [], admin: "abcd2345" });
assert.deepEqual(parseReply("QRPSETUP RESTART"), { type: "restart" });
assert.equal(parseReply("[Wi-Fi] Disconnected, reason 8"), null);

// ---- runSetup against a fake board ------------------------------------------------------------
// The fake answers like the firmware; time is simulated (readLine with nothing to read advances
// the clock by its timeout instead of waiting).
function fakeBoard({ readyAfterMs = 0, busyTimes = 0, silent = false, restart = false, info = undefined } = {}) {
    let clock = 0, busy = busyTimes, json = "", want = 0, seq = 0;
    const out = [], sent = [];
    return {
        sent, now: () => clock, advance: ms => { clock += ms; },
        async write(line) {
            sent.push(line);
            if (silent) return;
            const m = line.match(/^QRPSETUP (\w+) ?(\d+)? ?(.*)$/s);
            if (m[1] === "HELLO") { if (clock >= readyAfterMs) out.push("[boot log line]", `QRPSETUP READY ${info ? "v0.3.2" : "v0.3.1"}`); }
            else if (m[1] === "INFO") out.push(info ? `QRPSETUP BOARD ${JSON.stringify(info)}` : "QRPSETUP ERR command");
            else if (m[1] === "BEGIN") { want = +m[2]; json = ""; seq = 0; out.push("QRPSETUP ACK BEGIN"); }
            else if (m[1] === "DATA") {
                if (+m[2] !== seq) { out.push("QRPSETUP ERR seq"); return; }
                json += m[3]; out.push(`QRPSETUP ACK ${seq++}`);
            } else if (m[1] === "APPLY") {
                if (bytes(json) !== want) { out.push("QRPSETUP ERR length"); return; }
                if (busy-- > 0) { out.push("QRPSETUP ERR busy"); return; }
                this.applied = JSON.parse(json);
                out.push(`QRPSETUP SAVED ${Object.keys(this.applied).join(",")} KEPT - ADMIN abcd2345`);
                if (restart) out.push("QRPSETUP RESTART");
            }
        },
        async readLine(timeoutMs) {
            if (out.length) return out.shift();
            clock += timeoutMs;
            return null;
        },
    };
}
const opts = b => ({ now: b.now, sleep: async ms => b.advance(ms), log: () => {} });

let b = fakeBoard({ readyAfterMs: 3000, restart: true });
let r = await runSetup(b, { callsign: "VU2ABC", ssid: "x".repeat(200) }, opts(b));
assert.deepEqual(b.applied, { callsign: "VU2ABC", ssid: "x".repeat(200) });
assert.deepEqual(r, { version: "v0.3.1", saved: ["callsign", "ssid"], kept: [], admin: "abcd2345", restart: true });
const order = b.sent.filter(l => !l.endsWith("HELLO")).map(l => l.split(" ").slice(1, 3).join(" "));
assert.deepEqual(order.slice(0, 2), ["BEGIN " + bytes(JSON.stringify(b.applied)), "DATA 0"]);
assert.equal(order.at(-1), "APPLY");

b = fakeBoard({ busyTimes: 2 });  // a download running: the whole transfer is sent again
r = await runSetup(b, { unit_temp: 1 }, opts(b));
assert.deepEqual(r.saved, ["unit_temp"]);
assert.equal(b.sent.filter(l => l === "QRPSETUP APPLY").length, 3);
assert.equal(r.restart, false);

b = fakeBoard({ silent: true });  // old firmware: no answer
await assert.rejects(runSetup(b, { unit_temp: 1 }, opts(b)), /too old|no answer/i);

b = fakeBoard({ busyTimes: 100 });  // busy for more than 30 s
await assert.rejects(runSetup(b, { unit_temp: 1 }, opts(b)), /busy/i);

// ---- v0.3.2: the board's details (INFO) and the board choice --------------------------------------
const INFO = { id: "2432S028R-2USB", name: "ESP32-2432S028R (2.8\", USB-C + micro-USB)", status: "tested",
               decision_code: "detected", rddid: "8181B3", rdid4: "FFFFFF", rdid4_indexed: "FFFFFF", fw: "v0.3.2" };
assert.deepEqual(parseReply(`QRPSETUP BOARD ${JSON.stringify(INFO)}`), { type: "board", info: INFO });
assert.equal(parseReply("QRPSETUP BOARD {not json"), null);
b = fakeBoard({ info: INFO, readyAfterMs: 2000 });
assert.deepEqual(await readBoard(b, opts(b)), { version: "v0.3.2", info: INFO });
assert.ok(b.sent.includes("QRPSETUP INFO"));
b = fakeBoard();  // v0.3.1: doesn't know INFO
assert.deepEqual(await readBoard(b, opts(b)), { version: "v0.3.1", info: null });
b = fakeBoard({ silent: true });
await assert.rejects(readBoard(b, opts(b)), /too old|no answer/i);
// The choice goes with the other settings; "auto" and "" are left out unless chosen explicitly.
assert.equal(buildSettings({ board: "3248S035R" }).board, "3248S035R");
assert.equal(buildSettings({ board: "auto" }).board, "auto");
assert.equal("board" in buildSettings({ board: "" }), false);
b = fakeBoard({ info: INFO });
r = await runSetup(b, buildSettings({ callsign: "VU2ABC", board: "3248S035R" }), opts(b));
assert.equal(b.applied.board, "3248S035R");

// ---- the Web Serial port: lines in, lines out, and a clean close ------------------------------
// Like Chrome's SerialPort: open() twice throws, close() throws while a stream is locked.
class FakeSerialPort {
    constructor() { this.isOpen = false; this.written = ""; }
    async open() {
        if (this.isOpen) throw new Error("Failed to execute 'open' on 'SerialPort': The port is already open.");
        this.isOpen = true;
        this.readable = new ReadableStream({ start: c => { this.ctrl = c; } });
        this.writable = new WritableStream({ write: ch => { this.written += new TextDecoder().decode(ch); } });
    }
    async close() {
        if (this.readable.locked || this.writable.locked) throw new TypeError("Cannot cancel a locked stream");
        this.isOpen = false;
        this.readable = this.writable = null;
    }
    send(text) { this.ctrl.enqueue(new TextEncoder().encode(text)); }
}

const port = new FakeSerialPort();
await port.open();
let lp = openLinePort(port);
port.send("boot log\r\nQRPSETUP READY v0.3.1\nQRPSETUP AC");
assert.equal(await lp.readLine(500), "boot log");
assert.equal(await lp.readLine(500), "QRPSETUP READY v0.3.1");
assert.equal(await lp.readLine(50), null);  // half a line: wait for the rest
port.send("K 0\n");
assert.equal(await lp.readLine(500), "QRPSETUP ACK 0");
await lp.write("QRPSETUP HELLO");
assert.equal(port.written, "QRPSETUP HELLO\n");
assert.equal(await lp.readLine(30), null);  // a read stays pending when the close comes
await closeLinePort(lp, port);
assert.equal(port.isOpen, false, "the port is closed after a run");
await port.open();  // a second run on the same port works
lp = openLinePort(port);
await closeLinePort(lp, port);
assert.equal(port.isOpen, false);
await port.open();  // left open by an earlier failure: closeLinePort without a line port closes it
await closeLinePort(null, port);
assert.equal(port.isOpen, false);

// ---- what the page says ---------------------------------------------------------------------------
assert.match(resultText({ version: "v0.3.1", saved: [], kept: [], admin: "x", restart: false }),
             /Nothing to change: the board already has these values/);
assert.match(resultText({ version: "v0.3.1", saved: ["grid"], kept: ["offset"], admin: "x", restart: false }),
             /Saved on the board.*grid.*Not changed.*offset/s);

// ---- can this page use Web Serial? -------------------------------------------------------------
// Chrome hides navigator.serial on pages that aren't secure (http://0.0.0.0, a LAN address):
// say that, not "use Chrome".
assert.equal(serialSupport({ isSecureContext: true, navigator: { serial: {} } }), "ok");
assert.equal(serialSupport({ isSecureContext: false, navigator: {} }), "insecure");
assert.equal(serialSupport({ isSecureContext: true, navigator: {} }), "unsupported");

// ---- v0.3.4 board check -------------------------------------------------------------------------
assert.deepEqual(parseReply("QRPSETUP OK BL 128"), { type: "ok", what: "BL 128" });
assert.deepEqual(parseReply("QRPSETUP TOUCH 412 3720 18 220"), { type: "touch", up: false, raw: [412, 3720], ui: [18, 220] });
assert.deepEqual(parseReply("QRPSETUP TOUCH -"), { type: "touch", up: true });
assert.equal(parseReply("QRPSETUP TOUCH 1 2"), null);

// boardTest: sends "QRPSETUP TEST <cmd>", skips log and touch lines, answers {ok, what} or {ok: false, code}
{
    let clock = 0;
    const out = ["[Check] Test pattern, orientation 1", "QRPSETUP TOUCH -", "QRPSETUP OK PATTERN 1"], sent = [];
    const port = { async write(l) { sent.push(l); }, async readLine(t) { if (out.length) return out.shift(); clock += t; return null; } };
    assert.deepEqual(await boardTest(port, "PATTERN 1", { now: () => clock }), { ok: true, what: "PATTERN 1" });
    assert.deepEqual(sent, ["QRPSETUP TEST PATTERN 1"]);
    out.push("QRPSETUP ERR touch capacitive");
    assert.deepEqual(await boardTest(port, "TOUCH ON", { now: () => clock }), { ok: false, code: "touch capacitive" });
    assert.deepEqual(await boardTest(port, "BL 0", { now: () => clock }), { ok: false, code: "no answer" });  // old firmware
}

// The touch buttons: answers (TOUCHCAL/TOUCHRESET) and the calibration text
{
    let clock = 0;
    const out = ["QRPSETUP OK TOUCHCAL"], sent = [];
    const port = { async write(l) { sent.push(l); }, async readLine(t) { if (out.length) return out.shift(); clock += t; return null; } };
    const r = await boardTest(port, "TOUCHCAL", { now: () => clock });
    assert.deepEqual(sent, ["QRPSETUP TEST TOUCHCAL"]);
    assert.match(touchCalAnswer("TOUCHCAL", r), /four crosses/);
    assert.equal(touchCalAnswer("TOUCHRESET", { ok: true, what: "TOUCHRESET" }), "Back to the board's values.");
    out.push("QRPSETUP ERR touch");
    assert.match(touchCalAnswer("TOUCHCAL", await boardTest(port, "TOUCHCAL", { now: () => clock })), /capacitive.*busy/);
    assert.match(touchCalAnswer("TOUCHCAL", { ok: false, code: "command" }), /update/);
    assert.equal(touchCalText({ resistive: true, calibrated: true, x_min: 300, x_max: 3800, y_min: 250, y_max: 3700, swap: true }),
                 "Calibration in use: x 300…3800, y 250…3700, axes exchanged (calibrated)");
    assert.match(touchCalText({ resistive: true, calibrated: false, x_min: 1, x_max: 2, y_min: 3, y_max: 4, swap: false }), /\(board values\)$/);
    assert.equal(touchCalText({ resistive: false, calibrated: false }), "");
    assert.equal(touchCalText(undefined), "");  // firmware before v0.3.3
}

// couldMatch: the other selectable boards with the same screen size; checkPins: the pins each check tests
{
    const boards = [
        { id: "A", name: "A", size: '2.8"', selectable: true, screen_px: [320, 240], backlight: { pin: 21, active_high: true },
          touch: { type: "xpt2046_own", pins: { sclk: 25, mosi: 32, miso: 39, cs: 33, irq: 36 } }, led: [4, 16, 17] },
        { id: "B", name: "B", size: '2.8"', selectable: true, screen_px: [320, 240], backlight: { pin: 27, active_high: true },
          touch: { type: "xpt2046_shared", pins: { cs: 33, irq: 36 } }, led: [4, 16, 17] },
        { id: "C", name: "C", size: '3.5"', selectable: true, screen_px: [480, 320], backlight: { pin: 27, active_high: true },
          touch: { type: "gt911", pins: { sda: 33, scl: 32 } }, led: [4, 16, 17] },
        { id: "D", name: "D", size: '2.8"', selectable: false, screen_px: [320, 240], backlight: { pin: 21 }, touch: { type: "none", pins: {} } },
    ];
    assert.deepEqual(couldMatch(boards, "A").map(b => b.id), ["B"]);
    assert.deepEqual(couldMatch(boards, "nope").map(b => b.id), []);
    boards.push({ id: "E", name: "E", size: '2.4"', selectable: true, screen_px: [320, 240] });
    assert.deepEqual(couldMatch(boards, "A").map(b => b.id), ["B"]);  // 2.4" has the same pixels, not the same size
    // the real list: #31's board offers the other 2.8" boards
    const real = JSON.parse(require("node:fs").readFileSync(new URL("../../data/www/boards.json", import.meta.url))).boards;
    assert.deepEqual(couldMatch(real, "E32R28T").map(b => b.id).sort(),
                     ["2432S028R", "2432S028R-2USB", "2432S028R-ST7789", "2432S028R-USBC", "JC2432W328C"]);
    // the screen didn't answer: the boards whose screens can't be read come first, the rest keep their order
    const unread = couldMatch(real, "2432S028R", false).map(b => b.id);
    assert.deepEqual(unread.slice(0, 3).sort(), ["2432S028R-ST7789", "2432S028R-USBC", "E32R28T"]);
    assert.deepEqual([...unread].sort(), couldMatch(real, "2432S028R").map(b => b.id).sort());
    assert.deepEqual(couldMatch(real, "2432S028R", true), couldMatch(real, "2432S028R"));
    boards.push({ id: "F", name: "F", size: '2.8"', selectable: true, screen_px: [320, 240], reads_id: false });
    assert.deepEqual(couldMatch(boards, "A", false).map(b => b.id), ["F", "B"]);
    assert.deepEqual(couldMatch(boards, "A").map(b => b.id), ["B", "F"]);
    const p = checkPins(boards[0]);
    assert.equal(p.backlight, "pin 21, on when high");
    assert.equal(p.touch, "XPT2046: SCLK 25 · MOSI 32 · MISO 39 · CS 33 · IRQ 36");
    assert.equal(checkPins(boards[2]).touch, "GT911 (capacitive): SDA 33 · SCL 32");
    assert.equal(checkPins(boards[3]).touch, "no touch");
}

// ---- v0.3.7 backups over USB: EXPORT (sealed in the browser) and PUT ------------------------------
{
    const { exportBackup, restoreBackup, crc32 } = require("../../web-installer/setup-usb.js");
    const QRPBackup = require("../../web-installer/backup-crypto.js");
    assert.equal(crc32(new TextEncoder().encode("123456789")), 0xCBF43926);

    const PLAIN = { settings: { password: "wifi-pw", apikey: "k1", admin_password: "Admin123" },
                    profiles: { Home: { apikey: "k2" } } };
    const FILE = { format: "qrpickle-backup", version: 2, settings: { callsign: "VU2ABC", theme_id: 1 },
                   profiles: { Home: { theme_id: 2 }, Field: { theme_id: 3 } }, logos: { left: "GRQAAAIAAgAEAAAAAAECAwQFBgf/////" },
                   secrets_plain: PLAIN };
    // A board with EXPORT and PUT, simulated time; badCrc: the END line's CRC is wrong.
    function backupBoard({ badCrc = false, busyTimes = 0, full = [], profileErr = null,
                           settingsReply = 'QRPSETUP OK PUT {"status":"success","admin_changed":true,"restart":false,"missing":[]}' } = {}) {
        let clock = 0, busy = busyTimes, put = null;
        const out = [], sent = [], puts = [];
        return {
            sent, puts, now: () => clock, advance: ms => { clock += ms; },
            async write(line) {
                sent.push(line);
                let m;
                if (line === "QRPSETUP HELLO") out.push("QRPSETUP READY v0.3.7");
                else if (line === "QRPSETUP EXPORT") {
                    if (busy > 0) { busy--; out.push("QRPSETUP ERR busy"); return; }
                    const bytes = new TextEncoder().encode(JSON.stringify(FILE));
                    out.push(`QRPSETUP EXPORT BEGIN ${bytes.length}`);
                    for (let i = 0, n = 0; i < bytes.length; i += 120, n++)
                        out.push(`[log line]`, `QRPSETUP EXPORT DATA ${n} ${Buffer.from(bytes.slice(i, i + 120)).toString("base64")}`);
                    out.push(`QRPSETUP EXPORT END ${(badCrc ? crc32(bytes) ^ 1 : crc32(bytes)).toString(16).padStart(8, "0")}`);
                } else if ((m = /^QRPSETUP PUT (.+) (\d+)$/.exec(line))) {
                    put = { head: m[1], want: +m[2], text: "", seq: 0 };
                    out.push("QRPSETUP ACK PUT");
                } else if ((m = /^QRPSETUP DATA (\d+) (.*)$/s.exec(line))) {
                    put.text += m[2]; out.push(`QRPSETUP ACK ${put.seq++}`);
                } else if (line === "QRPSETUP COMMIT") {
                    if (busy > 0) { busy--; out.push("QRPSETUP ERR busy"); return; }
                    assert.equal(new TextEncoder().encode(put.text).length, put.want);
                    if (full.includes(put.head)) { out.push("QRPSETUP ERR full"); return; }
                    if (profileErr && put.head.startsWith("PROFILE")) { out.push(`QRPSETUP ERR ${profileErr}`); return; }
                    puts.push({ head: put.head, body: JSON.parse(put.head.startsWith("LOGO") ? `"${put.text}"` : put.text) });
                    out.push(put.head === "SETTINGS" ? settingsReply : "QRPSETUP OK PUT");
                }
            },
            async readLine(ms) { if (out.length) return out.shift(); clock += ms; return null; },
        };
    }
    const bopts = b => ({ now: b.now, sleep: async ms => b.advance(ms) });

    // export: the file has no plain secrets, and its envelope opens with the passphrase
    let b = backupBoard({ busyTimes: 1 });
    const file = await exportBackup(b, "correct horse", bopts(b));
    assert.equal(file.secrets_plain, undefined, "no plain secrets in the file");
    assert.deepEqual(file.profiles, FILE.profiles);
    assert.equal(file.version, 2);
    assert.deepEqual(await QRPBackup.open("correct horse", file.secrets), PLAIN, "the envelope opens");
    b = backupBoard({ badCrc: true });
    await assert.rejects(exportBackup(b, "correct horse", bopts(b)), /check/i, "a bad CRC is an error");

    // restore: profiles, logos, then settings with the secrets in one PUT
    b = backupBoard({ busyTimes: 1 });
    const res = await restoreBackup(b, file, "correct horse", bopts(b));
    assert.deepEqual(b.puts.map(x => x.head), ["PROFILE Home", "PROFILE Field", "LOGO left", "SETTINGS"]);
    assert.deepEqual(b.puts[3].body, { settings: FILE.settings, secrets: PLAIN });
    assert.equal(b.puts[2].body, FILE.logos.left);
    assert.equal(res.admin_changed, true);
    assert.equal(res.profiles, 2);
    assert.deepEqual(res.skipped, []);
    // v0.4: a profile the board has no room for is skipped; the next one, the logos and the settings still go
    b = backupBoard({ full: ["PROFILE Home"],
                      settingsReply: 'QRPSETUP OK PUT {"status":"success","missing":["Home","Field"]}' });
    const part = await restoreBackup(b, file, "correct horse", bopts(b));
    assert.deepEqual(b.puts.map(x => x.head), ["PROFILE Field", "LOGO left", "SETTINGS"]);
    assert.deepEqual(part.skipped, ["Home"]);
    assert.equal(part.profiles, 1);
    assert.deepEqual(part.missing, ["Field"], "a skipped profile isn't reported again as missing its secrets");
    // any other refusal still stops the restore
    b = backupBoard({ profileErr: "write" });
    await assert.rejects(restoreBackup(b, file, "correct horse", bopts(b)), /refused profile home \(write\)/);
    assert.equal(b.puts.length, 0);
    // a wrong passphrase: nothing is sent to the board
    b = backupBoard();
    await assert.rejects(restoreBackup(b, file, "wrong horse", bopts(b)), /passphrase/);
    assert.equal(b.sent.length, 0, "nothing sent after a wrong passphrase");
    // a file without secrets (the web console's, without passwords): settings alone
    b = backupBoard();
    const { secrets, ...plainFile } = file;
    await restoreBackup(b, plainFile, "", bopts(b));
    assert.deepEqual(b.puts.at(-1).body, { settings: FILE.settings });
    await assert.rejects(restoreBackup(backupBoard(), { format: "other" }, "", {}), /not a QRPickle backup/);
    // the board couldn't apply the settings: an error, not "restored"
    b = backupBoard({ settingsReply: 'QRPSETUP OK PUT {"status":"failed"}' });
    await assert.rejects(restoreBackup(b, file, "correct horse", bopts(b)), /settings/);
    b = backupBoard({ settingsReply: "QRPSETUP ERR failed" });
    await assert.rejects(restoreBackup(b, file, "correct horse", bopts(b)), /settings/);
}

console.log("setup_usb_test: all passed");

// ---- WiFi list: one network is ssid/password, several are wifi_list in order -------------------
s = buildSettings({ networks: [{ ssid: " Home ", password: "pw1" }, { ssid: "", password: "x" }, { ssid: "Phone", password: "" },
                               { ssid: "Third", password: "p3" }, { ssid: "Fourth", password: "p4" }] });
assert.deepEqual(s.wifi_list, [{ ssid: "Home", password: "pw1" }, { ssid: "Phone" }, { ssid: "Third", password: "p3" }]);
assert.ok(!("ssid" in s) && !("password" in s));
s = buildSettings({ networks: [{ ssid: "", password: "" }, { ssid: "Only", password: "pw" }] });
assert.equal(s.ssid, "Only"); assert.equal(s.password, "pw"); assert.ok(!("wifi_list" in s));
assert.ok(!("ssid" in buildSettings({ networks: [] })));
assert.equal(settingsError(s), "");
const big = buildSettings({ networks: [1, 2, 3].map(i => ({ ssid: "n" + i, password: "p".repeat(63) })), apikey: "k".repeat(900) });
assert.match(settingsError(big), /WiFi networks don't fit/);
await assert.rejects(runSetup({ write() { throw new Error("no"); }, readLine: async () => null }, big), /too long/);
console.log("wifi list ok");
