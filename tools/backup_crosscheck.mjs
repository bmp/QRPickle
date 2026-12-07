// Cross-check of encrypted backups between the CYD and the browser code (web-installer/backup-crypto.js).
//   QRP_BACKUP_PW=... node tools/backup_crosscheck.mjs decrypt <backup.json>
//     opens the file's "secrets" and prints only the key names it holds (never a value), then "OK".
//   QRP_BACKUP_PW=... node tools/backup_crosscheck.mjs encrypt <plain-secrets.json> <backup.json>
//     seals a plain secrets JSON into the "secrets" of an existing backup file (for a restore test).
import { readFileSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
const require = createRequire(import.meta.url);
const QRPBackup = require("../web-installer/backup-crypto.js");

const [mode, a, b] = process.argv.slice(2);
const pw = process.env.QRP_BACKUP_PW;
if (!pw || !["decrypt", "encrypt"].includes(mode) || !a || (mode === "encrypt" && !b)) {
    console.error("usage: QRP_BACKUP_PW=... node tools/backup_crosscheck.mjs decrypt <file> | encrypt <plain> <file>");
    process.exit(2);
}

const names = obj => Object.keys(obj).sort().join(", ");
try {
    if (mode === "decrypt") {
        const backup = JSON.parse(readFileSync(a, "utf8"));
        const plain = await QRPBackup.open(pw, backup.secrets);
        console.log("settings:", names(plain.settings || {}));
        for (const [p, s] of Object.entries(plain.profiles || {})) console.log(`profile ${p}:`, names(s));
    } else {
        const backup = JSON.parse(readFileSync(b, "utf8"));
        backup.secrets = await QRPBackup.seal(pw, JSON.parse(readFileSync(a, "utf8")));
        backup.version = 2;
        writeFileSync(b, JSON.stringify(backup, null, 2));
    }
    console.log("OK");
} catch (e) {
    console.error("FAILED:", e.message);
    process.exit(1);
}
