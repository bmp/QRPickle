// Unit test of data/www/board_report.js (board report links for GitHub's issue form).
// Run: node test/js/board_report_test.mjs
import assert from "node:assert/strict";
import { createRequire } from "node:module";
const require = createRequire(import.meta.url);
const { reportUrl, qrUrl, autoFromBoard, missingAnswers, answersHtml, WORKS, BASE, MAX_URL } = require("../../data/www/board_report.js");

// What /api/board returns on the owner's board (plus fields a report must never copy).
const board = {
    id: "2432S028R-2USB", model: "ESP32-2432S028R", name: "ESP32-2432S028R (2.8\", USB-C + micro-USB)",
    status: "tested", decision: "detected", setting: "auto", rddid: "8181B3", rdid4: "FFFFFF", rdid4_indexed: "000000",
    probes: { i2c: 0, xpt_own: 1, xpt_shared: -1 }, fw: "v0.3.2", decision_code: "detected",
};
const status = { ssid: "HomeNet", password: "hunter22", apikey: "abcdef123456", callsign: "VU2XYZ",
                 aprs_pass: "12345", hamalert_pass: "pw", board };

// ---- the QR link equals the firmware's (test/test_boards test_qr_url_exact_and_short) ---------------
const auto = autoFromBoard(board);
assert.equal(qrUrl({ ...auto, decision: "anyway", touch: "0.1.-1" }),
             "https://github.com/bmp/QRPickle/issues/new?template=board_report.yml&fw=v0.3.2" +
             "&board=2432S028R-2USB&ids=8181B3-FFFFFF-000000&decision=anyway&touch=0.1.-1");

// ---- builds the form link: fixed order, issue form field ids ---------------------------------------
const answered = { picture: "works", colours: "broken", orientation: "works", touch: "works", backlight: "works",
                   led: "untried", sensor: "untried" };
const url = reportUrl(auto, { back: "ESP32-2432S028", works: answered, touch_type: "resistive", notes: "ok" });
assert.ok(url.startsWith(BASE + "&"), url);
const q = new URL(url).searchParams;
assert.equal(q.get("template"), "board_report.yml");
assert.equal(q.get("board"), "2432S028R-2USB");
assert.equal(q.get("ids"), "8181B3-FFFFFF-000000");
assert.equal(q.get("decision"), "detected");
assert.equal(q.get("back"), "ESP32-2432S028");
assert.equal(q.get("works"), null, "no combined list any more");
assert.equal(q.get("touch_type"), "resistive");
assert.equal(q.get("works_picture"), "works");
assert.equal(q.get("works_colours"), "doesn't work");
assert.equal(q.get("works_led"), "not tried");
assert.equal(q.get("works_sensor"), "not tried");
// an item without an answer stays empty, so GitHub's required field asks for it
const partial = new URL(reportUrl(auto, { works: { picture: "works", touch: "yes" } })).searchParams;
assert.equal(partial.get("works_picture"), "works");
assert.equal(partial.get("works_touch"), "", "unknown answers are dropped");
assert.equal(partial.get("works_sensor"), "");
assert.equal(partial.get("touch_type"), "");

// ---- every item needs its own answer ---------------------------------------------------------------
assert.deepEqual(missingAnswers({ works: answered, touch_type: "unsure" }), []);
assert.deepEqual(missingAnswers({}), ["Touch type", ...WORKS.map(([, l]) => l)]);
assert.deepEqual(missingAnswers({ works: { ...answered, touch: "", led: "maybe" }, touch_type: "resistive" }), ["Touch", "LED"]);
assert.deepEqual(missingAnswers({ works: answered, touch_type: "x" }), ["Touch type"]);
// the boxes start with nothing chosen: one select per item plus touch type, each with an empty first choice
const html = answersHtml();
assert.equal((html.match(/<select /g) || []).length, WORKS.length + 1);
assert.equal((html.match(/<select [^>]*><option value="">/g) || []).length, WORKS.length + 1);
assert.ok(!html.includes("selected") && !html.includes("checked"), "nothing pre-chosen");
// "not fitted" (no BME280) is offered for the sensor only
assert.equal((html.match(/value="absent"/g) || []).length, 1, "one not-fitted choice");
assert.ok(/data-work="sensor">[^]*?value="absent">not fitted</.test(html), "it belongs to the sensor");
assert.equal(new URL(reportUrl(auto, { works: { sensor: "absent" } })).searchParams.get("works_sensor"), "not fitted");
assert.equal(new URL(reportUrl(auto, { works: { touch: "absent" } })).searchParams.get("works_touch"), "", "not for other items");
assert.deepEqual(missingAnswers({ works: { ...answered, sensor: "absent" }, touch_type: "resistive" }), []);
assert.deepEqual(missingAnswers({ works: { ...answered, led: "absent" }, touch_type: "resistive" }), ["LED"]);
assert.equal(q.get("notes"), "ok");
assert.equal(q.get("labels"), "board-report");

