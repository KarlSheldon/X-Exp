#!/usr/bin/env python3
"""
End-to-end Wave 5 verification of clean-room Borland Pascal 7.0 with Objects (bpc/tpc),
Free Pascal (fpc), Turbo Vision, AmigaOS units, and classic blue GUI + VT100 IDE (bp/fp)
running natively on MC68060 in QEMU Q35 + OVMF.
"""
import argparse
import ctypes
import os
import select
import shutil
import signal
import socket
import subprocess
import sys
import time

from PIL import Image

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
USB_IMG = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
MON_SOCK = "/tmp/qemu_pas_mon.sock"
TEST_IMG = "/tmp/pas_usb_test.img"
VARS_PATH = "/tmp/OVMF_VARS_PAS.fd"


def set_pdeathsig():
    try:
        ctypes.CDLL("libc.so.6").prctl(1, signal.SIGKILL)
    except Exception:
        pass


def read_until(proc, needle, timeout_s=90, acc="", log_buf=None):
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
            if log_buf is not None:
                log_buf.append(txt)
            sys.stdout.write(txt)
            sys.stdout.flush()
    return acc, (needle in acc)


def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.01)


def capture_png(png_dir, name):
    ppm = f"/tmp/{name}.ppm"
    png = os.path.join(png_dir, f"{name}.png")
    if os.path.exists(ppm):
        os.remove(ppm)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        s.settimeout(5.0)
        s.connect(MON_SOCK)
        s.recv(4096)
        s.sendall(f"screendump {ppm}\n".encode())
        deadline = time.time() + 5.0
        while time.time() < deadline:
            if os.path.exists(ppm) and os.path.getsize(ppm) > 10000:
                break
            time.sleep(0.1)
    finally:
        s.close()
    time.sleep(0.25)
    img = Image.open(ppm)
    img.save(png)
    os.remove(ppm)
    print(f"\n[SCREENSHOT] Saved {png} ({img.size[0]}x{img.size[1]})")


def main():
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(128 + signal.SIGTERM))
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    ap.add_argument("--mode", choices=["all", "cli", "gui"], default="all")
    args = ap.parse_args()
    os.makedirs(args.png_dir, exist_ok=True)

    shutil.copy2(USB_IMG, TEST_IMG)
    shutil.copy2("/usr/share/OVMF/OVMF_VARS_4M.fd", VARS_PATH)
    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)

    cmd = [
        "qemu-system-x86_64", "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={VARS_PATH}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={TEST_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    full_log = []
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, preexec_fn=set_pdeathsig)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120, log_buf=full_log)
        if not ok:
            print("FAIL: Workbench did not come online"); return 1
        _, ok = read_until(p, "1.SYS:>", 45, acc=log, log_buf=full_log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt"); return 1

        if args.mode in ("all", "cli"):
            checks = [
                ("bpc --version", "Borland Pascal 7.0"),
                ("fpc --version", "Free Pascal Compiler"),
                ("bpc -Tamiga /usr/share/bp7/examples/hello_bp7.pas -o /tmp/hello_bp7", "AmigaDOS Hunk"),
                ("/tmp/hello_bp7", ("Virtual Area: 42.00", "FPU Sqrt(16)+Cos(0)=5.00", "[BP7-HELLO] ALL CHECKS PASSED!")),
                ("fpc -Tposix /usr/share/bp7/examples/fpc_modern.pas -o /tmp/fpc_modern", "POSIX ELF32"),
                ("/tmp/fpc_modern", "[FPC-MODERN] ALL CHECKS PASSED!"),
                ("fpc -Tamiga /usr/share/bp7/examples/fpc_modern.pas -o /tmp/fpc_modern_hunk", "AmigaDOS Hunk"),
                ("/tmp/fpc_modern_hunk", "[FPC-MODERN] ALL CHECKS PASSED!"),
                ("bpc -Tamiga /usr/share/bp7/examples/tv_demo.pas -o /tmp/tv_demo", "AmigaDOS Hunk"),
                ("/tmp/tv_demo --demo", "[TV-DEMO] ALL CHECKS PASSED!"),
                ("bpc -Tamiga /usr/share/bp7/examples/amiga_native.pas -o /tmp/amiga_native", "AmigaDOS Hunk"),
                ("/tmp/amiga_native", "[AMIGA-NATIVE] ALL CHECKS PASSED!"),
                ("bp --tui --compile /usr/share/bp7/examples/hello_bp7.pas", "[BP-IDE-READY] mode=tui"),
            ]
            for c, must in checks:
                send_line(p, c)
                out, ok = read_until(p, "1.SYS:>", 240, log_buf=full_log)
                reqs = must if isinstance(must, tuple) else (must,)
                for req in reqs:
                    if not ok or req not in out:
                        print(f"\nFAIL: {c!r} missing {req!r}"); return 1

        if args.mode in ("all", "gui"):
            # Launch classic Borland-blue Workbench GUI IDE, compile+run, capture screenshot
            send_line(p, "bp --compile --run --hold-ms 4000 /usr/share/bp7/examples/hello_bp7.pas")
            out, ok = read_until(p, "[BP-IDE-READY] mode=gui", 360, log_buf=full_log)
            if ok:
                idx = out.index("[BP-IDE-READY] mode=gui")
                tail, _ = read_until(p, "\n", 15, acc=out[idx:], log_buf=full_log)
                out = out[:idx] + tail
            if not ok or "rc=0" not in out:
                print(f"\nFAIL: bp GUI IDE did not report rc=0: {out!r}"); return 1
            time.sleep(0.8)
            capture_png(args.png_dir, "bp7_ide_workbench")
            _, ok = read_until(p, "1.SYS:>", 30, log_buf=full_log)
            if not ok:
                print("\nFAIL: bp GUI IDE did not exit after hold-ms"); return 1

        send_line(p, "Shutdown")
        p.wait(timeout=20)
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        for fp in [TEST_IMG, VARS_PATH, MON_SOCK]:
            if os.path.exists(fp):
                os.remove(fp)

    joined = "".join(full_log)
    if "elf2hunk: warning" in joined:
        print("\nFAIL: Detected 'elf2hunk: warning' in guest log!")
        return 1
    if "[68060 MMU FAULT]" in joined:
        print("\nFAIL: Detected [68060 MMU FAULT] in guest log!")
        return 1

    print("\n[PASCAL-QEMU] ALL BP7/FPC/TURBO VISION/AMIGA/IDE CHECKS PASSED (0 MMU faults)!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
