// Setup over USB (pure functions, no DOM): the settings the page sends, their chunks and the line
// protocol with the board (firmware: src/services/setup_serial_proto.h). Used by pages/setup.html;
// tested by test/js/setup_usb_test.mjs.
const MAX_DATA = 160;          // bytes of JSON per DATA line (the board's USB buffer holds 256)
const READY_WAIT_MS = 40000;   // opening the port may restart the board: boot + up to 20 s WiFi wait
const MAX_JSON = 1024;         // bytes of JSON the board accepts (setup_serial_proto.h)
const MAX_NETWORKS = 3;        // WiFi networks the page offers (the board keeps 5)
const BUSY_RETRY_MS = 2000, BUSY_GIVE_UP_MS = 30000;

const utf8Length = s => new TextEncoder().encode(s).length;

// Only filled fields (empty ones keep what the board has); units and the clock always.
function buildSettings(f) {
    const out = {};
    for (const k of ["callsign", "grid", "apikey", "hamalert_pass", "aprs_pass"]) {
        const v = (f[k] ?? "").toString().trim();
        if (v) out[k] = v;
    }
    // Networks in the order they are tried. One is the plain ssid/password; several are the whole list (it wins on
    // the board). An empty password is left out: the board keeps the one saved for that name.
    const nets = (f.networks ?? [{ ssid: f.ssid, password: f.password }])
        .map(n => ({ ssid: (n?.ssid ?? "").toString().trim(), password: (n?.password ?? "").toString().trim() }))
        .filter(n => n.ssid).slice(0, MAX_NETWORKS);
    if (nets.length === 1) {
        out.ssid = nets[0].ssid;
        if (nets[0].password) out.password = nets[0].password;
    } else if (nets.length > 1) {
        out.wifi_list = nets.map(n => (n.password ? n : { ssid: n.ssid }));
    }
    if (out.apikey) out.wx_src = 1;  // a key means OpenWeather (v0.3.5: Open-Meteo, the default, needs none)
    const lat = parseFloat(f.lat), lon = parseFloat(f.lon);
    if (Number.isFinite(lat) && Number.isFinite(lon)) Object.assign(out, { lat, lon, latlon_set: true });
    const offset = parseFloat(f.offset);
    if (Number.isFinite(offset)) out.offset = offset;
    out.clock_12h = !!f.clock_12h;
    for (const k of ["unit_temp", "unit_pres", "unit_wind", "unit_dist"]) out[k] = f.metric ? 0 : (parseInt(f[k]) || 0);
    const board = (f.board ?? "").toString().trim();  // v0.3.2: "auto" or a board id (boards.json)
    if (board) out.board = board;
    return out;
}

// The JSON the board gets, or an error text for the page when it is more than the board accepts.
function settingsError(settings) {
    if (utf8Length(JSON.stringify(settings)) <= MAX_JSON) return "";
    return "These settings are too long for the board (over " + MAX_JSON + " bytes). " +
        ((settings.wifi_list?.length ?? 0) > 1 ? "The WiFi networks don't fit: use shorter names or passwords, or send fewer networks. " : "") +
        "Send them in two steps, or add the rest in the web console.";
}

// Splits text into pieces of at most max UTF-8 bytes without cutting a letter.
function chunks(text, max = MAX_DATA) {
    const out = [];
    let cur = "", len = 0;
    for (const ch of text) {
        const n = utf8Length(ch);
        if (len + n > max) { out.push(cur); cur = ""; len = 0; }
        cur += ch;
        len += n;
    }
    if (cur || !out.length) out.push(cur);
    return out;
}

function parseReply(line) {
    const m = /^QRPSETUP (\S+) ?(.*)$/.exec(line || "");
    if (!m) return null;
    const [, cmd, rest] = m;
    if (cmd === "READY") return { type: "ready", version: rest };
    if (cmd === "ACK") return { type: "ack", seq: rest };
    if (cmd === "ERR") return { type: "err", code: rest };
    if (cmd === "RESTART") return { type: "restart" };
    if (cmd === "OK") return { type: "ok", what: rest };  // v0.3.4 board check
    if (cmd === "TOUCH") {
        if (rest === "-") return { type: "touch", up: true };
        const t = /^(-?\d+) (-?\d+) (-?\d+) (-?\d+)$/.exec(rest);
        return t ? { type: "touch", up: false, raw: [+t[1], +t[2]], ui: [+t[3], +t[4]] } : null;
    }
    if (cmd === "BOARD") {
        try { return { type: "board", info: JSON.parse(rest) }; } catch (e) { return null; }
    }
    if (cmd === "SAVED") {
        const s = /^(\S+) KEPT (\S+) ADMIN (\S+)$/.exec(rest);
        if (!s) return null;
        const list = x => (x === "-" ? [] : x.split(","));
        return { type: "saved", saved: list(s[1]), kept: list(s[2]), admin: s[3] };
    }
    return null;
}

