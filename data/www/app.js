// Escape text from the device (APRS messages arrive from the internet) before putting it
// into innerHTML (review 1.1).
function esc(v) {
    return String(v ?? "").replace(/[&<>"']/g, c => ({"&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;"}[c]));
}

// Secrets are never sent to the browser (review 1.3). Show that one is stored; leaving the
// field blank keeps it.
// Screen cycling: what can cycle comes from the CYD (GET /api/cycle_list, from core/cycle_list.h: the one
// list), [{id, name}] in its default order. A saved order lists ids; the entries it doesn't list follow in
// that default order (as config::parse_cycle_order on the device). Bit i of cycle_screens = id i.
let cycleList = [];
const cycleListReady = fetch("/api/cycle_list").then(r => r.json()).then(l => { cycleList = l; })
    .catch(err => console.error("Could not fetch the cycle list:", err));

function renderCycle(order, mask) {
    const ol = document.getElementById("cyc-order");
    if (!ol) return;
    const known = new Set(cycleList.map(e => e.id));
    const listed = String(order || "").split(",").filter(x => x !== "").map(Number).filter(id => known.has(id));
    const ids = [...new Set(listed), ...cycleList.map(e => e.id).filter(id => !listed.includes(id))];
    ol.innerHTML = ids.map(id => {
        const e = cycleList.find(x => x.id === id);
        // Not in this edition (/api/cycle_list "built": false): kept hidden, so its tick and place are saved as they are.
        return `<li data-id="${id}"${e.built === false ? ' class="hidden"' : ""}><label><input type="checkbox"${mask & (1 << id) ? " checked" : ""}> ${esc(e.name)}</label>` +
            `<button type="button" class="btn btn-secondary" aria-label="Move up" onclick="moveCycle(this, -1)">&uarr;</button>` +
            `<button type="button" class="btn btn-secondary" aria-label="Move down" onclick="moveCycle(this, 1)">&darr;</button></li>`;
    }).join("");
}

// WiFi networks (v0.3.5): up to 5 in the order the CYD tries them. Passwords are write-only: an empty one keeps
// the password the CYD has saved for the same network name.
const WIFI_MAX = 5;
let wifiRows = [];

function renderWifiList(list) {
    wifiRows = list.map(n => ({ ssid: n.ssid || "", password: "", set: !!n.password_set }));
    if (!wifiRows.length) wifiRows.push({ ssid: "", password: "", set: false });
    drawWifiRows();
}

function drawWifiRows() {
    const box = document.getElementById("wifi-list");
    if (!box) return;
    box.replaceChildren();
    wifiRows.forEach((r, i) => {
        const row = document.createElement("div");
        row.className = "wifi-row";
        const ssid = document.createElement("input");
        ssid.type = "text"; ssid.maxLength = 32; ssid.placeholder = `Network ${i + 1} name (SSID)`; ssid.value = r.ssid;
        ssid.oninput = () => { r.ssid = ssid.value; };
        const pw = document.createElement("input");
        pw.type = "password"; pw.maxLength = 63; pw.value = r.password;
        pw.placeholder = r.set ? "saved (leave blank to keep)" : "password";
        pw.oninput = () => { r.password = pw.value; };
        const button = (text, title, fn, off) => {
            const b = document.createElement("button");
            b.type = "button"; b.className = "btn btn-secondary"; b.textContent = text; b.title = title;
            b.disabled = !!off; b.onclick = fn;
            return b;
        };
        row.append(ssid, pw,
            button("↑", "Try earlier", () => moveWifiRow(i, -1), i === 0),
            button("↓", "Try later", () => moveWifiRow(i, 1), i === wifiRows.length - 1),
            button("Remove", "Remove this network", () => { wifiRows.splice(i, 1); drawWifiRows(); }, wifiRows.length === 1));
        box.append(row);
    });
    const add = document.getElementById("wifi-add");
    if (add) add.disabled = wifiRows.length >= WIFI_MAX;
}

function moveWifiRow(i, dir) {
    const j = i + dir;
    if (j < 0 || j >= wifiRows.length) return;
    [wifiRows[i], wifiRows[j]] = [wifiRows[j], wifiRows[i]];
    drawWifiRows();
}

function addWifiRow() {
    if (wifiRows.length >= WIFI_MAX) return;
    wifiRows.push({ ssid: "", password: "", set: false });
    drawWifiRows();
}

function wifiFirstValue() {
    const first = wifiRows.find(r => r.ssid.trim());
    return first ? { ssid: first.ssid, password: first.password } : {};
}

function wifiListValue() {
    // Names as typed (an SSID may start or end with a space); empty rows are left out.
    return wifiRows.filter(r => r.ssid.trim()).map(r => ({ ssid: r.ssid, password: r.password }));
}

// Weather source (v0.3.5): the OpenWeather key only matters with OpenWeather.
function onWxSourceChange() {
    const ow = getElementValue("cfg-wx-ow", true);
    const group = document.getElementById("apikey-group");
    if (group) group.style.opacity = ow ? "" : "0.5";
}

// Automatic time zone: the manual offset is only a fallback while ticked.
function onTzAutoToggle() {
    const el = document.getElementById("cfg-offset");
    if (el) el.disabled = getElementValue("cfg-tz-auto", true);
}

// The web console files against the firmware (v0.3.5): the filesystem build stamps the files with the firmware
// version (/api/status web_files; "" = files from before v0.3.5). Same rule as the CYD (core/web_files_rule.h).
function webFilesText(files, fw) {
    if (files == null || files === fw) return "";
    if (files === "") return `Web console files are from before v0.3.5, the firmware is ${fw}. Update littlefs.bin (System Info → Update).`;
    const [a, b] = [files, fw].map(v => v.replace(/^v/, "").split(".").map(Number));
    const newer = a[0] - b[0] || a[1] - b[1] || a[2] - b[2];
    return newer > 0 ? `Web console files are from ${files}, newer than the firmware ${fw}. Update the firmware (System Info → Update).`
                     : `Web console files are from ${files}, the firmware is ${fw}. Update littlefs.bin (System Info → Update).`;
}

function openSystemTab() {
    const b = document.querySelector('.tab-btn[data-tab="system"]');
    if (b) b.click();
}

// What the device reports once per page load (GET /api/status): the edition's options, the web files banner and
// System Info card, the weather service's time zone next to its box and the ground height in the altitude hint.
function showDeviceStatus() {
    fetch("/api/status").then(r => r.json()).then(s => {
        // The edition's options (v0.4): settings of a feature this firmware doesn't have are hidden (data-option),
        // still loaded and saved as they are. Firmware without the list (before v0.4) shows everything.
        if (Array.isArray(s.options))
            document.querySelectorAll("[data-option]").forEach(el => el.classList.toggle("hidden", !s.options.includes(el.dataset.option)));
        const warn = webFilesText(s.web_files, s.fw_version || "");
        document.getElementById("web-files-banner")?.classList.toggle("hidden", !warn);
        const wt = document.getElementById("web-files-text");
        if (wt) wt.textContent = warn ? "⚠ " + warn : "";
        const wc = document.getElementById("sys-web-files");
        if (wc) wc.textContent = s.web_files == null ? "--" : (s.web_files || "before v0.3.5") + (warn ? " (doesn't match the firmware)" : "");
        const tz = s.tz || {};
        let text = "";
        if (tz.known) {
            const m = Math.round((tz.offset_s || 0) / 60), a = Math.abs(m);
            const off = `UTC${m < 0 ? "-" : "+"}${Math.floor(a / 60)}:${String(a % 60).padStart(2, "0")}`;
            text = `: ${tz.name ? tz.name + " " : ""}(${off})`;
        }
        const n = document.getElementById("tz-auto-name");
        if (n) n.textContent = text;
        const wx = document.getElementById("sys-wx");  // OpenWeather without a key: the CYD uses Open-Meteo
        if (wx) wx.textContent = !s.wx ? "--" : s.wx.source + (s.wx.key_missing ? " (OpenWeather chosen, no key: add it in Advanced)" : "");
        const e = document.getElementById("alt-auto");
        if (e) e.textContent = s.wx && s.wx.elevation_m != null ? ` (${s.wx.elevation_m} m here)` : "";
    }).catch(() => {});
}

// Station altitude: an empty field means "not entered" (the CYD then estimates it); the device range-checks it.
function altitudeValue() {
    const v = String(getElementValue("cfg-alt") ?? "").trim();
    return v === "" ? { alt_set: false } : { alt_set: true, alt_m: Math.round(Number(v)) };
}

function cycleOrderValue() {
    const ol = document.getElementById("cyc-order");
    return ol ? [...ol.children].map(li => li.dataset.id).join(",") : "";
}

function cycleMaskValue() {
    const ol = document.getElementById("cyc-order");
    return ol ? [...ol.children].reduce((m, li) => m | (li.querySelector("input").checked ? 1 << +li.dataset.id : 0), 0) : 0;
}

function moveCycle(btn, dir) {
    const li = btn.closest("li"), ol = li.parentElement;
    // Past the next shown entry: entries this edition doesn't have stay hidden in between (renderCycle).
    const step = (el, next) => { do el = next ? el.nextElementSibling : el.previousElementSibling; while (el && el.classList.contains("hidden")); return el; };
    const prev = step(li, false), next = step(li, true);
    if (dir < 0 && prev) ol.insertBefore(li, prev);
    if (dir > 0 && next) ol.insertBefore(li, next.nextElementSibling);
}

// Secrets are write-only (review 1.3): the device says whether one is saved and, for 6+
// characters, its last 2 ("<key>_tail"); Clear sends "<key>_clear".
const SECRET_FIELDS = [["cfg-apikey", "apikey"],
                       ["cfg-hamalert-pass", "hamalert_pass"], ["cfg-aprs-pass", "aprs_pass"]];
const pendingClear = {};

function markSaved(id, isSet, tail) {
    const el = document.getElementById(id);
    delete pendingClear[id];
    if (el) el.placeholder = !isSet ? "" : tail ? `saved, ends in ••${tail} (leave blank to keep)` : "saved (leave blank to keep)";
}

function clearSecret(id) {
    const el = document.getElementById(id);
    if (!el) return;
    pendingClear[id] = true;
    el.value = "";
    el.placeholder = "will be cleared when you save";
}

// Backups and kept data never carry the tails (they are a hint for this page only).
function stripTails(obj) {
    if (obj && typeof obj === "object") for (const k of Object.keys(obj)) if (k.endsWith("_tail")) delete obj[k];
    return obj;
}

document.addEventListener("DOMContentLoaded", () => {
    initTabsEngine();
    loadCurrentConfig();
    
    // Core Background Telemetry Thread Poller Loop
    setInterval(() => {
        fetchSystemTelemetry();
        fetchAprsMessages();
    }, 3000);
});

// Defensive Value Mappers to safeguard against thread stalls
function setElementValue(id, value, isCheckbox = false) {
    const el = document.getElementById(id);
    if (!el) return; 
    if (isCheckbox) {
        el.checked = !!value;
    } else {
        el.value = value;
    }
}

function getElementValue(id, isCheckbox = false) {
    const el = document.getElementById(id);
    if (!el) return isCheckbox ? false : "";
    return isCheckbox ? el.checked : el.value;
}

// Helper to extract and mirror tool descriptors dynamically to the footer layout
function updateDynamicFooter(data) {
    const nameEl = document.getElementById("foot-name");
    const verEl = document.getElementById("foot-version");
    const authcallEl = document.getElementById("foot-authorcall"); // FIXED: Target the correct element ID

    if (nameEl && (data.app_name || data.fw_name)) {
        nameEl.innerText = data.app_name || data.fw_name;
    }

    if (verEl && (data.version || data.fw_version)) {
        verEl.innerText = data.version || data.fw_version;
    }

    // FIXED: Write the callsign to the correct element, falling back to the configured station callsign if author_call isn't present
    if (authcallEl && (data.author_call || data.callsign)) {
        authcallEl.innerText = data.author_call || data.callsign;
    }
}

// --- TAB SWITCHER INITIALIZATION VECTOR ---
function initTabsEngine() {
    const buttons = document.querySelectorAll(".tab-btn");
    buttons.forEach(btn => {
        btn.addEventListener("click", () => {
            const targetTab = btn.getAttribute("data-tab");
            
            document.querySelectorAll(".tab-btn").forEach(b => b.classList.remove("active"));
            btn.classList.add("active");
            
            document.querySelectorAll(".tab-content").forEach(content => {
                content.classList.remove("active");
                if (content.id === `tab-${targetTab}`) {
                    content.classList.add("active");
                }
            });
            
            if (targetTab === "system") { fetchSystemTelemetry(); refreshLogos(); fetchBoard(); fetchSd(true); }
            if (targetTab === "about") fetchAboutDetails();
            if (targetTab === "cloudota") fetchCloudOTADetails();
        });
    });
}

// --- SETTINGS FORM ---
// The Basic/Advanced form edits either the live device settings or, in profile edit mode, a
// stored profile. Keys are the device's (/api/config and profile files share one field table).
let editingProfile = null;

function fillForm(data) {
    setElementValue("cfg-callsign", data.callsign || "");
    setElementValue("cfg-host-name", data.host_name || "qrpickle");
    setElementValue("cfg-grid", data.grid || "");
    // Several WiFi networks (v0.3.5): the list in order; older firmware sends network 1 only.
    renderWifiList(data.wifi_list || (data.ssid ? [{ ssid: data.ssid, password_set: !!data.password_set }] : []));
    setElementValue("cfg-lat", data.lat ?? 12.97);
    setElementValue("cfg-lon", data.lon ?? 77.59);
    setElementValue("cfg-offset", data.offset ?? 5.5);
    setElementValue("cfg-brightness", data.brightness ?? 180);
    setElementValue("cfg-auto-bright", !!data.auto_bright, true);
    setElementValue("cfg-timeout", data.timeout ?? 5);
    setElementValue("cfg-cycle-en", !!data.cycle_en, true);
    setElementValue("cfg-cycle-s", data.cycle_s ?? 10);
    cycleListReady.then(() => renderCycle(data.cycle_order, data.cycle_screens ?? 127));
    setElementValue("cfg-theme", data.theme_id ?? 0);

    // Secrets are never sent to the browser (review 1.3): blank fields keep the stored value.
    for (const [id, key] of SECRET_FIELDS) {
        setElementValue(id, "");
        markSaved(id, data[key + "_set"], data[key + "_tail"]);
    }
    setElementValue("cfg-admin-pw", "");
    setElementValue("cfg-admin-pw2", "");

    setElementValue("cfg-aprs-en", data.aprs_en ? "1" : "0");
    setElementValue("cfg-psk-en", data.psk_en === false ? "0" : "1");
    setElementValue("cfg-psk-win", String(data.psk_win ?? 60));
    setElementValue("cfg-aprs-ssid", data.aprs_ssid ?? 0);
    setElementValue("cfg-aprs-icon", data.aprs_icn || "/[");
    setElementValue("cfg-aprs-cmt", data.aprs_cmt || "");
    setElementValue("cfg-aprs-watch", data.aprs_watch || "");

    const mask = data.fc_slots ?? 15;
    for (let i = 0; i < 8; i++) setElementValue(`fc-bit${i}`, (mask & (1 << i)) !== 0, true);

    const macros = Array.isArray(data.aprs_macros) ? data.aprs_macros : [];
    for (let i = 0; i < 5; i++) setElementValue(`cfg-mac${i}`, macros[i] || "");

    setElementValue("dx_url_p", data.dx_url_p || "");
    setElementValue("dx_port_p", data.dx_port_p ?? 7300);
    setElementValue("dx_url_s", data.dx_url_s || "");
    setElementValue("dx_port_s", data.dx_port_s ?? 7300);
    setElementValue("solar_url", data.solar_url || "");
    setElementValue("cfg-latlon-set", !!data.latlon_set, true);
    setElementValue("cfg-alt", data.alt_set ? data.alt_m : "");
    setElementValue(data.wx_src === 1 ? "cfg-wx-ow" : "cfg-wx-om", true, true);
    onWxSourceChange();
    setElementValue("cfg-tz-auto", !!data.tz_auto, true);
    onTzAutoToggle();
    showDeviceStatus();
    const groups = data.band_groups ?? 31;
    for (let i = 0; i < 5; i++) setElementValue(`bg-bit${i}`, (groups & (1 << i)) !== 0, true);
    const satCats = data.sat_categories ?? 15;
    for (let i = 0; i < 5; i++) setElementValue(`sat-bit${i}`, (satCats & (1 << i)) !== 0, true);
    setElementValue("sat-min-el", data.sat_min_el ?? 10);
    setElementValue("pass-alert-en", data.pass_alert_en ?? true, true);
    setElementValue("pass-alert-min", data.pass_alert_min ?? 30);
    setElementValue("space_url", data.space_url || "");
    fillUnits(data);
    checkLatLonGrid();
}

// Display units (#25): four selects behind one "Metric" tick box, plus the local clock. The tick
// box isn't a setting: it is ticked when all four units are metric (0).
const UNIT_FIELDS = [["cfg-unit-temp", "unit_temp"], ["cfg-unit-pres", "unit_pres"],
                     ["cfg-unit-wind", "unit_wind"], ["cfg-unit-dist", "unit_dist"]];
let deviceUnits = { unit_temp: 0, unit_pres: 0 };  // the live device's, for the System tab

function fillUnits(data) {
    for (const [id, key] of UNIT_FIELDS) setElementValue(id, data[key] ?? 0);
    setElementValue("cfg-clock", data.clock_12h ? "1" : "0");
    const metric = UNIT_FIELDS.every(([, key]) => !data[key]);
    setElementValue("cfg-metric", metric, true);
    document.getElementById("units-custom")?.classList.toggle("hidden", metric);
}

function onMetricToggle() {
    const metric = getElementValue("cfg-metric", true);
    if (metric) for (const [id] of UNIT_FIELDS) setElementValue(id, "0");
    document.getElementById("units-custom")?.classList.toggle("hidden", metric);
}

// Same conversions as src/core/units.cpp; the device reports metric.
function tempText(c) {
    if (c === undefined || c === null || c === "") return deviceUnits.unit_temp ? "--.- °F" : "--.- °C";
    return deviceUnits.unit_temp ? (c * 9 / 5 + 32).toFixed(1) + " °F" : Number(c).toFixed(1) + " °C";
}
function presText(hpa) {
    if (hpa === undefined || hpa === null || hpa === "") return deviceUnits.unit_pres ? "-- inHg" : "---- hPa";
    return deviceUnits.unit_pres ? (hpa * 0.029530).toFixed(2) + " inHg" : Number(hpa).toFixed(0) + " hPa";
}

// Everything except the admin password, which profiles never hold.
function collectForm() {
    let forecastMask = 0;
    for (let i = 0; i < 8; i++) {
        if (getElementValue(`fc-bit${i}`, true)) forecastMask |= (1 << i);
    }
    const macros = [];
    for (let i = 0; i < 5; i++) macros.push(getElementValue(`cfg-mac${i}`));
    let bandGroups = 0;
    for (let i = 0; i < 5; i++) {
        if (getElementValue(`bg-bit${i}`, true)) bandGroups |= (1 << i);
    }

    const form = {
        callsign: getElementValue("cfg-callsign"),
        host_name: getElementValue("cfg-host-name").trim().toLowerCase(),
        grid: getElementValue("cfg-grid"),
        wifi_list: wifiListValue(),
        ...wifiFirstValue(),  // older firmware knows only network 1 (new web files first); wifi_list wins on v0.3.5
        apikey: getElementValue("cfg-apikey"),
        lat: parseFloat(getElementValue("cfg-lat")),
        lon: parseFloat(getElementValue("cfg-lon")),
        offset: parseFloat(getElementValue("cfg-offset")),
        brightness: parseInt(getElementValue("cfg-brightness")),
        auto_bright: getElementValue("cfg-auto-bright", true),
        theme_id: parseInt(getElementValue("cfg-theme")),
        timeout: parseInt(getElementValue("cfg-timeout")),
        cycle_en: getElementValue("cfg-cycle-en", true),
        cycle_s: parseInt(getElementValue("cfg-cycle-s")) || 10,
        cycle_screens: cycleMaskValue() || 127,
        cycle_order: cycleOrderValue(),
        fc_slots: forecastMask,
        dx_url_p: getElementValue("dx_url_p"),
        dx_port_p: parseInt(getElementValue("dx_port_p")),
        dx_url_s: getElementValue("dx_url_s"),
        dx_port_s: parseInt(getElementValue("dx_port_s")),
        solar_url: getElementValue("solar_url").trim(),
        latlon_set: getElementValue("cfg-latlon-set", true),
        ...altitudeValue(),
        wx_src: getElementValue("cfg-wx-ow", true) ? 1 : 0,
        tz_auto: getElementValue("cfg-tz-auto", true),
        band_groups: bandGroups || 31,  // the device also refuses "none"
        sat_categories: [0, 1, 2, 3, 4].reduce((m, i) => m | (getElementValue(`sat-bit${i}`, true) ? 1 << i : 0), 0) || 15,
        sat_min_el: parseInt(getElementValue("sat-min-el")) || 0,
        pass_alert_en: getElementValue("pass-alert-en", true),
        pass_alert_min: parseInt(getElementValue("pass-alert-min")) || 30,
        space_url: getElementValue("space_url").trim(),
        aprs_en: getElementValue("cfg-aprs-en") === "1",
        psk_en: getElementValue("cfg-psk-en") === "1",
        psk_win: parseInt(getElementValue("cfg-psk-win")) || 60,
        aprs_pass: getElementValue("cfg-aprs-pass"),
        aprs_ssid: parseInt(getElementValue("cfg-aprs-ssid")),
        aprs_icn: getElementValue("cfg-aprs-icon"),
        aprs_cmt: getElementValue("cfg-aprs-cmt"),
        aprs_watch: getElementValue("cfg-aprs-watch"),
        aprs_macros: macros,
        hamalert_pass: getElementValue("cfg-hamalert-pass"),
        clock_12h: getElementValue("cfg-clock") === "1"
    };
    for (const [id, key] of UNIT_FIELDS) form[key] = parseInt(getElementValue(id)) || 0;
    for (const [id, key] of SECRET_FIELDS) if (pendingClear[id]) form[key + "_clear"] = true;
    return form;
}

function loadCurrentConfig() {
    fetch("/api/config")
        .then(res => res.json())
        .then(data => {
            updateDynamicFooter(data);
            deviceUnits = { unit_temp: data.unit_temp ?? 0, unit_pres: data.unit_pres ?? 0 };
            if (!editingProfile) fillForm(data);
            fetchProfilesList();
        })
        .catch(err => console.error("Could not fetch device configuration variables:", err));
}

function saveActiveConfig() {
    if (editingProfile) { saveFormToProfile(); return; }
    const payload = collectForm();

    // The device name: the firmware would quietly keep the old one (config::normalize_host_name), so say why.
    if (!/^[a-z0-9]([a-z0-9-]{0,30}[a-z0-9])?$/.test(payload.host_name || "qrpickle")) {
        alert('Device name: 1-32 letters, digits and "-" (not first or last), for example shack-cyd.');
        return;
    }

    // Same rules as config::sanitize(): 8-16 printable characters, no spaces.
    const adminPw = getElementValue("cfg-admin-pw");
    if (adminPw || getElementValue("cfg-admin-pw2")) {
        if (adminPw !== getElementValue("cfg-admin-pw2")) { alert("The two admin passwords do not match."); return; }
        if (!/^[\x21-\x7E]{8,16}$/.test(adminPw)) { alert("Admin password: 8-16 characters, no spaces."); return; }
        payload.admin_pw = adminPw;
    }

    fetch("/api/config/save", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(payload)
    })
    .then(async res => {
        if (!res.ok) { alert("Server rejected update payload."); return; }
        const reply = await res.json().catch(() => ({}));
        let msg = payload.admin_pw
            ? "Configuration saved. The admin password has changed: your browser will ask you to log in again (user \"admin\")."
            : "Configuration saved successfully to NVS memory!";
        // New WiFi details: the device restarts to join the network (its address may change).
        if (reply.restart) msg += "\n\nThe WiFi settings changed: the device restarts now to join the network. " +
            "Its new address is on the Network screen.";
        alert(msg);
    })
    .then(() => loadCurrentConfig())
    .catch(err => alert("Transmission line error saving configuration parameters: " + err));
}

function fetchSystemTelemetry() {
    const sysTab = document.getElementById("tab-system");
    if (!sysTab || !sysTab.classList.contains("active")) return;

    fetch("/api/status") 
        .then(res => res.json())
        .then(data => {
            updateDynamicFooter(data);
            document.getElementById("sys-uptime").innerText = (data.uptime || 0) + "s";
            document.getElementById("sys-heap").innerText = (data.heap || 0).toLocaleString() + " B"; 
            document.getElementById("sys-rssi").innerText = (data.rssi || 0) + " dBm";
            // The name in use (it may end in -<mac> if another device had it) and the address, which always works.
            document.getElementById("sys-address").innerText =
                (data.mdns_name ? `http://${data.mdns_name}.local  ` : "") +
                `(${data.ip && data.ip !== "0.0.0.0" ? data.ip : location.hostname})`;  // on the hotspot: the address in use
            document.getElementById("sys-temp").innerText = tempText(data.temp);
            document.getElementById("sys-humidity").innerText = (data.humidity ?? "--.-") + " %";
            document.getElementById("sys-pressure").innerText = presText(data.pressure);

            document.getElementById("sys-lib-lvgl").innerText = data.ver_lvgl || "v9.x";
            document.getElementById("sys-lib-json").innerText = data.ver_json || "v7.x";
            document.getElementById("sys-lib-core").innerText = data.ver_core || "v6.x";
            document.getElementById("sys-lib-idf").innerText = data.ver_idf || "v5.x";
        })
        .catch(err => console.warn("Polling dropped telemetry. Re-syncing line link...", err));
}

// --- BOARD (System Info) ---
// /api/board says which board this is and how it was found; /boards.json is the board list
// (boards/boards.toml). The choice is saved with POST /api/board and restarts the CYD.
let boardInfo = null;
let boardList = null;

function boardStatusText(s) {
    return s === "tested" ? "Tested" : s === "reported" ? "Reported working" : "Untested";
}

const BOARD_DECISIONS = {
    detected: "Detected from the screen",
    chosen: "Your choice",
    anyway: "Your choice (kept despite the warning)",
    mismatch: "Your choice (the screen disagrees)",
    upgrade: "Kept from v0.3.1 (confirm on the CYD)",
    ambiguous: "Not sure: several boards possible",
    unknown: "Not recognised",
};

// SD card (v0.3.6): /api/sd (cached details), /api/sd/screenshot, /api/sd/list, /api/sd/file?name=
let sdLast = "";
function sdSizeText(mb) { return mb >= 1024 ? (mb / 1024).toFixed(1) + " GB" : mb + " MB"; }
async function fetchSd(refresh) {
    const el = document.getElementById("sd-summary");
    try {
        if (refresh) {  // the CYD reads the card on its main loop: ask, then read the result a moment later
            await fetch("/api/sd?refresh=1");
            await new Promise(res => setTimeout(res, 1500));
        }
        const s = await (await fetch("/api/sd")).json();
        const ok = s.slot && s.present;
        el.textContent = !s.slot ? "This board has no SD card slot" : !s.present ? "No card found (QRPickle reads FAT32 cards)" :
            `${sdSizeText(s.free_mb)} free of ${sdSizeText(s.total_mb)}${s.fat ? " (" + s.fat + ")" : ""}, ` +
            `${s.files} screenshot${s.files === 1 ? "" : "s"}`;
        sdLast = s.last_ok ? s.last : "";
        document.getElementById("sd-shot").disabled = !ok;
        document.getElementById("sd-list-btn").disabled = !ok;
        document.getElementById("sd-latest").disabled = !ok || !(s.files > 0);
        return s;
    } catch (e) {
        el.textContent = "--";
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
async function sdScreenshot() {
    const msg = document.getElementById("sd-msg");
    const before = sdLast;
    msg.textContent = "Taking a screenshot...";
    const r = await fetch("/api/sd/screenshot", { method: "POST" }).catch(() => null);
    if (!r || !r.ok) { msg.textContent = "The CYD didn't take the request."; return; }
    for (let i = 0; i < 10; i++) {  // the main loop takes it within a second or two
        await new Promise(res => setTimeout(res, 1000));
        const s = await fetchSd();
        if (s && s.last_ok && s.last !== before) { msg.textContent = `Saved ${s.last}`; return; }
    }
    msg.textContent = "No new screenshot: see the CYD's title bar.";
}
async function sdList() {
    const ul = document.getElementById("sd-list"), msg = document.getElementById("sd-msg");
    const r = await fetch("/api/sd/list").catch(() => null);
    if (!r || !r.ok) { msg.textContent = r && r.status === 503 ? "The card is busy or memory is short: try again in a minute." : "The card couldn't be read."; return; }
    const d = await r.json();
    // Newest first; each link shows the time from the name (qrpickle-20261204T200923-v0.3.6.bmp).
    const label = f => {
        const m = /^qrpickle-(\d{4})(\d\d)(\d\d)T(\d\d)(\d\d)(\d\d)(-\d+)?-(.+)\.bmp$/i.exec(f);
        return m ? `${m[1]}-${m[2]}-${m[3]} ${m[4]}:${m[5]}:${m[6]}${m[7] || ""} <span class="hint">${esc(m[8])}</span>` : esc(f);
    };
    ul.innerHTML = d.files.length ? d.files.slice().reverse().map(f => `<li><a href="/api/sd/file?name=${encodeURIComponent(f)}" ` +
        `download="${esc(f)}" title="${esc(f)}">${label(f)}</a></li>`).join("") : "<li>No screenshots yet</li>";
    if (d.total > d.files.length) ul.innerHTML += `<li class="hint">${d.total - d.files.length} older ones are on the card</li>`;
    ul.classList.remove("hidden");
    msg.textContent = "";
}
async function sdDownloadLatest() {
    if (sdLast) return sdDownload(sdLast);
    const r = await fetch("/api/sd/list").catch(() => null);
    const d = r && r.ok ? await r.json() : null;
    if (d && d.files.length) sdDownload(d.files[d.files.length - 1]);
    else document.getElementById("sd-msg").textContent = "No screenshot found.";
}

async function fetchBoard() {
    try {
        const [b, list] = await Promise.all([
            fetch("/api/board", { cache: "no-store" }).then(r => r.json()),
            boardList ? boardList : fetch("/boards.json").then(r => r.json()).catch(() => ({ boards: [] })),
        ]);
        boardInfo = b;
        boardList = list;
        renderBoard();
    } catch (e) {
        console.warn("Board details unavailable", e);
    }
}

function renderBoard() {
    const b = boardInfo;
    if (!b) return;
    document.getElementById("board-model").innerText = b.name || b.model || "--";
    document.getElementById("board-status").innerText = boardStatusText(b.status);
    document.getElementById("board-decision").innerText = BOARD_DECISIONS[b.decision_code] || b.decision || "--";
    document.getElementById("board-ids").innerText = b.readable ? [b.rddid, b.rdid4, b.rdid4_indexed].join(" / ") : "No answer";
    // What the CYD found at boot (hw/inventory): "bme280-76" -> "BME280 at 0x76".
    const sensor = String(b.sensor || "");
    document.getElementById("board-sensor").innerText =
        sensor.startsWith("bme280-") ? `BME280 at 0x${sensor.slice(7)}` : sensor === "none" ? "not found" : "--";

    const sel = document.getElementById("board-select");
    sel.innerHTML = '<option value="auto">Auto-detect (recommended)</option>' +
        (boardList.boards || []).filter(x => x.selectable !== false)
            .map(x => `<option value="${esc(x.id)}">${esc(x.name)} (${esc(boardStatusText(x.status).toLowerCase())})</option>`).join("");
    const setting = (b.setting || "auto").replace(/!$/, "");
    sel.value = [...sel.options].some(o => o.value === setting) ? setting : "auto";

    const report = '<button class="btn" onclick="toggleBoardReport(true)">Report this board</button>';
    let html = "";
    if (b.warn_mismatch) {
        html = `You chose <b>${esc(b.name)}</b>, but the screen reports a different chip. It may not work: check the number ` +
               `printed on the back of the board.<br><button class="btn" onclick="postBoard('${esc(b.id)}!')">Use it anyway</button>` +
               `<button class="btn" onclick="postBoard('auto')">Use the detected board</button>`;
    } else if (b.decision_code === "ambiguous" || b.decision_code === "unknown") {
        const maybe = (b.candidates || []).length ? ` It could be: ${b.candidates.map(esc).join(", ")}.` : "";
        html = `This board wasn't recognised for certain, so touch and the sensor are off.${maybe} Choose it below ` +
               `(check the number on the back), then please report how it works.<br>${report}`;
    } else if (b.status !== "tested") {
        html = `This board hasn't been tested yet. Please tell us how it works: it takes a minute.<br>${report}`;
    }
    if ((b.unread_try || []).length)  // the splash's suggestion (v0.3.6)
        html += (html ? "<br>" : "") + `The screen didn't answer its ID read, so QRPickle can't tell some boards apart. ` +
                `If the picture is wrong, try ${b.unread_try.map(esc).join(" or ")} below, then please report which one works.`;
    if (b.setting_unknown) html += (html ? "<br>" : "") + "The saved board setting named a board this firmware doesn't know; it was ignored.";
    if (b.touch_note) html += (html ? "<br>" : "") + `${esc(b.touch_note)}: use this web console for settings.`;
    const note = document.getElementById("board-note");
    note.innerHTML = html;
    note.classList.toggle("hidden", !html);
    renderTouchCal(b.touch_cal);
}

// Touch calibration (resistive boards only): the values in use and the two actions.
function renderTouchCal(tc) {
    const card = document.getElementById("board-touch");
    card.classList.toggle("hidden", !(tc && tc.resistive));
    if (!tc || !tc.resistive) return;
    const swap = tc.swap ? ", axes exchanged" : "";
    document.getElementById("board-touch-val").innerText =
        `x ${tc.x_min}…${tc.x_max}   y ${tc.y_min}…${tc.y_max}${swap}   (${tc.calibrated ? "calibrated" : "board values"})`;
    document.getElementById("board-touch-reset-btn").disabled = !tc.calibrated;
}

async function touchPost(path, okText) {
    const msg = document.getElementById("board-touch-msg");
    try {
        const res = await fetch(path, { method: "POST" });
        msg.innerText = res.ok ? okText : res.status === 409 ? "This board's touch doesn't need calibrating."
                                                           : `The CYD refused (HTTP ${res.status}).`;
    } catch (e) {
        msg.innerText = "The CYD didn't answer.";
    }
}

async function touchCalibrate() {
    const before = JSON.stringify(boardInfo && boardInfo.touch_cal);
    await touchPost("/api/touch/calibrate", "The calibration screen is open on the CYD.");
    // Show the new values once they are saved there (the screen gives up without a touch; touch_cal.cpp).
    for (let i = 0; i < 24; i++) {
        await new Promise(r => setTimeout(r, 5000));
        await fetchBoard();
        if (JSON.stringify(boardInfo && boardInfo.touch_cal) !== before) {
            document.getElementById("board-touch-msg").innerText = "Saved on the CYD.";
            return;
        }
    }
}

async function touchReset() {
    await touchPost("/api/touch/reset", "Back to the board's values.");
    setTimeout(fetchBoard, 500);
}

async function postBoard(value) {
    const msg = document.getElementById("board-msg");
    const btn = document.getElementById("board-save-btn");
    btn.disabled = true;
    try {
        const res = await fetch("/api/board", { method: "POST", headers: { "Content-Type": "application/json" },
                                                body: JSON.stringify({ board: value }) });
        const j = await res.json().catch(() => ({}));
        if (!res.ok) {
            msg.innerText = j.status === "unknown_board" ? "The CYD doesn't know that board." : `The CYD refused (HTTP ${res.status}).`;
        } else if (j.restart) {
            msg.innerText = "Saved. The CYD restarts now…";
            msg.innerText = (await waitForDevice()) ? "The CYD is back." : "The CYD hasn't come back yet: reload this page in a minute.";
            await fetchBoard();
        } else {
            msg.innerText = "Saved (unchanged).";
        }
    } catch (e) {
        msg.innerText = "The CYD didn't answer.";
    }
    btn.disabled = false;
}

function saveBoard() {
    let value = document.getElementById("board-select").value;
    // Saving the same board again keeps an accepted warning ("<id>!").
    if (boardInfo && boardInfo.setting === value + "!") value = boardInfo.setting;
    postBoard(value);
}

function toggleBoardReport(show) {
    const card = document.getElementById("board-report");
    const open = show === undefined ? card.classList.contains("hidden") : show;
    card.classList.toggle("hidden", !open);
    if (!open || !boardInfo) return;
    const a = autoFromBoard(boardInfo);
    const rows = [["Firmware", a.fw], ["Board QRPickle used", boardInfo.name || a.board], ["How it was found", BOARD_DECISIONS[a.decision] || a.decision],
                  ["Screen ID answers", a.ids],
                  ["Touch probes", a.touch === "-1.-1.-1" ? "not needed" : a.touch]];
    if (a.cal) rows.push(["Touch calibration", a.cal === "board" ? "board values" : a.cal === "none" ? "not needed" : a.cal]);
    if (a.sensor) rows.push(["Sensor found", a.sensor === "none" ? "none" : a.sensor.replace("bme280-", "BME280 at 0x")]);
    document.getElementById("board-report-auto").innerHTML = rows.map(([k, v]) => `<dt>${esc(k)}</dt><dd>${esc(v)}</dd>`).join("");
    const box = document.getElementById("board-works");
    if (!box.querySelector("select")) {
        box.insertAdjacentHTML("beforeend", answersHtml());
        box.addEventListener("change", updateBoardReportButton);
    }
    updateBoardReportButton();
    card.scrollIntoView({ behavior: "smooth", block: "nearest" });
}

// The report opens only when every item has its own answer.
function updateBoardReportButton() {
    const missing = missingAnswers(readAnswers(document.getElementById("board-report")));
    document.getElementById("board-report-open").disabled = missing.length > 0;
    document.getElementById("board-report-missing").textContent = missing.length ? `Still to answer: ${missing.join(", ")}` : "";
}

function openBoardReport() {
    const answers = readAnswers(document.getElementById("board-report"));
    if (missingAnswers(answers).length) return updateBoardReportButton();
    const url = reportUrl(autoFromBoard(boardInfo), {
        back: document.getElementById("board-back").value.trim(),
        ...answers,
        notes: document.getElementById("board-notes").value,
    });
    window.open(url, "_blank", "noopener");
}

function fetchAboutDetails() {
    fetch("/api/about")
        .then(res => res.ok ? res.text() : "No details recorded on disk flash.")
        .then(text => {
            try {
                // If endpoint returns structured payload layout, parse variables cleanly
                const data = JSON.parse(text);
                updateDynamicFooter(data);
                document.getElementById("about-bin").innerText = data.description || text;
            } catch (e) {
                document.getElementById("about-bin").innerText = text;
            }
            
            // FIXED: Retains raw hardcoded link targets definitions and parameters securely
            const link = document.getElementById("foot-link");
            if (link) { link.href = "https://ham.bharathpalavalli.com/"; }
        });
}

// --- FAIL-SAFE OTA MAINTENANCE TRANSFERS ---
async function executeWirelessOTA() {
    const target = document.getElementById("ota-target").value;
    const fileInput = document.getElementById("ota-file-input");
    
    if (fileInput.files.length === 0) {
        alert("Please pick a valid compiled payload file binary target first.");
        return;
    }

    const file = fileInput.files[0];
    const formData = new FormData();
    formData.append("update", file);

    const progressContainer = document.getElementById("ota-progress-container");
    const progressBar = document.getElementById("ota-progress-bar");
    const pctLabel = document.getElementById("ota-pct-lbl");
    const statusLabel = document.getElementById("ota-status-lbl");

    progressContainer.classList.remove("hidden");
    let keep = null;
    if (target === "filesystem") {
        statusLabel.innerText = "Saving profiles and logos before the update...";
        try { keep = await collectKeep(); } catch (e) {
            if (e.message === "cancelled") {  // the passwords and keys couldn't be kept and the user stopped
                progressContainer.classList.add("hidden");
                return;
            }
            if (!confirm("Profiles and logos could not be read (" + e + "). Update anyway? They will be erased.")) {
                progressContainer.classList.add("hidden");
                return;
            }
        }
    }
    statusLabel.innerText = "Uploading payload packages to file server...";

    const xhr = new XMLHttpRequest();
    xhr.open("POST", `/api/system/update?target=${target}`, true); 

    xhr.upload.addEventListener("progress", (e) => {
        if (e.lengthComputable) {
            const percentage = Math.round((e.loaded / e.total) * 100);
            progressBar.style.width = percentage + "%";
            pctLabel.innerText = percentage + "%";
            if (percentage === 100) statusLabel.innerText = "Burning layout configurations to flash sectors... Do NOT power down.";
        }
    });

    xhr.onreadystatechange = () => {
        if (xhr.readyState === 4) {
            if (xhr.status === 200) {
                if (keep) {
                    const n = Object.keys(keep.profiles).length, l = Object.keys(keep.logos).length;
                    statusLabel.innerText = `Waiting for the device to restart, then restoring ${n} profile(s) and ${l} logo(s)...`;
                    waitForDevice().then(async up => {
                        const failed = up ? await restoreKeep(keep) : ["device did not come back"];
                        if (failed.length) {
                            alert("Restore incomplete: " + failed.join(", ") + ". Your profiles and logos are downloaded as a file; restore it under Profiles" +
                                  (failed.some(f => f.includes("profile list is full")) ? " after deleting profiles to make room." : "."));
                            offerKeepDownload(keep);
                        } else {
                            alert(`Filesystem updated; ${n} profile(s) and ${l} logo(s) restored.`);
                        }
                        progressContainer.classList.add("hidden");
                    });
                    return;
                }
                statusLabel.innerText = "Upload completed! Rebooting hardware processor core...";
                alert("OTA patch successfully written. The device will now flash reboot.");
                triggerReboot();
            } else {
                statusLabel.innerText = "OTA Transaction Rejection.";
                alert("The server refused the file block link: " + xhr.responseText);
                progressContainer.classList.add("hidden");
            }
        }
    };

    xhr.send(formData);
}

function togglePass(id) {
    const input = document.getElementById(id);
    if (input) input.type = input.type === "password" ? "text" : "password";
}

function triggerReboot() {
    fetch("/api/system/reboot", { method: "POST" })
        .then(() => alert("Reboot signal issued! Reconnecting portal once server initialization pass returns online."))
        .catch(() => alert("Dispatched hardware loop core reset successfully."));
}

// --- PROFILE LAYOUT MANAGER STORAGE PIPELINE ---
// --- PROFILES ---
const PROFILE_NAME_RE = /^[A-Za-z0-9_-]{1,24}$/;

function fetchProfilesList() {
    return fetch("/api/profiles")
        .then(res => res.json())
        .then(data => {
            const dropdown = document.getElementById("profile-select");
            if (!dropdown) return [];
            dropdown.innerHTML = '<option value="">-- No Profile Selected --</option>';
            if (Array.isArray(data)) {
                data.forEach(pName => {
                    dropdown.innerHTML += `<option value="${esc(pName)}">${esc(pName)}</option>`;
                });
            }
            handleProfileSelectionChange();
            return Array.isArray(data) ? data : [];
        });
}

function handleProfileSelectionChange() {
    const selected = !!document.getElementById("profile-select").value;
    document.querySelectorAll(".profile-needs-selection").forEach(b => b.disabled = !selected);
}

function postProfile(name, config, restore = false) {
    return fetch("/api/profiles/save", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ name, config, restore })
    });
}

