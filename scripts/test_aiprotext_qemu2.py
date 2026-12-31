#!/usr/bin/env python3
"""Live QEMU verification (part 2) for AiProText: accents, ruler, ribbon tooltip, mouse select,
font dialog, print preview, print dialog, code-page import preview."""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qemu_cmd_runner as qcr
from qemu_cmd_runner import QemuSession
import test_aiprotext_qemu as T

PNG_DIR = os.environ.get("PNG_DIR", "/tmp/aipt_shots_v2")
if os.environ.get("USB_IMG"):
    qcr.USB_IMG = os.environ["USB_IMG"]
EXTRA = {"~": "shift-grave_accent", "(": "shift-9", ")": "shift-0", "{": "shift-bracket_left", "}": "shift-bracket_right",
         ";": "semicolon", "\\": "backslash", "/": "slash", ":": "shift-semicolon", "=": "equal",
         "_": "shift-minus", "\"": "shift-apostrophe", "'": "apostrophe"}

def typ(q, text, wait=0.26):
    m = {" ": "spc", ".": "dot", ",": "comma", "\n": "ret", "-": "minus"}; m.update(EXTRA)
    for ch in text:
        if ch in m: T.keys(q, m[ch], wait=wait)
        elif ch.isupper(): T.keys(q, "shift-" + ch.lower(), wait=wait)
        else: T.keys(q, ch, wait=wait)

def cmd(q, line):
    T.keys(q, "ctrl-q", wait=0.4); time.sleep(0.8); typ(q, line, wait=0.26); T.keys(q, "ret", wait=0.3); time.sleep(1.0)

def main():
    q = QemuSession(mem="2048M", tag=f"aipt2_{os.getpid()}", smp=4, echo=True)
    fails = 0
    try:
        _, ok = q.read_until("[SPLASH] READY", 220)
        if ok:
            time.sleep(0.5); q.p.stdin.write(b"\n"); q.p.stdin.flush(); q.read_until("[SPLASH] DONE", 20)
        time.sleep(0.6); q.p.stdin.write(b"\n"); q.p.stdin.flush(); q.read_until("1.SYS:>", 30)
        mode = os.environ.get("MODE", "main")
        if mode == "main":
            q.send('Run /usr/bin/aiprotext --rexx "SETTEXT caf~xE9 na~xEFve ~xFCber ~xE0 la carte. Hello wrold, teh mispeled test.~n~nSecond paragraph here.~n" --rexx SPLIT --rexx "SETFONT Helvetica 14 20"')
            _, ok = q.read_until("[PROTEXT-READY]", 90); fails += 0 if ok else 1
            time.sleep(2.5); q.screenshot(PNG_DIR, "p2_01_accents_split_ruler")
            # Hover over Open icon in ribbon to test tooltip
            T.mon(q, "mouse_move -1200 -1000", 0.2); T.mon(q, "mouse_move 115 142", 0.3)
            time.sleep(1.6); q.screenshot(PNG_DIR, "p2_02_ribbon_tooltip")
            # Click ruler around col 55 to move right margin, then drag-select text in top pane
            T.mon(q, "mouse_move -1200 -1000", 0.2); T.mon(q, "mouse_move 450 185", 0.2)
            T.mon(q, "mouse_button 1", 0.15); T.mon(q, "mouse_button 0", 0.3)
            T.mon(q, "mouse_move -1200 -1000", 0.2); T.mon(q, "mouse_move 80 208", 0.2)
            T.mon(q, "mouse_button 1", 0.15); T.mon(q, "mouse_move 160 0", 0.3); T.mon(q, "mouse_button 0", 0.3)
            time.sleep(0.8); q.screenshot(PNG_DIR, "p2_03_mouse_select_ruler")
            # Font dialog
            cmd(q, "FONT"); time.sleep(0.8); q.screenshot(PNG_DIR, "p2_04_font_dialog")
            T.keys(q, "esc", wait=0.3); time.sleep(0.6)
            # Print preview (Helvetica)
            T.keys(q, "f5", wait=0.3); time.sleep(1.2); q.screenshot(PNG_DIR, "p2_05_preview_helvetica")
            T.keys(q, "esc", wait=0.3); time.sleep(0.6)
            # Print dialog
            T.keys(q, "ctrl-p", wait=0.3); time.sleep(0.8); q.screenshot(PNG_DIR, "p2_06_print_dialog")
            T.keys(q, "esc", wait=0.3)
        else:
            q.send('Run /usr/bin/aiprotext --rexx "SETTEXT caf~xE9 na~xEFve ~xFCber ~xE0 la carte~n" --rexx "CODEPAGE cp437" --rexx "SAVEAS /tmp/cp.txt"')
            _, ok = q.read_until("[PROTEXT-READY]", 90); fails += 0 if ok else 1
            time.sleep(1.5)
            cmd(q, "OPENASK /tmp/cp.txt"); time.sleep(1.2); q.screenshot(PNG_DIR, "p2_07_import_preview")
            T.keys(q, "ret", wait=0.4); time.sleep(1.5); q.screenshot(PNG_DIR, "p2_08_after_import")
        print("\nMMU_FAULTS=", q.mmu_faults())
        return 1 if (fails or q.mmu_faults()) else 0
    finally:
        q.close()

if __name__ == "__main__":
    sys.exit(main())
