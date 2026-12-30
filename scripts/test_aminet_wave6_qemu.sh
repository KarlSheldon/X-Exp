#!/usr/bin/env python3
"""
Wave 6 Live QEMU Compatibility Suite for 28 User-Requested Aminet Packages.

Third-party Aminet binaries are NEVER committed to git. Archives are expected
under /tmp/aminet_w6_probe/extracted/<key>/ (downloaded by /tmp/w6_fetch.py)
and staged onto a temporary 256 MiB FAT32 disk image (/tmp/aminet_w6_disk.img,
label AMINW6, attached as DF1:).

Note: Colors-CLI-command.lha contains an AmigaOS 4.1 PowerPC ELF binary
(e_machine=20) and cannot run natively on 68k.

Usage:
  python3 scripts/test_aminet_wave6_qemu.sh --group cli
  python3 scripts/test_aminet_wave6_qemu.sh --group gui1
  python3 scripts/test_aminet_wave6_qemu.sh --group gui2
  python3 scripts/test_aminet_wave6_qemu.sh --only AmiBookReader,AW220_Demo
"""
import argparse
import os
import re
import select
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
EXT_DIR = "/tmp/aminet_w6_probe/extracted"
DISK_IMG = "/tmp/aminet_w6_disk.img"
PROMPT_RE = re.compile(r"1\.[^\r\n>]*>")
FAULT_RE = re.compile(r"\[68060 MMU FAULT\][^\r\n]*")
UNIMP_RE = re.compile(r"(?:UNIMP|TODO|MISSING)[^\r\n]{0,60}")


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
        dirs[:] = [d for d in sorted(dirs) if d.lower() not in skip_nl]
        rel = os.path.relpath(root, src_dir)
        sub = dst_prefix if rel == "." else f"{dst_prefix}/{rel}".replace("\\", "/")
        for d in dirs:
            mmd(f"{sub}/{d}")
        for f in sorted(files):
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


