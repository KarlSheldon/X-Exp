#!/usr/bin/env python3
"""
Live QEMU Q35 + OVMF (-m 8G) verification for >4 GiB PC high memory:
  - PMM / VMM / HMEM / PV_HMEM boot banners (>7 GiB pool)
  - HIGHMEM INFO, HIGHMEM SELFTEST 4 (all 4 x 2032 MiB banks), BANK switching
  - HIGHMEM FAST 128 + Avail (pinned Exec Fast RAM)
  - RAD SIZE=3072 NAME=BigRAM (3 GiB PFS3 RAM disk from extended PC pool)
  - File copy/round-trip/delete on RAD:
  - MemPrefs GUI screenshot -> highmem_prefs_gui.png
  - REMRAD RAD + HIGHMEM FAST OFF cleanup
"""
import argparse
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()

    q = QemuSession(mem="8G", tag="highmem", smp=2, echo=True)
    try:
        boot_log, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: Workbench 3.2 did not reach 1.SYS:> prompt with -m 8G")
            sys.exit(1)

        joined_boot = "".join(q.log)
        for tok in ["[PMM] total RAM:", "[VMM] identity-mapped", "[HMEM] pool:", "[68060] PV_HMEM @ $ff00c000:"]:
            if tok not in joined_boot:
                print(f"FAIL: missing boot banner token '{tok}'")
                sys.exit(1)

        checks = [
            ("HIGHMEM INFO", ["PC Pool", "Bank Window: $80000000", "2032 MiB", "Banks: 4"], 25),
            ("HIGHMEM SELFTEST 4", ["PASS: 4 bank(s) verified"], 45),
            ("HIGHMEM BANK 2", ["bank 2"], 25),
            ("HIGHMEM INFO", ["Active Bank: 2"], 25),
            ("HIGHMEM BANK 0", ["bank 0"], 25),
            ("HIGHMEM FAST 128", ["attached 128 MiB Exec Fast RAM"], 30),
            ("Avail", ["hmem", "FastRAM=128 MiB"], 25),
            ("RAD SIZE=3072 NAME=BigRAM", ["mounted RAD:", "3072 MiB", "PFS3", "BigRAM"], 60),
            ("Info RAD:", ["RAD"], 25),
            ("Copy SYS:Samples/readme.txt RAD:test.txt", [], 25),
            ("Type RAD:test.txt", ["Amiga"], 25),
            ("Copy RAD:test.txt RAM:rt.txt", [], 25),
            ("Type RAM:rt.txt", ["Amiga"], 25),
            ("Delete RAD:test.txt", [], 25),
            ("Delete RAM:rt.txt", [], 25),
        ]
        for line, expects, tmo in checks:
            ok, why, _ = q.run(line, expects, tmo)
            if not ok:
                print(f"FAIL: {why}")
                sys.exit(1)

        # Open MemPrefs GUI and screenshot
        ok, why, _ = q.run("MemPrefs", (), 25)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)
        time.sleep(1.0)
        q.screenshot(args.png_dir, "highmem_prefs_gui")

        # Cleanup RAD and Fast RAM
        for line, expects, tmo in [
            ("REMRAD RAD", ["removed RAD"], 30),
            ("HIGHMEM INFO", ["RAD Drives: 0"], 25),
            ("HIGHMEM FAST OFF", ["detached Exec Fast RAM"], 25),
        ]:
            ok, why, _ = q.run(line, expects, tmo)
            if not ok:
                print(f"FAIL: {why}")
                sys.exit(1)

        faults = q.mmu_faults()
        print(f"\n[SUMMARY] QEMU HIGHMEM test finished. MMU faults={faults}")
        if faults != 0:
            print("FAIL: unexpected MMU faults detected")
            sys.exit(1)
        print("[PASS] ALL HIGHMEM 8G / BANK-SWITCH / 3 GiB RAD QEMU CHECKS PASSED!")
    finally:
        q.close()


if __name__ == "__main__":
    main()
