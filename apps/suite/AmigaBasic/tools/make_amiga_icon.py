#!/usr/bin/env python3
"""Generate a classic 4-color Amiga Workbench .info Tool icon for AmigaBasic."""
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

def draw_amigabasic_icon(w=48, h=36, selected=False):
    px = [0] * (w * h)
    def rect(x0, y0, x1, y1, col, fill=True):
        for y in range(max(0, y0), min(h, y1 + 1)):
            for x in range(max(0, x0), min(w, x1 + 1)):
                if fill or x in (x0, x1) or y in (y0, y1):
                    px[y * w + x] = col
    # Shadow + window body
    rect(4, 4, w - 2, h - 2, 1, True)
    rect(1, 1, w - 4, h - 4, 3 if selected else 2, True)
    rect(1, 1, w - 4, h - 4, 1, False)
    # Title bar
    rect(2, 2, w - 5, 8, 3 if not selected else 1, True)
    # Dark interior representing AmigaBasic editor/Ok window
    rect(4, 11, w - 7, h - 7, 1, True)
    # Stylized "AmB" emblem
    glyph_A = [
        " ### ",
        "#   #",
        "#####",
        "#   #",
        "#   #",
    ]
    glyph_m = [
        "     ",
        "## ##",
        "# # #",
        "#   #",
        "#   #",
    ]
    glyph_B = [
        "#### ",
        "#   #",
        "#### ",
        "#   #",
        "#### ",
    ]
    def blit(glyph, ox, oy, col):
        for ry, row in enumerate(glyph):
            for rx, ch in enumerate(row):
                if ch == '#':
                    px[(oy + ry) * w + (ox + rx)] = col
    blit(glyph_A, 9,  14, 2)
    blit(glyph_m, 16, 14, 3)
    blit(glyph_B, 23, 14, 2)
    # Prompt bar + split line
    rect(6, 22, w - 9, 22, 2, True)
    rect(9, 25, 29, 26, 3, True)
    return px

def make_info(out_path, tooltypes):
    w, h, depth = 48, 36, 2
    magic = 0xE310
    version = 1
    gadget = struct.pack(">IhhhhHHHIIIIIHI",
        0, 0, 0, w, h,
        0x0006,  # GFLG_GADGIMAGE | GFLG_GADGHIMAGE
        0x0003,  # GACT_RELVERIFY | GACT_IMMEDIATE
        1,       # GTYP_BOOLGADGET
        1, 1,
        0, 0, 0, 0, 1)
    disk_obj = struct.pack(">HH", magic, version) + gadget + struct.pack(
        ">BBIIIIIII",
        3, 0, 0, 1 if tooltypes else 0,
        0x80000000, 0x80000000, 0, 0, 262144
    )
    assert len(disk_obj) == 78

    img1 = make_icon_image(w, h, depth, draw_amigabasic_icon(w, h, False))
    img2 = make_icon_image(w, h, depth, draw_amigabasic_icon(w, h, True))

    tt_blob = bytearray()
    if tooltypes:
        tt_blob += struct.pack(">I", (len(tooltypes) + 1) * 4)
        for tt in tooltypes:
            raw = tt.encode("latin1") + b"\x00"
            tt_blob += struct.pack(">I", len(raw)) + raw

    with open(out_path, "wb") as f:
        f.write(disk_obj)
        f.write(img1)
        f.write(img2)
        f.write(tt_blob)

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "AmigaBasic.info"
    make_info(out, [
        "DISPLAY=AUTO",
        "WIDTH=640",
        "HEIGHT=480",
        "DEPTH=8",
        "STACK=262144",
    ])
    print(f"Generated {out}")
