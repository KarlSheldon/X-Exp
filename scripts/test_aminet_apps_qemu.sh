#!/usr/bin/env python3
"""
Native QEMU verification of 6 unmodified m68k Amiga system-friendly apps from Aminet:
  1. lha.run (+ self-extracted lha_68020/68040/68060 listing & extracting IntuiMines.lha)
  2. UnZip (UnZIP552 -v and extracting test.zip into RAM:unzip_test)
  3. IntuiMines (classic Intuition + planar Image + Gadget[450] + mathffp/mathtrans)
  4. KingCalc (GadTools + Graphics + Intuition + Utility)
  5. IntuiCalc_E (+ bundled mtool.library loaded on demand via ramlib from PROGDIR:/cwd)
  6. muicalc (MUI_Calc125 via clean-room muimaster.library)

Third-party Aminet binaries are NEVER committed to git; they are staged into a
temporary FAT32 disk image (/tmp/aminet_disk.img) attached as a second USB drive.
"""
import argparse
import os
import re
import socket
import subprocess
import sys
import time
import urllib.request
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
PROBE_DIR = "/tmp/aminet_probe"
DISK_IMG = "/tmp/aminet_disk.img"

AMINET_URLS = {
    "lha.run": "https://aminet.net/util/arc/lha.run",
    "UnZIP552.lha": "https://aminet.net/util/arc/UnZIP552.lha",
    "IntuiMines.lha": "https://aminet.net/game/think/IntuiMines.lha",
    "KingCalc.lha": "https://aminet.net/util/wb/KingCalc.lha",
    "intuicalc.lha": "https://aminet.net/util/wb/intuicalc.lha",
    "MUI_Calc125.lha": "https://aminet.net/util/wb/MUI_Calc125.lha",
}


