// Unit test of data/www/busy_retry.js: the web console asks again when the CYD answers 503 (it refuses requests
// while a download needs the memory, mem::web_can_serve; the request never reached its route, so even a save is
// safe to repeat). Run: node test/js/busy_retry_test.mjs
import assert from "node:assert/strict";
import { createRequire } from "node:module";
const require = createRequire(import.meta.url);
const { withBusyRetry, TRIES } = require("../../data/www/busy_retry.js");

const fake = statuses => {
    const calls = [];
    const fn = async (url, opts) => { calls.push([url, opts]); return { status: statuses[Math.min(calls.length - 1, statuses.length - 1)] }; };
    return { fn, calls };
};
const waits = [];
const sleep = async ms => { waits.push(ms); };

// 503, 503, then 200: the 200 comes back, same URL and options each time, waits growing.
let f = fake([503, 503, 200]);
let r = await withBusyRetry(f.fn, sleep)("/api/config/save", { method: "POST", body: "{}" });
assert.equal(r.status, 200);
assert.equal(f.calls.length, 3);
assert.deepEqual(f.calls[2], ["/api/config/save", { method: "POST", body: "{}" }]);
assert.deepEqual(waits, [1000, 2000]);

// Other answers pass straight through (401 for the login, 500, 200).
for (const s of [200, 401, 404, 500]) {
    f = fake([s]);
    r = await withBusyRetry(f.fn, sleep)("/x");
    assert.equal(r.status, s);
    assert.equal(f.calls.length, 1);
}

// Always busy: gives up after TRIES attempts and returns the last 503 (the caller shows its own message).
f = fake([503]);
r = await withBusyRetry(f.fn, sleep)("/api/status");
assert.equal(r.status, 503);
assert.equal(f.calls.length, TRIES);

// A network error isn't retried here (the browser's own error reaches the caller).
const boom = async () => { throw new TypeError("Failed to fetch"); };
await assert.rejects(withBusyRetry(boom, sleep)("/x"), TypeError);

console.log("busy_retry: all tests passed");
