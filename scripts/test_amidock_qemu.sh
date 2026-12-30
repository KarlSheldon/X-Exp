#!/usr/bin/env python3
"""
Live QEMU verification of Wave 5 (AmiDock):
  - AmiDock --headless (reads PV_CPUCTL via amiga_cpu_query + memory dockie)
  - AmiDock --selftest (ARexx command verbs + ENVARC:Sys/amidock.prefs save)
  - AmiDock --hover 1 --hold-ms 4500 (borderless bottom capsule, AMIDOCK.1 port,
    screenshot capture to amidock_workbench.png)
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
    q = QemuSession(mem="1024M", tag="amidock", smp=2, echo=True)
    try:
        _, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        for cmd, expects in [
            ("AmiDock --headless", ["[AMIDOCK]", "pos=BOTTOM", "items=8", "cpu=", "mem="]),
            ("AmiDock --selftest", ["PONG AMIDOCK 1.0", "OK TOP", "OK BOTTOM", "OK ADDED TestApp", "OK REMOVED TestApp", "OK SAVED", "[AMIDOCK-SELFTEST] PASS"]),
            ("Type ENVARC:Sys/amidock.prefs", ["POSITION=BOTTOM", "MAGNIFY=1"]),
        ]:
            ok, why, _ = q.run(cmd, expects, 45)
            if not ok:
                print(f"FAIL: {why}")
                return 1

        q.send("AmiDock --hover 1 --hold-ms 4500")
        _, hit_rx = q.read_until("[AMIDOCK-AREXX] port='AMIDOCK.1'", 45)
        if not hit_rx:
            print("FAIL: AmiDock did not advertise [AMIDOCK-AREXX] port='AMIDOCK.1'")
            return 1
        _, hit_rd = q.read_until("[AMIDOCK-READY]", 45)
        if not hit_rd:
            print("FAIL: AmiDock did not emit [AMIDOCK-READY]")
            return 1
        time.sleep(0.8)
        shot = q.screenshot(PNG_DIR, "amidock_workbench")
        print(f"\n[SCREENSHOT] {shot}")
        _, hit_p = q.read_until("1.SYS:>", 40)
        if not hit_p:
            print("FAIL: AmiDock did not return to 1.SYS:> after --hold-ms")
            return 1

        full = "".join(q.log)
        if "MMU fault" in full or "MMU FAULT" in full or "PANIC" in full:
            print("FAIL: unexpected MMU fault or PANIC in serial log")
            return 1

        print("\n=====================================================================")
        print("  WAVE 5 AMIDOCK QEMU SUITE PASSED! (MMU faults=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
