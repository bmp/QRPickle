// Unit test of the inline script in data/www/index.html (id "busy-reload"): a script or stylesheet the CYD refused
// while it downloads (503, the web server's memory gate) leaves the console broken, so the page reloads once the
// download is over; at most 5 times in a row, so a file that is really missing doesn't reload it forever.
// Run: node test/js/busy_reload_test.mjs
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";

const html = readFileSync(new URL("../../data/www/index.html", import.meta.url), "utf8");
const m = html.match(/<script id="busy-reload">([\s\S]*?)<\/script>/);
assert.ok(m, "index.html has the busy-reload script");
assert.ok(html.indexOf('id="busy-reload"') < html.indexOf('href="style.css"'), "it comes before the files it watches");

// One page load: a fake window (its listeners), session storage, location and timer.
function page(storage) {
    const listeners = {}, timers = [];
    const win = { addEventListener: (type, fn, capture) => { (listeners[type] ||= []).push({ fn, capture }); } };
    const loc = { reloads: 0, reload() { this.reloads++; } };
    new Function("window", "sessionStorage", "location", "setTimeout", m[1])(win, storage, loc, (fn, ms) => timers.push({ fn, ms }));
    return {
        loc, timers,
        error: target => listeners.error.forEach(l => l.fn({ target })),
        load: () => listeners.load.forEach(l => l.fn({})),
        capture: listeners.error.every(l => l.capture === true),   // load errors don't bubble: caught on the way down
        tick: () => timers.splice(0).forEach(t => t.fn()),
    };
}
const store = () => { const d = new Map(); return { getItem: k => d.get(k) ?? null, setItem: (k, v) => d.set(k, String(v)), removeItem: k => d.delete(k), d }; };
const script = { tagName: "SCRIPT" }, sheet = { tagName: "LINK", rel: "stylesheet" };

// A refused script: one reload after 3 s, even when more files fail on the same page.
let s = store(), p = page(s);
assert.ok(p.capture);
p.error(script);
p.error(sheet);
assert.equal(p.timers.length, 1);
assert.equal(p.timers[0].ms, 3000);
p.tick();
assert.equal(p.loc.reloads, 1);
p.load();   // the broken page's load event doesn't clear the count
assert.equal(s.getItem("qrpBusyReloads"), "1");

// A refused stylesheet counts too; images, the icon and other errors don't.
for (const t of [{ tagName: "IMG" }, { tagName: "LINK", rel: "icon" }, null, undefined]) {
    p = page(store());
    p.error(t);
    assert.equal(p.timers.length, 0, `no reload for ${JSON.stringify(t)}`);
}
p = page(store());
p.error(sheet);
assert.equal(p.timers.length, 1);

// After 5 reloads in a row it stops (a file missing for good, not a busy CYD).
s = store();
for (let i = 1; i <= 7; i++) {
    p = page(s);
    p.error(script);
    p.tick();
    assert.equal(p.loc.reloads, i <= 5 ? 1 : 0, `load ${i}`);
}
// A page that loads whole clears the count: the next busy moment gets its 5 reloads again.
p = page(s);
p.load();
assert.equal(s.getItem("qrpBusyReloads"), null);
p = page(s);
p.error(script);
assert.equal(p.timers.length, 1);

console.log("busy_reload_test: all passed");
