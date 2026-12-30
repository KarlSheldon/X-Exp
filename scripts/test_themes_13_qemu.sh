#!/usr/bin/env python3
"""
Wave B Live QEMU verification for AmI x64 v0.7:
  - THEME LIST (all 13 presets)
  - SYS:Prefs/Themes live GUI selector screenshot
  - Live switching & screenshots across distinct themes:
    wb13, wb4, mac7, aqua, macos, win95, winxp, win11, beos, next, gem
  - Persistent GUI verification for KModCtl & AmiJS (--gui --hold-ms 2500)
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)

THEMES = [
    ("wb13", "theme13_wb13"),
    ("wb4", "theme13_wb4"),
    ("mac7", "theme13_mac7"),
    ("aqua", "theme13_aqua"),
    ("macos", "theme13_macos"),
    ("win95", "theme13_win95"),
    ("winxp", "theme13_winxp"),
    ("win11", "theme13_win11"),
    ("beos", "theme13_beos"),
    ("next", "theme13_next"),
    ("gem", "theme13_gem"),
]


def main():
    png_dir = DEFAULT_PNG_DIR
    q = QemuSession(mem="2048M", tag="themes13", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        ok_l, msg_l, out_l = q.run("THEME LIST", expects=("wb13", "wb31", "wb4", "aqua", "win11", "beos", "gem"), timeout_s=30)
        if not ok_l:
            print(f"FAIL: THEME LIST: {msg_l}")
            failures += 1

        # Open Themes Preferences GUI via built-in Workbench launcher
        q.run("THEMES", timeout_s=20)
        time.sleep(1.5)
        q.screenshot(png_dir, "theme_prefs_gui")

        # Cycle through all distinct themes & capture screenshots
        for slug, shot in THEMES:
            ok_t, msg_t, _ = q.run(f"THEME SET {slug}", expects=("switched to",), timeout_s=20)
            if not ok_t:
                print(f"FAIL: THEME SET {slug}: {msg_t}")
                failures += 1
            time.sleep(0.4)
            q.screenshot(png_dir, shot)

        # Reset back to WB 3.1/3.2 and test KModCtl + AmiJS GUI
        q.run("THEME SET wb31", expects=("switched to",), timeout_s=20)
        q.run("OPEN SYS:Tools/KModCtl", timeout_s=20)
        time.sleep(1.0)
        q.screenshot(png_dir, "kmodctl_gui")

        q.send("AmiJS --gui --hold-ms 2500")
        time.sleep(1.8)
        q.screenshot(png_dir, "amijs_gui")
        q.read_until("1.SYS:>", 25)

        mmu = q.mmu_faults()
        print(f"\n[themes13] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
