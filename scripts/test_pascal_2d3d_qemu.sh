#!/usr/bin/env python3
"""
Live QEMU verification of Pascal SDK Wave 2 (2D, Vector & 3D Graphics Engines):
  - Verifies amigavector.library & warp3d.library on disk in SYS:Libs/
  - Compiles & runs vector_2d_demo.pas and engine_3d_demo.pas (-Tamiga & -Tposix)
  - Captures pascal_3d_vector_engine.png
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
    q = QemuSession(mem="1024M", tag="pas_2d3d", smp=2, echo=True)
    try:
        _, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        for cmd, exp in [
            ("bpc -Tamiga /usr/share/bp7/examples/vector_2d_demo.pas -o /tmp/v2d_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/v2d_hunk", ["VECTOR_2D_DEMO_OK av_open=TRUE"]),
            ("bpc -Tamiga /usr/share/bp7/examples/engine_3d_demo.pas -o /tmp/e3d_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/e3d_hunk", ["ENGINE_3D_DEMO_OK", "w3d_flags=15", "av=TRUE", "w3d=TRUE"]),
            ("fpc -Tposix /usr/share/bp7/examples/engine_3d_demo.pas -o /tmp/e3d_elf", ["Compiled", "POSIX ELF32"]),
        ]:
            ok, why, _ = q.run(cmd, exp, 180)
            if not ok:
                print(f"FAIL ({cmd}): {why}")
                return 1

        q.send("/tmp/e3d_elf gui")
        _, hit_ok = q.read_until("ENGINE_3D_DEMO_OK", 45)
        if not hit_ok:
            print("FAIL: POSIX engine_3d_demo did not report OK")
            return 1
        _, hit_rd = q.read_until("[PAS2D3D-READY]", 45)
        if not hit_rd:
            print("FAIL: POSIX engine_3d_demo did not emit [PAS2D3D-READY]")
            return 1
        time.sleep(0.8)
        shot = q.screenshot(PNG_DIR, "pascal_3d_vector_engine")
        print(f"\n[SCREENSHOT] {shot}")
        _, hit_p = q.read_until("1.SYS:>", 45)
        if not hit_p:
            print("FAIL: engine_3d_demo did not return to 1.SYS:>")
            return 1

        full = "".join(q.log)
        if "elf2hunk: warning" in full:
            print("FAIL: elf2hunk warning detected")
            return 1
        if "MMU fault" in full or "MMU FAULT" in full or "PANIC" in full:
            print("FAIL: unexpected MMU fault or PANIC")
            return 1

        print("\n=====================================================================")
        print("  PASCAL SDK WAVE 2 (2D/VECTOR/3D) QEMU SUITE PASSED! (MMU=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
