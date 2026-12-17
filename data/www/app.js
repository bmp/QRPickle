// QRPickle web console v0.4 (console phase 1, spec docs/private/specs/2026-12-10-v0.4-web-console-design.md).
// One page with hash routes (core.js route()). The settings' labels, groups, help and controls come from
// docs/settings.toml, the menu and credits from docs/features.toml and THIRD_PARTY_NOTICES.md: scripts/gen_console.py
// builds QRP_CONSOLE and scripts/gzip_data.py bundles it (and boards.json as QRP_BOARDS) with busy_retry.js, logo.js,
// board_report.js, core.js and this file into the staged app.js. Nothing of v0.3.9's console is lost:
// test/js/parity_test.mjs. Every request goes through busy_retry.js (the CYD answers 503 while it downloads).
"use strict";

const $ = (sel, el = document) => el.querySelector(sel);
const $$ = (sel, el = document) => [...el.querySelectorAll(sel)];
const C = (typeof QRP_CONSOLE !== "undefined" && QRP_CONSOLE) || { groups: [], settings: [], panels: [], menu: [],
    credits: {}, editions: [], option_names: {}, profiles_max: 6 };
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
    const [st, cfg, sd] = await Promise.all([getJSON("/api/status"), S.cfg ? S.cfg : loadCfg(), has("sd") ? getJSON("/api/sd").catch(() => null) : null]);
    S.status = st;
    S.sd = sd;
    if (!S.board) S.board = await getJSON("/api/board").catch(() => null);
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
    if (!S.cycle) S.cycle = await getJSON("/api/cycle_list").catch(() => []);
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
const BOARD_DECISIONS = { detected: "Detected from the screen", chosen: "Your choice", anyway: "Your choice (kept despite the warning)",
    mismatch: "Your choice (the screen disagrees)", upgrade: "Kept from v0.3.1 (confirm on the CYD)",
    ambiguous: "Not sure: several boards possible", unknown: "Not recognised" };
