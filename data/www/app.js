// QRPickle web console v0.4 (console phase 1, spec docs/private/specs/2026-12-10-v0.4-web-console-design.md).
// One page with hash routes (core.js route()). The settings' labels, groups, help and controls come from
// docs/settings.toml and the menu from docs/features.toml: scripts/gen_console.py
// builds QRP_CONSOLE and scripts/gzip_data.py bundles it with busy_retry.js, logo.js,
// board_report.js, core.js and this file into the staged app.js. Nothing of v0.3.9's console is lost:
// test/js/parity_test.mjs. Every request goes through busy_retry.js (the CYD answers 503 while it downloads).
"use strict";

const $ = (sel, el = document) => el.querySelector(sel);
const $$ = (sel, el = document) => [...el.querySelectorAll(sel)];
const C = (typeof QRP_CONSOLE !== 'undefined' && QRP_CONSOLE) || {groups: [], settings: [], panels: [], menu: [], editions: [], option_names: {}, profiles_max: 6};
let lsBackend;
try { lsBackend = window.localStorage; } catch (e) { lsBackend = undefined; }
const store = makeStorage(lsBackend);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const SET = Object.fromEntries(C.settings.map((s) => [s.key, s]));
const GROUP = Object.fromEntries(C.groups.map((g) => [g.id, g.label]));
const PROFILE_NAME_RE = /^[A-Za-z0-9_-]{1,24}$/;
const TITLES = { dashboard: "Dashboard", accounts: "Accounts and keys", settings: "Settings", profiles: "Profiles",
    updates: "Updates", system: "System", battery: "Battery", credits: "Credits", aprs: "APRS", spots: "Spots", weather: "Weather", gps: "GPS",
    bands: "Band conditions", psk: "PSK", sats: "Satellites", absent: "Not in this edition" };
// The CYD's screens with a console page and the editions that show them: CYD_PAGES in core.js.
// /api/status "attention" (the CYD's Status panel, ui/status_summary.h): words and where a tap goes.
const NEEDS = {
    layout: ['Old flash layout: install v0.4 over USB once', '#/updates'],
    wifi: ['WiFi isn\'t connected', '#/settings/wifi_list'],
    storm: ['Thunderstorm nearby', '#/weather'],
    update: ['Update available', '#/updates'],
    web_files: ['Web files don\'t match the firmware', '#/updates'],
    power: ['Battery low: power save stepped up', '#/system']
};

// Page state: the device's status and settings, the form being edited (device or a profile).
const S = { status: null, cfg: null, base: null, form: null, secrets: {}, clears: {}, admin: ["", ""], editing: null,
    cycle: null, board: null, boards: null, logos: { left: null, right: null }, timers: [], page: "", nav: 0 };

function esc(v) {
    return String(v ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
}
async function getJSON(url) {
    const r = await fetch(url, { cache: "no-store" });
    if (!r.ok) throw new Error("HTTP " + r.status);
    return r.json();
}
const tryJSON = (url, none = null) => getJSON(url).catch(() => none);
function postJSON(url, body) {
    return fetch(url, { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body ?? {}) });
}
// A feature of this edition (/api/status options, lower case; features.toml ids are upper case).
function has(opt) {
    const o = S.status && S.status.options;
    return !opt || !Array.isArray(o) || o.includes(String(opt).toLowerCase());
}
// A page's poll; skipped while the tab is hidden or the last one hasn't answered (busy_retry waits on a busy CYD).
function every(ms, fn) {
    let busy = false;
    S.timers.push(setInterval(async () => {
        if (document.hidden || busy) return;
        busy = true;
        try { await fn(); } finally { busy = false; }
    }, ms));
}
function say(el, text) { if (el) el.textContent = text; }
const postOnly = (url) => fetch(url, { method: "POST" });
const NO_REQUEST = "The CYD didn't take the request.";
const NO_ANSWER = "The CYD didn't answer.";
const COME_BACK = "The CYD hasn't come back yet: reload this page in a minute.";
const CARD_BUSY = "The card is busy or memory is short: try again in a minute.";
const NO_MONITOR = "No battery monitor (INA219) found.";
const KEEP_NOTE = "Your profiles and logos are downloaded as a file; restore it under Profiles.";
const refusedText = (res) => `The CYD refused (HTTP ${res.status}).`;
const runsText = (n) => `The CYD runs ${n.fw_version} ${editionName(n.edition)} now.`;
// A link click that saves href as name.
function saveAs(href, name) {
    const a = document.createElement("a");
    a.href = href;
    a.download = name;
    document.body.appendChild(a);
    a.click();
    a.remove();
}
// POST url and say how it went (409: conflict text); a failed request says the CYD didn't answer.
async function postSay(el, url, okText, conflictText) {
    try {
        const res = await postOnly(url);
        say(el, res.ok ? okText : res.status === 409 ? conflictText : refusedText(res));
    } catch (e) { say(el, NO_ANSWER); }
}

// ---- Header: theme, menu, status strip, search ----

