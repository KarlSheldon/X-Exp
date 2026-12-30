#!/usr/bin/env python3
"""Live QEMU verification for EA IFF 85 support: iffcheck/iffinfo/IFFCheck CLI
and MultiView DataTypes display of ILBM, 8SVX, and ANIM."""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)


def main():
    q = QemuSession(mem="2048M", tag=f"iff_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        print("\n=== [1/4] iffcheck on boing.ilbm ===")
        q.send("/usr/bin/iffcheck /sys/Samples/boing.ilbm")
        out, ok = q.read_until("1.SYS:>", 30)
        if not ok or "Result: OK" not in out or "BMHD" not in out or "BODY" not in out:
            print(f"FAIL [iffcheck ilbm]: {out!r}")
            failures += 1

        print("\n=== [2/4] iffinfo symlink on chime.8svx ===")
        q.send("/usr/bin/iffinfo /sys/Samples/chime.8svx")
        out, ok = q.read_until("1.SYS:>", 30)
        if not ok or "Result: OK" not in out or "VHDR" not in out or "8000 Hz" not in out:
            print(f"FAIL [iffinfo 8svx]: {out!r}")
            failures += 1

        print("\n=== [3/4] IFFCheck symlink on bounce.anim ===")
        q.send("/usr/bin/IFFCheck /sys/Samples/bounce.anim")
        out, ok = q.read_until("1.SYS:>", 30)
        if not ok or "Result: OK" not in out or "13 chunk(s)" not in out:
            print(f"FAIL [IFFCheck anim]: {out!r}")
            failures += 1

        print("\n=== [4/4] MultiView live display of boing.ilbm ===")
        q.send("Run SYS:Utilities/MultiView SYS:Samples/boing.ilbm")
        q.read_until("1.SYS:>", 25)
        time.sleep(2.5)
        q.screenshot(PNG_DIR, "ea_iff85_multiview_ilbm")

        print(f"\n=== RESULT: failures={failures} ===")
        return 1 if failures else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