// Reads lines until a protocol reply (other lines are the board's log) or the deadline.
async function nextReply(port, ms, now) {
    const end = now() + ms;
    while (now() < end) {
        const r = parseReply(await port.readLine(Math.min(250, end - now())));
        if (r) return r;
    }
    return null;
}

// HELLO until the board answers READY (opening the port may restart it); rejects when it never does.
async function hello(port, now) {
    const helloEnd = now() + READY_WAIT_MS;
    while (now() < helloEnd) {
        await port.write("QRPSETUP HELLO");
        const r = await nextReply(port, 1000, now);
        if (r?.type === "ready") return r;
    }
    throw new Error("No answer from the board: its firmware is too old for setup over USB (v0.3.1 or newer), " +
                    "or another program has the port open.");
}

// What the board detected (v0.3.2 and newer): { version, info } with info = the BOARD reply's JSON
// (as /api/board), or null when the firmware doesn't know INFO (v0.3.1).
async function readBoard(port, { now = () => Date.now() } = {}) {
    const ready = await hello(port, now);
    await port.write("QRPSETUP INFO");
    const r = await nextReply(port, 3000, now);
    return { version: ready.version, info: r?.type === "board" ? r.info : null };
}

// ---- Board check (v0.3.4): one command, its OK or ERR (log and touch lines skipped). Firmware before
// v0.3.4 doesn't know TEST and answers "ERR command"; one that doesn't answer at all: "no answer".
async function boardTest(port, command, { now = () => Date.now(), waitMs = 3000 } = {}) {
    await port.write(`QRPSETUP TEST ${command}`);
    const end = now() + waitMs;
    while (now() < end) {
        const r = parseReply(await port.readLine(Math.min(250, end - now())));
        if (r?.type === "ok") return { ok: true, what: r.what };
        if (r?.type === "err") return { ok: false, code: r.code };
    }
    return { ok: false, code: "no answer" };
}

// The boards that could be fitted instead of `currentId`: the other selectable boards with the same screen
// size, in inches and pixels (boards.json, from boards/boards.toml). Trying one is safe: the firmware switches off any pin that
// would drive against a chip of the detected board (the pin-conflict table). readable === false (the screen
// didn't answer its ID read): the boards whose screens can't be read either come first (reads_id).
function couldMatch(boards, currentId, readable = true) {
    const cur = boards.find(b => b.id === currentId);
    if (!cur) return [];
    const list = boards.filter(b => b.id !== currentId && b.selectable !== false && b.size === cur.size &&
                                    String(b.screen_px) === String(cur.screen_px));
    return readable === false ? [...list.filter(b => b.reads_id === false), ...list.filter(b => b.reads_id !== false)]
                              : list;
}

const TOUCH_NAMES = { xpt2046_own: "XPT2046", xpt2046_shared: "XPT2046 (on the screen's bus)", gt911: "GT911 (capacitive)",
                      cst816s: "CST816S (capacitive)" };

// What each check tests, in words: { backlight, touch }.
function checkPins(board) {
    const bl = board.backlight || {};
    const t = board.touch || { type: "none", pins: {} };
    const pins = Object.entries(t.pins || {}).map(([k, v]) => `${k.toUpperCase()} ${v}`).join(" · ");
    return {
        backlight: bl.pin == null ? "no backlight pin" : `pin ${bl.pin}, on when ${bl.active_high === false ? "low" : "high"}`,
        touch: t.type === "none" || !t.type ? "no touch" : `${TOUCH_NAMES[t.type] || t.type}: ${pins}`,
    };
}

