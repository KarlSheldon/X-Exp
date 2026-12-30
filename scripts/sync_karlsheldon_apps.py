#!/usr/bin/env python3
"""Sync, check updates, patch, and build-verify KarlSheldon Amiga 68060 suite apps.

Manages 6 upstream repositories in-place under apps/suite/<Repo>/:
  - KarlSheldon/FinalWritter -> apps/suite/AiWriter     (AiWriter)
  - KarlSheldon/AmigaBasic   -> apps/suite/AmigaBasic   (AmigaBasic)
  - KarlSheldon/AiSheet      -> apps/suite/AiSheet      (AiSheet)
  - KarlSheldon/AiPage       -> apps/suite/AiPage       (AiPage)
  - KarlSheldon/Ai-Basic     -> apps/suite/Ai-Basic     (ABasiC)
  - KarlSheldon/AmiGimp      -> apps/suite/AmiGimp      (AmiGimp)

Preserves Ai-X additive files (src/aix_plat.c, src/aix_gfx.c, src/aix_opt.h)
and re-applies patches from apps/suite/patches/<local_dir>.patch on sync.
"""
import argparse
import datetime
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SUITE_DIR = os.path.join(ROOT, "apps", "suite")
PATCH_DIR = os.path.join(SUITE_DIR, "patches")
STATE_PATH = os.path.join(SUITE_DIR, "UPSTREAM_APPS.json")

PRESERVE_RELPATHS = (
    os.path.join("src", "aix_plat.c"),
    os.path.join("src", "aix_gfx.c"),
    os.path.join("src", "aix_opt.h"),
)

APPS = [
    {"repo": "FinalWritter", "local_dir": "AiWriter", "owner": "KarlSheldon", "branch": "main", "binary": "AiWriter",     "folder": "SYS:Apps/AiWriter"},
    {"repo": "AmigaBasic",   "owner": "KarlSheldon", "branch": "main", "binary": "AmigaBasic",   "folder": "SYS:Development/AmigaBasic"},
    {"repo": "AiSheet",      "owner": "KarlSheldon", "branch": "main", "binary": "AiSheet",      "folder": "SYS:Apps/AiSheet"},
    {"repo": "AiPage",       "owner": "KarlSheldon", "branch": "main", "binary": "AiPage",       "folder": "SYS:Apps/AiPage"},
    {"repo": "Ai-Basic",     "owner": "KarlSheldon", "branch": "main", "binary": "ABasiC",       "folder": "SYS:Development/Ai-Basic"},
    {"repo": "AmiGimp",      "owner": "KarlSheldon", "branch": "main", "binary": "AmiGimp",      "folder": "SYS:Apps/AmiGimp"},
]


def run(cmd, cwd=None, check=True, capture=False):
    return subprocess.run(
        cmd,
        cwd=cwd,
        check=check,
        text=True,
        stdout=subprocess.PIPE if capture else None,
        stderr=subprocess.PIPE if capture else None,
    )


def load_state():
    if os.path.isfile(STATE_PATH):
        with open(STATE_PATH, "r", encoding="utf-8") as f:
            return json.load(f)
    return {"apps": {}}


def save_state(state):
    os.makedirs(SUITE_DIR, exist_ok=True)
    with open(STATE_PATH, "w", encoding="utf-8", newline="\n") as f:
        json.dump(state, f, indent=2, sort_keys=True)
        f.write("\n")


def query_upstream(owner, repo, branch):
    r = run(
        ["gh", "api", f"repos/{owner}/{repo}/commits/{branch}", "--jq", "{sha: .sha, date: .commit.committer.date, message: .commit.message}"],
        capture=True,
    )
    data = json.loads(r.stdout)
    msg = (data.get("message") or "").splitlines()[0] if data.get("message") else ""
    return {
        "sha": data["sha"],
        "date": data.get("date", ""),
        "message": msg[:120],
    }


def cmd_check(fail_on_outdated=False):
    state = load_state()
    outdated = 0
    print(f"{'Repo':<14} {'Local SHA':<12} {'Upstream SHA':<12} {'Status':<18} {'Upstream Date'}")
    print("-" * 82)
    for app in APPS:
        name = app["repo"]
        ldir = app.get("local_dir", name)
        local_entry = state.get("apps", {}).get(name, {})
        local_sha = local_entry.get("sha", "")
        up = query_upstream(app["owner"], name, app["branch"])
        up_sha = up["sha"]
        dst = os.path.join(SUITE_DIR, ldir)
        if not os.path.isdir(dst) or not local_sha:
            status = "MISSING"
            outdated += 1
        elif local_sha != up_sha:
            status = "UPDATE AVAILABLE"
            outdated += 1
        else:
            status = "UP-TO-DATE"
        print(f"{ldir:<14} {local_sha[:10]:<12} {up_sha[:10]:<12} {status:<18} {up['date']}")
    if fail_on_outdated and outdated > 0:
        return 2
    return 0


def copy_tree_clean(src, dst):
    if os.path.isdir(dst):
        shutil.rmtree(dst)
    os.makedirs(dst, exist_ok=True)
    for root, dirs, files in os.walk(src):
        dirs[:] = [d for d in dirs if d != ".git"]
        rel = os.path.relpath(root, src)
        target_root = dst if rel == "." else os.path.join(dst, rel)
        os.makedirs(target_root, exist_ok=True)
        for fn in files:
            sp = os.path.join(root, fn)
            dp = os.path.join(target_root, fn)
            shutil.copy2(sp, dp)


