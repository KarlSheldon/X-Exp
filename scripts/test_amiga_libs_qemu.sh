#!/usr/bin/env python3
"""
Live QEMU regression test verifying ALL AmigaOS 3.1/3.2 Hunk LVO suites:
  1. SYS:Tests/hunk_lvo_test      -> [HUNK-LVO] PASS
  2. SYS:Tests/wb_lvo_test        -> [WB-LVO] PASS
  3. SYS:Tests/bsdsocket_lvo_test -> [BSDSOCKET-LVO] PASS
  4. SYS:Tests/amiga32_lvo_test   -> [AMIGA32-LVO] PASS
"""
import os, select, shutil, subprocess, sys, time

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
VARS_PATH = os.path.join(BUILD_DIR, "OVMF_VARS_AMIGA_LIBS.fd")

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
    try:
        log, ok = read_until(p, "1.SYS:>", 150)
        if not ok:
            print("\nFAIL: timed out waiting for 1.SYS:> prompt")
            sys.exit(1)

        tests = [
            ("SYS:Tests/hunk_lvo_test",      "[HUNK-LVO] PASS",      25),
            ("SYS:Tests/wb_lvo_test",        "[WB-LVO] PASS",        25),
            ("SYS:Tests/bsdsocket_lvo_test", "[BSDSOCKET-LVO] PASS", 25),
            ("SYS:Tests/amiga32_lvo_test",   "[AMIGA32-LVO] PASS",   40),
        ]
        for exe, expect, tmo in tests:
            print(f"\n--- Running {exe} ---")
            send_line(p, exe)
            out, hit = read_until(p, "1.SYS:>", tmo)
            if expect not in out:
                print(f"\nFAIL: {exe} did not output '{expect}'")
                sys.exit(1)
            if not hit:
                print(f"\nFAIL: {exe} did not return to 1.SYS:>")
                sys.exit(1)

        send_line(p, "Shutdown")
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
        print("\n=====================================================================")
        print("  ALL 4 LIVE AMIGAOS 3.1/3.2 HUNK LVO SUITES PASSED!")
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
