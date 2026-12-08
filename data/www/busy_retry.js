// The CYD answers 503 while a download needs its memory (mem::web_can_serve; since v0.3.7 more often, as a
// download's session counts 52 KB). The request never reached its route, so asking again is safe, a save
// included. Every fetch() of the web console goes through this (loaded before app.js). Tested:
// test/js/busy_retry_test.mjs.
const TRIES = 5;  // waits 1 + 2 + 3 + 4 s: longer than a download (1-5 s)

function withBusyRetry(fetchFn, sleep = ms => new Promise(r => setTimeout(r, ms))) {
    return async (url, opts) => {
        for (let i = 1; ; i++) {
            const r = await fetchFn(url, opts);
            if (r.status !== 503 || i >= TRIES) return r;
            await sleep(1000 * i);
        }
    };
}

if (typeof window !== "undefined" && window.fetch) window.fetch = withBusyRetry(window.fetch.bind(window));
if (typeof module !== "undefined") module.exports = { withBusyRetry, TRIES };
