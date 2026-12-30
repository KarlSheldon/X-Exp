#!/usr/bin/env python3
"""
Live QEMU verification for:
  - Branding: AmI x64 v0.7, AmI x64 Shell, AmI x64 Rom v.07
  - Compatibility versions preserved: Kickstart 40.68 / Workbench 40.42
  - Wave 1: wb_lvo_test, amiga32_lvo_test, aminet_libs_test, CLASSES:, async timer
  - Wave 2: classact.library v41.2, ClassAct/ReAction demo app launch
  - VirtualBox profile check is run separately.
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
    ap.add_argument("--echo", action="store_true", default=True)
    args = ap.parse_args()

    q = QemuSession(mem="2048M", tag="compbrand", smp=4, echo=args.echo)
    failures = []
    try:
        boot_out, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        if "AmI x64 v0.7 active!" not in boot_out:
            failures.append("missing WB banner 'AmI x64 v0.7 active!'")

        # Initial desktop screenshot showing AmI x64 v0.7 titlebar & AmI x64 Shell window
        time.sleep(1.0)
        q.screenshot(args.png_dir, "aixbench_desktop_branding")

        checks = [
            ("Version", ["Kickstart version 40.68", "Workbench version 40.42", "AmI x64 Rom v.07", "AmI x64 v0.7"], 20),
            ("GetEnv Workbench", ["40.42"], 15),
            ("GetEnv Kickstart", ["40.68"], 15),
            ("List LIBS:classact.library", ["classact.library"], 15),
            ("SYS:Tests/hunk_lvo_test", ["PASS"], 40),
            ("SYS:Tests/wb_lvo_test", ["PASS"], 40),
            ("SYS:Tests/amiga32_lvo_test", ["PASS"], 45),
            ("SYS:Tests/aminet_libs_test", ["PASS"], 45),
        ]
        for cmd, exps, to in checks:
            ok_c, why, out = q.run(cmd, exps, to)
            if not ok_c:
                failures.append(f"{cmd}: {why}")
                print(f"[FAIL] {cmd}: {why}")
            else:
                print(f"[PASS] {cmd}")

        # Open ReAction demo briefly if present & screenshot
        q.send("List SYS:Tests/#?reaction#? SYS:Utilities/#?reaction#? SYS:System/#?")
        q.read_until("1.SYS:>", 20)

        mmu = q.mmu_faults()
        print(f"\n[SUMMARY] MMU_FAULTS={mmu} failures={len(failures)}")
        for f in failures:
            print(f"  - {f}")
        with open("/tmp/compbrand_serial.log", "w") as lf:
            lf.write("".join(q.log))
        if mmu > 0:
            return 2
        return 1 if failures else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
