#!/usr/bin/env python3
"""Measures what each edition and each option costs in flash, by building them (docs/features.toml).

Builds: every edition; "none" (the largest edition with every option off: what no option can remove); and, for
each option, the largest edition with only that option off (-DQRP_FEAT_<ID>=0: what leaving it out saves). Writes
the sizes of firmware.bin as JSON (default docs/private/mockups/editions/sizes.json, read by the editions page).

Each build has its own build folder under .pio/sizes/ so several run at once (--jobs). A full run is ~35 builds.
Builds with extra flags are never copied to release/ (scripts/release_copy.py). Options that the biggest edition
lacks aren't measured (shown as "-"). Run one build first on a fresh checkout: parallel first builds race on
installing the libraries.

    python3 -I tools/edition_sizes.py [--jobs 4] [--only shack,none,gps] [--out FILE]
"""
import argparse
import concurrent.futures
import datetime
import json
import os
import subprocess
import sys
import tomllib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_OUT = os.path.join(ROOT, "docs", "private", "mockups", "editions", "sizes.json")


def load():
    with open(os.path.join(ROOT, "docs", "features.toml"), "rb") as f:
        return tomllib.load(f)


def env_of(edition):
    return "cyd" if edition.get("default") else f"qrpickle-{edition['id']}"


def slot_size():
    with open(os.path.join(ROOT, "partitions.csv")) as f:
        for line in f:
            cols = [c.strip() for c in line.split(",")]
            if len(cols) >= 5 and cols[0] == "app0":
                return int(cols[4], 0)
    raise SystemExit("partitions.csv: no app0")


def plan(d):
    """(name, env, extra build flags) for every build."""
    eds = d["edition"]
    opts = [o["id"] for o in d["option"]]
    # The edition with the most options is the base the options are taken out of.
    biggest = max(eds, key=lambda e: sum(e["id"] in o["editions"] for o in d["option"]))
    have = [o["id"] for o in d["option"] if biggest["id"] in o["editions"]]
    jobs = [(f"edition:{e['id']}", env_of(e), "") for e in eds]
    jobs.append(("none", env_of(biggest), " ".join(f"-DQRP_FEAT_{o}=0" for o in opts)))
    jobs += [(f"without:{o}", env_of(biggest), f"-DQRP_FEAT_{o}=0") for o in have]
    return biggest["id"], jobs


def build(job, jobs_per_build):
    name, env, flags = job
    bdir = os.path.join(ROOT, ".pio", "sizes", name.replace(":", "-"))
    e = dict(os.environ, PLATFORMIO_BUILD_DIR=bdir, PLATFORMIO_BUILD_FLAGS=flags, QRP_NO_RELEASE_COPY="1")
    log = os.path.join(bdir + ".log")
    os.makedirs(os.path.dirname(log), exist_ok=True)
    with open(log, "w") as out:
        rc = subprocess.run(["pio", "run", "-e", env, "-j", str(jobs_per_build)], cwd=ROOT, env=e, stdout=out,
                            stderr=subprocess.STDOUT).returncode
    binf = os.path.join(bdir, env, "firmware.bin")
    if rc != 0 or not os.path.exists(binf):
        return name, None, log
    return name, os.path.getsize(binf), log


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--jobs", type=int, default=4, help="builds at once (default 4)")
    ap.add_argument("--only", default="", help="comma list of names: an edition id, none, or an option id")
    ap.add_argument("--out", default=DEFAULT_OUT)
    a = ap.parse_args()
    d = load()
    base, jobs = plan(d)
    if a.only:
        want = {w.strip().lower() for w in a.only.split(",")}
        jobs = [j for j in jobs if j[0].split(":")[-1].lower() in want]
    cores = os.cpu_count() or 4
    per = max(1, cores // max(1, a.jobs))
    sizes, failed = {}, []
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        for name, size, log in ex.map(lambda j: build(j, per), jobs):
            print(f"{name:24} {size if size else 'FAILED (' + log + ')'}", flush=True)
            if size:
                sizes[name] = size
            else:
                failed.append(name)
    # A partial run (--only) keeps the other entries of the current editions and options; names no longer in the
    # plan (a removed edition or option) are dropped rather than shown under this commit.
    names = {j[0] for j in plan(d)[1]}
    old = {}
    if a.only and os.path.exists(a.out):
        with open(a.out) as f:
            old = {k: v for k, v in json.load(f).get("sizes", {}).items() if k in names}
    old.update(sizes)
    commit = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True,
                            text=True).stdout.strip()
    dirty = subprocess.run(["git", "status", "--porcelain", "src", "include", "platformio.ini", "docs/features.toml",
                            "editions_gen.ini"], cwd=ROOT,
                           capture_output=True, text=True).stdout.strip()
    result = {"measured": datetime.datetime.now().isoformat(timespec="minutes"),
              "commit": commit + ("+changes" if dirty else ""), "slot": slot_size(), "base": base, "sizes": old}
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, "w") as f:
        json.dump(result, f, indent=1, sort_keys=True)
    print(f"wrote {a.out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
