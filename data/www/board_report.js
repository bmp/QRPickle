// Board reports: links that open GitHub's "Board report" issue form (.github/ISSUE_TEMPLATE/
// board_report.yml) with the details filled in. Used by the web console and the website's Set up over
// USB page; the CYD's QR code builds the same short link in C++ (hw::rules::report_qr_url), and
// test/js/board_report_test.mjs checks both agree. Only board facts and what the user typed go in:
// never settings, WiFi details, keys or the callsign.
const BASE = "https://github.com/bmp/QRPickle/issues/new?template=board_report.yml";
const MAX_URL = 8000;  // GitHub refuses longer links
// Each item gets its own required answer (nothing chosen at the start), so a report says what was checked.
// The keys are the issue form's field ids without the "works_" prefix.
const WORKS = [['picture', 'Picture'], ['colours', 'Colours'], ['orientation', 'Right way up'], ['touch', 'Touch'], ['backlight', 'Backlight'], ['led', 'LED'], ['sensor', 'Sensor'], ['gps', 'GPS'], ['battery', 'Battery'], ['rtc', 'RTC'], ['sd', 'SD card']];
const ANSWERS = [["works", "works"], ["broken", "doesn't work"], ["untried", "not tried"]];
// Many boards come without the BME280 and the v0.4 add-ons (GPS NEO-M8N, battery INA219, RTC DS3231, SD card):
// "not fitted" tells that apart from "there but not tried".
const FITTABLE = ['sensor', 'gps', 'battery', 'rtc', 'sd'];
const FITTED_ANSWERS = [...ANSWERS, ['absent', 'not fitted']];
const answersFor = k => (FITTABLE.includes(k) ? FITTED_ANSWERS : ANSWERS);
// R = resistive (reacts to a fingernail), C = capacitive (needs a fingertip); the letter is often not printed.
const TOUCH_TYPES = [["resistive", "resistive (reacts to a fingernail)"], ["capacitive", "capacitive (needs a fingertip)"],
                     ["unsure", "don't know"]];
const TOUCH_TEXT = { resistive: "resistive", capacitive: "capacitive", unsure: "don't know" };

// The automatic part, from /api/board (or Set up over USB's BOARD reply). Copies only these.
// cal: touch calibration in use ("board" = the board list's values, "none" = no resistive touch, "" = firmware
// before v0.3.3); in the full link only, the QR link must stay short.
function autoFromBoard(b) {
    b = b || {};
    const p = b.probes || {};
    const tc = b.touch_cal;
    return {
        cal: !tc ? '' : tc.resistive ? String(tc.code || '') :
                                       'none',
        orient: b.orient == null ? '' : String(b.orient),  // v0.3.4 board check: 0 = as listed, 1-3 mirrored
        colour: b.colour == null ? '' : String(b.colour),  // and colours: 0 as listed, 1 R/B swapped, 2 inverted, 3 both
        sensor: String(b.sensor || ''),  // what hw/inventory found ("bme280-76", "none"); "" before v0.3.3
        // What the board found of the v0.4 add-ons: gps off | none | nmea (lines, no fix) | fix; battery ina219-40 | none;
        // rtc ds3231-68 | none; sd card | none (slot, no card) | noslot. "" = not built in, or not known yet.
        gps: {off: 'off', 'no data': 'none', searching: 'nmea', fix: 'fix'}[b.gps] || '',
        battery: String(b.battery || ''),
        rtc: String(b.rtc || ''),
        sd: String(b.sd || ''),
        fw: String(b.fw || ''),
        board: String(b.id || ''),
        ids: [b.rddid, b.rdid4, b.rdid4_indexed].map(x => String(x || '------')).join('-'),
        decision: String(b.decision_code || b.decision || ''),
        touch: [p.i2c, p.xpt_own, p.xpt_shared].map(x => (x === undefined ? -1 : x)).join('.'),
    };
}

