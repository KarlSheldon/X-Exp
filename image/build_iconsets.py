#!/usr/bin/env python3
"""
Clean-room 9-style Amiga / Retro OS Icon Set Generator for AmI x64 v0.7.

Generates 9 complete, original icon sets (each with 16 canonical dual-state
Normal + Selected 40x36 ARGB FORM ICON .info files + manifest.txt) into:
  SYS:Prefs/Presets/IconSets/<slug>/

All artwork is 100% procedurally authored clean-room pixel art (free of
proprietary AmigaOS, Apple, Microsoft, Be, NeXT, MagicWB, GlowIcons, or
GNOME/AROS Gorilla assets).
"""
import os
import struct
from PIL import Image, ImageDraw

W, H = 40, 36

ROLES = [
    ("disk",         1),  # WBDISK
    ("ramdisk",      1),  # WBDISK
    ("gdrive",       1),  # WBDISK
    ("drawer",       2),  # WBDRAWER
    ("drawer_prefs", 2),  # WBDRAWER
    ("drawer_tools", 2),  # WBDRAWER
    ("trashcan",     5),  # WBGARBAGE
    ("shell",        3),  # WBTOOL
    ("web",          3),  # WBTOOL
    ("prefs",        3),  # WBTOOL
    ("tool",         3),  # WBTOOL
    ("dev",          3),  # WBTOOL
    ("media",        3),  # WBTOOL
    ("doc",          4),  # WBPROJECT
    ("doc_img",      4),  # WBPROJECT
    ("doc_audio",    4),  # WBPROJECT
]

ICONSETS = [
    ("os13",    "AmigaOS 1.3",            "Classic 4-color blue/white/orange/black flat Workbench 1.3 style"),
    ("os20",    "AmigaOS 2.0",            "Crisp 4-color grey/white/black/blue embossed Workbench 2.0 style"),
    ("os31",    "AmigaOS 3.1 (MagicWB)",  "8-color shaded slate, steel-blue & peach MagicWB-inspired style"),
    ("os32",    "AmigaOS 3.2 (GlowIcons)","Vibrant 32-bit gradients with warm amber selection glow"),
    ("os4",     "AmigaOS 4 (Glossy)",     "Glossy sapphire/cyan ARGB icons with curved specular sheen"),
    ("mac",     "Mac OS (Aqua/Finder)",   "Brushed aluminum drives, glossy Aqua folders & mesh trash"),
    ("windows", "Windows (Explorer)",     "Golden manila folders, 3D silver drives & recycling bin"),
    ("beos",    "BeOS (Isometric)",       "Isometric tilted warm-gold, teal & RGB-accent workstation icons"),
    ("next",    "NeXTSTEP (Mono 3D)",     "Monochrome grayscale 3D workstation tiles & NeXT cube drives"),
]


def _wbe16(v): return struct.pack(">H", v & 0xFFFF)
def _wbe32(v): return struct.pack(">I", v & 0xFFFFFFFF)


def _blend(c1, c2, t):
    t = max(0.0, min(1.0, t))
    return tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3))


def _rgba(c, a=255):
    if len(c) == 4:
        return c
    return (c[0], c[1], c[2], a)


def _vgrad_rect(im, box, top_c, bot_c, outline=None, radius=0):
    x0, y0, x1, y1 = box
    dr = ImageDraw.Draw(im)
    if radius > 0:
        mask = Image.new("L", (W, H), 0)
        ImageDraw.Draw(mask).rounded_rectangle([x0, y0, x1, y1], radius=radius, fill=255)
        grad = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        gd = ImageDraw.Draw(grad)
        hh = max(1, y1 - y0)
        for y in range(y0, y1 + 1):
            col = _rgba(_blend(top_c, bot_c, (y - y0) / hh))
            gd.line([(x0, y), (x1, y)], fill=col)
        im.paste(grad, (0, 0), mask)
        if outline is not None:
            dr.rounded_rectangle([x0, y0, x1, y1], radius=radius, outline=_rgba(outline))
    else:
        hh = max(1, y1 - y0)
        for y in range(y0, y1 + 1):
            col = _rgba(_blend(top_c, bot_c, (y - y0) / hh))
            dr.line([(x0, y), (x1, y)], fill=col)
        if outline is not None:
            dr.rectangle([x0, y0, x1, y1], outline=_rgba(outline))


def _bevel(dr, x0, y0, x1, y1, hi, lo):
    dr.line([(x0, y0), (x1, y0)], fill=_rgba(hi))
    dr.line([(x0, y0), (x0, y1)], fill=_rgba(hi))
    dr.line([(x0, y1), (x1, y1)], fill=_rgba(lo))
    dr.line([(x1, y0), (x1, y1)], fill=_rgba(lo))


def _dither_rect(im, box, c1, c2):
    x0, y0, x1, y1 = box
    px = im.load()
    a1, a2 = _rgba(c1), _rgba(c2)
    for y in range(max(0, y0), min(H, y1 + 1)):
        for x in range(max(0, x0), min(W, x1 + 1)):
            px[x, y] = a1 if ((x + y) & 1) == 0 else a2


def _add_shadow(im, x0, y0, x1, y1, alpha=70):
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([x0, y0, x1, y1], fill=(0, 0, 0, alpha))
    return Image.alpha_composite(sh, im)


