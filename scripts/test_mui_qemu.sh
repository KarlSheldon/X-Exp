#!/usr/bin/env python3
"""
Live QEMU Q35 + OVMF verification for clean-room MUI 3.8 / MUI 5 support:
  - MUI: assign & LIBS: MUI:Libs ADD
  - MUI:Libs/mui/DemoGauge.mcc (external disk-loaded Hunk custom class)
  - MUIPrefs CLI (CLASSES, THEME MODERN SAVE, SHOW)
  - NDK Example 11 (MUIShowcase --selftest --hold 4) -> mui_showcase_widgets.png
  - MUIPrefs GUI -> mui_prefs_gui.png
  - PSI GUI -> mui_psi_gui.png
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

    q = QemuSession(mem="1024M", tag="mui", smp=2, echo=True)
    try:
        _, ok = q.boot(timeout_s=150)
        if not ok:
            print("FAIL: Workbench 3.2 did not reach 1.SYS:> prompt")
            sys.exit(1)

        checks = [
            ("Assign", ["/sys/MUI", "MUI/Libs"], 25),
            ("Dir MUI:Libs/mui", ["DemoGauge.mcc"], 25),
            ("MUIPrefs CLASSES", ["NList.mcc", "TextEditor.mcc", "TheBar.mcc", "BetterString.mcc", "Busy.mcc", "Lamp.mcc", "Urltext.mcc", "Aboutbox.mcc"], 25),
            ("MUIPrefs THEME MODERN SAVE", ["Modern", "saved"], 25),
            ("MUIPrefs SHOW", ["muimaster.library 20.68060", "Modern"], 25),
        ]
        for line, expects, tmo in checks:
            ok, why, _ = q.run(line, expects, tmo)
            if not ok:
                print(f"FAIL: {why}")
                sys.exit(1)

        # Launch MUIShowcase with --selftest and --hold 4 so we can screenshot the live MUI window
        q.send("MUI:Demos/MUIShowcase --selftest --hold 4")
        out_sc, hit_sc = q.read_until("[MUI-SHOWCASE] ALL SELFTESTS PASSED!", 45)
        if not hit_sc:
            print("FAIL: MUIShowcase did not print ALL SELFTESTS PASSED!")
            sys.exit(1)
        time.sleep(1.2)
        q.screenshot(args.png_dir, "mui_showcase_widgets")
        _, hit_p = q.read_until("1.SYS:>", 40)
        if not hit_p:
            print("FAIL: timeout waiting for prompt after MUIShowcase")
            sys.exit(1)

        # Open MUIPrefs GUI and screenshot
        ok, why, _ = q.run("MUIPrefs", (), 25)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)
        time.sleep(1.2)
        q.screenshot(args.png_dir, "mui_prefs_gui")

        # Open PSI GUI and screenshot
        ok, why, _ = q.run("PSI", (), 25)
        if not ok:
            print(f"FAIL: {why}")
            sys.exit(1)
        time.sleep(1.2)
        q.screenshot(args.png_dir, "mui_psi_gui")

        faults = q.mmu_faults()
        print(f"\n[SUMMARY] QEMU MUI test finished. MMU faults={faults}")
        if faults != 0:
            print("FAIL: unexpected MMU faults detected")
            sys.exit(1)
        print("[PASS] ALL MUI 3.8/5 QEMU CHECKS PASSED!")
    finally:
        q.close()


if __name__ == "__main__":
    main()
