#!/usr/bin/env python3
"""
Live QEMU verification of AmigaOS 3.1/3.2 BOBs/GELs, upgraded Blitter, and
hardware GPU acceleration (PAT-WC + Intel/AMD/NVIDIA .kmod drivers):
  - Verifies KMods=7 (incl. gpu_intel.kmod, gpu_amd.kmod, gpu_nvidia.kmod)
  - Verifies SYS:NDK/Include_H/graphics/gels.h and hardware/blit.h on disk
  - Compiles & runs bobs_blitter_gpu_demo.pas with BOTH bpc -Tamiga (Hunk) & fpc -Tposix (ELF32)
  - Captures bobs_blitter_gpu_workbench.png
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
    q = QemuSession(mem="1024M", tag="bobs_gpu", smp=2, echo=True)
    try:
        boot_log, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        for tok in ("KMods=7", "gpu_intel.kmod", "gpu_amd.kmod", "gpu_nvidia.kmod", "gfx_rtg.kmod", "PAT-WC"):
            if tok not in boot_log:
                print(f"FAIL: missing boot token '{tok}'")
                return 1

        for cmd, exp, tmo in [
            ("Dir SYS:NDK/Include_H/graphics/gels.h", ["gels.h"], 60),
            ("Dir SYS:NDK/Include_H/hardware/blit.h", ["blit.h"], 60),
            ("bpc -Tamiga /usr/share/bp7/examples/bobs_blitter_gpu_demo.pas -o /tmp/bob_hunk", ["Compiled", "AmigaDOS Hunk"], 240),
            ("/tmp/bob_hunk", ["BOBS_BLITTER_GPU_OK mode=HUNK"], 60),
            ("fpc -Tposix /usr/share/bp7/examples/bobs_blitter_gpu_demo.pas -o /tmp/bob_elf", ["Compiled", "POSIX ELF32"], 300),
        ]:
            ok, why, _ = q.run(cmd, exp, tmo)
            if not ok:
                print(f"FAIL ({cmd}): {why}")
                return 1

        q.send("/tmp/bob_elf gui")
        _, hit_ok = q.read_until("BOBS_BLITTER_GPU_OK mode=POSIX", 45)
        if not hit_ok:
            print("FAIL: POSIX bobs_blitter_gpu_demo did not report BOBS_BLITTER_GPU_OK")
            return 1
        _, hit_rd = q.read_until("[BOBGPU-READY]", 45)
        if not hit_rd:
            print("FAIL: POSIX bobs_blitter_gpu_demo did not emit [BOBGPU-READY]")
            return 1
        time.sleep(0.8)
        shot = q.screenshot(PNG_DIR, "bobs_blitter_gpu_workbench")
        print(f"\n[SCREENSHOT] {shot}")
        _, hit_p = q.read_until("1.SYS:>", 45)
        if not hit_p:
            print("FAIL: bobs_blitter_gpu_demo did not return to 1.SYS:>")
            return 1

        full = "".join(q.log)
        if "elf2hunk: warning" in full:
            print("FAIL: elf2hunk warning detected")
            return 1
        if "MMU fault" in full or "MMU FAULT" in full or "PANIC" in full:
            print("FAIL: unexpected MMU fault or PANIC")
            return 1

        print("\n=====================================================================")
        print("  BOBS, BLITTER & GPU ACCELERATION QEMU SUITE PASSED! (MMU=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
