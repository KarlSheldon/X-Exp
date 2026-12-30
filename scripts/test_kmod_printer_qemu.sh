#!/usr/bin/env python3
r"""
Live QEMU Q35 + OVMF verification for:
  - All 4 loadable ELF64 .kmod expansion drivers loaded via UEFI \boot\kmods\
  - [KMOD-GFX] RTG accelerated framebuffer ops online
  - [KMOD-AC97] standby beside Intel HDA
  - [PRN-KMOD] 64 KiB printer spooler online (v1.1 PDF + ESC/P2 + PS)
  - Default Graphics PDF 1.4 printer driver & PrinterPrefs CLI/GUI persistence
  - Interactive PDF Print Preview for colour, mono, and calibration test page
  - Legacy ESC/P2 fallback still works
  - Live QEMU screendump PNG captures saved into the artifact directory
"""
import os
import select
import socket
import subprocess
import sys
import time

from PIL import Image

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
MON_SOCK = "/tmp/qemu_prn_mon.sock"
ART_DIR = "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"


def read_until(proc, needle, timeout_s=90, acc=""):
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


def capture_png(name):
    ppm = f"/tmp/{name}.ppm"
    png = os.path.join(ART_DIR, f"{name}.png")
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
    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    vars_path = os.path.join(BUILD_DIR, "OVMF_VARS_KMOD_PRN.fd")
    subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", vars_path])
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={vars_path}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-audiodev", "none,id=snd0", "-device", "ich9-intel-hda", "-device", "hda-duplex,audiodev=snd0",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120)
        if not ok:
            print("FAIL: Workbench 3.2 did not boot")
            sys.exit(1)
        for tok in ("sample_drv.kmod", "gfx_rtg.kmod", "gpu_intel.kmod", "gpu_amd.kmod", "gpu_nvidia.kmod",
                    "audio_ac97.kmod", "printer_spool.kmod",
                    "[KMOD-GFX]", "[KMOD-AC97]", "[PRN-KMOD]", "KMods=7"):
            if tok not in log:
                print(f"FAIL: missing boot token '{tok}'")
                sys.exit(1)
        _, ok = read_until(p, "1.SYS:>", 45, acc=log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt")
            sys.exit(1)

        steps = [
            ("KModCtl LIST", "printer_spool.kmod", None),
            ("InitPrinter", "ONLINE", None),
            ("PrinterPrefs SHOW", "PDF", None),
            ("PrinterPrefs COLOR MONO PAPER LETTER MARGIN 54 SAVE", "saved ENVARC:Sys/printer.prefs", None),
            ("PrinterPrefs SHOW", "US Letter", None),
            ("PrinterPrefs RESET SAVE", "saved ENVARC:Sys/printer.prefs", None),
            ("PrinterPrefs", "=== Printer Preferences", "printer_prefs_gui"),
            ("PrinterPrefs TESTPAGE", "output.pdf", "pdf_preview_testpage"),
            ("PrintFiles SYS:Samples/boing.ilbm TO /tmp/PrintSpool/boing_colour.pdf", "boing_colour.pdf", "pdf_preview_colour"),
            ("PrintFiles SYS:Samples/boing.ilbm TO /tmp/PrintSpool/boing_mono.pdf MONO", "boing_mono.pdf", "pdf_preview_mono"),
            ("PrintFiles SYS:Samples/mono_1bit.ilbm TO /tmp/PrintSpool/mono_1bit.pdf NOPREVIEW", "mono_1bit.pdf", None),
            ("PrintFiles SYS:Samples/readme.txt TO /tmp/PrintSpool/readme.pdf NOPREVIEW", "readme.pdf", None),
            ("GraphicDump TO /tmp/PrintSpool/screen_dump.pdf NOPREVIEW", "GraphicDump: [PDF Colour RGB24]", None),
            ("GraphicDump TO /tmp/PrintSpool/screen_bw.pdf BW NOPREVIEW", "GraphicDump: [PDF Mono 1-bit]", None),
            ("PrintFiles SYS:Samples/readme.txt DRIVER ESCP2", "escp", None),
            ("Dir /tmp/PrintSpool", "screen_bw.pdf", None),
        ]
        for c, expect, shot in steps:
            send_line(p, c)
            out, hit = read_until(p, expect, 60)
            if not hit:
                print(f"FAIL: '{c}' missing '{expect}'")
                sys.exit(1)
            if "1.SYS:>" not in out:
                read_until(p, "1.SYS:>", 30)
            if shot:
                time.sleep(0.9)
                capture_png(shot)

        send_line(p, "Shutdown")
        p.wait(timeout=20)
        print("\n=====================================================================")
        print("  PRINTER PDF + PREFS + PREVIEW QEMU TEST PASSED!")
        print("=====================================================================")
    finally:
        if p.poll() is None:
            p.kill()
        if os.path.exists(MON_SOCK):
            os.remove(MON_SOCK)


if __name__ == "__main__":
    main()