// The CYD keeps a limited number of profiles (v0.4): a new one past it is answered 409 {"status":"full","max":N}.
async function profileFullText(res) {
    if (res.status !== 409) return null;
    const max = (await res.json().catch(() => ({}))).max;
    return `The CYD keeps at most ${max || "a few"} profiles: delete one first.`;
}

function saveProfile() {
    const pName = document.getElementById("new-profile-name").value.trim();
    if (!PROFILE_NAME_RE.test(pName)) { alert("Profile name: 1-24 letters, digits, - or _ (no spaces)."); return; }
    // Blank secret fields take the device's current ones.
    postProfile(pName, collectForm())
        .then(async res => {
            if (!res.ok) { alert(await profileFullText(res) || "Server rejected the profile."); return; }  // the name stays
            alert(`Profile "${pName}" saved.`);
            document.getElementById("new-profile-name").value = "";
            fetchProfilesList();
        })
        .catch(err => alert("Error saving the profile: " + err));
}

function applySelectedProfile() {
    const pName = document.getElementById("profile-select").value;
    if (!pName || !confirm(`Apply profile "${pName}" to the device now?`)) return;
    fetch(`/api/profiles/load?name=${encodeURIComponent(pName)}`, { method: "POST" })
        .then(res => res.ok ? alert("Profile applied. Reloading the settings... If the profile has a different WiFi network, the device restarts to join it.") : alert("Profile could not be applied."))
        .then(() => window.location.reload());
}

