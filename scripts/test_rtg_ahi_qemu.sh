#!/usr/bin/env bash
set -euo pipefail

# End-to-end live QEMU verification for RTG (CyberGraphX v41), Picasso96 / PicassoIV,
# and AHI v6.6 (Device + Low-level + FORM AHIM + Intel HDA WAV output).
#
# Usage: ./scripts/test_rtg_ahi_qemu.sh [--png-dir <dir>]

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export REPO_ROOT

python3 - "$@" <<'PY'
import argparse
import math
import os
import select
import shutil
import socket
import struct
import subprocess
import sys
import time
import wave
from PIL import Image

REPO_ROOT = os.environ["REPO_ROOT"]
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
VARS_IMG  = "/tmp/OVMF_VARS_RTG_AHI.fd"
MON_SOCK  = "/tmp/qemu_rtg_ahi_mon.sock"
WAV_PATH  = "/tmp/test_ahi_live.wav"
SNAP_PPM  = "/tmp/rtg_ahi_snap.ppm"
ERR_LOG   = "/tmp/qemu_rtg_ahi_stderr.log"


class QemuMonitor:
    def __init__(self, sock_path):
        self.sock_path = sock_path
        self.s = None

    def __enter__(self):
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        for _ in range(60):
            try:
                self.s.connect(self.sock_path)
                break
            except Exception:
                time.sleep(0.1)
        self.s.settimeout(3.0)
        self._read_until_prompt()
        return self

    def __exit__(self, exc_type, exc, tb):
        if self.s:
            try:
                self.s.close()
            except Exception:
                pass
            self.s = None

    def _read_until_prompt(self, timeout_s=4.0):
        buf = b""
        deadline = time.time() + timeout_s
        while time.time() < deadline:
            try:
                ch = self.s.recv(4096)
                if not ch:
                    break
                buf += ch
                if b"(qemu) " in buf:
                    break
            except socket.timeout:
                break
        return buf.decode(errors="replace")

    def screendump_png(self, png_path):
        self.s.sendall(f"screendump {SNAP_PPM}\n".encode())
        self._read_until_prompt()
        time.sleep(0.25)
        im = Image.open(SNAP_PPM)
        im.save(png_path)
        print(f"[SCREENSHOT] Saved {png_path} ({im.size})")


