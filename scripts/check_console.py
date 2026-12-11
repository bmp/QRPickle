#!/usr/bin/env python3
"""Pre-build guard: the web console's sources (docs/settings.toml vs config_json, features.toml) agree.

scripts/gen_console.py builds the console data from them. This fails the build (or exits 1 when run directly)
when they disagree or the source breaks a rule.
"""
import os
import sys


def check(root):
    sys.path.insert(0, os.path.join(root, "scripts"))
    import gen_console
    return gen_console.run(root, check=True)


def report(errors):
    for e in errors:
        print(f"[check_console] {e}")
    print("[check_console] FAILED" if errors else "[check_console] OK")


try:
    Import("env")  # noqa: F821  (PlatformIO pre-build)
    _errors = check(env.subst("$PROJECT_DIR"))  # noqa: F821
    report(_errors)
    if _errors:
        env.Exit(1)  # noqa: F821
except NameError:
    if __name__ == "__main__":
        _errors = check(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        report(_errors)
        sys.exit(1 if _errors else 0)
