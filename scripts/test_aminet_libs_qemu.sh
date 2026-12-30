#!/usr/bin/env python3
"""
Live QEMU verification of Wave 2:
  - SYS:Tests/aminet_libs_test (all 10 Aminet libs + 3 XPK sublibs + SetFunction + $DFF000 + LockPubScreenList)
  - Live ARexx ADDLIB('rexxtricks.library', 0, -30, 0) calling MAKEPATH, FILEPART, COUNTCHAR, SETENV/GETENV
  - Zero MMU faults
"""
import os, select, shutil, subprocess, sys, time

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
VARS_PATH = os.path.join(BUILD_DIR, "OVMF_VARS_AMINET_LIBS.fd")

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

def run_cmd(proc, cmd, expects, timeout_s=45):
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

        full_log += run_cmd(p, "SYS:Tests/aminet_libs_test", ["[AMINET-LIBS] PASS"], 45)
        full_log += run_cmd(p, 'Echo > RAM:rxt_test.rexx "/* rexxtricks */"', [])
        full_log += run_cmd(p, 'Echo >> RAM:rxt_test.rexx "CALL ADDLIB(\'rexxtricks.library\',0,-30,0)"', [])
        full_log += run_cmd(p, 'Echo >> RAM:rxt_test.rexx "p = MAKEPATH(\'SYS:Prefs\',\'Locale\')"', [])
        full_log += run_cmd(p, 'Echo >> RAM:rxt_test.rexx "f = FILEPART(\'SYS:Libs/powerpacker.library\')"', [])
        full_log += run_cmd(p, 'Echo >> RAM:rxt_test.rexx "c = COUNTCHAR(\'a\',\'amigaos\')"', [])
        full_log += run_cmd(p, 'Echo >> RAM:rxt_test.rexx "CALL SETENV(\'RXT_K\',\'OK42\')"', [])
        full_log += run_cmd(p, 'Echo >> RAM:rxt_test.rexx "g = GETENV(\'RXT_K\')"', [])
        full_log += run_cmd(p, 'Echo >> RAM:rxt_test.rexx "SAY \'RXT=\' p f c g"', [])
        full_log += run_cmd(p, 'Echo >> RAM:rxt_test.rexx "IF p==\'SYS:Prefs/Locale\' & f==\'powerpacker.library\' & c==2 & g==\'OK42\' THEN SAY \'[REXXTRICKS] PASS\'"', [])
        full_log += run_cmd(p, "RX RAM:rxt_test.rexx", ["[REXXTRICKS] PASS"], 40)

        if "MMU fault" in full_log or "PANIC" in full_log or "MMU FAULT" in full_log:
            print("\nFAIL: unexpected MMU fault or PANIC in serial log")
            sys.exit(1)

        send_line(p, "Shutdown")
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
        print("\n=====================================================================")
        print("  ALL 14 AMINET HUNK LIBRARIES & REXXTRICKS QEMU SUITE PASSED!")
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