function editSelectedProfile() {
    const pName = document.getElementById("profile-select").value;
    if (!pName) return;
    fetch(`/api/profiles/get?name=${encodeURIComponent(pName)}`)
        .then(res => { if (!res.ok) throw new Error("not found"); return res.json(); })
        .then(data => {
            editingProfile = pName;
            fillForm(data);
            document.getElementById("profile-edit-name").innerText = pName;
            document.getElementById("profile-edit-banner").classList.remove("hidden");
            document.querySelectorAll(".admin-pw-group, .device-only").forEach(el => el.classList.add("hidden"));
            document.getElementById("btn-save-config").innerText = "Save to Profile";
            document.querySelector('.tab-btn[data-tab="basic"]').click();
        })
        .catch(err => alert("Could not load the profile: " + err));
}

function stopEditingProfile() {
    editingProfile = null;
    document.getElementById("profile-edit-banner").classList.add("hidden");
    document.querySelectorAll(".admin-pw-group, .device-only").forEach(el => el.classList.remove("hidden"));
    document.getElementById("btn-save-config").innerText = "Save Configuration";
    loadCurrentConfig();
}

function saveFormToProfile() {
    const pName = editingProfile;
    // Blank secret fields keep the profile's own ones.
    postProfile(pName, collectForm())
        .then(res => {
            if (!res.ok) { alert("Server rejected the profile changes."); return; }
            alert(`Profile "${pName}" saved. The device settings are unchanged.`);
            stopEditingProfile();
        })
        .catch(err => alert("Error saving the profile: " + err));
}

