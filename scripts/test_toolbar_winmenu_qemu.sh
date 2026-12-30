#!/usr/bin/env python3
"""
Live QEMU verification of Window-Attached Menus & 4-Edge Docked Toolbars:
  - Verifies SYS:Libs/toolbar.library and SYS:NDK/Include_H/libraries/toolbar.h on disk
  - Compiles & runs toolbar_winmenu_demo.pas with BOTH bpc -Tamiga (Hunk) & fpc -Tposix (ELF32)
  - Captures toolbar_winmenu_workbench.png (window-attached menu bar + open File dropdown + 4 strips)
  - Verifies zero elf2hunk warnings and zero MMU faults
"""
import os
import sys
import time

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO_ROOT, "scripts"))
from qemu_cmd_runner import QemuSession

PNG_DIR = "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"


def main():
    q = QemuSession(mem="1024M", tag="tb_winmenu", smp=2, echo=True)
    try:
        _, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        for cmd, exp in [
            ("Dir LIBS:toolbar.library", ["toolbar.library"]),
            ("Dir SYS:NDK/Include_H/libraries/toolbar.h", ["toolbar.h"]),
            ("bpc -Tamiga /usr/share/bp7/examples/toolbar_winmenu_demo.pas -o /tmp/tb_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/tb_hunk", ["TOOLBAR_WINMENU_OK mode=HUNK score=154"]),
            ("fpc -Tposix /usr/share/bp7/examples/toolbar_winmenu_demo.pas -o /tmp/tb_elf", ["Compiled", "POSIX ELF32"]),
        ]:
            ok, why, _ = q.run(cmd, exp, 180)
            if not ok:
                print(f"FAIL ({cmd}): {why}")
                return 1

        q.send("/tmp/tb_elf gui")
        _, hit_ok = q.read_until("TOOLBAR_WINMENU_OK mode=POSIX picks=4 rects=5", 45)
        if not hit_ok:
            print("FAIL: POSIX toolbar_winmenu_demo did not report picks=4 rects=5")
            return 1
        _, hit_rd = q.read_until("[TBMENU-READY]", 45)
        if not hit_rd:
            print("FAIL: POSIX toolbar_winmenu_demo did not emit [TBMENU-READY]")
            return 1
        time.sleep(0.8)
        shot = q.screenshot(PNG_DIR, "toolbar_winmenu_workbench")
        print(f"\n[SCREENSHOT] {shot}")
        _, hit_p = q.read_until("1.SYS:>", 45)
        if not hit_p:
            print("FAIL: toolbar_winmenu_demo did not return to 1.SYS:>")
            return 1

        full = "".join(q.log)
        if "elf2hunk: warning" in full:
            print("FAIL: elf2hunk warning detected")
            return 1
        if "MMU fault" in full or "MMU FAULT" in full or "PANIC" in full:
            print("FAIL: unexpected MMU fault or PANIC")
            return 1

        print("\n=====================================================================")
        print("  TOOLBAR & WINDOW-ATTACHED MENUS QEMU SUITE PASSED! (MMU=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
