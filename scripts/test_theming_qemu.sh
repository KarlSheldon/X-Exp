#!/usr/bin/env python3
"""
Permanent live MC68060 QEMU verification for Intuition/ReAction visual polish
and unified live theming across Workbench desktop, drawer windows, Prefs editors,
and ReAction BOOPSI windows (SYS:Tools/ReActionDemo).

Generates real NDK 3.2R4 IFF FORM PREF files (palette.prefs, wbpattern.prefs,
reaction.prefs, font.prefs) on a temporary FAT32 test disk for 3 themes:
  1. OS 3.2 Bevel + Vertical Gradient + Linen WBPattern (theme_os32_bevel_live.png)
  2. MagicWB 8-Col + Grid WB + Linen Window Pattern + Thick Bevel + Spacing 4 (theme_magicwb_pattern_live.png)
  3. Retro OS 1.3 Dark Blue + Modern Flat + Simple Glyphs (theme_retro13_flat_live.png)

Keeps SYS:Prefs drawer, Palette, ReAction, and Font windows open while switching
themes live via Prefs CLI (FROM ... USE), verifies ReActionDemo renders cleanly
under every theme, restores default OS 3.2 theme via IPrefs, and asserts 0 MMU faults.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

TEST_DISK = "/tmp/theme_live_test.img"
DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)


def iff_chunk(cid: bytes, data: bytes) -> bytes:
    pad = b"\x00" if (len(data) & 1) else b""
    return cid + struct.pack(">I", len(data)) + data + pad


def form_pref(chunks: list) -> bytes:
    prhd = iff_chunk(b"PRHD", struct.pack(">BBI", 0, 0, 0))
    body = b"PREF" + prhd + b"".join(chunks)
    return b"FORM" + struct.pack(">I", len(body)) + body


def make_palette_pref(preset: int, pal: list) -> bytes:
    # PALT 400 bytes: 16B hdr, 64B pens, 64B pens, 256B ColorSpec[]
    buf = bytearray(400)
    def_pens = [0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1]
    for i, pen in enumerate(def_pens):
        struct.pack_into(">H", buf, 16 + i * 2, pen)
        struct.pack_into(">H", buf, 80 + i * 2, pen)
    struct.pack_into(">H", buf, 16 + 24, 0xFFFF)
    struct.pack_into(">H", buf, 80 + 24, 0xFFFF)
    for i in range(8):
        c = pal[i]
        r = (c >> 16) & 0xFF
        g = (c >> 8) & 0xFF
        b = c & 0xFF
        off = 144 + i * 8
        struct.pack_into(">HHHH", buf, off, i, (r << 8) | r, (g << 8) | g, (b << 8) | b)
    struct.pack_into(">H", buf, 144 + 64, 0xFFFF)
    prst = struct.pack(">I", preset)
    return form_pref([iff_chunk(b"PALT", bytes(buf)), iff_chunk(b"PRST", prst)])


def make_pattern_bitmap(pat_id: int) -> bytes:
    buf = bytearray(64)
    for y in range(16):
        p0, p1 = 0, 0
        pid = pat_id % 5
        if pid == 1:
            p0 = 0xAAAA if (y & 1) else 0x5555
        elif pid == 2:
            p0 = 0x8888 if (y & 1) else 0x2222
            p1 = 0x4444 if (y & 2) else 0x1111
        elif pid == 3:
            p0 = 0xFFFF if y in (0, 8) else 0x8080
        elif pid == 4:
            p0 = 0xFFFF if (y & 2) else 0x0000
            p1 = 0x0F0F if (y & 1) else 0xF0F0
        struct.pack_into(">H", buf, y * 2, p0)
        struct.pack_into(">H", buf, 32 + y * 2, p1)
    return bytes(buf)


def make_wbpattern_pref(wb_pat: int, win_pat: int, c0: int, c1: int) -> bytes:
    chunks = []
    for which, pat in ((0, wb_pat), (1, win_pat), (2, 0)):
        hdr = bytearray(24)
        struct.pack_into(">HHBBH", hdr, 16, which, 0, 0, 2, 64)
        chunks.append(iff_chunk(b"PTRN", bytes(hdr) + make_pattern_bitmap(pat)))
    chunks.append(iff_chunk(b"WPCL", struct.pack(">IIII", wb_pat, win_pat, c0, c1)))
    return form_pref(chunks)


def make_reaction_pref(style: int, bevel: int, glyph: int, spacing: int,
                       grad: int, prop3d: int, label3d: int, look3d: int,
                       sys_name: str, sys_sz: int, scr_name: str, scr_sz: int) -> bytes:
    buf = bytearray(546)
    struct.pack_into(">HHHHHHHHH", buf, 0,
                     bevel, glyph, spacing,
                     1 if prop3d else 0,
                     1, 0,
                     1 if label3d else 0,
                     1,
                     1 if look3d else 0)
    struct.pack_into(">H", buf, 22, sys_sz)
    struct.pack_into(">H", buf, 30, scr_sz)
    sn = sys_name.encode("ascii")[:127]
    cn = scr_name.encode("ascii")[:127]
    buf[34:34 + len(sn)] = sn
    buf[162:162 + len(cn)] = cn
    ex = struct.pack(">IBBBB", style, 1 if grad else 0, 0, 0, 0)
    return form_pref([iff_chunk(b"RACT", bytes(buf)), iff_chunk(b"RXEX", ex)])


def make_font_pref(icon_name: str, icon_sz: int, sys_name: str, sys_sz: int,
                   scr_name: str, scr_sz: int) -> bytes:
    def fchunk(ftype: int, name: str, sz: int) -> bytes:
        b = bytearray(156)
        struct.pack_into(">HBBBB", b, 14, ftype, 1, 0, 0, 0)
        struct.pack_into(">HBB", b, 24, sz, 0, 0)
        nb = name.encode("ascii")[:127]
        b[28:28 + len(nb)] = nb
        return iff_chunk(b"FONT", bytes(b))
    return form_pref([
        fchunk(0, icon_name, icon_sz),
        fchunk(1, sys_name, sys_sz),
        fchunk(2, scr_name, scr_sz),
    ])


def shade(argb: int, delta: int) -> int:
    def cl(v: int) -> int:
        return 0 if v < 0 else (255 if v > 255 else v)
    r = cl(((argb >> 16) & 0xFF) + delta)
    g = cl(((argb >> 8) & 0xFF) + delta)
    b = cl((argb & 0xFF) + delta)
    return 0xFF000000 | (r << 16) | (g << 8) | b


def stage_theme_disk():
    pal_os32 = [0xFFB4B6BA, 0xFF10141A, 0xFFFFFFFF, 0xFF2E69B5,
                0xFFD9413B, 0xFF3AA65D, 0xFFF0B429, 0xFF6E737B]
    pal_mwb = [0xFF959595, 0xFF000000, 0xFFFFFFFF, 0xFF3B67A2,
               0xFF7B7B7B, 0xFFAFAFAF, 0xFFAA907C, 0xFFFFA997]
    pal_r13 = [0xFF0055AA, 0xFFFFFFFF, 0xFF000022, 0xFFFF8800,
               0xFFDD2222, 0xFF22BB22, 0xFFFFCC00, 0xFF6699CC]

    files = {
        "t1_pal.prf": make_palette_pref(2, pal_os32),
        "t1_pat.prf": make_wbpattern_pref(3, 0, pal_os32[0], shade(pal_os32[0], -18)),
        "t1_rx.prf":  make_reaction_pref(1, 2, 0, 2, 1, 1, 1, 1, "topaz.font", 8, "DejaVuSans.ttf", 12),
        "t1_fnt.prf": make_font_pref("DejaVuSans.ttf", 12, "topaz.font", 8, "DejaVuSans.ttf", 12),

        "t2_pal.prf": make_palette_pref(1, pal_mwb),
        "t2_pat.prf": make_wbpattern_pref(1, 3, pal_mwb[0], shade(pal_mwb[0], -18)),
        "t2_rx.prf":  make_reaction_pref(1, 1, 0, 4, 1, 1, 1, 1, "topaz.font", 8, "DejaVuSans.ttf", 11),
        "t2_fnt.prf": make_font_pref("DejaVuSans.ttf", 11, "topaz.font", 8, "DejaVuSans.ttf", 11),

        "t3_pal.prf": make_palette_pref(3, pal_r13),
        "t3_pat.prf": make_wbpattern_pref(2, 0, pal_r13[0], shade(pal_r13[0], 22)),
        "t3_rx.prf":  make_reaction_pref(2, 0, 1, 2, 0, 0, 0, 0, "topaz.font", 8, "topaz.font", 8),
        "t3_fnt.prf": make_font_pref("topaz.font", 8, "topaz.font", 8, "topaz.font", 8),
    }

    if os.path.exists(TEST_DISK):
        os.remove(TEST_DISK)
    subprocess.check_call(["truncate", "-s", "64M", TEST_DISK])
    subprocess.check_call(["mkfs.vfat", "-F", "32", "-n", "THEMES", TEST_DISK],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    with tempfile.TemporaryDirectory() as td:
        for name, data in files.items():
            fp = os.path.join(td, name)
            with open(fp, "wb") as f:
                f.write(data)
            subprocess.check_call(["mcopy", "-o", "-i", TEST_DISK, fp, f"::{name}"])
    print(f"[THEMETEST] Staged {len(files)} IFF FORM PREF files -> {TEST_DISK}")


def apply_theme_and_snap(q: QemuSession, prefix: str, png_dir: str, shot_name: str):
    cmds = [
        f"Palette FROM DF1:{prefix}_pal.prf USE",
        f"WBPattern FROM DF1:{prefix}_pat.prf USE",
        f"ReAction FROM DF1:{prefix}_rx.prf USE",
        f"Font FROM DF1:{prefix}_fnt.prf USE",
    ]
    for c in cmds:
        ok, why, _ = q.run(c, ["OK (ENV:Sys/"], 20)
        if not ok:
            print(f"FAIL: {c} -> {why}")
            sys.exit(1)
    # Launch ReActionDemo so BOOPSI ReAction widgets render live under this theme too
    q.send("SYS:Tools/ReActionDemo --selftest --hold 3")
    _, hit_rx = q.read_until("[9] ReAction WM_OPEN OK", 40)
    if not hit_rx:
        print(f"FAIL: ReActionDemo did not open under {shot_name}")
        sys.exit(1)
    time.sleep(1.0)
    q.screenshot(png_dir, shot_name)
    _, hit_pass = q.read_until("[REACTION-WB-APP] PASS", 40)
    if not hit_pass:
        print(f"FAIL: ReActionDemo did not pass under {shot_name}")
        sys.exit(1)
    _, hit_p = q.read_until("1.SYS:>", 40)
    if not hit_p:
        print(f"FAIL: timeout waiting for prompt after ReActionDemo ({shot_name})")
        sys.exit(1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()

    stage_theme_disk()
    extra = [
        "-drive", f"id=usb1,if=none,format=raw,snapshot=on,file={TEST_DISK}",
        "-device", "usb-storage,bus=xhci.0,drive=usb1",
    ]
    q = QemuSession(mem="1024M", tag="theme", smp=2, extra=extra, echo=True)
    try:
        try:
            _, ok = q.boot(timeout_s=150)
            if not ok:
                print("FAIL: Workbench 3.2 did not reach 1.SYS:> prompt")
                sys.exit(1)

            # Open heterogeneous windows that stay open across ALL 3 live theme switches
            for target in ("SYS:Prefs", "SYS:Prefs/Palette", "SYS:Prefs/ReAction", "SYS:Prefs/Font"):
                ok, why, _ = q.run(f"Open {target}", [], 25)
                if not ok:
                    print(f"FAIL: Open {target} -> {why}")
                    sys.exit(1)
                time.sleep(0.4)

            apply_theme_and_snap(q, "t1", args.png_dir, "theme_os32_bevel_live")
            apply_theme_and_snap(q, "t2", args.png_dir, "theme_magicwb_pattern_live")
            apply_theme_and_snap(q, "t3", args.png_dir, "theme_retro13_flat_live")

            # Restore defaults via ENVARC:Sys + IPrefs
            for cmd in (
                "Palette FROM ENVARC:Sys/palette.prefs USE",
                "WBPattern FROM ENVARC:Sys/wbpattern.prefs USE",
                "ReAction FROM ENVARC:Sys/reaction.prefs USE",
                "Font FROM ENVARC:Sys/font.prefs USE",
                "IPrefs",
            ):
                ok, why, _ = q.run(cmd, [], 20)
                if not ok:
                    print(f"FAIL: restore {cmd} -> {why}")
                    sys.exit(1)

            q.send("Shutdown")
            try:
                q.p.wait(timeout=20)
            except subprocess.TimeoutExpired:
                q.p.kill()

            faults = q.mmu_faults()
            print(f"\n[SUMMARY] Live theming QEMU test finished. MMU faults={faults}")
            if faults != 0:
                print("FAIL: unexpected [68060 MMU FAULT] detected!")
                sys.exit(1)
            print("[PASS] ALL LIVE INTUITION/REACTION THEMING CHECKS PASSED ON MC68060!")
        finally:
            q.close()
    finally:
        if os.path.exists(TEST_DISK):
            try:
                os.remove(TEST_DISK)
            except OSError:
                pass


if __name__ == "__main__":
    main()
