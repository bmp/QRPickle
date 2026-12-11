#!/usr/bin/env python3
"""The editions editor: a local page to tick which options each edition has, rename editions, add or remove
one, with the flash sizes tools/edition_sizes.py measured. Save writes docs/features.toml ([[edition]] blocks and
each [[option]]'s editions list, nothing else) and runs the generators that read it.

    python3 -I tools/editions_editor.py [--port 8765]     then open http://127.0.0.1:8765/

Only on 127.0.0.1; stop it with Ctrl+C when done.
"""
import argparse
import http.server
import json
import os
import re
import subprocess
import sys
import tomllib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOML = os.path.join(ROOT, "docs", "features.toml")
PAGE = os.path.join(ROOT, "tools", "editions_editor.html")
SIZES = os.path.join(ROOT, "docs", "private", "mockups", "editions", "sizes.json")
GENERATORS = [["scripts/gen_editions.py"], ["scripts/gen_console.py"], ["scripts/gen_features.py"]]
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import gen_editions  # noqa: E402  (its validate(): the editor writes only what the generators accept)


def data():
    with open(TOML, "rb") as f:
        d = tomllib.load(f)
    sizes = {}
    if os.path.exists(SIZES):
        with open(SIZES) as f:
            sizes = json.load(f)
    return {"editions": d["edition"], "options": d["option"], "sizes": sizes}


def toml_str(s):
    return json.dumps(s, ensure_ascii=False)  # a TOML basic string is JSON's for these texts


EDITION_KEYS = ("id", "name", "purpose", "default")


def edition_block(e, extra=""):
    """An [[edition]] block; extra: the old block's other lines (note, ...), kept as they were."""
    lines = ["[[edition]]", f"id = {toml_str(e['id'])}", f"name = {toml_str(e['name'])}",
             f"purpose = {toml_str(e['purpose'])}"]
    if e.get("default"):
        lines.append("default = true")
    return "\n".join(lines) + "\n" + extra


def blocks(text, kind):
    """(start, end, id) of each [[kind]] block: its header and key lines, up to a blank line, comment or table."""
    out = []
    for m in re.finditer(rf"^\[\[{kind}\]\]\n(?:[A-Za-z_][^\n]*\n)*", text, re.M):
        oid = re.search(r'^id = "([^"]*)"', m.group(0), re.M)
        out.append((m.start(), m.end(), oid.group(1) if oid else ""))
    return out


def new_text(text, eds, opts):
    old = {i: text[a:b] for a, b, i in blocks(text, "edition")}
    eb = blocks(text, "edition")

    def extra(i):  # the old block's lines other than the editor's own keys
        return "".join(ln + "\n" for ln in old.get(i, "").splitlines()[1:]
                       if ln.split("=")[0].strip() not in EDITION_KEYS)

    want = {e["id"]: e for e in eds}
    # In place: kept editions rewritten, removed ones dropped (with the blank line after them); new ones after
    # the last block. Comments between blocks stay.
    for a, b, i in reversed(eb):
        if i in want:
            text = text[:a] + edition_block(want[i], extra(i)) + text[b:]
        else:
            end = b + 1 if text[b:b + 1] == "\n" else b
            text = text[:a] + text[end:]
    known = {i for _, _, i in eb}
    added = "".join("\n" + edition_block(e) for e in eds if e["id"] not in known)
    if added:
        last = blocks(text, "edition")[-1][1]
        text = text[:last] + added + text[last:]

    order = [e["id"] for e in eds]

    def repl(m):
        oid = re.search(r'^id = "([^"]+)"', m.group(0), re.M).group(1)
        lst = [i for i in order if i in opts[oid]]
        body, n = re.subn(r"^editions = \[.*\]$", "editions = [" + ", ".join(toml_str(i) for i in lst) + "]",
                          m.group(0), flags=re.M)
        if n != 1:
            raise ValueError(f"{oid}: editions must be one line")
        return body

    return re.sub(r"^\[\[option\]\]\n(?:[^\[\n][^\n]*\n)*", repl, text, flags=re.M)


def save(body):
    try:
        eds = [{k: e[k] for k in EDITION_KEYS if k in e} for e in body["editions"]]
        opts = {str(k): [str(x) for x in v] for k, v in body["options"].items()}
        with open(TOML, encoding="utf-8") as f:
            text = f.read()
        known = {o["id"] for o in tomllib.loads(text)["option"]}
        if set(opts) != known:
            return 400, {"error": "the options sent don't match docs/features.toml (reload the page)"}
        out = new_text(text, eds, opts)
        d = tomllib.loads(out)
    except (KeyError, TypeError, AttributeError, ValueError, tomllib.TOMLDecodeError) as e:
        return 400, {"error": f"not saved: {e}"}
    # The editions as written must be what was sent, and pass the generators' own check.
    if [e["id"] for e in d["edition"]] != [e["id"] for e in eds]:
        return 400, {"error": "not saved: the editions didn't come out as sent"}
    errors = gen_editions.validate(d)
    if errors:
        return 400, {"error": "not saved:\n" + "\n".join(errors)}
    with open(TOML, "w", encoding="utf-8") as f:
        f.write(out)
    log = []
    for g in GENERATORS:
        r = subprocess.run([sys.executable, "-I", *g], cwd=ROOT, capture_output=True, text=True)
        log.append(f"{' '.join(g)}: {'OK' if r.returncode == 0 else 'FAILED'}\n{(r.stdout + r.stderr).strip()}")
        if r.returncode:
            with open(TOML, "w", encoding="utf-8") as f:  # put it back, then the generated files too
                f.write(text)
            for g2 in GENERATORS:
                subprocess.run([sys.executable, "-I", *g2], cwd=ROOT, capture_output=True)
            return 500, {"error": "not saved (features.toml put back):\n" + "\n".join(log)}
    return 200, {"ok": True, "log": "\n".join(log)}


def allowed(headers, port):
    """Only this page saves: the Host is ours, any Origin is ours, and the body says JSON (a cross-site form or
    no-cors fetch can't send that type without a preflight, which this server never answers)."""
    host = headers.get("Host", "")
    ours = {f"127.0.0.1:{port}", f"localhost:{port}"}
    origin = headers.get("Origin")
    ctype = headers.get("Content-Type", "").split(";")[0].strip().lower()
    return host in ours and (origin is None or origin in {f"http://{h}" for h in ours}) and ctype == "application/json"


class Handler(http.server.BaseHTTPRequestHandler):
    def send(self, code, body, ctype="application/json"):
        b = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        if self.headers.get("Host", "") not in {f"127.0.0.1:{self.server.server_address[1]}",
                                                f"localhost:{self.server.server_address[1]}"}:
            return self.send(403, {"error": "forbidden"})  # DNS rebinding: another name pointed at 127.0.0.1
        if self.path == "/":
            with open(PAGE, "rb") as f:
                self.send(200, f.read(), "text/html; charset=utf-8")
        elif self.path == "/api/data":
            self.send(200, data())
        else:
            self.send(404, {"error": "not found"})

    def do_POST(self):
        if self.path != "/api/save":
            return self.send(404, {"error": "not found"})
        if not allowed(self.headers, self.server.server_address[1]):
            return self.send(403, {"error": "only this page may save"})
        n = int(self.headers.get("Content-Length", 0))
        try:
            body = json.loads(self.rfile.read(n))
        except ValueError:
            return self.send(400, {"error": "bad JSON"})
        self.send(*save(body))

    def log_message(self, *a):
        pass


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=8765)
    a = ap.parse_args()
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    print(f"editions editor: http://127.0.0.1:{a.port}/  (Ctrl+C to stop)", flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
