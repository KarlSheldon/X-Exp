#!/usr/bin/env python3
"""Generate authentic Amiga Workbench .info Tool and Drawer icons (DiskObject) for AiPage 2.0."""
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


def _line(px, w, h, x0, y0, x1, y1, col):
    dx = abs(x1 - x0)
    sx = 1 if x0 < x1 else -1
    dy = -abs(y1 - y0)
    sy = 1 if y0 < y1 else -1
    err = dx + dy
    while True:
        if 0 <= x0 < w and 0 <= y0 < h:
            px[y0 * w + x0] = col
        if x0 == x1 and y0 == y1:
            break
        e2 = 2 * err
        if e2 >= dy:
            err += dy
            x0 += sx
        if e2 <= dx:
            err += dx
            y0 += sy


def draw_aipage_icon(w=48, h=36, selected=False):
    px = [0] * (w * h)
    # Drop shadow + DTP page sheet
    _rect(px, w, h, 8, 4, 40, 33, 1, True)
    _rect(px, w, h, 5, 1, 37, 30, 3 if selected else 2, True)
    _rect(px, w, h, 5, 1, 37, 30, 1, False)
    # Masthead bar on sheet
    _rect(px, w, h, 8, 4, 34, 9, 3 if not selected else 2, True)
    _rect(px, w, h, 8, 4, 34, 9, 1, False)
    # 2-column DTP layout: left text lines, right graphic box
    for ry in (13, 16, 19, 22, 25):
        _line(px, w, h, 8, ry, 20, ry, 1)
    _rect(px, w, h, 23, 13, 34, 22, 0, True)
    _rect(px, w, h, 23, 13, 34, 22, 1, False)
    _line(px, w, h, 24, 14, 33, 21, 3)
    _line(px, w, h, 33, 14, 24, 21, 3)
    _line(px, w, h, 23, 25, 34, 25, 1)
    return px


def draw_drawer_icon(w=48, h=30, selected=False):
    px = [0] * (w * h)
    _rect(px, w, h, 5, 5, 44, 27, 1, True)
    _rect(px, w, h, 2, 2, 18, 6, 3 if selected else 2, True)
    _rect(px, w, h, 2, 2, 18, 6, 1, False)
    _rect(px, w, h, 2, 6, 41, 24, 3 if selected else 0, True)
    _rect(px, w, h, 2, 6, 41, 24, 1, False)
    _line(px, w, h, 3, 7, 40, 7, 2)
    if selected:
        _rect(px, w, h, 6, 10, 37, 20, 2, False)
    return px


def write_disk_object(out_path, do_type, w, h, pixels_norm, pixels_sel, tooltypes=None, stack=262144):
    magic = 0xE310
    version = 1
    depth = 2
    gadget = struct.pack(
        ">IhhhhHHHIIIIIHI",
        0, 0, 0, w, h,
        0x0006, 0x0003, 1,
        1, 1, 0, 0, 0, 0, 1
    )
    tooltypes_ptr = 1 if tooltypes else 0
    drawer_data_ptr = 1 if do_type == 2 else 0
    disk_obj = struct.pack(">HH", magic, version) + gadget + struct.pack(
        ">BBIIIIIII",
        do_type, 0, 0, tooltypes_ptr,
        0x80000000, 0x80000000, drawer_data_ptr, 0, stack
    )
    assert len(disk_obj) == 78

    out = bytearray(disk_obj)
    if do_type == 2:
        nw = struct.pack(">hhhhBBIIIIIhhhhH", 80, 50, 420, 220, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1)
        out += nw + struct.pack(">ii", 0, 0)
    out += make_icon_image(w, h, depth, pixels_norm)
    out += make_icon_image(w, h, depth, pixels_sel)
    if tooltypes:
        out += struct.pack(">I", (len(tooltypes) + 1) * 4)
        for tt in tooltypes:
            b = tt.encode("latin-1") + b"\x00"
            out += struct.pack(">I", len(b)) + b

    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(out)


def main():
    icon_out = sys.argv[1] if len(sys.argv) > 1 else "build/amiga/AiPage.info"
    support_dir = sys.argv[2] if len(sys.argv) > 2 else "support"

    tooltypes = [
        "SCREEN=WB",
        "WIDTH=960",
        "HEIGHT=680",
        "TABBEDBARS=YES",
        "TOOLBAR=YES",
        "WINMENU=YES",
        "ZOOM=100",
        "DPI=96",
        "CLIPUNIT=0",
        "DOCDRAWER=Documents",
        "GFXDRAWER=ClipArt",
        "FONTDRAWER=Fonts",
        "DICTDRAWER=Dictionaries",
        "REXXDRAWER=Rexx",
        "REXXPORT=AIPAGE.1",
        "LIVESPELL=YES",
        "STACK=262144",
    ]
    write_disk_object(icon_out, 3, 48, 36,
                      draw_aipage_icon(48, 36, False),
                      draw_aipage_icon(48, 36, True),
                      tooltypes=tooltypes)

    for drawer in ("Documents", "ClipArt", "Fonts", "Dictionaries", "Rexx", "Prefs"):
        os.makedirs(os.path.join(support_dir, drawer), exist_ok=True)
        write_disk_object(os.path.join(support_dir, drawer + ".info"), 2, 48, 30,
                          draw_drawer_icon(48, 30, False),
                          draw_drawer_icon(48, 30, True))
    print(f"Generated Workbench icons: {icon_out} and drawer .info files in {support_dir}")


if __name__ == "__main__":
    main()