function deleteSelectedProfile() {
    const pName = document.getElementById("profile-select").value;
    if (!pName || !confirm(`Delete profile "${pName}"?`)) return;
    fetch(`/api/profiles/delete?name=${encodeURIComponent(pName)}`, { method: "POST" })
        .then(res => res.ok ? null : alert("Profile could not be deleted."))
        .then(() => fetchProfilesList());
}

// --- SPLASH LOGOS (logo.js converts; the device checks and stores) ---
const pendingLogos = { left: null, right: null };

async function refreshLogos() {
    try {
        const s = await (await fetch("/api/logos")).json();
        for (const side of ["left", "right"]) {
            const el = document.getElementById(`logo-state-${side}`);
            if (el) el.textContent = s[side] && s[side].custom ? `custom, ${s[side].w} x ${s[side].h}` : "built-in";
        }
    } catch (e) { /* device busy: leave "--" */ }
}

function pickLogo(side, input) {
    const file = input.files[0];
    if (!file) return;
    const reader = new FileReader();  // data: URL (the CSP allows data: images, not blob:)
    reader.onload = () => {
        const img = new Image();
        img.onload = () => {
            const { w, h } = logoFitBox(img.naturalWidth || 60, img.naturalHeight || 60);
            const c = document.createElement("canvas");
            c.width = w; c.height = h;
            const ctx = c.getContext("2d");
            ctx.imageSmoothingQuality = "high";
            ctx.drawImage(img, 0, 0, w, h);
            const rgba = ctx.getImageData(0, 0, w, h).data;
            pendingLogos[side] = logoEncode(rgba, w, h);
            for (const tone of ["dark", "light"]) {
                const p = document.getElementById(`logo-prev-${side}-${tone}`).getContext("2d");
                p.clearRect(0, 0, 60, 60);
                p.drawImage(c, Math.floor((60 - w) / 2), Math.floor((60 - h) / 2));
            }
            document.getElementById(`logo-up-${side}`).disabled = false;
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

async function uploadLogo(side) {
    if (!pendingLogos[side]) return;
    try {
        await postLogo(side, pendingLogos[side]);
        alert("Logo saved. It shows from the next restart.");
    } catch (e) {
        alert("Logo not saved: " + e.message);
    }
    refreshLogos();
}

async function deleteLogo(side) {
    if (!confirm(`Use the built-in ${side} logo again?`)) return;
    await fetch(`/api/logos/delete?side=${side}`, { method: "POST" });
    refreshLogos();
}

// Shows the start screen with the uploaded logos on the device for 10 s (no restart).
async function previewSplash() {
    const btn = document.getElementById('splash-preview-btn');
    const msg = document.getElementById('splash-preview-msg');
    btn.disabled = true;
    try {
        const res = await fetch('/api/splash/preview', {method: 'POST'});
        msg.innerText = res.ok ? 'Showing on the device for 10 seconds.' : res.status === 409 ? 'A preview is already showing.' :
                                                                                                `The device refused (HTTP ${res.status}).`;
    } catch (e) {
        msg.innerText = 'The device didn\'t answer.';
    }
    setTimeout(() => {
        btn.disabled = false;
        msg.innerText = '';
    }, 10000);
}

const b64 = bytes => btoa(String.fromCharCode(...bytes));
const unb64 = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));

// Profiles and logos live in LittleFS: a filesystem update erases them. Read them first (profiles
// as the API gives them: without their own secrets) and write them back after the restart.
async function collectKeep() {
    const keep = { profiles: {}, logos: {} };
    for (const name of await fetchProfilesList()) {
        const res = await fetch(`/api/profiles/get?name=${encodeURIComponent(name)}`);
        if (res.ok) keep.profiles[name] = stripTails(await res.json());
    }
    for (const side of ["left", "right"]) {
        const res = await fetch(`/api/logos/get?side=${side}`);
        if (res.ok) keep.logos[side] = b64(new Uint8Array(await res.arrayBuffer()));
    }
    // The profiles' own passwords and keys, sealed by the CYD with its own key (they never leave it readable).
    const sec = await fetch("/api/backup/secrets?device=1", { method: "POST", headers: { "Content-Type": "application/json" }, body: "{}" });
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
        const res = await fetch("/api/backup/restore?device=1", {
            method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ secrets: keep.secrets })
        });
        if (!res.ok) failed.push("the profiles' passwords and keys");
        else for (const m of (await res.json().catch(() => ({}))).missing || []) if (!refused.includes(m)) failed.push(`passwords and keys of profile ${m}`);
    }
    return failed;
}

