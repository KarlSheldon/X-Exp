#!/usr/bin/env python3
"""
Generic QEMU Q35 + OVMF command runner for the AmigaOS68k USB image.

Boots the image (snapshot mode), waits for the AmigaDOS prompt, sends each
command and checks expected tokens, optionally takes screenshots.  Shared by
test_mui_qemu.sh / test_highmem_qemu.sh and handy for manual smoke checks:

  python3 scripts/qemu_cmd_runner.py --mem 8G "HIGHMEM INFO" "Avail"
  (each command may be suffixed with '=>tok1|tok2' expected tokens and
   '@png_name' to capture a screenshot after the command)
"""
import argparse
import os
import select
import socket
import subprocess
import sys
import time

try:
    from PIL import Image
except ImportError:  # screenshots optional
    Image = None

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
USB_IMG = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
PROMPT = "1.SYS:>"
WB_BANNER = "AmI x64 v0.7 active!"


class QemuSession:
    def __init__(self, mem="1024M", tag="runner", smp=2, extra=None, echo=True):
        self.mon = f"/tmp/qemu_{tag}_mon.sock"
        self.vars = f"/tmp/OVMF_VARS_{tag}.fd"
        self.log = []
        self.echo = echo
        if os.path.exists(self.mon):
            os.remove(self.mon)
        subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", self.vars])
        cmd = [
            "qemu-system-x86_64",
            "-machine", "q35", "-m", mem, "-smp", str(smp),
            "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
            "-drive", f"if=pflash,format=raw,file={self.vars}",
            "-device", "qemu-xhci,id=xhci",
            "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
            "-device", "usb-storage,bus=xhci.0,drive=usb0",
            "-netdev", "user,id=net0",
            "-device", "e1000e,netdev=net0",
            "-monitor", f"unix:{self.mon},server,nowait",
            "-serial", "stdio", "-display", "none", "-no-reboot",
        ] + (extra or [])
        self.p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL)

    def read_until(self, needle, timeout_s=60):
        acc = ""
        start = time.time()
        while time.time() - start < timeout_s:
            if needle in acc:
                return acc, True
            r, _, _ = select.select([self.p.stdout], [], [], 0.2)
            if r:
                ch = os.read(self.p.stdout.fileno(), 4096)
                if not ch:
                    break
                txt = ch.decode(errors="replace")
                acc += txt
                self.log.append(txt)
                if self.echo:
                    sys.stdout.write(txt)
                    sys.stdout.flush()
        return acc, (needle in acc)

    def boot(self, timeout_s=150):
        out, ok = self.read_until(WB_BANNER, timeout_s)
        if not ok:
            return out, False
        out2, ok = self.read_until(PROMPT, 60)
        return out + out2, ok

    def send(self, line):
        for c in (line + "\n"):
            self.p.stdin.write(c.encode())
            self.p.stdin.flush()
            time.sleep(0.01)

    def run(self, line, expects=(), timeout_s=30):
        self.send(line)
        out, hit = self.read_until(PROMPT, timeout_s)
        if not hit:
            return False, f"timeout waiting for prompt after '{line}'", out
        for exp in expects:
            if exp not in out:
                return False, f"'{line}' missing expected token '{exp}'", out
        return True, "", out

    def screenshot(self, png_dir, name):
        if Image is None:
            return None
        os.makedirs(png_dir, exist_ok=True)
        ppm = f"/tmp/{name}.ppm"
        png = os.path.join(png_dir, f"{name}.png")
        if os.path.exists(ppm):
            os.remove(ppm)
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            s.settimeout(5.0)
            s.connect(self.mon)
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
        return png

    def mmu_faults(self):
        return "".join(self.log).count("[68060 MMU FAULT]")

    def close(self):
        try:
            self.p.terminate()
            self.p.wait(timeout=5)
        except Exception:
            self.p.kill()
        for f in (self.mon, self.vars):
            if os.path.exists(f):
                os.remove(f)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--mem", default="1024M")
    ap.add_argument("--png-dir", default="/tmp/qemu_runner_pngs")
    ap.add_argument("--quiet", action="store_true")
    ap.add_argument("commands", nargs="*")
    a = ap.parse_args()
    q = QemuSession(mem=a.mem, tag="runner", echo=not a.quiet)
    rc = 0
    try:
        out, ok = q.boot()
        if not ok:
            print("FAIL: boot did not reach the AmigaDOS prompt")
            print("----- last console output -----")
            print("".join(q.log)[-4000:])
            sys.exit(1)
        for spec in a.commands:
            png = None
            if "@" in spec:
                spec, png = spec.rsplit("@", 1)
            exp = []
            if "=>" in spec:
                spec, e = spec.split("=>", 1)
                exp = [t for t in e.split("|") if t]
            ok, why, _ = q.run(spec.strip(), exp, 60)
            if png:
                time.sleep(1.0)
                q.screenshot(a.png_dir, png)
            if not ok:
                print(f"FAIL: {why}")
                print("----- last console output -----")
                print("".join(q.log)[-3000:])
                rc = 1
                break
        print(f"\n[SUMMARY] MMU faults={q.mmu_faults()} rc={rc}")
        if q.mmu_faults():
            rc = 1
    finally:
        q.close()
    sys.exit(rc)


if __name__ == "__main__":
    main()