function theme() {
    return document.documentElement.dataset.theme || (matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light");
}
function drawTheme() { $("#theme").textContent = theme() === "dark" ? "☀" : "☾"; }

function accountsMissing() {
    return S.cfg ? accounts().filter((a) => !a.set).length : 0;
}
function drawMenu() {
    const opts = S.status && Array.isArray(S.status.options) ? S.status.options : null;  // null: all (menuFor)
    const dot = (p) => (p === "settings" && accountsMissing()) ||
        (p === "updates" && ((S.status && S.status.attention) || []).some((a) => a === "update" || a === "web_files"))
        ? ' <span class="dot" title="needs you">●</span>' : "";
    $("#menu").innerHTML = menuFor(C.menu, opts, CYD_PAGES).map((g) => (g.title ? `<h4>${esc(g.title)}</h4>` : "") +
        g.items.map((i) => `<a href="#/${i.page}"${i.page === S.page ? ' class="here"' : ""}>${esc(i.label)}${dot(i.page)}</a>`)
            .join("")).join("");
}
function toggleMenu(open) {
    const m = $("#menu");
    open = open === undefined ? m.hidden : open;
    m.hidden = !open;
    $("#ham").textContent = open ? "✕" : "☰";
    $("#ham").setAttribute("aria-expanded", String(open));
    if (open) {
        m.style.top = $("header").getBoundingClientRect().bottom + "px";  // under the header, also when it wraps
        drawMenu();
    }
}
function drawStrip() {
    $('#shot-open').hidden = !has('web_shot');  // an edition without the screenshot (features.toml WEB_SHOT)
    // Always shown (owner 2026-12-11): what needs the owner, or that all is well; empty until the CYD answers.
    const att = S.status ? S.status.attention || [] : null;
    $("#strip").innerHTML = !att ? "" : !att.length ? '<span class="chip"><span class="led ok"></span>All well</span>' : att.map((id) => {
        const [text, href] = NEEDS[id] || [id, "#/"];
        if (href === '#/' + S.page) return `<span class="chip"><span class="led warn"></span>${esc(text)}</span>`;  // already here
        return `<a class="chip" href="${href}"><span class="led warn"></span>${esc(text)} ›</a>`;
    }).join("");
}
function drawCrumb() {
    $("#crumb").innerHTML = S.page === "dashboard" ? "Dashboard" : `<a href="#/">Dashboard</a> › ${esc(TITLES[S.page])}`;
    document.title = "QRPickle · " + TITLES[S.page];
}
function drawFoot() {
    const s = S.status || {};
    const a = (href, text) => `<a href="${href}" target="_blank" rel="noopener">${esc(text)}</a>`;
    $("#foot").innerHTML = [a("https://github.com/bmp/QRPickle", "QRPickle"),
        s.fw_version ? a(`https://github.com/bmp/QRPickle/releases/tag/${encodeURIComponent(s.fw_version)}`, s.fw_version) : "",
        a("https://ham.bharathpalavalli.com/", s.author_call || "VU3GLJ")].filter(Boolean).join(" | ");
}

function searchIndex() {
    const idx = [];
    const opts = S.status && S.status.options;
    for (const [id, label] of Object.entries(TITLES)) if (id !== "absent" && id !== "accounts" && pageShown(id, opts)) idx.push({ kind: "page", id, label, where: "Page" });
    if (has('web_shot')) idx.push({kind: 'page', id: 'system', label: 'Screenshot of the CYD', words: ['screenshot', 'picture', 'capture'], where: 'System (also 📷 at the top)'});
    for (const s of C.settings) {
        if (s.part_of || !has(s.option)) continue;
        idx.push({ kind: "setting", id: s.key, label: s.label, words: (s.words || []).concat(s.section), where: `${GROUP[s.group]} › ${s.section}` });
    }
    for (const p of C.panels) {
        if (has(p.option)) idx.push({ kind: "setting", id: "panel-" + p.id, label: p.label, words: (p.words || []).concat(p.section), where: `${GROUP[p.group]} › ${p.section}` });
    }
    return idx;
}
function hitHref(h) {
    return h.kind === "page" ? `#/${h.id}` : `#/settings/${h.id}`;
}
function drawHits(q) {
    const idx = searchIndex();
    const found = search(idx, q).slice(0, 12);
    const box = $("#hits");
    box.hidden = !q.trim();
    box.innerHTML = found.length ? found.map((h, i) => {
        const e = idx.find((x) => x.kind === h.kind && x.id === h.id);
        return `<a href="${hitHref(h)}"${i ? "" : ' class="on"'}>${esc(h.label)} <small>${esc(e.where)}</small></a>`;
    }).join("") : '<p class="hint" style="padding:4px 10px">Nothing found</p>';
}
function closeSearch() {
    $("#q").value = "";
    $("#hits").hidden = true;
    $("#find").classList.remove("open");
}

// ---- Router ----

const PAGE = {};
// Edits not saved yet: leaving the page (or re-reading it from the CYD) asks first.
function unsaved() {
    return !!S.form && S.page === "settings" && (changedKeys().length > 0 || !!(S.admin[0] || S.admin[1]));
}
const LEAVE = "Your changes aren't saved yet. Leave them?";
async function show(ev) {
    let { page, arg } = route(location.hash);
    if (!pageShown(page, S.status && S.status.options)) page = "absent";
    const nav = ev instanceof Event;  // a link or the address bar; other callers re-draw the page on purpose
    // Another place on the Settings page already shown: go there, keep the form.
    if (nav && page === "settings" && S.page === "settings" && S.shownHash !== undefined && $("#sf")) {
        S.shownHash = location.hash;
        closeSearch();
        toggleMenu(false);
        return focusSetting(arg);
    }
    if (nav && location.hash !== S.shownHash && S.shownHash !== undefined && unsaved() && !confirm(LEAVE)) {
        history.replaceState(null, "", S.shownHash || "#/");  // stay; no hashchange from this
        return;
    }
    S.shownHash = location.hash;
    if (S.editing && page !== "settings") stopEditing();
    S.timers.forEach(clearInterval);
    S.timers = [];
    S.page = page;
    const tok = ++S.nav;
    toggleMenu(false);
    closeSearch();
    drawCrumb();
    const main = $("#page");
    const box = document.createElement("div");
    // A busy CYD can take seconds (busy_retry): the old page must not stay on screen under the new page's name.
    const slow = setTimeout(() => { if (tok === S.nav) main.innerHTML = '<p class="m">Loading…</p>'; }, 300);
    try {
        await PAGE[page](box, arg);
    } catch (e) {
        box.innerHTML = `<p class="warn">The CYD didn't answer (${esc(e.message)}).</p><p><button data-act="reload">Try again</button></p>`;
    }
    clearTimeout(slow);
    if (tok !== S.nav) return;
    main.replaceChildren(box);
    if (box.ready) box.ready();
}
async function refreshStatus() {
    try {
        S.status = await getJSON("/api/status");
        drawStrip();
        drawFoot();
    } catch (e) { /* the next tick asks again */ }
}

// ---- Settings: one form for the device or a profile ----

function startForm(cfg) {
    S.base = cfg;
    S.form = JSON.parse(JSON.stringify(cfg));
    S.form.wifi_list = (cfg.wifi_list || []).map((n) => ({ ssid: n.ssid || "", password: "", set: !!n.password_set }));
    if (!S.form.wifi_list.length) S.form.wifi_list.push({ ssid: "", password: "", set: false });
    S.form.aprs_macros = [0, 1, 2, 3, 4].map((i) => (cfg.aprs_macros || [])[i] || "");
    S.secrets = {};
    S.unitsOwn = false;  // Metric unticked: the four choices show even while they are still all metric
    S.clears = {};
    S.admin = ["", ""];
}
async function loadCfg() {
    S.cfg = await getJSON("/api/config");
    drawFoot();
    return S.cfg;
}
const kindOf = (s) => s.json || (s.type === "bool" ? "bool" : s.type === "number" ? "num" : "str");
function typed(s, v) {
    const k = kindOf(s);
    return k === "bool" ? v === true || Number(v) === 1 : k === "num" ? Number(v) : k === "int" ? Math.round(Number(v)) : String(v);
}
function secretHint(key) {
    if (S.clears[key]) return "will be cleared when you save";
    const set = S.form[key + "_set"], tail = S.form[key + "_tail"];
    return !set ? "" : tail ? `saved, ends in ••${tail} (leave blank to keep)` : "saved (leave blank to keep)";
}
function choiceOpts(s, v) {
    const cur = String(v === true ? 1 : v === false ? 0 : v);
    let found = false;
    const opts = s.choices.map((c, i) => {
        const sel = String(c.value) === cur;
        found = found || sel;
        return has(c.option) || sel ? `<option value="${i}"${sel ? " selected" : ""}>${esc(c.label)}</option>` : "";
    }).join("");
    return found ? opts : `<option value="-1" selected>(saved: ${esc(v)})</option>` + opts;
}
function ctl(s, twin) {
    const id = "f-" + s.key + (twin ? "-" + twin : "");
    const v = S.form[s.key];
    const help = s.help ? `<div class="hint">${esc(s.help)}</div>` : "";
    const attr = `id="${id}" data-key="${s.key}"`;
    let inner = "";
    if (!inFirmware(s, S.base)) {  // web files newer than the firmware: nothing to show or save
        return `<div class="set" data-set="${s.key}"><div class="lbl">${esc(s.label)}</div><div class="hint">not in this firmware</div></div>`;
    }
    if (s.type === "bool") {
        return `<div class="set" data-set="${s.key}"><label><input type="checkbox" ${attr}${v ? " checked" : ""}> ${esc(s.label)}</label>${help}</div>`;
    }
    if (s.type === "widget" && twin) {
        return `<div class="set"><a href="#/settings/${s.key}">${esc(s.label)} ›</a> <span class="hint">${esc(GROUP[s.group])} › ${esc(s.section)}</span></div>`;
    }
    if (s.type === "text") inner = `<input type="text" ${attr} value="${esc(v ?? "")}">`;
    else if (s.type === "number") {
        inner = `<input type="number" ${attr} step="${s.json === "int" ? 1 : "any"}" value="${esc(v ?? "")}"${s.min != null ? ` min="${s.min}"` : ""}${s.max != null ? ` max="${s.max}"` : ""}>`;
    } else if (s.type === "secret") {
        inner = `<span class="row"><input type="password" ${attr} autocomplete="new-password" placeholder="${esc(secretHint(s.key))}">` +
            `<button type="button" data-act="peek" aria-label="Show">👁</button><button type="button" data-act="clear" data-k="${s.key}">Clear</button></span>`;
    } else if (s.type === "choice") {
        inner = `<select ${attr}>${choiceOpts(s, v)}</select>`;
        if (s.key === "position_source") inner += '<p><button type="button" data-act="gps-copy">Use the GPS position now</button> ' +
            '<span class="hint" role="status"></span></p>';
    }
    else if (s.type === "bits") {
        inner = `<div class="bits" ${attr}>` + s.choices.filter((c) => has(c.option)).map((c) =>
            `<label><input type="checkbox" data-bit="${c.value}"${(Number(v) >> c.value) & 1 ? " checked" : ""}> ${esc(c.label)}</label>`).join("") + "</div>";
    } else if (s.type === "widget") inner = `<div ${attr}>${WIDGET[s.widget](s)}</div>`;
    return `<div class="set" data-set="${s.key}"><label class="lbl" for="${id}">${esc(s.label)}</label>${inner}${help}</div>`;
}

// The controls the console draws itself (settings.toml widget = ...); each keeps its values in S.form.
const WIDGET = {
    wifi_list() {
        const rows = S.form.wifi_list;
        return rows.map((r, i) => `<div class="row"><input type="text" data-f="ssid" data-i="${i}" maxlength="32" ` +
            `placeholder="Network ${i + 1} name (SSID)" value="${esc(r.ssid)}" aria-label="Network ${i + 1} name">` +
            `<input type="password" data-f="pw" data-i="${i}" maxlength="63" autocomplete="new-password" ` +
            `placeholder="${r.set ? "saved (leave blank to keep)" : "password"}" aria-label="Network ${i + 1} password" value="${esc(r.password)}">` +
            `<button type="button" data-act="wifi-move" data-i="${i}" data-d="-1"${i ? "" : " disabled"} title="Try earlier">↑</button>` +
            `<button type="button" data-act="wifi-move" data-i="${i}" data-d="1"${i < rows.length - 1 ? "" : " disabled"} title="Try later">↓</button>` +
            `<button type="button" data-act="wifi-del" data-i="${i}"${rows.length > 1 ? "" : " disabled"}>Remove</button></div>`).join("") +
            `<button type="button" data-act="wifi-add"${rows.length >= 5 ? " disabled" : ""}>Add a network</button>`;
    },
    altitude() {
        const el = S.status && S.status.wx && S.status.wx.elevation_m != null ? ` (${S.status.wx.elevation_m} m here)` : "";
        return `<input type="number" data-f="alt" step="1" min="-500" max="9000" value="${S.form.alt_set ? esc(S.form.alt_m) : ""}">` +
            `<div class="hint">Empty: the CYD estimates it${esc(el)}.</div>`;
    },
    units() {
        const keys = ["unit_temp", "unit_pres", "unit_wind", "unit_dist"];
        const metric = !S.unitsOwn && keys.every((k) => !Number(S.form[k]));
        return `<label><input type="checkbox" data-f="metric"${metric ? " checked" : ""}> Metric (°C, hPa, m/s, km)</label>` +
            `<div class="row" data-units${metric ? " hidden" : ""}>` + keys.map((k) => `<select data-f="unit" data-u="${k}" aria-label="${esc(k)}">` +
            SET[k].choices.map((c) => `<option value="${c.value}"${Number(S.form[k]) === c.value ? " selected" : ""}>${esc(c.label)}</option>`).join("") +
            "</select>").join("") + "</div>";
    },
    cycle() {
        const list = S.cycle || [];
        const known = new Set(list.map((e) => e.id));
        const listed = String(S.form.cycle_order || "").split(",").filter((x) => x !== "").map(Number).filter((id) => known.has(id));
        const ids = [...new Set(listed), ...list.map((e) => e.id).filter((id) => !listed.includes(id))];
        const mask = Number(S.form.cycle_screens ?? 127);
        // Not in this edition (/api/cycle_list "built": false): kept hidden, so its tick and place are saved as they are.
        let n = 0;
        return '<ol class="cyc">' + ids.map((id) => {
            const e = list.find((x) => x.id === id), on = !!(mask & (1 << id)) && e.built !== false;
            return `<li data-id="${id}"${e.built === false ? " hidden" : ""}><span class="no">${on ? ++n : ""}</span>` +
                `<label><input type="checkbox" data-f="cyc"${mask & (1 << id) ? " checked" : ""}> ${esc(e.name)}</label>` +
                '<button type="button" data-act="cyc-move" data-d="-1" aria-label="Move up">↑</button>' +
                '<button type="button" data-act="cyc-move" data-d="1" aria-label="Move down">↓</button></li>';
        }).join("") + "</ol>";
    },
    macros() {
        return S.form.aprs_macros.map((m, i) => `<input type="text" data-f="mac" data-i="${i}" maxlength="67" value="${esc(m)}" aria-label="Macro ${i + 1}" placeholder="Macro ${i + 1}">`).join("");
    },
    admin_pw() {
        return '<input type="password" data-f="adm" data-i="0" maxlength="16" autocomplete="new-password" placeholder="New password (leave blank to keep)" aria-label="New admin password">' +
            '<input type="password" data-f="adm" data-i="1" maxlength="16" autocomplete="new-password" placeholder="Repeat it" aria-label="Repeat the admin password">';
    },
};
function redrawWidget(key) {
    for (const host of $$(`div[data-key="${key}"]`)) host.innerHTML = WIDGET[SET[key].widget](SET[key]);
}
function readCycle(host) {
    const lis = $$("li", host);
    S.form.cycle_order = lis.map((li) => li.dataset.id).join(",");
    S.form.cycle_screens = lis.reduce((m, li) => m | ($("input", li).checked ? 1 << Number(li.dataset.id) : 0), 0);
    let n = 0;  // the ticked screens' places in the cycle
    for (const li of lis) $(".no", li).textContent = !li.hidden && $("input", li).checked ? ++n : "";
}

// An edit in any control: into S.form, then any other control showing the same setting follows.
function onEdit(e) {
    const el = e.target;
    if (el.dataset.logo) return e.type === "change" && pickLogo(el.dataset.logo, el);
    if (el.id === "restore-file") return e.type === "change" && restoreBackup(el);
    if (el.id === "up-file") return e.type === "change" && pickUpload(el);
    if (el.id === "sf") return filterSettings(el.value);
    const host = el.closest("[data-key]");
    if (!host || !S.form || !SET[host.dataset.key]) return;
    const s = SET[host.dataset.key], key = s.key, f = el.dataset.f;
    if (s.type === "widget") {
        if (f === "ssid" || f === "pw") S.form.wifi_list[el.dataset.i][f === "ssid" ? "ssid" : "password"] = el.value;
        else if (f === "alt") {
            const t = el.value.trim();
            S.form.alt_set = t !== "";
            if (t !== "") S.form.alt_m = Math.round(Number(t));
        } else if (f === "metric") {
            S.unitsOwn = !el.checked;
            if (el.checked) for (const k of ["unit_temp", "unit_pres", "unit_wind", "unit_dist"]) S.form[k] = 0;
            redrawWidget("unit_temp");
        } else if (f === "unit") S.form[el.dataset.u] = Number(el.value);
        else if (f === "cyc") readCycle(host);
        else if (f === "mac") S.form.aprs_macros[el.dataset.i] = el.value;
        else if (f === "adm") S.admin[el.dataset.i] = el.value;
        return;
    }
    if (s.type === "secret") {
        S.secrets[key] = el.value;
        delete S.clears[key];
    } else if (s.type === "bool") S.form[key] = el.checked;
    else if (s.type === "number") {
        if (el.value.trim() === "") return;
        S.form[key] = Number(el.value);
    } else if (s.type === "choice") {
        if (el.value !== "-1") S.form[key] = typed(s, s.choices[Number(el.value)].value);
    } else if (s.type === "bits") {
        const shown = $$("input[data-bit]", host).map((b) => Number(b.dataset.bit));
        let v = Number(S.form[key]) & ~shown.reduce((m, b) => m | (1 << b), 0);
        for (const b of $$("input[data-bit]", host)) if (b.checked) v |= 1 << Number(b.dataset.bit);
        const none = (v === 0 && s.need_one);
        say($(".hint.need", host.parentElement) || host.insertAdjacentElement("afterend", Object.assign(document.createElement("div"), { className: "hint need warn" })),
            none ? "Tick at least one: with none the CYD keeps what it has." : "");
        if (!none) S.form[key] = v;
    } else S.form[key] = el.value;
    if (HOOK[key]) HOOK[key]();
    syncTwins(key, el);
}
function syncTwins(key, from) {
    for (const el of $$(`[data-key="${key}"]`)) {
        if (el === from) continue;
        const s = SET[key];
        if (s.type === "bool") el.checked = !!S.form[key];
        else if (s.type === "text" || s.type === "number") el.value = S.form[key] ?? "";
        else if (s.type === "choice") el.innerHTML = choiceOpts(s, S.form[key]);
        else if (s.type === "bits") for (const b of $$("input[data-bit]", el)) b.checked = !!((Number(S.form[key]) >> Number(b.dataset.bit)) & 1);
        else if (s.type === "secret") el.value = S.secrets[key] || "";
    }
}

// Settings that change others (as v0.3.9's form did).
function calcGridSquare(lat, lon) {
    if (isNaN(lat) || isNaN(lon)) return "";
    lon += 180;
    lat += 90;
    const a = String.fromCharCode(65 + Math.floor(lon / 20)), b = String.fromCharCode(65 + Math.floor(lat / 10));
    lon %= 20;
    lat %= 10;
    const c = Math.floor(lon / 2), d = Math.floor(lat);
    return `${a}${b}${c}${d}${String.fromCharCode(97 + Math.floor((lon % 2) * 60 / 5))}${String.fromCharCode(97 + Math.floor((lat % 1) * 60 / 2.5))}`;
}
function gridWarn() {
    const grid = String(S.form.grid || "").trim();
    const calc = calcGridSquare(parseFloat(S.form.lat), parseFloat(S.form.lon));
    const n = grid.length >= 6 ? 6 : 4;
    const inside = !calc || grid.length < 4 || calc.slice(0, n).toUpperCase() === grid.slice(0, n).toUpperCase();
    for (const el of $$('[data-set="grid"] .hint.ll, [data-set="lat"] .hint.ll')) el.remove();
    if (!inside) for (const host of $$('[data-set="lat"]')) host.insertAdjacentHTML("beforeend", `<div class="hint ll warn">Latitude/longitude lie outside grid square ${esc(grid)}.</div>`);
}
function latLonTyped() {
    S.form.latlon_set = true;
    S.form.position_source = 1;
    syncTwins("position_source");
    const g = calcGridSquare(parseFloat(S.form.lat), parseFloat(S.form.lon));
    if (g) {
        S.form.grid = g;
        syncTwins("grid");
    }
    gridWarn();
}
const HOOK = {
    lat: latLonTyped,
    lon: latLonTyped,
    grid: gridWarn,
    tz_auto() { for (const el of $$('[data-key="offset"]')) el.disabled = !!S.form.tz_auto; },
    wx_src() { for (const el of $$('[data-set="apikey"]')) el.style.opacity = Number(S.form.wx_src) === 1 ? "" : "0.5"; },
};

function payload(forProfile) {
    const out = {};
    for (const s of C.settings) {
        if (s.api_only || s.type === "secret" || s.key === "ssid" || (forProfile && s.device_only)) continue;
        if (S.form[s.key] !== undefined) out[s.key] = S.form[s.key];
    }
    out.wifi_list = S.form.wifi_list.filter((r) => r.ssid.trim()).map((r) => ({ ssid: r.ssid, password: r.password }));
    if (out.host_name !== undefined) out.host_name = String(out.host_name).trim().toLowerCase();
    if (!out.cycle_screens) out.cycle_screens = 127;
    for (const [k, v] of Object.entries(S.secrets)) if (v) out[k] = v;
    for (const k of Object.keys(S.clears)) out[k + "_clear"] = true;
    if (!forProfile && S.admin[0]) out.admin_pw = S.admin[0];
    return out;
}
function changedKeys() {
    const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
    return C.settings.filter((s) => !s.part_of && (s.type === "secret" ? S.secrets[s.key] || S.clears[s.key]
        : s.key === "wifi_list" ? S.form.wifi_list.filter((r) => r.ssid).length !== (S.base.wifi_list || []).length ||
            S.form.wifi_list.some((r, i) => r.password || r.ssid !== (((S.base.wifi_list || [])[i] || {}).ssid ?? ""))
        : !same(S.form[s.key], S.base[s.key]))).map((s) => s.key);
}

async function save(msgEl) {
    if (S.editing) return saveProfileEdit(msgEl);
    const p = payload(false);
    if (!/^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$/.test(p.host_name || "qrpickle")) {
        return say(msgEl, 'Device name: 1-32 letters, digits and "-" (not first or last), for example shack-cyd.');
    }
    if (S.admin[0] || S.admin[1]) {
        if (S.admin[0] !== S.admin[1]) return say(msgEl, "The two admin passwords don't match.");
        if (!/^[\x21-\x7E]{8,16}$/.test(S.admin[0])) return say(msgEl, "Admin password: 8-16 characters, no spaces.");
    }
    say(msgEl, "Saving…");
    const res = await postJSON("/api/config/save", p).catch(() => null);
    if (!res || !res.ok) return say(msgEl, "The CYD refused the settings" + (res ? ` (HTTP ${res.status}).` : ": no answer."));
    const reply = await res.json().catch(() => ({}));
    let text = "Saved.";
    if (p.admin_pw) text += ' The admin password changed: your browser asks you to log in again (user "admin").';
    if (reply.restart) text += " The WiFi settings changed: the CYD restarts to join the network; its new address is on its Network screen.";
    if (reply.restart || p.admin_pw) {
        // The CYD restarts or asks for the new password: reading it back now fails. The form is what it saved.
        S.base = JSON.parse(JSON.stringify(S.form));
        S.base.wifi_list = S.form.wifi_list.filter((r) => r.ssid).map((r) => ({ ssid: r.ssid, password_set: true }));
        S.secrets = {};
        S.clears = {};
        S.admin = ["", ""];
        S.cfg = null;
        return say(msgEl, text);
    }
    await loadCfg().catch(() => {});
    if (S.cfg) startForm(S.cfg);
    await show();
    say($("#saved"), text);
}

// ---- Pages ----

PAGE.absent = async (box) => {
    box.innerHTML = '<h2>Not in this edition</h2><p class="m">This edition of QRPickle doesn\'t show that CYD screen in the ' +
        'web console. <a href="#/">Dashboard ›</a></p>';
};

function kv(rows) {
    return '<dl class="kv">' + rows.filter((r) => r).map(([k, v]) => `<dt>${esc(k)}</dt><dd>${v}</dd>`).join("") + "</dl>";
}
function led(state, words) { return `<span class="led ${state}"></span>${words}`; }
function tempText(c) {
    if (c == null || c === "") return "--";
    return S.cfg && S.cfg.unit_temp ? (c * 9 / 5 + 32).toFixed(1) + " °F" : Number(c).toFixed(1) + " °C";
}
function presText(h) {
    if (h == null || h === "") return "--";
    return S.cfg && S.cfg.unit_pres ? (h * 0.02953).toFixed(2) + " inHg" : Number(h).toFixed(0) + " hPa";
}
function upText(s) {
    const d = Math.floor(s / 86400), h = Math.floor((s % 86400) / 3600), m = Math.floor((s % 3600) / 60);
    return d ? `${d} d ${h} h` : h ? `${h} h ${m} min` : `${m} min`;
}
function editionName(id) { return (C.editions.find((e) => e.id === id) || { name: id || "" }).name; }
// The web files against the firmware (core/web_files_rule.h): "" when they match.
function webFilesText(s) {
    const files = s.web_files, fw = s.fw_version || "";
    if (files == null || files === fw) return "";
    if (files === "") return `The web files are from before v0.3.5; the firmware is ${fw}: install littlefs.bin (Updates).`;
    return newerThan(files, fw) ? `The web files are from ${files}, newer than the firmware ${fw}: update the firmware (Updates).`
        : `The web files are from ${files}; the firmware is ${fw}: install littlefs.bin (Updates).`;
}

// Dashboard: the data sources (/api/status fresh) and the parts; a row opens its settings.
const DATA = [["solar", "Band conditions", "", "services/Band Conditions"], ["weather", "Weather", "", "services/Weather"],
    ["dx", "DX Cluster", "", "services/DX Cluster"], ["pota", "POTA", "", "services/DX Cluster"], ["sota", "SOTA", "", "services/DX Cluster"],
    ["hamalert", "HamAlert", "", "hamalert_pass"], ["aprs", "APRS", "", "services/APRS"], ["psk", "PSKReporter", "psk", "services/PSKReporter"],
    ["feed", "Satellites", "satellites", "services/Satellites"], ["ota_check", "Update check", "", "#/updates"]];
// Where a row goes, in words: a page's title, or "Settings" for a setting.
function hrefName(href) {
    const p = route(href).page;
    return p === 'dashboard' ? 'Settings' : TITLES[p] || 'Settings';
}
function dataRow([id, label, option, to], s) {
    const f = (s.fresh || {})[id];
    if (!f || !has(option)) return "";
    let words = f.state === "FRESH" ? ago(f.age_s || 0) : f.state === "STALE" ? "old: " + ago(f.age_s || 0)
        : f.state === "FAILING" ? `failing (${f.fails} tries)` : "nothing yet";
    let state = ledFor(f.state);
    const acct = { hamalert: "hamalert_pass", aprs: "aprs_pass" }[id];
    if (acct && S.cfg && !S.cfg[acct + "_set"]) {
        words = "not set up";
        state = "warn";
        to = acct;
    }
    const page = state === "warn" ? "" : dataLink(id, s.options);
    const href = page || (to.startsWith("#") ? to : `#/settings/${to}`);
    return `<tr class="go" data-href="${href}"><td>${led(state, esc(label))}</td><td class="r m${state === 'warn' ? ' warn' : ''}"><a href="${href}">${esc(words)} · ${esc(hrefName(href))} ›</a></td></tr>`;
}
function drawDashboard() {
    const box = $("#dash");
    if (!box || !S.status) return;
    const s = S.status, att = s.attention || [];
    const fw = [esc(`${s.fw_version || ''} ${editionName(s.edition)}`), webFilesText(s) ? '<span class="warn">web files don\'t match</span>' : 'web files match', 'up ' + upText(s.uptime || 0), s.rssi ? `WiFi ${s.rssi} dBm` : '', powerText(s.power) ? 'power save ' + powerHtml(s) : '', s.sensor_online ? tempText(s.temp) : ''].filter(Boolean).join(' · ');
    const hw = [[s.board ? (S.board ? S.board.name : s.board.id) : '', 'ok', 'Board', '#/system'], has('bme280') ? [s.sensor_online ? `${tempText(s.temp)} · ${Math.round(s.humidity || 0)} % · ${presText(s.pressure)}` : 'not found', s.sensor_online ? 'ok' : 'off', 'Sensor (BME280)', '#/system'] : null, has('battery') ? [batteryText(s), s.battery ? 'ok' : 'off', 'Battery (INA219)', '#/battery'] : null, has('rtc') && s.clock ? [s.clock, s.clock === 'found' ? 'ok' : 'off', 'Clock (DS3231)', '#/system'] : null, has('gps') && s.gps ? [gpsText(s.gps), s.gps.state === 'fix' || s.gps.state === 'searching' ? 'ok' : 'off', 'GPS', '#/gps'] : null, has('sd') && S.sd ? [!S.sd.slot ? 'no slot' : !S.sd.present ? 'no card' :
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  `${sdSize(S.sd.free_mb)} free`,
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         S.sd.present ? 'ok' : 'off', 'SD card', '#/system'] :
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        null];
    box.innerHTML = `<p>${led(att.length ? 'warn' : 'ok', esc(needsText(att)))} ${att.map((a) => `<a class="warn" href="${(NEEDS[a] || [])[1] || '#/'}">${esc((NEEDS[a] || [a])[0])}</a>`).join(', ')}</p>` +
        `<p class="m">${fw}</p>` +
        '<h3>Data</h3><table>' + DATA.map((d) => dataRow(d, s)).join('') + '</table>' +
        '<h3>Hardware</h3><table>' + hw.filter(Boolean).map(([v, st, label, href]) => `<tr class="go" data-href="${href}"><td>${led(st, esc(label))}</td><td class="r m"><a href="${href}">${esc(v)} · ${esc(hrefName(href))} ›</a></td></tr>`).join('') + '</table>';
}
PAGE.dashboard = async (box) => {
    const [st, cfg, sd] = await Promise.all([getJSON("/api/status"), S.cfg ? S.cfg : loadCfg(), has("sd") ? tryJSON("/api/sd") : null]);
    S.status = st;
    S.sd = sd;
    if (!S.board) S.board = await tryJSON("/api/board");
    drawStrip();
    box.innerHTML = '<div id="dash"></div>';
    box.ready = () => {
        drawDashboard();
        every(15000, async () => { await refreshStatus(); drawDashboard(); });
    };
    void cfg;
};

// Accounts and keys: one entry per account (settings.toml account = n), in that order.
function accounts() {
    const by = {};
    for (const s of C.settings) if (s.account && has(s.option)) (by[s.account] = by[s.account] || []).push(s);
    return Object.keys(by).sort((a, b) => a - b).map((n) => {
        const keys = by[n];
        const cfg = S.cfg || {};
        const isSet = (s) => s.type === "secret" ? !!cfg[s.key + "_set"] : s.key === "wifi_list" ? (cfg.wifi_list || []).some((w) => w.ssid)
            : String(cfg[s.key] || "").trim() !== "";
        const summary = keys.map((s) => s.type === "secret" ? (cfg[s.key + "_set"] ? "set" : "") : s.key === "wifi_list"
            ? (cfg.wifi_list || []).map((w) => w.ssid).filter(Boolean).join(", ") : String(cfg[s.key] || "")).filter(Boolean).join(", ");
        return { n, key: keys[0].key, keys, label: keys.map((s) => s.label).join(" and "), set: keys.every(isSet), summary, help: keys[0].help };
    });
}
// The Accounts and keys page went into Settings (owner 2026-12-14): old links and bookmarks land there.
PAGE.accounts = async (box, arg) => { location.replace(`#/settings${arg ? "/" + arg : ""}`); };

// Settings: what still needs setting up, then the groups (every setting once, in its group; owner 2026-12-14).
function visible(s) { return !s.part_of && has(s.option) && !(S.editing && s.device_only); }
function panelHtml(p) {
    if (S.editing) return "";
    return `<div class="set" data-set="panel-${p.id}"><div class="lbl">${esc(p.label)}</div>${(PANEL[p.id] || (() => ""))()}` +
        `${p.help ? `<div class="hint">${esc(p.help)}</div>` : ""}</div>`;
}
PAGE.settings = async (box, arg) => {
    if (!S.editing) {
        await loadCfg();
        startForm(S.cfg);
    }
    if (!S.cycle) S.cycle = await tryJSON("/api/cycle_list", []);
    let h = S.editing ? `<div class="banner">Editing profile <b>${esc(S.editing)}</b>: Save writes to the profile, not to the CYD. ` +
        '<button data-act="stop-edit">Stop editing</button></div>' : "";
    h += '<h2>Settings</h2><input type="search" id="sf" placeholder="Show only settings matching…" aria-label="Filter settings"> <span id="sfn" class="hint"></span>';
    // Needs you: the accounts and keys not set up yet (settings.toml `account`), each a link to its place below.
    const need = S.editing ? [] : accounts().filter((a) => !a.set);
    if (need.length) {
        h += '<div id="needs"><h3>Needs you</h3><ul class="needs">' + need.map((a) => `<li><a href="#/settings/${a.key}" data-act="focus" data-k="${a.key}">` +
            `${esc(a.label)} ›</a>${a.help ? ` <span class="hint">${esc(a.help)}</span>` : ""}</li>`).join("") +
            '</ul><p class="hint">Each is optional: the CYD shows what it can without them. Passwords and keys stay on the CYD; this page never shows them back.</p></div>';
    }
    for (const g of C.groups) {
        const sets = C.settings.filter((s) => s.group === g.id && visible(s));
        const panels = C.panels.filter((p) => p.group === g.id && has(p.option) && !S.editing);
        const sections = [...new Set(sets.map((s) => s.section).concat(panels.map((p) => p.section)))];
        if (!sections.length) continue;
        h += `<details class="grp" id="g-${g.id}"><summary><h3>${esc(g.label)}</h3> <span class="hint">${esc(sections.join(", "))}</span></summary>`;
        for (const sec of sections) {
            const body = sets.filter((s) => s.section === sec).map((s) => ctl(s)).join("") + panels.filter((p) => p.section === sec).map(panelHtml).join("");
            const id = `sec-${g.id}-${esc(sec.replace(/\W+/g, "-"))}`;
            h += sections.length > 1 ? `<details class="sec" id="${id}"><summary><h4>${esc(sec)}</h4></summary>${body}</details>` : `<h4 id="${id}">${esc(sec)}</h4>${body}`;
        }
        h += "</details>";
    }
    h += `<div class="bar"><button class="main" data-act="save">${S.editing ? "Save to the profile" : "Save"}</button><span id="saved" class="hint" role="status"></span></div>`;
    box.innerHTML = h;
    box.ready = () => {
        Object.values(HOOK).forEach((fn) => fn === latLonTyped || fn());
        if (!S.editing) for (const p of C.panels) if (PANEL_INIT[p.id] && has(p.option)) PANEL_INIT[p.id]();
        focusSetting(arg);
    };
};
function focusSetting(arg) {
    if (!arg) return;
    const [g, sec] = arg.split("/");
    let target = $(`#g-${CSS.escape(g)}`);
    if (target && sec) target = $(`#${CSS.escape(`sec-${g}-${sec.replace(/\W+/g, "-")}`)}`) || target;
    if (!target || target.tagName === "DETAILS") target = $(`details.grp [data-set="${CSS.escape(arg)}"]`) || target;
    if (!target) return;
    for (let d = target.closest("details"); d; d = d.parentElement.closest("details")) d.open = true;
    target.scrollIntoView({ block: "center" });
    if (target.classList.contains("set")) {
        target.classList.add("flash");
        setTimeout(() => target.classList.remove("flash"), 2000);
        const input = $("input, select", target);
        if (input) input.focus({ preventScroll: true });
    }
}
function filterSettings(q) {
    const ids = new Set(search(searchIndex().filter((e) => e.kind === "setting"), q).map((h) => h.id));
    const on = !!q.trim();
    if ($("#needs")) $("#needs").hidden = on;
    let n = 0;
    for (const d of $$("details.grp, details.sec")) {
        d.open = on || d.open;
        for (const el of $$("[data-set]", d)) {
            const show = !on || ids.has(el.dataset.set);
            el.hidden = !show;
            n += show && on ? 1 : 0;
        }
    }
    say($("#sfn"), on ? `${n} setting${n === 1 ? "" : "s"}` : "");
}

// Panels: things on the Settings page that aren't settings (settings.toml [[panel]]).
const PANEL = {
    logos: () => '<div class="logos">' + ['left', 'right'].map((side) => `<div><div>${side === 'left' ? 'Left' : 'Right'}: <span id="logo-state-${side}">--</span></div>` +
                                                                   `<input type="file" accept="image/*" data-logo="${side}" aria-label="${side} logo"><div><canvas id="logo-prev-${side}-dark" width="60" height="60" class="prev dark"></canvas>` +
                                                                   `<canvas id="logo-prev-${side}-light" width="60" height="60" class="prev light"></canvas></div>` +
                                                                   `<button data-act="logo-up" data-side="${side}" id="logo-up-${side}" disabled>Upload</button> <button data-act="logo-del" data-side="${side}">Use built-in</button></div>`)
                                             .join('') +
        '</div><p><button data-act="splash-preview" id="splash-preview-btn">Preview on the device</button> <span id="splash-msg" class="hint" role="status"></span></p>',
    board: () => '<div id="board-info" class="m">--</div>' +
        '<p><a id="board-check-open" hidden target="_blank" rel="noopener noreferrer">Check, change or report this board ›</a></p>',
};
const PANEL_INIT = {
    logos: refreshLogos,
    async board() {
        S.board = await tryJSON('/api/board');
        const b = S.board, info = $('#board-info'), open = $('#board-check-open');
        if (!info) return;
        say(info, b ? b.name || b.model || b.id || '--' : '--');
        if (open) {  // no board facts (/api/board failed): no link, rather than one to nowhere
            if (b) open.href = checkUrl(autoFromBoard(b));
            open.hidden = !b;
        }
    },
};

// Splash logos (logo.js converts in the browser; the CYD checks and stores them).
async function refreshLogos() {
    try {
        const s = await getJSON("/api/logos");
        for (const side of ["left", "right"]) say($(`#logo-state-${side}`), s[side] && s[side].custom ? `custom, ${s[side].w} x ${s[side].h}` : "built-in");
    } catch (e) { /* busy: leave "--" */ }
}
function pickLogo(side, input) {
    const file = input.files[0];
    if (!file) return;
    const reader = new FileReader(); // a data: URL (the CSP allows data: images, not blob:)
    reader.onload = () => {
        const img = new Image();
        img.onload = () => {
            const { w, h } = logoFitBox(img.naturalWidth || 60, img.naturalHeight || 60);
            const c = document.createElement("canvas");
            c.width = w;
            c.height = h;
            const ctx = c.getContext("2d");
            ctx.imageSmoothingQuality = "high";
            ctx.drawImage(img, 0, 0, w, h);
            S.logos[side] = logoEncode(ctx.getImageData(0, 0, w, h).data, w, h);
            for (const tone of ["dark", "light"]) {
                const p = $(`#logo-prev-${side}-${tone}`).getContext("2d");
                p.clearRect(0, 0, 60, 60);
                p.drawImage(c, Math.floor((60 - w) / 2), Math.floor((60 - h) / 2));
            }
            $(`#logo-up-${side}`).disabled = false;
        };
        img.onerror = () => alert("This file could not be read as an image.");
        img.src = reader.result;
    };
    reader.readAsDataURL(file);
}
async function postLogo(side, bytes) {
    const form = new FormData();
    form.append("logo", new Blob([bytes], { type: "application/octet-stream" }), `${side}.bin`);
    const res = await fetch(`/api/logos/upload?side=${side}`, { method: "POST", body: form });
    if (!res.ok) throw new Error((await res.json().catch(() => ({}))).error || `HTTP ${res.status}`);
}

// Profiles: list, apply, edit (Settings in profile mode), delete, save the CYD's settings, backup and restore.
PAGE.profiles = async (box) => {
    const [names] = await Promise.all([getJSON("/api/profiles"), S.cfg ? null : loadCfg()]);
    const list = Array.isArray(names) ? names : [];
    box.innerHTML = `<h2>Profiles</h2><p class="m"><span class="n">${list.length}</span> of ${C.profiles_max} kept on the CYD. ` +
        'A profile holds every setting except the admin password. Updating the web files here keeps them.</p>' +
        (list.length ? '<table>' + list.map((n) => `<tr><td>${esc(n)}</td><td class="r"><button data-act="prof-apply" data-n="${esc(n)}">Apply</button> ` +
                                                `<button data-act="prof-edit" data-n="${esc(n)}">Edit</button> <button data-act="prof-del" data-n="${esc(n)}">Delete</button></td></tr>`)
                                       .join('') +
                 '</table>' :
                       '<p class="m">No profiles yet.</p>') +
        '<h3>Save the CYD\'s settings as a profile</h3><p class="row"><input type="text" id="prof-name" class="wide" maxlength="24" placeholder="Name: letters, digits, - and _" aria-label="Profile name"> ' +
        `<button data-act="prof-save"${list.length >= C.profiles_max ? ' disabled' : ''}>Save</button> <span id="prof-msg" class="hint" role="status"></span></p>` +
        '<h3>Backup and restore</h3><p class="hint">The backup holds the settings, all profiles and your splash logos. Without a passphrase it has no passwords or keys: restoring keeps the CYD\'s own.</p>' +
        (has('backup') ? '<p><label><input type="checkbox" id="backup-secrets"> Include passwords and keys</label></p>' +
                 '<p><input type="password" class="wide" id="backup-pass" maxlength="64" autocomplete="new-password" placeholder="Passphrase (8-64 characters; also asked when restoring)" aria-label="Passphrase"></p>' +
                 '<p><input type="password" class="wide" id="backup-pass2" maxlength="64" autocomplete="new-password" placeholder="Repeat the passphrase" aria-label="Repeat the passphrase"></p>' +
                 '<p class="hint">Encrypted on the CYD; without the passphrase nobody can read them, not even you.</p>' :
                         '') +
        '<p><button data-act="backup">Download backup</button> <button data-act="restore">Restore from a backup…</button> ' +
        '<input type="file" id="restore-file" accept=".json,application/json" hidden></p>';
};
function postProfile(name, config, restore = false) {
    return postJSON("/api/profiles/save", { name, config, restore });
}
async function profileFullText(res) {
    if (res.status !== 409) return null;
    const max = (await res.json().catch(() => ({}))).max;
    return `The CYD keeps at most ${max || C.profiles_max} profiles: delete one first.`;
}
async function editProfile(name) {
    const res = await fetch(`/api/profiles/get?name=${encodeURIComponent(name)}`);
    if (!res.ok) return alert("Could not load the profile.");
    S.editing = name;
    startForm(await res.json());
    location.hash = "#/settings";
}
function stopEditing() {
    S.editing = null;
    S.form = null;
}
async function saveProfileEdit(msgEl) {
    const name = S.editing;
    const res = await postProfile(name, payload(true)).catch(() => null); // blank secrets keep the profile's own
    if (!res || !res.ok) return say(msgEl, "The CYD refused the profile changes.");
    stopEditing();
    location.hash = "#/profiles";
    setTimeout(() => say($("#prof-msg"), `Profile "${name}" saved. The CYD's settings are unchanged.`), 300);
}

const b64 = (bytes) => btoa(String.fromCharCode(...bytes));
const unb64 = (s) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0));
// Backups and kept data never carry the secrets' tails (a hint for this page only).
function stripTails(obj) {
    if (obj && typeof obj === "object") for (const k in obj) if (k.endsWith("_tail")) delete obj[k];
    return obj;
}
async function profileNames() {
    if (!has('profiles')) return [];  // an edition without profiles: none to keep (the logos still are)
    const d = await getJSON("/api/profiles");
    return Array.isArray(d) ? d : [];
}
async function readProfilesAndLogos() {
    const profiles = {}, logos = {};
    for (const name of await profileNames()) {
        const res = await fetch(`/api/profiles/get?name=${encodeURIComponent(name)}`);
        if (res.ok) profiles[name] = stripTails(await res.json());
        else if (res.status !== 404) throw new Error(`profile ${name}: HTTP ${res.status}`);  // busy past the retries: ask
    }
    for (const side of ["left", "right"]) {
        const res = await fetch(`/api/logos/get?side=${side}`);
        if (res.ok) logos[side] = b64(new Uint8Array(await res.arrayBuffer()));
        else if (res.status !== 404) throw new Error(`${side} logo: HTTP ${res.status}`);  // 404: no logo on that side
    }
    return { profiles, logos };
}
// Profiles and logos live in LittleFS: a web files update erases them. Read them first (with the profiles' own
// passwords and keys sealed by the CYD with its own key) and write them back after the restart.
async function collectKeep() {
    const keep = await readProfilesAndLogos();
    const sec = await postJSON("/api/backup/secrets?device=1", {});
    if (sec.ok) keep.secrets = (await sec.json()).secrets;
    else if (!confirm(`The profiles' passwords and keys can't be kept (${sec.status === 413 ? "too many for a backup" : "HTTP " + sec.status}). ` +
        "Update anyway? They will have to be entered again.")) throw new Error("cancelled");
    return keep;
}
// Profiles whose passwords and keys didn't come back (not those the CYD had no room for: refused).
function addMissing(failed, missing, refused) {
    for (const m of missing || []) if (!refused.includes(m)) failed.push(`passwords and keys of profile ${m}`);
}
// refused: profiles the CYD had no room for (409), not reported again as missing their passwords and keys.
async function restoreKeep(keep, refused = []) {
    const failed = [];
    for (const [name, cfg] of Object.entries(keep.profiles || {})) {
        if (!PROFILE_NAME_RE.test(name)) continue;
        const res = await postProfile(name, cfg, true);
        if (res.status === 409) refused.push(name);
        if (!res.ok) failed.push(res.status === 409 ? `${name} (the CYD's profile list is full)` : name);
    }
    for (const [side, data] of Object.entries(keep.logos || {})) {
        if (side !== "left" && side !== "right") continue;
        try { await postLogo(side, unb64(data)); } catch (e) { failed.push(`${side} logo`); }
    }
    if (keep.secrets) {
        const res = await postJSON("/api/backup/restore?device=1", { secrets: keep.secrets });
        if (!res.ok) failed.push("the profiles' passwords and keys");
        else addMissing(failed, (await res.json().catch(() => ({}))).missing, refused);
    }
    return failed;
}
function download(obj, name) {
    const url = URL.createObjectURL(new Blob([JSON.stringify(obj, null, 2)], { type: "application/json" }));
    saveAs(url, name);
    setTimeout(() => URL.revokeObjectURL(url), 1000);
}
function offerKeepDownload(keep) {
    const created = new Date().toISOString();
    download({ format: "qrpickle-backup", version: 1, created, settings: null, profiles: keep.profiles, logos: keep.logos },
        `qrpickle-kept-${created.slice(0, 10)}.json`);  // keep.secrets is sealed with the CYD's own key: no use in a file
}
async function downloadBackup() {
    const withSecrets = !!($('#backup-secrets') && $('#backup-secrets').checked), pass = withSecrets ? $('#backup-pass').value : '';
    if (withSecrets) {
        if (pass !== $("#backup-pass2").value) return alert("The two passphrases don't match.");
        const n = new TextEncoder().encode(pass).length; // the CYD counts bytes
        if (n < 8 || n > 64) return alert("The passphrase needs 8-64 characters (letters like é count as two).");
    }
    try {
        const settings = stripTails(await getJSON("/api/config"));
        for (const k of ["fw_name", "fw_version", "author_call"]) delete settings[k];
        const backup = { format: "qrpickle-backup", version: 2, created: new Date().toISOString(), settings, ...(await readProfilesAndLogos()) };
        if (withSecrets) {
            const res = await postJSON("/api/backup/secrets", { passphrase: pass });
            if (!res.ok) {
                return alert(res.status === 413 ? "There are too many passwords and keys for one backup (over 4 KB): delete unused profiles. No file saved."
                    : "The passwords and keys could not be added (" + res.status + "): no file saved.");
            }
            backup.secrets = (await res.json()).secrets;
        }
        download(backup, `qrpickle-backup-${new Date().toISOString().slice(0, 10)}.json`);
    } catch (err) {
        alert("Backup failed: " + err);
    }
}
async function restoreBackup(input) {
    const file = input.files[0];
    input.value = "";
    if (!file) return;
    let backup;
    try {
        backup = JSON.parse(await file.text());
    } catch (err) {
        return alert("This file is not valid JSON.");
    }
    // settings: null = a file kept during a web files update (profiles and logos only).
    if (backup.format !== "qrpickle-backup" || backup.settings === undefined || typeof backup.profiles !== "object") return alert("This is not a QRPickle backup file.");
    const names = Object.keys(backup.profiles).filter((n) => PROFILE_NAME_RE.test(n));
    const sides = Object.keys(backup.logos || {}).filter((s) => s === "left" || s === "right");
    const what = [backup.settings ? "the device settings" : null, `${names.length} profile(s)`, sides.length ? `${sides.length} splash logo(s)` : null].filter(Boolean).join(", ");
    const pass = $('#backup-pass') ? $('#backup-pass').value : '';
    if (backup.secrets && !has('backup')) return alert('This backup holds passwords and keys, which this edition can\'t restore. Remove the "secrets" part, or use an edition with backups.');
    if (backup.secrets && !pass) return alert("This backup holds passwords and keys: type its passphrase in the Passphrase field, then restore again.");
    if (!confirm(`Restore ${what} from this backup? ${backup.secrets ? "Passwords and keys from the file replace the CYD's." : "Passwords and keys stored on the CYD are kept."}`)) return;
    if (backup.secrets) {
        // The passphrase first (the CYD opens the file without applying it): a wrong one changes nothing.
        const chk = await postJSON("/api/backup/restore?check=1", { passphrase: pass, secrets: backup.secrets });
        if (!chk.ok) {
            const st = (await chk.json().catch(() => ({}))).status;
            return alert(st === "wrong passphrase" ? "Wrong passphrase: nothing was restored. Restore again with the right passphrase."
                : `The file's passwords and keys can't be read (${st || chk.status}): nothing was restored.`);
        }
    }
    const refused = [];
    const failed = await restoreKeep({ profiles: backup.profiles, logos: backup.logos || {} }, refused);
    if (backup.secrets) {
        // Settings and secrets in one request: the CYD stages them as one change (and restarts once, if needed).
        const res = await postJSON("/api/backup/restore", { passphrase: pass, secrets: backup.secrets, settings: backup.settings || undefined });
        const r = await res.json().catch(() => ({}));
        if (!res.ok) failed.push("device settings, passwords and keys");
        addMissing(failed, r.missing, refused);
        if (res.ok && (r.admin_changed || r.restart)) {
            alert((failed.length ? "Restore finished with errors: " + failed.join(", ") + ". " : "Backup restored. ") +
                (r.admin_changed ? "The admin password was restored: log in again with it. " : "") + (r.restart ? "The CYD restarts to join the restored network." : ""));
            setTimeout(() => location.reload(), r.restart ? 20000 : 2000);
            return;
        }
    } else if (backup.settings) {
        const res = await postJSON("/api/config/save", backup.settings);
        if (!res.ok) failed.push("device settings");
    }
    alert(failed.length ? "Restore finished with errors: " + failed.join(", ") : "Backup restored.");
    location.reload();
}