def _add_glow(im, col, strength=170):
    """Add soft outer glow halo behind non-transparent pixels."""
    a = im.split()[3]
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    op = out.load()
    ap = a.load()
    r, g, b = col[0], col[1], col[2]
    for y in range(H):
        for x in range(W):
            if ap[x, y] > 40:
                continue
            dmin = 99
            for dy in (-2, -1, 0, 1, 2):
                ny = y + dy
                if 0 <= ny < H:
                    for dx in (-2, -1, 0, 1, 2):
                        nx = x + dx
                        if 0 <= nx < W and ap[nx, ny] > 120:
                            d = abs(dx) + abs(dy)
                            if d < dmin:
                                dmin = d
            if dmin == 1:
                op[x, y] = (r, g, b, strength)
            elif dmin == 2:
                op[x, y] = (r, g, b, strength // 2)
    return Image.alpha_composite(out, im)


def _encode_icon_info(wb_type, nrm_im, sel_im):
    def to_argb(im):
        px = bytearray()
        data = im.get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata()
        for r, g, b, a in data:
            px += bytes([a, r, g, b])
        return bytes(px)

    nrm_argb = to_argb(nrm_im)
    sel_argb = to_argb(sel_im)
    hdr = bytearray(78)
    hdr[0:2] = _wbe16(0xE310)
    hdr[2:4] = _wbe16(1)
    hdr[12:14] = _wbe16(W)
    hdr[14:16] = _wbe16(H)
    hdr[48] = wb_type
    hdr[58:62] = _wbe32(0x80000000)
    hdr[62:66] = _wbe32(0x80000000)
    hdr[66:70] = _wbe32(1 if wb_type in (1, 2, 5) else 0)
    hdr[74:78] = _wbe32(16384)
    out = bytes(hdr)
    if wb_type in (1, 2, 5):
        dd = bytearray(56)
        dd[0:2] = _wbe16(80)
        dd[2:4] = _wbe16(60)
        dd[4:6] = _wbe16(460)
        dd[6:8] = _wbe16(290)
        dd[50:54] = _wbe32(1)
        out += bytes(dd)
    argb_payload = nrm_argb + sel_argb
    face_payload = _wbe16(W) + _wbe16(H) + bytes([2, 0]) + _wbe16(0x0101) + _wbe32(0)
    form_sz = 4 + (8 + len(face_payload)) + (8 + len(argb_payload))
    out += b"FORM" + _wbe32(form_sz) + b"ICON"
    out += b"FACE" + _wbe32(len(face_payload)) + face_payload
    out += b"ARGB" + _wbe32(len(argb_payload)) + argb_payload
    return out


# ==================== Shared Role Motif Helper ====================
def _draw_motif(dr, role, cx, cy, fg, acc, bg=None):
    """Draw a tiny, unmistakable emblem centered at (cx, cy)."""
    if role == "ramdisk":
        dr.rectangle([cx - 6, cy - 3, cx + 6, cy + 3], fill=_rgba(fg), outline=_rgba(acc))
        for dx in (-4, -1, 2):
            dr.rectangle([cx + dx, cy - 1, cx + dx + 1, cy + 1], fill=_rgba(acc))
    elif role == "gdrive":
        dr.ellipse([cx - 6, cy - 1, cx, cy + 4], fill=_rgba(fg))
        dr.ellipse([cx - 3, cy - 4, cx + 3, cy + 2], fill=_rgba(fg))
        dr.ellipse([cx, cy - 1, cx + 6, cy + 4], fill=_rgba(fg))
        dr.rectangle([cx - 4, cy + 1, cx + 4, cy + 4], fill=_rgba(fg))
    elif role == "drawer_prefs":
        # Mini slider bars
        for i, off in enumerate((-3, 0, 3)):
            y = cy - 3 + i * 3
            dr.line([(cx - 5, y), (cx + 5, y)], fill=_rgba(fg))
            dr.rectangle([cx + off - 1, y - 1, cx + off + 1, y + 1], fill=_rgba(acc))
    elif role == "drawer_tools":
        # Wrench-like diagonal
        dr.line([(cx - 4, cy + 3), (cx + 3, cy - 3)], fill=_rgba(fg), width=2)
        dr.ellipse([cx + 2, cy - 5, cx + 6, cy - 1], fill=_rgba(acc))
        dr.ellipse([cx - 6, cy + 1, cx - 2, cy + 5], fill=_rgba(acc))
    elif role == "shell":
        dr.text((cx - 5, cy - 5), ">_", fill=_rgba(fg))
    elif role == "web":
        dr.ellipse([cx - 5, cy - 5, cx + 5, cy + 5], outline=_rgba(fg), fill=_rgba(acc) if bg is None else _rgba(bg))
        dr.ellipse([cx - 2, cy - 5, cx + 2, cy + 5], outline=_rgba(fg))
        dr.line([(cx - 5, cy), (cx + 5, cy)], fill=_rgba(fg))
    elif role == "prefs":
        dr.ellipse([cx - 4, cy - 4, cx + 4, cy + 4], outline=_rgba(fg), width=2)
        dr.rectangle([cx - 1, cy - 6, cx + 1, cy + 6], fill=_rgba(fg))
        dr.rectangle([cx - 6, cy - 1, cx + 6, cy + 1], fill=_rgba(fg))
        dr.ellipse([cx - 2, cy - 2, cx + 2, cy + 2], fill=_rgba(acc))
    elif role == "dev":
        # Angle brackets </>
        dr.line([(cx - 2, cy - 3), (cx - 5, cy), (cx - 2, cy + 3)], fill=_rgba(fg))
        dr.line([(cx + 2, cy - 3), (cx + 5, cy), (cx + 2, cy + 3)], fill=_rgba(fg))
        dr.line([(cx + 1, cy - 4), (cx - 1, cy + 4)], fill=_rgba(acc))
    elif role == "tool":
        # Classic crisp wrench tool glyph
        dr.line([(cx - 5, cy + 4), (cx + 2, cy - 3)], fill=_rgba(fg), width=2)
        dr.ellipse([cx + 1, cy - 5, cx + 6, cy], outline=_rgba(fg), fill=_rgba(acc), width=1)
        dr.line([(cx + 3, cy - 4), (cx + 6, cy - 1)], fill=_rgba(bg if bg is not None else acc))
        dr.ellipse([cx - 6, cy + 2, cx - 2, cy + 6], fill=_rgba(fg))
    elif role == "media":
        dr.polygon([(cx - 3, cy - 4), (cx + 4, cy), (cx - 3, cy + 4)], fill=_rgba(fg))
    elif role == "doc_img":
        dr.polygon([(cx - 6, cy + 4), (cx - 2, cy - 1), (cx + 1, cy + 2), (cx + 3, cy), (cx + 6, cy + 4)], fill=_rgba(acc))
        dr.ellipse([cx - 5, cy - 4, cx - 2, cy - 1], fill=_rgba(fg))
    elif role == "doc_audio":
        dr.line([(cx - 2, cy + 2), (cx - 2, cy - 4), (cx + 4, cy - 5), (cx + 4, cy + 1)], fill=_rgba(fg), width=2)
        dr.ellipse([cx - 5, cy + 1, cx - 1, cy + 4], fill=_rgba(acc))
        dr.ellipse([cx + 1, cy, cx + 5, cy + 3], fill=_rgba(acc))


# ==================== 0. AmigaOS 1.3 (4-color Flat Blue/White/Orange/Black) ====================
def render_os13(role, sel):
    BLU, WHT, BLK, ORG = (0, 85, 170, 255), (255, 255, 255, 255), (0, 0, 0, 255), (255, 136, 0, 255)
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)
    if role in ("disk", "ramdisk", "gdrive"):
        # Classic Workbench 1.3 3.5" floppy disk
        body = ORG if sel else WHT
        dr.rectangle([6, 3, 33, 32], fill=body, outline=BLK)
        dr.rectangle([30, 3, 33, 6], fill=BLU)  # notched corner
        dr.rectangle([11, 3, 27, 13], fill=BLK)
        dr.rectangle([14, 4, 21, 12], fill=WHT if not sel else ORG)  # shutter
        dr.rectangle([10, 17, 29, 30], fill=ORG if not sel else WHT, outline=BLK)
        if role == "ramdisk":
            _dither_rect(im, (11, 18, 28, 29), WHT, ORG)
            dr.rectangle([13, 21, 26, 26], fill=BLU, outline=BLK)
        elif role == "gdrive":
            _draw_motif(dr, "gdrive", 20, 23, BLU, ORG)
        else:
            dr.line([(13, 21), (26, 21)], fill=BLK)
            dr.line([(13, 25), (23, 25)], fill=BLU)
    elif role.startswith("drawer"):
        # Flat WB 1.3 blue/orange drawer (swaps to open orange drawer on select)
        if not sel:
            dr.rectangle([3, 7, 36, 29], fill=WHT, outline=BLK)
            dr.rectangle([5, 9, 34, 13], fill=ORG)
            dr.rectangle([5, 14, 34, 27], fill=BLU, outline=WHT)
            if role == "drawer":
                dr.rectangle([15, 19, 24, 22], fill=ORG, outline=BLK)
            else:
                _draw_motif(dr, role, 20, 20, WHT, ORG)
        else:
            dr.rectangle([3, 7, 36, 21], fill=BLU, outline=BLK)
            dr.rectangle([8, 4, 30, 14], fill=WHT, outline=BLK)
            dr.rectangle([2, 16, 37, 31], fill=ORG, outline=BLK)
            dr.rectangle([14, 22, 25, 25], fill=WHT, outline=BLK)
    elif role == "trashcan":
        dr.rectangle([10, 10, 29, 32], fill=ORG if sel else WHT, outline=BLK)
        for x in (14, 19, 24):
            dr.line([(x, 14), (x, 29)], fill=BLK)
        lid_y = 2 if sel else 7
        dr.rectangle([8, lid_y, 31, lid_y + 3], fill=ORG, outline=BLK)
        dr.rectangle([16, lid_y - 2, 23, lid_y], fill=WHT, outline=BLK)
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        dr.rectangle([4, 5, 35, 30], fill=BLK if role == "shell" else (ORG if sel else WHT), outline=BLK)
        dr.rectangle([6, 7, 33, 11], fill=ORG if not sel else WHT)
        if role == "shell":
            dr.rectangle([6, 12, 33, 28], fill=BLU)
            dr.rectangle([8, 16, 14, 17], fill=ORG)
            dr.rectangle([16, 16, 21, 22], fill=ORG)
        else:
            dr.rectangle([6, 12, 33, 28], fill=BLU if not sel else ORG)
            _draw_motif(dr, role, 20, 20, WHT, ORG if not sel else BLU, bg=BLU if not sel else ORG)
    else:
        # Flat WB 1.3 document
        dr.rectangle([7, 3, 32, 32], fill=ORG if sel else WHT, outline=BLK)
        dr.polygon([(25, 3), (32, 3), (32, 10)], fill=BLU)
        dr.line([(25, 3), (25, 10), (32, 10)], fill=BLK)
        dr.rectangle([10, 7, 22, 12], fill=BLU if not sel else WHT)
        for y in (16, 20, 24, 28):
            dr.line([(10, y), (29, y)], fill=BLK)
        if role != "doc":
            _draw_motif(dr, role, 20, 22, BLU, ORG)
    if sel:
        dr.rectangle([1, 1, W - 2, H - 2], outline=ORG)
    return im


