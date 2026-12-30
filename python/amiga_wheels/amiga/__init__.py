"""amiga — Umbrella SDK package for AmI x64 (MC68060 System, Graphics, Sound, ARexx)."""

from __future__ import annotations

import amiga_gfx as gfx
import amiga_sound as sound
import amiga_sys as sys

try:
    import arexx
except ImportError:  # pragma: no cover - optional when tested standalone
    arexx = None  # type: ignore[assignment]

__version__ = "1.0.0"
version = __version__

__all__ = ["__version__", "version", "sys", "gfx", "sound", "arexx"]
