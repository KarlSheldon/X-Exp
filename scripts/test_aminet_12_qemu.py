#!/usr/bin/env python3
"""Live QEMU verification of the 12 full Aminet applications staged in SYS:AminetApps/
(plus optional TurboCalc5 demo testing via DEMO=1).

Runs apps in clean batches (default 4 per boot, or select via APPS=Name1,Name2 or BATCH=0|1|2).
Saves screenshots to PNG_DIR (default /tmp/aminet12_shots) and logs serial output.
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qemu_cmd_runner as qcr
from qemu_cmd_runner import QemuSession

PNG_DIR = os.environ.get("PNG_DIR", "/tmp/aminet12_shots")
if os.environ.get("USB_IMG"):
    qcr.USB_IMG = os.environ["USB_IMG"]

# (folder_name, executable_path_relative_to_folder, wait_secs)
ALL_12 = [
    ("AddBase",     "AddBase",          6),
    ("AmigaBase",   "AmigaBase",        7),
    ("AnalytiCalc", "Analy",            5),
    ("FileX",       "FileX.68060",      6),
    ("JanoEditor",  "JanoEditor",       5),
    ("MCAmiga",     "MCAmiga",          6),
    ("Scout",       "Scout.os3",        6),
    ("AmigaMARK",   "AmigaMARK",        7),
    ("MysticView",  "MysticView",       7),
    ("AmiDraw",     "AmiDraw",          6),
    ("HippoPlayer", "HippoPlayer/HiP",  6),
    ("AmiFire",     "AmiFire",         16),
]

EXTRAS = {
    "EasyCalc": ("EasyCalc", "EasyCalc2.0",   7),
    "HomeBank": ("HomeBank", "HomeBank",      8),
    "DOpus4":   ("DOpus4",   "DirectoryOpus", 8),
    "Visage":   ("Visage",   "Visage",        5),
    "AmiCash":  ("AmiCash",  "AmiCash",       6),
}


def run_batch(apps, tag_suffix="b0"):
    os.makedirs(PNG_DIR, exist_ok=True)
    log_path = os.path.join(PNG_DIR, f"serial_{tag_suffix}.log")
    q = QemuSession(mem="2048M", tag=f"am12_{tag_suffix}_{os.getpid()}", smp=4, echo=False)
    results = []
    try:
        out, ok = q.read_until("[SPLASH] READY", 220)
        if ok:
            time.sleep(0.5)
            q.p.stdin.write(b"\n")
            q.p.stdin.flush()
            q.read_until("[SPLASH] DONE", 20)
        time.sleep(0.6)
        q.p.stdin.write(b"\n")
        q.p.stdin.flush()
        _, ok = q.read_until("1.SYS:>", 30)
        if not ok:
            print("[AMINET12] ERROR: shell prompt not reached")
            return 1

        # Verify SYS:AminetApps directory listing
        q.send("Dir SYS:AminetApps")
        d_out, _ = q.read_until("1.SYS:>", 25)
        with open(log_path, "w", encoding="utf-8", errors="replace") as lf:
            lf.write("=== Dir SYS:AminetApps ===\n" + d_out + "\n")

        for idx, (folder, exe, wait_s) in enumerate(apps, 1):
            print(f"\n[AMINET12] === Launching {folder}: {exe} ===", flush=True)
            cmd = f"CD SYS:AminetApps/{folder}"
            q.send(cmd)
            cd_out, _ = q.read_until("1.SYS:>", 15)
            q.send(f"Run {exe}")
            run_out, prompt_ok = q.read_until("1.SYS:>", 20)
            time.sleep(wait_s)
            # Drain any late serial messages from the launched app
            late_out, _ = q.read_until("__NEVER__", 1.5)
            shot_name = f"{folder}"
            q.screenshot(PNG_DIR, shot_name)
            combined = cd_out + "\n" + run_out + "\n" + late_out
            with open(log_path, "a", encoding="utf-8", errors="replace") as lf:
                lf.write(f"\n=== APP {folder} ({exe}) prompt_ok={prompt_ok} ===\n{combined}\n")
            # Highlight potential issues
            flags = []
            for kw in ("Cannot open", "not found", "missing", "FAIL", "Guru", "Alert",
                       "Illegal", "Bus error", "MMU", "EXCEPTION", "HALT", "CRASH", "segfault",
                       "UNKNOWN", "object not found", "Could not open"):
                if kw.lower() in combined.lower():
                    flags.append(kw)
            print(f"[AMINET12] {folder}: prompt={prompt_ok} flags={flags}", flush=True)
            results.append((folder, prompt_ok, flags))

            # Clean close via ESC / Ctrl-C / Break / top-right close attempt is risky in shared batch,
            # so if we're not on the last app, try clicking away or sending ESC, then continue.
            # Running small batches or 1-per-boot if requested ensures clean screenshots.

        faults = q.mmu_faults()
        print(f"\n[AMINET12] Batch {tag_suffix} MMU_FAULTS={faults}", flush=True)
        with open(log_path, "a", encoding="utf-8", errors="replace") as lf:
            lf.write(f"\nMMU_FAULTS={faults}\n")
        return 0 if faults == 0 else 1
    finally:
        q.close()


def main():
    app_map = {a[0].lower(): a for a in ALL_12}
    for k, v in EXTRAS.items():
        app_map[k.lower()] = v

    if os.environ.get("APPS"):
        sel = [app_map[x.strip().lower()] for x in os.environ["APPS"].split(",") if x.strip()]
        return run_batch(sel, tag_suffix=os.environ.get("TAG", "sel"))

    if os.environ.get("BATCH") is not None:
        b = int(os.environ["BATCH"])
        chunk = ALL_12[b * 4 : (b + 1) * 4]
        if not chunk:
            print(f"Empty batch {b}")
            return 0
        return run_batch(chunk, tag_suffix=f"b{b}")

    rc = 0
    for b in range(3):
        rc |= run_batch(ALL_12[b * 4 : (b + 1) * 4], tag_suffix=f"b{b}")
    return rc


if __name__ == "__main__":
    sys.exit(main())
