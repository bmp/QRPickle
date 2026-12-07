// Backups with secrets (v0.3.7): the "secrets" object of a backup file, sealed and opened in the browser
// (WebCrypto). The same format as the CYD's (src/services/backup_format.h): PBKDF2-HMAC-SHA256 -> 32-byte
// key, AES-256-GCM with a 12-byte IV, no AAD; base64 fields. Used by pages/setup.html (Back up over USB);
// tested by test/js/backup_crypto_test.mjs.
const QRPBackup = (() => {
    const ITER = 20000;  // the CYD's count (backup_crypto.h: ~2 s there); files carry their own, read on open
    const ITER_MIN = 10000, ITER_MAX = 40000, SALT = 16, IV = 12, TAG = 16, KEY = 32;  // as the CYD (backup_format.h)
    const MAX_PLAIN = 4096, PASS_MIN = 8, PASS_MAX = 64;  // bytes, as the CYD (backup_format.h, backup_api.h)
    const bytes = s => new TextEncoder().encode(s).length;

    // null, or what is wrong with the passphrase and its repeat (the CYD counts UTF-8 bytes).
    function passphraseProblem(pass, repeat) {
        if (pass !== repeat) return "The two passphrases do not match.";
        if (bytes(pass) < PASS_MIN || bytes(pass) > PASS_MAX)
            return "The passphrase needs 8-64 characters (letters like é count as two).";
        return null;
    }
    const subtle = globalThis.crypto.subtle;

    const toB64 = bytes => {
        let s = "";
        for (const b of bytes) s += String.fromCharCode(b);
        return btoa(s);
    };
    const fromB64 = text => {
        if (typeof text !== "string" || !/^[A-Za-z0-9+/]*={0,2}$/.test(text) || text.length % 4) return null;
        return Uint8Array.from(atob(text), c => c.charCodeAt(0));
    };

    async function keyFor(passphrase, salt, iter) {
        const base = await subtle.importKey("raw", new TextEncoder().encode(passphrase), "PBKDF2", false, ["deriveKey"]);
        return subtle.deriveKey({ name: "PBKDF2", hash: "SHA-256", salt, iterations: iter }, base,
                                { name: "AES-GCM", length: 256 }, false, ["encrypt", "decrypt"]);
    }

    // fixed: { salt, iv } for the known-answer test only.
    async function seal(passphrase, plain, iter = ITER, fixed = null) {
        const salt = fixed ? new Uint8Array(fixed.salt) : globalThis.crypto.getRandomValues(new Uint8Array(SALT));
        const iv = fixed ? new Uint8Array(fixed.iv) : globalThis.crypto.getRandomValues(new Uint8Array(IV));
        const text = new TextEncoder().encode(JSON.stringify(plain));
        if (text.length > MAX_PLAIN) throw new Error("too many passwords and keys for one backup (over 4 KB): delete unused profiles");
        const key = await keyFor(passphrase, salt, iter);
        const ct = await subtle.encrypt({ name: "AES-GCM", iv }, key, text);
        return { v: 1, kdf: "pbkdf2-sha256", iter, salt: toB64(salt), iv: toB64(iv), ct: toB64(new Uint8Array(ct)) };
    }

    // Rejects with "bad file" (an envelope the CYD would refuse too) or "wrong passphrase" (the tag fails).
    async function open(passphrase, env) {
        const salt = fromB64(env && env.salt), iv = fromB64(env && env.iv), ct = fromB64(env && env.ct);
        if (!env || env.v !== 1 || env.kdf !== "pbkdf2-sha256" || !Number.isInteger(env.iter) ||
            env.iter < ITER_MIN || env.iter > ITER_MAX || !salt || salt.length !== SALT || !iv ||
            iv.length !== IV || !ct || ct.length <= TAG) throw new Error("bad file");
        const key = await keyFor(passphrase, salt, env.iter);
        let text;
        try {
            text = new TextDecoder().decode(await subtle.decrypt({ name: "AES-GCM", iv }, key, ct));
        } catch {
            throw new Error("wrong passphrase");
        }
        return JSON.parse(text);
    }

    // The firmware's values (backup_format.h, backup_crypto.h, backup_api.h); test/js/backup_crypto_test.mjs reads
    // the headers and fails when one side changes alone.
    const CONST = { ITER, ITER_MIN, ITER_MAX, SALT, IV, TAG, KEY, MAX_PLAIN, PASS_MIN, PASS_MAX };
    return { ITER, CONST, seal, open, passphraseProblem };
})();

if (typeof module !== "undefined") module.exports = QRPBackup;
