#!/usr/bin/env python3
"""Live QEMU verification for AmI x64 Opus dual-panel file manager, menus, toolbar,
definable 4x16 button bank, Button Editor modal, Viewer, ARexx, and file ops."""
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
    q = QemuSession(mem="2048M", tag=f"opus_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        print("\n=== [1/5] Main dual-panel view (Bank 1: FileOps) ===")
        q.send("/usr/bin/aixopus --left /sys/Samples --right /ram --bank 1 --hold-ms 2600")
        out, ok = q.read_until("[AIXOPUS-READY]", 45)
        if not ok:
            print(f"FAIL [dual panel]: missing [AIXOPUS-READY]: {out!r}")
            failures += 1
        time.sleep(0.8)
        q.screenshot(PNG_DIR, "aixopus_dual_panel")
        q.read_until("1.SYS:>", 25)

        print("\n=== [2/5] Bank 2 (Apps / Shell / ARexx / Panes) ===")
        q.send("/usr/bin/aixopus --left /sys --right /ram --bank 2 --hold-ms 2200")
        out, ok = q.read_until("[AIXOPUS-READY]", 45)
        if not ok:
            print(f"FAIL [bank 2]: missing [AIXOPUS-READY]: {out!r}")
            failures += 1
        time.sleep(0.6)
        q.screenshot(PNG_DIR, "aixopus_bank2")
        q.read_until("1.SYS:>", 25)

        print("\n=== [3/5] Button Editor modal ===")
        q.send("/usr/bin/aixopus --left /sys/Samples --right /ram --bank 1 --edit-btn 10 --hold-ms 2200")
        out, ok = q.read_until("[AIXOPUS-READY]", 45)
        if not ok:
            print(f"FAIL [button editor]: missing [AIXOPUS-READY]: {out!r}")
            failures += 1
        time.sleep(0.6)
        q.screenshot(PNG_DIR, "aixopus_button_editor")
        q.read_until("1.SYS:>", 25)

        print("\n=== [4/5] Window pull-down menu (Files) ===")
        q.send("/usr/bin/aixopus --left /sys/Samples --right /ram --open-menu 1 --hold-ms 2200")
        out, ok = q.read_until("[AIXOPUS-READY]", 45)
        if not ok:
            print(f"FAIL [files menu]: missing [AIXOPUS-READY]: {out!r}")
            failures += 1
        time.sleep(0.6)
        q.screenshot(PNG_DIR, "aixopus_files_menu")
        q.read_until("1.SYS:>", 25)

        print("\n=== [5/5] Functional file ops + custom Shell/ARexx button + Viewer + Save ===")
        q.send("mkdir /ram/opus_src /ram/opus_dst")
        q.read_until("1.SYS:>", 20)
        q.send("echo HelloFromAmIx64Opus > /ram/opus_src/hello.txt")
        q.read_until("1.SYS:>", 20)
        q.send(
            '/usr/bin/aixopus --left /ram/opus_src --right /ram/opus_dst '
            '--rexx "SELECT hello.txt" '
            '--rexx "COPY" '
            '--rexx "SETBTN 32 1 EchoSel|echo SEL={f} > /ram/opus_shell.txt" '
            '--rexx "RUNBTN 32" '
            '--rexx "BANK 3" '
            '--rexx "SAVE" '
            '--rexx "VIEW" '
            '--rexx "STATUS" '
            '--hold-ms 2600'
        )
        out, ok = q.read_until("[AIXOPUS-READY]", 45)
        if not ok:
            print(f"FAIL [functional ops]: missing [AIXOPUS-READY]: {out!r}")
            failures += 1
        time.sleep(0.6)
        q.screenshot(PNG_DIR, "aixopus_viewer")
        q.read_until("1.SYS:>", 25)

        q.send("ls /ram/opus_dst")
        out_ls, _ = q.read_until("1.SYS:>", 25)
        q.send("type /ram/opus_shell.txt")
        out_sh, _ = q.read_until("1.SYS:>", 25)
        if "hello.txt" not in out_ls:
            print(f"FAIL: copy did not create /ram/opus_dst/hello.txt: {out_ls!r}")
            failures += 1
        if "SEL=" not in out_sh or "hello.txt" not in out_sh:
            print(f"FAIL: custom shell button placeholder failed: {out_sh!r}")
            failures += 1

        mmu = q.mmu_faults()
        print(f"\n[aixopus_qemu] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
