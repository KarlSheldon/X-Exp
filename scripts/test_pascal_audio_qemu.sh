#!/usr/bin/env python3
"""
Live QEMU verification of Pascal SDK Wave 3 (Sound, SoundFX, MOD, MIDI, Input):
  - Compiles & runs sound_studio_demo.pas via bpc -Tamiga (AmigaDOS Hunk)
  - Compiles & runs sound_studio_demo.pas via fpc -Tposix (POSIX ELF32)
  - Verifies amigasoundfx.library, upgraded ptreplay.library PTMixPCM, MIDI, AHI capture
  - Verifies zero elf2hunk warnings and zero MMU faults
"""
import os
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO_ROOT, "scripts"))
from qemu_cmd_runner import QemuSession


def main():
    q = QemuSession(mem="1024M", tag="pas_aud", smp=2, echo=True)
    try:
        _, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        for cmd, exp in [
            ("bpc -Tamiga /usr/share/bp7/examples/sound_studio_demo.pas -o /tmp/snd_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/snd_hunk", ["SOUND_STUDIO_OK sfx_lib=TRUE", "mod_mixed=256", "midi=1", "cap=2048", "rec=1"]),
            ("fpc -Tposix /usr/share/bp7/examples/sound_studio_demo.pas -o /tmp/snd_elf", ["Compiled", "POSIX ELF32"]),
            ("/tmp/snd_elf", ["SOUND_STUDIO_OK sfx_lib=TRUE", "mod_mixed=256", "midi=1", "cap=2048", "rec=1"]),
        ]:
            ok, why, _ = q.run(cmd, exp, 180)
            if not ok:
                print(f"FAIL ({cmd}): {why}")
                return 1

        full = "".join(q.log)
        if "rms_mod=0" in full:
            print("FAIL: PTMixPCM produced silent rms_mod=0 output")
            return 1
        if "elf2hunk: warning" in full:
            print("FAIL: elf2hunk warning detected")
            return 1
        if "MMU fault" in full or "MMU FAULT" in full or "PANIC" in full:
            print("FAIL: unexpected MMU fault or PANIC")
            return 1

        print("\n=====================================================================")
        print("  PASCAL SDK WAVE 3 (AUDIO/SFX/MOD/MIDI/INPUT) PASSED! (MMU=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