// port: { write(line), readLine(timeoutMs) -> line or null }. Resolves to
// { version, saved, kept, admin, restart }; rejects with a message for the page.
async function runSetup(port, settings, { now = () => Date.now(), sleep = ms => new Promise(r => setTimeout(r, ms)),
                                          log = () => {} } = {}) {
    const tooLong = settingsError(settings);
    if (tooLong) throw new Error(tooLong);
    const ready = await hello(port, now);
    log(`Board answered: QRPickle ${ready.version}`);

    const json = JSON.stringify(settings);
    const parts = chunks(json);
    const busyEnd = now() + BUSY_GIVE_UP_MS;
    for (;;) {
        await port.write(`QRPSETUP BEGIN ${utf8Length(json)}`);
        let r = await nextReply(port, 3000, now);
        if (r?.type !== "ack" || r.seq !== "BEGIN") throw new Error(`The board refused the start (${r?.code || "no answer"}).`);
        for (let i = 0; i < parts.length; i++) {
            await port.write(`QRPSETUP DATA ${i} ${parts[i]}`);
            r = await nextReply(port, 3000, now);
            if (r?.type !== "ack" || r.seq !== String(i)) throw new Error(`Sending failed at part ${i + 1} (${r?.code || "no answer"}).`);
        }
        await port.write("QRPSETUP APPLY");
        r = await nextReply(port, 5000, now);
        if (r?.type === "err" && r.code === "busy") {
            if (now() >= busyEnd) throw new Error("The board stayed busy with a download; try again in a minute.");
            log("The board is busy with a download; trying again...");
            await sleep(BUSY_RETRY_MS);
            if (now() < busyEnd) continue;
            throw new Error("The board stayed busy with a download; try again in a minute.");
        }
        if (r?.type !== "saved") throw new Error(`The board did not save the settings (${r?.code || "no answer"}).`);
        const restart = (await nextReply(port, 1000, now))?.type === "restart";
        return { version: ready.version, saved: r.saved, kept: r.kept, admin: r.admin, restart };
    }
}

// A Web Serial port (already open) as the { write, readLine } runSetup() uses. The text decoder is
// piped from port.readable; closeLinePort() must undo that before the port can close.
function openLinePort(port) {
    const enc = new TextEncoder();
    const decoder = new TextDecoderStream();
    const piped = port.readable.pipeTo(decoder.writable).catch(() => {});  // ends when the reader is cancelled
    const reader = decoder.readable.getReader();
    const writer = port.writable.getWriter();
    let buf = "", pending = null;
    return {
        reader, writer, piped,
        write: line => writer.write(enc.encode(line + "\n")),
        async readLine(ms) {
            const end = Date.now() + ms;
            for (;;) {
                const i = buf.indexOf("\n");
                if (i >= 0) {
                    const line = buf.slice(0, i).replace(/\r$/, "");
                    buf = buf.slice(i + 1);
                    return line;
                }
                const left = end - Date.now();
                if (left <= 0) return null;
                pending ??= reader.read();
                let timer;
                const r = await Promise.race([pending, new Promise(res => { timer = setTimeout(() => res(null), left); })]);
                clearTimeout(timer);
                if (!r) return null;  // timed out; the read stays pending for the next call
                pending = null;
                if (r.done) return null;
                buf += r.value;
            }
        },
    };
}

// Closes the port, also after an error or when a line port was never made (an earlier failure
// left it open). Chrome refuses to close a port while its streams are locked.
async function closeLinePort(lp, port) {
    if (lp) {
        try { await lp.reader.cancel(); } catch (e) { /* already closed */ }
        await lp.piped;
        try { lp.reader.releaseLock(); } catch (e) { /* released */ }
        try { lp.writer.releaseLock(); } catch (e) { /* released */ }
    }
    try { await port.close(); } catch (e) { /* not open */ }
}

// "ok", "insecure" (Chrome hides Web Serial on http pages other than localhost) or "unsupported".
function serialSupport(win) {
    if (win.navigator && "serial" in win.navigator) return "ok";
    return win.isSecureContext === false ? "insecure" : "unsupported";
}

const escapeHtml = t => String(t).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));

// What the page shows after runSetup() (HTML).
function resultText(r) {
    const head = r.saved.length
        ? `<strong>Saved on the board</strong> (QRPickle ${escapeHtml(r.version)}): ${escapeHtml(r.saved.join(", "))}.`
        : `<strong>Nothing to change: the board already has these values</strong> (QRPickle ${escapeHtml(r.version)}).`;
    const kept = r.kept.length ? `<br><strong>Not changed</strong> (check the value): ${escapeHtml(r.kept.join(", "))}.` : "";
    const login = `<br>Web console login: user <code>admin</code>, password <code>${escapeHtml(r.admin)}</code> ` +
                  "(also on the board's Network screen).";
    const next = r.restart
        ? "<br>The board restarts now to join your WiFi. Its address then shows on the Network screen; open it in your browser."
        : "<br>Open the address on the board's Network screen in your browser for every other setting.";
    return head + kept + login + next;
}

