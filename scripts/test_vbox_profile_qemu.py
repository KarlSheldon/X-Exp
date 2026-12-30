#!/usr/bin/env python3
"""
Wave F VirtualBox-profile QEMU boot check:
  -machine pc -cpu max -m 6144M -vga vmware + OVMF + USB disk image
Verifies AmI x64 v0.7 boots cleanly with >4 GiB RAM & VMware/VBox SVGA, MMU_FAULTS=0.
"""
import os
import select
import socket
import shutil
import subprocess
import sys
import time
from PIL import Image

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IMG = os.path.join(REPO_ROOT, "build/linux-full/AmigaOS68k-AmigaDOS-USB.img")
PNG = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d/"
    "vbox_profile_verify.png"
)
VARS = "/tmp/OVMF_VARS_vboxprof.fd"
MON = "/tmp/qemu_vboxprof_mon.sock"


def main():
    if os.path.exists(MON):
        os.remove(MON)
    shutil.copy2("/usr/share/OVMF/OVMF_VARS_4M.fd", VARS)
    cmd = [
        "qemu-system-x86_64",
        "-machine", "pc",
        "-cpu", "max",
        "-m", "6144M",
        "-smp", "2",
        "-vga", "vmware",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={VARS}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-monitor", f"unix:{MON},server,nowait",
        "-serial", "stdio",
        "-display", "none",
        "-no-reboot",
    ]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    acc = ""
    start = time.time()
    ok = False
    try:
        while time.time() - start < 180:
            if "AmI x64 v0.7 active!" in acc and "1.SYS:>" in acc:
                ok = True
                break
            r, _, _ = select.select([p.stdout], [], [], 0.25)
            if r:
                ch = os.read(p.stdout.fileno(), 4096)
                if not ch:
                    break
                txt = ch.decode(errors="replace")
                acc += txt
                sys.stdout.write(txt)
                sys.stdout.flush()
        time.sleep(1.5)
        # Take screendump
        ppm = "/tmp/vbox_profile_verify.ppm"
        if os.path.exists(ppm):
            os.remove(ppm)
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            s.settimeout(5.0)
            s.connect(MON)
            s.recv(4096)
            s.sendall(f"screendump {ppm}\n".encode())
            dl = time.time() + 5.0
            while time.time() < dl:
                if os.path.exists(ppm) and os.path.getsize(ppm) > 10000:
                    break
                time.sleep(0.1)
        finally:
            s.close()
        if os.path.exists(ppm):
            Image.open(ppm).save(PNG)
            print(f"[SCREENSHOT] Saved {PNG}")
        mmu = acc.count("MMU fault") + acc.count("[MMU-FAULT]")
        print(f"\n[vbox_profile] boot_ok={ok} MMU_FAULTS={mmu}")
        return 0 if (ok and mmu == 0) else 1
    finally:
        p.terminate()
        try:
            p.wait(timeout=5)
        except Exception:
            p.kill()


if __name__ == "__main__":
    sys.exit(main())