// ---- encodes and caps user text ------------------------------------------------------------------
const odd = "a & b # c % d\nline2 😀 é";
const u2 = reportUrl(auto, { back: odd, works: {}, notes: odd });
assert.equal(new URL(u2).searchParams.get("notes"), odd, "round-trips through URLSearchParams");
for (const notes of ["n".repeat(9000), "😀".repeat(2500)]) {  // plain, and 12 encoded bytes per emoji
    const long = reportUrl(auto, { back: "x", works: {}, notes });
    assert.ok(long.length <= MAX_URL, `link ${long.length} <= ${MAX_URL}`);
    const cut = new URL(long).searchParams.get("notes");
    assert.ok(cut.endsWith("…"), "cut notes end with an ellipsis");
    assert.ok(!cut.includes("\uFFFD"), "no broken letters");
    assert.ok(long.length > MAX_URL - 40, "cut close to the limit, not far below it");
}
assert.ok(!new URL(reportUrl(auto, { notes: "n".repeat(5000) })).searchParams.get("notes").endsWith("…"), "fits: not cut");

// ---- the QR link has no user text and stays short ------------------------------------------------
const qr = qrUrl(autoFromBoard(board));
assert.ok(qr.length <= 170, `qr ${qr.length}`);
assert.ok(!qr.includes("back=") && !qr.includes("notes="));

// ---- never includes secrets, whatever the source object holds --------------------------------------
for (const link of [reportUrl(autoFromBoard(status.board), { back: "", works: {}, notes: "" }), qrUrl(autoFromBoard(board))]) {
    for (const secret of [status.ssid, status.password, status.apikey, status.callsign, status.aprs_pass, status.hamalert_pass])
        assert.ok(!link.includes(secret), `secret ${secret} must not appear`);
}
// autoFromBoard copies only the board facts it knows, never other keys
assert.deepEqual(Object.keys(autoFromBoard({ ...board, ssid: "x", password: "y" })).sort(),
                 ["board", "cal", "colour", "decision", "fw", "ids", "orient", "sensor", "touch"]);

// ---- the sensor the board found (v0.3.3, hw/inventory): full link only, like the calibration ----
const withSensor = autoFromBoard({ ...board, sensor: "bme280-76" });
assert.equal(withSensor.sensor, "bme280-76");
assert.equal(new URL(reportUrl(withSensor, { works: {} })).searchParams.get("sensor_found"), "bme280-76");
assert.ok(!qrUrl(withSensor).includes("sensor_found="));
assert.equal(autoFromBoard(board).sensor, "");  // firmware before v0.3.3
assert.equal(new URL(reportUrl(autoFromBoard(board), { works: {} })).searchParams.has("sensor_found"), false);

// ---- touch calibration (v0.3.3): in the full link, never in the QR link (it must stay <= 170 chars) ----
const calibrated = autoFromBoard({ ...board, touch_cal: { resistive: true, calibrated: true, code: "3800.300.200.3790.1" } });
assert.equal(calibrated.cal, "3800.300.200.3790.1");
assert.equal(new URL(reportUrl(calibrated, { works: {} })).searchParams.get("cal"), "3800.300.200.3790.1");
assert.ok(!qrUrl(calibrated).includes("cal="));
assert.equal(autoFromBoard({ ...board, touch_cal: { resistive: false } }).cal, "none");  // capacitive or no touch
assert.equal(autoFromBoard(board).cal, "");  // firmware before v0.3.3
assert.equal(new URL(reportUrl(autoFromBoard(board), { works: {} })).searchParams.has("cal"), false);

// ---- screen orientation (v0.3.4 board check): full link only, like the calibration ----
const turned = autoFromBoard({ ...board, orient: 1 });
assert.equal(turned.orient, "1");
assert.equal(new URL(reportUrl(turned, { works: {} })).searchParams.get("orient"), "1");
assert.ok(!qrUrl(turned).includes("orient="));
assert.equal(autoFromBoard({ ...board, orient: 0 }).orient, "0");  // as the board list says: still reported
assert.equal(autoFromBoard(board).orient, "");  // firmware before v0.3.4
assert.equal(new URL(reportUrl(autoFromBoard(board), { works: {} })).searchParams.has("orient"), false);

// ---- screen colours (v0.3.4 board check): full link only ----
const recoloured = autoFromBoard({ ...board, colour: 2 });
assert.equal(new URL(reportUrl(recoloured, { works: {} })).searchParams.get("colour"), "2");
assert.ok(!qrUrl(recoloured).includes("colour="));
assert.equal(autoFromBoard(board).colour, "");

console.log("board_report_test: all passed");
