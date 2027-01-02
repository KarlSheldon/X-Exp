#!/usr/bin/env python3
"""Download and extract 12 full larger m68k Aminet applications (+ optional demos/backups)
into build/aminet_apps/ for staging onto the PFS3 hard drive image (0 bytes in ROM).

Third-party Aminet archives and extracted binaries are NEVER committed to git.
"""
import argparse
import os
import shutil
import subprocess
import sys
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_CACHE = os.path.join(ROOT, "build", "aminet_apps_cache")
DEFAULT_OUT = os.path.join(ROOT, "build", "aminet_apps")
DEFAULT_DEMOS = "/tmp/aminet_demos"

# Primary 12 full (non-demo) larger m68k Aminet applications
FULL_APPS = [
    ("AddBase",     "biz/dbase/AddBase.lha",        "AddressBase contact & record database"),
    ("AmigaBase",   "biz/dbase/AmigaBase26.lha",    "Programmable GUI database"),
    ("AnalytiCalc", "biz/spread/AnalytiCalc.lha",   "Spreadsheet application"),
    ("FileX",       "disk/moni/FileX-68K.lha",      "FileX 2.7 (68060) hex & binary file editor"),
    ("JanoEditor",  "text/edit/JanoEditor.lha",     "Fast Intuition text editor"),
    ("MCAmiga",     "util/dir/MCAmigaXPE.lha",      "MyCommander Amiga X-Phile Edition file manager"),
    ("Scout",       "util/moni/Scout_os3.lha",      "System monitor & inspector"),
    ("AmigaMARK",   "util/moni/AmigaMARK-amigaos3.lha", "MUI system & CPU/memory/disk benchmark suite"),
    ("MysticView",  "gfx/show/MysticView.lha",      "Image viewer (68k + guigfx/render)"),
    ("AmiDraw",     "gfx/edit/AmiDraw.lha",         "Vector drawing application (68k)"),
    ("HippoPlayer", "mus/play/hippoplayer.lha",     "Module & music player"),
    ("AmiFire",     "comm/www/AmiFire.lha",         "Lightweight Firefox-style web browser (68k, 6.5MB)"),
]

# Backup full m68k apps in case any primary fails even after debugging
BACKUP_APPS = [
    ("EasyCalc",    "biz/spread/EasyCalc2.0f.lha",  "EasyCalc 2.0f spreadsheet"),
    ("HomeBank",    "biz/misc/HomeBank.lha",        "Free MUI personal/home accounts manager v3.1"),
    ("DOpus4",      "util/dopus/DOpus412JRbin.lha", "Directory Opus 4.12 file manager"),
    ("Visage",      "gfx/show/Visage.lha",          "Fast image viewer (68k)"),
    ("AmiCash",     "biz/misc/AmiCash.lha",         "Cash managing program (68k)"),
]

# Commercial demos downloaded for testing ONLY (not bundled in the 12 full apps)
DEMO_APPS = [
    ("TurboCalc5", "biz/spread/TurboCalc5.lha", "TurboCalc 5 spreadsheet demo"),
]


def download(url, dst):
    if os.path.isfile(dst) and os.path.getsize(dst) > 0:
        return False
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    req = urllib.request.Request(url, headers={"User-Agent": "AmigaDev-AminetFetcher/1.0"})
    with urllib.request.urlopen(req, timeout=60) as r:
        data = r.read()
    with open(dst, "wb") as f:
        f.write(data)
    return True


def strip_single_dir(path):
    """If path contains only a single directory (and optionally its .info), flatten it."""
    entries = [e for e in os.listdir(path) if e != ".DS_Store"]
    dirs = [e for e in entries if os.path.isdir(os.path.join(path, e))]
    files = [e for e in entries if os.path.isfile(os.path.join(path, e))]
    # Allow a single dir + matching .info file
    if len(dirs) == 1 and all(f.lower() == dirs[0].lower() + ".info" for f in files):
        tmp_name = ".__unwrap_tmp__"
        tmp_sub = os.path.join(path, tmp_name)
        os.rename(os.path.join(path, dirs[0]), tmp_sub)
        for item in os.listdir(tmp_sub):
            shutil.move(os.path.join(tmp_sub, item), os.path.join(path, item))
        os.rmdir(tmp_sub)
        for f in files:
            os.unlink(os.path.join(path, f))
        return True
    return False