const boardStatus = (s) => (s === "tested" ? "Tested" : s === "reported" ? "Reported working" : "Untested");
const PANEL = {
    logos: () => '<div class="logos">' + ["left", "right"].map((side) => `<div><div>${side === "left" ? "Left" : "Right"}: <span id="logo-state-${side}">--</span></div>` +
        `<input type="file" accept="image/*" data-logo="${side}" aria-label="${side} logo"><div><canvas id="logo-prev-${side}-dark" width="60" height="60" class="prev dark"></canvas>` +
        `<canvas id="logo-prev-${side}-light" width="60" height="60" class="prev light"></canvas></div>` +
        `<button data-act="logo-up" data-side="${side}" id="logo-up-${side}" disabled>Upload</button> <button data-act="logo-del" data-side="${side}">Use built-in</button></div>`).join("") +
        '</div><p><button data-act="splash-preview" id="splash-preview-btn">Preview on the device</button> <span id="splash-msg" class="hint" role="status"></span></p>',
    board: () => '<div id="board-info" class="m">--</div><div id="board-note" class="banner" hidden role="status"></div>' +
        '<p><select id="board-select" aria-label="Board setting"><option value="auto">Auto-detect (recommended)</option></select> ' +
        '<button data-act="board-save" id="board-save-btn">Save</button> <span id="board-msg" class="hint" role="status"></span></p>' +
        '<p class="hint">Check the number printed on the back of the board before choosing. Saving restarts the CYD. ' +
        '<a href="https://github.com/bmp/QRPickle/blob/main/docs/BOARDS.md" target="_blank" rel="noopener">Board list</a></p>',
    touch: () => '<div id="touch-val" class="m">--</div><p><button data-act="touch-cal">Calibrate on the CYD</button> ' +
        '<button data-act="touch-reset" id="touch-reset-btn">Reset to board values</button> <span id="touch-msg" class="hint" role="status"></span></p>' +
        '<p class="hint">If taps land in the wrong place: the CYD shows four crosses to tap with a stylus or fingernail, then asks you to check before saving.</p>',
    board_report: () => '<p class="hint">Opens GitHub\'s "Board report" form with these details filled in. You sign in, attach a photo of the back of the board and submit. Nothing is sent from here.</p>' +
        '<dl id="board-report-auto" class="kv"></dl><label for="board-back">Number printed on the back</label>' +
        '<input type="text" id="board-back" maxlength="40" placeholder="e.g. ESP32-2432S028 (an R or C at the end may be missing)">' +
        '<fieldset id="board-works"><legend>Touch type and what works (answer each one)</legend></fieldset>' +
        '<label for="board-notes">Notes</label><textarea id="board-notes" rows="3" maxlength="2000" style="width:100%"></textarea>' +
        '<p><button class="main" data-act="report-open" id="board-report-open" disabled>Open report on GitHub</button> <span id="board-report-missing" class="hint" role="status"></span></p>',
};
const PANEL_INIT = {
    logos: refreshLogos,
    async board() {
        await fetchBoard();
        renderBoard();
    },
};
async function fetchBoard() {
    const [b, list] = await Promise.all([getJSON("/api/board").catch(() => null),
        S.boards || (typeof QRP_BOARDS !== "undefined" ? QRP_BOARDS : getJSON("/boards.json").catch(() => ({ boards: [] })))]);
    S.board = b;
    S.boards = list;
}
function renderBoard() {
    const b = S.board;
    if (!b || !$("#board-info")) return;
    const sensor = String(b.sensor || "");
    $("#board-info").innerHTML = kv([["Model", esc(b.name || b.model || "--")], ["Status", esc(boardStatus(b.status))],
        ["How it was found", esc(BOARD_DECISIONS[b.decision_code] || b.decision || "--")],
        ["Screen ID", esc(b.readable ? [b.rddid, b.rdid4, b.rdid4_indexed].join(" / ") : "No answer")],
        ["Sensor", esc(sensor.startsWith("bme280-") ? `BME280 at 0x${sensor.slice(7)}` : sensor === "none" ? "not found" : "--")]]);
    const sel = $("#board-select");
    sel.innerHTML = '<option value="auto">Auto-detect (recommended)</option>' + ((S.boards && S.boards.boards) || []).filter((x) => x.selectable !== false)
        .map((x) => `<option value="${esc(x.id)}">${esc(x.name)} (${esc(boardStatus(x.status).toLowerCase())})</option>`).join("");
    const setting = (b.setting || "auto").replace(/!$/, "");
    sel.value = [...sel.options].some((o) => o.value === setting) ? setting : "auto";
    const report = '<a href="#/settings/panel-board_report">Report this board</a>';
    let h = "";
    if (b.warn_mismatch) {
        h = `You chose <b>${esc(b.name)}</b>, but the screen reports a different chip. It may not work: check the number printed on the back of the board.<br>` +
            `<button data-act="board-post" data-v="${esc(b.id)}!">Use it anyway</button> <button data-act="board-post" data-v="auto">Use the detected board</button>`;
    } else if (b.decision_code === "ambiguous" || b.decision_code === "unknown") {
        const maybe = (b.candidates || []).length ? ` It could be: ${b.candidates.map(esc).join(", ")}.` : "";
        h = `This board wasn't recognised for certain, so touch and the sensor are off.${maybe} Choose it below (check the number on the back), then please report how it works. ${report}`;
    } else if (b.status !== "tested") h = `This board hasn't been tested yet. Please tell us how it works: it takes a minute. ${report}`;
    if ((b.unread_try || []).length) h += (h ? "<br>" : "") + `The screen didn't answer its ID read, so QRPickle can't tell some boards apart. If the picture is wrong, try ${b.unread_try.map(esc).join(" or ")}, then please report which one works.`;
    if (b.setting_unknown) h += (h ? "<br>" : "") + "The saved board setting named a board this firmware doesn't know; it was ignored.";
    if (b.touch_note) h += (h ? "<br>" : "") + `${esc(b.touch_note)}: use this web console for settings.`;
    $("#board-note").innerHTML = h;
    $("#board-note").hidden = !h;
    const tc = b.touch_cal;
    const touch = $('[data-set="panel-touch"]');
    if (touch) touch.hidden = !(tc && tc.resistive);
    if (tc && tc.resistive) {
        say($("#touch-val"), `x ${tc.x_min}…${tc.x_max}   y ${tc.y_min}…${tc.y_max}${tc.swap ? ", axes exchanged" : ""}   (${tc.calibrated ? "calibrated" : "board values"})`);
        $("#touch-reset-btn").disabled = !tc.calibrated;
    }
    renderReport();
}
function renderReport() {
    const b = S.board, auto = $("#board-report-auto");
    if (!b || !auto) return;
    const a = autoFromBoard(b);
    const rows = [["Firmware", a.fw], ["Board QRPickle used", b.name || a.board], ["How it was found", BOARD_DECISIONS[a.decision] || a.decision],
        ["Screen ID answers", a.ids], ["Touch probes", a.touch === "-1.-1.-1" ? "not needed" : a.touch]];
    if (a.cal) rows.push(["Touch calibration", a.cal === "board" ? "board values" : a.cal === "none" ? "not needed" : a.cal]);
    if (a.sensor) rows.push(["Sensor found", a.sensor === "none" ? "none" : a.sensor.replace("bme280-", "BME280 at 0x")]);
    for (const [k, label, names] of [['gps', 'GPS found', {off: 'not built in', none: 'no data', nmea: 'talking, no fix', fix: 'fix'}], ['battery', 'Battery found', {'ina219-40': 'INA219 at 0x40', none: 'none'}], ['rtc', 'RTC found', {'ds3231-68': 'DS3231 at 0x68', none: 'none'}], ['sd', 'SD card found', {card: 'card', none: 'no card', noslot: 'no slot'}]])
        if (a[k]) rows.push([label, names[a[k]] || a[k]]);
    auto.innerHTML = rows.map(([k, v]) => `<dt>${esc(k)}</dt><dd>${esc(v)}</dd>`).join("");
    const box = $("#board-works");
    if (!$("select", box)) {
        box.insertAdjacentHTML("beforeend", answersHtml());
        box.addEventListener("change", reportButton);
    }
    reportButton();
}
function reportButton() {
    const missing = missingAnswers(readAnswers($('[data-set="panel-board_report"]')));
    $("#board-report-open").disabled = missing.length > 0;
    say($("#board-report-missing"), missing.length ? `Still to answer: ${missing.join(", ")}` : "");
}
async function postBoard(value) {
    const msg = $("#board-msg"), btn = $("#board-save-btn");
    btn.disabled = true;
    try {
        const res = await postJSON("/api/board", { board: value });
        const j = await res.json().catch(() => ({}));
        if (!res.ok) say(msg, j.status === "unknown_board" ? "The CYD doesn't know that board." : `The CYD refused (HTTP ${res.status}).`);
        else if (j.restart) {
            say(msg, "Saved. The CYD restarts now…");
            say(msg, (await waitForDevice()) ? "The CYD is back." : "The CYD hasn't come back yet: reload this page in a minute.");
            await PANEL_INIT.board();
        } else say(msg, "Saved (unchanged).");
    } catch (e) {
        say(msg, "The CYD didn't answer.");
    }
    btn.disabled = false;
}
async function touchPost(path, okText) {
    try {
        const res = await fetch(path, { method: "POST" });
        say($("#touch-msg"), res.ok ? okText : res.status === 409 ? "This board's touch doesn't need calibrating." : `The CYD refused (HTTP ${res.status}).`);
    } catch (e) {
        say($("#touch-msg"), "The CYD didn't answer.");
    }
}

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
                 '<p><input type="password" id="backup-pass" maxlength="64" autocomplete="new-password" placeholder="Passphrase (8-64 characters; also asked when restoring)" aria-label="Passphrase" style="width:100%;max-width:24rem"></p>' +
                 '<p><input type="password" id="backup-pass2" maxlength="64" autocomplete="new-password" placeholder="Repeat the passphrase" aria-label="Repeat the passphrase" style="width:100%;max-width:24rem"></p>' +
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
    if (obj && typeof obj === "object") for (const k of Object.keys(obj)) if (k.endsWith("_tail")) delete obj[k];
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
        else for (const m of (await res.json().catch(() => ({}))).missing || []) if (!refused.includes(m)) failed.push(`passwords and keys of profile ${m}`);
    }
    return failed;
}
function download(obj, name) {
    const a = document.createElement("a");
    a.href = URL.createObjectURL(new Blob([JSON.stringify(obj, null, 2)], { type: "application/json" }));
    a.download = name;
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}
function offerKeepDownload(keep) {
    const { secrets, ...rest } = keep; // sealed with the CYD's own key: no use in a file
    void secrets;
    download({ format: "qrpickle-backup", version: 1, created: new Date().toISOString(), settings: null, ...rest },
        `qrpickle-kept-${new Date().toISOString().slice(0, 10)}.json`);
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
        for (const m of r.missing || []) if (!refused.includes(m)) failed.push(`passwords and keys of profile ${m}`);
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
            say(msg, "The CYD refused it: " + why);
            $("#up-go").disabled = false;
            if (keep) offerKeepDownload(keep);  // the profiles and logos it read, in case the file system was hit
            return;
        }
        say(msg, "Installed. Waiting for the CYD to restart…");
        const up = await waitForDevice();
        if (keep) {
            const failed = up ? await restoreKeep(keep) : ["the CYD didn't come back"];
            if (failed.length) {
                alert("Restore incomplete: " + failed.join(", ") + ". Your profiles and logos are downloaded as a file; restore it under Profiles.");
                offerKeepDownload(keep);
            }
            say(msg, failed.length ? "Web files installed; see the message about profiles and logos." : "Web files installed; profiles and logos restored. Reload this page.");
            return;
        }
        const now = up ? await getJSON("/api/status").catch(() => null) : null;
        if (!now) return say(msg, "The CYD hasn't come back yet: reload this page in a minute.");
        say(msg, now.fw_version === marker.version && now.edition === marker.edition
            ? `The CYD runs ${now.fw_version} ${editionName(now.edition)} now.`
            : `The CYD came back with ${now.fw_version} ${editionName(now.edition)}: the new firmware didn't start, so it went back to the one before.`);
    };
    xhr.onerror = () => {
        say(msg, "The upload stopped: the CYD didn't answer." + (keep ? " Your profiles and logos are downloaded as a file; restore it under Profiles." : ""));
        $("#up-go").disabled = false;
        if (keep) offerKeepDownload(keep);
    };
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
    const a = document.createElement('a');
    a.href = SHOT.url;
    a.download = SHOT.name;
    document.body.appendChild(a);
    a.click();
    a.remove();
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
    if (!b) return s.battery_fitted ? "no reading" : "not fitted";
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
    if (quality.usable) return `usable position; trace gate not met, ${g.sats} satellites`;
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
       '<h3>Movement trace</h3><div id="gps-trace"><p class="m">Loading…</p></div>' +
       '<p class="hint">GPS time does not set the device clock yet. GPS ignore is software-only and does not switch off the receiver.</p>';
   const draw = async () => {
       const [s, trace] = await Promise.all([
           getJSON("/api/status").catch(() => null),
           getJSON("/api/gps/traces").catch(() => null)
       ]);
       if (!s) return say($("#gps-summary"), "The CYD didn't answer.");
       S.status = s;
       const g = s.gps || {}, p = s.position || {};
       const quality = gpsQuality(g);
       const qualityLabel = quality.strict ? "strict fix" : quality.usable ? "usable; trace gate not met"
           : g.has_position ? "stale / no usable fix" : "no current fix";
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
       const rows = trace && Array.isArray(trace.recent) ? trace.recent : [];
       $("#gps-trace").innerHTML = `<p>${esc(trace ? trace.state : "Trace status unavailable")} · ${esc(trace ? trace.motion : "unknown")}; ` +
           `${Number(trace && trace.writes || 0)} points written to <code>/qrpickle/gps_trace.csv</code>.</p>` +
           (rows.length ? '<table><tr><th>Since boot</th><th>Position</th><th class="r">Speed</th></tr>' +
               rows.map((v) => `<tr><td>${Number(v.elapsed_s)} s</td><td>${Number(v.lat).toFixed(5)}, ${Number(v.lon).toFixed(5)}</td>` +
                   `<td class="r">${v.speed_knots == null ? "--" : Number(v.speed_knots).toFixed(1) + " kn"}</td></tr>`).join("") + "</table>"
               : '<p class="m">No trace points written this boot.</p>');
   };
   box.ready = () => {
       void draw();
       every(10000, draw);
   };
};

