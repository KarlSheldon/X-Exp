#!/usr/bin/env python3
"""Live QEMU verification for Workbench Menu Editor (WBMenuPrefs / /usr/bin/wbmenuedit):
- Runs /usr/bin/wbmenuedit --self-test & verifies WBMenuPrefs / MenuEditor symlinks
- Confirms initial Workbench ARexx MENUS=8
- Drives WBMenuPrefs GUI with --rexx-cmd to rename Backdrop -> Backdrop Mode,
  add 9th 'Custom' menu with ticked toggle, 2 mutually-exclusive selectors,
  separator, app launcher, shell command, and ARexx script, then SAVE
- Captures wbmenuprefs_editor.png while GUI is live
- Verifies MENUS=9 + ENVARC:Sys/wbmenus.cfg persistence
- Opens live Custom menu dropdown via SHOWMENU 8 and captures wbmenuprefs_live_menu.png
- Closes preview (SHOWMENU -1), triggers PICKMENU 8 5 (shell cmd), PICKMENU 8 6 (ARexx),
  PICKMENU 8 0 (toggle off & back on)
- Runs RESETMENUS and verifies MENUS=8 restored without Custom and with original Backdrop
- Confirms 0 MMU faults and 0 failures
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
    q = QemuSession(mem="2048M", tag=f"wbmenuprefs_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. Self-test and symlinks
        checks = [
            ("/usr/bin/wbmenuedit --self-test", ("[WBMENUPREFS-SELFTEST] PASS",), 30),
            ("/usr/bin/WBMenuPrefs --self-test", ("[WBMENUPREFS-SELFTEST] PASS",), 30),
            ("/usr/bin/MenuEditor --self-test", ("[WBMENUPREFS-SELFTEST] PASS",), 30),
        ]
        for cmd, exps, to in checks:
            ok_c, msg_c, _ = q.run(cmd, expects=exps, timeout_s=to)
            if not ok_c:
                print(f"FAIL: {cmd} -> {msg_c}")
                failures += 1

        # 2. Initial Workbench menu count
        ok_m, msg_m, _ = q.run(
            "RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'MENUS'; SAY RESULT\"",
            expects=("MENUS=8:Workbench,Window,Icons,Tools,Internet,ARexx,Help,Demos",),
            timeout_s=20,
        )
        if not ok_m:
            print(f"FAIL: initial MENUS -> {msg_m}")
            failures += 1

        # 3. Launch GUI editor in two short command lines (<320 chars for ser_line[384])
        #    Step 3a: rename Backdrop -> Backdrop Mode, add Custom menu + Toggle + Selectors + Sep, save & exit
        cmd_a = (
            "/usr/bin/wbmenuedit"
            ' --rexx-cmd "SELECTMENU 0"'
            ' --rexx-cmd "SELECTITEM 0"'
            ' --rexx-cmd "SETITEM Backdrop Mode|B|toggle|1|sysopt|backdrop"'
            ' --rexx-cmd "ADDMENU Custom"'
            ' --rexx-cmd "ADDITEM My Toggle|T|toggle|1|sysopt|backdrop"'
            ' --rexx-cmd "ADDITEM Choice A||selector|1|cmd|Echo CHOICE_A"'
            ' --rexx-cmd "SAVE"'
            ' --rexx-cmd "QUIT"'
        )
        assert len(cmd_a) < 350, f"cmd_a too long: {len(cmd_a)}"
        ok_a, msg_a, out_a = q.run(
            cmd_a,
            expects=(
                "[WBMENUPREFS-RX] SETITEM Backdrop Mode",
                "[WBMENUPREFS-RX] ADDMENU Custom => rc=0 res=OK 8 Custom",
                "[WBMENUPREFS-RX] SAVE => rc=0 res=OK MENUS=9",
            ),
            timeout_s=30,
        )
        if not ok_a:
            print(f"FAIL: cmd_a -> {msg_a}")
            failures += 1

        #    Step 3b: reload ENV cfg, add Choice B + Sep + Clock, save & exit
        cmd_b = (
            "/usr/bin/wbmenuedit"
            ' --rexx-cmd "SELECTMENU 8"'
            ' --rexx-cmd "SELECTITEM 1"'
            ' --rexx-cmd "ADDITEM Choice B||selector|1|cmd|Echo CHOICE_B"'
            ' --rexx-cmd "ADDITEM ---||sep|0|none|"'
            ' --rexx-cmd "ADDITEM Open Clock||action|0|app|Clock"'
            ' --rexx-cmd "SAVE"'
            ' --rexx-cmd "QUIT"'
        )
        assert len(cmd_b) < 350, f"cmd_b too long: {len(cmd_b)}"
        ok_b, msg_b, out_b = q.run(
            cmd_b,
            expects=("[WBMENUPREFS-RX] SAVE => rc=0 res=OK MENUS=9",),
            timeout_s=30,
        )
        if not ok_b:
            print(f"FAIL: cmd_b -> {msg_b}")
            failures += 1

        #    Step 3c: add Shell Cmd + ARexx Test, SAVE, open GUI & capture screenshot
        cmd_c = (
            "/usr/bin/wbmenuedit"
            ' --rexx-cmd "SELECTMENU 8"'
            ' --rexx-cmd "SELECTITEM 4"'
            ' --rexx-cmd "ADDITEM Shell Cmd||action|0|cmd|Echo WBMENU_CMD_OK"'
            ' --rexx-cmd "ADDITEM ARexx Test||action|0|rexx|REXX:sysinfo.rexx"'
            ' --rexx-cmd "SAVE"'
            ' --hold-ms 3000'
        )
        assert len(cmd_c) < 350, f"cmd_c too long: {len(cmd_c)}"
        q.send(cmd_c)
        out_r, ok_r = q.read_until("[WBMENUPREFS-READY]", 45)
        if not ok_r:
            print(f"FAIL: WBMenuPrefs GUI did not emit [WBMENUPREFS-READY]: {out_r!r}")
            failures += 1
        time.sleep(0.8)
        q.screenshot(PNG_DIR, "wbmenuprefs_editor")
        out_p, ok_p = q.read_until("1.SYS:>", 25)
        if not ok_p:
            print("FAIL: WBMenuPrefs GUI did not return to 1.SYS:> after --hold-ms")
            failures += 1

        combined = out_a + out_b + out_r + out_p
        must_have = (
            "[WBMENUPREFS-RX] SETITEM Backdrop Mode",
            "[WBMENUPREFS-RX] ADDMENU Custom => rc=0 res=OK 8 Custom",
            "[WBMENUPREFS-RX] SAVE => rc=0 res=OK MENUS=9",
            "port=WBMENUPREFS.1",
        )
        for tok in must_have:
            if tok not in combined:
                print(f"FAIL: missing expected token {tok!r}")
                failures += 1

        # 4. Verify live Workbench menu updated & ENVARC persisted
        ok_m9, msg_m9, _ = q.run(
            "RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'MENUS'; SAY RESULT\"",
            expects=("MENUS=9:", "Custom"),
            timeout_s=20,
        )
        if not ok_m9:
            print(f"FAIL: MENUS=9 check -> {msg_m9}")
            failures += 1

        ok_cfg, msg_cfg, _ = q.run(
            "Type ENVARC:Sys/wbmenus.cfg",
            expects=("Backdrop Mode", "MENU|Custom", "My Toggle", "Choice B", "WBMENU_CMD_OK"),
            timeout_s=15,
        )
        if not ok_cfg:
            print(f"FAIL: ENVARC:Sys/wbmenus.cfg -> {msg_cfg}")
            failures += 1

        # 5. Open live Custom menu dropdown via SHOWMENU 8 and capture screenshot
        ok_sh, msg_sh, _ = q.run(
            "RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'SHOWMENU 8'; SAY RESULT\"",
            expects=("OK SHOW=8",),
            timeout_s=15,
        )
        if not ok_sh:
            print(f"FAIL: SHOWMENU 8 -> {msg_sh}")
            failures += 1
        time.sleep(0.7)
        q.screenshot(PNG_DIR, "wbmenuprefs_live_menu")
        q.run("RX \"ADDRESS WORKBENCH 'SHOWMENU -1'\"", expects=(), timeout_s=10)

        # 6. Trigger custom items: shell cmd (item 5), ARexx script (item 6), toggle (item 0)
        #    Note: wb_desktop_run_command emits a nested 1.SYS:> prompt before SAY RESULT finishes,
        #    so match the explicit ARexx reply token first, then wait briefly for the outer prompt.
        q.send("RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'PICKMENU 8 5'; SAY RESULT\"")
        out_cmd, ok_cmd = q.read_until("OK 8 5 -1", 25)
        if not ok_cmd or "WBMENU_CMD_OK" not in out_cmd:
            print(f"FAIL: PICKMENU 8 5 -> {out_cmd!r}")
            failures += 1
        q.read_until("1.SYS:>", 10)

        q.send("RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'PICKMENU 8 6'; SAY RESULT\"")
        out_rx, ok_rx = q.read_until("OK 8 6 -1", 25)
        if not ok_rx or "WB=" not in out_rx:
            print(f"FAIL: PICKMENU 8 6 -> {out_rx!r}")
            failures += 1
        q.read_until("1.SYS:>", 10)

        q.send("RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'PICKMENU 8 0'; SAY RESULT\"")
        out_tg1, ok_tg1 = q.read_until("OK 8 0 -1", 20)
        if not ok_tg1:
            print(f"FAIL: PICKMENU 8 0 (off) -> {out_tg1!r}")
            failures += 1
        q.read_until("1.SYS:>", 10)

        ok_st0, msg_st0, _ = q.run("Type ENV:WBMENU_STATE", expects=("0",), timeout_s=10)
        if not ok_st0:
            print(f"FAIL: ENV:WBMENU_STATE expected 0 -> {msg_st0}")
            failures += 1

        # Toggle back ON so Backdrop stays enabled
        q.send("RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'PICKMENU 8 0'; SAY RESULT\"")
        out_tg2, ok_tg2 = q.read_until("OK 8 0 -1", 20)
        if not ok_tg2:
            print(f"FAIL: PICKMENU 8 0 (on) -> {out_tg2!r}")
            failures += 1
        q.read_until("1.SYS:>", 10)

        ok_st1, msg_st1, _ = q.run("Type ENV:WBMENU_STATE", expects=("1",), timeout_s=10)
        if not ok_st1:
            print(f"FAIL: ENV:WBMENU_STATE expected 1 -> {msg_st1}")
            failures += 1

        # 7. Reset to default -> restores ONLY original 8 menus
        ok_rs, msg_rs, _ = q.run(
            "RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'RESETMENUS'; SAY RESULT\"",
            expects=("OK MENUS=8",),
            timeout_s=20,
        )
        if not ok_rs:
            print(f"FAIL: RESETMENUS -> {msg_rs}")
            failures += 1

        ok_m8, msg_m8, _ = q.run(
            "RX \"OPTIONS RESULTS; ADDRESS WORKBENCH 'MENUS'; SAY RESULT\"",
            expects=("MENUS=8:Workbench,Window,Icons,Tools,Internet,ARexx,Help,Demos",),
            timeout_s=15,
        )
        if not ok_m8:
            print(f"FAIL: post-reset MENUS -> {msg_m8}")
            failures += 1

        ok_cfg2, msg_cfg2, cfg2_out = q.run(
            "Type ENV:Sys/wbmenus.cfg",
            expects=("ITEM|Backdrop|",),
            timeout_s=15,
        )
        if not ok_cfg2 or "MENU|Custom" in cfg2_out:
            print(f"FAIL: post-reset cfg invalid -> {msg_cfg2}")
            failures += 1

        mmu = q.mmu_faults()
        print(f"\n[wbmenuprefs] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
