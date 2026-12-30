#!/usr/bin/env python3
"""
Wave F Live QEMU verification for AminetSearch -> ARexx AIXDEV -> Compile pipeline.
Captures aminetsearch_gui.png and aixdev_ide_gui.png with MMU_FAULTS=0.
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


def main():
    q = QemuSession(mem="2048M", tag="idepipe", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. AminetSearch GUI + demo source unpack/convert export
        q.send("AminetSearch --query HelloWB --section dev --mode all --export-demo --hold-ms 2500")
        out_as, ok_as = q.read_until("[AMINETSEARCH-READY]", 30)
        time.sleep(0.8)
        q.screenshot(DEFAULT_PNG_DIR, "aminetsearch_gui")
        q.read_until("1.SYS:>", 25)
        if not ok_as:
            print("FAIL: AminetSearch did not emit READY")
            failures += 1

        # 2. Launch AmI x64 Dev IDE with the converted project from AminetSearch
        q.send("AiXDev --import /sys/Downloads/Aminet/HelloWB_src /tmp/hellowb_aix --hold-ms 3000")
        out_ix, ok_ix = q.read_until("[AIXDEV-READY]", 45)
        time.sleep(0.8)
        q.screenshot(DEFAULT_PNG_DIR, "aixdev_ide_gui")
        q.read_until("1.SYS:>", 30)
        if not ok_ix:
            print("FAIL: AmI x64 Dev did not emit READY")
            failures += 1

        # 3. Verify amigaconv CLI exists and works on-guest
        ok_c, msg_c, _ = q.run("/usr/bin/amigaconv --src /sys/Downloads/Aminet/HelloWB_src --out /tmp/hellowb_cli", expects=("Summary:", "SAS/C"), timeout_s=30)
        if not ok_c:
            print(f"FAIL: amigaconv CLI: {msg_c}")
            failures += 1

        mmu = q.mmu_faults()
        print(f"\n[idepipe] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
