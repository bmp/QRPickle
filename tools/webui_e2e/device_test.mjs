// End-to-end test of the web console ON A DEVICE, in a real (headless) Chromium page:
// admin password change, profiles (save, edit in form, apply, delete), backup and restore.
// Every result is cross-checked through the REST API. The device's settings and admin password
// are restored at the end. See README.md in this folder.
//   QRP_ADMIN_PW=... node tools/webui_e2e/device_test.mjs <device-ip> [devtools-port]
import { createHash, randomBytes } from "node:crypto";
import { readFileSync } from "node:fs";

const IP = process.argv[2];
const DEVTOOLS = `http://127.0.0.1:${process.argv[3] || 9223}`;
const ORIGINAL_PW = process.env.QRP_ADMIN_PW;
if (!IP || !ORIGINAL_PW) { console.error("usage: QRP_ADMIN_PW=... node device_test.mjs <device-ip> [devtools-port]"); process.exit(2); }
const BASE = `http://${IP}`;
const TEST_PROFILE = "E2E_Test";
// The profile cap (src/services/profile_cap.h MAX_PROFILES) and the test profiles made to reach it.
const CAP = 6, capProfiles = ["E2E_Cap_over"];
const removeCapProfiles = async () => { for (const name of capProfiles.splice(0)) await api(`/api/profiles/delete?name=${name}`, { method: "POST" }); };
const TEST_PW = "E2e!" + randomBytes(4).toString("hex");   // 12 printable chars, no spaces

let password = ORIGINAL_PW;   // what the browser answers to the login prompt
let passed = 0, failed = 0;
const check = (ok, what) => { ok ? passed++ : failed++; console.log(`${ok ? "PASS" : "FAIL"}  ${what}`); };
const sleep = ms => new Promise(r => setTimeout(r, ms));

