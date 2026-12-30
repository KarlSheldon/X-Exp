"""amiga_sound — AmI x64 MC68060 AHI Audio, Paula 4-Channel Mixer, Synth & USB MIDI API."""

from __future__ import annotations

import math
import struct

from amiga_sys._bridge import HOST_AUDIO_LOG, HOST_MIDI_LOG, get_native

__version__ = "1.0.0"
SAMPLE_RATE = 22050
_MAX_CHUNK_BYTES = 65536

__all__ = [
    "__version__",
    "SAMPLE_RATE",
    "note_to_freq",
    "play_pcm",
    "capture_pcm",
    "midi_note",
    "midi_online",
    "synth_wave",
    "play_tone",
    "play_beep",
    "play_chord",
    "play_boing",
    "play_melody",
    "play_wav",
    "PaulaMixer",
]


def note_to_freq(midi_note_num: int) -> float:
    """Convert MIDI note number (69 = A4 = 440 Hz) to frequency in Hz."""
    return 440.0 * (2.0 ** ((int(midi_note_num) - 69) / 12.0))


def play_pcm(pcm_s16le_stereo: bytes, rate: int = SAMPLE_RATE) -> int:
    """Play interleaved stereo S16LE PCM through the AmI x64 AHI audio driver."""
    if not pcm_s16le_stereo:
        return 0
    nat = get_native()
    if nat is None:
        HOST_AUDIO_LOG.append({"rate": int(rate), "bytes": len(pcm_s16le_stereo)})
        return len(pcm_s16le_stereo)
    return int(nat.audio_play(pcm_s16le_stereo, int(rate)))


def capture_pcm(num_bytes: int = 4096, rate: int = SAMPLE_RATE) -> bytes:
    """Capture stereo S16LE PCM from AHI audio input."""
    n = min(_MAX_CHUNK_BYTES, max(4, int(num_bytes) & ~3))
    nat = get_native()
    if nat is None:
        return b"\x00" * n
    return bytes(nat.audio_capture(n, int(rate)))


def midi_note(note: int = 60, velocity: int = 100, channel: int = 0) -> int:
    """Send a MIDI Note-On message via AmI x64 USB-MIDI."""
    nat = get_native()
    if nat is None:
        HOST_MIDI_LOG.append({"note": int(note) & 0x7F, "vel": int(velocity) & 0x7F, "ch": int(channel) & 0x0F})
        return 0
    return int(nat.midi_note(int(note), int(velocity), int(channel)))


def midi_online() -> bool:
    """Return True if AmI x64 USB-MIDI subsystem is online."""
    nat = get_native()
    if nat is None:
        return True
    return bool(nat.midi_online())


def _osc(waveform: str, phase: float) -> float:
    p = phase % 1.0
    if waveform == "square":
        return 1.0 if p < 0.5 else -1.0
    if waveform == "triangle":
        return 4.0 * p - 1.0 if p < 0.5 else 3.0 - 4.0 * p
    if waveform == "saw":
        return 2.0 * p - 1.0
    if waveform == "noise":
        import random
        return random.uniform(-1.0, 1.0)
    return math.sin(2.0 * math.pi * p)


_WAVE_IDS = {"sine": 0, "square": 1, "triangle": 2, "saw": 3, "noise": 4}


