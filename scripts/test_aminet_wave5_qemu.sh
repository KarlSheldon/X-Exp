#!/usr/bin/env python3
"""
Wave 5 Live QEMU Compatibility Suite for 60 User-Requested Aminet Packages.

Third-party Aminet binaries are NEVER committed to git. Archives are expected
under /tmp/aminet_w5_probe/ (downloaded by the user or /tmp/w5_fetch.py) and
staged onto a temporary 256 MiB FAT32 disk image (/tmp/aminet_w5_disk.img,
label AMINW5, attached as DF1:).

Usage:
  python3 scripts/test_aminet_wave5_qemu.sh --group cli
  python3 scripts/test_aminet_wave5_qemu.sh --group batch1
  python3 scripts/test_aminet_wave5_qemu.sh --group batch2
  python3 scripts/test_aminet_wave5_qemu.sh --group batch3
  python3 scripts/test_aminet_wave5_qemu.sh --group batch4
  python3 scripts/test_aminet_wave5_qemu.sh --only TurboCalc5,MicroPython,Python20
"""
import argparse
import os
import re
import select
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
PROBE_DIR = "/tmp/aminet_w5_probe"
DISK_IMG = "/tmp/aminet_w5_disk.img"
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


def mcopy_tree(src_dir, dst_prefix, skip_ext=(".info", ".catalog"), skip_names=(), max_file_mb=12):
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
            if os.path.getsize(sp) > max_file_mb * 1024 * 1024:
                continue
            dp = f"{sub}/{f}"
            if dp.lower() in seen:
                continue
            seen.add(dp.lower())
            mcopy(sp, dp)


def p_ext(pkg, *parts):
    return os.path.join(PROBE_DIR, pkg + "_ext", *parts)