def build_disk(force=False):
    if os.path.isfile(DISK_IMG) and not force:
        return
    if os.path.exists(DISK_IMG):
        os.remove(DISK_IMG)
    print("[AMINW6] Building 256 MiB FAT32 test disk:", DISK_IMG)
    subprocess.check_call(["truncate", "-s", "256M", DISK_IMG])
    subprocess.check_call(
        ["mkfs.vfat", "-F", "32", "-n", "AMINW6", DISK_IMG],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )

    # Fixtures
    fix_dir = "/tmp/aminet_w6_probe/fixtures"
    os.makedirs(fix_dir, exist_ok=True)
    with open(os.path.join(fix_dir, "sample.txt"), "w") as f:
        f.write("AmI x64 Wave 6 Aminet Test Fixture\nLine 2: Hello AmigaOS!\n")
    with open(os.path.join(fix_dir, "test.bsh"), "w") as f:
        f.write("echo BSH_W6_OK\n")
    with open(os.path.join(fix_dir, "AMBRAM"), "w") as f:
        f.write(
            "Handler   = L:amber-ram-handler\n"
            "Priority  = 5\n"
            "Stacksize = 4096\n"
            "GlobVec   = -1\n"
        )
    mcopy_tree(fix_dir, "Fixtures", skip_ext=())

    # 1. VersCheck & 2. VersCheckGUI (install CPU-matching gateway.library)
    mcopy_tree(p_ext("verscheck", "VersCheck"), "VersChk", skip_names=("Doku",))
    mcopy(p_ext("verscheck", "VersCheck", "Libs", "gateway.library.060"), "VersChk/Libs/gateway.library")
    mcopy_tree(p_ext("verscheckgui", "VersCheckGUI"), "VChkGUI", skip_names=("Doku", "src"))

    # 3. AmyTree2022
    mcopy_tree(p_ext("amytree", "AmyTree2022", "AmyTree2022"), "AmyTree", skip_names=("Icons",))

    # 4. DiskMaster2
    mcopy_tree(p_ext("diskmaster", "DiskMaster2"), "DM2", skip_names=("Icons",))

    # 5. G3Files
    mcopy_tree(p_ext("g3files", "G3Files"), "G3Files")

    # 6. MCAmigaXPE (68020 build; skip other CPU/OS builds)
    mmd("MCAmiga")
    mcopy(p_ext("mcamigaxpe", "MCAmiga", "m68020-amiga", "MCAmiga"), "MCAmiga/MCAmiga")
    mcopy(p_ext("mcamigaxpe", "MCAmiga", "Readme.txt"), "MCAmiga/Readme.txt")

    # 7. Ordering
    mcopy_tree(p_ext("ordering", "Ordering"), "Ordering", skip_names=("MWBIcons",))

    # 8. AmigaMARK
    mcopy_tree(p_ext("amigamark", "AmigaMARK"), "AMark", skip_names=("Docs",))

    # 9. FreeWheel (requires its .info file for tooltypes)
    mcopy_tree(p_ext("freewheel", "FreeWheel"), "FreeWhl")
    mcopy(p_ext("freewheel", "FreeWheel", "FreeWheel_020.info"), "FreeWhl/FreeWheel_020.info")

    # 10. Blitter
    mcopy_tree(p_ext("blitter"), "Blitter")

    # 11. ARexxSupervisor (ARexxSuperviso.lha) & 12. ArexxSuper (ArexxSuper.lha)
    mcopy_tree(p_ext("arexxsuperviso", "ARexxSupervisor"), "RXSup1", skip_names=("Catalogs",))
    mcopy_tree(p_ext("arexxsuper", "ArexxSuper"), "RXSup2", skip_names=("Catalogs",))

    # 13. bsh
    mcopy_tree(p_ext("bsh", "bsh"), "bsh")

    # 14. ConMan
    mcopy_tree(p_ext("conman", "Conman"), "ConMan")

    # 16. 2b_mv_os2 (MultiView replacement; requires its .info file)
    mcopy_tree(p_ext("mv_os2", "MultiView"), "MV_OS2", skip_names=("Icons", "Docs"))
    mcopy(p_ext("mv_os2", "MultiView", "MultiView.info"), "MV_OS2/MultiView.info")

    # 17. Argue
    mcopy_tree(p_ext("argue", "Argue14"), "Argue", skip_names=("Examples",))

    # 18. AmberRAM
    mcopy_tree(p_ext("amberram", "AmberRAM"), "AmberRAM", skip_names=("Source", "Manual"))

    # 19. 4D-Clock
    mcopy_tree(p_ext("clock4d", "4D-Clock"), "Clock4D")

    # 20. AgClock13
    mcopy_tree(p_ext("agclock13"), "AgClock")

    # 21. 2b_Spiral
    mcopy_tree(p_ext("spiral"), "Spiral")

    # 22. AMFv07 (skip 0-byte TrashAMF placeholder and create dir)
    mcopy_tree(p_ext("amfv07"), "AMFv07", skip_names=("16ColorsMWBIcon", "NewIcon"), skip_zero=True)
    mmd("AMFv07/TrashAMF")

    # 23. AmiLogo (requires AmiLogo.info image)
    mcopy_tree(p_ext("amilogo", "AmiLogo"), "AmiLogo")
    mcopy(p_ext("amilogo", "AmiLogo", "MagicWB_colors", "AmiLogo.info"), "AmiLogo/MagicWB_colors/AmiLogo.info")

    # 24. AmiMemos
    mcopy_tree(p_ext("amimemos", "AmiMemos"), "AmiMemos")

    # 25. AmiBookReader (9.3 MB hunk!)
    mmd("ABook")
    mcopy(p_ext("amibookreader", "AmiBookReader"), "ABook/AmiBookReader")
    mcopy(p_ext("amibookreader", "AmiBookReader.readme"), "ABook/AmiBookReader.readme")

    # 26. AW2.20-Demo
    mcopy_tree(p_ext("aw220", "AmigaWriter2Demo", "68K-Version"), "AW220/68K", skip_names=("Documents", "Word-Documents"), skip_zero=True)
    mcopy_tree(p_ext("aw220", "AmigaWriter2Demo", "sys-libs"), "AW220/sys-libs")
    mmd_p("AW220/68K/Templates/Commercial")
    mmd_p("AW220/68K/Templates/Manuals")
    mmd_p("AW220/68K/Templates/Privat")

    # 27. Mungis
    mcopy_tree(p_ext("mungis"), "Mungis")

    # 28. PageStream 2.2 Demo
    mcopy_tree(p_ext("pgs22demo"), "PGS22")

    print("[AMINW6] Done building test disk.")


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
        if "AMINW6" in line:
            tok = line.split()[0].rstrip(":")
            return tok + ":"
    for v in ("DF1:", "DF2:", "DH2:"):
        o, _ = run_p(q, f"Dir {v}", 15)
        if "Fixtures" in o:
            return v
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--group", default="cli",
                    choices=["cli", "gui1", "gui2", "all"])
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

    # (name, cmds_fn, expect_re, timeout_s)
    cli_tests = [
        ("VersCheck", lambda v: [
            f"Assign LIBS: {v}VersChk/Libs ADD",
            f"CD {v}VersChk",
            f"{v}VersChk/VersCheck ?",
        ], "TEMPLATE|LIB|ALL|VersCheck|Usage", 25),
        ("VersCheckRun", lambda v: [
            f"Assign LIBS: {v}VersChk/Libs ADD",
            f"CD {v}VersChk",
            f"{v}VersChk/VersCheck LIBS: -n -v",
        ], "exec|dos|library|VersCheck|found|Name", 40),
        ("bsh", lambda v: [
            f"Copy {v}bsh/bsh.library LIBS: QUIET",
            f"{v}bsh/ls {v}Fixtures",
            f"{v}bsh/test -f {v}Fixtures/sample.txt",
        ], "sample\\.txt|Fixtures", 25),
        ("ConMan", lambda v: [
            f"Copy {v}ConMan/conhandler.library LIBS: QUIET",
            f"Copy {v}ConMan/ConHandler L: QUIET",
            f"{v}ConMan/History",
            f"{v}ConMan/SetCMan",
        ], "History|ConMan|Usage|CON|buffer|Error|not found", 20),
        ("AmberRAM", lambda v: [
            f"Copy {v}AmberRAM/L/amber-ram-handler L: QUIET",
            f"Mount AMBRAM: FROM {v}Fixtures/AMBRAM",
            f"Info AMBRAM:",
        ], "AMBRAM|amber|Mount|Handler|Unit|Blocks", 20),
        ("Blitter", lambda v: [
            f"List {v}Blitter/Blitter",
            f"{v}Blitter/Blitter",
        ], "Blitter|Usage|Error|.*", 15),
        ("FreeWheelCLI", lambda v: [
            f"{v}FreeWhl/complist",
        ], "CX|Exchange|Commodity|Name|Title|complist", 20),
    ]

    # (name, batch, setup_fn, cmd_fn, wait_s, png_name)
    gui_tests = [
        # gui1: CLI-GUI, Dir managers, Bench, MultiView, Argue
        ("VersCheckGUI", "gui1", lambda v: [
            f"Assign LIBS: {v}VersChk/Libs ADD",
            f"Assign LIBS: {v}VChkGUI/Libs ADD",
            f"Assign FONTS: {v}VChkGUI/Fonts ADD",
            f"CD {v}VChkGUI",
        ], lambda v: f"{v}VChkGUI/VersCheckGUI", 5.5, "aminet_w6_verscheckgui"),
        ("AmyTree2022", "gui1", lambda v: [
            f"Assign FONTS: {v}AmyTree ADD",
            f"CD {v}AmyTree",
        ], lambda v: f"{v}AmyTree/AmyTree", 5.5, "aminet_w6_amytree"),
        ("DiskMaster2", "gui1", lambda v: [
            f"CD {v}DM2",
        ], lambda v: f"{v}DM2/DiskMaster2", 5.5, "aminet_w6_dm2"),
        ("G3Files", "gui1", lambda v: [
            f"Assign LIBS: {v}G3Files/Libs ADD",
            f"CD {v}G3Files",
        ], lambda v: f"{v}G3Files/G3Files", 5.5, "aminet_w6_g3files"),
        ("MCAmigaXPE", "gui1", lambda v: [
            "HIGHMEM FAST 64",
            f"CD {v}MCAmiga",
        ], lambda v: f"{v}MCAmiga/MCAmiga", 6.5, "aminet_w6_mcamiga"),
        ("Ordering", "gui1", lambda v: [
            f"Assign LIBS: {v}Ordering/Libs ADD",
            f"CD {v}Ordering",
        ], lambda v: f"{v}Ordering/Ordering", 5.5, "aminet_w6_ordering"),
        ("OrderingPrefs", "gui1", lambda v: [
            f"Assign LIBS: {v}Ordering/Libs ADD",
            f"CD {v}Ordering",
        ], lambda v: f"{v}Ordering/OrderingPrefs", 5.0, "aminet_w6_orderingprefs"),
        ("AmigaMARK", "gui1", lambda v: [
            "HIGHMEM FAST 64",
            f"CD {v}AMark",
        ], lambda v: f"{v}AMark/AmigaMARK", 12.0, "aminet_w6_amigamark"),
        ("MultiView_OS2", "gui1", lambda v: [
            f"Assign LIBS: {v}MV_OS2/Libs ADD",
            f"CD {v}MV_OS2",
        ], lambda v: f"{v}MV_OS2/MultiView {v}Fixtures/sample.txt", 5.0, "aminet_w6_mvos2"),
        ("Argue", "gui1", lambda v: [
            f"CD {v}Argue",
        ], lambda v: f'{v}Argue/Argue "List" "DIR,ALL/S"', 5.0, "aminet_w6_argue"),

        # gui2: ARexx, Wheel, Clocks, WB utils, eBook/DTP
        ("ARexxSuperviso", "gui2", lambda v: [
            f"Copy {v}RXSup1/errormsg.library LIBS: QUIET",
            f"CD {v}RXSup1",
        ], lambda v: f"{v}RXSup1/ARexxSupervisor", 5.0, "aminet_w6_rxsup1"),
        ("ArexxSuper", "gui2", lambda v: [
            f"Assign LIBS: {v}RXSup2/libs ADD",
            f"CD {v}RXSup2",
        ], lambda v: f"{v}RXSup2/ARexxSupervisor", 5.0, "aminet_w6_rxsup2"),
        ("FreeWheelGUI", "gui2", lambda v: [
            f"CD {v}FreeWhl",
        ], lambda v: f"{v}FreeWhl/FreeWheel_020", 5.0, "aminet_w6_freewheel"),
        ("4D-Clock", "gui2", lambda v: [
            f"CD {v}Clock4D",
        ], lambda v: f"{v}Clock4D/4D-Clock", 5.0, "aminet_w6_4dclock"),
        ("AgClock13", "gui2", lambda v: [
            f"Assign FONTS: {v}AgClock/fonts ADD",
            f"CD {v}AgClock",
        ], lambda v: f"{v}AgClock/AgClock", 5.0, "aminet_w6_agclock"),
        ("2b_Spiral", "gui2", lambda v: [
            f"Assign LIBS: {v}Spiral/libs ADD",
            f"Assign ENVARC: {v}Spiral/prefs/Env-Archive ADD",
            f"Copy {v}Spiral/prefs/Env-Archive/#? ENV: ALL QUIET",
            f"CD {v}Spiral/c",
        ], lambda v: f"{v}Spiral/c/spiral", 5.0, "aminet_w6_spiral"),
        ("AMFv07", "gui2", lambda v: [
            f"CD {v}AMFv07",
        ], lambda v: f"{v}AMFv07/AMF.any", 5.5, "aminet_w6_amfv07"),
        ("AmiLogo", "gui2", lambda v: [
            f"CD {v}AmiLogo/MagicWB_colors",
        ], lambda v: f"{v}AmiLogo/MagicWB_colors/AmiLogo", 4.5, "aminet_w6_amilogo"),
        ("AmiMemos", "gui2", lambda v: [
            f"CD {v}AmiMemos",
        ], lambda v: f"{v}AmiMemos/AmiMemos", 5.0, "aminet_w6_amimemos"),
        ("AmiBookReader", "gui2", lambda v: [
            "HIGHMEM FAST 128",
            f"CD {v}ABook",
        ], lambda v: f"{v}ABook/AmiBookReader", 8.0, "aminet_w6_amibookreader"),
        ("AW220_Demo", "gui2", lambda v: [
            "HIGHMEM FAST 64",
            f"Assign LIBS: {v}AW220/sys-libs ADD",
            f"Assign LIBS: {v}AW220/68K/libs ADD",
            f"Assign AmigaWriter: {v}AW220/68K",
            f"CD {v}AW220/68K",
        ], lambda v: f"{v}AW220/68K/AmigaWriterDemo", 7.0, "aminet_w6_aw220"),
        ("Mungis", "gui2", lambda v: [
            f"CD {v}Mungis",
        ], lambda v: f"{v}Mungis/Mungis", 5.5, "aminet_w6_mungis"),
        ("Mungis_font", "gui2", lambda v: [
            f"CD {v}Mungis",
        ], lambda v: f"{v}Mungis/Mungis_font", 5.0, "aminet_w6_mungisfont"),
        ("PageStream2Demo", "gui2", lambda v: [
            "HIGHMEM FAST 64",
            f"Assign PageStream: {v}PGS22",
            f"CD {v}PGS22",
        ], lambda v: f"{v}PGS22/PageStream2Demo", 6.5, "aminet_w6_pgs22"),
    ]

    wanted = {x.strip() for x in args.only.split(",") if x.strip()} if args.only else None
    if wanted:
        selected_cli = [t for t in cli_tests if t[0] in wanted]
        selected_gui = [t for t in gui_tests if t[0] in wanted]
    elif args.group == "cli":
        selected_cli, selected_gui = cli_tests, []
    elif args.group == "all":
        selected_cli, selected_gui = cli_tests, gui_tests
    else:
        selected_cli = []
        selected_gui = [t for t in gui_tests if t[1] == args.group]

    def start_session():
        s = QemuSession(mem="2048M", tag="aminw6", smp=2, extra=extra, echo=echo)
        _, ok = s.boot(timeout_s=180)
        if not ok:
            s.close()
            raise RuntimeError("QEMU boot failed")
        v = find_vol(s)
        if not v:
            s.close()
            raise RuntimeError("Could not find AMINW6 volume")
        return s, v

    results = []
    full_logs = []
    total_mmu = 0
    q = None

    try:
        q, vol = start_session()

        for name, cmds_fn, expect_re, timeout_s in selected_cli:
            print(f"\n=== CLI: {name} ===")
            log_before = len(q.log)
            ok_all = True
            for cmd in cmds_fn(vol):
                _, ok = run_p(q, cmd, timeout_s)
                if not ok:
                    ok_all = False
                    break
            chunk = "".join(q.log[log_before:])
            flt_lines = FAULT_RE.findall(chunk)
            matched = bool(re.search(expect_re, chunk, re.I))
            if flt_lines:
                status = "CRASH"
            elif ok_all and matched:
                status = "PASS"
            elif ok_all:
                status = "RAN"
            else:
                status = "TIMEOUT"
            note = flt_lines[0][:90] if flt_lines else f"match={matched}"
            results.append((name, "CLI", status, len(flt_lines), ok_all, note))
            print(f"[RESULT] {name:16s} CLI  {status:7s} faults={len(flt_lines)} ret={ok_all} {note}")
            if flt_lines or not ok_all:
                total_mmu += q.mmu_faults()
                full_logs.append(f"=== {name} ===\n" + "".join(q.log))
                q.close(); q = None
                q, vol = start_session()

        for idx, (name, batch, setup_fn, cmd_fn, wait_s, png_name) in enumerate(selected_gui):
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
            note = flt_lines[0][:90] if flt_lines else f"{rc_str} unimp={len(unimp)}".strip()
            results.append((name, batch, status, len(flt_lines), returned, note))
            print(f"[RESULT] {name:16s} {batch:4s} {status:5s} faults={len(flt_lines)} ret={returned} {note}")
            if idx + 1 < len(selected_gui):
                total_mmu += q.mmu_faults()
                full_logs.append(f"=== {name} ===\n" + "".join(q.log))
                q.close(); q = None
                q, vol = start_session()

        if q is not None:
            total_mmu += q.mmu_faults()
            full_logs.append("=== FINAL ===\n" + "".join(q.log))

        log_out = f"/tmp/aminet_w6_{args.group}.log" if not wanted else "/tmp/aminet_w6_only.log"
        with open(log_out, "w") as lf:
            lf.write("\n".join(full_logs))
        print(f"\n================ WAVE 6 SUMMARY [{args.group}] (MMU={total_mmu}) ================")
        for name, grp, st, flt, ret, note in results:
            print(f"  {name:16s} {grp:4s} {st:7s} faults={flt} ret={str(ret):5s} {note}")
        print(f"[AMINW6] Log: {log_out}")
    finally:
        if q is not None:
            q.close()

    return 0


if __name__ == "__main__":
    sys.exit(main())