function offerKeepDownload(keep) {
    const { secrets, ...rest } = keep;  // sealed with the CYD's own key: no use in a file
    const kept = { format: "qrpickle-backup", version: 1, created: new Date().toISOString(), settings: null, ...rest };
    const a = document.createElement("a");
    a.href = URL.createObjectURL(new Blob([JSON.stringify(kept, null, 2)], { type: "application/json" }));
    a.download = `qrpickle-kept-${new Date().toISOString().slice(0, 10)}.json`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

async function waitForDevice(maxMs = 120000) {
    const end = Date.now() + maxMs;
    await new Promise(r => setTimeout(r, 15000));  // the device restarts after the upload
    while (Date.now() < end) {
        try { if ((await fetch("/api/status", { cache: "no-store" })).ok) return true; } catch (e) { /* not up yet */ }
        await new Promise(r => setTimeout(r, 3000));
    }
    return false;
}

// Backup: settings + all profiles as the device reports them (secrets masked, review 1.3). With
// "Include passwords and keys", the CYD adds them sealed with the passphrase (/api/backup/secrets).
async function downloadBackup() {
    const withSecrets = document.getElementById("backup-secrets").checked;
    const pass = document.getElementById("backup-pass").value;
    if (withSecrets) {
        if (pass !== document.getElementById("backup-pass2").value) { alert("The two passphrases do not match."); return; }
        const n = new TextEncoder().encode(pass).length;  // the CYD counts bytes
        if (n < 8 || n > 64) { alert("The passphrase needs 8-64 characters (letters like é count as two)."); return; }
    }
    try {
        const settings = stripTails(await (await fetch("/api/config")).json());
        for (const k of ["fw_name", "fw_version", "author_call"]) delete settings[k];
        const profiles = {};
        for (const name of await fetchProfilesList()) {
            const res = await fetch(`/api/profiles/get?name=${encodeURIComponent(name)}`);
            if (res.ok) profiles[name] = stripTails(await res.json());
        }
        const logos = {};
        for (const side of ["left", "right"]) {
            const res = await fetch(`/api/logos/get?side=${side}`);
            if (res.ok) logos[side] = b64(new Uint8Array(await res.arrayBuffer()));
        }
        const backup = { format: "qrpickle-backup", version: 2, created: new Date().toISOString(), settings, profiles, logos };
        if (withSecrets) {
            const res = await fetch("/api/backup/secrets", {
                method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ passphrase: pass })
            });
            if (!res.ok) {
                alert(res.status === 413 ? "There are too many passwords and keys for one backup (over 4 KB): delete unused profiles. No file saved."
                                         : "The passwords and keys could not be added (" + res.status + "): no file saved.");
                return;
            }
            backup.secrets = (await res.json()).secrets;
        }
        const a = document.createElement("a");
        a.href = URL.createObjectURL(new Blob([JSON.stringify(backup, null, 2)], { type: "application/json" }));
        a.download = `qrpickle-backup-${new Date().toISOString().slice(0, 10)}.json`;
        a.click();
        setTimeout(() => URL.revokeObjectURL(a.href), 1000);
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
        alert("This file is not valid JSON."); return;
    }
    // settings: null = a file kept during a filesystem update (profiles and logos only).
    if (backup.format !== "qrpickle-backup" || backup.settings === undefined || typeof backup.profiles !== "object") {
        alert("This is not a QRPickle backup file."); return;
    }
    const names = Object.keys(backup.profiles).filter(n => PROFILE_NAME_RE.test(n));
    const logoSides = Object.keys(backup.logos || {}).filter(s => s === "left" || s === "right");
    const what = [backup.settings ? "the device settings" : null, `${names.length} profile(s)`,
                  logoSides.length ? `${logoSides.length} splash logo(s)` : null].filter(Boolean).join(", ");
    const pass = document.getElementById("backup-pass").value;
    if (backup.secrets && !pass) {
        alert("This backup holds passwords and keys: type its passphrase in the Passphrase field, then restore again.");
        return;
    }
    const secretsText = backup.secrets ? "Passwords and keys from the file replace the device's." : "Passwords and keys stored on the device are kept.";
    if (!confirm(`Restore ${what} from this backup? ${secretsText}`)) return;
    if (backup.secrets) {
        // The passphrase first (the CYD opens the file without applying it): a wrong one changes nothing.
        const chk = await fetch("/api/backup/restore?check=1", {
            method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ passphrase: pass, secrets: backup.secrets })
        });
        if (!chk.ok) {
            const st = (await chk.json().catch(() => ({}))).status;
            alert(st === "wrong passphrase" ? "Wrong passphrase: nothing was restored. Restore again with the right passphrase."
                                            : `The file's passwords and keys can't be read (${st || chk.status}): nothing was restored.`);
            return;
        }
    }
    const refused = [];
    const failed = await restoreKeep({ profiles: backup.profiles, logos: backup.logos || {} }, refused);
    if (backup.secrets) {
        // Settings and secrets in one request: the CYD stages them as one change (and restarts once, if needed).
        const res = await fetch("/api/backup/restore", {
            method: "POST", headers: { "Content-Type": "application/json" },
            body: JSON.stringify({ passphrase: pass, secrets: backup.secrets, settings: backup.settings || undefined })
        });
        const r = await res.json().catch(() => ({}));
        if (!res.ok) failed.push("device settings, passwords and keys");
        for (const m of r.missing || []) if (!refused.includes(m)) failed.push(`passwords and keys of profile ${m}`);
        if (res.ok && (r.admin_changed || r.restart)) {
            alert((failed.length ? "Restore finished with errors: " + failed.join(", ") + ". " : "Backup restored. ") +
                  (r.admin_changed ? "The admin password was restored: log in again with it. " : "") +
                  (r.restart ? "The device restarts to join the restored network." : ""));
            setTimeout(() => window.location.reload(), r.restart ? 20000 : 2000);
            return;
        }
    } else if (backup.settings) {
        const res = await fetch("/api/config/save", {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify(backup.settings)
        });
        if (!res.ok) failed.push("device settings");
    }
    alert(failed.length ? "Restore finished with errors: " + failed.join(", ") : "Backup restored.");
    window.location.reload();
}