// The status once the CYD is back after a restart, or null.
async function restartedStatus(maxMs) {
    return (await waitForDevice(maxMs)) ? tryJSON("/api/status") : null;
}
async function waitForDevice(maxMs = 120000) {
    const end = Date.now() + maxMs;
    await sleep(15000); // the CYD restarts after the upload
    while (Date.now() < end) {
        try { if ((await fetch("/api/status", { cache: "no-store" })).ok) return true; } catch (e) { /* not up yet */ }
        await sleep(3000);
    }
    return false;
}

// Updates: what runs, Cloud OTA, and an upload from a file (firmware.bin or littlefs.bin).
let upload = null; // {file, marker, target}
PAGE.updates = async (box) => {
    S.status = await getJSON("/api/status");
    const s = S.status, wf = webFilesText(s);
    box.innerHTML = '<h2>Updates</h2>' + kv([['Firmware', `<span class="n">${esc(s.fw_version)}</span> ${esc(editionName(s.edition))}`], ['Web files', esc(s.web_files == null ? '--' : s.web_files || 'before v0.3.5') + (wf ? ` <span class="warn">${esc(wf)}</span>` : ' (match the firmware)')]]) +
        (has('cloud_ota') ? '<h3>From the internet (Cloud OTA)</h3><div id="cloud" class="m">Asking…</div>' +
                 '<p><button data-act="cloud-check">Check now</button> <button class="main" data-act="cloud-flash" id="cloud-flash" hidden>Install</button></p>' :
                            '') +
        '<h3>From a file</h3><p class="hint">firmware.bin of this or another edition, or littlefs.bin (the web files). Before installing web files, ' +
        'download a backup with passwords and keys (Profiles). <a href="https://quixotic.bharathpalavalli.com/QRPickle/manual/" target="_blank" rel="noopener">Manual</a></p>' +
        '<p><input type="file" id="up-file" accept=".bin" aria-label="File to install"></p><div id="up-what" class="m"></div>' +
        '<p><button class="main" data-act="upload" id="up-go" disabled>Install</button></p>' +
        '<div id="up-prog" hidden><div class="progress"><div id="up-bar"></div></div><p id="up-msg" class="m" role="status"></p></div>';
    box.ready = () => has('cloud_ota') && cloudCheck(false);
};
async function cloudCheck(force) {
    const el = $("#cloud");
    try {
        const d = await getJSON(force ? "/api/cloud_ota/check?force=true" : "/api/cloud_ota/check");
        const c = cloudState(d, editionName(S.status && S.status.edition));
        el.innerHTML = kv([['Running', esc(d.local_ver)], ['Latest', esc(d.latest_ver || '--')]]) +
            (c.install ? `<pre class="notes">${esc(d.notes)}</pre>` : `<p>${esc(c.text)}</p>`);
        $('#cloud-flash').hidden = !c.install;
    } catch (e) {
        say(el, "The update check didn't answer: try Check now.");
    }
}
async function pickUpload(input) {
    const file = input.files[0];
    upload = null;
    $("#up-go").disabled = true;
    if (!file) return say($("#up-what"), "");
    const marker = readMarker(new Uint8Array(await file.slice(0, 512).arrayBuffer()));
    const first = new Uint8Array(await file.slice(0, 1).arrayBuffer())[0];
    if (marker) {
        upload = { file, marker, target: "firmware" };
        say($("#up-what"), `Firmware ${marker.version}, ${editionName(marker.edition)} edition.`);
    } else if (first === 0xe9) {
        return say($("#up-what"), "Not a QRPickle v0.4 firmware (a v0.3 image or another program): install it over USB instead.");
    } else {
        const no = fsImageProblem(new Uint8Array(await file.slice(0, 32).arrayBuffer()), file.size, C.fs_size);
        if (no) return say($("#up-what"), no);
        upload = { file, marker: null, target: "filesystem" };
        say($("#up-what"), "Web files (littlefs.bin): profiles and logos are kept.");
    }
    $("#up-go").disabled = false;
}
async function runUpload() {
    if (!upload) return;
    const { file, marker, target } = upload, s = S.status || {};
    if (marker) {
        const q = uploadQuestion({ edition: s.edition, version: s.fw_version }, marker, C.editions, C.option_names);
        if (q && !confirm(q)) return;
    }
    const msg = $("#up-msg"), bar = $("#up-bar");
    $("#up-prog").hidden = false;
    $("#up-go").disabled = true;
    let keep = null;
    if (target === "filesystem") {
        say(msg, "Saving profiles and logos before the update…");
        try { keep = await collectKeep(); } catch (e) {
            if (e.message === "cancelled" || !confirm("Profiles and logos could not be read (" + e + "). Update anyway? They will be erased.")) {
                $("#up-prog").hidden = true;
                $("#up-go").disabled = false;
                return;
            }
        }
    }
    // The button comes back; the profiles and logos it read are offered as a file, in case the file system was hit.
    const failed = (text) => {
        say(msg, text);
        $("#up-go").disabled = false;
        if (keep) offerKeepDownload(keep);
    };
    say(msg, "Sending…");
    const form = new FormData();
    form.append("update", file);
    const xhr = new XMLHttpRequest();
    xhr.open("POST", `/api/system/update?target=${target}`, true);
    xhr.upload.onprogress = (e) => {
        if (!e.lengthComputable) return;
        bar.style.width = Math.round((e.loaded / e.total) * 100) + "%";
        if (e.loaded === e.total) say(msg, "Writing to flash: don't switch the CYD off.");
    };
    xhr.onload = async () => {
        if (xhr.status !== 200) {
            let why = xhr.responseText;
            try { why = JSON.parse(why).error || why; } catch (e) { /* plain text */ }
            return failed("The CYD refused it: " + why);
        }
        say(msg, "Installed. Waiting for the CYD to restart…");
        const up = await waitForDevice();
        if (keep) {
            const lost = up ? await restoreKeep(keep) : ["the CYD didn't come back"];
            if (lost.length) {
                alert("Restore incomplete: " + lost.join(", ") + ". " + KEEP_NOTE);
                offerKeepDownload(keep);
            }
            say(msg, lost.length ? "Web files installed; see the message about profiles and logos." : "Web files installed; profiles and logos restored. Reload this page.");
            return;
        }
        const now = up ? await tryJSON("/api/status") : null;
        if (!now) return say(msg, COME_BACK);
        say(msg, now.fw_version === marker.version && now.edition === marker.edition
            ? runsText(now)
            : `The CYD came back with ${now.fw_version} ${editionName(now.edition)}: the new firmware didn't start, so it went back to the one before.`);
    };
    xhr.onerror = () => failed("The upload stopped: the CYD didn't answer." + (keep ? " " + KEEP_NOTE : ""));
    xhr.send(form);
}