# ==================== 1. AmigaOS 2.0 (4-color Embossed Grey/White/Black/Blue) ====================
def render_os20(role, sel):
    GRY, BLK, WHT, BLU = (170, 170, 170, 255), (0, 0, 0, 255), (255, 255, 255, 255), (102, 136, 187, 255)
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)
    if role in ("disk", "ramdisk", "gdrive"):
        dr.rectangle([3, 9, 36, 29], fill=GRY, outline=BLK)
        _bevel(dr, 4, 10, 35, 28, WHT, BLK)
        dr.rectangle([6, 12, 33, 21], fill=BLU if not sel else WHT, outline=BLK)
        dr.rectangle([8, 24, 22, 26], fill=BLK)
        dr.rectangle([28, 23, 33, 26], fill=WHT if sel else BLU, outline=BLK)
        if role == "ramdisk":
            dr.rectangle([10, 14, 29, 19], fill=WHT, outline=BLK)
            for dx in (13, 18, 23):
                dr.rectangle([dx, 15, dx + 2, 17], fill=BLU)
        elif role == "gdrive":
            _draw_motif(dr, "gdrive", 20, 16, WHT, BLK)
    elif role.startswith("drawer"):
        if not sel:
            dr.rectangle([3, 8, 36, 29], fill=GRY, outline=BLK)
            _bevel(dr, 4, 9, 35, 28, WHT, BLK)
            dr.rectangle([5, 11, 34, 13], fill=BLK)
            dr.rectangle([5, 14, 34, 26], fill=BLU if role != "drawer" else GRY)
            _bevel(dr, 5, 14, 34, 26, BLK, WHT)
            if role == "drawer":
                dr.rectangle([15, 18, 24, 22], fill=WHT, outline=BLK)
                dr.rectangle([16, 19, 23, 21], fill=GRY)
            else:
                _draw_motif(dr, role, 20, 20, WHT, BLK)
        else:
            dr.rectangle([4, 8, 35, 18], fill=BLU, outline=BLK)
            dr.rectangle([9, 4, 29, 14], fill=WHT, outline=BLK)
            dr.line([(12, 8), (26, 8)], fill=BLK)
            dr.rectangle([2, 16, 37, 31], fill=GRY, outline=BLK)
            _bevel(dr, 3, 17, 36, 30, WHT, BLK)
            dr.rectangle([14, 22, 25, 25], fill=WHT, outline=BLK)
    elif role == "trashcan":
        dr.rectangle([10, 10, 29, 31], fill=GRY, outline=BLK)
        _bevel(dr, 11, 11, 28, 30, WHT, BLK)
        for x in (14, 19, 24):
            dr.line([(x, 14), (x, 28)], fill=BLK)
            dr.line([(x + 1, 14), (x + 1, 28)], fill=WHT)
        ly = 2 if sel else 7
        dr.rectangle([8, ly, 31, ly + 3], fill=BLU if sel else GRY, outline=BLK)
        _bevel(dr, 9, ly + 1, 30, ly + 2, WHT, BLK)
        dr.rectangle([16, ly - 2, 23, ly], fill=GRY, outline=BLK)
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        dr.rectangle([4, 5, 35, 30], fill=GRY, outline=BLK)
        _bevel(dr, 5, 6, 34, 29, WHT, BLK)
        dr.rectangle([6, 7, 33, 12], fill=BLU if not sel else BLK)
        dr.rectangle([7, 14, 32, 27], fill=BLK if role == "shell" else WHT, outline=BLK)
        if role == "shell":
            _draw_motif(dr, "shell", 16, 20, WHT, BLU)
        else:
            _draw_motif(dr, role, 20, 20, BLK, BLU, bg=WHT)
    else:
        dr.rectangle([7, 3, 32, 32], fill=WHT if not sel else BLU, outline=BLK)
        _bevel(dr, 8, 4, 31, 31, WHT, GRY)
        dr.polygon([(25, 3), (32, 10), (25, 10)], fill=GRY, outline=BLK)
        dr.rectangle([10, 7, 22, 12], fill=BLU if not sel else WHT)
        for y in (16, 20, 24, 28):
            dr.line([(10, y), (29, y)], fill=BLK)
        if role != "doc":
            _draw_motif(dr, role, 20, 22, BLK, BLU)
    if sel:
        _bevel(dr, 1, 1, W - 2, H - 2, BLK, WHT)
    return im


