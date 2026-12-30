#!/usr/bin/env python3
"""
Live MC68060 QEMU verification for AmI x64 v0.7 Icon Sets Selector:
  - ICONSET LIST (all 9 built-in clean-room sets)
  - ICONSET SHOW (default os32)
  - SYS:Prefs/IconSets live GUI selector screenshot
  - Open SYS:Prefs drawer so desktop AND drawer icons are visible
  - Live switching & screenshots across icon sets:
    os13, os20, os31, os32, os4, mac, windows, beos, next
  - Persistence check: ICONSET SET beos SAVE -> ENVARC:Sys/iconset.prefs
  - Asserts MMU_FAULTS=0 and failures=0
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

ICONSETS = [
    ("os13",    "iconset_os13"),
    ("os20",    None),
    ("os31",    None),
    ("os32",    "iconset_os32"),
    ("os4",     "iconset_os4"),
    ("mac",     "iconset_mac"),
    ("windows", "iconset_windows"),
    ("beos",    "iconset_beos"),
    ("next",    "iconset_next"),
]


def main():
    png_dir = DEFAULT_PNG_DIR
    q = QemuSession(mem="2048M", tag="iconsets", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        ok_l, msg_l, _ = q.run(
            "ICONSET LIST",
            expects=("os13", "os20", "os31", "os32", "os4", "mac", "windows", "beos", "next"),
            timeout_s=30,
        )
        if not ok_l:
            print(f"FAIL: ICONSET LIST: {msg_l}")
            failures += 1

        ok_s, msg_s, _ = q.run("ICONSET SHOW", expects=("os32",), timeout_s=20)
        if not ok_s:
            print(f"FAIL: ICONSET SHOW default os32: {msg_s}")
            failures += 1

        # Open SYS:Prefs/IconSets live GUI selector
        q.run("ICONSET", timeout_s=20)
        time.sleep(1.5)
        q.screenshot(png_dir, "iconsets_prefs_gui")

        # Open SYS:Prefs drawer so both desktop & drawer icons are visible
        q.run("OPEN SYS:Prefs", timeout_s=20)
        time.sleep(1.0)

        for slug, shot in ICONSETS:
            ok_t, msg_t, _ = q.run(f"ICONSET SET {slug}", expects=("switched to",), timeout_s=20)
            if not ok_t:
                print(f"FAIL: ICONSET SET {slug}: {msg_t}")
                failures += 1
            if shot:
                time.sleep(0.5)
                q.screenshot(png_dir, shot)

        # Verify SAVE persistence to ENVARC:Sys/iconset.prefs
        ok_sv, msg_sv, _ = q.run("ICONSET SET beos SAVE", expects=("switched to", "[saved]"), timeout_s=20)
        if not ok_sv:
            print(f"FAIL: ICONSET SET beos SAVE: {msg_sv}")
            failures += 1

        ok_pf, msg_pf, _ = q.run("List ENVARC:Sys/iconset.prefs", expects=("iconset.prefs",), timeout_s=20)
        if not ok_pf:
            print(f"FAIL: ENVARC:Sys/iconset.prefs missing: {msg_pf}")
            failures += 1

        mmu = q.mmu_faults()
        print(f"\n[iconsets] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