// The CYD's screenshot (📷 in the header and on System; owner 2026-12-11, every edition). GET /api/screenshot sends
// a BMP the CYD draws band by band as it is read (a few seconds); the browser shows it and saves it as a PNG.
const SHOT = {
    url: '',
    name: '',
    busy: false,
    msg: ''
};
const SHOT_BYTES = 66 + 320 * 240 * 2;  // ui/web_shot_stream.h TOTAL
function shotHtml() {
    return '<div class="shotbox"><p class="hint">What the CYD shows now, saved as a PNG in this browser\'s downloads. ' +
        'Nothing is stored on the CYD.</p><p><button class="main" data-act="shot-take">Take a screenshot</button> ' +
        '<button data-act="shot-save" disabled>Download PNG</button> <span class="hint" role="status"></span></p>' +
        '<div class="shot-img"></div></div>';
}
function drawShots() {
    for (const box of $$('.shotbox')) {
        const take = box.querySelector('[data-act="shot-take"]'), save = box.querySelector('[data-act="shot-save"]');
        take.disabled = SHOT.busy;
        take.textContent = SHOT.url ? 'Take another' : 'Take a screenshot';
        save.disabled = SHOT.busy || !SHOT.url;
        say(box.querySelector('[role=status]'), SHOT.msg);
        const img = box.querySelector('.shot-img');
        if (!SHOT.url) img.innerHTML = '';
        else if (!img.firstChild || img.firstChild.src !== SHOT.url) img.innerHTML = `<img class="shot" src="${SHOT.url}" alt="The CYD's screen">`;
    }
}
async function takeShot() {
    if (SHOT.busy) return;
    SHOT.busy = true;
    SHOT.msg = 'Taking… the CYD draws its screen (a few seconds).';
    drawShots();
    let why = '';
    try {
        const r = await fetch('/api/screenshot', {cache: 'no-store', signal: AbortSignal.timeout(30000)});
        if (r.status === 503) why = 'The CYD is busy (another screenshot, or a download): try again in a moment.';
        else if (!r.ok) why = `The CYD answered ${r.status}.`;
        else {
            const bmp = await r.blob();
            if (bmp.size !== SHOT_BYTES) throw new Error('short');
            const pic = await createImageBitmap(bmp);
            const c = document.createElement('canvas');
            c.width = pic.width;
            c.height = pic.height;
            c.getContext('2d').drawImage(pic, 0, 0);
            const png = await new Promise((res) => c.toBlob(res, 'image/png'));
            if (!png) throw new Error('png');
            if (SHOT.url) URL.revokeObjectURL(SHOT.url);
            const now = new Date();
            SHOT.url = URL.createObjectURL(png);
            SHOT.name = shotName(now, S.status && S.status.fw_version);
            SHOT.msg = `Taken ${now.toLocaleTimeString()} (${SHOT.name})`;
        }
    } catch (e) {
        why = 'The screenshot didn\'t arrive in full (the CYD may be busy or short of memory): try again.';
    }
    if (why) SHOT.msg = why;
    SHOT.busy = false;
    drawShots();
}
function saveShot() {
    if (!SHOT.url) return;
    saveAs(SHOT.url, SHOT.name);
}
function toggleShot(open) {
    const p = $('#shot-panel');
    open = open === undefined ? p.hidden : open;
    p.hidden = !open;
    $('#shot-open').setAttribute('aria-expanded', String(open));
    if (open) {
        p.style.top = $('header').getBoundingClientRect().bottom + 'px';  // under the header, like the menu
        p.innerHTML = '<h3>Screenshot of the CYD <button data-act="shot-close" aria-label="Close">✕</button></h3>' + shotHtml();
        drawShots();
        if (!SHOT.url && !SHOT.busy) takeShot();  // the button's purpose: one at once
    } else p.innerHTML = '';
}