// ---- Backups over USB (v0.3.7): EXPORT and PUT (firmware: setup_serial.cpp). The secrets arrive in plain
// text over the cable and are sealed here with the passphrase (backup-crypto.js) before anything is saved;
// a restore opens them here, so the passphrase never reaches the board.
const PROFILE_NAME_RE = /^[A-Za-z0-9_-]{1,24}$/;
const backupCrypto = () => (typeof QRPBackup !== "undefined" ? QRPBackup : require("./backup-crypto.js"));

// CRC-32 (IEEE, as zlib and the board's END line).
function crc32(bytes) {
    let crc = 0xFFFFFFFF;
    for (const b of bytes) {
        crc ^= b;
        for (let k = 0; k < 8; k++) crc = (crc >>> 1) ^ (0xEDB88320 & -(crc & 1));
    }
    return (crc ^ 0xFFFFFFFF) >>> 0;
}

const fromB64 = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));

// Writes `line` until the board's first answer is not "ERR busy" (a download holds its memory); returns it.
async function untilNotBusy(port, line, wait, { now, sleep, log }) {
    const busyEnd = now() + BUSY_GIVE_UP_MS;
    for (;;) {
        await port.write(line);
        const r = await wait();
        if (r?.type !== "err" || r.code !== "busy") return r;
        if (now() >= busyEnd) throw new Error("The board stayed busy with a download; try again in a minute.");
        log("The board is busy with a download; trying again...");
        await sleep(BUSY_RETRY_MS);
    }
}

// The board's backup file, its secrets sealed with `passphrase` (a "secrets" envelope as the web console's).
async function exportBackup(port, passphrase, { now = () => Date.now(), sleep = ms => new Promise(r => setTimeout(r, ms)),
                                                log = () => {} } = {}) {
    await hello(port, now);
    const begin = await untilNotBusy(port, "QRPSETUP EXPORT", async () => {
        const end = now() + 5000;
        while (now() < end) {
            const line = await port.readLine(Math.min(250, end - now()));
            const m = /^QRPSETUP EXPORT BEGIN (\d+)$/.exec(line || "");
            if (m) return { type: "begin", bytes: +m[1] };
            const r = parseReply(line);
            if (r?.type === "err") return r;
        }
        return null;
    }, { now, sleep, log });
    if (begin?.type !== "begin") throw new Error(`The board did not send its backup (${begin?.code || "no answer"}).`);
    const parts = [];
    let crc = null;
    const end = now() + 60000;
    while (crc === null && now() < end) {
        const line = await port.readLine(Math.min(1000, end - now()));
        let m;
        if ((m = /^QRPSETUP EXPORT DATA (\d+) (\S+)$/.exec(line || ""))) {
            if (+m[1] !== parts.length) throw new Error("The backup arrived out of order: try again.");
            parts.push(fromB64(m[2]));
        } else if ((m = /^QRPSETUP EXPORT END ([0-9a-f]{8})$/.exec(line || ""))) {
            crc = parseInt(m[1], 16);
        }
    }
    const bytes = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
    parts.reduce((at, p) => (bytes.set(p, at), at + p.length), 0);
    if (crc === null || bytes.length !== begin.bytes || crc32(bytes) !== crc)
        throw new Error("The backup failed its check (a line was lost or garbled): try again.");
    const file = JSON.parse(new TextDecoder().decode(bytes));
    const plain = file.secrets_plain;
    delete file.secrets_plain;
    file.created = new Date().toISOString();
    file.secrets = await backupCrypto().seal(passphrase, plain);
    return file;
}

// One part of a restore: PUT <head> <bytes>, DATA lines, COMMIT. Returns the OK line's text after "PUT".
async function putPart(port, head, text, opts) {
    const parts = chunks(text);
    const r = await untilNotBusy(port, `QRPSETUP PUT ${head} ${utf8Length(text)}`, async () => {
        let a = await nextReply(port, 3000, opts.now);
        if (a?.type !== "ack" || a.seq !== "PUT") return a || { type: "err", code: "no answer" };
        for (let i = 0; i < parts.length; i++) {
            await port.write(`QRPSETUP DATA ${i} ${parts[i]}`);
            a = await nextReply(port, 3000, opts.now);
            if (a?.type !== "ack" || a.seq !== String(i)) return a || { type: "err", code: "no answer" };
        }
        await port.write("QRPSETUP COMMIT");
        return nextReply(port, 10000, opts.now);
    }, opts);
    if (r?.type !== "ok" || !/^PUT\b/.test(r.what))
        throw Object.assign(new Error(`The board refused ${head.toLowerCase()} (${r?.code || "no answer"}).`), { code: r?.code || "no answer" });
    return r.what.slice(3).trim();
}

