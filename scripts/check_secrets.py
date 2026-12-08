# PlatformIO pre-build guard: fail if a credential-looking literal is committed in the
# sources that end up in the firmware or the LittleFS image. Credentials belong in NVS,
# entered on the device (see CLAUDE.md "Secrets"). It also checks the committed Claude Code
# settings (.claude/settings.json): permission rules only, never a password, key or token.
Import("env")
import json
import os
import re

PATTERN = re.compile(
    r'(api[_-]?key|appid|passw\w*|passcode|secret\w*|token\w*|ham_?pass\w*)\s*[:=]\s*"([^"\n]{6,})"',
    re.IGNORECASE)
ALLOW = {"unset", "(unset)", "(redacted)", "********"}
DIRS = ("src", "include", "data")
EXTS = (".c", ".cpp", ".h", ".hpp", ".ino", ".js", ".html", ".json", ".txt", ".css")

def scan(project_dir):
    hits = []
    for d in DIRS:
        for root, _, files in os.walk(os.path.join(project_dir, d)):
            for name in files:
                if not name.endswith(EXTS):
                    continue
                path = os.path.join(root, name)
                with open(path, encoding="utf-8", errors="ignore") as f:
                    for n, line in enumerate(f, 1):
                        for m in PATTERN.finditer(line):
                            if m.group(2) not in ALLOW:
                                hits.append(f"{os.path.relpath(path, project_dir)}:{n}: {m.group(1)} = \"<masked>\"")
    return hits

# A rule like Bash(curl -u admin:<pw> ...) or Bash(QRP_ADMIN_PW=<pw> ...) would publish the secret;
# naming the variable (-u admin:$QRP_ADMIN_PW) is fine.
SETTINGS_SECRET = re.compile(
    r'(-u\s*\S+:(?!\$)\S+|--user\s*\S+:(?!\$)\S+|\w*(PW|PASS\w*|TOKEN|SECRET|KEY)=\S|passw|passcode|api[_-]?key|appid|token|'
    r'secret(?!s_default)|bearer|authorization|ghp_|github_pat_|gho_|https?://[^/\s:@]+:[^/\s@]+@)',
    re.IGNORECASE)


def scan_claude_settings(project_dir):
    path = os.path.join(project_dir, ".claude", "settings.json")
    if not os.path.exists(path):
        return []
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError) as e:
        return [f".claude/settings.json: not readable JSON ({e})"]
    hits = []

    def walk(node, where):
        if isinstance(node, dict):
            for k, v in node.items():
                walk(v, f"{where}.{k}")
        elif isinstance(node, list):
            for i, v in enumerate(node):
                walk(v, f"{where}[{i}]")
        elif isinstance(node, str) and SETTINGS_SECRET.search(node):
            hits.append(f".claude/settings.json {where}: looks like a secret (value masked)")
    walk(data, "settings")
    return hits


hits = scan(env.subst("$PROJECT_DIR")) + scan_claude_settings(env.subst("$PROJECT_DIR"))
if hits:
    print("[check_secrets] Credential-like literals found (value masked):")
    for h in hits:
        print("  " + h)
    env.Exit("[check_secrets] FAIL: remove credentials (firmware: NVS, entered on the device; "
             "Claude Code: .claude/settings.local.json or the environment).")
print("[check_secrets] OK: no credential literals in src/, include/, data/, .claude/settings.json")
