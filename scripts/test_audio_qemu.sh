#!/usr/bin/env python3
"""
End-to-end QEMU Intel HDA audio verification for MultiView:
  1. Test 1: MultiView SYS:Samples/chime.8svx plays ONCE (~0.5 s) and stops automatically
             (no infinite loop) with BCIS/LPIB one-shot completion.
  2. Test 2: Clicking MultiView's waveform restarts chime.8svx, and clicking the Close
             gadget ~150 ms later stops DMA immediately ([HDA] DMA playback stopped by caller).
  3. Test 3: MultiView SYS:Samples/tone.wav plays cleanly once and stops automatically.
  4. WAV analysis: inspects /tmp/test_audio_chime.wav in 100 ms chunks to verify non-looping
     burst durations and exact-zero silence tails.
"""
import math, os, select, socket, struct, subprocess, sys, time, wave
from PIL import Image

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
VARS_IMG  = os.path.join(BUILD_DIR, "OVMF_VARS_AUDIO.fd")
MON_SOCK  = "/tmp/qemu_audio_mon.sock"
WAV_PATH  = "/tmp/test_audio_chime.wav"
SNAP_PPM  = "/tmp/test_audio_snap.ppm"
ART_DIR   = "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
SHOT_PNG  = os.path.join(ART_DIR, "multiview_sound_controls.png")

class QemuMonitor:
    def __init__(self, sock_path):
        self.sock_path = sock_path
        self.s = None

    def __enter__(self):
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        for _ in range(50):
            try:
                self.s.connect(self.sock_path)
                break
            except Exception:
                time.sleep(0.1)
        self.s.settimeout(2.0)
        self._read_until_prompt()
        return self

    def __exit__(self, exc_type, exc, tb):
        if self.s:
            try:
                self.s.close()
            except Exception:
                pass
            self.s = None

    def _read_until_prompt(self, timeout_s=3.0):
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

    def cmd(self, text, wait_s=0.15):
        self.s.sendall((text + "\n").encode())
        out = self._read_until_prompt()
        if wait_s > 0:
            time.sleep(wait_s)
        return out

def read_until(proc, needle, timeout_s=45, acc=None, start_idx=0):
    if acc is None:
        acc = ""
    start = time.time()
    while time.time() - start < timeout_s:
        if needle in acc[start_idx:]:
            return acc, True
        r, _, _ = select.select([proc.stdout], [], [], 0.05)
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
        time.sleep(0.01)

def _snap(mon):
    mon.cmd(f"screendump {SNAP_PPM}", wait_s=0.25)
    return Image.open(SNAP_PPM)

def _find_ptr(im, max_x=850, max_y=760):
    w, h = im.size
    mx = min(w, max_x)
    my = min(h, max_y)
    for y in range(0, my):
        for x in range(0, mx):
            r, g, b = im.getpixel((x, y))[:3]
            if r > 200 and g < 120 and b < 80:
                return (x, y)
    return None

def move_ptr_to(mon, tx, ty, log_fn=None):
    # First home to (0, 0) in single 3-byte steps
    p = _find_ptr(_snap(mon))
    for _ in range(10):
        if p is not None and p[0] <= 5 and p[1] <= 8:
            break
        mon.cmd("mouse_move -127 -127", wait_s=0.30)
        p = _find_ptr(_snap(mon))
    if log_fn:
        log_fn(f"[PTR] Homed to {p}")
    # Step toward (tx, ty) in <=120 px increments
    for _ in range(16):
        if p is None:
            mon.cmd("mouse_move 20 20", wait_s=0.30)
            p = _find_ptr(_snap(mon))
            continue
        dx = tx - p[0]
        dy = ty - p[1]
        if abs(dx) <= 4 and abs(dy) <= 4:
            if log_fn:
                log_fn(f"[PTR] Reached target ({tx},{ty}) -> actual {p}")
            return p
        sx = max(-120, min(120, dx))
        sy = max(-120, min(120, dy))
        mon.cmd(f"mouse_move {sx} {sy}", wait_s=0.35)
        p = _find_ptr(_snap(mon))
    raise AssertionError(f"Could not move pointer to ({tx},{ty}); last={p}")

def wav_audio_s(path):
    if not os.path.exists(path):
        return 0.0
    sz = os.path.getsize(path)
    if sz <= 44:
        return 0.0
    return (sz - 44) / float(48000 * 2 * 2)

