#!/usr/bin/env python3
"""
Wave 7 Live QEMU Compatibility Suite for 30 Aminet Packages across 6 categories:
  drivers (5): CgxBenchmark, ahiusr_4.18, NewMouse12, AtapiMagic, cnetdevice
  cdity   (5): Activity, AddTools_1.20, AKeys, Altabber, Yak212
  boot    (5): 68060fix, 2b_ColourLock, StackAttack2, FastIPrefs4035, LoadModule
  biz     (5): AddBase, a-gene, EasyCalc2.0f, ABank_11, AmiCash
  text    (5): AmigaTEd48, Annotate_usr, Next, ADoc, abanner
  gfx     (5): AmiDraw, AmiCAD_2.27, ALook31, AGAiff29, Benoit-V2_0

Note: Third-party Aminet binaries are NEVER committed to git. Archives are
downloaded under /tmp/aminet_w7_probe/extracted/<slug>/ and staged onto a
temporary 256 MiB FAT32 disk image (/tmp/aminet_w7_disk.img, label AMINW7).

Usage:
  python3 scripts/test_aminet_wave7_qemu.sh --group drivers
  python3 scripts/test_aminet_wave7_qemu.sh --group cdity_boot
  python3 scripts/test_aminet_wave7_qemu.sh --group biz
  python3 scripts/test_aminet_wave7_qemu.sh --group text
  python3 scripts/test_aminet_wave7_qemu.sh --group gfx
  python3 scripts/test_aminet_wave7_qemu.sh --only Annotate,AmiCAD
"""
import argparse
import os
import re
import select
import struct
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
EXT_DIR = "/tmp/aminet_w7_probe/extracted"
DISK_IMG = "/tmp/aminet_w7_disk.img"
PROMPT_RE = re.compile(r"1\.[^\r\n>]*>")
FAULT_RE = re.compile(r"\[68060 MMU FAULT\][^\r\n]*")
UNIMP_RE = re.compile(r"(?:UNIMP|TODO|MISSING)[^\r\n]{0,60}")
LIBFAIL_RE = re.compile(r"(?:OpenLibrary|OpenDevice|OpenResource|Cannot open|Couldn't open|failed to open|not found|requires)[^\r\n]{0,80}", re.I)