PAGE.system = async (box) => {
    const [st, b] = await Promise.all([getJSON("/api/status"), getJSON("/api/board").catch(() => null), S.cfg ? null : loadCfg()]);
    S.status = st;
    S.board = b;
    box.innerHTML = '<h2>System</h2><div id="sys"></div>' + (has('web_shot') ? '<h3>Screenshot of the CYD</h3>' + shotHtml() : '') +
        (has('sd') ? '<h3>SD card</h3><div id="sd-summary" class="m">--</div><p class="hint">Screenshots go to /qrpickle/screenshots on the card (FAT32). ' +
                 'On the CYD, hold the home button (bottom right) for 2 seconds.</p><p><button data-act="sd-shot" id="sd-shot">Take a screenshot to the card</button> ' +
                 '<button data-act="sd-latest" id="sd-latest" disabled>Download the latest</button> <button data-act="sd-list" id="sd-list-btn">List</button> ' +
                 '<button style="color:var(--warn)" data-act="sd-clear" id="sd-clear" disabled>Delete all screenshots</button> ' +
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
function sdDownload(name) {
    const a = document.createElement("a");
    a.href = "/api/sd/file?name=" + encodeURIComponent(name);
    a.download = name;
    document.body.appendChild(a);
    a.click();
    a.remove();
}
async function sdShot() {
    const msg = $("#sd-msg"), before = sdLast;
    say(msg, "Taking a screenshot…");
    const r = await fetch("/api/sd/screenshot", { method: "POST" }).catch(() => null);
    if (!r || !r.ok) return say(msg, "The CYD didn't take the request.");
    for (let i = 0; i < 10; i++) { // the main loop takes it within a second or two
        await sleep(1000);
        const s = await fetchSd();
        if (s && s.last_ok && s.last !== before) return say(msg, `Saved ${s.last}`);
    }
    say(msg, "No new screenshot: see the CYD's title bar.");
}
async function sdList() {
    const ul = $("#sd-list"), msg = $("#sd-msg");
    const r = await fetch("/api/sd/list").catch(() => null);
    if (!r || !r.ok) return say(msg, r && r.status === 503 ? "The card is busy or memory is short: try again in a minute." : "The card couldn't be read.");
    const d = await r.json();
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
    const r0 = await fetch('/api/sd/list').catch(() => null);
    if (!r0 || !r0.ok) return say(msg, r0 && r0.status === 503 ? 'The card is busy or memory is short: try again in a minute.' : 'The card couldn\'t be read.');
    const n = (await r0.json()).total;
    if (!n) return say(msg, 'No screenshots on the card.');
    if (!confirm(`Delete all ${n} screenshots on the SD card? This can't be undone.`)) return;
    let gone = 0;
    for (;;) {  // up to 50 per call
        say(msg, `Deleting… ${gone} of ${n}`);
        const r = await postJSON('/api/sd/clear').catch(() => null);
        if (!r || !r.ok) {
            await fetchSd();
            return say(msg, !r ? 'The CYD didn\'t take the request.' : r.status === 503 ? 'The card is busy or memory is short: try again in a minute.' :
                           r.status === 409                                             ? 'These screenshots couldn\'t be deleted: is the card write-protected?' :
                                                                                          'The card couldn\'t be cleared.');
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

// Battery (v0.4 Portable): the reading, time left, lowest, the last 24 hours as two charts (/api/battery).
const BAT_SPAN = 24 * 3600;
let batData = null;
PAGE.battery = async (box) => {
    box.innerHTML = '<h2>Battery</h2><dl class="kv" id="bat-kv"><dt>Now</dt><dd>--</dd></dl>' +
        '<h3>Voltage, last 24 hours</h3><p class="hint">Volts at the battery (INA219).</p><div id="bat-v" style="position:relative"></div>' +
        '<h3>Current, last 24 hours</h3><p class="hint">mA through the battery\'s + lead: above 0 the station uses the battery, below 0 it charges.</p>' +
        '<div id="bat-ma" style="position:relative"></div>' +
        '<p class="hint" id="bat-history-note">--</p><p><a href="#" data-act="bat-csv">Download as CSV</a></p>';
    box.ready = () => {
        drawBattery();
        every(30000, drawBattery);
    };
};
async function drawBattery() {
    let d;
    try { d = await getJSON("/api/battery"); } catch (e) { return say($("#bat-kv dd"), "The CYD didn't answer."); }
    batData = d;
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
        historyNote.textContent = !d.fitted ? "No battery monitor (INA219) found."
            : historyAvailable ? "Point at a chart for the time and value. The CYD keeps one reading every 5 minutes for 24 hours, since its last restart."
                               : "Battery history unavailable; current readings are shown when available.";
    }
    const csvLink = $('[data-act="bat-csv"]');
    if (csvLink) csvLink.hidden = !historyAvailable;
    if (!d.fitted || !historyAvailable) {
        const message = d.fitted ? "Battery history unavailable." : "No battery monitor (INA219) found.";
        say($("#bat-v"), message);
        say($("#bat-ma"), message);
        return;
    }
    chart($("#bat-v"), batterySeries(d, "v"), { label: "Voltage, last 24 hours", minSpan: 0.2, fmt: (v) => v.toFixed(1), unit: (v) => v.toFixed(3) + " V" });
    chart($("#bat-ma"), batterySeries(d, "ma"), { label: "Current, last 24 hours", zero: true, minSpan: 100, fmt: (v) => String(Math.round(v)), unit: (v) => Math.round(v) + " mA" });
}
// A chart with its hover: a line at the nearest reading and a tip with its time and value.
function chart(el, points, o) {
    if (!el) return;
    el.innerHTML = lineChart(points, BAT_SPAN, o) + '<div class="tip" hidden style="position:absolute;top:0;padding:0 6px;background:var(--panel);border:1px solid var(--rule);pointer-events:none"></div>';
    const svg = $("svg", el), tip = $(".tip", el), cross = $(".cross", el);
    const move = (ev) => {
        const r = svg.getBoundingClientRect(), px = (ev.clientX - r.left) / r.width * CHART.w;
        const p = chartNearest(points, BAT_SPAN, px);
        if (!p) { tip.hidden = true; cross.setAttribute("visibility", "hidden"); return; }
        const x = chartX(p.ago, BAT_SPAN);
        cross.setAttribute("x1", x); cross.setAttribute("x2", x); cross.setAttribute("visibility", "visible");
        const at = new Date(Date.now() - p.ago * 1000).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" });
        tip.textContent = `${at}  ${o.unit(p.y)}`;
        tip.hidden = false;
        const left = x / CHART.w * r.width;
        tip.style.left = Math.min(Math.max(0, left - tip.offsetWidth / 2), r.width - tip.offsetWidth) + "px";
    };
    svg.addEventListener("pointermove", move);
    svg.addEventListener("pointerdown", move);
    svg.addEventListener("pointerleave", () => { tip.hidden = true; cross.setAttribute("visibility", "hidden"); });
}
function batteryCsv() {
    const d = batData;
    if (!d || !Array.isArray(d.slots_mv)) return;
    const rows = batterySeries(d, "v").map((p, k) => {
        const at = new Date(Date.now() - p.ago * 1000).toISOString().slice(0, 16).replace("T", " ");
        return p.y === null ? `${at},,` : `${at},${p.y.toFixed(3)},${(d.slots_ma10[k] / 10).toFixed(1)}`;
    });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(new Blob(["time (UTC),volts,mA (+ used / - charging)\n" + rows.join("\n") + "\n"], { type: "text/csv" }));
    a.download = "qrpickle-battery.csv";
    document.body.appendChild(a);
    a.click();
    a.remove();
}

// Credits: generated from features.toml and THIRD_PARTY_NOTICES.md (scripts/gen_console.py).
PAGE.credits = async (box) => {
    const c = C.credits || {};
    const table = (rows) => "<table><tr><th>What</th><th>Licence</th><th>By</th></tr>" + (rows || []).map((r) =>
        `<tr><td>${esc(r.name)}</td><td>${esc(r.licence)}</td><td>${esc(r.holder)}</td></tr>`).join("") + "</table>";
    box.innerHTML = `<h2>Credits</h2><p>${esc(c.intro || "QRPickle")}</p>` +
        "<h3>Data</h3>" + table(c.data) + "<h3>Fonts and images</h3>" + table(c.fonts_images) + "<h3>Software</h3>" + table(c.software) +
        '<p class="hint">The licence texts come with every release and are in the repository\'s ' +
        '<a href="https://github.com/bmp/QRPickle/tree/main/LICENSES" target="_blank" rel="noopener">LICENSES</a> folder; every part is listed in ' +
        '<a href="https://github.com/bmp/QRPickle/blob/main/THIRD_PARTY_NOTICES.md" target="_blank" rel="noopener">THIRD_PARTY_NOTICES.md</a>. Thank you to everyone above.</p>';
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

PAGE.weather = async (box) => {
    await dataPage(box, "weather", 60000, (d, u) => {
        const t = (v) => fmtUnit("temp", v, u.unit_temp), p = (v) => fmtUnit("pres", v, u.unit_pres);
        const w = (v) => fmtUnit("wind", v, u.unit_wind);
        const l = d.local, n = d.now;
        const local = l ? `<p class="big">${t(l.t)}</p>` + kv([["Humidity", `${Math.round(l.h)} %`], ["Pressure", p(l.p)],
            d.alt != null ? ["Altitude", `${Math.round(d.alt)} m`] : null]) : '<p class="m">No BME280 sensor answered at start.</p>';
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

// APRS: the radar and the list (click a station in either to mark it in both), messages where the edition has them.
PAGE.aprs = async (box) => {
    const msgs = has("aprs_msg");
    const radar = (st, u) => {
        const R = 100, far = Math.max(1, ...st.map((s) => s[2]));
        const step = [1, 2.5, 5].map((m) => m * 10 ** Math.floor(Math.log10(far))).concat(10 ** Math.ceil(Math.log10(far))).find((v) => v >= far);
        const dots = st.map((s) => {
            const [x, y] = radarXY(s[2], s[3], step, R), on = s[0] === S.aprsSel;
            return `<g data-call="${esc(s[0])}" class="st${on ? " on" : ""}"><circle cx="${x.toFixed(1)}" cy="${y.toFixed(1)}" r="${on ? 6 : 4}"/>` +
                `<text x="${(x + 7).toFixed(1)}" y="${(y + 4).toFixed(1)}">${esc(s[0])}</text></g>`;
        }).join("");
        return `<svg class="radar" viewBox="-115 -115 230 230" role="img" aria-label="Stations by distance and bearing">` +
            '<circle r="100"/><circle r="66.7"/><circle r="33.3"/><line x1="-100" x2="100"/><line y1="-100" y2="100"/>' +
            `<text x="3" y="-103">N</text><text x="60" y="-4">${fmtUnit("dist", step, u.unit_dist)}</text><circle class="me" r="3"/>${dots}</svg>`;
    };
    const draw = (d, u) => {
        const st = d.st;
        const list = st.length ? `<div style="max-height:22em;overflow:auto"><table><tr>${[['Station', ''], ['Dist.', ' r'], ['Heard', ' r']].map(([h, c]) => `<th class="${c.trim()}" style="position:sticky;top:0;background:var(--bg)">${h}</th>`).join('')}</tr>` +
                st.map((s) => `<tr data-call="${esc(s[0])}"${s[0] === S.aprsSel ? ' class="sel"' : ''}><td class="n">${s[7] ? '* ' : ''}${esc(s[0])}` +
                           `<div class="hint">${esc([s[1], s[4], s[5]].filter(Boolean).join(' · '))}</div></td><td class="r">${fmtUnit('dist', s[2], u.unit_dist)}</td>` +
                           `<td class="r">${ago(s[6])}</td></tr>`)
                    .join('') +
                '</table></div>' :
                                 '<p class="m">No station heard yet.</p>';
        return `<div class="grid2"><div>${radar(st, u)}</div><div>${list}<p class="hint">${d.on ? "Connected to APRS-IS." : "Not connected to APRS-IS."}` +
            `${st.some((s) => s[7]) ? " * on your watch list." : ""} Click a station, here or on the radar, to mark it in both.</p></div></div>`;
    };
    box.innerHTML = '<h2>APRS</h2><div id="aprs-st"><p class="m">Loading…</p></div>' + (msgs ? '<h3>Messages</h3><div id="aprs-inbox" class="inbox m">Loading…</div>' +
        '<p class="row"><select id="aprs-quick" aria-label="Quick target"><option value="">Custom</option>' +
        '<option value="APSPOT">POTA (APSPOT)</option><option value="SOTA">SOTA</option><option value="SMSGTE">SMS gateway (SMSGTE)</option></select>' +
        '<input type="text" id="aprs-to" maxlength="9" placeholder="To, e.g. VU3GLJ-7" aria-label="To"></p>' +
        '<p class="row"><input type="text" id="aprs-text" maxlength="63" placeholder="Your message or spot" aria-label="Message"> <button class="main" data-act="aprs-send">Send</button></p>' +
        '<p id="aprs-status" class="m" role="status"></p>' : '<p class="m">This edition has no APRS messaging.</p>') +
        '<p class="hint"><a href="#/settings/services/APRS">APRS settings ›</a></p>';
    const u = await units();
    let d = await screen("aprs");
    const paint = () => { const el = $("#aprs-st", box); if (el) el.innerHTML = wide(draw(d, u)); };
    paint();
    box.onclick = (e) => {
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
        $("#aprs-inbox").innerHTML = d.length ? d.map((m) => `<div><b class="n">${esc(m.from)}</b>: ${esc(m.text)}</div>`).join("") : "Empty: listening for messages…";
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
        say(st, "The CYD didn't answer.");
    }
}

// ---- Buttons (data-act) ----

const ACT = {
    'shot-take': () => takeShot(),
    'shot-save': () => saveShot(),
    'shot-close': () => toggleShot(false),
    'gps-copy': async (b) => {
        const status = await getJSON("/api/status").catch(() => null);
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
        await fetch(`/api/logos/delete?side=${b.dataset.side}`, { method: "POST" });
        refreshLogos();
    },
    'splash-preview': async (b) => {
        b.disabled = true;
        try {
            const res = await fetch("/api/splash/preview", { method: "POST" });
            say($("#splash-msg"), res.ok ? "Showing on the CYD for 10 seconds." : res.status === 409 ? "A preview is already showing." : `The CYD refused (HTTP ${res.status}).`);
        } catch (e) { say($("#splash-msg"), "The CYD didn't answer."); }
        setTimeout(() => { b.disabled = false; say($("#splash-msg"), ""); }, 10000);
    },
    'board-save': () => {
        let v = $("#board-select").value;
        if (S.board && S.board.setting === v + "!") v = S.board.setting; // saving the same board keeps an accepted warning
        postBoard(v);
    },
    'board-post': (b) => postBoard(b.dataset.v),
    'touch-cal': async () => {
        const before = JSON.stringify(S.board && S.board.touch_cal);
        await touchPost("/api/touch/calibrate", "The calibration screen is open on the CYD.");
        for (let i = 0; i < 24; i++) { // the new values once saved there (the screen gives up without a touch)
            await sleep(5000);
            await PANEL_INIT.board();
            if (JSON.stringify(S.board && S.board.touch_cal) !== before) return say($("#touch-msg"), "Saved on the CYD.");
        }
    },
    'touch-reset': async () => {
        await touchPost("/api/touch/reset", "Back to the board's values.");
        setTimeout(PANEL_INIT.board, 500);
    },
    'report-open': () => {
        const root = $('[data-set="panel-board_report"]'), answers = readAnswers(root);
        if (missingAnswers(answers).length) return reportButton();
        window.open(reportUrl(autoFromBoard(S.board), { back: $("#board-back").value.trim(), ...answers, notes: $("#board-notes").value }), "_blank", "noopener");
    },
    'prof-apply': async (b) => {
        if (!confirm(`Apply profile "${b.dataset.n}" to the CYD now?`)) return;
        const res = await fetch(`/api/profiles/load?name=${encodeURIComponent(b.dataset.n)}`, { method: "POST" });
        alert(res.ok ? "Profile applied. If it has another WiFi network, the CYD restarts to join it." : "The profile could not be applied.");
        S.cfg = null;
        show();
    },
    'prof-edit': (b) => editProfile(b.dataset.n),
    'prof-del': async (b) => {
        if (!confirm(`Delete profile "${b.dataset.n}"?`)) return;
        const res = await fetch(`/api/profiles/delete?name=${encodeURIComponent(b.dataset.n)}`, { method: "POST" });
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
        const res = await fetch("/api/cloud_ota/flash", { method: "POST" }).catch(() => null);
        if (!res || !res.ok) {
            b.hidden = false;
            return say($("#cloud"), "The CYD didn't start the update" + (res ? ` (${res.status}${res.statusText ? " " + res.statusText : ""}).` : ": it didn't answer."));
        }
        const up = await waitForDevice(240000);
        const now = up ? await getJSON("/api/status").catch(() => null) : null;
        say($("#cloud"), now ? `The CYD runs ${now.fw_version} ${editionName(now.edition)} now.` : "The CYD hasn't come back yet: reload this page in a minute.");
    },
    'sd-shot': sdShot,
    'sd-list': sdList,
    'sd-clear': sdClear,
    'sd-latest': async () => {
        if (sdLast) return sdDownload(sdLast);
        const r = await fetch("/api/sd/list").catch(() => null);
        const d = r && r.ok ? await r.json() : null;
        if (d && d.files.length) sdDownload(d.files[d.files.length - 1]);
        else say($("#sd-msg"), "No screenshot found.");
    },
    reboot: async () => {
        if (!confirm("Restart the CYD now?")) return;
        await fetch("/api/system/reboot", { method: "POST" }).catch(() => null);
        say($("#reboot-msg"), "Restarting…");
        say($("#reboot-msg"), (await waitForDevice()) ? "The CYD is back." : "The CYD hasn't come back yet.");
    },
    'aprs-send': aprsSend,
    tab: pickTab,
    'bat-reset': async () => {
        await fetch("/api/battery/reset_lowest", { method: "POST" }).catch(() => null);
        drawBattery();
    },
    'bat-csv': batteryCsv,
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
