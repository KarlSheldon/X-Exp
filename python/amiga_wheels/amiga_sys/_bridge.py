"""Native C-extension bridge loader for AmI x64 (amiga_sys._amiga_native).

On AmI x64 (MC68060) all calls route directly into the AmigaOS 68060 kernel
via the compiled CPython 3.12 extension _amiga_native.cpython-312-m68k-linux-gnu.so
(zero ctypes / libffi dependency). On non-Amiga hosts (e.g. Linux CTest) a clean
deterministic simulation backend is used so wheel packages can be imported,
unit-tested, and prototyped offline.
"""

from __future__ import annotations

try:
    from . import _amiga_native as _NATIVE_MOD
except ImportError:
    _NATIVE_MOD = None


def get_native():
    """Return the native _amiga_native C extension module, or None on host."""
    return _NATIVE_MOD


def get_lib():
    """Alias for get_native() retained for backward compatibility."""
    return _NATIVE_MOD


def is_native_amiga() -> bool:
    """Return True when running on AmI x64 with native MC68060 kernel bridge."""
    return _NATIVE_MOD is not None


# Deterministic host fallback state (used only when _amiga_native is absent)
HOST_CLIPBOARD: dict[int, str] = {}
HOST_CLIP_HISTORY: list[str] = []
HOST_AUDIO_LOG: list[dict[str, object]] = []
HOST_MIDI_LOG: list[dict[str, int]] = []
HOST_NEXT_HANDLE = [10]
HOST_SCREENS: dict[int, dict[str, object]] = {}
HOST_SPRITES: dict[int, dict[str, object]] = {}
HOST_BOBS: dict[int, dict[str, object]] = {}
