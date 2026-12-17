// The v0.4 web console's pure functions: no DOM, no requests. Test: test/js/console_test.mjs.
// scripts/gzip_data.py bundles this with the other scripts into the staged app.js.

// Lower case without accents, for search ("É" finds "e").
function normalize(s) {
    return String(s || "").normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase();
}

// Literal search over [{kind, id, label, words}]: label matches first, then matches in the search words.
function search(index, query) {
    const q = normalize(query).trim();
    if (!q) return [];
    const first = [], then = [];
    for (const e of index) {
        if (normalize(e.label).includes(q)) first.push(e);
        else if ((e.words || []).some((w) => normalize(w).includes(q))) then.push(e);
    }
    return first.concat(then).map((e) => ({ kind: e.kind, id: e.id, label: e.label }));
}

const PAGES = ["dashboard", "accounts", "settings", "profiles", "updates", "system", "battery", "credits", "aprs", "spots", "weather", "gps",
    "bands", "psk", "sats"];

// "#/settings/station" -> {page: "settings", arg: "station"}; anything unknown is the Dashboard.
function route(hash) {
    const parts = String(hash || "").replace(/^#\/?/, "").split("/");
    const page = parts.shift();
    if (!PAGES.includes(page)) return { page: "dashboard", arg: "" };
    let arg = parts.join("/");
    try { arg = decodeURIComponent(arg); } catch (e) { arg = ""; } // a stray "%" in a typed address
    return { page, arg };
}

// The ☰ menu. On the CYD: the features.toml [[menu]] entries this edition has (options from /api/status, lower
// case) that have a console page (cydPages: short name -> {page, label, option}); phase 1 has APRS messages only.
function menuFor(menu, options, cydPages) {
    // options not known (an older firmware, the status not here yet): everything.
    const known = Array.isArray(options);
    const has = (o) => !o || !known || options.map((x) => x.toLowerCase()).includes(o.toLowerCase());
    const cyd = [];
    for (const m of menu) {
        const p = cydPages[m.short];
        // Several screens may share one page (DX Cluster, xOTA and HamAlert: Spots): listed once, at the first.
        if (p && has(m.option) && has(p.option) && (!p.needs || p.needs.some(has)) && !cyd.some((c) => c.page === p.page)) cyd.push({label: p.label || m.short, page: p.page});
    }
    const groups = [{ title: "", items: [{ label: "Dashboard", page: "dashboard" }] }];
    if (cyd.length) groups.push({ title: "On the CYD", items: cyd });
    groups.push({
        title: 'Set up',
        items: [
            {label: 'Settings', page: 'settings'},
            {label: 'Profiles', page: 'profiles'},
            {label: 'Updates', page: 'updates'},
        ].filter((i) => pageShown(i.page, options)),
    });
    groups.push({title: 'About', items: [{label: 'System', page: 'system'}, {label: 'Battery', page: 'battery'}, {label: 'GPS', page: 'gps'}, {label: 'Credits', page: 'credits'}].filter((i) => pageShown(i.page, options))});
    return groups;
}

// A data source's state (services/freshness.h) as an LED: green fresh, amber needs you, grey nothing yet.
function ledFor(state) {
    if (state === "FRESH") return "ok";
    if (state === "STALE" || state === "FAILING") return "warn";
    return "off";
}

// localStorage that never throws (private mode, storage blocked): values as JSON, defaults when unreadable.
function makeStorage(backend) {
    return {
        get(key, def) {
            try {
                const v = backend.getItem(key);
                return v === null || v === undefined ? def : JSON.parse(v);
            } catch (e) {
                return def;
            }
        },
        set(key, value) {
            try {
                backend.setItem(key, JSON.stringify(value));
            } catch (e) {
                /* not kept: the page works without it */
            }
        },
    };
}

// The Dashboard's overall line from /api/status "attention" (the CYD's Status panel rules).
function needsText(attention) {
    const n = (attention || []).length;
    if (!n) return "All well.";
    return n === 1 ? "One thing needs you." : n + " things need you.";
}

// "just now", "5 min ago", "2 h ago", "3 d ago" (as the CYD's screens say it).
function ago(s) {
    if (s < 60) return "just now";
    if (s < 3600) return Math.floor(s / 60) + " min ago";
    if (s < 86400) return Math.floor(s / 3600) + " h ago";
    return Math.floor(s / 86400) + " d ago";
}

function gpsQuality(g) {
    const age = g && g.position_age_ms;
    const fresh = !!g && !!g.has_position && typeof age === "number" &&
        Number.isFinite(age) && age >= 0 && age <= 5000;
    return {usable: fresh && !!g.position_usable, strict: fresh && !!g.fix};
}

// The firmware image marker (src/core/image_marker.h) from a file's first bytes: {edition, version, slot}, or null
// (littlefs.bin, a v0.3 image, another file). The CYD checks it too; this only asks the one question first.
const MARKER_AT = 0x120;
function readMarker(bytes) {
    if (!bytes || bytes.length < MARKER_AT + 44 || bytes[0] !== 0xe9) return null;
    const text = (from, n) => {
        const part = bytes.subarray(from, from + n), end = part.indexOf(0);
        return end < 0 ? null : String.fromCharCode(...part.subarray(0, end));
    };
    if (text(MARKER_AT, 8) !== "QRPIMG1") return null;
    const edition = text(MARKER_AT + 8, 12), version = text(MARKER_AT + 20, 16);
    if (edition === null || version === null) return null;
    const at = MARKER_AT + 36;
    const slot = (bytes[at] | (bytes[at + 1] << 8) | (bytes[at + 2] << 16) | (bytes[at + 3] << 24)) >>> 0;
    return { edition, version, slot };
}

// A web files image (littlefs.bin) from its first bytes and its size: null when it is LittleFS and exactly this
// CYD's file system (fsSize, partitions.csv), else the reason. The CYD checks it too (image_marker::fs_refusal).
function fsImageProblem(bytes, fileSize, fsSize) {
    const magic = bytes && bytes.length >= 32 ? String.fromCharCode(...bytes.subarray(8, 16)) : "";
    if (magic !== "littlefs") return "Not a QRPickle web files image (littlefs.bin) or firmware.";
    const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const size = v.getUint32(24, true) * v.getUint32(28, true);
    if (v.getUint32(24, true) !== 4096 || size !== fsSize || fileSize !== fsSize)
        return "Web files for another flash layout (a v0.3 littlefs.bin?): use the littlefs.bin of this firmware's version.";
    return null;
}

// "v0.4.1" newer than "v0.4.0" (numbers, not text: v0.10 after v0.9).
function newerThan(a, b) {
    const n = (v) => String(v).replace(/^v/, "").split(/[.-]/).map((x) => parseInt(x, 10) || 0);
    const x = n(a), y = n(b);
    for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return x[i] > y[i];
    return false;
}

// The one confirmation before an upload (owner 2026-12-10): another edition or an older version; null = none.
function uploadQuestion(running, file, editions, names) {
    const ed = (id) => editions.find((e) => e.id === id) || { name: id, options: [] };
    const older = newerThan(running.version, file.version);
    if (file.edition !== running.edition) {
        const from = ed(running.edition), to = ed(file.edition);
        const lost = from.options.filter((o) => !to.options.includes(o)).map((o) => names[o] || o);
        const list = lost.length > 1 ? lost.slice(0, -1).join(", ") + " or " + lost[lost.length - 1] : lost[0];
        return `This file is the ${to.name} edition; the CYD runs ${from.name}.` +
            (lost.length ? ` ${to.name} has no ${list}; their settings stay saved.` : "") +
            (older ? ` It is also older (${file.version}).` : "") + " Install it?";
    }
    if (older) return `This file is ${file.version}, older than the running ${running.version}. Install it anyway?`;
    return null;
}


// ---- The CYD's screen pages (phase 2; /api/screen, services/web_data.cpp) ----

// features.toml [[menu]] short name -> the console page that shows that screen, and the option (docs/features.toml
// [[option]], lower case as /api/status gives it) of the editions that have it (the web_* options: Shack and
// Portable, not Mini). DX Cluster, xOTA and HamAlert share Spots.
// needs: the features the page shows (any one is enough), as services/web_data.cpp built() has them.
const SPOTS_PAGE = {
    page: 'spots',
    label: 'Spots',
    option: 'web_spots',
    needs: ['dx', 'xota', 'hamalert']
};
const CYD_PAGES = {
    Weather: {page: 'weather', label: 'Weather', option: 'web_weather', needs: ['weather']},
    'DX Cluster': SPOTS_PAGE,
    xOTA: SPOTS_PAGE,
    APRS: {page: 'aprs', label: 'APRS', option: 'web_aprs', needs: ['aprs']},
    Bands: {page: 'bands', label: 'Band conditions', option: 'web_bands', needs: ['bands']},
    HamAlert: SPOTS_PAGE,
    Satellites: {page: 'sats', label: 'Satellites', option: 'web_sats', needs: ['satellites']},
    PSK: {page: 'psk', label: 'PSK', option: 'web_psk', needs: ['psk']},
    GPS: {page: 'gps', label: 'GPS', option: 'gps', needs: ['gps']}
};
// The console's own pages that an option brings (docs/features.toml [[option]], lower case).
const OWN_PAGES = {
    profiles: 'profiles',
    battery: 'battery'
};
// Whether this edition shows a console page: its web_* option and the feature it shows (options from /api/status;
// none given: an older firmware, all pages).
function pageShown(page, options) {
    if (!Array.isArray(options)) return true;
    const has = options.map((o) => String(o).toLowerCase());
    if (OWN_PAGES[page]) return has.includes(OWN_PAGES[page]);
    const p = Object.values(CYD_PAGES).find((x) => x.page === page);
    if (!p) return true;
    return has.includes(p.option) && p.needs.some((n) => has.includes(n));
}
// Whether the running firmware has a setting (its /api/config): web files newer than the firmware list keys it
// lacks, which then show "not in this firmware" rather than an empty value (final review 2026-12-11). Secrets
// count by their _set flag; widgets draw themselves; no config yet: as before.
function inFirmware(s, cfg) {
    if (!cfg || typeof cfg !== 'object' || s.type === 'widget' || s.api_only) return true;
    return s.key in cfg || (s.type === 'secret' && s.key + '_set' in cfg);
}
// Cloud OTA's answer (/api/cloud_ota/check) -> whether Install shows, and the text under it. Its channel publishes
// one edition: another edition is told to update from a file (an image of another edition is refused anyway).
function cloudState(d, editionName) {
    if (d.available) return {install: true, text: ''};
    if (d.other_edition) return {install: false, text: `Cloud OTA publishes another edition. ${editionName || 'This edition'} updates from a file: download its firmware.bin from the release and install it below.`};
    return {install: false, text: 'You run the latest version.'};
}
// A qrz.com page for a callsign: "/" stays literal (qrz.com breaks on %2F), each part between slashes is encoded.
function qrzUrl(call) {
    return 'https://www.qrz.com/db/' + String(call).split('/').map(encodeURIComponent).join('/');
}
// The Dashboard's data row (services/freshness.h id) -> its console page, "" when the edition doesn't show it.
const DATA_PAGES = { solar: "bands", weather: "weather", dx: "spots", pota: "spots", sota: "spots", hamalert: "spots",
    aprs: "aprs", psk: "psk", feed: "sats" };
function dataLink(id, options) {
    const p = DATA_PAGES[id];
    return p && pageShown(p, options) ? "#/" + p : "";
}

// A Spots row [source, time, call, kHz, mode, ref, note, spotter, km, band] kept by the filters
// (f.off: sources switched off; f.band, f.mode: "" = all).
function keepSpot(row, f) {
    return !f.off[row[0]] && (!f.band || row[9] === f.band) && (!f.mode || row[4] === f.mode);
}
// The values of column i for a filter's choices: bands longest first, anything else alphabetically; no empties.
function spotChoices(rows, i) {
    const vals = [...new Set(rows.map((r) => r[i]).filter(Boolean))];
    const metres = (b) => parseFloat(b) / (/cm$/.test(b) ? 100 : 1);
    return i === 9 ? vals.sort((a, b) => metres(b) - metres(a)) : vals.sort();
}
// A band rating (bands::Rating: 0 unknown, 1 poor, 2 fair, 3 good, 4 Es possible, 5 closed): words and LED.
function rating(n) {
    return [null, { text: "Poor", led: "warn" }, { text: "Fair", led: "warn" }, { text: "Good", led: "ok" },
        { text: "Es possible", led: "ok" }, { text: "Closed", led: "off" }][n] || { text: "--", led: "off" };
}
// A metric reading in the unit the CYD shows (settings unit_temp, unit_pres, unit_wind, unit_dist: 0 = metric).
function fmtUnit(kind, v, u) {
    if (v == null || !Number.isFinite(Number(v)) || (kind === "dist" && v < 0)) return "--";
    v = Number(v);
    u = Number(u) || 0;
    if (kind === "temp") return u === 1 ? `${(v * 9 / 5 + 32).toFixed(1)} °F` : `${v.toFixed(1)} °C`;
    if (kind === "pres") return u === 1 ? `${(v * 0.0295300).toFixed(2)} inHg` : `${Math.round(v)} hPa`;
    if (kind === "wind") return [`${v.toFixed(1)} m/s`, `${Math.round(v * 3.6)} km/h`, `${Math.round(v * 2.236936)} mph`,
        `${Math.round(v * 1.943844)} kn`][u] || `${v.toFixed(1)} m/s`;
    if (kind === "dist") return u === 1 ? `${Math.round(v * 0.621371)} mi` : `${Math.round(v)} km`;
    return String(v);
}
// PSK rows [call, band, mode, snr, km, heard]: a sorted copy; "new", "near" or "far" (unknown distances last).
function pskSorted(rows, by) {
    const km = (r, none) => (r[4] < 0 ? none : r[4]);
    const cmp = { new: (a, b) => b[5] - a[5], near: (a, b) => km(a, Infinity) - km(b, Infinity),
        far: (a, b) => km(b, -1) - km(a, -1) }[by] || (() => 0);
    return rows.slice().sort(cmp);
}
// A station on the APRS radar: north up, east right, r pixels for `range` km; beyond it, on the edge.
function radarXY(km, bearing, range, r) {
    const d = Math.min(1, km / range) * r, a = (bearing * Math.PI) / 180;
    return [d * Math.sin(a), -d * Math.cos(a)];
}

// The web console's screenshot file: named like the SD card's (qrpickle-<local time>-<version>), as a PNG.
function shotName(d, version) {
    const p = (n) => String(n).padStart(2, '0');
    const v = String(version || '').replace(/[^A-Za-z0-9.-]/g, '').replace(/\.\.+/g, '');
    return `qrpickle-${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}T${p(d.getHours())}${p(d.getMinutes())}${p(d.getSeconds())}` +
        (v ? '-' + v : '') + '.png';
}


// Power save level from /api/status "power" ({level, auto}); null when Off or absent.
function powerText(p) {
    if (!p || (p.level !== 'saver' && p.level !== 'max')) return null;
    return {text: p.level === 'max' ? 'Max' : 'Saver', auto: !!p.auto};
}

// ---- The Battery page (/api/battery, v0.4 Portable) ----
// Current within this of 0 counts as idle (the INA219's noise and the charger's trickle at the end).
const BAT_IDLE_MA = 5;
function minutesText(m) {
    return m >= 60 ? `${Math.floor(m / 60)} h ${String(m % 60).padStart(2, '0')} min` : `${m} min`;
}
// The summary's texts from the answer: now, time left, lowest (`clock` turns seconds ago into a time) and the day.
function batterySummary(d, clock) {
    const out = { now: 'No reading', left: '--', lowest: '--', day: '--', charging: false };
    if (!d || !d.fitted) return Object.assign(out, { now: 'No battery monitor (INA219) found' });
    const historyAvailable = typeof d.history_available === 'boolean' ? d.history_available : Array.isArray(d.slots_mv);
    if (typeof d.mv === 'number') {
        const ma = d.ma10 / 10, abs = Math.round(Math.abs(ma));
        out.charging = ma < -BAT_IDLE_MA;
        const what = out.charging ? `charging ${abs} mA` : ma > BAT_IDLE_MA ? `in use ${abs} mA` : `idle, ${abs} mA`;
        out.now = `${(d.mv / 1000).toFixed(2)} V, about ${d.percent} %, ${what}`;
    }
    if (!historyAvailable) {
        out.left = '-- (history unavailable)';
        out.day = 'History unavailable';
        return out;
    }
    out.left = typeof d.mv !== 'number' ? '-- (no current reading)'
        : out.charging ? '-- while charging'
        : d.minutes_left >= 0 ? `about ${minutesText(d.minutes_left)}` : '-- (no reliable discharge trend)';
    if (typeof d.lowest_mv === 'number') out.lowest = `${(d.lowest_mv / 1000).toFixed(2)} V at ${clock(d.lowest_ago_s)}`;
    if (Array.isArray(d.slots_mv) && d.slots_mv.length) {
        const hours = Math.round(d.slots_mv.length * (d.slot_s || 300) / 3600);
        out.day = `${Math.round(d.used_mah).toLocaleString('en')} mAh used, ${Math.round(d.charged_mah).toLocaleString('en')} mAh charged` +
            (hours < 24 ? ` (the last ${hours || '<1'} h: the CYD keeps readings since its last restart)` : '');
    }
    return out;
}
// One chart's points from the answer: {ago (seconds, the slot's middle), y}, or null for a slot without a reading.
function batterySeries(d, key) {
    if (!d || !Array.isArray(d.slots_mv)) return [];
    const n = d.slots_mv.length, slot = d.slot_s || 300;
    return d.slots_mv.map((mv, k) => {
        const ago = (d.newest_age_s || 0) + (n - 1 - k) * slot + slot / 2;
        if (!mv) return { ago, y: null };
        return { ago, y: key === 'v' ? mv / 1000 : (d.slots_ma10[k] || 0) / 10 };
    });
}
// Round ticks covering lo..hi: about `count` of them, at 1, 2 or 5 times a power of ten.
function niceTicks(lo, hi, count) {
    if (!(hi > lo)) { hi = lo + 1; lo -= 1; }
    const raw = (hi - lo) / Math.max(1, count), p = Math.pow(10, Math.floor(Math.log10(raw)));
    const step = [1, 2, 5, 10].map((m) => m * p).find((x) => x >= raw);
    const out = [];
    for (let t = Math.floor(lo / step) * step; t <= hi + step * 1e-9; t += step) out.push(+t.toFixed(6));
    if (out[out.length - 1] < hi) out.push(+(out[out.length - 1] + step).toFixed(6));
    return out;
}
// A line chart over the last `span` seconds as SVG text (no legend: one series; the title names it). Gaps break
// the line. `zero` draws the 0 line darker (current: above it the battery is used, below it charges).
const CHART = { w: 640, h: 160, l: 48, r: 10, t: 10, b: 26 };
function lineChart(points, span, opts) {
    const c = CHART, o = opts || {};
    const ys = points.filter((p) => p.y !== null).map((p) => p.y);
    let lo = ys.length ? Math.min(...ys) : 0, hi = ys.length ? Math.max(...ys) : 1;
    if (o.zero) { lo = Math.min(lo, 0); hi = Math.max(hi, 0); }
    if (o.minSpan && hi - lo < o.minSpan) { const m = (hi + lo) / 2; lo = m - o.minSpan / 2; hi = m + o.minSpan / 2; }
    const ticks = niceTicks(lo, hi, 4);
    lo = ticks[0]; hi = ticks[ticks.length - 1];
    const x = (ago) => c.l + (1 - Math.min(ago, span) / span) * (c.w - c.l - c.r);
    const y = (v) => c.t + (1 - (v - lo) / (hi - lo)) * (c.h - c.t - c.b);
    let svg = `<svg viewBox="0 0 ${c.w} ${c.h}" width="100%" role="img" aria-label="${o.label || ''}">`;
    for (const t of ys.length ? ticks : []) {  // no readings: no scale to show
        svg += `<line x1="${c.l}" x2="${c.w - c.r}" y1="${y(t).toFixed(1)}" y2="${y(t).toFixed(1)}" stroke="var(--${o.zero && t === 0 ? 'muted' : 'rule'})" stroke-width="1"/>` +
            `<text x="${c.l - 6}" y="${(y(t) + 4).toFixed(1)}" text-anchor="end" font-size="11" fill="var(--muted)">${o.fmt ? o.fmt(t) : t}</text>`;
    }
    for (let h = 0; h <= span / 3600; h += 6) {
        svg += `<text x="${x(h * 3600).toFixed(1)}" y="${c.h - 8}" text-anchor="middle" font-size="11" fill="var(--muted)">${h ? '-' + h + ' h' : 'now'}</text>`;
    }
    let run = [];
    const flush = () => {
        if (run.length === 1) svg += `<circle cx="${run[0][0]}" cy="${run[0][1]}" r="2" fill="var(--accent)"/>`;
        else if (run.length) svg += `<polyline points="${run.map((q) => q.join(',')).join(' ')}" fill="none" stroke="var(--accent)" stroke-width="2" stroke-linejoin="round"/>`;
        run = [];
    };
    for (const p of points) {
        if (p.y === null || p.ago > span) { flush(); continue; }
        run.push([x(p.ago).toFixed(1), y(p.y).toFixed(1)]);
    }
    flush();
    if (!ys.length) svg += `<line x1="${c.l}" x2="${c.w - c.r}" y1="${c.h - c.b}" y2="${c.h - c.b}" stroke="var(--rule)" stroke-width="1"/>` +
        `<text x="${c.w / 2}" y="${c.h / 2}" text-anchor="middle" font-size="13" fill="var(--muted)">No readings yet: the first comes 5 minutes after the start</text>`;
    return svg + `<line class="cross" x1="0" x2="0" y1="${c.t}" y2="${c.h - c.b}" stroke="var(--muted)" stroke-width="1" visibility="hidden"/></svg>`;
}
// The point nearest a pointer at chart x `px` (viewBox units), or null.
function chartNearest(points, span, px) {
    const c = CHART, ago = (1 - (px - c.l) / (c.w - c.l - c.r)) * span;
    let best = null;
    for (const p of points) if (p.y !== null && p.ago <= span && (!best || Math.abs(p.ago - ago) < Math.abs(best.ago - ago))) best = p;
    return best && Math.abs(best.ago - ago) <= 900 ? best : null;  // within 15 minutes: not across a long gap
}
function chartX(ago, span) { return CHART.l + (1 - Math.min(ago, span) / span) * (CHART.w - CHART.l - CHART.r); }

if (typeof module !== "undefined") {
    module.exports = {normalize, search, route, menuFor, ledFor, makeStorage, needsText, ago, gpsQuality, readMarker, newerThan, uploadQuestion, fsImageProblem, PAGES, keepSpot, spotChoices, rating, fmtUnit, pskSorted, radarXY, CYD_PAGES, cloudState, inFirmware, pageShown, dataLink, qrzUrl, shotName, powerText, batterySummary, batterySeries, niceTicks, lineChart, chartNearest, chartX, minutesText};
}