function fetchCloudOTADetails(forceCheck = false) {
    if (forceCheck) {
        document.getElementById("ota-remote-ver").innerText = "Checking...";
        document.getElementById("ota-release-notes").innerText = "Pinging GitHub API...";
    }

    const url = forceCheck ? "/api/cloud_ota/check?force=true" : "/api/cloud_ota/check";

    fetch(url)
    .then(res => res.json())
    .then(data => {
        document.getElementById("ota-local-ver").innerText = data.local_ver;
        document.getElementById("ota-remote-ver").innerText = data.latest_ver;
        document.getElementById("ota-release-notes").innerText = data.notes;

        const btn = document.getElementById("btn-cloud-flash");
        if (data.available) {
            btn.style.display = "block";
        } else {
            btn.style.display = "none";
            document.getElementById("ota-release-notes").innerText = "You are currently running the latest firmware version.";
        }
    })
    .catch(err => console.warn("Could not reach OTA endpoint:", err));
}

function triggerCloudFlash() {
    if(!confirm("WARNING: This will halt all active background telemetry while the flash memory is rewritten. Proceed?")) return;

    document.getElementById("ota-release-notes").innerText = "Streaming firmware directly from GitHub servers... DO NOT TURN OFF.";
    document.getElementById("btn-cloud-flash").style.display = "none";

    fetch("/api/cloud_ota/flash", { method: "POST" })
    .then(() => alert("Cloud update initiated. Device will reboot automatically upon completion."))
    .catch(err => alert("Transmission failed."));
}