# ==================== 2. AmigaOS 3.1 (MagicWB 8-color Dithered Slate/Peach/Blue) ====================
def render_os31(role, sel):
    BG, BLK, WHT, BLU = (149, 149, 149, 255), (16, 16, 16, 255), (255, 255, 255, 255), (59, 103, 162, 255)
    DKG, LTK, PCH, GLD = (123, 123, 123, 255), (175, 175, 175, 255), (232, 184, 152, 255), (229, 163, 106, 255)
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)
    if role in ("disk", "ramdisk", "gdrive"):
        _dither_rect(im, (3, 9, 36, 29), LTK, BG)
        dr.rectangle([3, 9, 36, 29], outline=BLK)
        _bevel(dr, 4, 10, 35, 28, WHT, DKG)
        top_c = GLD if (sel or role == "ramdisk") else BLU
        dr.rectangle([5, 12, 34, 21], fill=top_c, outline=BLK)
        dr.line([(6, 13), (33, 13)], fill=WHT)
        dr.rectangle([8, 24, 23, 26], fill=BLK)
        dr.rectangle([28, 23, 33, 26], fill=PCH if sel else (106, 166, 126, 255), outline=BLK)
        if role == "ramdisk":
            _draw_motif(dr, "ramdisk", 20, 16, WHT, BLK)
        elif role == "gdrive":
            _draw_motif(dr, "gdrive", 20, 16, WHT, PCH)
    elif role.startswith("drawer"):
        if not sel:
            _dither_rect(im, (3, 8, 36, 29), BG, DKG)
            dr.rectangle([3, 8, 36, 29], outline=BLK)
            _bevel(dr, 4, 9, 35, 28, WHT, BLK)
            dr.rectangle([5, 10, 34, 13], fill=BLU)
            dr.rectangle([6, 14, 33, 26], fill=PCH if role == "drawer_prefs" else (BLU if role == "drawer_tools" else LTK), outline=DKG)
            _bevel(dr, 6, 14, 33, 26, WHT, DKG)
            if role == "drawer":
                dr.rectangle([14, 18, 25, 22], fill=BLK)
                dr.rectangle([15, 19, 24, 21], fill=PCH)
            else:
                _draw_motif(dr, role, 20, 20, BLK if role == "drawer_prefs" else WHT, GLD)
        else:
            dr.rectangle([4, 8, 35, 18], fill=BLU, outline=BLK)
            dr.rectangle([8, 4, 30, 15], fill=WHT, outline=BLK)
            dr.rectangle([11, 7, 25, 9], fill=PCH)
            _dither_rect(im, (2, 16, 37, 31), PCH, GLD)
            dr.rectangle([2, 16, 37, 31], outline=BLK)
            _bevel(dr, 3, 17, 36, 30, WHT, DKG)
            dr.rectangle([14, 22, 25, 25], fill=BLK)
            dr.rectangle([15, 23, 24, 24], fill=WHT)
    elif role == "trashcan":
        _dither_rect(im, (10, 10, 29, 31), LTK, DKG)
        dr.rectangle([10, 10, 29, 31], outline=BLK)
        _bevel(dr, 11, 11, 28, 30, WHT, BLK)
        for x in (14, 19, 24):
            dr.line([(x, 14), (x, 28)], fill=DKG)
            dr.line([(x + 1, 14), (x + 1, 28)], fill=WHT)
        ly = 3 if sel else 7
        dr.rectangle([8, ly, 31, ly + 3], fill=GLD if sel else BLU, outline=BLK)
        dr.rectangle([16, ly - 2, 23, ly], fill=LTK, outline=BLK)
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        _dither_rect(im, (4, 5, 35, 30), LTK, BG)
        dr.rectangle([4, 5, 35, 30], outline=BLK)
        _bevel(dr, 5, 6, 34, 29, WHT, DKG)
        dr.rectangle([6, 7, 33, 12], fill=GLD if sel else BLU)
        face = BLK if role == "shell" else (PCH if role in ("prefs", "tool") else BLU)
        dr.rectangle([7, 14, 32, 27], fill=face, outline=BLK)
        _draw_motif(dr, role, 20, 20, WHT, GLD if role == "shell" else BLK, bg=face)
    else:
        dr.rectangle([7, 3, 32, 32], fill=WHT if not sel else PCH, outline=BLK)
        _bevel(dr, 8, 4, 31, 31, WHT, DKG)
        dr.polygon([(25, 3), (32, 10), (25, 10)], fill=LTK, outline=BLK)
        hdr = PCH if role == "doc_img" else (GLD if role == "doc_audio" else BLU)
        dr.rectangle([10, 7, 22, 12], fill=hdr)
        for y in (16, 20, 24, 28):
            dr.line([(10, y), (29, y)], fill=DKG)
        if role != "doc":
            _draw_motif(dr, role, 20, 22, BLU, GLD)
    if sel:
        dr.rectangle([1, 1, W - 2, H - 2], outline=PCH)
    return im