def cmd_sync(force=False):
    os.makedirs(SUITE_DIR, exist_ok=True)
    os.makedirs(PATCH_DIR, exist_ok=True)
    state = load_state()
    apps_state = state.setdefault("apps", {})
    now_iso = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

    with tempfile.TemporaryDirectory(prefix="aix_suite_sync_") as tmp:
        for app in APPS:
            name = app["repo"]
            ldir = app.get("local_dir", name)
            owner = app["owner"]
            branch = app["branch"]
            dst = os.path.join(SUITE_DIR, ldir)
            up = query_upstream(owner, name, branch)
            local_sha = apps_state.get(name, {}).get("sha", "")
            if not force and local_sha == up["sha"] and os.path.isdir(dst):
                print(f"[sync] {ldir}: already up-to-date ({up['sha'][:10]})")
                continue

            print(f"[sync] {ldir}: fetching {owner}/{name}@{up['sha'][:10]} ...")
            clone_dir = os.path.join(tmp, ldir)
            run(["gh", "repo", "clone", f"{owner}/{name}", clone_dir, "--", "--depth=1", "--branch", branch])

            preserved = {}
            for rel in PRESERVE_RELPATHS:
                p = os.path.join(dst, rel)
                if os.path.isfile(p):
                    with open(p, "rb") as f:
                        preserved[rel] = f.read()

            copy_tree_clean(clone_dir, dst)

            for rel, blob in preserved.items():
                p = os.path.join(dst, rel)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                with open(p, "wb") as f:
                    f.write(blob)

            patch_path = os.path.join(PATCH_DIR, f"{ldir}.patch")
            if os.path.isfile(patch_path) and os.path.getsize(patch_path) > 0:
                print(f"[sync] {ldir}: applying {os.path.relpath(patch_path, ROOT)}")
                res = run(["patch", "-p1", "-i", patch_path], cwd=dst, check=False, capture=True)
                if res.returncode != 0:
                    print(f"[sync] ERROR applying patch for {ldir}:\n{res.stdout}\n{res.stderr}", file=sys.stderr)
                    return 1

            apps_state[name] = {
                "owner": owner,
                "repo": name,
                "local_dir": ldir,
                "url": f"https://github.com/{owner}/{name}",
                "branch": branch,
                "binary": app["binary"],
                "folder": app["folder"],
                "sha": up["sha"],
                "commit_date": up["date"],
                "commit_message": up["message"],
                "synced_at": now_iso,
            }
            print(f"[sync] {ldir}: synced OK ({up['sha'][:10]})")

    save_state(state)
    print(f"[sync] Updated {os.path.relpath(STATE_PATH, ROOT)}")
    return 0


def cmd_build_check(build_dir):
    print("=== [build-check] Running host unit tests for all 6 suite apps ===")
    for app in APPS:
        ldir = app.get("local_dir", app["repo"])
        app_dir = os.path.join(SUITE_DIR, ldir)
        if not os.path.isdir(app_dir):
            print(f"FAIL: missing {app_dir}", file=sys.stderr)
            return 1
        print(f"--- host-test: {ldir} ---")
        r = run(["make", "host-test"], cwd=app_dir, check=False)
        if r.returncode != 0:
            print(f"FAIL: host-test failed for {ldir}", file=sys.stderr)
            return 1

    print("=== [build-check] Building MC68060 suite binaries via CMake ===")
    run(["cmake", "--build", build_dir, "--target", "suite_apps_m68k", f"-j{os.cpu_count() or 4}"])
    for app in APPS:
        bin_name = f"suite_{app['binary']}"
        bin_path = os.path.join(build_dir, bin_name)
        if not os.path.isfile(bin_path):
            print(f"FAIL: missing built binary {bin_path}", file=sys.stderr)
            return 1
        info = run(["file", bin_path], capture=True).stdout.strip()
        print(f"[ELF] {bin_name} ({os.path.getsize(bin_path) // 1024} KiB): {info}")
    return 0


def main():
    ap = argparse.ArgumentParser(description="Sync & verify KarlSheldon Amiga 68060 suite apps")
    ap.add_argument("--check", action="store_true", help="Check upstream repos for new commits")
    ap.add_argument("--fail-on-outdated", action="store_true", help="Exit 2 if any repo has updates")
    ap.add_argument("--sync", action="store_true", help="Sync updated repos in-place into apps/suite/")
    ap.add_argument("--force", action="store_true", help="Force re-sync even if SHA matches")
    ap.add_argument("--build-check", action="store_true", help="Run host unit tests and build MC68060 targets")
    ap.add_argument("--build-dir", default=os.path.join(ROOT, "build", "linux-full"), help="CMake build dir")
    args = ap.parse_args()

    if not (args.check or args.sync or args.build_check):
        args.check = True

    rc = 0
    if args.sync:
        rc = cmd_sync(force=args.force)
        if rc != 0:
            return rc
    if args.check:
        rc = cmd_check(fail_on_outdated=args.fail_on_outdated)
        if rc != 0:
            return rc
    if args.build_check:
        rc = cmd_build_check(args.build_dir)
    return rc


if __name__ == "__main__":
    sys.exit(main())
