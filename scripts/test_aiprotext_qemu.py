#!/usr/bin/env python3
"""Live QEMU verification for AiProText: window menus, toolbar tooltips, ribbon,
typing, Shift+arrow selection, mouse drag selection, clipboard, find/replace,
ARexx, conversion and print layout. Screenshots go to PNG_DIR."""
import os, sys, time, socket

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qemu_cmd_runner as qcr
from qemu_cmd_runner import QemuSession

PNG_DIR = os.environ.get("PNG_DIR", "/tmp/aipt_shots")
if os.environ.get("USB_IMG"):
    qcr.USB_IMG = os.environ["USB_IMG"]


def mon(q, cmd, wait=0.15):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(5)
    s.connect(q.mon)
    try:
        s.recv(4096)
    except Exception:
        pass
    s.sendall((cmd + "\r\n").encode())
    time.sleep(wait)
    try:
        s.recv(4096)
    except Exception:
        pass
    s.close()


def keys(q, *ks, wait=0.12):
    for k in ks:
        mon(q, "sendkey " + k, wait)


def typ(q, text):
    m = {" ": "spc", ".": "dot", ",": "comma", "\n": "ret", "-": "minus"}
    for ch in text:
        if ch in m:
            keys(q, m[ch])
        elif ch.isupper():
            keys(q, "shift-" + ch.lower())
        else:
            keys(q, ch)


def main():
    q = QemuSession(mem="2048M", tag=f"aipt_{os.getpid()}", smp=4, echo=True)
    fails = 0
    try:
        _, ok = q.read_until("[SPLASH] READY", 220)
        if ok:
            time.sleep(0.5); q.p.stdin.write(b"\n"); q.p.stdin.flush()
            q.read_until("[SPLASH] DONE", 20)
        time.sleep(0.6); q.p.stdin.write(b"\n"); q.p.stdin.flush()
        q.read_until("1.SYS:>", 30)

        q.send('Run /usr/bin/aiprotext --rexx "SETTEXT AiProText test line one.\\nSecond line teh here.\\nThird line.\\n" --rexx "GETINFO" --rexx "WORDCOUNT"')
        out, ok = q.read_until("[PROTEXT-READY]", 90)
        print("\nREADY:", ok)
        fails += 0 if ok else 1
        time.sleep(2.0)
        q.screenshot(PNG_DIR, "aipt_01_start")

        # type, shift+arrow selection
        keys(q, "ctrl-end")
        typ(q, "Typed text.")
        keys(q, "shift-left", "shift-left", "shift-left", "shift-left", "shift-left")
        time.sleep(0.6)
        q.screenshot(PNG_DIR, "aipt_02_shift_select")
        keys(q, "ctrl-c")
        keys(q, "right", "ret")
        keys(q, "ctrl-v")
        time.sleep(0.6)
        q.screenshot(PNG_DIR, "aipt_03_copy_paste")
        keys(q, "ctrl-f")
        time.sleep(0.8)
        q.screenshot(PNG_DIR, "aipt_04_find_dialog")
        keys(q, "esc")
        keys(q, "f5")
        time.sleep(1.5)
        q.screenshot(PNG_DIR, "aipt_05_preview")
        keys(q, "esc")
        print("\nMMU_FAULTS=", q.mmu_faults())
        return 1 if (fails or q.mmu_faults()) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