// Writes a backup file to the board: each profile, each logo, then the settings with the secrets (one change on
// the board; a restart, if the network changed, comes last). The secrets are opened first: a wrong passphrase
// sends nothing. A new profile the board has no room for ("ERR full", v0.4) is skipped and the rest goes on (an
// existing one can still be updated). Resolves to { profiles, logos, admin_changed, restart, missing, skipped }.
async function restoreBackup(port, file, passphrase, { now = () => Date.now(), sleep = ms => new Promise(r => setTimeout(r, ms)),
                                                       log = () => {} } = {}) {
    if (file?.format !== "qrpickle-backup" || typeof file.profiles !== "object") throw new Error("This is not a QRPickle backup file.");
    let plain;
    if (file.secrets) {
        try { plain = await backupCrypto().open(passphrase, file.secrets); }
        catch (e) { throw new Error(e.message === "wrong passphrase" ? "Wrong passphrase: nothing was sent to the board." : "The file's passwords and keys are damaged."); }
    }
    const opts = { now, sleep, log };
    await hello(port, now);
    const names = Object.keys(file.profiles).filter(n => PROFILE_NAME_RE.test(n));
    const skipped = [];
    for (const name of names) {
        log(`Profile ${name}...`);
        try { await putPart(port, `PROFILE ${name}`, JSON.stringify(file.profiles[name]), opts); }
        catch (e) { if (e.code !== "full") throw e; skipped.push(name); }
    }
    const sides = Object.keys(file.logos || {}).filter(s => s === "left" || s === "right");
    for (const side of sides) {
        log(`Splash logo (${side})...`);
        await putPart(port, `LOGO ${side}`, file.logos[side], opts);
    }
    let result = {};
    if (file.settings || plain) {
        log("Settings, passwords and keys...");
        const body = { settings: file.settings || null };
        if (plain) body.secrets = plain;
        if (!file.settings) delete body.settings;
        try { result = JSON.parse(await putPart(port, "SETTINGS", JSON.stringify(body), opts) || "{}"); } catch (e) { if (!(e instanceof SyntaxError)) throw e; }
        if (result.status !== "success") throw new Error("The board could not apply the settings, passwords and keys; try again.");
    }
    return { profiles: names.length - skipped.length, logos: sides.length, admin_changed: !!result.admin_changed,
             restart: !!result.restart, missing: (result.missing || []).filter(m => !skipped.includes(m)), skipped };
}

// The touch calibration in use, from the BOARD reply's touch_cal (resistive boards only; "" otherwise).
function touchCalText(tc) {
    if (!tc || !tc.resistive) return '';
    return `Calibration in use: x ${tc.x_min}…${tc.x_max}, y ${tc.y_min}…${tc.y_max}${tc.swap ? ', axes exchanged' : ''} ` +
        `(${tc.calibrated ? 'calibrated' : 'board values'})`;
}

// The page's sentence for the answer to TEST TOUCHCAL or TEST TOUCHRESET (boardTest's result).
function touchCalAnswer(command, r) {
    if (r.ok) {
        return command === 'TOUCHCAL' ? 'The calibration screen is open on the CYD: tap the four crosses, then check before saving. Connect again to see the new values.' : 'Back to the board\'s values.';
    }
    if (r.code === 'touch') return 'This board\'s touch doesn\'t need calibrating (capacitive), or the CYD is busy: try again in a moment.';
    if (r.code === 'command') return 'This firmware doesn\'t know this: update the CYD to v0.4 or newer.';
    return r.code === 'no answer' ? 'No answer from the board.' : `The board said: ${r.code}`;
}

if (typeof module !== "undefined") {
    module.exports = {MAX_DATA, MAX_JSON, MAX_NETWORKS, settingsError, buildSettings, chunks, parseReply, runSetup, readBoard, boardTest, couldMatch, checkPins, touchCalText, touchCalAnswer, openLinePort, closeLinePort, crc32, exportBackup, restoreBackup, resultText, escapeHtml, serialSupport};
}