// --- AUTO GRID SQUARE CALCULATOR ---
function calcGridSquare(lat, lon) {
    if (isNaN(lat) || isNaN(lon)) return "";

    lon += 180;
    lat += 90;

    const A = String.fromCharCode(65 + Math.floor(lon / 20));
    const B = String.fromCharCode(65 + Math.floor(lat / 10));

    lon = lon % 20;
    lat = lat % 10;

    const C = Math.floor(lon / 2).toString();
    const D = Math.floor(lat / 1).toString();

    lon = (lon % 2) * 60;
    lat = (lat % 1) * 60;

    const E = String.fromCharCode(97 + Math.floor(lon / 5)); // lowercase
    const F = String.fromCharCode(97 + Math.floor(lat / 2.5)); // lowercase

    return `${A}${B}${C}${D}${E}${F}`;
}

function attachGridAutoCalc(latId, lonId, gridId) {
    const latEl = document.getElementById(latId);
    const lonEl = document.getElementById(lonId);
    const gridEl = document.getElementById(gridId);

    if (!latEl || !lonEl || !gridEl) return;

    const updateGrid = () => {
        const lat = parseFloat(latEl.value);
        const lon = parseFloat(lonEl.value);
        const grid = calcGridSquare(lat, lon);
        if (grid) gridEl.value = grid;
    };

        latEl.addEventListener("input", updateGrid);
        lonEl.addEventListener("input", updateGrid);
}