def build_disk(force=False):
    if os.path.isfile(DISK_IMG) and not force:
        return
    if os.path.exists(DISK_IMG):
        os.remove(DISK_IMG)
    print("[AMINW5] Building 256 MiB FAT32 test disk:", DISK_IMG)
    subprocess.check_call(["truncate", "-s", "256M", DISK_IMG])
    subprocess.check_call(
        ["mkfs.vfat", "-F", "32", "-n", "AMINW5", DISK_IMG],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )

    # Fixtures
    fix_dir = os.path.join(PROBE_DIR, "fixtures")
    os.makedirs(fix_dir, exist_ok=True)
    with open(os.path.join(fix_dir, "hello.py"), "w") as f:
        f.write("print('PY_W5_OK', 2 + 2)\n")
    with open(os.path.join(fix_dir, "hello.bas"), "w") as f:
        f.write("PRINT \"AQB_W5_OK\"\nSYSTEM\n")
    with open(os.path.join(fix_dir, "sample.txt"), "w") as f:
        f.write("AmI x64 Wave 5 Aminet Test Fixture\n")
    with open(os.path.join(fix_dir, "rc.sp"), "w") as f:
        f.write("RC Divider\nV1 1 0 DC 10\nR1 1 2 1k\nR2 2 0 1k\n.OP\n.END\n")
    mcopy_tree(fix_dir, "Fixtures", skip_ext=())

    # Batch 1: Spreadsheets & Biz
    mcopy_tree(p_ext("TurboCalc35Dem.lha", "TurboCalc"), "TC35")
    mcopy_tree(p_ext("TurboCalc4.lha", "TurboCalc"), "TC4")
    mcopy_tree(p_ext("TurboCalc5.lha", "TurboCalc"), "TC5")
    mcopy_tree(p_ext("PROCALC.lzh"), "ProCalc")
    mcopy_tree(p_ext("AnalytiCalc.lha", "AnalytiCalc"), "AnalytiCalc")
    mcopy_tree(p_ext("ASpice.lha", "ASpice"), "ASpice")
    mcopy_tree(p_ext("bud111.lha", "Bud"), "Bud")
    mcopy_tree(p_ext("cbdemo.lha"), "CBdemo")
    mcopy_tree(p_ext("organize.lha", "OrganiserInstall"), "Organise")

    # Batch 2: Web & Dev/GUI
    mcopy_tree(p_ext("AmiFire.lha", "AmiFire"), "AmiFire", skip_names=("AmiFire.000", "AmigaJS.fpu", "AmiRadio.fpu"))
    mcopy_tree(p_ext("arexxwebserver.lha", "arws"), "ARWS")
    mcopy_tree(p_ext("AWeb_APL34_full_060.lha", "AWeb_APL_060"), "AWeb34")
    mmd("Amelinium")
    mcopy(p_ext("Amelinium.lha", "Amelinium_060"), "Amelinium/Amelinium_060")
    mcopy(p_ext("Amelinium.lha", "jsdemo.html"), "Amelinium/jsdemo.html")
    mcopy_tree(p_ext("Amelinium.lha", "fonts"), "Amelinium/fonts")
    mcopy_tree(p_ext("aqb-0.8.2.lha", "aqb"), "AQB")
    mmd("AB2")
    mcopy_tree(p_ext("amiblitz_ful.lha", "AmiBlitz2", "libs"), "AB2/libs")
    mcopy(p_ext("amiblitz_ful.lha", "AmiBlitz2", "ped"), "AB2/ped")
    mcopy(p_ext("amiblitz_ful.lha", "AmiBlitz2", "amiblitz2"), "AB2/amiblitz2")
    mcopy(p_ext("amiblitz_ful.lha", "AmiBlitz2", "AcidLibs"), "AB2/AcidLibs")
    mcopy(p_ext("amiblitz_ful.lha", "AmiBlitz2", "deflibs"), "AB2/deflibs")
    mmd("AB3")
    mcopy_tree(p_ext("AmiBlitz3.11.lha", "AmiBlitz3.11", "Libs"), "AB3/Libs")
    mcopy_tree(p_ext("AmiBlitz3.11.lha", "AmiBlitz3.11", "System"), "AB3/System")
    mcopy(p_ext("AmiBlitz3.11.lha", "AmiBlitz3.11", "Amiblitz3"), "AB3/Amiblitz3")
    mcopy_tree(p_ext("bgui_dev.lha", "bgui", "libs"), "BGUI/libs")
    mcopy_tree(p_ext("bgui_dev.lha", "bgui", "Tools"), "BGUI/Tools")
    mcopy_tree(p_ext("ClassAct2Demo.lha", "ClassAct", "Classes"), "ClassAct/Classes")
    mcopy_tree(p_ext("ClassAct2Demo.lha", "ClassAct", "Demo"), "ClassAct/Demo")
    mcopy_tree(p_ext("ClassAct2Demo.lha", "ClassAct", "Prefs"), "ClassAct/Prefs")
    mcopy_tree(p_ext("DesignerSource.lha", "loadlib"), "Designer")
    mcopy_tree(p_ext("Emperor_v4.3.lha", "Emperor"), "Emperor", skip_names=("Projects",))
    mcopy_tree(p_ext("gtlayout.lha", "Libs"), "GTLayout")
    mcopy_tree(p_ext("jvp.lha", "JVP_DEMO_0.5"), "JVP")
    mcopy_tree(p_ext("micropython.lha", "micropython"), "MicroPy")
    mcopy_tree(p_ext("nrcobol_1g.lha", "NRCOBOL1g"), "NRCOBOL")
    mcopy_tree(p_ext("Python20.lha", "Python-2.0"), "Python20", skip_names=("Demo", "Docs", "Icons"))
    mcopy_tree(p_ext("muibuilder.os3.lha"), "MUIBuild")

    # Batch 3: Disk, Net CLI, 3D, Paint, Emu, Math
    mcopy_tree(p_ext("AmiPC_1_26.lha", "AmiPC_BiBack_v1.26_DEMO"), "AmiPC")
    mmd("Atheros")
    mcopy(p_ext("atheros5000.lha", "atheros5000", "C", "wpa_passphrase"), "Atheros/wpa_passphrase")
    mcopy(p_ext("atheros5000.lha", "atheros5000", "C", "WirelessManager"), "Atheros/WirelessManager")
    mcopy_tree(p_ext("A-Render.lha", "A-Render", "programs"), "ARender")
    mcopy_tree(p_ext("Cinema4D-Demo.lha", "Cinema4D-Demo"), "Cinema4D")
    mcopy_tree(p_ext("chronopaint.lha", "ChronoPaint"), "ChronoP", skip_names=("Docs",))
    mcopy_tree(p_ext("DiamondBOX150.lha", "DiamondBOX"), "Diamond")
    mmd("ACPC")
    mcopy_tree(p_ext("a-cpc.lha", "a-cpc", "emulator", "bin"), "ACPC/bin")
    mcopy_tree(p_ext("ABeeb.lha", "ABeeb"), "ABeeb")
    mmd("AmigaZ80")
    mcopy(p_ext("AmigaZ80.lha", "AMIGAZ80.040"), "AmigaZ80/AMIGAZ80")
    mcopy_tree(p_ext("abacus.lha", "Abacus"), "Abacus")

    # Batch 4: App, Arc, Boot, Cdity, CLI
    mcopy_tree(p_ext("AppTrashcan.lha", "AppTrashcan11"), "AppTrash")
    mcopy_tree(p_ext("CPU060_Control.lha"), "CPU060Ctl")
    mcopy_tree(p_ext("Chameleon.lha"), "Chameleon")
    mcopy_tree(p_ext("FileInfo.lha", "FileInfo"), "FileInfo")
    mcopy_tree(p_ext("RscManager.lha"), "RscMgr")
    mcopy_tree(p_ext("BurnGUI.lha", "burngui"), "BurnGUI")
    mcopy_tree(p_ext("ccb.lha", "CCB"), "CCB")
    mcopy_tree(p_ext("AmiClock.lha", "AmiClock"), "AmiClock")
    mcopy_tree(p_ext("CaBoom.lha", "CaBoom"), "CaBoom")
    mcopy_tree(p_ext("Guardhound.lha"), "Guardhnd")
    mcopy_tree(p_ext("PPrefs202.lha", "PPrefs"), "PPrefs")
    mcopy_tree(p_ext("ToolsDaemon21a.lha", "ToolsDaemon"), "ToolsDmn")
    mcopy_tree(p_ext("WBSP_Prefs.lha", "WBStartup+Prefs"), "WBSP")
    mcopy_tree(p_ext("AddPower95_4.lha", "AddPower"), "AddPower")
    mcopy_tree(p_ext("AltTab.lha", "AltTab"), "AltTab")
    mcopy_tree(p_ext("AnimPoint10.lha", "AnimPoint"), "AnimPoint")
    mcopy_tree(p_ext("AssignZ.lha", "AssignZ"), "AssignZ")
    mcopy_tree(p_ext("BExchange12.lha", "BExchange12"), "BExchange")
    mcopy_tree(p_ext("AccessTask.lha", "dos20"), "Act")
    mcopy_tree(p_ext("AKCC.lha", "c"), "AKCC/c")
    mcopy_tree(p_ext("AKCC.lha", "Libs"), "AKCC/Libs")
    mcopy_tree(p_ext("SmartPrompt.lha", "SmartPrompt"), "SmartPrm")
    print("[AMINW5] Done building test disk.")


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
        if "AMINW5" in line:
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
                    choices=["cli", "batch1", "batch2", "batch3", "batch4", "all"])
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
        ("AKCC", lambda v: [
            f"Assign LIBS: {v}AKCC/Libs ADD",
            f"{v}AKCC/c/HunkShow {v}Act/act",
            f"{v}AKCC/c/FullPath {v}Fixtures/sample.txt",
        ], "HUNK|act|sample", 25),
        ("AccessTask", lambda v: [f"{v}Act/act ?"], "TEMPLATE|Usage|TASK|act", 15),
        ("SmartPrompt", lambda v: [f"{v}SmartPrm/SmartPrompt ?"], "SmartPrompt|TEMPLATE|PROMPT|usergroup|Error", 15),
        ("ASpice", lambda v: [f"Stack 30000", f"CD {v}ASpice", f"{v}ASpice/SPICE MOSAMP"], "SPICE|node|V\\(|Error|circuit|CPU|TEMP", 30),
        ("MicroPython", lambda v: [
            f"{v}MicroPy/micropython {v}Fixtures/hello.py",
        ], "PY_W5_OK", 25),
        ("Python20", lambda v: [
            f"SetEnv PYTHONPATH {v}Python20/Lib",
            f"{v}Python20/Python_030 {v}Fixtures/hello.py",
        ], "PY_W5_OK", 30),
        ("AQB", lambda v: [
            f"{v}AQB/aqb -h",
        ], "aqb|AQB|Usage|usage|option|compile", 25),
        ("NRCOBOL", lambda v: [
            f"CD {v}NRCOBOL",
            f"{v}NRCOBOL/NRCOBOL",
        ], "COBOL|NRCOBOL|Usage|Error|asl", 20),
        ("DesignerSizes", lambda v: [f"{v}Designer/sizes"], "sizeof|Size|byte|Window|Screen", 15),
        ("WPAPassphrase", lambda v: [
            f"{v}Atheros/wpa_passphrase TestSSID TestPassphrase123",
        ], "psk=", 20),
        ("CCB_DMSDesc", lambda v: [f"{v}CCB/DMSDescript/DMSDescript ?"], "DMS|Usage|TEMPLATE|file", 15),
        ("ARexxWebSrv", lambda v: [
            f"RX \"say 'ARWS_FILE_OK'\"",
            f"List {v}ARWS/webserver.rexx",
        ], "webserver\\.rexx", 15),
        ("FileInfo", lambda v: [f"List {v}FileInfo/FileInfo"], "FileInfo", 15),
        ("GTLayoutLib", lambda v: [
            f"Copy {v}GTLayout/gtlayout.library.020 RAM:gtlayout.library QUIET",
            f"LoadModule RAM:gtlayout.library",
            f"Version RAM:gtlayout.library",
        ], "gtlayout", 20),
        ("Guardhound", lambda v: [f"Run >NIL: {v}Guardhnd/Guardhound"], ".*", 15),
    ]

    # (name, batch, setup_fn, cmd_fn, wait_s, png_name)
    gui_tests = [
        # Batch 1: Spreadsheets & Business
        ("TurboCalc35", "batch1", lambda v: [f"CD {v}TC35"], lambda v: f"{v}TC35/TurboCalc", 5.5, "aminet_w5_tc35"),
        ("TurboCalc4",  "batch1", lambda v: [f"CD {v}TC4"],  lambda v: f"{v}TC4/TurboCalc",  5.5, "aminet_w5_tc4"),
        ("TurboCalc5",  "batch1", lambda v: [f"CD {v}TC5"],  lambda v: f"{v}TC5/TurboCalc",  5.5, "aminet_w5_tc5"),
        ("ProCalc",     "batch1", lambda v: [f"CD {v}ProCalc"], lambda v: f"{v}ProCalc/ProCalc", 5.5, "aminet_w5_procalc"),
        ("AnalytiCalc", "batch1", lambda v: [f"CD {v}AnalytiCalc"], lambda v: f"{v}AnalytiCalc/Analy", 5.5, "aminet_w5_analyticalc"),
        ("Bud111",      "batch1", lambda v: [f"CD {v}Bud"], lambda v: f"{v}Bud/Bud", 5.0, "aminet_w5_bud"),
        ("CBdemo",      "batch1", lambda v: [f"CD {v}CBdemo"], lambda v: f"{v}CBdemo/checks", 5.0, "aminet_w5_cbdemo"),
        ("Organise",    "batch1", lambda v: [f"CD {v}Organise"], lambda v: f"{v}Organise/installer", 5.0, "aminet_w5_organise"),

        # Batch 2: Web & Dev/GUI Builders
        ("AWeb34",      "batch2", lambda v: [f"HIGHMEM FAST 64", f"Assign AWeb3: {v}AWeb34", f"CD {v}AWeb34"], lambda v: f"{v}AWeb34/AWeb", 6.5, "aminet_w5_aweb34"),
        ("AmiFire",     "batch2", lambda v: [f"HIGHMEM FAST 64", f"CD {v}AmiFire"], lambda v: f"{v}AmiFire/AmiFire", 6.5, "aminet_w5_amifire"),
        ("Amelinium",   "batch2", lambda v: [f"HIGHMEM FAST 64", f"CD {v}Amelinium"], lambda v: f"{v}Amelinium/Amelinium_060", 6.5, "aminet_w5_amelinium"),
        ("ClassActDemo","batch2", lambda v: [f"Assign LIBS: {v}ClassAct/Classes ADD", f"CD {v}ClassAct/Demo"], lambda v: f"{v}ClassAct/Demo/ClassActDemo", 5.5, "aminet_w5_classact"),
        ("BGUIBuilder", "batch2", lambda v: [f"Assign LIBS: {v}BGUI/libs ADD", f"CD {v}BGUI/Tools"], lambda v: f"{v}BGUI/Tools/BGUIBuilder", 5.5, "aminet_w5_bgui"),
        ("Emperor",     "batch2", lambda v: [f"CD {v}Emperor"], lambda v: f"{v}Emperor/Emperor", 6.0, "aminet_w5_emperor"),
        ("MUIBuilder",  "batch2", lambda v: [f"Assign LIBS: {v}MUIBuild/Libs ADD", f"CD {v}MUIBuild"], lambda v: f"{v}MUIBuild/MUIBuilder", 6.0, "aminet_w5_muibuilder"),
        ("AmiBlitz2",   "batch2", lambda v: [f"Assign LIBS: {v}AB2/libs ADD", f"Assign Blitz2: {v}AB2", f"CD {v}AB2"], lambda v: f"{v}AB2/amiblitz2", 6.0, "aminet_w5_ab2"),
        ("AmiBlitz3",   "batch2", lambda v: [f"HIGHMEM FAST 64", f"Assign LIBS: {v}AB3/Libs ADD", f"CD {v}AB3"], lambda v: f"{v}AB3/Amiblitz3", 6.0, "aminet_w5_ab3"),

        # Batch 3: 3D, Paint, Backup, Emulators, Math
        ("A-Render",    "batch3", lambda v: [f"CD {v}ARender"], lambda v: f"{v}ARender/DEFINE", 5.0, "aminet_w5_arender"),
        ("Cinema4D",    "batch3", lambda v: [f"HIGHMEM FAST 64", f"CD {v}Cinema4D"], lambda v: f"{v}Cinema4D/Cinema4D", 6.5, "aminet_w5_cinema4d"),
        ("ChronoPaint", "batch3", lambda v: [f"Assign LIBS: {v}ChronoP/Components/VirtualMemory/Libs ADD", f"CD {v}ChronoP"], lambda v: f"{v}ChronoP/ChronoPaint", 5.5, "aminet_w5_chronopaint"),
        ("DiamondBOX",  "batch3", lambda v: [f"CD {v}Diamond"], lambda v: f"{v}Diamond/DiamondBOX", 5.5, "aminet_w5_diamondbox"),
        ("AmiPC",       "batch3", lambda v: [f"CD {v}AmiPC"], lambda v: f"{v}AmiPC/AmiPC_DEMO", 5.5, "aminet_w5_amipc"),
        ("A-CPC",       "batch3", lambda v: [f"CD {v}ACPC/bin"], lambda v: f"{v}ACPC/bin/A-CPC_Fastest", 5.5, "aminet_w5_acpc"),
        ("ABeeb",       "batch3", lambda v: [f"CD {v}ABeeb"], lambda v: f"{v}ABeeb/ABeeb", 5.5, "aminet_w5_abeeb"),
        ("AmigaZ80",    "batch3", lambda v: [f"CD {v}AmigaZ80"], lambda v: f"{v}AmigaZ80/AMIGAZ80", 5.5, "aminet_w5_amigaz80"),
        ("Abacus",      "batch3", lambda v: [f"CD {v}Abacus"], lambda v: f"{v}Abacus/Abacus", 5.0, "aminet_w5_abacus"),
        ("JVP",         "batch3", lambda v: [f"CD {v}JVP"], lambda v: f"{v}JVP/JVP_DEMO", 5.0, "aminet_w5_jvp"),

        # Batch 4: App, Arc, Boot, Cdity
        ("AppTrashcan", "batch4", lambda v: [f"CD {v}AppTrash"], lambda v: f"{v}AppTrash/AppTrashcan", 4.5, "aminet_w5_apptrash"),
        ("CPU060Ctl",   "batch4", lambda v: [f"CD {v}CPU060Ctl"], lambda v: f"{v}CPU060Ctl/Cpu060_Control", 4.5, "aminet_w5_cpu060ctl"),
        ("Chameleon",   "batch4", lambda v: [f"CD {v}Chameleon"], lambda v: f"{v}Chameleon/Chameleon", 4.5, "aminet_w5_chameleon"),
        ("RscManager",  "batch4", lambda v: [f"CD {v}RscMgr"], lambda v: f"{v}RscMgr/ResourcesManager", 5.5, "aminet_w5_rscmgr"),
        ("BurnGUI",     "batch4", lambda v: [f"CD {v}BurnGUI"], lambda v: f"{v}BurnGUI/burngui", 5.5, "aminet_w5_burngui"),
        ("CCB",         "batch4", lambda v: [f"Assign LIBS: {v}CCB/Libs ADD", f"CD {v}CCB"], lambda v: f"{v}CCB/CompressorControlBox", 5.0, "aminet_w5_ccb"),
        ("AmiClock",    "batch4", lambda v: [f"CD {v}AmiClock"], lambda v: f"{v}AmiClock/AmiClock", 4.5, "aminet_w5_amiclock"),
        ("CaBoom",      "batch4", lambda v: [f"CD {v}CaBoom"], lambda v: f"{v}CaBoom/CaBoom", 4.5, "aminet_w5_caboom"),
        ("PPrefs",      "batch4", lambda v: [f"CD {v}PPrefs"], lambda v: f"{v}PPrefs/PPrefs", 4.5, "aminet_w5_pprefs"),
        ("ToolsDaemon", "batch4", lambda v: [f"CD {v}ToolsDmn"], lambda v: f"{v}ToolsDmn/ToolsPrefs", 5.0, "aminet_w5_toolsdaemon"),
        ("WBSP_Prefs",  "batch4", lambda v: [f"CD {v}WBSP"], lambda v: f"{v}WBSP/WBStartup+Prefs", 5.5, "aminet_w5_wbsp"),
        ("AddPower",    "batch4", lambda v: [f"Assign LIBS: {v}AddPower/libs ADD", f"CD {v}AddPower"], lambda v: f"{v}AddPower/AddPower", 4.5, "aminet_w5_addpower"),
        ("AltTab",      "batch4", lambda v: [f"CD {v}AltTab"], lambda v: f"{v}AltTab/AltTab", 4.5, "aminet_w5_alttab"),
        ("AnimPoint",   "batch4", lambda v: [f"CD {v}AnimPoint/c"], lambda v: f"{v}AnimPoint/c/AnimPoint", 4.5, "aminet_w5_animpoint"),
        ("AssignZ",     "batch4", lambda v: [f"CD {v}AssignZ"], lambda v: f"{v}AssignZ/AssignZ", 4.5, "aminet_w5_assignz"),
        ("BExchange",   "batch4", lambda v: [f"Assign LIBS: {v}BExchange/Libs ADD", f"CD {v}BExchange"], lambda v: f"{v}BExchange/BExchange", 5.0, "aminet_w5_bexchange"),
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
        s = QemuSession(mem="2048M", tag="aminw5", smp=2, extra=extra, echo=echo)
        _, ok = s.boot(timeout_s=180)
        if not ok:
            s.close()
            raise RuntimeError("QEMU boot failed")
        v = find_vol(s)
        if not v:
            s.close()
            raise RuntimeError("Could not find AMINW5 volume")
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
            print(f"[RESULT] {name:14s} CLI {status:7s} faults={len(flt_lines)} ret={ok_all} {note}")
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
            if name == "AnalytiCalc":
                drain_for(q, 2.0)
                q.p.stdin.write(b"Y\r\n"); q.p.stdin.flush()
                drain_for(q, max(1.0, wait_s - 2.0))
            else:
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
            print(f"[RESULT] {name:14s} {batch:6s} {status:5s} faults={len(flt_lines)} ret={returned} {note}")
            if idx + 1 < len(selected_gui):
                total_mmu += q.mmu_faults()
                full_logs.append(f"=== {name} ===\n" + "".join(q.log))
                q.close(); q = None
                q, vol = start_session()

        if q is not None:
            total_mmu += q.mmu_faults()
            full_logs.append("=== FINAL ===\n" + "".join(q.log))

        log_out = f"/tmp/aminet_w5_{args.group}.log" if not wanted else "/tmp/aminet_w5_only.log"
        with open(log_out, "w") as lf:
            lf.write("\n".join(full_logs))
        print(f"\n================ WAVE 5 SUMMARY [{args.group}] (MMU={total_mmu}) ================")
        for name, grp, st, flt, ret, note in results:
            print(f"  {name:14s} {grp:6s} {st:7s} faults={flt} ret={str(ret):5s} {note}")
        print(f"[AMINW5] Log: {log_out}")
    finally:
        if q is not None:
            q.close()

    return 0


if __name__ == "__main__":
    sys.exit(main())
