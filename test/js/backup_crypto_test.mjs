// Unit test of web-installer/backup-crypto.js (the encrypted "secrets" of a backup, made in the browser).
// Run: node test/js/backup_crypto_test.mjs
import assert from "node:assert/strict";
import { createRequire } from "node:module";
import nodeCrypto from "node:crypto";
const require = createRequire(import.meta.url);
const QRPBackup = require("../../web-installer/backup-crypto.js");

const plain = { settings: { password: "wifipass1", apikey: "0123456789abcdef", wifi_list: ["a", "", "", ""] },
                profiles: { Home: { password: "p2" } } };

// ---- round trip ----------------------------------------------------------------------------------
{
    const env = await QRPBackup.seal("correct horse", plain, 10000);
    assert.equal(env.v, 1);
    assert.equal(env.kdf, "pbkdf2-sha256");
    assert.equal(env.iter, 10000);
    assert.equal(Buffer.from(env.salt, "base64").length, 16);
    assert.equal(Buffer.from(env.iv, "base64").length, 12);
    assert.ok(!Buffer.from(env.ct, "base64").toString("latin1").includes("wifipass1"));
    assert.deepEqual(await QRPBackup.open("correct horse", env), plain);
}

// ---- wrong passphrase ----------------------------------------------------------------------------
{
    const env = await QRPBackup.seal("correct horse", plain, 10000);
    await assert.rejects(QRPBackup.open("wrong horse!", env), /wrong passphrase/);
}

// ---- known answer: the same bytes as node:crypto (PBKDF2-SHA256 + AES-256-GCM, no AAD) ------------
{
    const salt = Buffer.alloc(16, 1), iv = Buffer.alloc(12, 2), text = JSON.stringify({ a: 1 });
    const key = nodeCrypto.pbkdf2Sync("correct horse", salt, 10000, 32, "sha256");
    const c = nodeCrypto.createCipheriv("aes-256-gcm", key, iv);
    const want = Buffer.concat([c.update(text, "utf8"), c.final(), c.getAuthTag()]).toString("base64");
    const env = await QRPBackup.seal("correct horse", { a: 1 }, 10000, { salt, iv });
    assert.equal(env.ct, want);
    assert.equal(env.salt, salt.toString("base64"));
    assert.deepEqual(await QRPBackup.open("correct horse", env), { a: 1 });
}

// ---- envelopes the CYD would refuse are refused here too ------------------------------------------
{
    const env = await QRPBackup.seal("correct horse", plain, 10000);
    await assert.rejects(QRPBackup.open("correct horse", { ...env, kdf: "argon2" }), /bad file/);
    await assert.rejects(QRPBackup.open("correct horse", { ...env, iter: 9999 }), /bad file/);
    await assert.rejects(QRPBackup.open("correct horse", { ...env, iter: 40001 }), /bad file/);
    await assert.rejects(QRPBackup.open("correct horse", { ...env, salt: "AAEC" }), /bad file/);
    assert.ok(QRPBackup.ITER >= 10000 && QRPBackup.ITER <= 40000);
}

// ---- the CYD opens at most MAX_PLAIN (4096) bytes of plain text: larger ones are refused when sealing --------
{
    const big = { settings: { apikey: "x".repeat(4100) } };
    await assert.rejects(QRPBackup.seal("correct horse", big), /too many passwords and keys/);
    const fits = { settings: { apikey: "x".repeat(4096 - 26) } };  // {"settings":{"apikey":"..."}} = 4096 bytes
    assert.equal(new TextEncoder().encode(JSON.stringify(fits)).length, 4096);
    await QRPBackup.seal("correct horse", fits, 10000);
}

// ---- the passphrase limit counts bytes, as the CYD (8-64 bytes of UTF-8) -----------------------------
{
    assert.equal(QRPBackup.passphraseProblem("correct horse", "correct horse"), null);
    assert.match(QRPBackup.passphraseProblem("correct horse", "correct horsE"), /do not match/);
    assert.match(QRPBackup.passphraseProblem("short", "short"), /8-64/);
    assert.match(QRPBackup.passphraseProblem("é".repeat(40), "é".repeat(40)), /8-64/);  // 80 bytes
    assert.equal(QRPBackup.passphraseProblem("é".repeat(32), "é".repeat(32)), null);  // 64 bytes
}

// ---- the constants are the firmware's: read from its headers, so a change on one side fails here ------------
{
    const { readFileSync } = await import("node:fs");
    const src = ["backup_format.h", "backup_crypto.h", "backup_api.h"]
        .map(f => readFileSync(new URL(`../../src/services/${f}`, import.meta.url), "utf8")).join("\n");
    const c = name => {
        const m = new RegExp(`\\b${name}\\s*=\\s*(\\d+)`).exec(src);
        assert.ok(m, `${name} in the headers`);
        return +m[1];
    };
    for (const k of ["ITER", "ITER_MIN", "ITER_MAX", "SALT", "IV", "TAG", "KEY", "MAX_PLAIN", "PASS_MIN", "PASS_MAX"])
        assert.equal(QRPBackup.CONST[k], c(k), `${k}: the browser's value is the firmware's`);
}

console.log("backup_crypto_test: all passed");