// System: the CYD's details, memory, SD card and screenshots, restart.
// v0.4 add-ons (/api/status): the battery's reading (+ mA = the battery feeds the station, - = it charges) and the GPS.
function batteryText(s) {
    const b = s.battery;
    if (!b) return !s.battery_fitted ? "not fitted" : s.battery_open ? "not connected" : "no reading";
    const ma = Number(b.ma);
    return `${Number(b.v).toFixed(2)} V, ${Math.abs(ma).toFixed(0)} mA ${ma < 0 ? "charging" : "in use"}`;
}
function batteryHtml(s) { return s.battery ? esc(batteryText(s)) : `<span class="warn">${esc(batteryText(s))}</span>`; }
function powerHtml(s) {
    const p = powerText(s.power);
    return p ? esc(p.text) + (p.auto ? ' <span class="warn">(auto)</span>' : '') : '';
}
function gpsText(g) {
    const quality = gpsQuality(g);
    if (quality.strict) return `fix, ${g.sats} satellites`;
    if (quality.usable) return `fix, HDOP high (not used for the beacon or traces), ${g.sats} satellites`;
    return g.state === "fix" || g.state === "searching" ? `${g.state}, ${g.sats} satellites` : g.state === "off" ? "not on this board" : g.state;
}
function gpsHtml(g, p) {
    const fix = g.has_position ? `${Number(g.lat).toFixed(5)}, ${Number(g.lon).toFixed(5)} · ${ago(Math.floor((g.position_age_ms || 0) / 1000))}` : "no position received";
    return `${g.state === "no data" ? '<span class="warn">no data</span> (not fitted, or its TX wire is off)' : esc(gpsText(g))}` +
        `<div class="hint">${esc(fix)}${p && p.grid ? ` · ${esc(p.grid)}` : ""}${p && p.source ? ` · ${esc(p.source)}` : ""}</div>` +
        '<a href="#/gps">GPS details ›</a>';
}
function sdSize(mb) { return mb >= 1024 ? (mb / 1024).toFixed(1) + " GB" : mb + " MB"; }
function drawSystem() {
    const el = $("#sys");
    if (!el || !S.status) return;
    const s = S.status, mem = s.mem || {}, b = S.board || {};
    el.innerHTML = kv([['Address', esc((s.mdns_name ? `http://${s.mdns_name}.local  ` : '') + `(${s.ip && s.ip !== '0.0.0.0' ? s.ip : location.hostname})`)], ['Up', esc(upText(s.uptime || 0))], ['WiFi', esc((s.rssi || 0) + ' dBm')], ['Memory', esc(`${(mem.heap_free || s.heap || 0).toLocaleString()} B free, largest block ${(mem.largest_block || 0).toLocaleString()} B`)], has('bme280') ? ['Sensor', esc(s.sensor_online ? `${tempText(s.temp)}, ${Number(s.humidity || 0).toFixed(1)} %, ${presText(s.pressure)}` : 'not found')] : null, has('battery') ? ['Battery', batteryHtml(s) + ' <a href="#/battery">Battery details ›</a>'] : null, powerText(s.power) ? ['Power save', powerHtml(s)] : null, has('rtc') && s.clock ? ['Clock', s.clock === 'found' ? 'DS3231 found' : '<span class="warn">not fitted</span>'] : null, has('gps') && s.gps ? ['GPS', gpsHtml(s.gps, s.position)] : null, ['Board', esc(b.name || (s.board && s.board.id) || '--') + ' <a href="#/settings/panel-board">change ›</a>'], ['Firmware', esc(`${s.fw_version} ${editionName(s.edition)}`)], ['Web files', esc(s.web_files == null ? '--' : s.web_files || 'before v0.3.5')], ['Weather', esc(!s.wx ? '--' : s.wx.source + (s.wx.key_missing ? ' (OpenWeather chosen, no key)' : ''))], ['Software', esc(`LVGL ${s.ver_lvgl || '?'}, ArduinoJson ${s.ver_json || '?'}, Arduino core ${s.ver_core || '?'}, ESP-IDF ${s.ver_idf || '?'}`)]]);
}

PAGE.gps = async (box) => {
   box.innerHTML = '<h2>GPS</h2><div id="gps-summary"><p class="m">Loading…</p></div>' +
       '<h3>Satellites in view</h3><div id="gps-satellites"><p class="m">Loading…</p></div>' +
       '<h3>Movement trace</h3><div id="gps-trace"><p class="m">Loading…</p></div><div id="gps-trips"><p class="m">Loading trips…</p></div>' +
       '<p class="hint">Without NTP the clock follows GPS time. GPS ignore is software-only and does not switch off the receiver.</p>';
   const draw = async () => {
       const [s, trace] = await Promise.all([
           tryJSON("/api/status"),
           tryJSON("/api/gps/traces")
       ]);
       if (!s) return say($("#gps-summary"), NO_ANSWER);
       S.status = s;
       const g = s.gps || {}, p = s.position || {};
       const quality = gpsQuality(g);
       const qualityLabel = quality.strict ? 'fix' : quality.usable ? 'fix, HDOP high: not used for the beacon or traces' :
           g.has_position                                           ? 'stale / no usable fix' :
                                                                      'no current fix';
       const raw = g.has_position ? `${Number(g.lat).toFixed(6)}, ${Number(g.lon).toFixed(6)} · ${ago(Math.floor((g.position_age_ms || 0) / 1000))}` : "No GPS position received this boot.";
       $("#gps-summary").innerHTML = kv([
           ["Receiver", esc(gpsText(g))],
           ["Position quality", esc(qualityLabel)],
           ["Satellites in use / view", esc(`${g.sats || 0} / ${g.satellites_in_view || 0}`)],
           ["Last GPS position", esc(raw)],
           ["Selected position", esc(p.source || "unavailable")],
           ["Station position", esc(p.valid ? `${Number(p.lat).toFixed(6)}, ${Number(p.lon).toFixed(6)} · ${p.grid || ""}` : "unavailable")],
           ["Movement", esc(p.motion || "unknown")],
           ["GPS lines", esc(`${g.lines || 0} good · ${g.bad_lines || 0} bad`)]
       ]);
       const sats = Array.isArray(g.satellites) ? g.satellites : [];
       $("#gps-satellites").innerHTML = sats.length
           ? '<table><tr><th>SV</th><th class="r">Elevation</th><th class="r">Azimuth</th><th class="r">C/N0</th></tr>' +
               sats.map((v) => `<tr><td>${Number(v.id)}</td><td class="r">${v.elevation == null ? "--" : esc(v.elevation + "°")}</td>` +
                   `<td class="r">${v.azimuth == null ? "--" : esc(v.azimuth + "°")}</td><td class="r">${v.snr == null ? "--" : esc(v.snr + " dB-Hz")}</td></tr>`).join("") + "</table>" +
               `<p class="hint">${Number(g.satellites_in_view || 0)} satellites in view; GSV data ${ago(Math.floor((g.gsv_age_ms || 0) / 1000))}.</p>`
           : '<p class="m">No GSV satellite-view data received yet.</p>';
       if (trace && trace.trip_gap_s) tripGap = Number(trace.trip_gap_s);
       $("#gps-trace").innerHTML = `<p>${esc(trace ? trace.state : "Trace status unavailable")} · ${esc(trace ? trace.motion : "unknown")}; ` +
           `${Number(trace && trace.writes || 0)} points written this start to <code>/qrpickle/gps_trace.csv</code>.</p>`;
   };
   let tripGap = 600, trips = [], header = "", shown = [];
   const u = await units();
   const km = (v) => Number(u.unit_dist) === 1 ? `${(v * 0.621371).toFixed(1)} mi` : `${v.toFixed(1)} km`;
   const speed = (kn) => kn == null ? "--" : fmtUnit("wind", kn * 0.514444, u.unit_wind);
   const hm = (utc) => new Date(utc * 1000).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" });
   const day = (utc) => new Date(utc * 1000).toLocaleDateString([], { day: "numeric", month: "short" });
   const len = (sec) => sec >= 3600 ? `${Math.floor(sec / 3600)} h ${Math.round(sec % 3600 / 60)} min` : `${Math.max(1, Math.round(sec / 60))} min`;
   const label = (t) => `${day(t.startUtc)} ${hm(t.startUtc)}-${hm(t.endUtc)} · ${km(t.km)} · ${len(t.endUtc - t.startUtc)}`;
   const file = async (name) => {
       const res = await fetch("/api/sd/file?name=" + name).catch(() => null);
       return res && res.ok ? res.text() : res && res.status === 404 ? "" : null;
   };
   const W = 580, Hh = 360, PAD = 24;
   const drawTrip = (t, pick) => {
       const pts = traceFit(t.rows, W - 2 * PAD, Hh - 2 * PAD).map((q) => ({ x: q.x + PAD, y: q.y + PAD }));
       shown = pts;
       let bar = "";
       const far = t.rows.reduce((b, r, i) => (Math.hypot(pts[i].x - pts[0].x, pts[i].y - pts[0].y) > b.px ? { px: Math.hypot(pts[i].x - pts[0].x, pts[i].y - pts[0].y), i } : b), { px: 0, i: 0 });
       if (far.px > 0) {
           const pxPerKm = far.px / traceKm(t.rows[0], t.rows[far.i]);
           const step = [0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100, 200, 500].filter((s) => s * pxPerKm <= 140).pop();
           if (step) bar = `<rect x="${W - PAD - step * pxPerKm}" y="${Hh - 18}" width="${step * pxPerKm}" height="3" fill="currentColor"/>` +
               `<text x="${W - PAD}" y="${Hh - 22}" text-anchor="end" font-size="12" fill="currentColor">${esc(km(step).replace(/\.0 /, " "))}</text>`;
       }
       const p = pick >= 0 ? pts[pick] : null, r = pick >= 0 ? t.rows[pick] : null;
       const tip = p ? `<g transform="translate(${p.x},${p.y})"><circle r="8" fill="none" stroke="currentColor" stroke-width="2"/>` +
           `<g transform="translate(${p.x > W - 230 ? -212 : 12},${p.y < 60 ? 12 : -46})"><rect width="200" height="44" rx="4" fill="var(--bg)" stroke="var(--rule)"/>` +
           `<text x="8" y="18" font-size="13" fill="currentColor">${esc(`${hm(r.utc)} · ${speed(r.kn)}${r.course == null ? "" : " · " + Math.round(r.course) + "°"}`)}</text>` +
           `<text x="8" y="36" font-size="12" fill="var(--muted)">${esc(`${r.lat.toFixed(5)}, ${r.lon.toFixed(5)} · ${r.grid}`)}</text></g></g>` : "";
       $("#trip-svg").innerHTML = `<text x="${W / 2}" y="16" text-anchor="middle" font-size="13" fill="var(--muted)">N ↑</text>` +
           `<polyline points="${pts.map((q) => `${q.x.toFixed(1)},${q.y.toFixed(1)}`).join(" ")}" fill="none" stroke="var(--accent)" stroke-width="3" stroke-linejoin="round"/>` +
           pts.map((q) => `<circle cx="${q.x.toFixed(1)}" cy="${q.y.toFixed(1)}" r="${pts.length > 40 ? 2.5 : 4}" fill="var(--accent)"/>`).join("") +
           `<circle cx="${pts[0].x}" cy="${pts[0].y}" r="7" fill="var(--ok)"/><circle cx="${pts[pts.length - 1].x}" cy="${pts[pts.length - 1].y}" r="7" fill="var(--warn)"/>` + bar + tip;
       $("#trip-sum").textContent = `From ${hm(t.startUtc)} ${t.rows[0].grid} to ${hm(t.endUtc)} ${t.rows[t.rows.length - 1].grid} · ${km(t.km)} · ${len(t.endUtc - t.startUtc)} · top speed ${speed(t.topKn)}`;
   };
   const loadTrips = async () => {
       const [older, now] = await Promise.all([file("gps_trace.1.csv"), file("gps_trace.csv")]);
       if (older === null || now === null) return say($("#gps-trips"), "The SD card didn't answer (busy, or no card): try again in a moment.");
       const parsed = parseTrace(older + now);
       header = parsed.header;
       trips = splitTrips(parsed.rows, tripGap);
       if (!trips.length) return say($("#gps-trips"), "No trips yet: a trip starts when you move.");
       $("#gps-trips").innerHTML = `<p>Trip <select id="trip-pick" aria-label="Trip">${trips.map((t, i) => `<option value="${i}">${esc(label(t))}</option>`).join("")}</select> ` +
           '<button class="main" data-act="trip-gpx">Download GPX</button> <button data-act="trip-csv">Download CSV</button></p>' +
           `<svg id="trip-svg" viewBox="0 0 ${W} ${Hh}" style="width:100%;max-width:${W}px;background:var(--panel);border:1px solid var(--rule)"></svg>` +
           '<p id="trip-sum"></p><p class="hint">Start ● green, end ● orange. Tap a point for its time and speed. GPX opens in OsmAnd, Google Earth or gpx.studio. ' +
           'No map underneath, so the drawing needs no internet.' + (parsed.skipped ? ` ${parsed.skipped} unreadable lines were left out.` : "") + '</p>';
       const cur = () => trips[Number($("#trip-pick").value) || 0];
       $("#trip-pick").onchange = () => drawTrip(cur(), -1);
       $("#trip-svg").onclick = (e) => {  // the point nearest the tap within 24 px, as the CYD's radar
           const svg = $("#trip-svg"), m = svg.getScreenCTM();
           if (!m) return;
           const at = new DOMPoint(e.clientX, e.clientY).matrixTransform(m.inverse());
           let best = -1, bd = 24;
           shown.forEach((q, i) => { const d = Math.hypot(q.x - at.x, q.y - at.y); if (d <= bd) { bd = d; best = i; } });
           drawTrip(cur(), best);
       };
       const save = (text, type, ext) => {
           const url = URL.createObjectURL(new Blob([text], { type }));
           saveAs(url, `qrpickle-trip-${isoName(cur().startUtc)}.${ext}`);
           setTimeout(() => URL.revokeObjectURL(url), 10000);
       };
       $("[data-act=trip-gpx]").onclick = () => save(tripGpx(cur(), label(cur())), "application/gpx+xml", "gpx");
       $("[data-act=trip-csv]").onclick = () => save(tripCsv(header, cur()), "text/csv", "csv");
       drawTrip(trips[0], -1);
   };
   const isoName = (utc) => new Date(utc * 1000).toISOString().slice(0, 16).replace(/[-:]/g, "").replace("T", "-");
   box.ready = async () => {
       await draw();
       void loadTrips();
       every(10000, draw);
   };
};

