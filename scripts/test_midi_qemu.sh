#!/usr/bin/env python3
"""
Live QEMU Q35 + OVMF verification for clean-room USB-MIDI 1.0, midi.device v40.1,
camd.library v40.1, MIDI DataType (SMF/RMID), MultiView MIDI Out, MidiPrefs GUI,
and NDK example 08_midi_camd_demo (Hunk binary calling real CAMD & midi.device LVOs).
"""
import argparse
import os
import select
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
MON_SOCK = "/tmp/qemu_midi_mon.sock"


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
    os.makedirs(png_dir, exist_ok=True)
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
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()

    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    vars_path = "/tmp/OVMF_VARS_MIDI.fd"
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
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120, log_buf=full_log)
        if not ok:
            print("FAIL: Workbench 3.2 did not come online")
            sys.exit(1)
        _, ok = read_until(p, "1.SYS:>", 45, acc=log, log_buf=full_log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt")
            sys.exit(1)

        cmds = [
            ("AddDataTypes LIST", ["midi", "Standard MIDI"], 25),
            ("Dir SYS:Devs/MIDI", ["usbmidi"], 20),
            ("MidiCtl STATUS", ["present=1", "Virtual-USB-MIDI"], 20),
            ("MidiCtl RESET", ["reset"], 20),
            ("MidiCtl THRU ON", ["THRU=ON"], 20),
            ("MidiCtl INJECT 0x90 64 100", ["0x09904064"], 20),
            ("MidiCtl CAPTURE", ["0x09904064"], 20),
            ("MidiCtl SYSEX", ["SysEx"], 20),
            ("MidiPlay SYS:Samples/demo_song.mid BOTH", ["120 BPM", "usb_pkts="], 30),
            ("SYS:NDK/Examples/AmigaOS68k/08_midi_camd_demo", ["[NDK-08] MIDI CAMD + DEVICE PASS!"], 30),
            ("DTInfo SYS:Samples/demo_song.mid", ["midi", "MIDI"], 20),
        ]
        for line, expects, tmo in cmds:
            send_line(p, line)
            out, hit = read_until(p, "1.SYS:>", tmo, log_buf=full_log)
            if not hit:
                print(f"FAIL: timeout waiting for prompt after '{line}'")
                sys.exit(1)
            for exp in expects:
                if exp not in out:
                    print(f"FAIL: '{line}' missing expected token '{exp}' (got: {out!r})")
                    sys.exit(1)

        # Open MultiView on demo_song.mid and capture midi_multiview.png
        send_line(p, "MultiView SYS:Samples/demo_song.mid")
        _, hit = read_until(p, "1.SYS:>", 25, log_buf=full_log)
        if not hit:
            print("FAIL: timeout after MultiView demo_song.mid")
            sys.exit(1)
        time.sleep(1.0)
        capture_png(args.png_dir, "midi_multiview")

        # Open MidiPrefs GUI and capture midi_prefs.png
        send_line(p, "MidiPrefs")
        _, hit = read_until(p, "1.SYS:>", 25, log_buf=full_log)
        if not hit:
            print("FAIL: timeout after MidiPrefs")
            sys.exit(1)
        time.sleep(1.0)
        capture_png(args.png_dir, "midi_prefs")

        joined = "".join(full_log)
        faults = joined.count("[68060 MMU FAULT]")
        print(f"\n[SUMMARY] QEMU MIDI test finished. MMU faults={faults}")
        if faults != 0:
            print("FAIL: unexpected MMU faults detected")
            sys.exit(1)
        print("[PASS] ALL WAVE 2 MIDI QEMU CHECKS PASSED!")
    finally:
        try:
            p.terminate()
            p.wait(timeout=5)
        except Exception:
            p.kill()
        if os.path.exists(MON_SOCK):
            os.remove(MON_SOCK)


if __name__ == "__main__":
    main()
