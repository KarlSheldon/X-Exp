#!/usr/bin/env python3
"""
Live QEMU Q35 + OVMF verification for Phases 1 & 2 (POSIX kernel + glibc 2.39):
  - Boots AmigaOS68k-AmigaDOS-USB.img
  - Runs /Tests/glibc_compliance_test_dyn and /Tests/glibc_compliance_test_static
  - Asserts 0 failures and >= 60 passed in both runs
"""
import os, re, select, subprocess, sys, time

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
SUMMARY_RE = re.compile(r"\[GLIBC-TEST\] SUMMARY:\s*(\d+)\s*passed,\s*(\d+)\s*failed")

def read_until(proc, needle, timeout_s=120, acc=""):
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
    vars_path = os.path.join(BUILD_DIR, "OVMF_VARS_POSIX_GLIBC_FULL.fd")
    subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", vars_path])
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={vars_path}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    ok_all = False
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120)
        if not ok:
            print("FAIL: WB boot timeout")
            return 1
        _, ok = read_until(p, "1.SYS:>", 45, acc=log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt")
            return 1

        full_log = ""
        for bin_path in ["/Tests/glibc_compliance_test_dyn", "/Tests/glibc_compliance_test_static"]:
            print(f"\n=== Running {bin_path} ===")
            send_line(p, bin_path)
            out, hit = read_until(p, "[GLIBC-TEST] SUMMARY:", 240)
            full_log += out
            if not hit:
                print(f"\nFAIL: {bin_path} did not print summary")
                return 1
            tail, _ = read_until(p, "1.SYS:>", 30, acc=out[out.rfind("[GLIBC-TEST] SUMMARY:"):])
            full_log += tail
            m = SUMMARY_RE.search(tail)
            if not m:
                print(f"\nFAIL: could not parse summary for {bin_path}: {tail[:200]!r}")
                return 1
            passed, failed = int(m.group(1)), int(m.group(2))
            print(f"\n>>> {bin_path}: {passed} passed, {failed} failed")
            if failed != 0 or passed < 75:
                print(f"FAIL: {bin_path} thresholds not met (need >=75 passed, 0 failed)")
                return 1

        if "[68060 MMU FAULT]" in full_log:
            print("FAIL: detected [68060 MMU FAULT] in serial log!")
            return 1

        send_line(p, "Shutdown")
        p.wait(timeout=20)
        ok_all = True
    finally:
        if p.poll() is None:
            p.kill()
            p.wait(timeout=5)

    if ok_all:
        print("\n=== FULL POSIX & GLIBC 2.39 QEMU SUITE: PASS (0 MMU faults) ===")
        return 0
    return 1

if __name__ == "__main__":
    sys.exit(main())