def ensure_aminet_disk():
    os.makedirs(PROBE_DIR, exist_ok=True)
    for fn, url in AMINET_URLS.items():
        dst = os.path.join(PROBE_DIR, fn)
        if not os.path.exists(dst) or os.path.getsize(dst) < 1024:
            print(f"[AMINET] Downloading {url} ...")
            urllib.request.urlretrieve(url, dst)
        ext = dst + "_ext"
        if fn.endswith(".lha") and not os.path.isdir(ext):
            os.makedirs(ext, exist_ok=True)
            subprocess.check_call(["7z", "x", "-y", f"-o{ext}", dst],
                                  stdout=subprocess.DEVNULL)

    if os.path.exists(DISK_IMG):
        os.remove(DISK_IMG)
    subprocess.check_call(["truncate", "-s", "64M", DISK_IMG])
    subprocess.check_call(["mkfs.vfat", "-F", "32", "-n", "AMINET", DISK_IMG],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    tz = os.path.join(PROBE_DIR, "test.zip")
    sample = os.path.join(PROBE_DIR, "hello_zip.txt")
    with open(sample, "w") as f:
        f.write("AMINET_UNZIP_OK 68060 NATIVE TEST\n")
    with zipfile.ZipFile(tz, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.write(sample, arcname="hello_zip.txt")

    def mmd(p):
        subprocess.check_call(["mmd", "-i", DISK_IMG, f"::{p}"])

    def mcopy(src, dst):
        subprocess.check_call(["mcopy", "-o", "-i", DISK_IMG, src, f"::{dst}"])

    for d in ["UnZIP552", "IntuiMines", "KingCalc", "IntuiCalc", "MUI_Calc"]:
        mmd(d)

    mcopy(os.path.join(PROBE_DIR, "lha.run"), "lha.run")
    mcopy(os.path.join(PROBE_DIR, "IntuiMines.lha"), "IntuiMines.lha")
    mcopy(tz, "test.zip")
    mcopy(os.path.join(PROBE_DIR, "UnZIP552.lha_ext/UnZIP552/UnZip"), "UnZIP552/UnZip")

    for fn in ["IntuiMines", "IntuiMines.info", "mine.c", "IntuiMines.README"]:
        p = os.path.join(PROBE_DIR, "IntuiMines.lha_ext", fn)
        if os.path.exists(p):
            mcopy(p, f"IntuiMines/{fn}")

    for fn in ["KingCalc", "KingCalc.info", "kingcalc.pic"]:
        p = os.path.join(PROBE_DIR, "KingCalc.lha_ext/KingCalc", fn)
        if os.path.exists(p):
            mcopy(p, f"KingCalc/{fn}")

    for fn in ["IntuiCalc_E", "IntuiCalc_E.info", "mtool.library", "mtool.library.info"]:
        p = os.path.join(PROBE_DIR, "intuicalc.lha_ext/IntuiCalc", fn)
        if os.path.exists(p):
            mcopy(p, f"IntuiCalc/{fn}")

    for fn in ["muicalc", "muicalc.info", "mui_calc.mrx"]:
        p = os.path.join(PROBE_DIR, "MUI_Calc125.lha_ext", fn)
        if os.path.exists(p):
            mcopy(p, f"MUI_Calc/{fn}")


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


def send_ctrl_c(q):
    q.p.stdin.write(b"\x03")
    q.p.stdin.flush()
    time.sleep(0.3)


def find_aminet_vol(q):
    ok, why, out = q.run("Info", (), 25)
    if not ok:
        print(f"FAIL: Info failed: {why}")
        return None
    for vol in ("DF1:", "AMINET:", "PC0:", "DF0:", "DH1:", "USB1:", "FAT0:", "DH2:"):
        ok2, _, out2 = q.run(f"Dir {vol}", (), 20)
        if ok2 and ("lha.run" in out2.lower() or "LHA.RUN" in out2 or "IntuiMines" in out2 or "INTUIM" in out2.upper()):
            print(f"\n[AMINET] Found staged volume: {vol}")
            return vol
    print("\n[AMINET] Could not find lha.run on standard volumes; checking Assign...")
    q.run("Assign", (), 20)
    return None


PROMPT_RE = re.compile(r"1\.[^\r\n>]*>")


def wait_prompt(q, timeout_s=45):
    acc = ""
    start = time.time()
    while time.time() - start < timeout_s:
        if PROMPT_RE.search(acc):
            return acc, True
        import select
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
    return acc, bool(PROMPT_RE.search(acc))


def run_p(q, line, expects=(), timeout_s=30):
    q.send(line)
    out, hit = wait_prompt(q, timeout_s)
    if not hit:
        return False, f"timeout waiting for prompt after '{line}'", out
    for exp in expects:
        if exp not in out:
            return False, f"'{line}' missing expected token '{exp}'", out
    return True, "", out


def find_gui_and_capture(q, cmd, png_dir, png_name, wait_s=2.5):
    print(f"\n[AMINET] === Launching GUI app: {cmd} ===")
    q.send(cmd)
    time.sleep(wait_s)
    # Drain any serial output emitted during startup
    import select
    while True:
        r, _, _ = select.select([q.p.stdout], [], [], 0.1)
        if not r:
            break
        ch = os.read(q.p.stdout.fileno(), 4096)
        if not ch:
            break
        txt = ch.decode(errors="replace")
        q.log.append(txt)
        if q.echo:
            sys.stdout.write(txt)
            sys.stdout.flush()
    q.screenshot(png_dir, png_name)
    out, hit = wait_prompt(q, 3)
    if not hit:
        send_ctrl_c(q)
        out2, hit = wait_prompt(q, 8)
        out += out2
    print(f"[AMINET] {png_name}: prompt_returned={hit}")
    return hit, out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    ap.add_argument("--only", default="")
    args = ap.parse_args()

    ensure_aminet_disk()
    extra = [
        "-drive", f"id=usb1,if=none,format=raw,snapshot=on,file={DISK_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb1",
    ]
    total_faults = 0
    failures = []

    def start_session():
        s = QemuSession(mem="2G", tag="aminet", smp=2, extra=extra, echo=True)
        _, ok = s.boot(timeout_s=150)
        if not ok:
            total_faults_dummy = s.mmu_faults()
            s.close()
            raise RuntimeError(f"AmigaOS68k did not reach 1.SYS:> prompt (faults={total_faults_dummy})")
        v = find_aminet_vol(s)
        if not v:
            s.close()
            raise RuntimeError("AMINET test disk not mounted inside AmigaOS68k")
        return s, v

    q = None
    try:
        q, vol = start_session()

        ok_lm, why_lm, _ = run_p(q, "LoadModule LIST", ["LIBF_DISK_HUNK"], 20)
        if not ok_lm:
            failures.append(f"LoadModule LIST: {why_lm}")

        wanted = set(args.only.split(",")) if args.only else {
            "lha", "unzip", "intuimines", "kingcalc", "intuicalc", "muicalc"
        }

        # 1. lha.run self-extractor + native lha archive list/extract
        if "lha" in wanted:
            print("\n[AMINET] === TEST 1: lha.run + lha ===")
            run_p(q, "MakeDir RAM:lha_out", (), 20)
            run_p(q, f"Copy {vol}lha.run RAM:lha_out/lha.run", (), 30)
            run_p(q, "CD RAM:lha_out", (), 20)
            ok, why, out = run_p(q, "RAM:lha_out/lha.run", (), 60)
            _, _, lha_dir = run_p(q, "Dir RAM:lha_out", (), 20)
            if not ok:
                failures.append(f"lha.run: {why}")
            else:
                lha_bin = "lha_68020"
                for cand in ("lha_68020", "lha_68040", "lha_68060", "lha_68000", "lha"):
                    if cand in lha_dir:
                        lha_bin = cand
                        break
                run_p(q, "MakeDir RAM:lha_test", (), 20)
                ok_l, why_l, out_l = run_p(q, f"RAM:lha_out/{lha_bin} l {vol}IntuiMines.lha", (), 30)
                ok_x, why_x, out_x = run_p(q, f"RAM:lha_out/{lha_bin} x {vol}IntuiMines.lha RAM:lha_test/", (), 45)
                _, _, dir_out = run_p(q, "Dir RAM:lha_test", (), 20)
                if not (ok_l and ok_x and "IntuiMines" in dir_out):
                    failures.append(f"lha ({lha_bin}) list/extract failed: l={ok_l} x={ok_x}")
                else:
                    print(f"[AMINET] PASS: lha.run + {lha_bin}!")

        # 2. UnZip (UnZIP552)
        if "unzip" in wanted:
            print("\n[AMINET] === TEST 2: UnZIP552 ===")
            run_p(q, "CD SYS:", (), 20)
            run_p(q, "MakeDir RAM:unzip_test", (), 20)
            ok_v, why_v, out_v = run_p(q, f"{vol}UnZIP552/UnZip -v", (), 30)
            ok_x, why_x, out_x = run_p(q, f"{vol}UnZIP552/UnZip -o {vol}test.zip -d RAM:unzip_test", (), 30)
            _, _, typ = run_p(q, "Type RAM:unzip_test/hello_zip.txt", (), 20)
            if not (ok_v and ok_x and "AMINET_UNZIP_OK" in typ):
                failures.append(f"UnZip failed: v={ok_v} x={ok_x}")
            else:
                print("[AMINET] PASS: UnZIP552!")

        gui_apps = [
            ("intuimines", "IntuiMines", "IntuiMines/IntuiMines", "aminet_intuimines", 3.5),
            ("kingcalc",   "KingCalc",   "KingCalc/KingCalc",     "aminet_kingcalc",   3.0),
            ("intuicalc",  "IntuiCalc",  "IntuiCalc/IntuiCalc_E", "aminet_intuicalc",  3.0),
            ("muicalc",    "MUI_Calc",   "MUI_Calc/muicalc",      "aminet_muicalc",    6.0),
        ]
        selected_gui = [g for g in gui_apps if g[0] in wanted]
        for idx, (key, subdir, exe_rel, png_name, wait_s) in enumerate(selected_gui):
            run_p(q, f"CD {vol}{subdir}", (), 20)
            hit, _ = find_gui_and_capture(q, f"{vol}{exe_rel}", args.png_dir, png_name, wait_s)
            if not hit:
                print(f"[AMINET] Note: {exe_rel} did not exit on Ctrl-C")
                if idx + 1 < len(selected_gui):
                    print("[AMINET] Rebooting fresh QEMU session for next GUI app...")
                    total_faults += q.mmu_faults()
                    q.close()
                    q = None
                    q, vol = start_session()

        total_faults += q.mmu_faults()
        print(f"\n[AMINET SUMMARY] MMU faults={total_faults} failures={len(failures)}")
        for f in failures:
            print("  FAIL:", f)
        if total_faults > 0 or failures:
            sys.exit(1)
    finally:
        if q is not None:
            q.close()


if __name__ == "__main__":
    main()
