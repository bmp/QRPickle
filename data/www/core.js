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
// The shack's air from the BME280 (Weather, Local). Dew point: Magnus (Sonntag 1990). Sea level: as the CYD
// (src/core/units.cpp). Feels like: the US NWS heat index (its simple formula, Rothfusz from 80 °F).
function dewPoint(t, rh) {
    if (!(rh > 0) || !Number.isFinite(t)) return null;
    const g = Math.log(rh / 100) + 17.62 * t / (243.12 + t);
    return 243.12 * g / (17.62 - g);
}
function seaLevel(p, alt, t) {
    if (alt == null || !Number.isFinite(alt)) return p;
    const l = 0.0065 * alt;
    return p * Math.pow(1 - l / (t + l + 273.15), -5.257);
}
function feelsLike(t, rh) {
    const f = t * 9 / 5 + 32, simple = 0.5 * (f + 61 + (f - 68) * 1.2 + rh * 0.094);
    if ((simple + f) / 2 < 80) return t;  // the NWS shows the air temperature there
    let hi = -42.379 + 2.04901523 * f + 10.14333127 * rh - 0.22475541 * f * rh - 0.00683783 * f * f -
        0.05481717 * rh * rh + 0.00122874 * f * f * rh + 0.00085282 * f * rh * rh - 0.00000199 * f * f * rh * rh;
    if (rh < 13 && f >= 80 && f <= 112) hi -= ((13 - rh) / 4) * Math.sqrt((17 - Math.abs(f - 95)) / 17);
    else if (rh > 85 && f >= 80 && f <= 87) hi += ((rh - 85) / 10) * ((87 - f) / 5);
    return (hi - 32) * 5 / 9;
}
// Degrees above the dew point: "likely" under 2 (condensation on gear brought in cold), "close" under 5, else "dry".
function condensation(t, td) {
    const m = t - td;
    return { margin: m, level: m < 2 ? "likely" : m < 5 ? "close" : "dry" };
}
// The page's hist rows ([°C x 10, % x 10, hPa x 10] or [null], oldest first, 15 min apart; age: s since the newest)
// as {ago: s, t, h, p} or null.
function histRows(hist, age) {
    if (!Array.isArray(hist) || !hist.length || !(age >= 0)) return [];
    const n = hist.length;
    return hist.map((r, i) => (Array.isArray(r) && r.length === 3 && r.every(Number.isFinite) ?
        { ago: age + (n - 1 - i) * 900, t: r[0] / 10, h: r[1] / 10, p: r[2] / 10 } : null));
}
// Sea-level pressure change over 12 h (the tropics' twice-daily swing cancels out): null until 11 h are kept.
function pressureChange(rows, alt) {
    const ok = rows.filter(Boolean);
    if (ok.length < 2 || ok[0].ago - ok[ok.length - 1].ago < 11 * 3600) return null;
    const a = ok[0], b = ok[ok.length - 1], d = seaLevel(b.p, alt, b.t) - seaLevel(a.p, alt, a.t);
    return { change: d, trend: Math.abs(d) < 1 ? "steady" : d > 0 ? "rising" : "falling" };
}
// A station on the APRS radar: north up, east right, r pixels for `range` km; beyond it, on the edge.
function radarXY(km, bearing, range, r) {
    const d = Math.min(1, km / range) * r, a = (bearing * Math.PI) / 180;
    return [d * Math.sin(a), -d * Math.cos(a)];
}
// Radar labels to draw: nearest the centre first, each only when `gap` px from every label so far; `sel` always.
function radarLabels(pts, sel, gap) {
    const out = [], near = (p) => out.every((q) => Math.hypot(p.x - q.x, p.y - q.y) >= gap);
    const first = pts.filter((p) => p.id === sel);
    first.forEach((p) => out.push(p));
    pts.filter((p) => p.id !== sel).sort((a, b) => Math.hypot(a.x, a.y) - Math.hypot(b.x, b.y)).forEach((p) => { if (near(p)) out.push(p); });
    return out.map((p) => p.id);
}

// The web console's screenshot file: named like the SD card's (qrpickle-<local time>-<version>), as a PNG.
function shotName(d, version) {
    const p = (n) => String(n).padStart(2, '0');
    const v = String(version || '').replace(/[^A-Za-z0-9.-]/g, '').replace(/\.\.+/g, '');
    return `qrpickle-${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}T${p(d.getHours())}${p(d.getMinutes())}${p(d.getSeconds())}` +
        (v ? '-' + v : '') + '.png';
}


