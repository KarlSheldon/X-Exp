#!/usr/bin/env python3
"""Generate spec-compliant Amiga Workbench .info Tool and Drawer icons (DiskObject)."""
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


def draw_fw_icon(w=48, h=36, selected=False):
    px = [0] * (w * h)
    # Classic Workbench 4-color: 0=grey, 1=black, 2=white, 3=blue/orange accent
    _rect(px, w, h, 8, 4, 38, 33, 1, True)
    _rect(px, w, h, 5, 1, 35, 30, 3 if selected else 2, True)
    _rect(px, w, h, 5, 1, 35, 30, 1, False)
    # Folded corner
    _rect(px, w, h, 28, 1, 35, 8, 0, True)
    _line(px, w, h, 28, 1, 35, 8, 1)
    _line(px, w, h, 28, 8, 35, 8, 1)
    _line(px, w, h, 28, 1, 28, 8, 1)
    # Text lines on sheet
    for ry in (11, 15, 19, 23):
        _line(px, w, h, 9, ry, 25 if ry != 23 else 20, ry, 1)
    # Mini "AW" badge
    glyph_A = [" ### ", "#   #", "#####", "#   #", "#   #"]
    glyph_W = ["#   #", "#   #", "# # #", "## ##", "#   #"]
    for ry, row in enumerate(glyph_A):
        for rx, ch in enumerate(row):
            if ch == '#':
                px[(4 + ry) * w + (9 + rx)] = 3
    for ry, row in enumerate(glyph_W):
        for rx, ch in enumerate(row):
            if ch == '#':
                px[(4 + ry) * w + (16 + rx)] = 1
    # Fountain pen diagonal
    for d in range(18):
        _line(px, w, h, 27 + d // 2, 26 - d, 29 + d // 2, 26 - d, 3 if not selected else 2)
    _line(px, w, h, 26, 27, 36, 9, 1)
    _line(px, w, h, 29, 27, 39, 9, 1)
    _rect(px, w, h, 25, 27, 27, 29, 1, True)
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
    gadget = struct.pack(">IhhhhHHHIIIIIHI",
        0, 0, 0, w, h,
        0x0006,  # GFLG_GADGIMAGE | GFLG_GADGHIMAGE
        0x0003,  # GACT_RELVERIFY | GACT_IMMEDIATE
        1,       # GTYP_BOOLGADGET
        1, 1, 0, 0, 0, 0, 1)
    default_tool_ptr = 0
    tooltypes_ptr = 1 if tooltypes else 0
    drawer_data_ptr = 1 if do_type == 2 else 0
    disk_obj = struct.pack(">HH", magic, version) + gadget + struct.pack(
        ">BBIIIIIII",
        do_type, 0, default_tool_ptr, tooltypes_ptr,
        0x80000000, 0x80000000, drawer_data_ptr, 0, stack
    )
    assert len(disk_obj) == 78

    # Optional DrawerData (56 bytes: NewWindow(48) + CurrentX(4) + CurrentY(4))
    dd_blob = b""
    if do_type == 2:
        # NewWindow: Left, Top, W, H, DetailPen, BlockPen, IDCMP, Flags, Gadgets, Check, Title, Screen, BitMap, MinW, MinH, MaxW, MaxH, Type
        nw = struct.pack(">hhhhBBIIIII IIhhhhH",
            40, 40, 400, 220, 0, 1, 0, 0x0000100F,
            0, 0, 0, 0, 0, 120, 80, 640, 512, 1)
        assert len(nw) == 48
        dd_blob = nw + struct.pack(">ii", 0, 0)

    img1 = make_icon_image(w, h, depth, pixels_norm)
    img2 = make_icon_image(w, h, depth, pixels_sel)

    tt_blob = bytearray()
    if tooltypes:
        tt_blob += struct.pack(">I", (len(tooltypes) + 1) * 4)
        for tt in tooltypes:
            raw = tt.encode("latin1") + b"\x00"
            tt_blob += struct.pack(">I", len(raw)) + raw

    os.makedirs(os.path.dirname(out_path) or ".", exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(disk_obj)
        f.write(dd_blob)
        f.write(img1)
        f.write(img2)
        f.write(tt_blob)


def main():
    out_tool = sys.argv[1] if len(sys.argv) > 1 else "build/amiga/AiWiter.info"
    drawer_root = sys.argv[2] if len(sys.argv) > 2 else "support"

    write_disk_object(
        out_tool, 3, 48, 36,
        draw_fw_icon(48, 36, False),
        draw_fw_icon(48, 36, True),
        tooltypes=[
            "SCREEN=WB",
            "WIDTH=800",
            "HEIGHT=600",
            "TOOLBAR=YES",
            "ACTIONBAR=YES",
            "FORMATBAR=YES",
            "DRAWBAR=YES",
            "TABBEDBARS=NO",
            "LIVESPELL=YES",
            "WINMENU=YES",
            "DOCDRAWER=Documents",
            "GFXDRAWER=ClipArt",
            "MACRODRAWER=ARexx",
            "FONTDRAWER=Fonts",
            "MAKEBACKUP",
            "STACK=262144",
        ],
        stack=262144,
    )
    print(f"Generated {out_tool}")

    for name in ("Documents", "ClipArt", "Dictionaries", "ARexx", "Prefs", "Docs", "Fonts"):
        p = os.path.join(drawer_root, f"{name}.info")
        write_disk_object(p, 2, 48, 30, draw_drawer_icon(48, 30, False), draw_drawer_icon(48, 30, True), stack=4096)
        print(f"Generated {p}")


if __name__ == "__main__":
    main()
