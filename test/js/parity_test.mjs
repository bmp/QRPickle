// Nothing of today's web console is lost (owner 2026-12-10): every action in test/js/fixtures/console_parity.json
// (written from the v0.3.9 console) is still called by the console's scripts, and only what "removed" lists may go.
// Run: node test/js/parity_test.mjs
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";

const www = new URL("../../data/www/", import.meta.url);
const fx = JSON.parse(readFileSync(new URL("fixtures/console_parity.json", import.meta.url), "utf8"));
const code = readdirSync(www)
    .filter((n) => n.endsWith(".js") || n.endsWith(".html"))
    .map((n) => readFileSync(new URL(n, www), "utf8"))
    .join("\n");

const missing = fx.actions.filter((a) => !code.includes(a.endpoint)).map((a) => `${a.id} (${a.endpoint}, today: ${a.today})`);
assert.deepEqual(missing, [], "actions of today's console that no script calls any more");

const cfg = readFileSync(new URL("../../src/config/config_json.cpp", import.meta.url), "utf8");
const keys = [...cfg.matchAll(/^\s*(?:FIELD|SECRET)\("([a-z0-9_]+)"/gm)].map((m) => m[1]);
const lost = fx.settings.filter((k) => !keys.includes(k));
assert.deepEqual(lost, [], "settings of today's console missing from config_json");
console.log(`parity_test: OK (${fx.actions.length} actions, ${fx.settings.length} settings)`);
