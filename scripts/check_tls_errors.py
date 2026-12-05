#!/usr/bin/env python3
"""Pre-build guard: docs/DEBUGGING.md's TLS error table matches mbedTLS's headers (scripts/gen_tls_errors.py).

Before the framework is installed (the very first build) it only warns; run directly (CI, after the build) a
missing framework fails too.
"""
import os
import sys


def check(root):
    sys.path.insert(0, os.path.join(root, "scripts"))
    import gen_tls_errors
    return gen_tls_errors.run(root, check=True), gen_tls_errors.header_dir() is not None


def report(errors):
    for e in errors:
        print(f"[check_tls_errors] {e}")
    print("[check_tls_errors] FAILED" if errors else "[check_tls_errors] OK")


try:
    Import("env")  # noqa: F821  (PlatformIO pre-build)
    _errors, _found = check(env.subst("$PROJECT_DIR"))  # noqa: F821
    if not _found:
        print("[check_tls_errors] WARNING: mbedTLS headers not installed yet; not checked")
    else:
        report(_errors)
        if _errors:
            env.Exit(1)  # noqa: F821
except NameError:
    if __name__ == "__main__":
        _errors, _found = check(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        report(_errors)
        sys.exit(1 if _errors else 0)
