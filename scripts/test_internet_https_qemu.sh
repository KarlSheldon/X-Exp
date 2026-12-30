#!/usr/bin/env python3
"""
Live internet HTTPS verification in QEMU Q35 + OVMF with STRICT TLS certificate
chain verification (NO -k, NO --insecure) using /etc/ssl/certs/ca-certificates.crt.

Verifies:
  1. NSLookup example.com -> valid IPv4 address
  2. /usr/bin/curl -sS --max-time 180 -I https://example.com -> HTTP 200 (strict TLS)
  3. AmigaWeb --open-devtools --devtools-network --url https://example.com ->
     tab='Example Domain', status=200, tls=1, screenshot amigaweb_live_https.png
  4. /usr/bin/curl -sS --max-time 180 -I https://www.google.com -> HTTP 200 (strict TLS, Google GTS CA)
  5. Clean Shutdown, 0 [68060 MMU FAULT]
"""
import argparse
import ctypes
import os
import re
import select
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
MON_SOCK = "/tmp/qemu_inet_mon.sock"


def set_pdeathsig():
    try:
        ctypes.CDLL("libc.so.6").prctl(1, signal.SIGKILL)
    except Exception:
        pass


def read_until(proc, needle, timeout_s=60, acc="", log_buf=None):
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
    args = ap.parse_args()
    os.makedirs(args.png_dir, exist_ok=True)

    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    vars_path = "/tmp/OVMF_VARS_INET.fd"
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
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    full_log = []
    p = subprocess.Popen(
        cmd,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        preexec_fn=set_pdeathsig,
    )
    try:
        t0 = time.time()
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120, log_buf=full_log)
        if not ok:
            print("FAIL: Workbench 3.2 did not come online")
            return 1
        _, ok = read_until(p, "1.SYS:>", 45, acc=log, log_buf=full_log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt")
            return 1
        print(f"\n[TIMING] Boot completed in {time.time() - t0:.1f}s")

        # 1. DNS lookup for live domain
        ts = time.time()
        send_line(p, "NSLookup example.com")
        out_dns, hit = read_until(p, "1.SYS:>", 30, log_buf=full_log)
        print(f"\n[TIMING] NSLookup example.com: {time.time() - ts:.1f}s")
        if not hit or "cannot resolve" in out_dns or "Name:" not in out_dns:
            print(f"FAIL: NSLookup example.com failed: {out_dns!r}")
            return 1
        if not re.search(r"Address:\s+\d+\.\d+\.\d+\.\d+", out_dns):
            print(f"FAIL: NSLookup example.com missing IPv4 Address: {out_dns!r}")
            return 1

        # 2. Strict TLS curl https://example.com (NO -k!; HTTP/1.1 fallback if Cloudflare edge drops HTTP/2)
        ts = time.time()
        send_line(p, "/usr/bin/curl -sS --retry 2 --retry-all-errors --retry-delay 1 --max-time 180 -I https://example.com")
        out_ex, hit = read_until(p, "1.SYS:>", 260, log_buf=full_log)
        if hit and not re.search(r"HTTP/(?:1\.1|2)\s+200", out_ex) and any(c in out_ex for c in ("curl: (16)", "curl: (35)", "curl: (52)", "curl: (55)", "curl: (56)")):
            print("\n[RETRY] curl hit transient TLS/HTTP2 error; retrying with strict TLS --http1.1...")
            send_line(p, "/usr/bin/curl --http1.1 -sS --retry 2 --retry-all-errors --retry-delay 1 --max-time 180 -I https://example.com")
            out_ex, hit = read_until(p, "1.SYS:>", 260, log_buf=full_log)
        print(f"\n[TIMING] curl https://example.com: {time.time() - ts:.1f}s")
        if not hit or not re.search(r"HTTP/(?:1\.1|2)\s+200", out_ex):
            print(f"FAIL: strict curl https://example.com did not return 200: {out_ex!r}")
            return 1

        # 3. Strict TLS AmigaWeb https://example.com + DevTools Network screenshot (NO --insecure!)
        ts = time.time()
        send_line(p, "AmigaWeb --open-devtools --devtools-network --url https://example.com --hold-ms 6000")
        out_aw, hit = read_until(p, "[AMIGAWEB-READY]", 240, log_buf=full_log)
        print(f"\n[TIMING] AmigaWeb https://example.com: {time.time() - ts:.1f}s")
        if not hit:
            print(f"FAIL: AmigaWeb did not print [AMIGAWEB-READY]: {out_aw!r}")
            return 1
        tail_aw, hit_tail = read_until(p, "\n", 10, log_buf=full_log)
        ready_line = out_aw[out_aw.rfind("[AMIGAWEB-READY]"):] + tail_aw
        if "TypeError" in (out_aw + tail_aw) or "[AW-CON E]" in (out_aw + tail_aw):
            print(f"FAIL: AmigaWeb logged JS console error on example.com: {(out_aw + tail_aw)!r}")
            return 1
        for must in ["tab='Example Domain'", "status=200", "tls=1"]:
            if must not in ready_line:
                print(f"FAIL: AmigaWeb ready line missing {must!r}: {ready_line!r}")
                return 1
        time.sleep(0.8)
        capture_png(args.png_dir, "amigaweb_live_https")
        _, ok = read_until(p, "1.SYS:>", 30, log_buf=full_log)
        if not ok:
            print("FAIL: AmigaWeb did not exit cleanly back to prompt")
            return 1

        # 4. Strict TLS curl https://www.google.com (Google GTS root CA verification for Wave 4!)
        ts = time.time()
        send_line(p, "/usr/bin/curl -sS --retry 2 --retry-all-errors --retry-delay 1 --max-time 180 -I https://www.google.com")
        out_gg, hit = read_until(p, "1.SYS:>", 260, log_buf=full_log)
        if hit and not re.search(r"HTTP/(?:1\.1|2)\s+200", out_gg) and any(c in out_gg for c in ("curl: (16)", "curl: (35)", "curl: (52)", "curl: (55)", "curl: (56)")):
            print("\n[RETRY] curl hit transient TLS/HTTP2 error; retrying with strict TLS --http1.1...")
            send_line(p, "/usr/bin/curl --http1.1 -sS --retry 2 --retry-all-errors --retry-delay 1 --max-time 180 -I https://www.google.com")
            out_gg, hit = read_until(p, "1.SYS:>", 260, log_buf=full_log)
        print(f"\n[TIMING] curl https://www.google.com: {time.time() - ts:.1f}s")
        if not hit or not re.search(r"HTTP/(?:1\.1|2)\s+200", out_gg):
            print(f"FAIL: strict curl https://www.google.com did not return 200: {out_gg!r}")
            return 1

        send_line(p, "Shutdown")
        p.wait(timeout=20)
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        for fp in [vars_path, MON_SOCK]:
            try:
                if os.path.exists(fp):
                    os.remove(fp)
            except OSError:
                pass

    joined = "".join(full_log)
    faults = joined.count("[68060 MMU FAULT]")
    if faults != 0:
        print(f"FAIL: detected {faults} [68060 MMU FAULT] occurrences!")
        return 1
    print("\n[INTERNET-HTTPS-QEMU] ALL STRICT TLS CHECKS PASSED (0 MMU faults)!")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