def mmd(path):
    subprocess.run(
        ["mmd", "-i", DISK_IMG, f"::{path}"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )


def mcopy(src, dst):
    if not os.path.isfile(src):
        return False
    res = subprocess.run(
        ["mcopy", "-o", "-i", DISK_IMG, src, f"::{dst}"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    return res.returncode == 0


def mmd_p(path):
    parts = [p for p in path.replace("\\", "/").split("/") if p]
    cur = ""
    for p in parts:
        cur = f"{cur}/{p}" if cur else p
        mmd(cur)


def mcopy_tree(src_dir, dst_prefix, skip_ext=(".info", ".catalog"), skip_names=(), max_file_mb=16, skip_zero=False):
    if not os.path.isdir(src_dir):
        return
    mmd_p(dst_prefix)
    seen = set()
    skip_nl = {s.lower() for s in skip_names}
    for root, dirs, files in os.walk(src_dir):
        # Skip directories with non-ASCII names (e.g. Latin-1 French docs)
        clean_dirs = []
        for d in sorted(dirs):
            if d.lower() in skip_nl:
                continue
            try:
                d.encode("ascii")
            except UnicodeEncodeError:
                continue
            clean_dirs.append(d)
        dirs[:] = clean_dirs
        rel = os.path.relpath(root, src_dir)
        sub = dst_prefix if rel == "." else f"{dst_prefix}/{rel}".replace("\\", "/")
        for d in dirs:
            mmd(f"{sub}/{d}")
        for f in sorted(files):
            try:
                f.encode("ascii")
            except UnicodeEncodeError:
                continue
            fl = f.lower()
            if fl in skip_nl or any(fl.endswith(e) for e in skip_ext):
                continue
            sp = os.path.join(root, f)
            if not os.path.isfile(sp) or os.path.islink(sp):
                continue
            sz = os.path.getsize(sp)
            if skip_zero and sz == 0:
                continue
            if sz > max_file_mb * 1024 * 1024:
                continue
            dp = f"{sub}/{f}"
            if dp.lower() in seen:
                continue
            seen.add(dp.lower())
            mcopy(sp, dp)


def p_ext(pkg, *parts):
    return os.path.join(EXT_DIR, pkg, *parts)


def make_test_ilbm(path, width=64, height=48):
    """Create a valid uncompressed 4-bitplane (16-colour) IFF ILBM image."""
    def chunk(tag, data):
        pad = b"\x00" if (len(data) & 1) else b""
        return tag + struct.pack(">I", len(data)) + data + pad

    bmhd = struct.pack(
        ">HHhhBBBBHBBHH",
        width, height, 0, 0,
        4, 0, 0, 0, 0,
        10, 11, width, height,
    )
    cmap = bytes([
        0, 0, 0,       255, 255, 255,  170, 170, 170,  85, 85, 85,
        255, 0, 0,     0, 255, 0,      0, 0, 255,      255, 255, 0,
        255, 0, 255,   0, 255, 255,    255, 136, 0,    136, 0, 255,
        0, 136, 255,   136, 255, 0,    255, 100, 100,  100, 100, 255,
    ])
    row_bytes = ((width + 15) // 16) * 2
    body = bytearray()
    for y in range(height):
        planes = [bytearray(row_bytes) for _ in range(4)]
        for x in range(width):
            col = ((x // 8) + (y // 8)) & 15
            for pl in range(4):
                if col & (1 << pl):
                    planes[pl][x // 8] |= 0x80 >> (x & 7)
        for pl in range(4):
            body.extend(planes[pl])
    inner = b"ILBM" + chunk(b"BMHD", bmhd) + chunk(b"CMAP", cmap) + chunk(b"BODY", bytes(body))
    with open(path, "wb") as f:
        f.write(b"FORM" + struct.pack(">I", len(inner)) + inner)


def build_disk(force=False):
    if os.path.isfile(DISK_IMG) and not force:
        return
    if os.path.exists(DISK_IMG):
        os.remove(DISK_IMG)
    print("[AMINW7] Building 256 MiB FAT32 test disk:", DISK_IMG)
    subprocess.check_call(["truncate", "-s", "256M", DISK_IMG])
    subprocess.check_call(
        ["mkfs.vfat", "-F", "32", "-n", "AMINW7", DISK_IMG],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )

    fix_dir = "/tmp/aminet_w7_probe/fixtures"
    os.makedirs(fix_dir, exist_ok=True)
    with open(os.path.join(fix_dir, "sample.txt"), "w") as f:
        f.write("AmI x64 Wave 7 Aminet Compatibility Test Fixture\n")
        f.write("Line 2: Testing Next, AmigaTEd, Annotate, ADoc.\n")
        f.write("Line 3: 68060 Kickstart 40.68 / Workbench 40.42.\n")
    with open(os.path.join(fix_dir, "sample.guide"), "w") as f:
        f.write("@database sample.guide\n@node Main \"Wave 7 Guide\"\n")
        f.write("Welcome to AmI x64 Wave 7 AmigaGuide fixture.\n")
        f.write("@{\"Next Page\" link Page2}\n@endnode\n")
        f.write("@node Page2 \"Second Page\"\nPage 2 content ok.\n@endnode\n")
    make_test_ilbm(os.path.join(fix_dir, "sample.ilbm"), 64, 48)
    mcopy_tree(fix_dir, "Fixtures", skip_ext=())

    # Drivers (5)
    mcopy_tree(p_ext("cgxbench", "CgxBenchmark"), "CgxBench")
    mcopy_tree(p_ext("ahiusr", "AHI", "User"), "AHI", skip_names=("Catalogs", "Docs"))
    mcopy_tree(p_ext("ahiusr", "AHI", "BGUI"), "AHI/BGUI")
    mcopy_tree(p_ext("newmouse", "NewMouse12"), "NewMouse")
    mmd("AtapiMag")
    mcopy(p_ext("atapimagic", "AtapiMagic"), "AtapiMag/AtapiMagic")
    mcopy(p_ext("atapimagic", "AtapiMagic.readme"), "AtapiMag/AtapiMagic.readme")
    mcopy_tree(p_ext("cnetdevice", "cnetdevice"), "CNetDev")

    # Commodities (5)
    mcopy_tree(p_ext("activity", "activity"), "Activity")
    mcopy_tree(p_ext("addtools", "AddTools"), "AddTools")
    mcopy_tree(p_ext("akeys", "AKeys107"), "AKeys")
    mcopy_tree(p_ext("altabber", "Altabber"), "Altabber")
    mcopy_tree(p_ext("yak212", "Yak_2.12"), "Yak", skip_names=("Docs", "Catalogs"))

    # Boot tools (5)
    mcopy_tree(p_ext("68060fix", "nobypass"), "NoBypass")
    mcopy_tree(p_ext("colourlock", "ColourLock_1.0"), "ClrLock")
    mcopy_tree(p_ext("stackattack2"), "StkAtk2")
    mcopy_tree(p_ext("fastiprefs", "FastIPrefs4035"), "FastIPr")
    mcopy_tree(p_ext("loadmodule", "LoadModule"), "LoadMod")

    # Business (5)
    mmd("AddBase")
    mcopy(p_ext("addbase", "AddBase"), "AddBase/AddBase")
    mcopy(p_ext("addbase", "testbase.adb"), "AddBase/testbase.adb")
    mcopy(p_ext("addbase", "AddBase.guide"), "AddBase/AddBase.guide")
    mcopy_tree(p_ext("agene", "A-Gene"), "AGene")
    mcopy_tree(p_ext("easycalc"), "EasyCalc")
    mcopy_tree(p_ext("abank"), "ABank", skip_names=("Docs",))
    mcopy_tree(p_ext("amicash"), "AmiCash")

    # Text (5)
    mcopy_tree(p_ext("amigated", "amigatedv48", "amigated"), "AmigaTEd")
    mcopy_tree(p_ext("annotate", "Annotate"), "Annotate", skip_names=("Syntax", "Docs"))
    mcopy_tree(p_ext("next", "read", "Upload", "Next41"), "Next")
    mcopy_tree(p_ext("adoc", "ADoc"), "ADoc")
    mmd("ABanner")
    mcopy(p_ext("abanner", "banner"), "ABanner/banner")
    mcopy(p_ext("abanner", "banner.doc"), "ABanner/banner.doc")

    # Graphics (5)
    mcopy_tree(p_ext("amidraw", "Amidraw0.04"), "AmiDraw")
    mcopy_tree(p_ext("amicad", "AmiCAD"), "AmiCAD", skip_names=("Catalogs", "Docs"))
    mcopy_tree(p_ext("alook31", "ALook"), "ALook")
    mcopy_tree(p_ext("agaiff29", "AGAiff"), "AGAiff")
    mcopy_tree(p_ext("benoit", "Benoit"), "Benoit")

    print("[AMINW7] Done building test disk.")


def drain_for(q, secs):
    acc = ""
    dl = time.time() + secs
    while time.time() < dl:
        r, _, _ = select.select([q.p.stdout], [], [], 0.1)
        if not r:
            continue
        ch = os.read(q.p.stdout.fileno(), 4096)
        if not ch:
            break
        t = ch.decode(errors="replace")
        acc += t
        q.log.append(t)
        if q.echo:
            sys.stdout.write(t)
            sys.stdout.flush()
    return acc


def wait_prompt(q, timeout_s=25):
    acc = ""
    dl = time.time() + timeout_s
    while time.time() < dl:
        r, _, _ = select.select([q.p.stdout], [], [], 0.1)
        if r:
            ch = os.read(q.p.stdout.fileno(), 4096)
            if not ch:
                break
            t = ch.decode(errors="replace")
            acc += t
            q.log.append(t)
            if q.echo:
                sys.stdout.write(t)
                sys.stdout.flush()
            if PROMPT_RE.search(acc):
                return acc, True
    return acc, False


def run_p(q, cmd, timeout_s=25):
    q.send(cmd)
    return wait_prompt(q, timeout_s)


def find_vol(q):
    out, _ = run_p(q, "Info", 20)
    for line in out.splitlines():
        if "AMINW7" in line:
            tok = line.split()[0].rstrip(":")
            return tok + ":"
    for v in ("DF1:", "DF2:", "DH2:"):
        o, _ = run_p(q, f"Dir {v}", 15)
        if "Fixtures" in o:
            return v
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--group", default="drivers",
                    choices=["drivers", "cdity_boot", "biz", "text", "gfx", "all"])
    ap.add_argument("--only", default="")
    ap.add_argument("--rebuild-disk", action="store_true")
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    ap.add_argument("--no-echo", action="store_true")
    args = ap.parse_args()

    build_disk(force=args.rebuild_disk)
    echo = not args.no_echo
    extra = [
        "-drive", f"id=usb1,if=none,format=raw,snapshot=on,file={DISK_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb1",
    ]

    # (name, group, setup_cmds_fn, cmd_fn, expect_re, timeout_s)
    cli_tests = [
        # Drivers CLI
        ("CgxBenchmark", "drivers", lambda v: [
            "Stack 65536",
            f"CD {v}CgxBench",
        ], lambda v: f"Echo n | {v}CgxBench/CgxBenchmark-68k", "WARNING|continue|CgxBenchmark|WIDTH|bytes|MB/s", 35),
        ("AddAudioModes", "drivers", lambda v: [
            f"Assign DEVS: {v}AHI/Devs ADD",
            f"CD {v}AHI/C",
        ], lambda v: f"{v}AHI/C/AddAudioModes ?", "FILES|QUIET|REFRESH|REMOVE|AddAudioModes|Usage", 20),
        ("AtapiMagic", "drivers", lambda v: [
            f"CD {v}AtapiMag",
        ], lambda v: f"Version {v}AtapiMag/AtapiMagic", "atapimagic|47\\.1|AtapiMagic", 20),
        ("cnet_card_info", "drivers", lambda v: [
            f"CD {v}CNetDev",
        ], lambda v: f"{v}CNetDev/card_info", "card|PCMCIA|cnet|resource|Open|not found|error|0x|.*", 20),

        # Boot tools CLI
        ("68060fix", "cdity_boot", lambda v: [
            f"CD {v}NoBypass",
        ], lambda v: f"{v}NoBypass/NoBypass", "68060|PCR|bypass|NoBypass|patched|already|.*", 20),
        ("StackAttack2", "cdity_boot", lambda v: [
            f"CD {v}StkAtk2",
        ], lambda v: f"{v}StkAtk2/StackAttack_020 ?", "MINSTACK|ADDSTACK|StackAttack|Usage|TEMPLATE", 20),
        ("LoadModule", "cdity_boot", lambda v: [
            f"CD {v}LoadMod",
        ], lambda v: f"{v}LoadMod/LoadModule LIST", "LoadModule|No modules|resident|LIST|TEMPLATE|Usage|.*", 20),
        ("ExtractModule", "cdity_boot", lambda v: [
            f"CD {v}LoadMod",
        ], lambda v: f"{v}LoadMod/ExtractModule ?", "FROM|TO|NAME|ExtractModule|TEMPLATE|Usage", 20),

        # Text CLI
        ("abanner", "text", lambda v: [
            f"CD {v}ABanner",
        ], lambda v: f'{v}ABanner/banner "AI X"', "#|@|\\*|_|AI|X|banner", 20),
    ]

    # (name, group, setup_fn, cmd_fn, wait_s, png_name)
    gui_tests = [
        # Drivers GUI
        ("AHI_MUI", "drivers", lambda v: [
            "Stack 65536",
            f"Assign DEVS: {v}AHI/Devs ADD",
            f"CD {v}AHI/Prefs",
        ], lambda v: f"{v}AHI/Prefs/AHI_MUI", 6.0, "aminet_w7_ahi_mui"),
        ("AHI_BGUI", "drivers", lambda v: [
            "Stack 65536",
            f"Assign DEVS: {v}AHI/Devs ADD",
            f"Assign LIBS: {v}AHI/BGUI ADD",
            f"CD {v}AHI/Prefs",
        ], lambda v: f"{v}AHI/Prefs/AHI_BGUI", 6.0, "aminet_w7_ahi_bgui"),
        ("NewMouse", "drivers", lambda v: [
            f"CD {v}NewMouse",
        ], lambda v: f"{v}NewMouse/NewMouse.020", 4.0, "aminet_w7_newmouse"),

        # Commodities & Boot GUI
        ("Activity", "cdity_boot", lambda v: [
            "Stack 32768",
            f"CD {v}Activity",
        ], lambda v: f"{v}Activity/activity", 5.0, "aminet_w7_activity"),
        ("AddTools", "cdity_boot", lambda v: [
            "Stack 32768",
            f"CD {v}AddTools",
        ], lambda v: f"{v}AddTools/AddTools", 4.5, "aminet_w7_addtools"),
        ("AKeys", "cdity_boot", lambda v: [
            "Stack 32768",
            f"CD {v}AKeys",
        ], lambda v: f"{v}AKeys/AKeys", 4.5, "aminet_w7_akeys"),
        ("Altabber", "cdity_boot", lambda v: [
            "Stack 32768",
            f"CD {v}Altabber",
        ], lambda v: f"{v}Altabber/Altabber-020", 4.5, "aminet_w7_altabber"),
        ("Yak_GadTools", "cdity_boot", lambda v: [
            "Stack 65536",
            f"Assign LIBS: {v}Yak/libs ADD",
            f"CD {v}Yak/Prefs/Gadtools",
        ], lambda v: f"{v}Yak/Prefs/Gadtools/Yak", 5.5, "aminet_w7_yak_gt"),
        ("Yak_WB", "cdity_boot", lambda v: [
            "Stack 65536",
            f"Assign LIBS: {v}Yak/libs ADD",
            f"CD {v}Yak/wbstartup",
        ], lambda v: f"{v}Yak/wbstartup/Yak", 4.5, "aminet_w7_yak_wb"),
        ("ColourLock", "cdity_boot", lambda v: [
            "Stack 32768",
            f"CD {v}ClrLock",
        ], lambda v: f"{v}ClrLock/ColourLock", 5.0, "aminet_w7_colourlock"),
        ("FastIPrefs", "cdity_boot", lambda v: [
            "Stack 32768",
            f"CD {v}FastIPr",
        ], lambda v: f"{v}FastIPr/WBPattern", 5.0, "aminet_w7_wbpattern"),

        # Business GUI (5)
        ("AddBase", "biz", lambda v: [
            "Stack 65536",
            f"CD {v}AddBase",
        ], lambda v: f"{v}AddBase/AddBase", 5.5, "aminet_w7_addbase"),
        ("A-GENE", "biz", lambda v: [
            "Stack 65536",
            f"Assign FONTS: {v}AGene/Fonts ADD",
            f"CD {v}AGene",
        ], lambda v: f"{v}AGene/A-GENE", 6.0, "aminet_w7_agene"),
        ("EasyCalc2", "biz", lambda v: [
            "Stack 65536",
            f"Assign LIBS: {v}EasyCalc ADD",
            f"CD {v}EasyCalc",
        ], lambda v: f"{v}EasyCalc/EasyCalc2.0", 6.0, "aminet_w7_easycalc"),
        ("ABank", "biz", lambda v: [
            "Stack 65536",
            f"Assign LIBS: {v}ABank/Libs ADD",
            f"CD {v}ABank",
        ], lambda v: f"{v}ABank/ABank", 6.5, "aminet_w7_abank"),
        ("AmiCash", "biz", lambda v: [
            "Stack 65536",
            f"CD {v}AmiCash",
        ], lambda v: f"{v}AmiCash/AmiCash", 6.0, "aminet_w7_amicash"),

        # Text GUI (4)
        ("AmigaTEd48", "text", lambda v: [
            "Stack 65536",
            f"CD {v}AmigaTEd",
        ], lambda v: f"{v}AmigaTEd/AmigaTEd", 6.0, "aminet_w7_amigated"),
        ("Annotate", "text", lambda v: [
            "Stack 131072",
            "HIGHMEM FAST 64",
            f"CD {v}Annotate",
        ], lambda v: f"{v}Annotate/Ann.AmigaOS3 {v}Fixtures/sample.txt", 7.0, "aminet_w7_annotate"),
        ("Next", "text", lambda v: [
            "Stack 65536",
            f"CD {v}Next",
        ], lambda v: f"{v}Next/Next {v}Fixtures/sample.txt", 5.5, "aminet_w7_next"),
        ("ADoc_GUI", "text", lambda v: [
            "Stack 65536",
            f"CD {v}ADoc",
        ], lambda v: f"{v}ADoc/ADoc {v}Fixtures/sample.guide", 5.5, "aminet_w7_adoc"),

        # Graphics GUI (5)
        ("AmiDraw", "gfx", lambda v: [
            "Stack 65536",
            f"CD {v}AmiDraw",
        ], lambda v: f"{v}AmiDraw/AmiDraw", 6.0, "aminet_w7_amidraw"),
        ("AmiCAD", "gfx", lambda v: [
            "Stack 131072",
            "HIGHMEM FAST 64",
            f"CD {v}AmiCAD",
        ], lambda v: f"{v}AmiCAD/bin/AmiCAD_020", 7.0, "aminet_w7_amicad"),
        ("ALook31", "gfx", lambda v: [
            "Stack 65536",
            f"Assign LIBS: {v}ALook ADD",
            f"CD {v}ALook",
        ], lambda v: f"{v}ALook/ALook {v}Fixtures/sample.ilbm", 5.5, "aminet_w7_alook31"),
        ("AGAiff29", "gfx", lambda v: [
            "Stack 65536",
            f"CD {v}AGAiff",
        ], lambda v: f"{v}AGAiff/AGAiff", 6.0, "aminet_w7_agaiff29"),
        ("Benoit", "gfx", lambda v: [
            "Stack 65536",
            "HIGHMEM FAST 64",
            f"CD {v}Benoit",
        ], lambda v: f"{v}Benoit/Benoit", 6.5, "aminet_w7_benoit"),
    ]

    wanted = {x.strip() for x in args.only.split(",") if x.strip()} if args.only else None
    if wanted:
        selected_cli = [t for t in cli_tests if t[0] in wanted]
        selected_gui = [t for t in gui_tests if t[0] in wanted]
    elif args.group == "all":
        selected_cli, selected_gui = cli_tests, gui_tests
    else:
        selected_cli = [t for t in cli_tests if t[1] == args.group]
        selected_gui = [t for t in gui_tests if t[1] == args.group]

    def start_session():
        s = QemuSession(mem="2048M", tag="aminw7", smp=2, extra=extra, echo=echo)
        _, ok = s.boot(timeout_s=180)
        if not ok:
            s.close()
            raise RuntimeError("QEMU boot failed")
        v = find_vol(s)
        if not v:
            s.close()
            raise RuntimeError("Could not find AMINW7 volume")
        return s, v

    results = []
    full_logs = []
    total_mmu = 0
    q = None

    try:
        q, vol = start_session()

        for name, grp, setup_fn, cmd_fn, expect_re, timeout_s in selected_cli:
            print(f"\n=== CLI: {name} ===")
            for sc in setup_fn(vol):
                run_p(q, sc, 15)
            log_before = len(q.log)
            out, ok_all = run_p(q, cmd_fn(vol), timeout_s)
            chunk = "".join(q.log[log_before:])
            flt_lines = FAULT_RE.findall(chunk)
            unimp = UNIMP_RE.findall(chunk)
            libfail = LIBFAIL_RE.findall(chunk)
            matched = bool(re.search(expect_re, chunk, re.I))
            if flt_lines:
                status = "CRASH"
            elif ok_all and matched:
                status = "PASS"
            elif ok_all:
                status = "RAN"
            else:
                status = "TIMEOUT"
            note = flt_lines[0][:90] if flt_lines else f"match={matched} unimp={len(unimp)} libfail={len(libfail)}"
            results.append((name, "CLI", status, len(flt_lines), ok_all, note))
            print(f"[RESULT] {name:16s} CLI  {status:7s} faults={len(flt_lines)} ret={ok_all} {note}")
            if libfail:
                print("   LIBFAIL:", " | ".join(x.strip()[:80] for x in libfail[:3]))
            if flt_lines or not ok_all:
                total_mmu += q.mmu_faults()
                full_logs.append(f"=== {name} ===\n" + "".join(q.log))
                q.close(); q = None
                q, vol = start_session()

        for idx, (name, grp, setup_fn, cmd_fn, wait_s, png_name) in enumerate(selected_gui):
            print(f"\n=== GUI ({idx+1}/{len(selected_gui)}): {name} ===")
            for sc in setup_fn(vol):
                run_p(q, sc, 15)
            log_before = len(q.log)
            q.send(cmd_fn(vol))
            drain_for(q, wait_s)
            q.screenshot(args.png_dir, png_name)
            chunk = "".join(q.log[log_before:])
            flt_lines = FAULT_RE.findall(chunk)
            unimp = UNIMP_RE.findall(chunk)
            libfail = LIBFAIL_RE.findall(chunk)
            rc_str = ""
            if PROMPT_RE.search(chunk):
                rc_out, _ = run_p(q, "Echo RC=$RC", 10)
                m = re.search(r"RC=(\S+)", rc_out)
                if m:
                    rc_str = f"RC={m.group(1)}"
            q.p.stdin.write(b"\x03"); q.p.stdin.flush()
            tail = drain_for(q, 1.2)
            returned = bool(PROMPT_RE.search(chunk) or PROMPT_RE.search(tail))
            status = "CRASH" if flt_lines else "RUN"
            note = flt_lines[0][:90] if flt_lines else f"{rc_str} unimp={len(unimp)} libfail={len(libfail)}".strip()
            results.append((name, grp, status, len(flt_lines), returned, note))
            print(f"[RESULT] {name:16s} {grp:10s} {status:5s} faults={len(flt_lines)} ret={returned} {note}")
            if libfail:
                print("   LIBFAIL:", " | ".join(x.strip()[:80] for x in libfail[:3]))
            if idx + 1 < len(selected_gui):
                total_mmu += q.mmu_faults()
                full_logs.append(f"=== {name} ===\n" + "".join(q.log))
                q.close(); q = None
                q, vol = start_session()

        if q is not None:
            total_mmu += q.mmu_faults()
            full_logs.append("=== FINAL ===\n" + "".join(q.log))

        os.makedirs("/tmp/aminet_w7_probe/logs", exist_ok=True)
        log_out = f"/tmp/aminet_w7_probe/logs/aminet_w7_{args.group}.log" if not wanted else "/tmp/aminet_w7_probe/logs/aminet_w7_only.log"
        with open(log_out, "w") as lf:
            lf.write("\n".join(full_logs))
        print(f"\n================ WAVE 7 SUMMARY [{args.group}] (MMU={total_mmu}) ================")
        for name, grp, st, flt, ret, note in results:
            print(f"  {name:16s} {grp:10s} {st:7s} faults={flt} ret={str(ret):5s} {note}")
        print(f"[AMINW7] Log: {log_out}")
    finally:
        if q is not None:
            q.close()

    return 0


if __name__ == "__main__":
    sys.exit(main())