# ==================== 3. AmigaOS 3.2 (GlowIcons 32-bit Gradients + Amber Glow) ====================
def render_os32(role, sel):
    BLK = (24, 32, 48, 255)
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    if role in ("disk", "ramdisk", "gdrive"):
        _vgrad_rect(im, (3, 9, 36, 29), (225, 232, 242), (135, 148, 168), outline=BLK, radius=3)
        if role == "ramdisk":
            _vgrad_rect(im, (5, 11, 34, 21), (255, 210, 95), (218, 142, 32), radius=1)
        elif role == "gdrive":
            _vgrad_rect(im, (5, 11, 34, 21), (95, 180, 250), (42, 112, 215), radius=1)
        else:
            _vgrad_rect(im, (5, 11, 34, 21), (110, 165, 235), (45, 92, 168), radius=1)
        dr = ImageDraw.Draw(im)
        dr.rectangle([8, 24, 23, 26], fill=(64, 72, 86, 255))
        dr.rectangle([28, 23, 33, 26], fill=(255, 215, 65, 255) if sel else (72, 205, 95, 255), outline=BLK)
        if role in ("ramdisk", "gdrive"):
            _draw_motif(dr, role, 20, 16, (255, 255, 255), (40, 75, 130))
    elif role.startswith("drawer"):
        top_c, bot_c = ((255, 215, 115), (215, 145, 35)) if role == "drawer_prefs" else (
            ((120, 205, 160), (45, 140, 95)) if role == "drawer_tools" else ((125, 175, 240), (52, 96, 170))
        )
        dr = ImageDraw.Draw(im)
        if not sel:
            _vgrad_rect(im, (3, 8, 36, 29), top_c, bot_c, outline=BLK, radius=3)
            _vgrad_rect(im, (5, 13, 34, 26), (235, 238, 244), (175, 182, 195), outline=(90, 102, 120), radius=1)
            if role == "drawer":
                dr.rectangle([15, 18, 24, 21], fill=(245, 190, 62, 255), outline=BLK)
            else:
                _draw_motif(dr, role, 20, 19, (40, 60, 95), (235, 145, 30))
        else:
            _vgrad_rect(im, (3, 8, 36, 20), top_c, bot_c, outline=BLK, radius=2)
            _vgrad_rect(im, (8, 4, 30, 15), (255, 255, 255), (218, 226, 238), outline=(90, 100, 120))
            _vgrad_rect(im, (2, 16, 37, 31), (238, 242, 248), (168, 178, 194), outline=BLK, radius=2)
            dr.rectangle([14, 22, 25, 25], fill=(255, 205, 70, 255), outline=BLK)
    elif role == "trashcan":
        _vgrad_rect(im, (10, 10, 29, 31), (225, 230, 238), (138, 146, 160), outline=BLK, radius=2)
        dr = ImageDraw.Draw(im)
        for x in (14, 19, 24):
            dr.line([(x, 14), (x, 28)], fill=(96, 105, 122, 255), width=2)
        ly = 2 if sel else 7
        _vgrad_rect(im, (8, ly, 31, ly + 4), (130, 180, 245) if not sel else (255, 130, 90),
                    (52, 96, 170) if not sel else (210, 65, 40), outline=BLK, radius=2)
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        acc_map = {
            "shell": ((40, 88, 158), (18, 45, 92)),
            "web":   ((66, 165, 245), (30, 100, 195)),
            "prefs": ((248, 175, 72), (205, 112, 28)),
            "tool":  ((95, 200, 130), (42, 138, 76)),
            "dev":   ((155, 120, 230), (92, 60, 175)),
            "media": ((242, 108, 92), (188, 52, 42)),
        }
        _vgrad_rect(im, (4, 5, 35, 30), (232, 236, 244), (156, 166, 182), outline=BLK, radius=3)
        _vgrad_rect(im, (6, 7, 33, 12), (82, 138, 210), (42, 82, 148), radius=1)
        tc, bc = acc_map[role]
        _vgrad_rect(im, (7, 14, 32, 27), tc, bc, outline=BLK, radius=2)
        dr = ImageDraw.Draw(im)
        _draw_motif(dr, role, 20, 20, (255, 255, 255), (255, 220, 80), bg=tc)
    else:
        _vgrad_rect(im, (7, 3, 32, 32), (255, 255, 255), (222, 228, 238), outline=BLK, radius=2)
        dr = ImageDraw.Draw(im)
        dr.polygon([(25, 3), (32, 10), (25, 10)], fill=(182, 192, 210, 255), outline=BLK)
        sc = (225, 82, 68) if role == "doc_img" else ((65, 182, 102) if role == "doc_audio" else (68, 128, 210))
        _vgrad_rect(im, (10, 7, 23, 12), sc, _blend(sc, (0, 0, 0), 0.35), radius=1)
        for y in (16, 20, 24, 28):
            dr.line([(10, y), (29, y)], fill=(120, 132, 152, 255))
        if role != "doc":
            _draw_motif(dr, role, 20, 22, (48, 86, 150), (242, 158, 42))
    im = _add_shadow(im, 5, 27, 35, 34, 55)
    if sel:
        im = _add_glow(im, (255, 195, 45), 210)
    return im


# ==================== 4. AmigaOS 4 (Glossy Sapphire/Cyan/Specular) ====================
def render_os4(role, sel):
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    OUT = (16, 36, 72, 255)
    if role in ("disk", "ramdisk", "gdrive"):
        _vgrad_rect(im, (3, 9, 36, 29), (242, 248, 255), (150, 170, 202), outline=OUT, radius=5)
        tc, bc = ((255, 200, 70), (218, 128, 20)) if role == "ramdisk" else (
            ((80, 195, 255), (25, 105, 210)) if role == "gdrive" else ((60, 145, 245), (18, 62, 158))
        )
        _vgrad_rect(im, (5, 11, 34, 21), tc, bc, radius=3)
        dr = ImageDraw.Draw(im)
        # Curved top specular sheen
        dr.rounded_rectangle([6, 11, 33, 15], radius=2, fill=(255, 255, 255, 95))
        # Red/white Boing corner badge on disk
        if role == "disk":
            dr.ellipse([26, 13, 33, 20], fill=(225, 38, 38, 255), outline=(255, 255, 255, 255))
            dr.rectangle([28, 15, 30, 17], fill=(255, 255, 255, 255))
        else:
            _draw_motif(dr, role, 20, 16, (255, 255, 255), (16, 48, 108))
        dr.ellipse([29, 23, 33, 27], fill=(60, 235, 255, 255) if sel else (60, 225, 120, 255))
    elif role.startswith("drawer"):
        tc, bc = ((80, 165, 250), (22, 72, 165)) if not sel else ((110, 205, 255), (38, 112, 215))
        if role == "drawer_prefs":
            tc, bc = (255, 188, 72), (210, 105, 22)
        elif role == "drawer_tools":
            tc, bc = (70, 210, 180), (22, 128, 118)
        _vgrad_rect(im, (3, 7, 36, 29), tc, bc, outline=OUT, radius=5)
        dr = ImageDraw.Draw(im)
        dr.rounded_rectangle([5, 8, 34, 15], radius=3, fill=(255, 255, 255, 95))
        _vgrad_rect(im, (6, 16, 33, 26), (235, 244, 255), (168, 192, 228), radius=2)
        if role == "drawer":
            dr.ellipse([17, 19, 23, 23], fill=(255, 198, 60, 255), outline=OUT)
        else:
            _draw_motif(dr, role, 20, 20, (20, 62, 145), (255, 168, 35))
    elif role == "trashcan":
        _vgrad_rect(im, (10, 10, 29, 31), (225, 236, 255), (105, 132, 178), outline=OUT, radius=4)
        dr = ImageDraw.Draw(im)
        for x in (14, 19, 24):
            dr.line([(x, 14), (x, 28)], fill=(45, 78, 138, 255), width=2)
        ly = 2 if sel else 7
        _vgrad_rect(im, (8, ly, 31, ly + 4), (72, 160, 252), (24, 72, 165), outline=OUT, radius=2)
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        _vgrad_rect(im, (4, 4, 35, 31), (62, 148, 248), (18, 56, 142), outline=OUT, radius=6)
        dr = ImageDraw.Draw(im)
        dr.rounded_rectangle([6, 6, 33, 15], radius=4, fill=(255, 255, 255, 95))
        _draw_motif(dr, role, 20, 18, (255, 255, 255), (255, 205, 65), bg=(32, 92, 190))
    else:
        _vgrad_rect(im, (7, 3, 32, 32), (255, 255, 255), (212, 226, 248), outline=OUT, radius=4)
        dr = ImageDraw.Draw(im)
        dr.polygon([(25, 3), (32, 10), (25, 10)], fill=(120, 175, 245, 255), outline=OUT)
        dr.rounded_rectangle([10, 7, 23, 12], radius=2, fill=(32, 118, 228, 255))
        for y in (17, 21, 25, 28):
            dr.line([(10, y), (29, y)], fill=(90, 120, 168, 255))
        if role != "doc":
            _draw_motif(dr, role, 20, 22, (24, 88, 192), (235, 55, 45))
    im = _add_shadow(im, 4, 27, 36, 35, 75)
    if sel:
        im = _add_glow(im, (80, 190, 255), 220)
    return im