// Power save level from /api/status "power" ({level, auto}); null when Off or absent.
const POWER_NAMES = {saver: 'Saver', rover: 'Rover', max: 'Max', gps_only: 'GPS only'};
function powerText(p) {
    if (!p || !Object.hasOwn(POWER_NAMES, p.level)) return null;
    return {text: POWER_NAMES[p.level], auto: !!p.auto};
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
    if (d.open) out.now = 'No battery connected to the INA219';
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

// GPS trips from the SD trace files: the rules of src/services/gps_trips.h (test/test_trips has the same cases).
const TRACE_FIELDS = 7, TRACE_LINE_MAX = 112;
const traceNum = (f) => /^-?[0-9.]+$/.test(f) && Number.isFinite(+f) ? +f : null;
function parseTrace(text) {
    const out = { header: "uptime_s,utc,lat,lon,grid,speed_kn,course_deg", rows: [], skipped: 0 };
    const lines = String(text || "").split("\n");
    const cut = !String(text || "").endsWith("\n");  // the last line was cut off (the file grew mid-download)
    lines.forEach((raw, i) => {
        const line = raw.replace(/\r$/, "");
        if (!line || (cut && i === lines.length - 1 && lines.length > 1)) return;
        const f = line.split(",");
        if (/^uptime_s,/.test(line)) { out.header = line; return; }
        const [lat, lon, kn, course] = [f[2], f[3], f[5], f[6]].map((v) => v === undefined ? null : traceNum(v));
        const ok = line.length < TRACE_LINE_MAX && f.length === TRACE_FIELDS && /^\d+$/.test(f[0]) && /^\d{1,10}$/.test(f[1]) &&
            lat !== null && lon !== null && kn !== null && course !== null && Math.abs(lat) <= 90 && Math.abs(lon) <= 180 &&
            /^[A-Za-z0-9]{1,6}$/.test(f[4]);
        if (!ok) { out.skipped++; return; }
        out.rows.push({ line, utc: +f[1], lat, lon, grid: f[4], kn: kn < 0 ? null : kn, course: course < 0 ? null : course });
    });
    return out;
}
function traceKm(a, b) {
    const k = Math.PI / 180, dla = (b.lat - a.lat) * k, dlo = (b.lon - a.lon) * k;
    const h = Math.sin(dla / 2) ** 2 + Math.cos(a.lat * k) * Math.cos(b.lat * k) * Math.sin(dlo / 2) ** 2;
    return 6371 * 2 * Math.atan2(Math.sqrt(Math.min(h, 1)), Math.sqrt(Math.max(1 - h, 0)));
}
// Trips, newest first: a gap over gapS (or time going back) ends one; rows without UTC are left out; 2+ points.
function splitTrips(rows, gapS) {
    const trips = [];
    let cur = null;
    for (const r of rows) {
        if (!r.utc) continue;
        const last = cur && cur.rows[cur.rows.length - 1];
        if (!cur || r.utc < last.utc || r.utc - last.utc > gapS) {
            if (cur && cur.rows.length > 1) trips.push(cur);
            cur = { rows: [], km: 0, topKn: null };
        } else cur.km += traceKm(last, r);
        cur.rows.push(r);
        if (r.kn !== null && (cur.topKn === null || r.kn > cur.topKn)) cur.topKn = r.kn;
    }
    if (cur && cur.rows.length > 1) trips.push(cur);
    for (const t of trips) { t.startUtc = t.rows[0].utc; t.endUtc = t.rows[t.rows.length - 1].utc; }
    return trips.reverse();
}
const xmlEsc = (s) => String(s).replace(/[<>&"']/g, (c) => ({ "<": "&lt;", ">": "&gt;", "&": "&amp;", '"': "&quot;", "'": "&apos;" })[c]);
const isoUtc = (utc) => new Date(utc * 1000).toISOString().replace(".000Z", "Z");
function tripGpx(trip, name) {
    const pts = trip.rows.map((r) => `<trkpt lat="${r.lat.toFixed(6)}" lon="${r.lon.toFixed(6)}">${r.utc ? `<time>${isoUtc(r.utc)}</time>` : ""}</trkpt>`);
    return `<?xml version="1.0" encoding="UTF-8"?>\n<gpx version="1.1" creator="QRPickle" xmlns="http://www.topografix.com/GPX/1/1">\n` +
        `<trk><name>${xmlEsc(name)}</name><trkseg>\n${pts.join("\n")}\n</trkseg></trk>\n</gpx>\n`;
}
const tripCsv = (header, trip) => [header, ...trip.rows.map((r) => r.line)].join("\n") + "\n";
// The trip in a w x h box, north up, one scale both ways (longitude shortened by cos(latitude)), centred: as fit().
// The scale bar: the largest round step in km (or mi) at most maxPx long; null when nothing moved.
function traceScale(pxPerKm, miles, maxPx) {
    const perUnit = pxPerKm * (miles ? 1.609344 : 1);
    const step = [0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100, 200, 500].filter((st) => st * perUnit <= maxPx).pop();
    return perUnit > 0 && step ? { px: Math.round(step * perUnit), text: `${step} ${miles ? "mi" : "km"}` } : null;
}

function traceFit(pts, w, h) {
    const la = pts.map((p) => p.lat), lo = pts.map((p) => p.lon);
    const la0 = Math.min(...la), la1 = Math.max(...la), lo0 = Math.min(...lo), lo1 = Math.max(...lo);
    const kx = Math.cos((la0 + la1) / 2 * Math.PI / 180), wu = (lo1 - lo0) * kx, hu = la1 - la0;
    if (!(wu > 0) && !(hu > 0)) return pts.map(() => ({ x: w / 2, y: h / 2 }));
    const sc = !(wu > 0) ? h / hu : !(hu > 0) ? w / wu : Math.min(w / wu, h / hu);
    const ox = (w - wu * sc) / 2, oy = (h - hu * sc) / 2;
    return pts.map((p) => ({ x: ox + (p.lon - lo0) * kx * sc, y: h - oy - (p.lat - la0) * sc }));
}

if (typeof module !== "undefined") {
    module.exports = {normalize, search, route, menuFor, ledFor, makeStorage, needsText, ago, gpsQuality, readMarker, newerThan, uploadQuestion, fsImageProblem, PAGES, keepSpot, spotChoices, rating, fmtUnit, pskSorted, radarXY, radarLabels, CYD_PAGES, cloudState, inFirmware, pageShown, dataLink, qrzUrl, shotName, powerText, batterySummary, minutesText, dewPoint, seaLevel, feelsLike, condensation, histRows, pressureChange, parseTrace, splitTrips, tripGpx, tripCsv, traceFit, traceKm, traceScale};
}
