#!/usr/bin/env python3
"""Host unit test suite for AmI x64 Python 3.12 Amiga 68060 wheels."""

from __future__ import annotations

import base64
import hashlib
import shutil
import subprocess
import sys
import tempfile
import wave
import zipfile
from pathlib import Path


def verify_wheel_records(whl: Path) -> None:
    with zipfile.ZipFile(whl, "r") as zf:
        names = set(zf.namelist())
        rec_name = next(n for n in names if n.endswith(".dist-info/RECORD"))
        meta_name = next(n for n in names if n.endswith(".dist-info/METADATA"))
        assert meta_name in names
        for line in zf.read(rec_name).decode("utf-8").splitlines():
            path, digest, length = line.split(",")
            if path == rec_name:
                assert digest == "" and length == ""
                continue
            data = zf.read(path)
            assert int(length) == len(data), f"Length mismatch for {path}"
            expected = "sha256=" + base64.urlsafe_b64encode(hashlib.sha256(data).digest()).rstrip(b"=").decode("ascii")
            assert digest == expected, f"Hash mismatch for {path}"


def main() -> int:
    repo = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
    builder = repo / "python" / "amiga_wheels" / "build_wheels.py"
    assert builder.is_file(), f"Missing {builder}"

    tmp = Path(tempfile.mkdtemp(prefix="amiga_whl_test_"))
    try:
        wh = tmp / "wheelhouse"
        sp = tmp / "site-packages"
        subprocess.check_call([
            sys.executable, str(builder),
            "--wheelhouse", str(wh),
            "--site-packages", str(sp),
            "--install-arexx",
        ])

        expected_whls = [
            "amiga_sys-1.0.0-py3-none-any.whl",
            "amiga_gfx-1.0.0-py3-none-any.whl",
            "amiga_sound-1.0.0-py3-none-any.whl",
            "amiga-1.0.0-py3-none-any.whl",
        ]
        for wname in expected_whls:
            wp = wh / wname
            assert wp.is_file(), f"Missing wheel {wp}"
            verify_wheel_records(wp)

        manifest = (wh / "MANIFEST.txt").read_text(encoding="utf-8")
        for wname in expected_whls:
            assert wname in manifest

        sys.path.insert(0, str(sp))
        import amiga
        import amiga_gfx as gfx
        import amiga_sound as snd
        import amiga_sys as asys
        import arexx

        assert amiga.version == "1.0.0"
        assert "RUSTIDE" in arexx.KNOWN_PORTS

        # amiga_sys checks
        assert asys.bridge_version().startswith("1.0.0")
        assert asys.cpu_info()["profile"] == 5
        assert asys.mem_info()["exec_free_bytes"] > 0
        assert len(asys.list_tasks()) >= 1
        assert asys.net_info()["link_up"] is True
        assert len(asys.usb_devices()) >= 1
        assert asys.printer_status()["online"] is True
        assert asys.scanner_status()["dpi"] > 0
        asys.clip_write("Amiga 68060 Clipboard Test")
        assert asys.clip_read() == "Amiga 68060 Clipboard Test"
        assert asys.clip_history_count() >= 1
        asys.clip_clear()
        assert asys.clip_read() == ""
        with asys.RexxPort("PYTEST") as rp:
            assert rp.name == "PYTEST.1"

        # amiga_gfx checks
        cv = gfx.Canvas(128, 64, bg=gfx.rgb(10, 20, 30))
        assert cv.get_pixel(0, 0) == gfx.rgb(10, 20, 30)
        cv.fill_rect(10, 10, 20, 15, gfx.rgb(255, 0, 0))
        assert cv.get_pixel(15, 15) == gfx.rgb(255, 0, 0)
        cv.draw_line(0, 0, 127, 63, gfx.rgb(0, 255, 0))
        cv.fill_circle(64, 32, 12, gfx.rgb(0, 128, 255))
        cv.draw_circle(64, 32, 14, gfx.rgb(255, 255, 255))
        cv.draw_text(4, 4, "AmI x64!", gfx.rgb(255, 255, 0))
        cv.draw_gradient(gfx.rgb(0, 0, 0), gfx.rgb(255, 255, 255))
        assert cv.get_pixel(0, 63) == gfx.rgb(255, 255, 255)
        with gfx.Window("Test", 128, 64) as win:
            win.blit(cv)
            win.set_title("Test2")
        with gfx.Screen("TestScr", 320, 200) as scr:
            assert len(gfx.query_screens()) >= 1
            with gfx.Sprite(16, 16, screen=scr.handle) as spr:
                spr.move(20, 30)
                spr.show(True)
            with gfx.Bob(24, 24, screen=scr.handle) as bob:
                bob.update(40, 50)
        assert "name" in gfx.gpu_info()
        assert "caps" in gfx.mesa_info()

        # amiga_sound checks
        assert abs(snd.note_to_freq(69) - 440.0) < 0.01
        assert snd.midi_online() is True
        for wf in ("sine", "square", "triangle", "saw", "noise"):
            pcm = snd.synth_wave(440.0, 20, waveform=wf)
            assert len(pcm) > 0 and len(pcm) % 4 == 0
        assert snd.play_beep(880.0, 25) > 0
        assert snd.play_boing(40) > 0
        assert snd.play_chord([261.63, 329.63, 392.0], 25) > 0
        assert snd.play_melody([(60, 0.25), (None, 0.1), (64, 0.25)], tempo_bpm=180) > 0
        assert snd.midi_note(60, 100, 0) == 0
        assert len(snd.capture_pcm(256)) == 256

        # PaulaMixer + play_wav
        mx = snd.PaulaMixer()
        mx.set_channel(0, snd.synth_wave(220.0, 20, "square"))
        mx.set_channel(1, snd.synth_wave(330.0, 20, "triangle"))
        assert len(mx.mix()) > 0
        wav_path = tmp / "test.wav"
        with wave.open(str(wav_path), "wb") as wf_out:
            wf_out.setnchannels(1)
            wf_out.setsampwidth(2)
            wf_out.setframerate(22050)
            wf_out.writeframes(b"\x00\x00" * 200)
        assert snd.play_wav(str(wav_path)) == 200 * 4

        print("PASS: amiga_py_wheels_suite (4 PEP-427 wheels, amiga_sys, amiga_gfx, amiga_sound, arexx)")
        return 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