# ==================== 5. Mac OS (Aqua / Finder) ====================
def render_mac(role, sel):
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    OUT = (92, 102, 116, 255)
    if role in ("disk", "ramdisk", "gdrive"):
        # Brushed-aluminum horizontal Finder drive
        _vgrad_rect(im, (3, 11, 36, 28), (242, 245, 249), (168, 174, 184), outline=OUT, radius=4)
        dr = ImageDraw.Draw(im)
        dr.rectangle([5, 13, 34, 18], fill=(228, 232, 238, 255))
        dr.line([(6, 22), (33, 22)], fill=(118, 124, 136, 255))
        dr.ellipse([28, 23, 32, 26], fill=(46, 124, 232, 255) if not sel else (255, 180, 45, 255))
        if role == "ramdisk":
            dr.rounded_rectangle([8, 14, 24, 20], radius=2, fill=(52, 132, 238, 255))
        elif role == "gdrive":
            _draw_motif(dr, "gdrive", 20, 17, (46, 124, 232), (255, 255, 255))
    elif role.startswith("drawer"):
        # Classic translucent Aqua-blue Mac folder with top-left tab
        tc, bc = ((135, 205, 255), (44, 128, 228))
        if role == "drawer_prefs":
            tc, bc = (175, 195, 222), (98, 120, 152)
        elif role == "drawer_tools":
            tc, bc = (120, 212, 242), (32, 138, 192)
        _vgrad_rect(im, (4, 6, 18, 12), tc, tc, outline=(36, 98, 178), radius=2)
        _vgrad_rect(im, (3, 9, 36, 29), tc, bc, outline=(36, 98, 178), radius=3)
        dr = ImageDraw.Draw(im)
        dr.rounded_rectangle([5, 11, 34, 16], radius=2, fill=(255, 255, 255, 100))
        if role != "drawer":
            _draw_motif(dr, role, 20, 20, (255, 255, 255), (20, 72, 148), bg=tc)
    elif role == "trashcan":
        # Silver wire-mesh Mac Trash basket
        dr = ImageDraw.Draw(im)
        dr.polygon([(9, 7), (30, 7), (27, 31), (12, 31)], fill=(215, 222, 232, 255), outline=OUT)
        for x in range(12, 28, 4):
            dr.line([(x, 8), (x, 30)], fill=(128, 138, 152, 255))
        for y in range(11, 30, 4):
            dr.line([(10, y), (29, y)], fill=(145, 155, 168, 255))
        dr.ellipse([9, 5, 30, 10], fill=(242, 246, 250, 255), outline=OUT)
        if sel:
            dr.ellipse([14, 6, 24, 11], fill=(255, 255, 255, 255), outline=(120, 130, 145, 255))
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        # Rounded Aqua squircle app tile
        pal = {
            "shell": ((68, 72, 82), (24, 26, 32)),
            "web":   ((68, 182, 255), (26, 104, 222)),
            "prefs": ((205, 212, 224), (128, 138, 152)),
            "tool":  ((98, 210, 140), (38, 148, 86)),
            "dev":   ((158, 132, 242), (88, 60, 188)),
            "media": ((255, 108, 128), (212, 48, 72)),
        }
        tc, bc = pal[role]
        _vgrad_rect(im, (5, 4, 34, 31), tc, bc, outline=(60, 68, 82), radius=8)
        dr = ImageDraw.Draw(im)
        dr.rounded_rectangle([8, 6, 31, 13], radius=5, fill=(255, 255, 255, 95))
        _draw_motif(dr, role, 20, 18, (255, 255, 255), (255, 232, 120), bg=tc)
    else:
        # Dog-eared white Finder document with Aqua badge
        _vgrad_rect(im, (8, 3, 31, 32), (255, 255, 255), (235, 238, 244), outline=OUT, radius=2)
        dr = ImageDraw.Draw(im)
        dr.polygon([(24, 3), (31, 10), (24, 10)], fill=(215, 222, 232, 255), outline=OUT)
        badge = (46, 124, 232) if role == "doc" else ((232, 92, 108) if role == "doc_img" else (58, 188, 122))
        dr.rounded_rectangle([11, 8, 22, 13], radius=2, fill=_rgba(badge))
        for y in (17, 21, 25, 28):
            dr.line([(11, y), (28, y)], fill=(158, 166, 178, 255))
        if role != "doc":
            _draw_motif(dr, role, 20, 22, badge, (255, 195, 55))
    im = _add_shadow(im, 5, 27, 35, 34, 58)
    if sel:
        im = _add_glow(im, (46, 124, 232), 205)
    return im


