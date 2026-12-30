#!/usr/bin/env python3
"""
Live QEMU verification of Wave 6 (SysSpeed):
  - SysSpeed --cli --report RAM:sysspeed.txt (7 real benchmark suites + report export)
  - Type RAM:sysspeed.txt
  - SysSpeed --selftest (ARexx dispatcher verbs PING/RUN/STATUS/RESULTS/EXPORT/QUIT)
  - SysSpeed --hold-ms 4500 (GUI comparison bars, SYSSPEED.1 port, screenshot)
  - Zero MMU faults
"""
import os
import sys
import time

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO_ROOT, "scripts"))
from qemu_cmd_runner import QemuSession

PNG_DIR = "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"


def main():
    q = QemuSession(mem="1024M", tag="sysspeed", smp=2, echo=True)
    try:
        _, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        for cmd, expects in [
            ("SysSpeed --cli --report RAM:sysspeed.txt", [
                "CPU Integer", "FPU Double", "Mem Read", "Mem Write",
                "Mem Copy", "RTG Blit", "Disk Seq R/W", "[SYSSPEED] PASS (7/7 suites)",
            ]),
            ("Type RAM:sysspeed.txt", ["SysSpeed 1.0 Benchmark Report", "CPU Integer", "Disk Seq R/W"]),
            ("SysSpeed --selftest", ["PONG SYSSPEED 1.0", "OK CPU Integer=", "INT=", "[SYSSPEED-SELFTEST] PASS"]),
        ]:
            ok, why, _ = q.run(cmd, expects, 90)
            if not ok:
                print(f"FAIL: {why}")
                return 1

        q.send("SysSpeed --hold-ms 4500")
        _, hit_rx = q.read_until("[SYSSPEED-AREXX] port='SYSSPEED.1'", 90)
        if not hit_rx:
            print("FAIL: SysSpeed did not advertise [SYSSPEED-AREXX] port='SYSSPEED.1'")
            return 1
        _, hit_rd = q.read_until("[SYSSPEED-READY]", 60)
        if not hit_rd:
            print("FAIL: SysSpeed did not emit [SYSSPEED-READY]")
            return 1
        time.sleep(0.8)
        shot = q.screenshot(PNG_DIR, "sysspeed_workbench")
        print(f"\n[SCREENSHOT] {shot}")
        _, hit_p = q.read_until("1.SYS:>", 40)
        if not hit_p:
            print("FAIL: SysSpeed did not return to 1.SYS:> after --hold-ms")
            return 1

        full = "".join(q.log)
        if "MMU fault" in full or "MMU FAULT" in full or "PANIC" in full:
            print("FAIL: unexpected MMU fault or PANIC in serial log")
            return 1

        print("\n=====================================================================")
        print("  WAVE 6 SYSSPEED QEMU SUITE PASSED! (MMU faults=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