// ---- REST API with Digest auth (MD5, qop=auth), for cross-checks --------------------------
// The CYD answers 503 while a download needs its memory (as the web console does: data/www/busy_retry.js).
async function api(path, o = {}) {
    for (let i = 1; ; i++) {
        const res = await apiOnce(path, o);
        if (res.status !== 503 || i >= 5) return res;
        await sleep(1000 * i);
    }
}
async function apiOnce(path, { method = "GET", body, pw = password } = {}) {
    const url = BASE + path;
    const opts = { method, headers: body ? { "Content-Type": "application/json" } : {}, body: body && JSON.stringify(body) };
    let res = await fetch(url, opts);
    if (res.status !== 401) return res;
    const h = res.headers.get("www-authenticate") || "";
    const p = Object.fromEntries([...h.matchAll(/(\w+)="?([^",]+)"?/g)].map(m => [m[1], m[2]]));
    // HTTP Digest auth (RFC 7616) requires MD5: the device's web server speaks Digest MD5 only.
    // Nothing is stored; this only answers the login challenge.
    const md5 = s => createHash("md5").update(s).digest("hex");
    const cnonce = randomBytes(8).toString("hex"), nc = "00000001";
    const ha1 = md5(`admin:${p.realm}:${pw}`), ha2 = md5(`${method}:${path}`);
    const response = md5(`${ha1}:${p.nonce}:${nc}:${cnonce}:auth:${ha2}`);
    opts.headers.Authorization = `Digest username="admin", realm="${p.realm}", nonce="${p.nonce}", uri="${path}", ` +
        `algorithm=MD5, qop=auth, nc=${nc}, cnonce="${cnonce}", response="${response}"` + (p.opaque ? `, opaque="${p.opaque}"` : "");
    return fetch(url, opts);
}
const apiJson = async (path, o) => (await api(path, o)).json();

// ---- Chromium over the DevTools protocol --------------------------------------------------
const target = await (await fetch(`${DEVTOOLS}/json/new?about:blank`, { method: "PUT" })).json();
const ws = new WebSocket(target.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let nextId = 1;
const pending = new Map();
const dialogs = [];
const loadLog = [];   // what the page got while it loaded (open() prints it when the console doesn't load)
const noteLoad = s => { if (loadLog.length < 40) loadLog.push(s); };
ws.onmessage = ev => {
    const m = JSON.parse(ev.data);
    if (m.id && pending.has(m.id)) { pending.get(m.id)(m); pending.delete(m.id); return; }
    if (m.method === "Fetch.requestPaused") send("Fetch.continueRequest", { requestId: m.params.requestId });
    if (m.method === "Fetch.authRequired") {
        noteLoad("login asked");
        send("Fetch.continueWithAuth", { requestId: m.params.requestId,
            authChallengeResponse: { response: "ProvideCredentials", username: "admin", password } });
    }
    if (m.method === "Network.responseReceived" && !m.params.response.url.startsWith("data:"))   // not the inline images
        noteLoad(`${m.params.response.status} ${m.params.response.url.replace(BASE, "")}`);
    if (m.method === "Network.loadingFailed") noteLoad(`failed (${m.params.errorText})`);
    if (m.method === "Page.javascriptDialogOpening") {
        dialogs.push(m.params.message);
        send("Page.handleJavaScriptDialog", { accept: true });   // OK to alerts and confirms
    }
};
function send(method, params = {}) {
    const id = nextId++;
    return new Promise(res => { pending.set(id, res); ws.send(JSON.stringify({ id, method, params })); });
}
async function js(expression) {
    const r = await send("Runtime.evaluate", { expression, awaitPromise: true, returnByValue: true });
    if (r.result?.exceptionDetails) throw new Error(r.result.exceptionDetails.exception?.description || expression);
    return r.result?.result?.value;
}
async function dialog(match, timeout = 10000) {
    const start = Date.now();
    while (Date.now() - start < timeout) {
        const i = dialogs.findIndex(d => match.test(d));
        if (i >= 0) return dialogs.splice(i, 1)[0];
        await sleep(100);
    }
    return null;
}
async function open(again = true) {
    loadLog.length = 0;
    await send("Page.navigate", { url: BASE + "/" });
    await sleep(1500);
    // Until app.js has run and loaded the settings (five scripts over the CYD: a fixed 3.5 s was sometimes short).
    let ready = false;
    for (let i = 0; i < 27 && !ready; i++) {
        const r = await send("Runtime.evaluate", { expression: `typeof setElementValue === "function" && !!document.getElementById("cfg-callsign").value`, returnByValue: true });
        ready = r.result?.result?.value === true;
        if (!ready) await sleep(500);
    }
    if (!ready) {
        // A failure with what the page got and what the CYD was doing (once, 2026-12-10, right after a cycling run:
        // the cause wasn't recorded). Then one reload, as a person would, so the remaining checks still run.
        const page = await send("Runtime.evaluate", { expression: `JSON.stringify({ state: document.readyState, app: typeof setElementValue, callsign: document.getElementById("cfg-callsign")?.value ?? null })`, returnByValue: true });
        const st = await api("/api/status").then(r => r.json()).catch(() => ({}));
        console.log(`      page ${page.result?.result?.value}; got: ${loadLog.join(", ") || "nothing"}; ` +
            `CYD: up ${st.uptime} s, refused ${st.mem?.web_refused}, screen ${st.ui_page}, free ${st.mem?.heap_free}, ` +
            `last jobs ${(st.mem?.jobs || []).slice(-3).map(j => `${j[0]} ${j[1]} ms`).join(", ")}`);
        check(false, "the web console loads within 15 s");
        if (!again) throw new Error("the web console did not load on a second try either (login refused or the CYD busy)");
        return open(false);
    }
    await sleep(500);
}

await send("Page.enable");
await send("Network.enable");
await send("Runtime.enable");
await send("Fetch.enable", { handleAuthRequests: true, patterns: [{ urlPattern: "*" }] });

const original = await apiJson("/api/config");
const SECRET_KEYS = ["password", "apikey", "aprs_pass", "hamalert_pass"];
try {
    // ---- 1. Admin password ----------------------------------------------------------------
    await open();
    check(await js(`!!document.getElementById("cfg-admin-pw")`), "page loads after login; admin password fields present");

    await js(`setElementValue("cfg-admin-pw", "abc12345"); setElementValue("cfg-admin-pw2", "abc12346"); saveActiveConfig()`);
    check(!!await dialog(/do not match/), "mismatched passwords rejected in the browser");
    await js(`setElementValue("cfg-admin-pw", "short"); setElementValue("cfg-admin-pw2", "short"); saveActiveConfig()`);
    check(!!await dialog(/8-16 characters/), "short password rejected in the browser");
    check((await api("/api/status", { pw: ORIGINAL_PW })).status === 200, "admin password unchanged after rejected inputs");

    await js(`setElementValue("cfg-admin-pw", ${JSON.stringify(TEST_PW)}); setElementValue("cfg-admin-pw2", ${JSON.stringify(TEST_PW)}); saveActiveConfig()`);
    password = TEST_PW;   // the next prompt must be answered with the new password
    check(!!await dialog(/admin password has changed/), "valid password saved; page says to log in again");
    await sleep(2000);
    check((await api("/api/status", { pw: ORIGINAL_PW })).status === 401, "old password refused");
    check((await api("/api/status", { pw: TEST_PW })).status === 200, "new password accepted");
    await open();
    check(await js(`document.getElementById("cfg-callsign").value`) === original.callsign, "console works after re-login with the new password");

    await js(`setElementValue("cfg-admin-pw", ${JSON.stringify(ORIGINAL_PW)}); setElementValue("cfg-admin-pw2", ${JSON.stringify(ORIGINAL_PW)}); saveActiveConfig()`);
    password = ORIGINAL_PW;
    await dialog(/admin password has changed/);
    await sleep(2000);
    check((await api("/api/status", { pw: ORIGINAL_PW })).status === 200, "admin password changed back through the UI");

    // ---- 1b. Display units (#25) -----------------------------------------------------------
    await open();
    await js(`setElementValue("cfg-metric", false, true); onMetricToggle();
              setElementValue("cfg-unit-temp", "1"); setElementValue("cfg-unit-pres", "1");
              setElementValue("cfg-unit-wind", "2"); setElementValue("cfg-unit-dist", "1");
              setElementValue("cfg-clock", "1"); saveActiveConfig()`);
    check(!!await dialog(/saved successfully/), "units: US set saved");
    await sleep(1500);
    const us = await apiJson("/api/config");
    check(us.unit_temp === 1 && us.unit_pres === 1 && us.unit_wind === 2 && us.unit_dist === 1 && us.clock_12h === true,
          "units: device holds °F, inHg, mph, miles, 12-hour");
    await open();
    check(await js(`!getElementValue("cfg-metric", true) && !document.getElementById("units-custom").classList.contains("hidden")
                    && getElementValue("cfg-unit-wind") === "2" && getElementValue("cfg-clock") === "1"`),
          "units: after reload the Metric box is unticked and the choices are kept");
    check(/°F$/.test(await js(`tempText(20)`)) && /inHg$/.test(await js(`presText(1013)`)), "units: System tab converts sensor values");
    await js(`setElementValue("cfg-metric", true, true); onMetricToggle(); saveActiveConfig()`);
    check(!!await dialog(/saved successfully/), "units: metric saved");
    await sleep(1500);
    const metric = await apiJson("/api/config");
    check(!metric.unit_temp && !metric.unit_pres && !metric.unit_wind && !metric.unit_dist && metric.clock_12h === true,
          "units: Metric resets the four units and leaves the clock");
    await open();
    check(await js(`getElementValue("cfg-metric", true) && document.getElementById("units-custom").classList.contains("hidden")`),
          "units: after reload the Metric box is ticked");

    // ---- 1c. Station altitude (v0.3.5): empty = not entered; out of range keeps the last value ----------
    await js(`setElementValue("cfg-alt", "-430"); saveActiveConfig()`);
    check(!!await dialog(/saved successfully/), "altitude: -430 m saved");
    await sleep(1500);
    let alt = await apiJson("/api/config");
    check(alt.alt_set === true && alt.alt_m === -430, "altitude: device holds -430 m, entered");
    await open();
    check(await js(`getElementValue("cfg-alt")`) === "-430", "altitude: shown after reload");
    await js(`setElementValue("cfg-alt", "12000"); saveActiveConfig()`);
    check(!!await dialog(/saved successfully/), "altitude: 12000 m sent");
    await sleep(1500);
    alt = await apiJson("/api/config");
    check(alt.alt_m === -430, "altitude: out of range refused by the device (keeps -430)");
    await open();
    await js(`setElementValue("cfg-alt", ""); saveActiveConfig()`);
    check(!!await dialog(/saved successfully/), "altitude: cleared");
    await sleep(1500);
    alt = await apiJson("/api/config");
    check(alt.alt_set === false, "altitude: empty field = not entered");
    await open();
    check(await js(`getElementValue("cfg-alt")`) === "", "altitude: empty after reload");

    // ---- 1d. Weather source and automatic time zone (v0.3.5) --------------------------------------------
    const wxWas = (await apiJson("/api/config")).wx_src;
    await js(`setElementValue("cfg-wx-ow", true, true); setElementValue("cfg-tz-auto", false, true); onTzAutoToggle();
              saveActiveConfig()`);
    check(!!await dialog(/saved successfully/), "weather: OpenWeather and a manual offset saved");
    await sleep(1500);
    let wx = await apiJson("/api/config");
    check(wx.wx_src === 1 && wx.tz_auto === false, "weather: device holds OpenWeather, manual offset");
    await open();
    await js(`setElementValue("cfg-wx-om", true, true); setElementValue("cfg-tz-auto", true, true); onTzAutoToggle();
              saveActiveConfig()`);
    check(!!await dialog(/saved successfully/), "weather: Open-Meteo and the automatic time zone saved");
    await sleep(1500);
    wx = await apiJson("/api/config");
    check(wx.wx_src === 0 && wx.tz_auto === true, "weather: device holds Open-Meteo, automatic time zone");
    await open();
    check(await js(`getElementValue("cfg-wx-om", true) && document.getElementById("cfg-offset").disabled`),
          "weather: after reload Open-Meteo is chosen and the manual offset is greyed out");
    if (wxWas !== 0) {  // put the device's own choice back before the profile steps
        await js(`setElementValue("cfg-wx-ow", true, true); saveActiveConfig()`);
        await dialog(/saved successfully/);
        await sleep(1500);
        await open();
    }

    // ---- 1f. WiFi networks (v0.3.5): the list editor holds the device's networks, passwords never sent back --
    const wl = (await apiJson("/api/config")).wifi_list || [];
    check(JSON.stringify(await js(`wifiListValue().map(r => r.ssid)`)) === JSON.stringify(wl.map(n => n.ssid))
          && wl.every(n => n.password === "" && n.password_set === true),
          "wifi: the list editor shows the device's networks; passwords stay on the device");
    const upBefore = (await apiJson("/api/status")).uptime;
    await js(`saveActiveConfig()`);
    await dialog(/saved successfully/);
    await sleep(4000);
    check((await apiJson("/api/status")).uptime >= upBefore, "wifi: saving an unchanged list doesn't restart the CYD");

    // ---- 1e. Web console files against the firmware (v0.3.5) ------------------------------------------
    const st = await apiJson("/api/status");
    check(st.web_files === st.fw_version && await js(`document.getElementById("web-files-banner").classList.contains("hidden")`),
          "web files: stamped with the firmware version, no banner");
    check(/^Web console files are from v0\.3\.2, the firmware is v0\.3\.5\. Update littlefs\.bin/.test(await js(`webFilesText("v0.3.2", "v0.3.5")`))
          && /from before v0\.3\.5/.test(await js(`webFilesText("", "v0.3.5")`))
          && /Update the firmware/.test(await js(`webFilesText("v0.3.6", "v0.3.5")`)),
          "web files: banner texts for older, unstamped and newer files");

    // ---- 2. Profiles ----------------------------------------------------------------------
    await open();
    await js(`document.getElementById("new-profile-name").value = ${JSON.stringify(TEST_PROFILE)}; saveProfile()`);
    check(!!await dialog(/saved/), "Save New Profile");
    await sleep(1500);
    check((await apiJson("/api/profiles")).includes(TEST_PROFILE), "profile listed by the device");

    // v0.4: the CYD keeps at most CAP profiles (src/services/profile_cap.h). Fill it up with empty test profiles
    // (restore: no live secrets copied into them), then a new one is refused in the console, an existing one isn't.
    // Leftovers of an aborted run go first; the clean-up below (finally) removes the test profiles on every path.
    for (const name of (await apiJson("/api/profiles")).filter(n => /^E2E_Cap_/.test(n)))
        await api(`/api/profiles/delete?name=${name}`, { method: "POST" });
    for (let i = 1; (await apiJson("/api/profiles")).length < CAP && i <= CAP; i++) {
        const name = `E2E_Cap_${i}`;
        if ((await api("/api/profiles/save", { method: "POST", body: { name, config: {}, restore: true } })).status === 200) capProfiles.push(name);
    }
    check((await apiJson("/api/profiles")).length >= CAP, `profile cap: filled to ${CAP}`);
    const over = await api("/api/profiles/save", { method: "POST", body: { name: "E2E_Cap_over", config: {}, restore: true } });
    const overBody = await over.json().catch(() => ({}));
    check(over.status === 409 && overBody.status === "full" && overBody.max === CAP, "profile cap: a new profile past it is refused (409)");
    await js(`document.getElementById("new-profile-name").value = "E2E_Cap_over"; saveProfile()`);
    check(!!await dialog(new RegExp(`at most ${CAP} profiles: delete one first`)), "profile cap: the console says to delete one first");
    check((await api("/api/profiles/save", { method: "POST", body: { name: TEST_PROFILE, config: {} } })).status === 200,
          "profile cap: an existing profile can still be saved");
    await removeCapProfiles();
    check(!(await apiJson("/api/profiles")).some(n => /^E2E_Cap_/.test(n)), "profile cap: test profiles removed");

    const newTheme = (original.theme_id + 1) % 7, newMacro = "E2E macro " + Date.now() % 10000;
    await js(`document.getElementById("profile-select").value = ${JSON.stringify(TEST_PROFILE)}; handleProfileSelectionChange(); editSelectedProfile()`);
    await sleep(1500);
    check(await js(`!document.getElementById("profile-edit-banner").classList.contains("hidden")`), "edit mode: banner shown");
    check(await js(`document.getElementById("btn-save-config").innerText`) === "Save to Profile", "edit mode: button says Save to Profile");
    check(await js(`[...document.querySelectorAll(".admin-pw-group")].every(e => e.classList.contains("hidden"))`), "edit mode: admin password fields hidden");
    await js(`setElementValue("cfg-theme", ${newTheme}); setElementValue("cfg-mac0", ${JSON.stringify(newMacro)}); saveActiveConfig()`);
    check(!!await dialog(/device settings are unchanged/), "Save to Profile");
    await sleep(1500);
    const live1 = await apiJson("/api/config");
    const prof = await apiJson(`/api/profiles/get?name=${TEST_PROFILE}`);
    check(live1.theme_id === original.theme_id && live1.aprs_macros[0] === original.aprs_macros[0], "device settings unchanged by the profile edit");
    check(prof.theme_id === newTheme && prof.aprs_macros[0] === newMacro, "profile holds the edited theme and APRS macro");
    check(prof.password_set === original.password_set, "profile kept the WiFi password from the snapshot");
    check(await js(`document.getElementById("profile-edit-banner").classList.contains("hidden")`), "edit mode ends after saving");

    await js(`document.getElementById("profile-select").value = ${JSON.stringify(TEST_PROFILE)}; applySelectedProfile()`);
    check(!!await dialog(/Apply profile/), "Apply asks for confirmation");
    check(!!await dialog(/Profile applied/), "Apply to Device");
    await sleep(4000);
    const live2 = await apiJson("/api/config");
    check(live2.theme_id === newTheme && live2.aprs_macros[0] === newMacro, "applied profile is live (theme, APRS macro)");
    check((await api("/api/status")).status === 200, "device still reachable on WiFi after applying");

    // ---- 3. Backup and restore ------------------------------------------------------------
    await open();
    await js(`window.__blob = null; const o = URL.createObjectURL; URL.createObjectURL = b => { window.__blob = b; return o.call(URL, b); }; downloadBackup()`);
    await sleep(4000);
    const backupText = await js(`window.__blob ? window.__blob.text() : null`);
    const backup = backupText && JSON.parse(backupText);
    check(backup?.format === "qrpickle-backup" && backup.profiles?.[TEST_PROFILE], "Download Backup: settings and the test profile");
    const leaks = backup ? [backup.settings, ...Object.values(backup.profiles)].flatMap(c => SECRET_KEYS.filter(k => c[k])) : ["no backup"];
    check(leaks.length === 0, "backup contains no passwords or keys");
    check(backup && typeof backup.logos === "object", "backup has a logos section (splash logos)");
    check(backup && !JSON.stringify(backup).includes("_tail"), "backup has no secret endings (_tail)");

    await js(`document.getElementById("profile-select").value = ${JSON.stringify(TEST_PROFILE)}; deleteSelectedProfile()`);
    await dialog(/Delete profile/);
    // Until the delete has happened: while a download needs the memory the CYD answers 503 and the console asks
    // again for up to 10 s (busy_retry.js); restoring before that let the late delete remove the restored profile
    // (2026-12-10, a run 40 s after boot, during the Cloud OTA check).
    let deleted = false;
    for (let i = 0; i < 15 && !deleted; i++) {
        await sleep(1000);
        deleted = !(await apiJson("/api/profiles")).includes(TEST_PROFILE);
    }
    check(deleted, "Delete");

    await js(`restoreBackup({ files: [new File([${JSON.stringify(backupText)}], "backup.json")], value: "" })`);
    check(!!await dialog(/Restore the device settings/), "Restore asks for confirmation");
    check(!!await dialog(/Backup restored\./, 20000), "Restore from Backup");
    await sleep(4000);
    check((await apiJson("/api/profiles")).includes(TEST_PROFILE), "restored profile is back");
    check((await api("/api/status")).status === 200, "device still reachable on WiFi after restoring");

    // ---- 3b. Backups with secrets (v0.3.7): encrypted on the CYD -------------------------------------
    // Only the test profile's key is changed and restored; the device's own secrets get a same-value round trip.
    const PASS = "e2e backup " + randomBytes(3).toString("hex");
    const tailOf = async () => (await apiJson(`/api/profiles/get?name=${TEST_PROFILE}`)).apikey_tail || "";
    const liveTails = async () =>
        JSON.stringify(Object.entries(await apiJson("/api/config")).filter(([k]) => k.endsWith("_tail") || k.endsWith("_set")));
    check((await api("/api/backup/secrets", { method: "POST", body: { passphrase: "short" } })).status === 400,
          "secrets backup: a passphrase under 8 characters is refused");
    const sb = await api("/api/backup/secrets", { method: "POST", body: { passphrase: PASS } });
    const env = sb.status === 200 ? (await sb.json()).secrets : null;
    check(env?.v === 1 && env.kdf === "pbkdf2-sha256" && env.iter >= 10000 && env.ct?.length > 0, "secrets backup: envelope returned");
    const tailBefore = await tailOf(), liveBefore = await liveTails();
    await api("/api/profiles/save", { method: "POST", body: { name: TEST_PROFILE, config: { apikey: "e2e-key-123456" } } });
    check(await tailOf() === "56", "secrets restore: test profile's key changed to a test value");
    const wrong = await api("/api/backup/restore", { method: "POST", body: { passphrase: PASS + "x", secrets: env } });
    check(wrong.status === 400 && (await wrong.json()).status === "wrong passphrase", "secrets restore: wrong passphrase refused");
    check(await tailOf() === "56" && await liveTails() === liveBefore, "secrets restore: nothing changed after a wrong passphrase");
    const right = await api("/api/backup/restore", { method: "POST", body: { passphrase: PASS, secrets: env } });
    const rj = right.status === 200 ? await right.json() : {};
    check(rj.status === "success" && rj.admin_changed === false, "secrets restore: right passphrase accepted, admin password the same");
    await sleep(2000);
    check(await tailOf() === tailBefore, "secrets restore: the test profile's own key is back");
    check(await liveTails() === liveBefore, "secrets restore: the device's secrets unchanged (same values)");
    const dv = await api("/api/backup/secrets?device=1", { method: "POST", body: {} });
    const denv = dv.status === 200 ? (await dv.json()).secrets : null;
    await api("/api/profiles/save", { method: "POST", body: { name: TEST_PROFILE, config: { apikey: "e2e-key-654321" } } });
    const dr = await api("/api/backup/restore?device=1", { method: "POST", body: { secrets: denv } });
    await sleep(1000);
    check(dr.status === 200 && await tailOf() === tailBefore, "device-key round trip (filesystem upload): the profile's key is back");
    check((await api("/api/backup/restore", { method: "POST", body: { passphrase: PASS, secrets: { ...env, iter: 99999 } } })).status === 400,
          "secrets restore: an envelope asking for too many iterations is refused");

    // ---- 3c. The console's Backup and Restore box with passwords and keys -----------------------------
    await open();
    const grab = `window.__blob = null; if (!window.__oURL) window.__oURL = URL.createObjectURL;
        URL.createObjectURL = b => { window.__blob = b; return window.__oURL.call(URL, b); };`;
    const setPass = (a, b) => `document.getElementById("backup-secrets").checked = true;
        document.getElementById("backup-pass").value = ${JSON.stringify(a)}; document.getElementById("backup-pass2").value = ${JSON.stringify(b)};`;
    await js(`${grab} ${setPass(PASS, PASS + "x")} downloadBackup()`);
    check(!!await dialog(/passphrases do not match/), "UI backup: passphrases that differ are refused");
    await sleep(1500);
    check(await js(`window.__blob === null`), "UI backup: nothing downloaded when they differ");
    await js(`${grab} ${setPass("é".repeat(40), "é".repeat(40))} downloadBackup()`);  // 40 letters, 80 bytes
    check(!!await dialog(/8-64 characters/), "UI backup: a passphrase over 64 bytes is refused in the browser");
    // the CYD refuses more than 4 KB of passwords and keys (413): a clear message, no file
    await js(`${grab} window.__f = window.fetch; window.fetch = (u, o) => String(u).includes("backup/secrets")
        ? Promise.resolve(new Response('{"status":"too_big"}', { status: 413 })) : window.__f(u, o);
        ${setPass(PASS, PASS)} downloadBackup().finally(() => { window.fetch = window.__f; })`);
    check(!!await dialog(/too many passwords and keys/, 15000), "UI backup: too many secrets for a backup gives a clear message");
    await sleep(1000);
    check(await js(`window.__blob === null`), "UI backup: no file when the secrets don't fit");
    await js(`${grab} ${setPass(PASS, PASS)} downloadBackup()`);
    await sleep(8000);
    const uiText = await js(`window.__blob ? window.__blob.text() : null`);
    const uiBackup = uiText && JSON.parse(uiText);
    check(uiBackup?.version === 2 && uiBackup.secrets?.v === 1 && uiBackup.profiles?.[TEST_PROFILE], "UI backup: version 2 file with encrypted secrets");
    check(uiText && !uiText.includes("_tail") && !uiText.includes(PASS), "UI backup: no secret endings, no passphrase in the file");

    // the profile in the device differs from the file's: a wrong passphrase must not overwrite it
    const fileTheme = uiBackup.profiles[TEST_PROFILE].theme_id, otherTheme = (fileTheme + 3) % 7;
    await api("/api/profiles/save", { method: "POST", body: { name: TEST_PROFILE, config: { apikey: "e2e-key-123456", theme_id: otherTheme } } });
    const cfgBefore = JSON.stringify(await apiJson("/api/config"));
    await js(`${setPass(PASS + "x", "")} restoreBackup({ files: [new File([${JSON.stringify(uiText)}], "backup.json")], value: "" })`);
    await dialog(/Restore the device settings/);
    check(!!await dialog(/[Ww]rong passphrase/, 20000), "UI restore: wrong passphrase gives a message");
    await sleep(2000);
    check(await tailOf() === "56" && JSON.stringify(await apiJson("/api/config")) === cfgBefore,
          "UI restore: settings and secrets unchanged after a wrong passphrase");
    check((await apiJson(`/api/profiles/get?name=${TEST_PROFILE}`)).theme_id === otherTheme,
          "UI restore: profiles unchanged after a wrong passphrase (checked before writing anything)");

    // The file holds the original admin password: change it first, so the restore brings it back.
    // Checked: unchecked, a refused save (2026-12-10) left the old password, the browser then logged in with the new
    // one, the console never loaded and the next step failed on a missing element.
    const saved = await api("/api/config/save", { method: "POST", body: { admin_pw: TEST_PW, theme_id: (uiBackup.settings.theme_id + 1) % 7 } });
    if (saved.status !== 200) throw new Error(`changing the admin password for the restore test: HTTP ${saved.status}`);
    password = TEST_PW;
    // Applied on the CYD's main loop: wait until the new password is accepted before the browser logs in with it.
    let accepted = false;
    for (let i = 0; i < 20 && !accepted; i++) {
        accepted = (await api("/api/status", { pw: TEST_PW })).status === 200;
        if (!accepted) await sleep(1000);
    }
    if (!accepted) throw new Error("the new admin password was not accepted within 20 s");
    await open();
    await js(`${setPass(PASS, "")} restoreBackup({ files: [new File([${JSON.stringify(uiText)}], "backup.json")], value: "" })`);
    await dialog(/Restore the device settings/);
    // The page reloads 2 s after the message: from then on the browser logs in with the restored password.
    check(!!await dialog(/admin password was restored: log in again with it/, 30000), "UI restore: says the admin password was restored");
    password = ORIGINAL_PW;
    await sleep(3000);
    check((await api("/api/status", { pw: ORIGINAL_PW })).status === 200, "UI restore: the admin password from the file works");
    check(await tailOf() === tailBefore, "UI restore: the test profile's own key is back");
    check((await apiJson("/api/config")).theme_id === uiBackup.settings.theme_id, "UI restore: the file's settings applied with the secrets (theme)");

    // The filesystem upload's keep: a failed device-key backup asks before going on; missing profiles are reported.
    await open();
    await js(`window.__f = window.fetch; window.fetch = (u, o) => String(u).includes("backup/secrets?device=1")
        ? Promise.resolve(new Response('{"status":"failed"}', { status: 500 })) : window.__f(u, o);
        window.__keep = collectKeep().finally(() => { window.fetch = window.__f; }); true`);
    check(!!await dialog(/can't be kept/, 15000), "filesystem upload: asks when the passwords and keys can't be kept");
    const missing = await js(`(async () => { window.__f = window.fetch; window.fetch = (u, o) => String(u).includes("backup/restore?device=1")
        ? Promise.resolve(new Response('{"status":"success","missing":["Gone"]}', { status: 200 })) : window.__f(u, o);
        try { return await restoreKeep({ profiles: {}, logos: {}, secrets: { v: 1 } }); } finally { window.fetch = window.__f; } })()`);
    check(JSON.stringify(missing).includes("Gone"), "filesystem upload: a profile whose passwords weren't restored is reported");

    // Filesystem upload in the console keeps a profile's own key (the device-key envelope).
    const fsPath = process.env.QRP_LITTLEFS;
    if (fsPath) {
        await api("/api/profiles/save", { method: "POST", body: { name: TEST_PROFILE, config: { apikey: "e2e-key-777777" } } });
        await open();
        const fsB64 = readFileSync(fsPath).toString("base64");
        await js(`{ const dt = new DataTransfer(); dt.items.add(new File([Uint8Array.from(atob("${fsB64}"), c => c.charCodeAt(0))], "littlefs.bin"));
                  document.getElementById("ota-file-input").files = dt.files; document.getElementById("ota-target").value = "filesystem"; executeWirelessOTA(); } true`);
        check(!!await dialog(/Filesystem updated; 1 profile/, 240000), "filesystem upload: profiles restored after the restart");
        await sleep(2000);
        check(await tailOf() === "77", "filesystem upload: the profile's own key is kept");
    } else {
        console.log("SKIP  filesystem upload (set QRP_LITTLEFS=<littlefs.bin> to run it)");
    }
} finally {
    // ---- Clean up: original settings, admin password, no test profile ----------------------
    password = ORIGINAL_PW;
    for (const pw of [ORIGINAL_PW, TEST_PW]) {
        if ((await api("/api/status", { pw })).status === 200) {
            await api("/api/config/save", { method: "POST", body: { ...original, admin_pw: ORIGINAL_PW }, pw });
            break;
        }
    }
    await sleep(2000);
    await api(`/api/profiles/delete?name=${TEST_PROFILE}`, { method: "POST" });
    await removeCapProfiles().catch(() => {});
    const after = await apiJson("/api/config");
    const same = JSON.stringify(after) === JSON.stringify(original);
    check(same, "device settings restored exactly");
    ws.close();
    await fetch(`${DEVTOOLS}/json/close/${target.id}`);
}
console.log(`RESULT pass=${passed} fail=${failed}`);
process.exit(failed ? 1 : 0);
