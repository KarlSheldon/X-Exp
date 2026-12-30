#!/usr/bin/env python3
"""Live MC68060 QEMU verification for AmI x64 Enhanced System-Wide Clipboard v47.2:
- CLIP:STATUS DOS device handler report (16 units, 64 history, prefs)
- Multi-unit CLIP:0 & CLIP:5 I/O + CLIP:CLEAR5 selective clear
- Binary PNG copy via /usr/bin/clipman --copy-file & inline DataTypes preview
- Units 0-15 4x4 grid + ARexx TRANSFORM UPPER
- Window pull-down menu + Hex Dump inspector
- Clipboard Preferences (/usr/bin/clipprefs) ARexx SET/SAVE + ENVARC: persistence
- Zero MMU faults check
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


def wait_prompt(q, timeout_s=25):
    return q.read_until("1.SYS:>", timeout_s)


def run_gui_shot(q, cmd, ready_marker, shot_name, hold_wait=0.9, check_substrs=None):
    q.send(cmd)
    out, ok = q.read_until(ready_marker, 45)
    tail, _ = q.read_until("\n", 5)
    full = out + tail
    bad = 0
    if not ok:
        print(f"FAIL [{shot_name}]: missing {ready_marker!r}: {full!r}")
        return full, 1
    if check_substrs:
        for s in check_substrs:
            if s not in full:
                print(f"FAIL [{shot_name}]: missing {s!r} in output: {full!r}")
                bad += 1
    time.sleep(hold_wait)
    if shot_name:
        q.screenshot(PNG_DIR, shot_name)
    wait_prompt(q, 25)
    return full, bad


def main():
    q = QemuSession(mem="2048M", tag=f"clipboard_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        print("\n=== [1/6] CLIP:STATUS DOS device handler ===")
        q.send("type CLIP:STATUS")
        out_st, _ = wait_prompt(q, 25)
        if "AmI x64 Enhanced System Clipboard v47.2" not in out_st or "/16 active" not in out_st:
            print(f"FAIL [CLIP:STATUS]: unexpected output: {out_st!r}")
            failures += 1

        print("\n=== [2/6] Multi-unit CLIP:0 & CLIP:5 I/O + selective CLIP:CLEAR5 ===")
        q.send('/usr/bin/clipman --unit 0 --copy "Hello Unit Zero"')
        wait_prompt(q, 25)
        q.send('/usr/bin/clipman --unit 5 --copy "Unit Five Payload"')
        wait_prompt(q, 25)
        q.send("/usr/bin/clipman --unit 5 --paste")
        out_u5, _ = wait_prompt(q, 25)
        if "Unit Five Payload" not in out_u5:
            print(f"FAIL [CLIP:5 paste]: {out_u5!r}")
            failures += 1
        q.send("type CLIP:5")
        out_t5, _ = wait_prompt(q, 25)
        if "Unit Five Payload" not in out_t5:
            print(f"FAIL [type CLIP:5]: {out_t5!r}")
            failures += 1
        q.send("type CLIP:CLEAR5")
        out_c5, _ = wait_prompt(q, 25)
        if "Cleared CLIP:5" not in out_c5:
            print(f"FAIL [CLIP:CLEAR5]: {out_c5!r}")
            failures += 1
        q.send("/usr/bin/clipman --unit 0 --paste")
        out_u0, _ = wait_prompt(q, 25)
        if "Hello Unit Zero" not in out_u0:
            print(f"FAIL [CLIP:0 preserved after CLEAR5]: {out_u0!r}")
            failures += 1
        q.send("/usr/bin/clipman --unit 5 --paste")
        out_u5b, _ = wait_prompt(q, 25)
        if "Unit Five Payload" in out_u5b:
            print(f"FAIL [CLIP:5 not cleared]: {out_u5b!r}")
            failures += 1

        print("\n=== [3/6] Binary PNG DataType clipboard + ClipManager main view ===")
        q.send("/usr/bin/clipman --unit 0 --copy-file /sys/Samples/amiga_logo.png")
        out_cp, _ = wait_prompt(q, 25)
        if "Copied" not in out_cp:
            print(f"FAIL [copy-file amiga_logo.png]: {out_cp!r}")
            failures += 1
        _, f = run_gui_shot(
            q,
            '/usr/bin/clipman --rexx "LIST" --rexx "INFO" --hold-ms 2600',
            "[CLIPMAN-READY]",
            "clipman_main",
            check_substrs=["RC=0 RES=COUNT=", "FMT=PNG", "PORT=CLIPMAN.1"],
        )
        failures += f

        print("\n=== [4/6] Units 0-15 4x4 Grid + ARexx TRANSFORM UPPER ===")
        q.send('/usr/bin/clipman --unit 2 --copy "mixed case amiga clip"')
        wait_prompt(q, 25)
        _, f = run_gui_shot(
            q,
            '/usr/bin/clipman --unit 2 --tab 2 --rexx "TRANSFORM UPPER" --rexx "GET 2" --hold-ms 2400',
            "[CLIPMAN-READY]",
            "clipman_units",
            check_substrs=["RC=0 RES=OK UPPER", "MIXED CASE AMIGA CLIP"],
        )
        failures += f

        print("\n=== [5/6] Window pull-down menu + Hex Dump inspector ===")
        _, f = run_gui_shot(
            q,
            '/usr/bin/clipman --rexx "VIEW HEX" --open-menu 2 --hold-ms 2400',
            "[CLIPMAN-READY]",
            "clipman_menu_preview",
            check_substrs=["RC=0 RES=VIEW OK"],
        )
        failures += f

        print("\n=== [6/6] Clipboard Preferences + ARexx SET/SAVE persistence ===")
        _, f = run_gui_shot(
            q,
            '/usr/bin/clipprefs --rexx "SET max_history 48" --rexx "SET auto_ftxt_wrap 1" '
            '--rexx "SAVE" --rexx "GET" --hold-ms 2400',
            "[CLIPPREFS-READY]",
            "clipprefs_gui",
            check_substrs=["max_history=48", "ftxt_wrap=1", "RES=SAVED", "PORT=CLIPPREFS.1"],
        )
        failures += f
        q.send("type CLIP:STATUS")
        out_st2, _ = wait_prompt(q, 25)
        if "/48 entries" not in out_st2 or "wrap=1" not in out_st2:
            print(f"FAIL [CLIP:STATUS after prefs save]: {out_st2!r}")
            failures += 1
        q.send("type ENVARC:Clipboard/prefs.ini")
        out_ini, _ = wait_prompt(q, 25)
        if "max_history=48" not in out_ini or "auto_ftxt_wrap=1" not in out_ini:
            print(f"FAIL [ENVARC:Clipboard/prefs.ini]: {out_ini!r}")
            failures += 1

        mmu = q.mmu_faults()
        print(f"\n[clipboard_qemu] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