// Band conditions use lat/lon only when ticked; typing one ticks it. Warn when lat/lon lie outside
// the grid square (the grid can also be edited on its own).
function checkLatLonGrid() {
    const warn = document.getElementById("latlon-grid-warn");
    if (!warn) return;
    const grid = (getElementValue("cfg-grid") || "").trim();
    const calc = calcGridSquare(parseFloat(getElementValue("cfg-lat")), parseFloat(getElementValue("cfg-lon")));
    const n = grid.length >= 6 ? 6 : 4;
    const inside = !calc || grid.length < 4 || calc.slice(0, n).toUpperCase() === grid.slice(0, n).toUpperCase();
    warn.textContent = inside ? "" : `Latitude/longitude lie outside grid square ${grid}.`;
}
document.addEventListener("DOMContentLoaded", () => {
    for (const id of ["cfg-lat", "cfg-lon"]) {
        const el = document.getElementById(id);
        if (el) el.addEventListener("input", () => { setElementValue("cfg-latlon-set", true, true); checkLatLonGrid(); });
    }
    const gridEl = document.getElementById("cfg-grid");
    if (gridEl) gridEl.addEventListener("input", checkLatLonGrid);
});

// Attach the auto-calculators after the DOM loads
document.addEventListener("DOMContentLoaded", () => {
    attachGridAutoCalc("cfg-lat", "cfg-lon", "cfg-grid");           // Basic Settings Tab
});

// --- APRS MESSAGING WEB CLIENT ---
function sendAprsMessage() {
    const target = getElementValue("aprs-msg-target").trim();
    const body = getElementValue("aprs-msg-body").trim();
    const statusBox = document.getElementById("aprs-msg-status");

    if (!target || !body) {
        alert("Both Target Callsign and Message Payload are required.");
        return;
    }

    statusBox.innerText = `Queuing message to ${target} via TCP/IP...`;

    fetch("/api/aprs/send", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ target: target, message: body })
    })
    .then(res => res.json())
    .then(data => {
        if (data.status === "success") {
            statusBox.innerText = `[SUCCESS] Payload injected into TX queue for ${target}:\n${body}`;
            document.getElementById("aprs-msg-body").value = ""; // Clear text body on success
        } else {
            statusBox.innerText = `[FAILED] ${data.error || "Unknown backend error."}`;
        }
    })
    .catch(err => {
        statusBox.innerText = `[NETWORK ERROR] Could not reach device: ${err}`;
    });
}

function fetchAprsMessages() {
    const tab = document.getElementById("tab-aprsmsg");
    if (!tab || !tab.classList.contains("active")) return;

    fetch("/api/aprs/messages")
    .then(res => res.json())
    .then(data => {
        const inbox = document.getElementById("aprs-msg-inbox");
        if (data.length === 0) {
            inbox.innerHTML = '<span style="color: var(--text-muted)">Inbox empty. Listening for incoming messages...</span>';
            return;
        }

        let html = "";
        data.forEach(msg => {
            html += `<div style="padding: 6px; border-bottom: 1px solid var(--border); margin-bottom: 4px;">
            <strong style="color: var(--accent);">${esc(msg.from)}</strong>: ${esc(msg.text)}
            </div>`;
        });
        inbox.innerHTML = html;
    })
    .catch(err => console.warn("Failed to fetch APRS messages", err));
}
