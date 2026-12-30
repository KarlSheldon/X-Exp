#!/usr/bin/env python3
"""Generate authentic Amiga Workbench .info Tool and Drawer icons (DiskObject) for AmiGimp 3.2."""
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


def draw_amigimp_icon(w=48, h=36, selected=False):
    px = [0] * (w * h)
    # Shadow + artist canvas board
    _rect(px, w, h, 8, 5, 42, 33, 1, True)
    _rect(px, w, h, 4, 2, 38, 30, 3 if selected else 2, True)
    _rect(px, w, h, 4, 2, 38, 30, 1, False)
    # Top GIMP bar
    _rect(px, w, h, 6, 4, 36, 8, 1, True)
    # Palette swatches on left
    _rect(px, w, h, 7, 11, 13, 16, 3 if not selected else 2, True)
    _rect(px, w, h, 7, 11, 13, 16, 1, False)
    _rect(px, w, h, 7, 19, 13, 24, 0, True)
    _rect(px, w, h, 7, 19, 13, 24, 1, False)
    # Diagonal paintbrush across canvas
    for off in (-1, 0, 1):
        _line(px, w, h, 18, 25 + off, 33, 11 + off, 1)
    _line(px, w, h, 18, 25, 33, 11, 3 if not selected else 2)
    _rect(px, w, h, 15, 24, 19, 28, 1, True)
    return px


def draw_drawer_icon(w=48, h=30, selected=False):
    px = [0] * (w * h)
    _rect(px, w, h, 5, 5, 44, 27, 1, True)
    _rect(px, w, h, 2, 2, 18, 6, 3 if selected else 2, True)
    _rect(px, w, h, 2, 2, 18, 6, 1, False)
    _rect(px, w, h, 2, 6, 41, 24, 3 if selected else 0, True)
    _rect(px, w, h, 2, 6, 41, 24, 1, False)
    _line(px, w, h, 3, 7, 40, 7, 2)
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
    icon_out = sys.argv[1] if len(sys.argv) > 1 else "build/amiga/AmiGimp.info"
    support_dir = sys.argv[2] if len(sys.argv) > 2 else "support"

    tooltypes = [
        "SCREEN=WB",
        "WIDTH=1024",
        "HEIGHT=680",
        "TOOLBAR=YES",
        "WINMENU=YES",
        "RIBBON=YES",
        "DOCKS=YES",
        "ENHANCED_SCALING=YES",
        "DPI=96",
        "ZOOM=100",
        "CLIPUNIT=0",
        "AREXX_PORT=AMIGIMP.1",
        "STACK=262144",
    ]
    write_disk_object(icon_out, 3, 48, 36,
                      draw_amigimp_icon(48, 36, False),
                      draw_amigimp_icon(48, 36, True),
                      tooltypes=tooltypes)

    for drawer in ("Brushes", "Palettes", "Samples", "Rexx", "Prefs", "Docs"):
        os.makedirs(os.path.join(support_dir, drawer), exist_ok=True)
        write_disk_object(os.path.join(support_dir, drawer + ".info"), 2, 48, 30,
                          draw_drawer_icon(48, 30, False),
                          draw_drawer_icon(48, 30, True))
    print(f"Generated Workbench icons: {icon_out} and drawer .info files in {support_dir}")


if __name__ == "__main__":
    main()
