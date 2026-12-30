#!/usr/bin/env python3
"""Live QEMU verification for AmI x64 Asm 1.0 (Main Line x64):
- Verifies 68060 .i includes & examples staged on SYS:
- Assembles hello_dos.asm, pic_reloc.asm (--pic), and link_main+link_helper (--obj + --link)
- Executes all 3 assembled Amiga Hunk binaries natively in AmI x64 Shell!
- Tests live memory & task inspection via SYS_AMIGA_LVO op 39 (Monitor TS / M / D)
- Captures GUI screenshots of Editor, Debug, Profile, Hunk, Monitor & Gemini AI tabs.
"""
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
    q = QemuSession(mem="2048M", tag="aixasm", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        checks = [
            ("Dir SYS:NDK/Include_I/hardware", ("mc68060.i",), 20),
            ("Dir SYS:Examples/Asm", ("hello_dos.asm", "link_main.asm"), 20),
            ("/usr/bin/aixasm --assemble /sys/Examples/Asm/hello_dos.asm -o /tmp/hello_asm", ("ASM OK", "Wrote /tmp/hello_asm"), 30),
            ("/tmp/hello_asm", ("Hello from AmI x64 Asm 1.0",), 20),
            ("/usr/bin/aixasm --assemble /sys/Examples/Asm/pic_reloc.asm --pic -o /tmp/pic_asm", ("ASM OK [PIC]", "0 reloc(s)"), 30),
            ("/usr/bin/aixasm --hunk /tmp/pic_asm", ("Relocs: 0", "CODE"), 20),
            ("/tmp/pic_asm", ("[PIC] Zero HUNK_RELOC32",), 20),
            ("/usr/bin/aixasm --assemble /sys/Examples/Asm/link_main.asm --obj -o /tmp/lm.o", ("HUNK_OBJ",), 30),
            ("/usr/bin/aixasm --assemble /sys/Examples/Asm/link_helper.asm --obj -o /tmp/lh.o", ("HUNK_OBJ",), 30),
            ("/usr/bin/aixasm --link /tmp/linked_asm /tmp/lm.o /tmp/lh.o", ("LINK OK",), 30),
            ("/tmp/linked_asm", ("[LINKED]",), 20),
            ("/usr/bin/aixasm --mon-cmd \"TS\"", ("Kickstart31 ROM", "PID"), 20),
            ("/usr/bin/aixasm --mon-cmd \"M 00F80000 32\"", ("00F80000:", "00 2F 00 00"), 20),
            ("/usr/bin/aixasm --mon-cmd \"D 00F80040 4\"", ("00F80040:",), 20),
        ]
        for cmd, exps, to in checks:
            ok_c, msg_c, _ = q.run(cmd, expects=exps, timeout_s=to)
            if not ok_c:
                print(f"FAIL: {cmd} -> {msg_c}")
                failures += 1

        # Capture GUI tabs
        gui_tabs = [
            ("editor",  "aixasm_editor"),
            ("debug",   "aixasm_debug"),
            ("profile", "aixasm_profile"),
            ("hunk",    "aixasm_hunk_hex"),
            ("monitor", "aixasm_monitor"),
            ("gemini",  "aixasm_gemini"),
        ]
        for tab, png in gui_tabs:
            q.send(f"AiXAsm --auto-demo --tab {tab} --hold-ms 2200")
            out_g, ok_g = q.read_until("[AIXASM-READY]", 40)
            time.sleep(0.8)
            q.screenshot(PNG_DIR, png)
            out_p, _ = q.read_until("1.SYS:>", 25)
            if not ok_g:
                print(f"FAIL: AiXAsm --tab {tab} did not emit READY")
                failures += 1
            elif "port=AIXASM.1" not in (out_g + out_p):
                print(f"FAIL: AiXAsm --tab {tab} did not open port=AIXASM.1: {(out_g + out_p)!r}")
                failures += 1

        # Test ARexx AIXASM automation end-to-end (live port or CLI --rexx-cmd)
        ok_rx, msg_rx, _ = q.run(
            "RX REXX:aixasm_demo.rexx",
            expects=("AmI x64 Asm status:", "Assemble:", "ASM OK", "Profile:", "INSNS=", "AI:"),
            timeout_s=90,
        )
        if not ok_rx:
            print(f"FAIL: RX REXX:aixasm_demo.rexx -> {msg_rx}")
            failures += 1
        time.sleep(1.0)

        mmu = q.mmu_faults()
        print(f"\n[aixasm] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
