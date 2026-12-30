#!/usr/bin/env python3
"""Generate a clean spec-compliant Amiga Workbench .info Tool icon (DiskObject)."""
import struct
import sys

def make_icon_image(w, h, depth, pixels):
    # Planar Amiga Image struct: LeftEdge(h), TopEdge(h), Width(h), Height(h),
    # Depth(h), ImageData(I), PlanePick(B), PlaneOnOff(B), NextImage(I)
    row_words = (w + 15) // 16
    row_bytes = row_words * 2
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
    # In .info files, Image header is followed directly by plane data.
    # Amiga icon.library stores ImageHeader (20 bytes) + plane bytes.
    hdr = struct.pack(">hhhhhIBBI", 0, 0, w, h, depth, 1, (1 << depth) - 1, 0, 0)
    return hdr + bytes(planes)

def draw_abasic_icon(w=48, h=36, selected=False):
    # 4-color classic Workbench palette: 0=gray/blue, 1=black, 2=white, 3=orange/blue
    px = [0] * (w * h)
    def rect(x0, y0, x1, y1, col, fill=True):
        for y in range(max(0, y0), min(h, y1 + 1)):
            for x in range(max(0, x0), min(w, x1 + 1)):
                if fill or x in (x0, x1) or y in (y0, y1):
                    px[y * w + x] = col
    # Drop shadow and outer frame
    rect(4, 4, w - 2, h - 2, 1, True)
    rect(1, 1, w - 4, h - 4, 3 if selected else 2, True)
    rect(1, 1, w - 4, h - 4, 1, False)
    # Title bar
    rect(2, 2, w - 5, 8, 3 if not selected else 1, True)
    # Screen interior (blue-accent via black/white/orange grid)
    rect(4, 11, w - 7, h - 7, 1, True)
    # Stylized "AB" emblem + mini prompt
    glyph_A = [
        "  ###  ",
        " #   # ",
        " #   # ",
        " ##### ",
        " #   # ",
        " #   # ",
        " #   # ",
    ]
    glyph_B = [
        " ####  ",
        " #   # ",
        " #   # ",
        " ####  ",
        " #   # ",
        " #   # ",
        " ####  ",
    ]
    for ry, row in enumerate(glyph_A):
        for rx, ch in enumerate(row):
            if ch == '#':
                px[(14 + ry) * w + (11 + rx)] = 2
    for ry, row in enumerate(glyph_B):
        for rx, ch in enumerate(row):
            if ch == '#':
                px[(14 + ry) * w + (21 + rx)] = 3
    # Prompt underscore bar
    rect(11, 24, 32, 25, 2, True)
    return px

def make_info(out_path, tooltypes):
    w, h, depth = 48, 36, 2
    # DiskObject header (78 bytes)
    magic = 0xE310
    version = 1
    # Gadget (44 bytes): NextGadget(I), Left(h), Top(h), W(h), H(h), Flags(H),
    # Activation(H), GadgetType(H), GadgetRender(I), SelectRender(I),
    # GadgetText(I), MutualExclude(I), SpecialInfo(I), GadgetID(H), UserData(I)
    gadget = struct.pack(">IhhhhHHHIIIIIHI",
        0, 0, 0, w, h,
        0x0006,  # GFLG_GADGIMAGE | GFLG_GADGHIMAGE
        0x0003,  # GACT_RELVERIFY | GACT_IMMEDIATE
        1,       # GTYP_BOOLGADGET
        1,       # non-null GadgetRender
        1,       # non-null SelectRender
        0, 0, 0, 0, 1)
    do_type = 3  # WBTOOL
    pad = 0
    default_tool_ptr = 0
    tooltypes_ptr = 1 if tooltypes else 0
    cur_x = 0x80000000
    cur_y = 0x80000000
    drawer_data_ptr = 0
    tool_window_ptr = 0
    stack_size = 262144

    disk_obj = struct.pack(">HH", magic, version) + gadget + struct.pack(
        ">BBIIIIIII",
        do_type, pad, default_tool_ptr, tooltypes_ptr,
        cur_x, cur_y, drawer_data_ptr, tool_window_ptr, stack_size
    )
    assert len(disk_obj) == 78

    img1 = make_icon_image(w, h, depth, draw_abasic_icon(w, h, False))
    img2 = make_icon_image(w, h, depth, draw_abasic_icon(w, h, True))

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
    out = sys.argv[1] if len(sys.argv) > 1 else "ABasiC.info"
    make_info(out, [
        "DISPLAY=AUTO",
        "WIDTH=640",
        "HEIGHT=480",
        "DEPTH=8",
        "STACK=262144",
    ])
    print(f"Generated {out}")
