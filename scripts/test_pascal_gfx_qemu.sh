#!/usr/bin/env python3
"""
Live QEMU verification of Pascal SDK Wave 1 (Unified Blitter, Sprites/GELs,
Pascal compiler include path & libbp7sdk_{amiga,posix}.a):
  - Compiles blitter_sprite_demo.pas via bpc -Tamiga (AmigaDOS Hunk) & runs it
  - Compiles blitter_sprite_demo.pas via fpc -Tposix (POSIX ELF32) & runs GUI
  - Captures pascal_blitter_sprites.png
  - Verifies zero MMU faults / PANIC
"""
import os
import sys
import time

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO_ROOT, "scripts"))
from qemu_cmd_runner import QemuSession

PNG_DIR = "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"


def main():
    q = QemuSession(mem="1024M", tag="pas_gfx", smp=2, echo=True)
    try:
        _, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        # 1. Compile & run as AmigaDOS Hunk executable
        ok, why, _ = q.run(
            "bpc -Tamiga /usr/share/bp7/examples/blitter_sprite_demo.pas -o /tmp/bsd_hunk",
            ["Compiled", "AmigaDOS Hunk"],
            180,
        )
        if not ok:
            print(f"FAIL (bpc -Tamiga): {why}")
            return 1
        ok, why, _ = q.run("/tmp/bsd_hunk", ["BLITTER_SPRITE_DEMO_OK hit=1"], 45)
        if not ok:
            print(f"FAIL (run Hunk): {why}")
            return 1

        # 2. Compile & run as POSIX ELF32 executable with live GUI window
        ok, why, _ = q.run(
            "fpc -Tposix /usr/share/bp7/examples/blitter_sprite_demo.pas -o /tmp/bsd_elf",
            ["Compiled", "POSIX ELF32"],
            180,
        )
        if not ok:
            print(f"FAIL (fpc -Tposix): {why}")
            return 1

        q.send("/tmp/bsd_elf gui")
        _, hit_ok = q.read_until("BLITTER_SPRITE_DEMO_OK hit=1", 45)
        if not hit_ok:
            print("FAIL: POSIX blitter_sprite_demo did not report hit=1")
            return 1
        _, hit_rd = q.read_until("[PASGFX-READY]", 45)
        if not hit_rd:
            print("FAIL: POSIX blitter_sprite_demo did not emit [PASGFX-READY]")
            return 1
        time.sleep(0.8)
        shot = q.screenshot(PNG_DIR, "pascal_blitter_sprites")
        print(f"\n[SCREENSHOT] {shot}")
        _, hit_p = q.read_until("1.SYS:>", 45)
        if not hit_p:
            print("FAIL: blitter_sprite_demo did not return to 1.SYS:>")
            return 1

        full = "".join(q.log)
        if "elf2hunk: warning" in full:
            print("FAIL: elf2hunk warning detected in serial log")
            return 1
        if "MMU fault" in full or "MMU FAULT" in full or "PANIC" in full:
            print("FAIL: unexpected MMU fault or PANIC in serial log")
            return 1

        print("\n=====================================================================")
        print("  PASCAL SDK WAVE 1 (BLITTER + SPRITES) QEMU SUITE PASSED! (MMU=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