# ==================== 6. Windows (Explorer / Golden Manila Folder & Recycling) ====================
def render_windows(role, sel):
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    OUT = (56, 62, 72, 255)
    if role in ("disk", "ramdisk", "gdrive"):
        # 3D silver hard drive with green LED & blue platter glint
        dr = ImageDraw.Draw(im)
        dr.polygon([(9, 10), (31, 10), (35, 16), (5, 16)], fill=(235, 240, 248, 255), outline=OUT)
        _vgrad_rect(im, (5, 16, 35, 29), (200, 208, 220), (132, 142, 158), outline=OUT, radius=2)
        dr.rectangle([8, 21, 26, 23], fill=(42, 52, 68, 255))
        dr.rectangle([29, 20, 33, 24], fill=(48, 215, 82, 255) if not sel else (255, 200, 40, 255))
        if role == "ramdisk":
            dr.rectangle([10, 12, 29, 15], fill=(0, 120, 212, 255))
        elif role == "gdrive":
            _draw_motif(dr, "gdrive", 20, 14, (0, 120, 212), (255, 255, 255))
    elif role.startswith("drawer"):
        # Classic Windows golden-yellow manila folder with angled front flap
        _vgrad_rect(im, (4, 6, 17, 12), (235, 182, 42), (218, 158, 26), outline=(145, 98, 12), radius=1)
        _vgrad_rect(im, (3, 9, 36, 28), (255, 214, 78), (238, 172, 28), outline=(145, 98, 12), radius=2)
        dr = ImageDraw.Draw(im)
        if sel:
            dr.polygon([(5, 14), (37, 14), (34, 28), (2, 28)], fill=(255, 232, 118, 255), outline=(145, 98, 12))
        else:
            dr.line([(4, 12), (35, 12)], fill=(255, 244, 168, 255))
        if role != "drawer":
            _draw_motif(dr, role, 20, 20, (0, 95, 185), (145, 98, 12), bg=(255, 222, 95))
    elif role == "trashcan":
        # Recycling/Trash bin with green recycling arrows motif
        dr = ImageDraw.Draw(im)
        dr.polygon([(10, 8), (29, 8), (26, 31), (13, 31)], fill=(228, 242, 255, 255), outline=(45, 110, 165))
        dr.polygon([(15, 16), (20, 12), (24, 17)], outline=(42, 168, 72), width=2)
        dr.polygon([(14, 22), (25, 22), (20, 27)], outline=(42, 168, 72), width=2)
        dr.rectangle([9, 5 if not sel else 2, 30, 8 if not sel else 5], fill=(180, 208, 235, 255), outline=(45, 110, 165))
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        # Blue-titlebar Windows Explorer/app window
        _vgrad_rect(im, (4, 5, 35, 30), (248, 250, 252), (218, 224, 234), outline=OUT, radius=2)
        _vgrad_rect(im, (5, 6, 34, 11), (0, 120, 212), (0, 84, 168))
        dr = ImageDraw.Draw(im)
        dr.rectangle([30, 7, 33, 10], fill=(225, 58, 48, 255))
        body_c = (24, 28, 34) if role == "shell" else (240, 246, 255)
        dr.rectangle([6, 13, 33, 28], fill=_rgba(body_c))
        fg = (255, 255, 255) if role == "shell" else (0, 104, 198)
        _draw_motif(dr, role, 20, 20, fg, (238, 172, 28), bg=body_c)
    else:
        _vgrad_rect(im, (7, 3, 32, 32), (255, 255, 255), (234, 240, 248), outline=OUT, radius=1)
        dr = ImageDraw.Draw(im)
        dr.polygon([(25, 3), (32, 10), (25, 10)], fill=(208, 220, 238, 255), outline=OUT)
        c = (0, 120, 212) if role == "doc" else ((222, 92, 32) if role == "doc_img" else (42, 168, 72))
        dr.rectangle([10, 7, 22, 12], fill=_rgba(c))
        for y in (16, 20, 24, 28):
            dr.line([(10, y), (29, y)], fill=(120, 132, 148, 255))
        if role != "doc":
            _draw_motif(dr, role, 20, 22, c, (238, 172, 28))
    if sel:
        ImageDraw.Draw(im).rectangle([1, 1, W - 2, H - 2], fill=(0, 120, 212, 48), outline=(0, 120, 212, 255))
    return im


# ==================== 7. BeOS (Isometric Tilted Warm Gold/Teal/RGB) ====================
def render_beos(role, sel):
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)
    BLK = (22, 20, 18, 255)
    YEL, DYL = (255, 204, 51, 255), (208, 150, 24, 255)
    TEL, RED, BLU, WHT, GRY = (44, 154, 176, 255), (218, 56, 48, 255), (48, 108, 212, 255), (255, 255, 245, 255), (195, 198, 204, 255)
    if role in ("disk", "ramdisk", "gdrive"):
        # Isometric BeOS drive box
        top = (255, 220, 90, 255) if role == "ramdisk" else ((90, 198, 220, 255) if role == "gdrive" else (218, 222, 228, 255))
        dr.polygon([(4, 16), (22, 8), (36, 15), (18, 23)], fill=top, outline=BLK)
        dr.polygon([(4, 16), (18, 23), (18, 31), (4, 24)], fill=(158, 162, 170, 255), outline=BLK)
        dr.polygon([(18, 23), (36, 15), (36, 23), (18, 31)], fill=(116, 122, 132, 255), outline=BLK)
        dr.line([(7, 21), (15, 25)], fill=RED if sel else (52, 208, 88, 255), width=2)
        if role == "gdrive":
            _draw_motif(dr, "gdrive", 20, 15, WHT, BLU)
        elif role == "disk":
            dr.rectangle([20, 14, 24, 17], fill=RED)
            dr.rectangle([25, 14, 28, 17], fill=BLU)
    elif role.startswith("drawer"):
        # Signature sunny-yellow isometric BeOS folder
        fc = YEL if not sel else (255, 232, 108, 255)
        dr.polygon([(4, 13), (22, 6), (34, 11), (16, 18)], fill=DYL, outline=BLK)
        dr.polygon([(4, 13), (16, 18), (16, 30), (4, 24)], fill=fc, outline=BLK)
        dr.polygon([(16, 18), (36, 11), (36, 22), (16, 30)], fill=DYL if role == "drawer" else (TEL if role == "drawer_tools" else RED), outline=BLK)
        if role != "drawer":
            _draw_motif(dr, role, 25, 20, WHT, BLK)
    elif role == "trashcan":
        # Tilted BeOS metallic trash
        dr.polygon([(10, 10), (28, 6), (26, 29), (12, 32)], fill=GRY, outline=BLK)
        dr.polygon([(10, 10), (28, 6), (31, 10), (13, 14)], fill=YEL if sel else TEL, outline=BLK)
        dr.line([(16, 15), (16, 29)], fill=BLK)
        dr.line([(22, 13), (22, 28)], fill=BLK)
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        # Isometric Be cube/tool with yellow/red/blue face accents
        dr.polygon([(5, 14), (20, 6), (35, 14), (20, 22)], fill=YEL, outline=BLK)
        dr.polygon([(5, 14), (20, 22), (20, 32), (5, 24)], fill=TEL if role != "shell" else (32, 36, 40, 255), outline=BLK)
        dr.polygon([(20, 22), (35, 14), (35, 24), (20, 32)], fill=RED if role in ("media", "prefs") else BLU, outline=BLK)
        _draw_motif(dr, role, 20, 14, BLK, RED)
    else:
        # Isometric tilted Be document
        dr.polygon([(6, 10), (24, 4), (34, 24), (16, 32)], fill=WHT if not sel else YEL, outline=BLK)
        dr.line([(11, 13), (24, 9)], fill=BLU, width=2)
        dr.line([(13, 18), (26, 14)], fill=BLK)
        dr.line([(15, 22), (28, 18)], fill=BLK)
        if role != "doc":
            _draw_motif(dr, role, 21, 21, RED, BLU)
    if sel:
        im = _add_glow(im, (255, 204, 51), 195)
    return im