PAGE.system = async (box) => {
    const [st, b] = await Promise.all([getJSON("/api/status"), tryJSON("/api/board"), S.cfg ? null : loadCfg()]);
    S.status = st;
    S.board = b;
    box.innerHTML = '<h2>System</h2><div id="sys"></div>' + (has('web_shot') ? '<h3>Screenshot of the CYD</h3>' + shotHtml() : '') +
        (has('sd') ? '<h3>SD card</h3><div id="sd-summary" class="m">--</div><p class="hint">Screenshots go to /qrpickle/screenshots on the card (FAT32). ' +
                 'On the CYD, hold the home button (bottom right) for 2 seconds.</p><p><button data-act="sd-shot" id="sd-shot">Take a screenshot to the card</button> ' +
                 '<button data-act="sd-latest" id="sd-latest" disabled>Download the latest</button> <button data-act="sd-list" id="sd-list-btn">List</button> ' +
                 '<button class="warn" data-act="sd-clear" id="sd-clear" disabled>Delete all screenshots</button> ' +
                 '<span id="sd-msg" class="hint" role="status"></span></p><ul id="sd-list" hidden></ul>' :
                     '') +
        '<h3>Restart</h3><p><button data-act="reboot">Restart the CYD</button> <span id="reboot-msg" class="hint" role="status"></span></p>';
    box.ready = () => {
        drawSystem();
        drawShots();
        if (has("sd")) fetchSd(true);
        every(5000, async () => { await refreshStatus(); drawSystem(); });
    };
};
let sdLast = "";
async function fetchSd(refresh) {
    const el = $("#sd-summary");
    try {
        if (refresh) { // the CYD reads the card on its main loop: ask, then read the result a moment later
            await fetch("/api/sd?refresh=1");
            await sleep(1500);
        }
        const s = await getJSON("/api/sd");
        const ok = s.slot && s.present;
        say(el, !s.slot ? "This board has no SD card slot." : !s.present ? "No card found (QRPickle reads FAT32 cards)."
            : `${sdSize(s.free_mb)} free of ${sdSize(s.total_mb)}${s.fat ? " (" + s.fat + ")" : ""}, ${s.files} screenshot${s.files === 1 ? "" : "s"}`);
        sdLast = s.last_ok ? s.last : "";
        $("#sd-shot").disabled = !ok;
        $("#sd-list-btn").disabled = !ok;
        $('#sd-clear').disabled = !ok || !(s.files > 0);
        $("#sd-latest").disabled = !ok || !(s.files > 0);
        return s;
    } catch (e) {
        say(el, "--");
        return null;
    }
}
const sdDownload = (name) => saveAs("/api/sd/file?name=" + encodeURIComponent(name), name);
async function sdShot() {
    const msg = $("#sd-msg"), before = sdLast;
    say(msg, "Taking a screenshot…");
    const r = await postOnly("/api/sd/screenshot").catch(() => null);
    if (!r || !r.ok) return say(msg, NO_REQUEST);
    for (let i = 0; i < 10; i++) { // the main loop takes it within a second or two
        await sleep(1000);
        const s = await fetchSd();
        if (s && s.last_ok && s.last !== before) return say(msg, `Saved ${s.last}`);
    }
    say(msg, "No new screenshot: see the CYD's title bar.");
}
// The card's file list, or nothing after saying why.
async function sdFiles(msg) {
    const r = await fetch("/api/sd/list").catch(() => null);
    if (r && r.ok) return r.json();
    say(msg, r && r.status === 503 ? CARD_BUSY : "The card couldn't be read.");
}
async function sdList() {
    const ul = $("#sd-list"), msg = $("#sd-msg");
    const d = await sdFiles(msg);
    if (!d) return;
    // Newest first; each link shows the time from the name (qrpickle-20261204T200923-v0.3.6.bmp).
    const label = (f) => {
        const m = /^qrpickle-(\d{4})(\d\d)(\d\d)T(\d\d)(\d\d)(\d\d)(-\d+)?-(.+)\.bmp$/i.exec(f);
        return m ? `${m[1]}-${m[2]}-${m[3]} ${m[4]}:${m[5]}:${m[6]}${m[7] || ""} <span class="hint">${esc(m[8])}</span>` : esc(f);
    };
    ul.innerHTML = (d.files.length ? d.files.slice().reverse().map((f) => `<li><a href="/api/sd/file?name=${encodeURIComponent(f)}" download="${esc(f)}">${label(f)}</a></li>`).join("")
        : "<li>No screenshots yet</li>") + (d.total > d.files.length ? `<li class="hint">${d.total - d.files.length} older ones are on the card</li>` : "");
    ul.hidden = false;
    say(msg, "");
}

async function sdClear() {
    const msg = $('#sd-msg');
    const first = await sdFiles(msg);
    if (!first) return;
    const n = first.total;
    if (!n) return say(msg, 'No screenshots on the card.');
    if (!confirm(`Delete all ${n} screenshots on the SD card? This can't be undone.`)) return;
    let gone = 0;
    for (;;) {  // up to 50 per call
        say(msg, `Deleting… ${gone} of ${n}`);
        const r = await postJSON('/api/sd/clear').catch(() => null);
        if (!r || !r.ok) {
            await fetchSd();
            return say(msg, !r ? NO_REQUEST : r.status === 503 ? CARD_BUSY : r.status === 409 ? 'These screenshots couldn\'t be deleted: is the card write-protected?' : 'The card couldn\'t be cleared.');
        }
        const d = await r.json();
        gone += d.deleted || 0;
        if (!(d.left > 0) || !d.deleted) break;
    }
    await fetchSd();
    $('#sd-list').hidden = true;
    await sdList();
    say(msg, `Deleted ${gone} screenshots.`);
}

// Battery (v0.4 Portable): the reading, time left, lowest and the day's totals (/api/battery).
PAGE.battery = async (box) => {
    box.innerHTML = '<h2>Battery</h2><dl class="kv" id="bat-kv"><dt>Now</dt><dd>--</dd></dl>' +
        '<p class="hint" id="bat-history-note">--</p>';
    box.ready = () => {
        drawBattery();
        every(30000, drawBattery);
    };
};
async function drawBattery() {
    let d;
    try { d = await getJSON("/api/battery"); } catch (e) { return say($("#bat-kv dd"), NO_ANSWER); }
    const clock = (ago) => new Date(Date.now() - ago * 1000).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" });
    const t = batterySummary(d, clock);
    const kvEl = $("#bat-kv");
    if (!kvEl) return;
    const historyAvailable = typeof d.history_available === "boolean" ? d.history_available : Array.isArray(d.slots_mv);
    kvEl.innerHTML = `<dt>Now</dt><dd><b>${esc(t.now)}</b></dd><dt>Time left</dt><dd>${esc(t.left)}</dd>` +
        `<dt>Lowest</dt><dd>${esc(t.lowest)} ${historyAvailable ? '<button data-act="bat-reset">Reset</button>' : ""}</dd>` +
        `<dt>Last 24 h</dt><dd>${esc(t.day)}</dd>`;
    const historyNote = $("#bat-history-note");
    if (historyNote) {
        historyNote.textContent = !d.fitted ? NO_MONITOR : historyAvailable ? 'The CYD keeps one reading every 5 minutes for 24 hours, since its last restart.' :
                                                                              'Battery history unavailable; current readings are shown when available.';
    }
}

// Credits: the long list of components lives on the website (web-installer/pages/credits.html, from THIRD_PARTY_NOTICES.md).
PAGE.credits = async (box) => {
    box.innerHTML = '<h2>Credits</h2><p>QRPickle is MIT licensed. Copyright (c) 2026 Bharath M. Palavalli (VU3GLJ).</p>' +
        `<p><a href="${SITE_BASE}credits/" target="_blank" rel="noopener noreferrer">Every component, its licence and its holder ›</a></p>`;
};

// ---- The CYD's screens (phase 2): what each shows, from /api/screen (services/web_data.cpp) ----