def read_until(proc, needle, timeout_s=60, acc="", start_idx=0):
    start = time.time()
    while time.time() - start < timeout_s:
        if needle in acc[start_idx:]:
            return acc, True
        r, _, _ = select.select([proc.stdout], [], [], 0.08)
        if r:
            ch = os.read(proc.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            sys.stdout.write(txt)
            sys.stdout.flush()
    return acc, (needle in acc[start_idx:])


def drain_for(proc, dur_s, acc):
    deadline = time.time() + dur_s
    while time.time() < deadline:
        rem = max(0.01, min(0.05, deadline - time.time()))
        r, _, _ = select.select([proc.stdout], [], [], rem)
        if r:
            ch = os.read(proc.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            sys.stdout.write(txt)
            sys.stdout.flush()
    return acc


def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.012)


def main():
    ap = argparse.ArgumentParser(description="Live QEMU verification for RTG, Picasso96/IV, and AHI v6.6")
    ap.add_argument("--png-dir", default="/tmp", help="Directory to save verification screenshots (default: /tmp)")
    args = ap.parse_args()

    os.makedirs(args.png_dir, exist_ok=True)
    shot_rtg = os.path.join(args.png_dir, "rtg_picasso96_workbench.png")
    shot_ahi = os.path.join(args.png_dir, "ahi_prefs_workbench.png")

    for p in (VARS_IMG, WAV_PATH, MON_SOCK, SNAP_PPM, ERR_LOG):
        if os.path.exists(p):
            os.remove(p)
    assert os.path.isfile(USB_IMG), f"Missing USB image: {USB_IMG}"
    shutil.copyfile("/usr/share/OVMF/OVMF_VARS_4M.fd", VARS_IMG)

    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={VARS_IMG}",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-audiodev", f"wav,id=snd0,path={WAV_PATH},out.frequency=48000,out.channels=2,out.format=s16",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=snd0",
        "-serial", "stdio",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-display", "none",
        "-no-reboot",
    ]
    print("[RTG-AHI] Launching QEMU (snapshot=on + Intel HDA WAV capture)...")
    errf = open(ERR_LOG, "w")
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
    log = ""
    try:
        log, ok = read_until(proc, "AmI x64 v0.7 active!", 140, acc=log)
        if not ok:
            errf.flush()
            with open(ERR_LOG) as ef:
                print("[QEMU-STDERR]\n" + ef.read())
        assert ok, "Timed out waiting for Workbench 3.2!"
        log, ok = read_until(proc, "1.SYS:>", 45, acc=log)
        assert ok, "Timed out waiting for 1.SYS:> prompt!"
        log = drain_for(proc, 1.0, log)

        # 1. LoadMonDrvs + ScreenMode LIST
        print("\n--- 1. LoadMonDrvs + ScreenMode LIST ---")
        idx = len(log)
        send_line(proc, "LoadMonDrvs")
        log, ok = read_until(proc, "1.SYS:>", 25, acc=log, start_idx=idx)
        assert ok, "LoadMonDrvs did not return to prompt"

        idx = len(log)
        send_line(proc, "ScreenMode LIST")
        log, ok = read_until(proc, "1.SYS:>", 25, acc=log, start_idx=idx)
        assert ok, "ScreenMode LIST did not return to prompt"
        assert "PicassoIV" in log[idx:], "PicassoIV modes missing from ScreenMode LIST!"

        # 2. ShowConfig INFO (CLI mode while Workbench desktop is active)
        print("\n--- 2. ShowConfig INFO ---")
        idx = len(log)
        send_line(proc, "ShowConfig INFO")
        log, ok = read_until(proc, "1.SYS:>", 25, acc=log, start_idx=idx)
        assert ok, "ShowConfig did not return to prompt"
        sc_out = log[idx:]
        assert "PicassoIV" in sc_out and "2167" in sc_out and "24" in sc_out, "ShowConfig missing PicassoIV (2167/24)!"
        assert "ahi.device v6.6" in sc_out, "ShowConfig missing ahi.device v6.6!"

        # 3. CLI Diagnostics: Picasso96Mode INFO & AHI INFO
        print("\n--- 3. Picasso96Mode INFO & AHI INFO ---")
        idx = len(log)
        send_line(proc, "Picasso96Mode INFO")
        log, ok = read_until(proc, "1.SYS:>", 25, acc=log, start_idx=idx)
        assert ok and "PicassoIV" in log[idx:], "Picasso96Mode INFO failed!"

        idx = len(log)
        send_line(proc, "AHI INFO")
        log, ok = read_until(proc, "1.SYS:>", 25, acc=log, start_idx=idx)
        assert ok and "IntelHDA" in log[idx:], "AHI INFO failed!"

        # 4. NDK Demo 06: CyberGraphX + Picasso96 + PicassoIV
        print("\n--- 4. NDK Demo 06 (RTG + Picasso96) ---")
        idx = len(log)
        send_line(proc, "NDK:Examples/AmigaOS68k/06_rtg_picasso96_demo")
        log, ok = read_until(proc, "1.SYS:>", 40, acc=log, start_idx=idx)
        assert ok, "06_rtg_picasso96_demo did not return to prompt!"
        assert "[NDK-06] RTG + PICASSO96 PASS!" in log[idx:], "06_rtg_picasso96_demo FAILED!"

        # 5. NDK Demo 07: AHI Device + Low-Level + HDA WAV capture
        print("\n--- 5. NDK Demo 07 (AHI Device + Low-Level + HDA WAV) ---")
        idx = len(log)
        send_line(proc, "NDK:Examples/AmigaOS68k/07_ahi_audio_demo")
        log, ok = read_until(proc, "1.SYS:>", 45, acc=log, start_idx=idx)
        assert ok, "07_ahi_audio_demo did not return to prompt!"
        assert "[NDK-07] AHI DEVICE + LOWLEVEL PASS!" in log[idx:], "07_ahi_audio_demo FAILED!"
        log = drain_for(proc, 1.5, log)

        # 6. Screenshot 1: Picasso96Mode prefs + live PIP window
        print("\n--- 6. Capturing rtg_picasso96_workbench.png ---")
        idx = len(log)
        send_line(proc, "Picasso96Mode")
        log, ok = read_until(proc, "1.SYS:>", 25, acc=log, start_idx=idx)
        assert ok, "Picasso96Mode GUI did not return to prompt"
        log = drain_for(proc, 0.8, log)

        idx = len(log)
        send_line(proc, "NDK:Examples/AmigaOS68k/06_rtg_picasso96_demo stay")
        log, ok = read_until(proc, "PIP window left open", 30, acc=log, start_idx=idx)
        assert ok, "06_rtg_picasso96_demo stay did not open PIP window!"
        log = drain_for(proc, 0.8, log)
        with QemuMonitor(MON_SOCK) as mon:
            mon.screendump_png(shot_rtg)

        log, ok = read_until(proc, "1.SYS:>", 25, acc=log, start_idx=idx)
        assert ok, "06_rtg_picasso96_demo stay did not exit cleanly"

        # 7. Screenshot 2: AHI Prefs GUI in foreground
        print("\n--- 7. Capturing ahi_prefs_workbench.png ---")
        idx = len(log)
        send_line(proc, "AHI")
        log, ok = read_until(proc, "1.SYS:>", 25, acc=log, start_idx=idx)
        assert ok, "AHI GUI did not return to prompt"
        log = drain_for(proc, 0.8, log)
        with QemuMonitor(MON_SOCK) as mon:
            mon.screendump_png(shot_ahi)

        send_line(proc, "Shutdown")
        try:
            proc.wait(timeout=20)
        except subprocess.TimeoutExpired:
            proc.kill()

        assert "[68060 MMU FAULT]" not in log, "Unexpected supervisor [68060 MMU FAULT] in serial log!"

        # Verify WAV audio captured by QEMU Intel HDA (after clean shutdown finalizes header)
        assert os.path.isfile(WAV_PATH), f"Missing WAV file: {WAV_PATH}"
        with wave.open(WAV_PATH, "rb") as wf:
            ch = wf.getnchannels()
            sw = wf.getsampwidth()
            rate = wf.getframerate()
            nf = wf.getnframes()
            raw = wf.readframes(nf)
        dur_s = nf / float(rate) if rate else 0.0
        vals = struct.unpack(f"<{nf * ch}h", raw) if nf > 0 else ()
        peak = max((abs(v) for v in vals), default=0)
        rms = math.sqrt(sum(v * v for v in vals) / max(1, len(vals))) if vals else 0.0
        print(f"\n[WAV] {WAV_PATH}: {rate}Hz {ch}ch {sw*8}b, {nf} frames ({dur_s:.3f}s), peak={peak}, rms={rms:.1f}")
        assert dur_s > 0.3, f"AHI WAV duration too short: {dur_s:.3f}s"
        assert peak > 2000, f"AHI WAV peak too low / silent: {peak}"

        print("\n=====================================================================")
        print("  LIVE QEMU RTG + PICASSO96 + PICASSOIV + AHI v6.6 VERIFICATION PASS!")
        print("=====================================================================")
    finally:
        if proc.poll() is None:
            proc.kill()
            try:
                proc.wait(timeout=5)
            except Exception:
                pass
        errf.close()
        for p in (VARS_IMG, MON_SOCK, SNAP_PPM, WAV_PATH, ERR_LOG):
            if os.path.exists(p):
                try:
                    os.remove(p)
                except OSError:
                    pass


if __name__ == "__main__":
    main()
PY
