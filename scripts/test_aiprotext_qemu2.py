#!/usr/bin/env python3
"""Live QEMU verification (part 2) for AiProText: ruler, ribbon icons, split screen, fonts,
red misspellings, syntax highlighting + auto indent, status counts, code-page preview."""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qemu_cmd_runner as qcr
from qemu_cmd_runner import QemuSession
import test_aiprotext_qemu as T

PNG_DIR = os.environ.get("PNG_DIR", "/tmp/aipt_shots2")
if os.environ.get("USB_IMG"):
    qcr.USB_IMG = os.environ["USB_IMG"]
EXTRA = {"~": "shift-grave_accent", "(": "shift-9", ")": "shift-0", "{": "shift-bracket_left", "}": "shift-bracket_right", ";": "semicolon",
         "\\": "backslash", "/": "slash", ":": "shift-semicolon", "=": "equal", "_": "shift-minus", "\"": "shift-apostrophe", "'": "apostrophe"}

def typ(q, text):
    m = {" ": "spc", ".": "dot", ",": "comma", "\n": "ret", "-": "minus"}; m.update(EXTRA)
    for ch in text:
        if ch in m: T.keys(q, m[ch])
        elif ch.isupper(): T.keys(q, "shift-" + ch.lower())
        else: T.keys(q, ch)

def cmd(q, line):
    T.keys(q, "ctrl-q"); time.sleep(0.6); typ(q, line); T.keys(q, "ret"); time.sleep(0.8)

def main():
    q = QemuSession(mem="2048M", tag=f"aipt2_{os.getpid()}", smp=4, echo=True)
    fails = 0
    try:
        _, ok = q.read_until("[SPLASH] READY", 220)
        if ok:
            time.sleep(0.5); q.p.stdin.write(b"\n"); q.p.stdin.flush(); q.read_until("[SPLASH] DONE", 20)
        time.sleep(0.6); q.p.stdin.write(b"\n"); q.p.stdin.flush(); q.read_until("1.SYS:>", 30)
        mode = os.environ.get("MODE", "syn")
        if mode == "syn":
            q.send('Run /usr/bin/aiprotext --rexx "SETFONT Times 12 16" --rexx "SETTEXT /* demo */~nint main(void) {~n}~n" --rexx "SYNTAX c" --rexx SPLIT')
            _, ok = q.read_until("[PROTEXT-READY]", 90); fails += 0 if ok else 1
            time.sleep(2.0); q.screenshot(PNG_DIR, "p2_04a_syntax_c")
            T.keys(q, "ctrl-home", "down", "end", wait=0.4); T.keys(q, "ret", wait=0.6); typ(q, "x"); time.sleep(1.0)
            q.screenshot(PNG_DIR, "p2_04b_autoindent")
            T.keys(q, "ctrl-tab"); time.sleep(0.8); q.screenshot(PNG_DIR, "p2_04c_switch_pane")
        else:
            q.send('Run /usr/bin/aiprotext --rexx "SETTEXT caf~xE9 na~xEFve ~xFCber ~xE0 la carte~n" --rexx "CODEPAGE cp437" --rexx "SAVEAS /sys/T/cp.txt" --rexx "OPENASK /sys/T/cp.txt"')
            _, ok = q.read_until("[PROTEXT-READY]", 90); fails += 0 if ok else 1
            time.sleep(3.0); q.screenshot(PNG_DIR, "p2_05_import_preview")
            T.keys(q, "ret", wait=0.5); time.sleep(2.0); q.screenshot(PNG_DIR, "p2_06_after_open")
        print("\nMMU_FAULTS=", q.mmu_faults())
        return 1 if (fails or q.mmu_faults()) else 0
    finally:
        q.close()

if __name__ == "__main__":
    sys.exit(main())
