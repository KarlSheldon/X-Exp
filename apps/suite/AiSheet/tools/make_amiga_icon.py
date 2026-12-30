#!/usr/bin/env python3
"""Generate spec-compliant Amiga Workbench .info Tool and Drawer icons for AiSheet."""
import os
import struct
import sys


def make_icon_image(w, h, depth, pixels):
    row_words = (w + 15) // 16
    planes = bytearray()
    for p in range(depth):
        for y in range(h):
            for rw in range(row_words):
                word = 0
                for b in range(16):
                    x = rw * 16 + b
                    if x < w:
                        val = pixels[y * w + x]
                        if (val >> p) & 1:
                            word |= 1 << (15 - b)
                planes += struct.pack(">H", word)
    hdr = struct.pack(">hhhhhIBBI", 0, 0, w, h, depth, 1, (1 << depth) - 1, 0, 0)
    return hdr + bytes(planes)


def _rect(px, w, h, x0, y0, x1, y1, col, fill=True):
    for y in range(max(0, y0), min(h, y1 + 1)):
        for x in range(max(0, x0), min(w, x1 + 1)):
            if fill or x in (x0, x1) or y in (y0, y1):
                px[y * w + x] = col


def draw_aisheet_icon(w=48, h=36, selected=False):
    px = [0] * (w * h)
    # 0=grey, 1=black, 2=white, 3=blue accent
    _rect(px, w, h, 6, 4, 42, 33, 1, True)
    _rect(px, w, h, 3, 1, 39, 30, 3 if selected else 2, True)
    _rect(px, w, h, 3, 1, 39, 30, 1, False)
    # Header bar
    _rect(px, w, h, 4, 2, 38, 7, 3 if not selected else 2, True)
    # Spreadsheet grid lines
    for gx in (13, 22, 31):
        _rect(px, w, h, gx, 8, gx, 29, 1, True)
    for gy in (13, 19, 25):
        _rect(px, w, h, 4, gy, 38, gy, 1, True)
    # Mini bar chart accent in bottom-right
    _rect(px, w, h, 25, 22, 27, 28, 3, True)
    _rect(px, w, h, 29, 18, 31, 28, 1, True)
    _rect(px, w, h, 33, 14, 35, 28, 3, True)
    return make_icon_image(w, h, 2, px)


def draw_drawer_icon(w=48, h=32, selected=False):
    px = [0] * (w * h)
    _rect(px, w, h, 4, 8, 44, 29, 1, True)
    _rect(px, w, h, 2, 6, 42, 27, 3 if selected else 2, True)
    _rect(px, w, h, 2, 6, 42, 27, 1, False)
    _rect(px, w, h, 2, 2, 18, 6, 3 if selected else 2, True)
    _rect(px, w, h, 2, 2, 18, 6, 1, False)
    return make_icon_image(w, h, 2, px)


def write_disk_object(path, obj_type, img1, img2, tooltypes=None, stack=262144):
    tooltypes = tooltypes or []
    # DiskObject header (78 bytes)
    w, h = 48, 36 if obj_type == 3 else 32
    gadget = struct.pack(
        ">IhhhhHHHIIIIIHII",
        0, 0, 0, w, h, 0x0006, 0x0003, 0x0001,
        1, 1, 0, 0, 0, 0, 0, 0
    )
    has_tt = 1 if tooltypes else 0
    has_drawer = 1 if obj_type == 2 else 0
    hdr = struct.pack(">HH", 0xE310, 1) + gadget + struct.pack(
        ">BBIIIIIII",
        obj_type, 0, 0, has_tt, 0x80000000, 0x80000000, has_drawer, 0, stack
    )
    out = bytearray(hdr)
    if has_drawer:
        # DrawerData (56 bytes)
        out += struct.pack(">hhhhBBHIIIhhhhI", 40, 40, 420, 220, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0)
        out += b"\x00" * (56 - 42)
    out += img1
    out += img2
    if has_tt:
        out += struct.pack(">I", (len(tooltypes) + 1) * 4)
        for tt in tooltypes:
            b = tt.encode("latin-1") + b"\x00"
            out += struct.pack(">I", len(b)) + b
    with open(path, "wb") as f:
        f.write(out)


def main():
    if len(sys.argv) < 3:
        sys.exit(1)
    icon_path = sys.argv[1]
    support_dir = sys.argv[2]
    os.makedirs(os.path.dirname(icon_path), exist_ok=True)
    os.makedirs(support_dir, exist_ok=True)

    tooltypes = [
        "SCREEN=WB",
        "WIDTH=800",
        "HEIGHT=600",
        "ZOOM=100",
        "TOOLBAR=YES",
        "TABBEDBARS=YES",
        "WINMENU=YES",
        "FONTDRAWER=Fonts",
        "STACK=262144",
    ]
    write_disk_object(icon_path, 3, draw_aisheet_icon(selected=False), draw_aisheet_icon(selected=True), tooltypes)
    for drawer in ("Fonts", "Samples", "ARexx", "Prefs"):
        os.makedirs(os.path.join(support_dir, drawer), exist_ok=True)
        write_disk_object(os.path.join(support_dir, drawer + ".info"), 2,
                          draw_drawer_icon(selected=False), draw_drawer_icon(selected=True))


if __name__ == "__main__":
    main()
