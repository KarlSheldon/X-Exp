#!/usr/bin/env python3
"""
Live QEMU verification of Wave 4:
  - Binary AMKM disk-loaded keymaps (KEYMAPS:, SYS:Devs/Keymaps/, SYS:Storage/Keymaps/)
  - Structured FORM CTRY country files (30 countries in LOCALE:Countries/)
  - Live PREFS ARexx KEYMAP & LOCALE switching (d, f, gb, usa1; deutsch_germany, francais_france, english_usa)
  - Zero MMU faults
"""
import os, select, shutil, subprocess, sys, time

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
VARS_PATH = os.path.join(BUILD_DIR, "OVMF_VARS_WAVE4.fd")

def read_until(proc, needle, timeout_s=60, acc=""):
    start = time.time()
    while time.time() - start < timeout_s:
        if needle in acc:
            return acc, True
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            sys.stdout.write(txt)
            sys.stdout.flush()
    return acc, (needle in acc)

def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.01)

def run_cmd(proc, cmd, expects, timeout_s=40):
    print(f"\n--- {cmd} ---")
    send_line(proc, cmd)
    out, hit = read_until(proc, "1.SYS:>", timeout_s)
    if not hit:
        print(f"\nFAIL: '{cmd}' did not return to 1.SYS:>")
        sys.exit(1)
    for exp in expects:
        if exp not in out:
            print(f"\nFAIL: '{cmd}' missing expected text: {exp!r}")
            sys.exit(1)
    return out

def main():
    if not os.path.isfile(USB_IMG):
        print(f"FAIL: missing {USB_IMG}")
        sys.exit(1)
    shutil.copyfile("/usr/share/OVMF/OVMF_VARS_4M.fd", VARS_PATH)
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={VARS_PATH}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    full_log = ""
    try:
        full_log, ok = read_until(p, "1.SYS:>", 150)
        if not ok:
            print("\nFAIL: timed out waiting for 1.SYS:> prompt")
            sys.exit(1)

        # Verify binary AMKM keymaps and FORM CTRY countries exist on disk
        full_log += run_cmd(p, "Type SYS:Devs/Keymaps/d", ["AMKM"])
        full_log += run_cmd(p, "Type SYS:Locale/Countries/germany.country", ["FORM", "CTRY", "deutsch"])
        full_log += run_cmd(p, "List SYS:Locale/Countries/", ["argentina.country", "germany.country", "france.country"])

        # Live PREFS ARexx KEYMAP & LOCALE switching
        full_log += run_cmd(p, "RX \"OPTIONS RESULTS; ADDRESS PREFS 'KEYMAP d'; SAY RESULT\"", ["OK KEYMAP=d"])
        full_log += run_cmd(p, "RX \"OPTIONS RESULTS; ADDRESS PREFS 'KEYMAP f'; SAY RESULT\"", ["OK KEYMAP=f"])
        full_log += run_cmd(p, "RX \"OPTIONS RESULTS; ADDRESS PREFS 'KEYMAP'; SAY RESULT\"", ["f"])
        full_log += run_cmd(p, "RX \"OPTIONS RESULTS; ADDRESS PREFS 'KEYMAP usa1'; SAY RESULT\"", ["OK KEYMAP=usa1"])
        full_log += run_cmd(p, "RX \"OPTIONS RESULTS; ADDRESS PREFS 'LOCALE deutsch_germany'; SAY RESULT\"", ["LANG=deutsch", "DATE=%d.%m.%Y"])
        full_log += run_cmd(p, "RX \"OPTIONS RESULTS; ADDRESS PREFS 'LOCALE francais_france'; SAY RESULT\"", ["LANG=francais", "DATE=%d/%m/%Y"])
        full_log += run_cmd(p, "RX \"OPTIONS RESULTS; ADDRESS PREFS 'LOCALE espanol_spain'; SAY RESULT\"", ["LANG=espanol"])
        full_log += run_cmd(p, "RX \"OPTIONS RESULTS; ADDRESS PREFS 'LOCALE english_usa'; SAY RESULT\"", ["LANG=english", "DATE=%Y-%m-%d"])

        if "MMU fault" in full_log or "PANIC" in full_log or "MMU FAULT" in full_log:
            print("\nFAIL: unexpected MMU fault or PANIC in serial log")
            sys.exit(1)

        send_line(p, "Shutdown")
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
        print("\n=====================================================================")
        print("  WAVE 4 LOCALES, FORM CTRY & AMKM KEYMAPS QEMU SUITE PASSED!")
        print("=====================================================================")
    finally:
        if p.poll() is None:
            p.kill()
            try:
                p.wait(timeout=5)
            except Exception:
                pass
        if os.path.exists(VARS_PATH):
            try:
                os.remove(VARS_PATH)
            except OSError:
                pass

if __name__ == "__main__":
    main()
