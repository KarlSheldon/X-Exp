#!/usr/bin/env python3
"""Live MC68060 QEMU verification for Aerion email client:
- MAILTO: DOS device handler & MailtoHandler commodity (Ctrl+Alt+E)
- Window-attached pull-down menus (toolbar.library v47.1)
- Tabbed icon/text toolbar (ribbon.library v47.1) & full Ribbon Light mode
- Inline Amiga DataTypes rendering (PNG image, TXT, WAV audio)
- Google OAuth2 / Gmail / People API Contacts sync view
- Auto-launch of Aerion into Compose view via writing to MAILTO:
- Full AERION.1 ARexx port verification & 0 MMU faults check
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


def run_aerion_shot(q, args, shot_name, hold_wait=0.9, check_substrs=None):
    q.send(f"/usr/bin/aerion {args}")
    out, ok = q.read_until("[AERION-READY]", 45)
    # Grab the rest of the [AERION-READY] line
    tail, _ = q.read_until("\n", 5)
    full = out + tail
    bad = 0
    if not ok:
        print(f"FAIL [{shot_name}]: missing [AERION-READY]: {full!r}")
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
    q = QemuSession(mem="2048M", tag=f"aerion_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        print("\n=== [1/7] MAILTO: DOS device handler & MailtoHandler commodity status ===")
        q.send("type MAILTO:STATUS")
        out_st, _ = wait_prompt(q, 25)
        if "MAILTO: v47.1" not in out_st or "MailtoHandler (Active)" not in out_st:
            print(f"FAIL [MAILTO:STATUS]: unexpected output: {out_st!r}")
            failures += 1

        print("\n=== [2/7] Aerion Main Mail View (Menus + Tabbed Ribbon + DataTypes PNG + ARexx) ===")
        _, f = run_aerion_shot(
            q,
            '--rexx "GETSTATUS" --rexx "LIST_ACCOUNTS" --rexx "LIST_FOLDERS" '
            '--rexx "ATTACH_PREVIEW 0" --rexx "GET_CONTACTS" --hold-ms 2800',
            "aerion_main_mail",
            check_substrs=["RC=0 RES=READY", "OK PICTURE", "aerion_welcome.png", "port=AERION.1"],
        )
        failures += f

        print("\n=== [3/7] Contacts View & Google People Sync (Ribbon Tab 3) ===")
        _, f = run_aerion_shot(q, "--tab 3 --hold-ms 2200", "aerion_contacts_google", check_substrs=["tab=3"])
        failures += f

        print("\n=== [4/7] Google OAuth2 / Gmail / IMAP Accounts View (Ribbon Tab 4) ===")
        _, f = run_aerion_shot(q, "--tab 4 --hold-ms 2200", "aerion_accounts_oauth", check_substrs=["tab=4"])
        failures += f

        print("\n=== [5/7] Window Pull-Down Menu & Audio DataType Attachment ===")
        _, f = run_aerion_shot(
            q,
            '--rexx "SELECT_MESSAGE 1" --rexx "ATTACH_PREVIEW 0" --open-menu 2 --hold-ms 2200',
            "aerion_window_menu",
            check_substrs=["OK SOUND", "newmail_chime.wav"],
        )
        failures += f

        print("\n=== [6/7] Full Ribbon Mode (Light Theme) ===")
        _, f = run_aerion_shot(q, "--ribbon ribbon --theme light --hold-ms 2200", "aerion_ribbon_light")
        failures += f

        print("\n=== [7/7] MAILTO: Auto-Launch into Compose View ===")
        q.send('echo HelloAerion > "MAILTO:karl@amiga.org?subject=Hello%20Aerion"')
        out_l, ok = q.read_until("[AERION-READY]", 45)
        tail_l, _ = q.read_until("\n", 5)
        full_l = out_l + tail_l
        if not ok or "port=AERION.1" not in full_l or "view=1" not in full_l or "tab=2" not in full_l:
            print(f"FAIL [MAILTO auto-launch]: {full_l!r}")
            failures += 1
        time.sleep(0.8)
        q.screenshot(PNG_DIR, "aerion_compose_mailto")

        mmu = q.mmu_faults()
        print(f"\n[aerion_qemu] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
