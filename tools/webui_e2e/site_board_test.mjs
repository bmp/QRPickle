// Website board check (v0.3.2): the Install page's "Before installing" dialog and the Set up over USB
// page's board list, on a locally built site (scripts/make_pages_site.py --out <dir>). No board needed.
//
//   python3 -m http.server -d <site-out> 8765 &
//   chromium --headless=new --remote-debugging-port=9223 --user-data-dir="$(mktemp -d)" about:blank &
//   node tools/webui_e2e/site_board_test.mjs http://localhost:8765 9223 [screenshot-dir]
import { readFile, writeFile, mkdir } from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";

// The board count from the generated list (boards/boards.toml -> data/www/boards.json).
const BOARDS_JSON = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../data/www/boards.json");
const N_BOARDS = JSON.parse(await readFile(BOARDS_JSON, "utf8")).boards.length;

const SITE = process.argv[2] || "http://localhost:8765";
const DEVTOOLS = `http://127.0.0.1:${process.argv[3] || 9223}`;
const SHOTS = process.argv[4];
const sleep = ms => new Promise(r => setTimeout(r, ms));
let pass = 0, fail = 0;
const check = (ok, what) => { console.log(`${ok ? "PASS" : "FAIL"} ${what}`); ok ? pass++ : fail++; };

const target = await (await fetch(`${DEVTOOLS}/json/new?about:blank`, { method: "PUT" })).json();
const ws = new WebSocket(target.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let nextId = 1;
const pending = new Map();
ws.onmessage = ev => { const m = JSON.parse(ev.data); if (m.id && pending.has(m.id)) { pending.get(m.id)(m); pending.delete(m.id); } };
const send = (method, params = {}) => new Promise(res => { const id = nextId++; pending.set(id, res); ws.send(JSON.stringify({ id, method, params })); });
async function js(expression) {
    const r = await send("Runtime.evaluate", { expression, awaitPromise: true, returnByValue: true });
    if (r.result?.exceptionDetails) throw new Error(r.result.exceptionDetails.exception?.description || expression);
    return r.result?.result?.value;
}
async function shot(name) {
    if (!SHOTS) return;
    await mkdir(SHOTS, { recursive: true });
    const r = await send("Page.captureScreenshot", { format: "png" });
    await writeFile(path.join(SHOTS, `${name}.png`), Buffer.from(r.result.data, "base64"));
}

await send("Page.enable");
await send("Runtime.enable");
await send("Emulation.setDeviceMetricsOverride", { width: 1100, height: 1300, deviceScaleFactor: 1, mobile: false });
try {
    // ---- Install: the dialog comes first -----------------------------------------------------------
    await send("Page.navigate", { url: `${SITE}/install/` });
    await sleep(2500);
    await js(`document.querySelector('#install [slot="activate"]').click()`);
    await sleep(300);
    check(await js(`document.getElementById("board-check").open`), "Install opens the board check first");
    check(await js(`document.querySelectorAll("#board-check-list tr").length`) === N_BOARDS, `lists the ${N_BOARDS} boards`);
    check(await js(`/Tested|Untested|Reported/.test(document.getElementById("board-check-list").innerText)`), "statuses shown");
    // The first report is credited and linked (boards.json reported_by / first_report, owner 2026-12-06).
    const reported = JSON.parse(await readFile(BOARDS_JSON, "utf8")).boards.filter(b => b.reported_by);
    for (const b of reported)
        check(await js(`[...document.querySelectorAll("#board-check-list a")].some(a => a.href === "https://github.com/${b.reported_by}") &&
                        [...document.querySelectorAll("#board-check-list a")].some(a => a.href.endsWith("/issues/${b.first_report}"))`),
              `credits ${b.reported_by} (#${b.first_report})`);
    check(await js(`document.querySelector("#board-check img").complete && document.querySelector("#board-check img").naturalWidth > 0`),
          "photo of the back loads");
    await shot("5-install-board-check");
    await js(`document.getElementById("board-check-cancel").click()`);
    check(!await js(`document.getElementById("board-check").open`), "Cancel closes it");
    // Continue: the dialog closes and the click reaches ESP Web Tools (count clicks on its button). Its
    // port chooser would block a headless browser: the port request fails as if the user cancelled.
    await js(`if (navigator.serial) navigator.serial.requestPort = () => Promise.reject(new DOMException("No port selected", "NotFoundError"));
              window.__clicks = 0; document.querySelector('#install [slot="activate"]').addEventListener("click", () => window.__clicks++);
              document.querySelector('#install [slot="activate"]').click()`);
    await sleep(200);
    await js(`document.getElementById("board-check-continue").click()`);
    await sleep(200);
    // The first click stops in front of the button (dialog); only Continue's click reaches it.
    check(!await js(`document.getElementById("board-check").open`) && await js(`window.__clicks`) === 1,
          "Continue closes it and passes the click on to the installer");

    // ---- Set up over USB links to Check your board (its own page since v0.3.4) ------------------------
    await send("Page.navigate", { url: `${SITE}/setup/` });
    await sleep(1500);
    check(await js(`!document.getElementById("board") && !!document.querySelector('a[href="../check/"]')`),
          "the setup page links to Check your board");
    check(await js(`[...document.querySelectorAll("nav a")].some(a => a.textContent === "Check board")`),
          "Check board is in the menu");
    check(await js(`[...document.querySelectorAll("nav a")].map(a => a.textContent).join("|")`) ===
          "Home|Install|Set up|Check board|Manual|Source|Getting On The Air|Contact", "the short menu (owner 2026-12-04)");

    // ---- Check your board ----------------------------------------------------------------------------
    await send("Page.navigate", { url: `${SITE}/check/` });
    await sleep(2000);
    const opts = await js(`[...document.getElementById("board").options].map(o => o.value)`);
    check(opts[0] === "auto" && opts.length === N_BOARDS + 1, `board choice: auto + ${N_BOARDS} boards (${opts.length})`);
    check(await js(`!!document.getElementById("board-send") && !!document.getElementById("board-check")`),
          "the page has its connect and send buttons");
    check(await js(`document.getElementById("checks").classList.contains("hidden")`), "checks hidden until a v0.3.4 board answers");
    check(await js(`document.getElementById("board-report").classList.contains("hidden")`), "report hidden until the board was read");
    check(await js(`document.querySelectorAll("#board-report select").length`) === 8 &&
          await js(`[...document.querySelectorAll("#board-report select")].every(s => s.value === "")`),
          "report: touch type + seven items, nothing chosen");
    check(await js(`document.getElementById("board-report-open").disabled`), "report button locked until every item is answered");
    await js(`document.querySelectorAll("#board-report select").forEach(s => { s.value = s.options[1].value; ` +
             `s.dispatchEvent(new Event("change", { bubbles: true })); })`);
    check(!await js(`document.getElementById("board-report-open").disabled`), "all answered: button unlocked");
    await js(`document.getElementById("board-report").classList.remove("hidden"); document.getElementById("board-report").scrollIntoView()`);
    await shot("6b-check-report");
    await js(`document.getElementById("board-report").classList.add("hidden")`);
    await js(`document.getElementById("board-photo-link").click()`);
    check(!await js(`document.getElementById("board-photo").classList.contains("hidden")`), "where to look: photo shows");
    await shot("6-check-board");
} catch (e) {
    console.log("FAIL exception:", e.message);
    fail++;
}
ws.close();
console.log(`RESULT pass=${pass} fail=${fail}`);
process.exit(fail ? 1 : 0);
