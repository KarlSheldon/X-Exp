#!/usr/bin/env python3
"""AmI x64 MC68060 System, Graphics & Sound Showcase (amiga / amiga_sys / amiga_gfx / amiga_sound)."""

from __future__ import annotations

import sys
import time

if "/usr/lib/python3.12/site-packages" not in sys.path:
    sys.path.append("/usr/lib/python3.12/site-packages")

print("[PY-AMIGA68K] starting...", flush=True)

import amiga
import amiga_gfx as gfx
import amiga_sound as snd
import amiga_sys as asys

print("[PY-AMIGA68K] imports done", flush=True)


def main(hold_ms: int = 2500, verify: bool = False) -> None:
    print(f"=== AmI x64 Python 68060 SDK v{amiga.version} (native={asys.is_native_amiga()}) ===", flush=True)
    if verify:
        assert asys.is_native_amiga(), "Expected native libamiga_bridge.so on MC68060"

    bv = asys.bridge_version()
    cpu = asys.cpu_info()
    mem = asys.mem_info()
    tasks = asys.list_tasks()
    usb = asys.usb_devices()
    net = asys.net_info()
    prn = asys.printer_status()
    scn = asys.scanner_status()
    gpu = gfx.gpu_info()
    mesa = gfx.mesa_info()

    print("Bridge:", bv, flush=True)
    print("CPU   :", cpu, flush=True)
    print("MEM   :", mem, flush=True)
    print("TASKS :", len(tasks), flush=True)
    print("NET   :", net, flush=True)
    print("USB   :", len(usb), "device(s)", flush=True)
    print("PRN   :", prn, flush=True)
    print("SCAN  :", scn, flush=True)
    print("GPU   :", gpu, flush=True)
    print("MESA  :", mesa, flush=True)

    asys.clip_write("AmI68kPy")
    clip_val = asys.clip_read()
    print("CLIP  :", clip_val, flush=True)

    if verify:
        assert bv.startswith("1.0.0"), f"Unexpected bridge version: {bv}"
        assert mem["exec_free_bytes"] > 0, "Exec free bytes must be > 0"
        assert len(tasks) >= 1, "Expected >= 1 task"
        assert len(usb) >= 1, "Expected >= 1 USB device"
        assert net["link_up"] is True, "Expected network link up"
        assert clip_val == "AmI68kPy", f"Clipboard mismatch: {clip_val!r}"
        assert mesa["native"] is True, "Expected native Mesa register read"

    # Exercise Z-order Screen, Sprite, and BOB APIs
    with gfx.Screen("PyTestScr", 320, 200, 32) as scr:
        with gfx.Sprite(16, 16, 32, screen=scr.handle) as spr:
            spr.move(20, 30)
            spr.show(True)
        with gfx.Bob(24, 24, screen=scr.handle) as bob:
            bob.update(40, 50)

    # Play classic Amiga Boing + chord + MIDI chime + exercise PaulaMixer
    midi_ok = snd.midi_online()
    print("MIDI  :", "online" if midi_ok else "offline", flush=True)
    n_beep = snd.play_beep(880, 25 if verify else 40)
    n_boing = snd.play_boing(40 if verify else 80)
    n_chord = snd.play_chord([snd.note_to_freq(60), snd.note_to_freq(64), snd.note_to_freq(67)], 40 if verify else 80)
    rc_midi = snd.midi_note(60, 96, 0)
    mx = snd.PaulaMixer()
    mx.set_channel(0, snd.synth_wave(220.0, 15 if verify else 25, "square"))
    mx.set_channel(1, snd.synth_wave(330.0, 15 if verify else 25, "triangle"))
    mixed = mx.mix()
    print(f"AUDIO : beep={n_beep} boing={n_boing} chord={n_chord} midi_rc={rc_midi} mixed={len(mixed)}", flush=True)

    if verify:
        assert midi_ok is True, "Expected MIDI online"
        assert n_beep > 0 and n_boing > 0 and n_chord > 0, "Expected audio bytes played"
        assert rc_midi == 0, f"Expected midi_note rc==0, got {rc_midi}"
        assert len(mixed) > 0, "Expected non-empty PaulaMixer output"

    # Open a native Workbench window and draw a crisp 68060 status & Boing graphic
    w, h = 480, 280
    cv = gfx.Canvas(w, h)
    cv.draw_gradient(gfx.rgb(18, 32, 72), gfx.rgb(8, 12, 28))
    cv.draw_rect(8, 8, w - 16, h - 16, gfx.rgb(90, 160, 240))
    cv.fill_circle(390, 125, 52, gfx.rgb(214, 52, 42))
    cv.draw_circle(390, 125, 52, gfx.rgb(255, 220, 200))
    cv.fill_circle(374, 108, 12, gfx.rgb(255, 160, 140))

    cv.draw_text(24, 28, "AmI x64 Python 68060 SDK", gfx.rgb(255, 210, 80), scale=2)
    cv.draw_text(24, 62, f"Bridge : {bv}  native={asys.is_native_amiga()}", gfx.rgb(220, 235, 255))
    cv.draw_text(24, 82, f"CPU    : {cpu['name']}", gfx.rgb(180, 225, 255))
    cv.draw_text(24, 102, f"Exec   : {mem['exec_free_bytes'] // 1024}K free / {mem['exec_fast_bytes'] // 1024}K fast", gfx.rgb(180, 225, 255))
    cv.draw_text(24, 122, f"HighMem: {mem['hmem_free_mib']}/{mem['hmem_total_mib']} MiB", gfx.rgb(180, 225, 255))
    cv.draw_text(24, 142, f"Tasks  : {len(tasks)}  USB: {len(usb)}", gfx.rgb(180, 225, 255))
    cv.draw_text(24, 162, f"GPU    : {gpu['name'][:32]}", gfx.rgb(150, 240, 180))
    cv.draw_text(24, 182, f"MIDI   : {'ONLINE' if midi_ok else 'OFFLINE'} (AHI S16LE 22050Hz)", gfx.rgb(255, 190, 120))
    cv.draw_line(24, 206, w - 24, 206, gfx.rgb(70, 120, 200))
    cv.draw_text(24, 220, "Wheels: amiga_sys | amiga_gfx | amiga_sound", gfx.rgb(130, 180, 240))

    with gfx.Window("AmI x64 Python 68060 Demo", w, h, x=140, y=100) as win:
        win.blit(cv)
        deadline = time.monotonic() + (hold_ms / 1000.0)
        print("[PY-AMIGA68K-READY]", flush=True)
        while time.monotonic() < deadline:
            ev = win.poll_event(50)
            if ev and ev["type"] == gfx.EV_CLOSE:
                break

    if verify:
        print("ALL_PY_68060_OK", flush=True)


if __name__ == "__main__":
    main(verify=("--verify" in sys.argv))