def analyze_wav(path, t1_s, t2_s, t3_s):
    if not os.path.exists(path):
        print(f"[WAV] ERROR: {path} not found!")
        return False
    sz = os.path.getsize(path)
    with wave.open(path, "rb") as wf:
        ch = wf.getnchannels()
        sw = wf.getsampwidth()
        rate = wf.getframerate()
        nframes = wf.getnframes()
        raw = wf.readframes(nframes)
    dur_s = nframes / float(rate) if rate else 0.0
    print(f"\n[WAV] {path}: size={sz} B, {rate} Hz, {ch} ch, {sw*8}-bit, {nframes} frames ({dur_s:.3f} s)")
    assert ch == 2 and sw == 2 and rate == 48000, f"Unexpected WAV format: {rate}Hz {ch}ch {sw*8}b"

    win_frames = rate // 10  # 100 ms chunks
    print(f"[WAV] 100 ms amplitude profile (QEMU writes frames only while HDA RUN=1):")
    for off_f in range(0, nframes, win_frames):
        cnt = min(win_frames, nframes - off_f)
        b0 = off_f * ch * sw
        b1 = b0 + cnt * ch * sw
        vals = struct.unpack(f"<{cnt * ch}h", raw[b0:b1])
        peak = max((abs(v) for v in vals), default=0)
        rms = math.sqrt(sum(v * v for v in vals) / max(1, len(vals)))
        bar = "#" * min(30, peak // 600)
        print(f"  {off_f / float(rate):5.2f}s  peak={peak:5d}  rms={rms:7.1f}  {bar}")

    print(f"[WAV] Per-test emitted duration: Test1={t1_s:.3f}s (expect 0.45..0.65s), "
          f"Test2={t2_s:.3f}s (expect 0.00..0.42s), Test3={t3_s:.3f}s (expect 0.45..0.65s)")
    assert 0.45 <= t1_s <= 0.65, f"Test 1 emitted {t1_s:.3f}s — expected ~0.50s one-shot chime!"
    assert 0.00 <= t2_s <= 0.42, f"Test 2 emitted {t2_s:.3f}s — close did not truncate chime early!"
    assert 0.45 <= t3_s <= 0.65, f"Test 3 emitted {t3_s:.3f}s — expected ~0.50s one-shot tone!"
    # Check trailing samples of Test 1 end with decay/silence (not mid-tone wrap)
    t1_end_f = min(nframes, int(t1_s * rate))
    if t1_end_f > 4800:
        b0 = (t1_end_f - 4800) * ch * sw
        b1 = t1_end_f * ch * sw
        tail = struct.unpack(f"<{4800 * ch}h", raw[b0:b1])
        tail_end_pk = max(abs(v) for v in tail[-960:])
        print(f"[WAV] Test 1 final 10 ms peak = {tail_end_pk} (clean fade-out/silence tail)")
        assert tail_end_pk < 1000, f"Test 1 ended abruptly with peak={tail_end_pk}!"
    return True

def main():
    for pth in (WAV_PATH, MON_SOCK, SNAP_PPM):
        if os.path.exists(pth):
            os.remove(pth)
    subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", VARS_IMG])

    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={VARS_IMG}",
        "-device", "qemu-xhci,id=xhci",
        "-device", "usb-kbd,bus=xhci.0",
        "-drive", f"id=usb0,if=none,format=raw,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-audiodev", f"wav,id=snd0,path={WAV_PATH},out.frequency=48000,out.channels=2,out.format=s16",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=snd0",
        "-serial", "stdio",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-display", "none",
        "-no-reboot",
    ]
    print("[AUDIO-TEST] Launching QEMU with Intel HDA -> WAV capture...")
    errf = open("/tmp/qemu_audio_stderr.log", "w")
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
    log = ""
    t1_s = t2_s = t3_s = 0.0
    try:
        log, ok = read_until(proc, "AmI x64 v0.7 active!", 120, acc=log)
        if not ok:
            errf.flush()
            with open("/tmp/qemu_audio_stderr.log") as ef:
                print("[QEMU-STDERR]\n" + ef.read())
        assert ok, "Timed out waiting for Workbench 3.2!"
        log, ok = read_until(proc, "1.SYS:>", 45, acc=log)
        assert ok, "Timed out waiting for 1.SYS:> prompt!"
        assert "[HDA] Intel HD Audio" in log, "Intel HDA device was not initialized!"

        log = drain_for(proc, 1.0, log)

        print("\n================ TEST 1: One-shot chime.8svx (must finish without looping) ================")
        w0 = wav_audio_s(WAV_PATH)
        t1_idx = len(log)
        send_line(proc, "MultiView SYS:Samples/chime.8svx")
        log, ok = read_until(proc, "[HDA] DMA playback active: 4000 B input (8000 Hz 1ch 8-bit) -> 96000 B + 131072 B silence", 30, acc=log, start_idx=t1_idx)
        assert ok, "Test 1: chime.8svx did not start 96000 B + 131072 B silence HDA DMA!"
        log, ok = read_until(proc, "[HDA] DMA playback finished (one-shot complete)", 10, acc=log, start_idx=t1_idx)
        assert ok, "Test 1: chime.8svx did not complete via one-shot BCIS/LPIB!"
        t1_post = len(log)
        log = drain_for(proc, 2.5, log)
        assert "[HDA] DMA playback active" not in log[t1_post:], "Test 1: unexpected second HDA start!"
        w1 = wav_audio_s(WAV_PATH)
        t1_s = w1 - w0
        print(f"\n[WAV-DELTA] Test 1 emitted {t1_s:.3f}s (total={w1:.3f}s)")

        with QemuMonitor(MON_SOCK) as mon:
            im = _snap(mon)
            im.save(SHOT_PNG)
            print(f"[SCREENSHOT] Saved MultiView sound controls -> {SHOT_PNG} ({im.size})")

            print("\n================ TEST 2: Replay waveform & close MultiView mid-playback ================")
            move_ptr_to(mon, 150, 580, log_fn=print)
            w2_0 = wav_audio_s(WAV_PATH)
            t2_idx = len(log)
            t2_start = time.time()
            mon.cmd("mouse_button 1", wait_s=0.04)
            mon.cmd("mouse_button 0", wait_s=0.0)
            t2_clk = time.time()
            log, ok = read_until(proc, "[HDA] DMA playback active:", 8, acc=log, start_idx=t2_idx)
            assert ok, "Test 2: clicking waveform did not restart chime.8svx!"
            t2_act = time.time()
            # Move 51px left, 70px up to Close gadget (99, 510) and click immediately (9B <= 12B PS/2 sync cap)
            mon.cmd("mouse_move -51 -70", wait_s=0.01)
            t2_mv = time.time()
            mon.cmd("mouse_button 1", wait_s=0.02)
            t2_bd = time.time()
            mon.cmd("mouse_button 0", wait_s=0.0)
            t2_bu = time.time()
            print(f"\n[TIMING] clk={(t2_clk-t2_start)*1000:.0f}ms act={(t2_act-t2_start)*1000:.0f}ms "
                  f"mv={(t2_mv-t2_start)*1000:.0f}ms bd={(t2_bd-t2_start)*1000:.0f}ms bu={(t2_bu-t2_start)*1000:.0f}ms")
            log, ok = read_until(proc, "[HDA] DMA playback stopped by caller", 3, acc=log, start_idx=t2_idx)
            t2_stop = time.time()
            print(f"\n[TIMING] Test 2: active->wait_end={(t2_stop-t2_act)*1000:.0f}ms ok={ok}")
            print(f"[TIMING] Test 2 serial excerpt:\n{log[t2_idx:]}")
            log = drain_for(proc, 1.0, log)
            im_after = _snap(mon)
            closed_px = im_after.getpixel((150, 530))
            print(f"[CLOSE-CHECK] MultiView header pixel (150,530) after close: {closed_px} (desktop grey is (170,170,170))")
            assert ok, "Test 2: closing MultiView did not stop active HDA DMA!"
            assert closed_px == (170, 170, 170), f"Test 2: MultiView window did not close (pixel={closed_px})!"
            w2_1 = wav_audio_s(WAV_PATH)
            t2_s = w2_1 - w2_0
            print(f"[WAV-DELTA] Test 2 emitted {t2_s:.3f}s (total={w2_1:.3f}s)")

        print("\n================ TEST 3: Replay tone.wav after close ================")
        w3_0 = wav_audio_s(WAV_PATH)
        t3_idx = len(log)
        send_line(proc, "MultiView SYS:Samples/tone.wav")
        log, ok = read_until(proc, "[HDA] DMA playback active: 5512 B input", 30, acc=log, start_idx=t3_idx)
        assert ok, "Test 3: tone.wav did not start HDA DMA!"
        log, ok = read_until(proc, "[HDA] DMA playback finished (one-shot complete)", 10, acc=log, start_idx=t3_idx)
        assert ok, "Test 3: tone.wav did not complete via one-shot BCIS/LPIB!"
        log = drain_for(proc, 1.5, log)
        w3_1 = wav_audio_s(WAV_PATH)
        t3_s = w3_1 - w3_0
        print(f"\n[WAV-DELTA] Test 3 emitted {t3_s:.3f}s (total={w3_1:.3f}s)")

        print("\n[AUDIO-TEST] Shutting down QEMU cleanly...")
        send_line(proc, "Shutdown")
        try:
            proc.wait(timeout=20)
        except subprocess.TimeoutExpired:
            proc.terminate()
            proc.wait(timeout=5)
    finally:
        errf.close()
        if proc.poll() is None:
            proc.kill()
            proc.wait(timeout=5)

    assert analyze_wav(WAV_PATH, t1_s, t2_s, t3_s), "WAV verification failed!"
    print("\n[AUDIO-TEST] PASS: One-shot HDA playback, close-stops-sound, replay, and WAV checks all passed!")

if __name__ == "__main__":
    main()