def extract_lha(archive, out_dir):
    if os.path.isdir(out_dir):
        shutil.rmtree(out_dir)
    os.makedirs(out_dir, exist_ok=True)
    # Prefer lha x, fall back to lhasa x
    tool = shutil.which("lha") or shutil.which("lhasa")
    if not tool:
        raise RuntimeError("Neither lha nor lhasa found on PATH")
    res = subprocess.run([tool, "xfq", archive], cwd=out_dir,
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if res.returncode != 0:
        has_files = any(fns for _, _, fns in os.walk(out_dir))
        if not has_files:
            raise RuntimeError(f"Failed to extract {archive}: {(res.stderr or res.stdout).strip()[:200]}")
        print(f"    [WARN] {tool} exited {res.returncode} on {os.path.basename(archive)} (files extracted)")
    # Ensure world-readable permissions so mkusbimg and guest can read all files
    for dp, dns, fns in os.walk(out_dir):
        os.chmod(dp, 0o755)
        for f in fns:
            fp = os.path.join(dp, f)
            if not os.path.islink(fp):
                mode = os.stat(fp).st_mode
                os.chmod(fp, mode | 0o444)
    # Flatten up to 2 redundant wrapper dirs
    for _ in range(2):
        if not strip_single_dir(out_dir):
            break


def post_extract(name, app_dir):
    tool = shutil.which("lha") or shutil.which("lhasa")
    if name == "StarAmPlan":
        # Unpack nested sap.lha and sapdoks.lha directly into StarAmPlan/
        for nested in ("sap.lha", "sapdoks.lha"):
            np = os.path.join(app_dir, nested)
            if os.path.isfile(np) and tool:
                subprocess.run([tool, "xfq", np], cwd=app_dir,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                os.unlink(np)
        sub = os.path.join(app_dir, "sap")
        if os.path.isdir(sub):
            for item in os.listdir(sub):
                dst = os.path.join(app_dir, item)
                if os.path.exists(dst):
                    if os.path.isdir(dst):
                        shutil.rmtree(dst)
                    else:
                        os.unlink(dst)
                shutil.move(os.path.join(sub, item), dst)
            os.rmdir(sub)
        for junk in ("lha", "Installieren", "Installieren.info"):
            jp = os.path.join(app_dir, junk)
            if os.path.isfile(jp):
                os.unlink(jp)
        for dp, _, fns in os.walk(app_dir):
            os.chmod(dp, 0o755)
            for f in fns:
                fp = os.path.join(dp, f)
                if not os.path.islink(fp):
                    os.chmod(fp, os.stat(fp).st_mode | 0o444)
    elif name == "Annotate":
        # Remove non-m68k binaries so only AmigaOS 3.x (68k) executables remain
        for non68k in ("Ann", "Ann.info", "Ann.AROS", "Ann.AROS.info", "Ann.MorphOS", "Ann.MorphOS.info"):
            jp = os.path.join(app_dir, non68k)
            if os.path.isfile(jp):
                os.unlink(jp)
    elif name == "DOpus4":
        sub = os.path.join(app_dir, "DirectoryOpus4")
        if os.path.isdir(sub):
            for item in os.listdir(sub):
                dst = os.path.join(app_dir, item)
                if not os.path.exists(dst):
                    shutil.move(os.path.join(sub, item), dst)
            if not os.listdir(sub):
                os.rmdir(sub)
    elif name == "MCAmiga":
        # Keep only the m68020-amiga binary, promoted to top level, removing AROS/PPC/68000 copies
        m20 = os.path.join(app_dir, "m68020-amiga")
        if os.path.isdir(m20):
            for fn in ("MCAmiga", "MCAmiga.info"):
                src = os.path.join(m20, fn)
                dst = os.path.join(app_dir, fn)
                if os.path.isfile(src) and not os.path.exists(dst):
                    shutil.move(src, dst)
        for arch in ("arm-aros", "i386-aros", "x86_64-aros", "powerpc-amiga",
                     "powerpc-morphos", "m68000-amiga", "m68020-amiga"):
            ap = os.path.join(app_dir, arch)
            if os.path.isdir(ap):
                shutil.rmtree(ap)
            ai = ap + ".info"
            if os.path.isfile(ai):
                os.unlink(ai)


def fetch_group(items, cache_dir, out_dir, label):
    print(f"=== {label} ({len(items)}) ===")
    os.makedirs(cache_dir, exist_ok=True)
    os.makedirs(out_dir, exist_ok=True)
    for name, rel, desc in items:
        fn = os.path.basename(rel)
        arc = os.path.join(cache_dir, fn)
        url = f"https://aminet.net/{rel}"
        did = download(url, arc)
        sz = os.path.getsize(arc)
        # Also grab .readme (best-effort)
        readme_rel = os.path.splitext(rel)[0] + ".readme"
        readme_dst = os.path.join(cache_dir, os.path.basename(readme_rel))
        try:
            download(f"https://aminet.net/{readme_rel}", readme_dst)
        except Exception:
            pass
        app_dir = os.path.join(out_dir, name)
        extract_lha(arc, app_dir)
        post_extract(name, app_dir)
        if os.path.isfile(readme_dst):
            shutil.copy2(readme_dst, os.path.join(app_dir, os.path.basename(readme_dst)))
        # Compute extracted size
        total = sum(os.path.getsize(os.path.join(dp, f))
                    for dp, _, fns in os.walk(app_dir) for f in fns)
        nfiles = sum(len(fns) for _, _, fns in os.walk(app_dir))
        print(f"  [{'DL' if did else 'CACHE'}] {name:<12} arc={sz//1024:5d}K  out={total//1024:5d}K  files={nfiles:4d}  ({desc})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cache", default=DEFAULT_CACHE)
    ap.add_argument("--out", default=DEFAULT_OUT)
    ap.add_argument("--demos", default=DEFAULT_DEMOS)
    ap.add_argument("--include-backups", action="store_true")
    ap.add_argument("--include-demos", action="store_true")
    ap.add_argument("--only", nargs="*", help="Only fetch specific app names (from full+backup+demo)")
    args = ap.parse_args()

    if args.only:
        want = set(args.only)
        all_items = FULL_APPS + BACKUP_APPS
        sel = [it for it in all_items if it[0] in want]
        sel_d = [it for it in DEMO_APPS if it[0] in want]
        if sel:
            fetch_group(sel, args.cache, args.out, "Selected Full/Backup Apps")
        if sel_d:
            fetch_group(sel_d, args.cache, args.demos, "Selected Demos")
        return 0

    fetch_group(FULL_APPS, args.cache, args.out, "12 Full Aminet Apps")
    if args.include_backups:
        fetch_group(BACKUP_APPS, args.cache, args.out + "_backups", "Backup Full Aminet Apps")
    if args.include_demos:
        fetch_group(DEMO_APPS, args.cache, args.demos, "Commercial Demos (Test Only)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
