// Regenerates docs/screenshots/*.png from the web console served by mock_server.py, using a
// headless Chromium over the DevTools protocol (no npm packages). See README.md in this folder.
//   node tools/webui_screenshots/capture.mjs [devtools-port] [app-url] [names,...]   (names: only those, e.g. GPS.png)
import { writeFileSync } from "node:fs";

const DEVTOOLS = `http://127.0.0.1:${process.argv[2] || 9223}`;
const APP = process.argv[3] || "http://127.0.0.1:8765/";
const OUT = new URL("../../docs/screenshots/", import.meta.url);
const WIDTH = 760;    // CSS px, captured at 2x: the v0.4 console is one 44rem column

// name -> the console's page (its #/ route); every capture starts from a fresh load of that page
const SHOTS = {
    "Dashboard.png": "#/",
    "Settings.png":  "#/settings",
    "Battery.png":   "#/battery",
    "Weather.png":   "#/weather",
    "Profiles.png":  "#/profiles",
    "Updates.png":   "#/updates",
    "System.png":    "#/system",
    "Spots.png":     "#/spots",
    "APRS_Msg.png":  "#/aprs",
    "GPS.png":       "#/gps",  // Portable: QRP_MOCK_EDITION=portable (a made-up trip)
};
const ONLY = process.argv[4] ? process.argv[4].split(",") : null;

const sleep = ms => new Promise(r => setTimeout(r, ms));
const target = await (await fetch(`${DEVTOOLS}/json/new?about:blank`, { method: "PUT" })).json();
const ws = new WebSocket(target.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let nextId = 1;
const pending = new Map();
ws.onmessage = ev => {
    const msg = JSON.parse(ev.data);
    if (msg.id && pending.has(msg.id)) {
        const { resolve, reject } = pending.get(msg.id);
        pending.delete(msg.id);
        msg.error ? reject(new Error(msg.error.message)) : resolve(msg.result);
    }
};
const send = (method, params = {}) => new Promise((resolve, reject) => {
    const id = nextId++;
    pending.set(id, { resolve, reject });
    ws.send(JSON.stringify({ id, method, params }));
});

await send("Page.enable");
await send("Runtime.enable");
const errors = [];
ws.addEventListener("message", ev => {
    const msg = JSON.parse(ev.data);
    if (msg.method === "Runtime.exceptionThrown") errors.push(msg.params.exceptionDetails.exception?.description
                                                             || msg.params.exceptionDetails.text);
});
await send("Emulation.setEmulatedMedia", { features: [{ name: "prefers-color-scheme", value: "light" }] });
for (const [name, hash] of Object.entries(SHOTS).filter(([n]) => !ONLY || ONLY.includes(n))) {
    await send("Emulation.setDeviceMetricsOverride", { width: WIDTH, height: 300, deviceScaleFactor: 2, mobile: false });
    await send("Page.navigate", { url: `${APP}?shot=${name}${hash}` });  // the query: a new document each time
    await sleep(3000);
    if (errors.length) throw new Error(`${name}: ${errors.join("; ")}`);
    const { cssContentSize } = await send("Page.getLayoutMetrics");
    const height = Math.ceil(cssContentSize.height);
    await send("Emulation.setDeviceMetricsOverride", { width: WIDTH, height, deviceScaleFactor: 2, mobile: false });
    await sleep(300);
    const shot = await send("Page.captureScreenshot", { format: "png" });
    writeFileSync(new URL(name, OUT), Buffer.from(shot.data, "base64"));
    console.log(`${name}  ${WIDTH * 2} x ${height * 2}`);
}
ws.close();
await fetch(`${DEVTOOLS}/json/close/${target.id}`);
