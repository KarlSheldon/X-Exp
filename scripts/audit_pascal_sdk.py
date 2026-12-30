#!/usr/bin/env python3
"""
Host audit for the Enhanced OS Subsystems & Complete Pascal SDK (Waves 1-6):
  - Verifies >= 38 .pas units in pascal/units/
  - Verifies >= 12 .inc headers in pascal/include/
  - Verifies libbp7sdk_amiga.a and libbp7sdk_posix.a exist
  - Verifies on-disk Hunk shared libs (amigavector, warp3d, amigasoundfx, poseidon, ptreplay)
  - Verifies NDK headers (amigavector.h, warp3d.h, amigasoundfx.h, poseidon.h)
  - Cross-compiles EVERY example in pascal/examples/ for both -Tamiga (0x000003f3 Hunk,
    zero elf2hunk warnings) and -Tposix (0x7f454c46 ELF32) via bpc_host.
"""
import glob
import os
import shutil
import struct
import subprocess
import sys
import tempfile

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
SYSROOT = os.path.join(REPO_ROOT, "build", "m68k-sysroot")
BPC = os.path.join(BUILD_DIR, "bpc_host")
NDK = os.path.join(BUILD_DIR, "ndk_stage")
ELF2HUNK = os.path.join(BUILD_DIR, "elf2hunk")


def main():
    errors = []

    units = sorted(glob.glob(os.path.join(REPO_ROOT, "pascal", "units", "*.pas")))
    incs = sorted(glob.glob(os.path.join(REPO_ROOT, "pascal", "include", "*.inc")))
    examples = sorted(glob.glob(os.path.join(REPO_ROOT, "pascal", "examples", "*.pas")))
    print(f"[AUDIT-PASCAL] Units={len(units)} (>=38), Includes={len(incs)} (>=12), Examples={len(examples)}")
    if len(units) < 38:
        errors.append(f"Expected >= 38 .pas units, found {len(units)}")
    if len(incs) < 12:
        errors.append(f"Expected >= 12 .inc headers, found {len(incs)}")

    for lib in ["libbp7rtl_amiga.a", "libbp7rtl_posix.a", "libbp7sdk_amiga.a", "libbp7sdk_posix.a"]:
        p = os.path.join(BUILD_DIR, lib)
        if not os.path.isfile(p) or os.path.getsize(p) < 1000:
            errors.append(f"Missing or empty archive: {p}")

    for hlib in ["amigavector.library", "warp3d.library", "amigasoundfx.library", "poseidon.library", "ptreplay.library", "toolbar.library"]:
        p = os.path.join(BUILD_DIR, "aminet_libs", hlib)
        if not os.path.isfile(p):
            errors.append(f"Missing on-disk Hunk library: {p}")
        else:
            with open(p, "rb") as f:
                magic = f.read(4)
            if magic != b"\x00\x00\x03\xf3":
                errors.append(f"Bad Hunk magic in {hlib}: {magic.hex()}")

    for hdr in ["amigavector.h", "warp3d.h", "amigasoundfx.h", "poseidon.h", "toolbar.h"]:
        p = os.path.join(REPO_ROOT, "ndk", "include_ext", "libraries", hdr)
        if not os.path.isfile(p):
            errors.append(f"Missing NDK header: {p}")

    tmp = tempfile.mkdtemp(prefix="audit_pas_")
    try:
        bp7 = os.path.join(tmp, "bp7")
        os.makedirs(os.path.join(bp7, "lib"))
        os.symlink(os.path.join(REPO_ROOT, "pascal", "units"), os.path.join(bp7, "units"))
        os.symlink(os.path.join(REPO_ROOT, "pascal", "include"), os.path.join(bp7, "include"))
        for lib in ["libbp7rtl_amiga.a", "libbp7rtl_posix.a", "libbp7sdk_amiga.a", "libbp7sdk_posix.a"]:
            shutil.copy2(os.path.join(BUILD_DIR, lib), os.path.join(bp7, "lib", lib))

        common = [
            BPC,
            f"--bp7={bp7}",
            f"--ndk={NDK}",
            f"--sysroot={SYSROOT}",
            "--as=/usr/bin/m68k-linux-gnu-as",
            "--ld=/usr/bin/m68k-linux-gnu-ld",
            f"--elf2hunk={ELF2HUNK}",
        ]
        for ex in examples:
            stem = os.path.splitext(os.path.basename(ex))[0]
            mode = "-Mobjfpc" if stem == "fpc_modern" else "-Mtp"
            for tgt, ext, exp_magic in [("-Tamiga", ".hunk", b"\x00\x00\x03\xf3"), ("-Tposix", ".elf", b"\x7fELF")]:
                out = os.path.join(tmp, stem + ext)
                proc = subprocess.run(common + [mode, tgt, ex, "-o", out], capture_output=True, text=True)
                combo = proc.stdout + proc.stderr
                if proc.returncode != 0:
                    errors.append(f"Compile failed ({stem} {tgt}): {combo.strip()[-200:]}")
                    continue
                if "elf2hunk: warning" in combo:
                    errors.append(f"elf2hunk warning in {stem} {tgt}")
                with open(out, "rb") as f:
                    got = f.read(4)
                if got != exp_magic:
                    errors.append(f"Bad magic for {stem} {tgt}: {got.hex()}")
        print(f"[AUDIT-PASCAL] Cross-compiled {len(examples)} examples x 2 targets ({len(examples) * 2} binaries).")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    if errors:
        for e in errors:
            print(f"FAIL: {e}")
        return 1
    print("[AUDIT-PASCAL] ALL CHECKS PASSED (0 errors, 0 elf2hunk warnings)!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