def synth_wave(
    freq: float,
    duration_ms: float,
    waveform: str = "sine",
    volume: float = 0.5,
    rate: int = SAMPLE_RATE,
    pan: float = 0.0,
) -> bytes:
    """Synthesize stereo S16LE PCM with smooth attack/release envelope."""
    nat = get_native()
    if nat is not None:
        wid = _WAVE_IDS.get(waveform, 0)
        return bytes(nat.synth_wave(float(freq), float(duration_ms), wid, float(volume), int(rate), float(pan)))
    frames = max(1, int(rate * (duration_ms / 1000.0)))
    vol = max(0.0, min(1.0, float(volume)))
    pan_c = max(-1.0, min(1.0, float(pan)))
    gain_l = vol * math.sqrt(0.5 * (1.0 - pan_c))
    gain_r = vol * math.sqrt(0.5 * (1.0 + pan_c))
    attack = max(1, min(frames // 4, int(rate * 0.008)))
    release = max(1, min(frames // 3, int(rate * 0.02)))
    out = bytearray(frames * 4)
    inc = float(freq) / float(rate)
    phase = 0.0
    for i in range(frames):
        env = 1.0
        if i < attack:
            env = i / attack
        elif i > frames - release:
            env = (frames - i) / release
        s = _osc(waveform, phase) * env * 32760.0
        phase += inc
        l_val = max(-32767, min(32767, int(s * gain_l)))
        r_val = max(-32767, min(32767, int(s * gain_r)))
        struct.pack_into("<hh", out, i * 4, l_val, r_val)
    return bytes(out)


def play_tone(
    freq: float,
    duration_ms: float,
    waveform: str = "sine",
    volume: float = 0.5,
    rate: int = SAMPLE_RATE,
    pan: float = 0.0,
) -> int:
    return play_pcm(synth_wave(freq, duration_ms, waveform, volume, rate, pan), rate=rate)


def play_beep(freq: float = 880.0, duration_ms: float = 120.0) -> int:
    return play_tone(freq, duration_ms, waveform="sine", volume=0.45)


def play_chord(
    freqs: Iterable[float],
    duration_ms: float,
    waveform: str = "triangle",
    volume: float = 0.45,
    rate: int = SAMPLE_RATE,
) -> int:
    flist = list(freqs)
    if not flist:
        return 0
    mixer = PaulaMixer(rate=rate)
    per = volume / max(1, len(flist))
    pans = (-0.6, 0.6, 0.3, -0.3)
    for idx, f in enumerate(flist[:4]):
        mixer.set_channel(idx, synth_wave(f, duration_ms, waveform, per, rate, pan=0.0), pan=pans[idx])
    return mixer.play()


def play_boing(duration_ms: float = 220.0, rate: int = SAMPLE_RATE) -> int:
    """Play the classic Amiga damped 110 Hz Boing Ball bounce sound."""
    nat = get_native()
    if nat is not None:
        return play_pcm(bytes(nat.synth_boing(float(duration_ms), int(rate))), rate=rate)
    frames = max(1, int(rate * (duration_ms / 1000.0)))
    out = bytearray(frames * 4)
    for i in range(frames):
        t = i / float(rate)
        env = math.exp(-t * 14.0)
        freq = 110.0 + 55.0 * math.exp(-t * 28.0)
        s = (0.7 * math.sin(2.0 * math.pi * freq * t) + 0.3 * math.sin(4.0 * math.pi * freq * t))
        v = max(-32767, min(32767, int(s * env * 22000.0)))
        struct.pack_into("<hh", out, i * 4, v, v)
    return play_pcm(bytes(out), rate=rate)


def play_melody(
    notes: Iterable[Tuple[Optional[int], float]],
    tempo_bpm: float = 120.0,
    waveform: str = "triangle",
    volume: float = 0.45,
    rate: int = SAMPLE_RATE,
) -> int:
    """Play a sequence of (midi_note_or_None_for_rest, beats) tuples."""
    beat_ms = 60000.0 / max(20.0, float(tempo_bpm))
    chunks: List[bytes] = []
    for note, beats in notes:
        dur_ms = max(10.0, float(beats) * beat_ms)
        if note is None:
            chunks.append(b"\x00" * (max(1, int(rate * dur_ms / 1000.0)) * 4))
        else:
            chunks.append(synth_wave(note_to_freq(note), dur_ms, waveform, volume, rate))
    return play_pcm(b"".join(chunks), rate=rate)


def play_wav(path: str) -> int:
    """Load an uncompressed PCM WAV file and play it through AHI."""
    import wave
    with wave.open(path, "rb") as wf:
        ch = wf.getnchannels()
        sw = wf.getsampwidth()
        rate = wf.getframerate()
        raw = wf.readframes(wf.getnframes())
    if sw == 2 and ch == 2:
        return play_pcm(raw, rate=rate)
    out = bytearray()
    if sw == 1:
        step = ch
        for i in range(0, len(raw), step):
            l = (raw[i] - 128) * 256
            r = (raw[i + 1] - 128) * 256 if ch >= 2 else l
            out.extend(struct.pack("<hh", l, r))
    elif sw == 2 and ch == 1:
        for (s,) in struct.iter_unpack("<h", raw):
            out.extend(struct.pack("<hh", s, s))
    else:
        raise ValueError(f"Unsupported WAV format: channels={ch} sampwidth={sw}")
    return play_pcm(bytes(out), rate=rate)


class PaulaMixer:
    """4-channel Amiga Paula-inspired stereo PCM mixer (default L/R/R/L panning)."""

    DEFAULT_PANS = (-0.8, 0.8, 0.8, -0.8)

    def __init__(self, rate: int = SAMPLE_RATE) -> None:
        self.rate = int(rate)
        self._ch: List[Optional[Tuple[bytes, float, float]]] = [None, None, None, None]

    def set_channel(self, ch: int, pcm_s16le_stereo: bytes, gain: float = 1.0, pan: Optional[float] = None) -> None:
        idx = int(ch) & 3
        p = self.DEFAULT_PANS[idx] if pan is None else max(-1.0, min(1.0, float(pan)))
        self._ch[idx] = (bytes(pcm_s16le_stereo), float(gain), p)

    def clear_channel(self, ch: int) -> None:
        self._ch[int(ch) & 3] = None

    def mix(self) -> bytes:
        nat = get_native()
        if nat is not None:
            return bytes(nat.paula_mix(self._ch))
        max_len = max((len(c[0]) for c in self._ch if c is not None), default=0)
        frames = max_len // 4
        if frames == 0:
            return b""
        acc_l = [0.0] * frames
        acc_r = [0.0] * frames
        for entry in self._ch:
            if entry is None:
                continue
            data, gain, pan = entry
            gl = gain * 0.5 * (1.0 - pan + 0.5)
            gr = gain * 0.5 * (1.0 + pan + 0.5)
            n = min(frames, len(data) // 4)
            for i in range(n):
                sl, sr = struct.unpack_from("<hh", data, i * 4)
                acc_l[i] += sl * gl
                acc_r[i] += sr * gr
        out = bytearray(frames * 4)
        for i in range(frames):
            lv = max(-32767, min(32767, int(acc_l[i])))
            rv = max(-32767, min(32767, int(acc_r[i])))
            struct.pack_into("<hh", out, i * 4, lv, rv)
        return bytes(out)

    def play(self) -> int:
        return play_pcm(self.mix(), rate=self.rate)
