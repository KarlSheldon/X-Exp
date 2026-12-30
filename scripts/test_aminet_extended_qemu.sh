#!/usr/bin/env python3
"""
Wave 3 Live QEMU verification of extended unmodified m68k Aminet apps & commercial demos:
  1. ClassAct2Demo: ListBrowserExample, ClickTabExample, pageexample, LayoutExample
  2. AWeb 3.2 Commercial Demo (ClassAct browser with aweblib plugins)
  3. BlacksEditor (BED030+)
  4. microgolded (ed)
  5. SnoopDos (system call monitor)
  6. SysInfo 4.4 (classic Exec/CPU/speed diagnostic)
  7. DiskMaster2 (classic file manager)
  8. Scout (MUI + NList + identify.library system monitor)

Third-party Aminet binaries are NEVER committed to git; they are staged from
/tmp/aminet_ext_probe into a temporary FAT32 disk image (/tmp/aminet_ext_disk.img)
attached as a second USB drive.
"""
import argparse
import os
import re
import select
import shutil
import socket
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
PROBE_DIR = "/tmp/aminet_ext_probe"
DISK_IMG = "/tmp/aminet_ext_disk.img"
PROMPT_RE = re.compile(r"1\.[^\r\n>]*>")


def mmd(path):
    subprocess.run(["mmd", "-i", DISK_IMG, f"::{path}"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def mcopy(src, dst):
    subprocess.check_call(["mcopy", "-o", "-i", DISK_IMG, src, f"::{dst}"],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def mcopy_tree(src_dir, dst_prefix):
    if not os.path.isdir(src_dir):
        return
    mmd(dst_prefix)
    for root, dirs, files in os.walk(src_dir):
        rel = os.path.relpath(root, src_dir)
        sub = dst_prefix if rel == "." else f"{dst_prefix}/{rel}".replace("\\", "/")
        for d in dirs:
            mmd(f"{sub}/{d}")
        for f in files:
            if f.endswith(".info") and len(f) > 5:
                continue
            sp = os.path.join(root, f)
            if os.path.isfile(sp):
                mcopy(sp, f"{sub}/{f}")


def build_ext_disk():
    if os.path.exists(DISK_IMG):
        os.remove(DISK_IMG)
    subprocess.check_call(["truncate", "-s", "64M", DISK_IMG])
    subprocess.check_call(["mkfs.vfat", "-F", "32", "-n", "AMINEXT", DISK_IMG],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    # 1. ClassAct2Demo selected examples (using OS built-in ClassAct/ReAction libs!)
    mmd("CA")
    ca_ex = os.path.join(PROBE_DIR, "ClassAct2Demo.lha_ext", "ClassAct", "Examples")
    for rel, dst in [
        ("ListBrowser/ListBrowserExample", "CA/LBEx"),
        ("ClickTab/ClickTabExample", "CA/CTEx"),
        ("ClickTab/pageexample", "CA/PageEx"),
        ("Layout/LayoutExample", "CA/LayEx"),
        ("RadioButton/radioexample", "CA/RadEx"),
        ("SpeedBar/speedbarexample", "CA/SBEx"),
    ]:
        p = os.path.join(ca_ex, rel)
        if os.path.isfile(p):
            mcopy(p, dst)

    # 2. AWeb 3.2 Demo (merge lowercase aweb32demo + uppercase AWeb32DEMO)
    mmd("AWeb")
    aw_hi = os.path.join(PROBE_DIR, "AWeb.lha_ext", "AWeb32DEMO")
    aw_lo = os.path.join(PROBE_DIR, "AWeb.lha_ext", "aweb32demo")
    for f in ("AWeb", "AWebCfg"):
        p = os.path.join(aw_lo, f)
        if os.path.isfile(p):
            mcopy(p, f"AWeb/{f}")
    for sub in ("aweblib", "images", "2MBSettings"):
        mcopy_tree(os.path.join(aw_hi, sub), f"AWeb/{sub}")

    # 3. BlacksEditor
    mmd("BED")
    bed_dir = os.path.join(PROBE_DIR, "BlacksEditor.lha_ext", "BlacksEditor")
    for f in ("BED030+", "BED"):
        p = os.path.join(bed_dir, f)
        if os.path.isfile(p):
            mcopy(p, f"BED/{f}")
    mcopy_tree(os.path.join(bed_dir, "Support"), "BED/Support")

    # 4. microgolded
    mmd("GED")
    ged_en = os.path.join(PROBE_DIR, "microgolded.lha_ext", "microgolded", "english")
    if os.path.isfile(os.path.join(ged_en, "ed")):
        mcopy(os.path.join(ged_en, "ed"), "GED/ed")
    mcopy_tree(os.path.join(PROBE_DIR, "microgolded.lha_ext", "microgolded", "schemes"), "GED/schemes")

    # 5. SnoopDos
    mmd("SnoopDos")
    sd_p = os.path.join(PROBE_DIR, "SnoopDos.lha_ext", "snoopdos")
    if os.path.isfile(sd_p):
        mcopy(sd_p, "SnoopDos/snoopdos")

    # 6. SysInfo
    mmd("SysInfo")
    si_dir = os.path.join(PROBE_DIR, "SysInfo.lha_ext", "SysInfo")
    for f in ("SysInfo", "SysInfo.boards"):
        p = os.path.join(si_dir, f)
        if os.path.isfile(p):
            mcopy(p, f"SysInfo/{f}")

    # 7. DiskMaster2
    mmd("DM2")
    dm_dir = os.path.join(PROBE_DIR, "DiskMaster.lha_ext", "DiskMaster2")
    for f in ("DiskMaster2", "MyDiskMaster2.prefs"):
        p = os.path.join(dm_dir, f)
        if os.path.isfile(p):
            mcopy(p, f"DM2/{f}")

    # 8. Scout
    mmd("Scout")
    sc_dir = os.path.join(PROBE_DIR, "Scout_os3.lha_ext", "Scout")
    if os.path.isfile(os.path.join(sc_dir, "Scout.os3")):
        mcopy(os.path.join(sc_dir, "Scout.os3"), "Scout/Scout")
        mcopy_tree(os.path.join(sc_dir, "libs"), "Scout/libs")
        mcopy_tree(os.path.join(sc_dir, "MUI"), "Scout/MUI")

    print(f"[AMINEXT] Built FAT32 test disk: {DISK_IMG}")


def mon_cmd(mon_sock, line, wait_s=0.15):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        s.settimeout(3.0)
        s.connect(mon_sock)
        s.recv(4096)
        s.sendall((line + "\n").encode())
        time.sleep(wait_s)
        try:
            s.recv(4096)
        except Exception:
            pass
    finally:
        s.close()


def capture_png(mon_sock, out_png):
    ppm = "/tmp/aminext_cap.ppm"
    if os.path.exists(ppm):
        os.remove(ppm)
    mon_cmd(mon_sock, f"screendump {ppm}", wait_s=0.5)
    for _ in range(15):
        if os.path.exists(ppm) and os.path.getsize(ppm) > 10000:
            break
        time.sleep(0.15)
    if os.path.exists(ppm) and os.path.getsize(ppm) > 10000:
        from PIL import Image
        Image.open(ppm).save(out_png)
        print(f"[CAP] Saved {out_png}")
        return True
    print(f"[CAP] FAILED {out_png}")
    return False


def drain_for(q, seconds):
    acc = ""
    end = time.time() + seconds
    while time.time() < end:
        r, _, _ = select.select([q.p.stdout], [], [], 0.2)
        if r:
            ch = os.read(q.p.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            q.log.append(txt)
            if q.echo:
                sys.stdout.write(txt)
                sys.stdout.flush()
    return acc


def send_line(q, cmd):
    q.p.stdin.write((cmd + "\r\n").encode())
    q.p.stdin.flush()


def find_vol(q):
    q.run("Info", (), 20)
    for vol in ("DF1:", "AMINEXT:", "PC0:", "DF0:", "DH1:", "USB1:", "FAT0:", "DH2:"):
        ok, _, out = q.run(f"Dir {vol}", (), 20)
        if ok and ("SysInfo" in out or "SYSINFO" in out.upper() or "SnoopDos" in out or "SNOOPDOS" in out.upper()):
            print(f"\n[AMINEXT] Found staged volume: {vol}")
            return vol
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    ap.add_argument("--only", default="")
    ap.add_argument("--echo", action="store_true", default=True)
    args = ap.parse_args()

    build_ext_disk()
    extra = [
        "-drive", f"if=none,id=aminext,file={DISK_IMG},format=raw,snapshot=on",
        "-device", "usb-storage,bus=xhci.0,drive=aminext",
    ]
    all_tests = [
        ("ClassAct_LBEx", "CA", "LBEx", 4.0, "aminet_ext_ca_lb", False),
        ("ClassAct_CTEx", "CA", "CTEx", 4.0, "aminet_ext_ca_ct", False),
        ("ClassAct_PageEx", "CA", "PageEx", 4.0, "aminet_ext_ca_page", False),
        ("ClassAct_LayEx", "CA", "LayEx", 4.0, "aminet_ext_ca_lay", False),
        ("SysInfo", "SysInfo", "SysInfo", 5.0, "aminet_ext_sysinfo", False),
        ("SnoopDos", "SnoopDos", "snoopdos", 4.0, "aminet_ext_snoopdos", False),
        ("DiskMaster2", "DM2", "DiskMaster2", 4.5, "aminet_ext_dm2", False),
        ("BlacksEditor", "BED", "BED030+", 4.5, "aminet_ext_bed", False),
        ("MicroGoldED", "GED", "ed", 4.5, "aminet_ext_ged", False),
        ("AWeb32Demo", "AWeb", "AWeb", 6.0, "aminet_ext_aweb", True),
        ("Scout", "Scout", "Scout", 6.0, "aminet_ext_scout", True),
    ]
    wanted = set(x.strip() for x in args.only.split(",") if x.strip()) if args.only else None
    tests = [t for t in all_tests if not wanted or t[0] in wanted]

    def start_session():
        s = QemuSession(mem="2048M", tag="aminext", smp=4, extra=extra, echo=args.echo)
        _, ok = s.boot(timeout_s=180)
        if not ok:
            s.close()
            raise RuntimeError("boot failed")
        v = find_vol(s)
        if not v:
            s.close()
            raise RuntimeError("Could not find AMINEXT volume")
        return s, v

    def wait_prompt(s, timeout_s=20):
        acc = ""
        start = time.time()
        while time.time() - start < timeout_s:
            if PROMPT_RE.search(acc):
                return acc, True
            r, _, _ = select.select([s.p.stdout], [], [], 0.2)
            if r:
                ch = os.read(s.p.stdout.fileno(), 4096)
                if not ch:
                    break
                txt = ch.decode(errors="replace")
                acc += txt
                s.log.append(txt)
                if s.echo:
                    sys.stdout.write(txt)
                    sys.stdout.flush()
        return acc, bool(PROMPT_RE.search(acc))

    def run_p(s, line, timeout_s=20):
        s.send(line)
        return wait_prompt(s, timeout_s)

    results = []
    full_logs = []
    total_mmu = 0
    q = None
    try:
        q, vol = start_session()
        for idx, (name, subdir, exe, wait_s, png_name, needs_extra) in enumerate(tests):
            print(f"\n================ TEST ({idx+1}/{len(tests)}): {name} ================")
            if needs_extra and name == "Scout":
                run_p(q, "MakeDir RAM:Libs", 10)
                run_p(q, f"Copy {vol}Scout/libs/identify.library RAM:Libs/ QUIET", 20)
                run_p(q, f"Copy {vol}Scout/MUI/#? MUI:Libs/mui/ QUIET", 20)
                run_p(q, "Assign LIBS: RAM:Libs ADD", 10)
            elif needs_extra and name == "AWeb32Demo":
                run_p(q, f"Assign AWeb3: {vol}AWeb", 10)
            run_p(q, f"CD {vol}{subdir}", 15)
            log_before = len(q.log)
            q.send(f"{vol}{subdir}/{exe}")
            drain_for(q, wait_s)
            q.screenshot(args.png_dir, png_name)
            chunk = "".join(q.log[log_before:])
            has_exc = ("EXCEPTION" in chunk or "GURU" in chunk or "BUS ERROR" in chunk or "ADDR ERROR" in chunk or "[68060 MMU FAULT]" in chunk)
            has_fail_open = ("OpenLibrary(" in chunk and "NULL" in chunk) or ("missing" in chunk.lower())
            unimp = re.findall(r"(?:UNIMP|TODO|STUB|MISSING)[^\n]{0,80}", chunk)
            q.p.stdin.write(b"\x03")
            q.p.stdin.flush()
            tail = drain_for(q, 1.5)
            returned = bool(PROMPT_RE.search(tail))
            status = "CRASH" if has_exc else "RUN"
            results.append((name, status, len(unimp), has_fail_open, returned, "; ".join(unimp[:2])))
            print(f"[RESULT] {name}: {status} unimp={len(unimp)} fail_open={has_fail_open} returned={returned}")
            if (not returned or has_exc) and idx + 1 < len(tests):
                print(f"[AMINEXT] Rebooting fresh QEMU session after {name}...")
                total_mmu += q.mmu_faults()
                full_logs.append(f"=== {name} ===\n" + "".join(q.log))
                q.close()
                q = None
                q, vol = start_session()

        if q is not None:
            total_mmu += q.mmu_faults()
            full_logs.append("=== FINAL ===\n" + "".join(q.log))

        print(f"\n================ WAVE 3 SUMMARY (MMU={total_mmu}) ================")
        for r in results:
            print(f"  {r[0]:18s} {r[1]:6s} unimp={r[2]} fail_open={r[3]} ret={r[4]} {r[5]}")
        with open("/tmp/aminet_ext_serial.log", "w") as lf:
            lf.write("\n".join(full_logs))
        print("[AMINEXT] Full serial log saved to /tmp/aminet_ext_serial.log")
    finally:
        if q is not None:
            q.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