// The screen pages' styles (screens.css): bundled into app.js (QRP_SCREENS_CSS), added once a screen page opens.
function screensCss() {
    if ($("#scss")) return;
    document.head.insertAdjacentHTML("beforeend", typeof QRP_SCREENS_CSS === "string"
        ? `<style id="scss">${QRP_SCREENS_CSS}</style>` : '<link id="scss" rel="stylesheet" href="screens.css">');
}
// A screen page's data: 202 while the CYD builds it (a moment), then JSON. The last try takes an older one (the CYD
// doesn't build while a download needs its memory).
async function screen(id) {
    screensCss();
    for (let i = 0; i < 15; i++) {
        const r = await fetch(`/api/screen?id=${id}${i === 14 ? "&old=1" : ""}`, { cache: "no-store" });
        if (r.status === 202) { await sleep(400); continue; }
        if (!r.ok) throw new Error("HTTP " + r.status);
        return r.json();
    }
    throw new Error("no answer yet");
}
const units = async () => S.cfg || loadCfg();
const hm = (utc) => (utc ? new Date(utc * 1000).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" }) : "--");
const dayHm = (utc) => (utc ? new Date(utc * 1000).toLocaleString([], { weekday: "short", hour: "2-digit", minute: "2-digit" }) : "--");
const sinceUtc = (utc) => (utc ? ago(Math.max(0, Date.now() / 1000 - utc)) : "never");
const COMPASS = ["N", "NE", "E", "SE", "S", "SW", "W", "NW"];
const compass = (deg) => COMPASS[Math.round(((deg % 360) + 360) % 360 / 45) % 8];
// Tabs like the CYD's (Weather, Band conditions): the choice stays while the page refreshes.
function tabs(page, names, panes) {
    const cur = (S.tab && S.tab[page]) || 0;
    return '<div class="tabs" role="tablist">' + names.map((n, i) =>
        `<button type="button" role="tab" data-act="tab" data-page="${page}" data-i="${i}" aria-selected="${i === cur}"${i === cur ? ' class="on"' : ""}>${esc(n)}</button>`).join("") +
        "</div>" + panes.map((p, i) => `<section${i === cur ? "" : " hidden"}>${p}</section>`).join("");
}
function pickTab(el) {
    const i = Number(el.dataset.i), bar = el.parentNode;
    (S.tab = S.tab || {})[el.dataset.page] = i;
    $$("button", bar).forEach((b, k) => { b.classList.toggle("on", k === i); b.setAttribute("aria-selected", String(k === i)); });
    for (let sec = bar.nextElementSibling, k = 0; sec && sec.tagName === "SECTION"; sec = sec.nextElementSibling, k++) sec.hidden = k !== i;
}
// A screen page's tables in a box that scrolls sideways on a phone (screens.css .wide).
const wide = (html) => html.replace(/<table>/g, '<div class="wide"><table>').replace(/<\/table>/g, "</table></div>");
// A data page: draws d, asks again every `ms` while shown.
async function dataPage(box, id, ms, draw) {
    const u = await units();
    let d = await screen(id);
    box.innerHTML = wide(draw(d, u));
    box.ready = () => every(ms, async () => {
        try {
            d = await screen(id);
            box.innerHTML = wide(draw(d, u));
        } catch (e) { /* the next tick asks again */ }
    });
    return () => d;
}

const SRC = { dx: "DX", pota: "POTA", sota: "SOTA", ha: "HamAlert" };
const DX_STATE = ["not connected", "dialling", "connecting", "logging in", "connected"];
PAGE.spots = async (box) => {
    const f = S.spotF || (S.spotF = { off: {}, band: "", mode: "" });
    const draw = (d, u) => {
        const kept = d.rows.filter((r) => keepSpot(r, f));
        const opt = (vals, cur, all) => `<option value="">${all}</option>` +
            vals.map((v) => `<option${v === cur ? " selected" : ""}>${esc(v)}</option>`).join("");
        const pota = d.pota.at < 0 ? "not downloaded yet" : d.pota.failed ? "the last download failed" : "updated " + ago(d.pota.at);
        return '<h2>Spots</h2><div class="filters">Show: ' + Object.entries(SRC).map(([k, l]) => `<label><input type="checkbox" data-src="${k}"${f.off[k] ? '' : ' checked'}> ${l}</label>`).join(' ') +
            ` <select data-sf="band" aria-label="Band">${opt(spotChoices(d.rows, 9), f.band, 'All bands')}</select>` +
            ` <select data-sf="mode" aria-label="Mode">${opt(spotChoices(d.rows, 4), f.mode, 'All modes')}</select></div>` +
            (kept.length ? '<table><tr><th>UTC</th><th>Call</th><th class="r">kHz</th><th>Mode</th><th>Where / ref</th><th>Spotter</th><th class="r">Dist.</th><th></th></tr>' +
                     kept.map((r) => `<tr><td>${esc(r[1])}</td><td><a class="n" href="${qrzUrl(r[2])}" target="_blank" rel="noopener">${esc(r[2])}</a></td>` +
                                  `<td class="r">${Number(r[3]).toFixed(1)}</td><td>${esc(r[4])}</td><td class="w">${esc([r[5], r[6]].filter(Boolean).join(' · '))}</td><td>${esc(r[7])}</td>` +
                                  `<td class="r">${r[8] >= 0 ? fmtUnit('dist', r[8], u.unit_dist) : ''}</td><td><span class="src">${SRC[r[0]] || ''}</span></td></tr>`)
                         .join('') +
                     '</table>' :
                           `<p class="m">${d.rows.length ? 'No spot matches these filters.' : 'No spots yet.'}</p>`) +
            `<p class="hint">Newest first${d.more ? ' (the oldest are left out here)' : ''}. A call opens QRZ.com in a new tab.</p>` +
            `<p class="hint">DX Cluster ${DX_STATE[d.dx] || ''} · POTA ${pota} · SOTA cluster ${d.sota ? 'connected' : 'not connected'} · ` +
            `HamAlert ${d.ha ? 'connected' : 'not connected'}. While this page is open the CYD keeps the DX Cluster connected and ` +
            'downloads POTA every 2 minutes; SOTA spots come from its xOTA screen. This page asks again every 30 s.</p>';
    };
    const again = await dataPage(box, "spots", 30000, draw);
    box.onchange = async (e) => {
        const t = e.target;
        if (t.dataset.src) f.off[t.dataset.src] = !t.checked;
        else if (t.dataset.sf) f[t.dataset.sf] = t.value;
        else return;
        box.innerHTML = wide(draw(again(), await units()));
    };
};

// Weather, Local: the BME280, values worked out from it, and its last 12 h kept on the CYD (owner 2026-12-21).
// A line chart over 12 h: vals (and a dashed second line) by seconds ago; null leaves a gap.
function wxChart(rows, val, val2, label) {
    const pts = rows.filter(Boolean), all = pts.map(val).concat(val2 ? pts.map(val2) : []).filter(Number.isFinite);
    if (pts.length < 2 || !all.length) return '<p class="m">Not enough readings yet (one every 15 minutes).</p>';
    const lo = Math.min(...all), hi = Math.max(...all), pad = (hi - lo) * 0.12 || 1, span = 43200;
    const y = (v) => (100 - ((v - lo + pad) / (hi - lo + 2 * pad)) * 100).toFixed(1);
    const x = (r) => ((1 - Math.min(r.ago, span) / span) * 1000).toFixed(1);
    const path = (f) => rows.reduce((acc, r) => {  // a new piece after each gap
        if (!r || !Number.isFinite(f(r))) return acc.concat([[]]);
        acc[acc.length - 1].push(`${x(r)},${y(f(r))}`);
        return acc;
    }, [[]]).filter((s) => s.length > 1).map((s) => `<polyline points="${s.join(" ")}"/>`).join("");
    const now = Date.now();
    const ticks = [12, 9, 6, 3].map((hrs) => {
        const at = new Date(now - hrs * 3600e3);
        return `<text x="${(1 - hrs / 12) * 100}%" y="108" text-anchor="${hrs === 12 ? "start" : "middle"}">` +
            `${String(at.getHours()).padStart(2, "0")}:${String(at.getMinutes()).padStart(2, "0")}</text>`;
    }).join("") + '<text x="100%" y="108" text-anchor="end">now</text>';
    return '<svg class="line" role="img" aria-label="last 12 hours"><svg viewBox="0 0 1000 100" preserveAspectRatio="none" width="100%" height="94">' +
        `<line class="grid" x1="0" x2="1000" y1="${y(hi)}" y2="${y(hi)}"/><line class="grid" x1="0" x2="1000" y1="${y(lo)}" y2="${y(lo)}"/>` +
        [250, 500, 750].map((v) => `<line class="grid" x1="${v}" x2="${v}" y1="0" y2="100"/>`).join("") +
        (val2 ? `<g class="v2">${path(val2)}</g>` : "") + `<g class="v">${path(val)}</g></svg>` +
        `<text x="2" y="${Math.max(11, y(hi) * 0.94 - 2)}">${esc(label(hi))}</text>${hi === lo ? "" : `<text x="2" y="${y(lo) * 0.94 - 4}">${esc(label(lo))}</text>`}${ticks}</svg>`;
}
function localWeather(d, l, u) {
    const F = Number(u.unit_temp) === 1, IN = Number(u.unit_pres) === 1;
    const tv = (c) => (F ? c * 9 / 5 + 32 : c), pv = (h) => (IN ? h * 0.02953 : h);
    const tt = (c) => `${tv(c).toFixed(1)} ${F ? "°F" : "°C"}`, dt = (c) => `${(F ? c * 9 / 5 : c).toFixed(1)} ${F ? "°F" : "°C"}`;
    const pt = (h) => `${pv(h).toFixed(IN ? 2 : 1)} ${IN ? "inHg" : "hPa"}`;
    const alt = d.alt != null ? d.alt : null, td = dewPoint(l.t, l.h), rows = histRows(d.hist, d.hist_age);
    const c = td == null ? null : condensation(l.t, td);
    const cond = !c ? "--" : c.level === "likely" ? `<span class="warn">${dt(c.margin)}: condensation likely on cold gear</span>` :
        c.level === "close" ? `<span class="warn">${dt(c.margin)}: close, watch gear brought in from the cold</span>` :
        `${dt(c.margin)} above the dew point: dry`;
    const day = pressureChange(rows, alt), ok = rows.filter(Boolean), temps = ok.map((r) => r.t);
    const dewOf = (r) => { const v = dewPoint(r.t, r.h); return v == null ? NaN : tv(v); };
    const tChart = wxChart(rows, (r) => tv(r.t), dewOf, (v) => `${v.toFixed(1)} ${F ? "°F" : "°C"}`);
    const hChart = wxChart(rows, (r) => r.h, null, (v) => `${Math.round(v)} %`);
    const pChart = wxChart(rows, (r) => pv(seaLevel(r.p, alt, r.t)), null, (v) => `${v.toFixed(IN ? 2 : 1)} ${IN ? "inHg" : "hPa"}`);
    const pres = alt != null ? `${pt(seaLevel(l.p, alt, l.t))} at sea level <span class="hint">(${pt(l.p)} here)</span>` : pt(l.p);
    return `<p class="big">${tt(l.t)}</p><div class="wx-grid">` +
        kv([["Humidity", `${Math.round(l.h)} %`], ["Dew point", td == null ? "--" : tt(td)], ["Feels like", tt(feelsLike(l.t, l.h))],
            ["Condensation", cond]]) +
        kv([["Pressure", pres], ["Last 12 h", day ? `${day.change >= 0 ? "+" : "−"}${pt(Math.abs(day.change))}, ${day.trend}` :
            '<span class="hint">after 12 h of readings</span>'], alt != null ? ["Altitude", `${Math.round(alt)} m`] : null,
            temps.length > 1 ? ["Since " + (ok[0].ago >= 11 * 3600 ? "12 h ago" : "restart"),
                `${tt(Math.min(...temps))} to ${tt(Math.max(...temps))}`] : null]) + "</div>" +
        `<div class="chart"><h3>Temperature <small>and dew point (dashed), last 12 h</small></h3>${tChart}</div>` +
        `<div class="chart"><h3>Humidity <small>last 12 h</small></h3>${hChart}</div>` +
        `<div class="chart"><h3>Pressure <small>${alt != null ? "at sea level, " : ""}last 12 h; ` +
        `the twice-daily swing is normal near the equator</small></h3>${pChart}</div>` +
        '<p class="hint">One reading every 15 minutes, kept on the CYD since its last restart. The BME280 is in the shack, not outdoors.</p>';
}
PAGE.weather = async (box) => {
    await dataPage(box, "weather", 60000, (d, u) => {
        const t = (v) => fmtUnit("temp", v, u.unit_temp), p = (v) => fmtUnit("pres", v, u.unit_pres);
        const w = (v) => fmtUnit("wind", v, u.unit_wind);
        const l = d.local, n = d.now;
        const local = l ? localWeather(d, l, u) : '<p class="m">No BME280 sensor answered at start.</p>';
        const online = n ? `<p class="big">${t(n.t)}</p>` + kv([["Sky", esc(n.d)], ["Humidity", `${n.h} %`], ["Pressure", p(n.p)],
            ["Wind", `${w(n.ws)} from ${compass(n.wd)}`], ["Clouds", `${n.cl} %`], ["Sunrise / sunset", `${hm(n.rise)} / ${hm(n.set)}`],
            n.loc ? ["Place", esc(n.loc)] : null, ["Report", sinceUtc(n.at)]]) : '<p class="m">No weather report yet.</p>';
        const fc = d.fc.length ? '<table><tr><th>When</th><th class="r">Temp.</th><th class="r">Rain</th><th class="r">Wind</th></tr>' +
            d.fc.map((b) => `<tr><td>${dayHm(b[0])}</td><td class="r">${t(b[1])}</td><td class="r">${b[2]} %</td><td class="r">${w(b[3])}</td></tr>`).join("") +
            "</table>" : '<p class="m">No forecast yet.</p>';
        const near = d.near.length ? '<table><tr><th>Station</th><th class="r">Dist.</th><th class="r">Temp.</th><th class="r">Humidity</th><th class="r">Pressure</th><th class="r">Wind</th><th class="r">Heard</th></tr>' +
            d.near.map((s) => `<tr><td>${esc(s[0])}</td><td class="r">${fmtUnit("dist", s[1], u.unit_dist)}</td><td class="r">${t(s[3])}</td>` +
                `<td class="r">${s[4] == null ? "--" : s[4] + " %"}</td><td class="r">${p(s[5])}</td><td class="r">${s[6] == null ? "--" : w(s[6]) + " " + compass(s[7])}</td>` +
                `<td class="r">${ago(s[2])}</td></tr>`).join("") + "</table>" : '<p class="m">No APRS weather station heard yet (APRS must be on).</p>';
        return "<h2>Weather</h2>" + tabs("weather", ["Local", "Online", "Forecast", "Nearby"], [local, online, fc, near]) +
            `<p class="hint">${esc(d.src)}. Times are this browser's.</p>`;
    });
};

PAGE.bands = async (box) => {
    await dataPage(box, "bands", 60000, (d) => {
        const r = (n) => { const x = rating(n); return led(x.led, x.text); };
        const bands = '<table><tr><th>Band</th><th>Day</th><th>Night</th></tr>' +
            d.bands.map((b) => `<tr><td>${esc(b[0])}</td><td>${r(b[1])}</td><td>${r(b[2])}</td></tr>`).join("") + "</table>" +
            (d.next_sun ? `<p class="hint">Next ${d.rising ? "sunrise" : "sunset"} at the station: ${hm(d.next_sun)}.</p>` : "");
        const s = d.solar;
        const solar = s ? kv([["Solar flux", s.sfi], ["Sunspots", s.ssn], ["A / K index", `${s.a} / ${s.k}`], ["X-ray", esc(s.xray || "--")],
            ["Geomagnetic field", esc(s.geomag || "--")], ["Noise", esc(s.noise || "--")], ["MUF", esc(s.muf || "--")],
            ["Solar wind", s.wind == null ? "--" : `${s.wind} km/s`], ["Bz", s.bz == null ? "--" : `${s.bz} nT`], ["Aurora", s.aurora]])
            : '<p class="m">No solar data yet.</p>';
        const vhf = s && s.vhf.length ? '<table><tr><th>Path</th><th>Now</th></tr>' + s.vhf.map((v) => `<tr><td>${esc(v[0])}</td><td>${esc(v[1])}</td></tr>`).join("") +
            '</table><p class="hint">HAMQSL covers Europe and North America only.</p>' : '<p class="m">No VHF conditions in the data.</p>';
        return "<h2>Band conditions</h2>" + (d.storm ? `<p class="warn">${led("warn", "Geomagnetic storm or flare: the CYD checks every hour.")}</p>` : "") +
            tabs("bands", ["Bands", "Solar", "VHF"], [bands, solar, vhf]) +
            `<p class="hint">${d.own ? "Your own solar data source" : "HAMQSL.com (N0NBH)"}, updated ${sinceUtc(d.at)}${d.failed ? `; the last download failed ${sinceUtc(d.failed)}` : ""}.</p>`;
    });
};

PAGE.psk = async (box) => {
    if (!has("psk")) {
        box.innerHTML = '<h2>PSK</h2><p class="m">This edition has no PSKReporter screen.</p>';
        return;
    }
    S.pskBy = S.pskBy || "new";
    let cur;
    const draw = (d, u) => {
        cur = d;
        const head = d.has ? `<p><b>Heard you (60 min):</b> ${d.n}${d.capped ? "+" : ""} reports, ${d.countries} countries.</p>` : "";
        const rows = pskSorted(d.rows, S.pskBy);
        const state = d.refused ? "PSKReporter asked the CYD to wait." : d.failed ? "The last download failed." : d.fetching ? "Downloading…" : "";
        return "<h2>PSK</h2>" + head + `<p class="row">Sort: <select data-psk aria-label="Sort">` +
            [["new", "newest"], ["near", "closest"], ["far", "farthest"]].map(([v, l]) => `<option value="${v}"${v === S.pskBy ? " selected" : ""}>${l}</option>`).join("") + "</select></p>" +
            (rows.length ? '<table><tr><th>Call</th><th>Band</th><th>Mode</th><th class="r">SNR</th><th class="r">Dist.</th><th class="r">Heard</th></tr>' +
                rows.map((r) => `<tr><td class="n">${esc(r[0])}</td><td>${esc(r[1])}</td><td>${esc(r[2])}</td><td class="r">${r[3] == null ? "" : r[3]}</td>` +
                    `<td class="r">${fmtUnit("dist", r[4], u.unit_dist)}</td><td class="r">${sinceUtc(r[5])}</td></tr>`).join("") + "</table>"
                : `<p class="m">${d.has ? "Nobody reported hearing you in the last hour." : "No reports yet."}</p>`) +
            `<p class="hint">${esc(state)} Only your callsign is sent to PSKReporter, at most every 5 minutes${d.next ? `; next in ${Math.ceil(d.next / 60)} min` : ""}.</p>`;
    };
    await dataPage(box, "psk", 60000, draw);
    box.onchange = async (e) => {
        if (e.target.dataset.psk === undefined) return;
        S.pskBy = e.target.value;
        box.innerHTML = wide(draw(cur, await units()));
    };
};

PAGE.sats = async (box) => {
    await dataPage(box, "sats", 60000, (d) => {
        const passes = d.passes.length ? '<table><tr><th>Satellite</th><th>Rises</th><th class="r">Highest</th><th class="r">Lasts</th><th>Rises in / sets in</th></tr>' +
            d.passes.map((p) => `<tr><td class="n">${esc(p[0])}</td><td>${dayHm(p[1])}</td><td class="r">${p[4]}°</td>` +
                `<td class="r">${Math.round((p[3] - p[1]) / 60)} min</td><td>${compass(p[5])} / ${compass(p[6])}</td></tr>`).join("") + "</table>"
            : `<p class="m">${d.computing ? "Working out the passes…" : d.feed ? "No pass in the next 24 hours." : "No satellite data yet."}</p>`;
        const ev = d.events.length ? "<h3>Events</h3><table><tr><th>When</th><th>What</th><th>Frequency</th></tr>" +
            d.events.map((e) => `<tr><td>${dayHm(e[1])}</td><td class="w">${e[0] === 1 ? "SSTV" : "ARISS contact"}: ${esc(e[3])}<div class="hint">${esc(e[4])}${e[7] ? " · above the horizon here" : ""}</div></td>` +
                `<td>${e[5] ? (e[5] / 1e6).toFixed(3) + " MHz" : ""} ${esc(e[6])}</td></tr>`).join("") + "</table>" : "";
        return "<h2>Satellites</h2>" + passes + ev +
            `<p class="hint">Passes for the next 24 hours from your station's position, worked out ${sinceUtc(d.passes_at)}; feed ${sinceUtc(d.at)}${d.failed ? `, the last download failed ${sinceUtc(d.failed)}` : ""}. Times are this browser's.</p>`;
    });
};

// APRS: tabs Radar | Stations | Messages (where the edition has them); a station marked in one tab stays marked in the others.
PAGE.aprs = async (box) => {
    const msgs = has("aprs_msg");
    const radar = (st, u) => {
        const R = 100, far = Math.max(1, ...st.map((s) => s[2]));
        const step = [1, 2.5, 5].map((m) => m * 10 ** Math.floor(Math.log10(far))).concat(10 ** Math.ceil(Math.log10(far))).find((v) => v >= far);
        const pts = st.map((s) => { const [x, y] = radarXY(s[2], s[3], step, R); return { id: s[0], x, y }; });
        const shown = new Set(radarLabels(pts, S.aprsSel, 10));
        const dots = pts.map((p) => {
            const on = p.id === S.aprsSel;
            return `<g data-call="${esc(p.id)}" class="st${on ? " on" : ""}"><circle class="hit" cx="${p.x.toFixed(1)}" cy="${p.y.toFixed(1)}" r="7"/><circle cx="${p.x.toFixed(1)}" cy="${p.y.toFixed(1)}" r="${on ? 4.5 : 3}"/>` +
                (shown.has(p.id) ? `<text x="${(p.x + 5).toFixed(1)}" y="${(p.y + 2.5).toFixed(1)}">${esc(p.id)}</text>` : "") + "</g>";
        }).join("");
        return `<svg class="radar" viewBox="-115 -115 230 230" role="img" aria-label="Stations by distance and bearing">` +
            '<circle r="100"/><circle r="66.7"/><circle r="33.3"/><line x1="-100" x2="100"/><line y1="-100" y2="100"/>' +
            `<text x="3" y="-103">N</text><text x="60" y="-4">${fmtUnit("dist", step, u.unit_dist)}</text><circle class="me" r="2.5"/>${dots}</svg>`;
    };
    const list = (st, u) => st.length ? `<div class="aprs-list"><table><tr>${[['Station', ''], ['Dist.', ' r'], ['Heard', ' r']].map(([h, c]) => `<th class="${c.trim()}">${h}</th>`).join('')}</tr>` +
        st.map((s) => `<tr data-call="${esc(s[0])}"${s[0] === S.aprsSel ? ' class="sel"' : ''}><td class="n">${s[7] ? '* ' : ''}${esc(s[0])}` +
            `<div class="hint">${esc([s[1], s[4], s[5]].filter(Boolean).join(' · '))}</div></td><td class="r">${fmtUnit('dist', s[2], u.unit_dist)}</td>` +
            `<td class="r">${ago(s[6])}</td></tr>`).join('') + '</table></div>' : '<p class="m">No station heard yet.</p>';
    // The selected station: one line under the radar and under the list.
    const info = (st, u) => {
        const s = st.find((r) => r[0] === S.aprsSel);
        if (!s) return '<p class="hint">Tap a station to see its details.</p>';
        return `<p class="hint"><b class="n">${esc(s[0])}</b> ${esc([s[1], fmtUnit('dist', s[2], u.unit_dist) + ' ' + compass(s[3]), 'heard ' + ago(s[6]) + ' ago', s[4], s[5]].filter(Boolean).join(' · '))} ` +
            `<a href="${qrzUrl(s[0])}" target="_blank" rel="noopener">QRZ</a>${msgs ? ` <a href="#" data-msg="${esc(s[0])}">Message</a>` : ''}</p>`;
    };
    const names = ['Radar', 'Stations', 'Messages'];
    const panes = ['<div id="aprs-radar"></div><div class="aprs-d"></div>', '<div id="aprs-list"></div><div class="aprs-d"></div><p class="hint" id="aprs-conn"></p>'];
    if (msgs) panes.push('<div id="aprs-inbox" class="inbox m">Loading…</div>' +
        '<p class="row"><select id="aprs-quick" aria-label="Quick target"><option value="">Custom</option>' +
        '<option value="APSPOT">POTA (APSPOT)</option><option value="SOTA">SOTA</option><option value="SMSGTE">SMS gateway (SMSGTE)</option></select>' +
        '<input type="text" id="aprs-to" maxlength="9" placeholder="To, e.g. VU3GLJ-7" aria-label="To"></p>' +
        '<p class="row"><input type="text" id="aprs-text" maxlength="63" placeholder="Your message or spot" aria-label="Message"> <button class="main" data-act="aprs-send">Send</button></p>' +
        '<p id="aprs-status" class="m" role="status"></p>');
    else names.pop();
    box.innerHTML = '<h2>APRS</h2>' + tabs('aprs', names, panes) + '<p class="hint"><a href="#/settings/services/APRS">APRS settings ›</a></p>';
    const u = await units();
    let d = await screen("aprs");
    const label = (i, t) => { const b = $$(".tabs button", box)[i]; if (b) b.textContent = t; };
    const paint = () => {
        const st = d.st;
        $("#aprs-radar", box).innerHTML = radar(st, u);
        $("#aprs-list", box).innerHTML = wide(list(st, u));
        $$(".aprs-d", box).forEach((el) => { el.innerHTML = info(st, u); });
        $("#aprs-conn", box).textContent = `${d.on ? "Connected to APRS-IS." : "Not connected to APRS-IS."}${st.some((s) => s[7]) ? " * on your watch list." : ""}`;
        label(1, `Stations (${st.length})`);
    };
    paint();
    box.onclick = (e) => {
        const m = e.target.closest("[data-msg]");
        if (m) {
            e.preventDefault();
            $("#aprs-to").value = m.dataset.msg;
            pickTab($$(".tabs button", box)[2]);
            return;
        }
        const g = e.target.closest("[data-call]");
        if (!g) return;
        S.aprsSel = S.aprsSel === g.dataset.call ? "" : g.dataset.call;
        paint();
    };
    box.ready = () => {
        every(10000, async () => { try { d = await screen("aprs"); paint(); } catch (e) { /* next tick */ } });
        if (!msgs) return;
        $("#aprs-quick").onchange = (e) => { $("#aprs-to").value = e.target.value; };
        aprsInbox();
        every(5000, aprsInbox);
    };
};

async function aprsInbox() {
    try {
        const d = await getJSON("/api/aprs/messages");
        const box = $("#aprs-inbox");
        if (!box) return;  // left the APRS page while asking
        const b = $$(".tabs button", box.parentNode.parentNode)[2];
        if (b) b.textContent = `Messages (${d.length})`;
        box.innerHTML = d.length ? d.map((m) => `<div><b class="n">${esc(m.from)}</b>: ${esc(m.text)}</div>`).join("") : "Empty: listening for messages…";
    } catch (e) { /* the next tick asks again */ }
}
async function aprsSend() {
    const to = $("#aprs-to").value.trim(), text = $("#aprs-text").value.trim(), st = $("#aprs-status");
    if (!to || !text) return say(st, "Both the callsign and the message are needed.");
    say(st, `Sending to ${to}…`);
    try {
        const d = await (await postJSON("/api/aprs/send", { target: to, message: text })).json();
        if (d.status === "success") {
            say(st, `Queued for ${to}: ${text}`);
            $("#aprs-text").value = "";
        } else say(st, "Not sent: " + (d.error || "the CYD refused it."));
    } catch (e) {
        say(st, NO_ANSWER);
    }
}

// ---- Buttons (data-act) ----

const ACT = {
    'shot-take': () => takeShot(),
    'shot-save': () => saveShot(),
    'shot-close': () => toggleShot(false),
    'gps-copy': async (b) => {
        const status = await tryJSON("/api/status");
        const g = status && status.gps;
        const msg = b.parentElement.querySelector('[role=status]') || b.parentElement.parentElement.querySelector('[role=status]');
        if (!gpsQuality(g).usable) return say(msg, "No fresh usable GPS position to copy.");
        const lat = Number(g.lat), lon = Number(g.lon), grid = g.grid;
        if (!Number.isFinite(lat) || !Number.isFinite(lon) || !/^[A-R]{2}[0-9]{2}[a-x]{2}$/i.test(grid || ""))
            return say(msg, "The current GPS position is invalid.");
        S.form.lat = lat;
        S.form.lon = lon;
        S.form.grid = grid;
        S.form.latlon_set = true;
        S.form.position_source = 1;
        for (const k of ["lat", "lon", "grid", "position_source"]) syncTwins(k);
        gridWarn();
        say(msg, S.editing ? "Copied once to the profile's manual position. Save the profile to keep it."
                           : "Copied once to the manual position. Save settings to keep it; GPS will no longer move this position.");
    },
    reload: () => location.reload(),
    save: (b) => save(b.parentElement.querySelector('[role=status]')),
    'stop-edit': () => {
        if (!unsaved() || confirm(LEAVE)) {
            stopEditing();
            S.page = "";
            show();
        }
    },
    peek: (b) => {
        const i = b.previousElementSibling;
        i.type = i.type === "password" ? "text" : "password";
    },
    clear: (b) => {
        S.clears[b.dataset.k] = true;
        delete S.secrets[b.dataset.k];
        for (const i of $$(`input[data-key="${b.dataset.k}"]`)) {
            i.value = "";
            i.placeholder = secretHint(b.dataset.k);
        }
    },
    'wifi-move': (b) => {
        const i = Number(b.dataset.i), j = i + Number(b.dataset.d), r = S.form.wifi_list;
        if (j < 0 || j >= r.length) return;
        [r[i], r[j]] = [r[j], r[i]];
        redrawWidget("wifi_list");
    },
    'wifi-del': (b) => {
        S.form.wifi_list.splice(Number(b.dataset.i), 1);
        redrawWidget("wifi_list");
    },
    'wifi-add': () => {
        if (S.form.wifi_list.length < 5) S.form.wifi_list.push({ssid: "", password: "", set: false});
        redrawWidget("wifi_list");
    },
    'cyc-move': (b) => {
        const li = b.closest("li"), ol = li.parentElement, up = b.dataset.d === "-1";
        // Past the next shown entry: entries this edition doesn't have stay hidden in between.
        const step = (el) => { do el = up ? el.previousElementSibling : el.nextElementSibling; while (el && el.hidden); return el; };
        const other = step(li);
        if (other) ol.insertBefore(li, up ? other : other.nextElementSibling);
        readCycle(ol.closest("[data-key]"));
    },
    'logo-up': async (b) => {
        const side = b.dataset.side;
        if (!S.logos[side]) return;
        try {
            await postLogo(side, S.logos[side]);
            alert("Logo saved. It shows from the next restart.");
        } catch (e) { alert("Logo not saved: " + e.message); }
        refreshLogos();
    },
    'logo-del': async (b) => {
        if (!confirm(`Use the built-in ${b.dataset.side} logo again?`)) return;
        await postOnly(`/api/logos/delete?side=${b.dataset.side}`);
        refreshLogos();
    },
    'splash-preview': async (b) => {
        b.disabled = true;
        await postSay($("#splash-msg"), "/api/splash/preview", "Showing on the CYD for 10 seconds.", "A preview is already showing.");
        setTimeout(() => { b.disabled = false; say($("#splash-msg"), ""); }, 10000);
    },
    'prof-apply': async (b) => {
        if (!confirm(`Apply profile "${b.dataset.n}" to the CYD now?`)) return;
        const res = await postOnly(`/api/profiles/load?name=${encodeURIComponent(b.dataset.n)}`);
        alert(res.ok ? "Profile applied. If it has another WiFi network, the CYD restarts to join it." : "The profile could not be applied.");
        S.cfg = null;
        show();
    },
    'prof-edit': (b) => editProfile(b.dataset.n),
    'prof-del': async (b) => {
        if (!confirm(`Delete profile "${b.dataset.n}"?`)) return;
        const res = await postOnly(`/api/profiles/delete?name=${encodeURIComponent(b.dataset.n)}`);
        if (!res.ok) alert("The profile could not be deleted.");
        show();
    },
    'prof-save': async () => {
        const name = $("#prof-name").value.trim(), msg = $("#prof-msg");
        if (!PROFILE_NAME_RE.test(name)) return say(msg, "Name: 1-24 letters, digits, - or _ (no spaces).");
        startForm(await loadCfg()); // the CYD's settings; blank secrets take the CYD's own
        const res = await postProfile(name, payload(true)).catch(() => null);
        if (!res || !res.ok) return say(msg, (res && (await profileFullText(res))) || "The CYD refused the profile.");
        await show();
        say($("#prof-msg"), `Profile "${name}" saved.`);
    },
    backup: downloadBackup,
    restore: () => $('#restore-file').click(),
    upload: runUpload,
    'cloud-check': () => {
        say($("#cloud"), "Asking…");
        cloudCheck(true);
    },
    'cloud-flash': async (b) => {
        if (!confirm("Install the new firmware from the internet now? The CYD stops its other work while it downloads, then restarts.")) return;
        b.hidden = true;
        say($("#cloud"), "Downloading and installing: don't switch the CYD off.");
        const res = await postOnly("/api/cloud_ota/flash").catch(() => null);
        if (!res || !res.ok) {
            b.hidden = false;
            return say($("#cloud"), "The CYD didn't start the update" + (res ? ` (${res.status}${res.statusText ? " " + res.statusText : ""}).` : ": it didn't answer."));
        }
        const now = await restartedStatus(240000);
        say($("#cloud"), now ? runsText(now) : COME_BACK);
    },
    'sd-shot': sdShot,
    'sd-list': sdList,
    'sd-clear': sdClear,
    'sd-latest': async () => {
        if (sdLast) return sdDownload(sdLast);
        const d = await sdFiles();
        if (d && d.files.length) sdDownload(d.files[d.files.length - 1]);
        else say($("#sd-msg"), "No screenshot found.");
    },
    reboot: async () => {
        if (!confirm("Restart the CYD now?")) return;
        await postOnly("/api/system/reboot").catch(() => null);
        say($("#reboot-msg"), "Restarting…");
        say($("#reboot-msg"), (await waitForDevice()) ? "The CYD is back." : "The CYD hasn't come back yet.");
    },
    'aprs-send': aprsSend,
    tab: pickTab,
    'bat-reset': async () => {
        await postOnly("/api/battery/reset_lowest").catch(() => null);
        drawBattery();
    },
    focus: (b) => {
        history.replaceState(null, "", `#/settings/${b.dataset.k}`);
        focusSetting(b.dataset.k);
    },
};

// ---- Start ----

document.addEventListener("click", (e) => {
    const b = e.target.closest("[data-act]");
    if (b && ACT[b.dataset.act]) {
        e.preventDefault();
        return ACT[b.dataset.act](b);
    }
    const row = e.target.closest("tr[data-href]");
    if (row && !e.target.closest("a")) location.hash = row.dataset.href;
    if (!$("#menu").hidden && !e.target.closest("#menu, #ham")) toggleMenu(false);
    if (!$('#shot-panel').hidden && !e.target.closest('#shot-panel, #shot-open')) toggleShot(false);
    if (!e.target.closest("#find")) closeSearch();
});
document.addEventListener("input", onEdit);
document.addEventListener("change", onEdit);
document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') {
        toggleMenu(false);
        closeSearch();
        toggleShot(false);
    }
});
$("#ham").addEventListener("click", () => toggleMenu());
$('#shot-open').addEventListener('click', () => toggleShot());
$("#theme").addEventListener("click", () => {
    const t = theme() === "dark" ? "light" : "dark";
    document.documentElement.dataset.theme = t;
    store.set("qrp.theme", t);
    drawTheme();
});
$("#find-open").addEventListener("click", () => { $("#find").classList.add("open"); $("#q").focus(); });
$("#q").addEventListener("input", (e) => drawHits(e.target.value));
$("#q").addEventListener("keydown", (e) => {
    const links = $$("#hits a");
    let i = links.findIndex((a) => a.classList.contains("on"));
    if (e.key === "Enter" && links[i]) { location.hash = links[i].getAttribute("href"); closeSearch(); }
    if (e.key === "ArrowDown" || e.key === "ArrowUp") {
        e.preventDefault();
        if (links[i]) links[i].classList.remove("on");
        i = (i + (e.key === "ArrowDown" ? 1 : links.length - 1)) % Math.max(links.length, 1);
        if (links[i]) links[i].classList.add("on");
    }
});
window.addEventListener("hashchange", show);
window.addEventListener("beforeunload", (e) => { if (unsaved()) e.preventDefault(); });
drawTheme();
refreshStatus().then(show);
setInterval(() => { if (!document.hidden && S.page !== "dashboard" && S.page !== "system") refreshStatus(); }, 30000);