# ==================== 8. NeXTSTEP (Monochrome Grayscale 3D Workstation Tiles) ====================
def render_next(role, sel):
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(im)
    BLK, DK, MD, LT, WHT = (18, 18, 22, 255), (68, 68, 76, 255), (138, 138, 146, 255), (206, 206, 212, 255), (246, 246, 250, 255)
    ACC = (65, 205, 235, 255)
    if role in ("disk", "ramdisk", "gdrive"):
        # Iconic monochrome 3D NeXT Cube workstation / optical drive
        dr.polygon([(7, 11), (22, 4), (33, 9), (18, 16)], fill=LT if not sel else WHT, outline=BLK)
        dr.polygon([(7, 11), (18, 16), (18, 31), (7, 26)], fill=DK, outline=BLK)
        dr.polygon([(18, 16), (33, 9), (33, 24), (18, 31)], fill=BLK, outline=BLK)
        dr.line([(20, 22), (31, 17)], fill=MD)
        # Signature NeXT 4-quadrant mini emblem on top
        dr.rectangle([17, 7, 19, 9], fill=(220, 68, 56, 255))
        dr.rectangle([20, 7, 22, 9], fill=(80, 198, 92, 255))
        dr.rectangle([17, 10, 19, 12], fill=(68, 132, 235, 255))
        dr.rectangle([20, 10, 22, 12], fill=(242, 205, 56, 255))
        if role == "gdrive":
            _draw_motif(dr, "gdrive", 25, 21, WHT, ACC)
    elif role.startswith("drawer"):
        _vgrad_rect(im, (4, 8, 35, 29), (190, 190, 196), (96, 96, 104), outline=BLK, radius=1)
        _bevel(dr, 5, 9, 34, 28, WHT, BLK)
        if sel:
            _vgrad_rect(im, (8, 5, 30, 16), WHT, LT, outline=BLK)
        dr.rectangle([6, 15, 33, 26], fill=MD if not sel else LT, outline=DK)
        if role == "drawer":
            dr.rectangle([15, 19, 24, 22], fill=BLK)
            dr.rectangle([16, 20, 23, 21], fill=ACC if sel else WHT)
        else:
            _draw_motif(dr, role, 20, 20, BLK, WHT)
    elif role == "trashcan":
        # Classic monochrome black/silver NeXTSTEP recycler can
        _vgrad_rect(im, (10, 10, 29, 31), (112, 112, 120), (34, 34, 38), outline=BLK, radius=1)
        for x in (14, 19, 24):
            dr.line([(x, 14), (x, 28)], fill=MD)
        ly = 2 if sel else 7
        _vgrad_rect(im, (8, ly, 31, ly + 4), WHT, MD, outline=BLK)
    elif role in ("shell", "web", "prefs", "tool", "dev", "media"):
        # High-precision grayscale beveled NeXT app tile
        _vgrad_rect(im, (4, 4, 35, 31), (222, 222, 228), (118, 118, 126), outline=BLK, radius=1)
        _bevel(dr, 5, 5, 34, 30, WHT, BLK)
        dr.rectangle([8, 8, 31, 27], fill=BLK if role == "shell" else DK, outline=BLK)
        _draw_motif(dr, role, 20, 18, WHT, ACC, bg=BLK if role == "shell" else DK)
    else:
        _vgrad_rect(im, (7, 3, 32, 32), WHT, (192, 192, 200), outline=BLK, radius=1)
        _bevel(dr, 8, 4, 31, 31, WHT, DK)
        dr.polygon([(25, 3), (32, 10), (25, 10)], fill=MD, outline=BLK)
        dr.rectangle([10, 7, 22, 12], fill=BLK)
        for y in (16, 20, 24, 28):
            dr.line([(10, y), (29, y)], fill=DK)
        if role != "doc":
            _draw_motif(dr, role, 20, 22, BLK, MD)
    if sel:
        im = _add_glow(im, (65, 205, 235), 185)
    return im


RENDERERS = {
    "os13":    render_os13,
    "os20":    render_os20,
    "os31":    render_os31,
    "os32":    render_os32,
    "os4":     render_os4,
    "mac":     render_mac,
    "windows": render_windows,
    "beos":    render_beos,
    "next":    render_next,
}


def build_all_iconsets(iconsets_root):
    os.makedirs(iconsets_root, exist_ok=True)
    total_files = 0
    for slug, name, desc in ICONSETS:
        pdir = os.path.join(iconsets_root, slug)
        os.makedirs(pdir, exist_ok=True)
        fn = RENDERERS[slug]
        for role, wb_type in ROLES:
            nrm = fn(role, False)
            sel = fn(role, True)
            blob = _encode_icon_info(wb_type, nrm, sel)
            with open(os.path.join(pdir, f"{role}.info"), "wb") as f:
                f.write(blob)
            total_files += 1
        with open(os.path.join(pdir, "manifest.txt"), "w") as f:
            f.write(f"NAME={name}\n")
            f.write(f"SLUG={slug}\n")
            f.write(f"DESC={desc}\n")
            f.write("AUTHOR=AmI x64 Clean-Room Procedural Suite\n")
            f.write("LICENSE=Clean-Room / Free Redistribution\n")
            f.write(f"COUNT={len(ROLES)}\n")
    return len(ICONSETS), total_files


if __name__ == "__main__":
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else "/tmp/iconsets_preview"
    npacks, nfiles = build_all_iconsets(out)
    print(f"[build_iconsets] Generated {npacks} icon sets ({nfiles} .info files) in {out}")