const enc = encodeURIComponent;
// The web console hands the automatic facts to the website's Check your board page in one short parameter:
// the values in this order, joined by "|" (autoFromBoard's fields only).
const SITE_BASE = 'https://quixotic.bharathpalavalli.com/QRPickle/';
const SITE_CHECK = SITE_BASE + 'check/';
const AUTO_KEYS = ['fw', 'board', 'ids', 'decision', 'touch', 'cal', 'sensor', 'gps', 'battery', 'rtc', 'sd', 'orient', 'colour'];
const autoParam = a => AUTO_KEYS.map(k => String(a[k] == null ? '' : a[k])).join('|');
const checkUrl = a => `${SITE_CHECK}?b=${enc(autoParam(a))}`;
// Back from the parameter: null unless it has every value and none is long or has control characters.
function autoFromParam(s) {
    const v = String(s || '').split('|');
    if (v.length !== AUTO_KEYS.length || v.some(x => x.length > 80 || /[\x00-\x1f\x7f]/.test(x))) return null;
    const a = Object.fromEntries(AUTO_KEYS.map((k, i) => [k, v[i]]));
    return a.fw && a.board ? a : null;  // an empty link isn't a report
}
const ADDON_FOUND = ['gps', 'battery', 'rtc', 'sd'];  // the issue form's <key>_found fields

// The short link (the CYD's QR code): automatic facts only.
function qrUrl(a) {
    return `${BASE}&fw=${enc(a.fw)}&board=${enc(a.board)}&ids=${enc(a.ids)}&decision=${enc(a.decision)}` +
           `&touch=${enc(a.touch)}`;
}

// The full link: the automatic facts plus what the user filled in; notes are cut to fit MAX_URL.
function reportUrl(a, user) {
    user = user || {};
    const works = user.works || {};
    const text = k => (answersFor(k).find(([v]) => v === works[k]) || ["", ""])[1];
    const head = `${qrUrl(a)}${a.cal ? `&cal=${enc(a.cal)}` : ''}${a.sensor ? `&sensor_found=${enc(a.sensor)}` : ''}` +
        ADDON_FOUND.map(k => (a[k] ? `&${k}_found=${enc(a[k])}` : '')).join('') +
        `${a.orient ? `&orient=${enc(a.orient)}` : ''}${a.colour ? `&colour=${enc(a.colour)}` : ''}` +
        `&labels=board-report&back=${enc(String(user.back || ''))}` +
        `&touch_type=${enc(TOUCH_TEXT[user.touch_type] || '')}` +
        WORKS.map(([k]) => `&works_${k}=${enc(text(k))}`).join('') + '&notes=';
    let notes = String(user.notes || "");
    let url = head + enc(notes);
    if (url.length > MAX_URL) {
        let lo = 0, hi = notes.length;  // longest prefix that fits with the ellipsis
        while (lo < hi) {
            const mid = Math.ceil((lo + hi) / 2);
            if ((head + enc(Array.from(notes).slice(0, mid).join("") + "…")).length <= MAX_URL) lo = mid;
            else hi = mid - 1;
        }
        url = head + enc(Array.from(notes).slice(0, lo).join("") + "…");
    }
    return url;
}

// The answer boxes, the same on the web console and the Set up over USB page: one choice per item.
function answersHtml() {
    const sel = (attr, key, label, opts) =>
        `<label class="board-answer${attr === "data-touchtype" ? " board-answer-wide" : ""}"><span>${label}</span><select ${attr}="${key}">` +
        `<option value="">choose...</option>${opts.map(([v, t]) => `<option value="${v}">${t}</option>`).join("")}` +
        `</select></label>`;
    return sel("data-touchtype", "touch_type", "Touch type", TOUCH_TYPES) +
           WORKS.map(([k, label]) => sel("data-work", k, label, answersFor(k))).join("");
}

// What the user chose in the answer boxes under root.
function readAnswers(root) {
    const works = {};
    root.querySelectorAll("[data-work]").forEach(s => { works[s.dataset.work] = s.value; });
    const tt = root.querySelector("[data-touchtype]");
    return { works, touch_type: tt ? tt.value : "" };
}

// Labels of the items still without an answer ([] = the report may be opened).
function missingAnswers(user) {
    user = user || {};
    const works = user.works || {};
    const out = TOUCH_TEXT[user.touch_type] ? [] : ["Touch type"];
    for (const [k, label] of WORKS) if (!answersFor(k).some(([v]) => v === works[k])) out.push(label);
    return out;
}

if (typeof module !== "undefined") {
    module.exports = {BASE, MAX_URL, WORKS, ANSWERS, FITTED_ANSWERS, FITTABLE, ADDON_FOUND, TOUCH_TYPES, autoFromBoard, autoParam, autoFromParam, checkUrl, SITE_BASE, SITE_CHECK, qrUrl, reportUrl, answersHtml, missingAnswers};
}
