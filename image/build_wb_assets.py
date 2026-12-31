#!/usr/bin/env python3
"""
Clean-room AmigaOS Workbench 3.1 / 3.2 asset builder:
  - Copies real open-source TrueType (.ttf) & OpenType CFF (.otf) fonts into SYS:Fonts/
  - Generates zlib-compressed WOFF 1.0 font (Loma.woff + LomaWOFF.otag)
  - Generates ISO-8859-1 clean-room Amiga Bitmap .font + AMBF strikes (topaz/courier/helvetica/times/xen)
  - Generates authentic AmigaOS Hunk DiskFontHeader (0x000003F3 / DFH_ID 0x0F80) for diamond/12,18
  - Compiles smooth quadratic-Bezier Compugraphic Intellifont CGI2 v2 (.otag + .type + kern pairs)
  - Generates authentic binary .info icons (planar + FORM ICON GlowIcons ARGB)
  - Generates DataType descriptors & real sample media (ILBM, PNG, BMP, JPEG, AmigaGuide, 8SVX, WAV, ANIM)
"""
import bz2, gzip, io, lzma, math, os, shutil, struct, subprocess, sys, tarfile, tempfile, zipfile, zlib
from PIL import Image, ImageDraw, ImageFont

def wbe16(v): return struct.pack(">H", v & 0xFFFF)
def wbes16(v): return struct.pack(">h", max(-32768, min(32767, int(v))))
def wbe32(v): return struct.pack(">I", v & 0xFFFFFFFF)
def rbe16(b, o): return struct.unpack_from(">H", b, o)[0]
def rbes16(b, o): return struct.unpack_from(">h", b, o)[0]
def rbe32(b, o): return struct.unpack_from(">I", b, o)[0]

# ==================== .otag Generator ====================
def build_otag(engine, family, file_ident, yfactor=0x00010000, space_w=250, is_fixed=False, avail_sizes=None):
    OTAG_ID = 0x80001001
    TAG_USER = 0x80000000
    OT_Indirect    = 0x00010000
    OT_FileIdent   = (TAG_USER + 0x0100) | OT_Indirect
    OT_Engine      = (TAG_USER + 0x0101) | OT_Indirect
    OT_Family      = (TAG_USER + 0x0102) | OT_Indirect
    OT_IsFixed     = (TAG_USER + 0x0107)
    OT_YSizeFactor = (TAG_USER + 0x0111)
    OT_SpaceWidth  = (TAG_USER + 0x0112)
    OT_AvailSizes  = (TAG_USER + 0x0120) | OT_Indirect
    TAG_DONE = 0

    if avail_sizes is None:
        avail_sizes = [8, 9, 11, 12, 14, 16, 18, 20, 24, 32]
    # 8-byte header + 8 tag items (64 bytes) = payload starts at 72
    base = 72
    s_eng = engine.encode("ascii") + b"\x00"
    s_fam = family.encode("ascii") + b"\x00"
    s_fil = file_ident.encode("ascii") + b"\x00"
    o_eng = base
    o_fam = o_eng + len(s_eng)
    o_fil = o_fam + len(s_fam)
    o_szs = (o_fil + len(s_fil) + 1) & ~1
    pad_sz = b"\x00" * (o_szs - (o_fil + len(s_fil)))
    sz_blob = wbe16(len(avail_sizes)) + b"".join(wbe16(s) for s in avail_sizes)

    tags = (
        wbe32(OT_Engine)      + wbe32(o_eng) +
        wbe32(OT_Family)      + wbe32(o_fam) +
        wbe32(OT_FileIdent)   + wbe32(o_fil) +
        wbe32(OT_YSizeFactor) + wbe32(yfactor) +
        wbe32(OT_SpaceWidth)  + wbe32(space_w) +
        wbe32(OT_IsFixed)     + wbe32(1 if is_fixed else 0) +
        wbe32(OT_AvailSizes)  + wbe32(o_szs) +
        wbe32(TAG_DONE)       + wbe32(0)
    )
    return wbe32(OTAG_ID) + wbe32(0) + tags + s_eng + s_fam + s_fil + pad_sz + sz_blob

# ==================== Clean-Room Bitmap Font (.font + AMBF / Native Hunk DFH) ====================
def build_fch(name, sizes):
    out = bytearray(wbe16(0x0F00) + wbe16(len(sizes)))
    for sz in sizes:
        fn = f"{name}/{sz}".encode("ascii")[:255]
        out += fn + b"\x00" * (256 - len(fn))
        out += wbe16(sz) + bytes([0, 2])
    return bytes(out)

def _rasterize_strike_iso8859(ttf_path, ysize, mono=False):
    pil_sz = ysize
    font = ImageFont.truetype(ttf_path, pil_sz)
    asc, desc = font.getmetrics()
    while pil_sz > 5 and (asc + desc) > ysize:
        pil_sz -= 1
        font = ImageFont.truetype(ttf_path, pil_sz)
        asc, desc = font.getmetrics()
    top_pad = max(0, (ysize - (asc + desc)) // 2)
    baseline = min(ysize - 1, top_pad + asc)
    mono_adv = max(4, int(round(font.getlength("0"))) + 1) if mono else 0

    lo, hi = 32, 255
    widths = []
    bitmaps = []
    total_bits = 0
    for cp in range(lo, hi + 1):
        if 127 <= cp <= 159:
            widths.append((total_bits, 0, mono_adv if mono else max(4, ysize // 2), 0))
            bitmaps.append((None, 0))
            continue
        ch = chr(cp)
        bb = font.getbbox(ch)
        x0 = max(0, -(bb[0] if bb else 0))
        img = Image.new("L", (ysize * 2 + 8, ysize + 4), 0)
        dr = ImageDraw.Draw(img)
        dr.text((x0, top_pad), ch, fill=255, font=font)
        rw = max(1, (bb[2] - min(0, bb[0])) if bb else max(3, int(round(font.getlength(ch)))))
        w = max(1, min(ysize * 2, rw))
        if mono:
            adv = max(mono_adv, w + 1 if w >= mono_adv else mono_adv)
        else:
            adv = max(3, int(round(font.getlength(ch))))
            if w >= adv:
                adv = w + 1
        kern = -x0
        widths.append((total_bits, w, adv, kern))
        bitmaps.append((img, w))
        total_bits += w
    modulo = ((total_bits + 15) // 16) * 2
    char_data = bytearray(modulo * ysize)
    for (bit_off, w, _, _), (img, _) in zip(widths, bitmaps):
        if img is None or w == 0:
            continue
        for r in range(ysize):
            for c in range(w):
                if img.getpixel((c, r)) >= 110:
                    bx = bit_off + c
                    char_data[r * modulo + (bx >> 3)] |= (0x80 >> (bx & 7))
    char_loc = b"".join(wbe16(bo) + wbe16(w) for bo, w, _, _ in widths)
    char_space = b"".join(wbes16(adv) for _, _, adv, _ in widths)
    char_kern = b"".join(wbes16(kern) for _, _, _, kern in widths)
    xsize = mono_adv if mono else max(4, int(round(font.getlength("0"))))
    return lo, hi, xsize, baseline, modulo, bytes(char_data), char_loc, char_space, char_kern

def build_ambf_from_pil(ttf_path, ysize, mono=False):
    lo, hi, xsize, baseline, modulo, char_data, char_loc, char_space, char_kern = \
        _rasterize_strike_iso8859(ttf_path, ysize, mono=mono)
    cd_off = 32
    cl_off = cd_off + len(char_data)
    cs_off = cl_off + len(char_loc)
    ck_off = cs_off + len(char_space)
    hdr = (
        b"AMBF" + wbe16(ysize) + wbe16(xsize) + wbe16(baseline) +
        bytes([lo, hi]) + wbe16(modulo) + wbe16(0 if mono else 0x20) +
        wbe32(cd_off) + wbe32(cl_off) + wbe32(cs_off) + wbe32(ck_off)
    )
    return hdr + char_data + char_loc + char_space + char_kern

def build_hunk_diskfont_from_pil(font_name, ttf_path, ysize, mono=False):
    """Emit authentic AmigaOS Hunk executable DiskFontHeader (0x000003F3 / DFH_ID 0x0F80)."""
    lo, hi, xsize, baseline, modulo, char_data, char_loc, char_space, char_kern = \
        _rasterize_strike_iso8859(ttf_path, ysize, mono=mono)
    # Hunk 0 layout:
    #   0..3:   MOVEQ #-1,D0; RTS (70 FF 4E 75)
    #   4..17:  struct Node (14 bytes)
    #   18..19: DFH_ID (0x0F80)
    #   20..21: dfh_Revision (1)
    #   22..25: dfh_Segment (0)
    #   26..57: dfh_Name[32]
    #   58..109: struct TextFont (52 bytes; +34 CharData, +40 CharLoc, +44 CharSpace, +48 CharKern)
    #   110..111: pad to 4B align -> 112
    cd_off = 112
    cl_off = (cd_off + len(char_data) + 1) & ~1
    pad_cl = b"\x00" * (cl_off - (cd_off + len(char_data)))
    cs_off = cl_off + len(char_loc)
    ck_off = cs_off + len(char_space)

    h0 = bytearray(112)
    h0[0:4] = bytes([0x70, 0xFF, 0x4E, 0x75])
    h0[18:20] = wbe16(0x0F80)
    h0[20:22] = wbe16(1)
    nm = font_name.encode("ascii")[:31]
    h0[26:26 + len(nm)] = nm

    tf_off = 58
    h0[tf_off + 20:tf_off + 22] = wbe16(ysize)
    h0[tf_off + 22] = 0
    h0[tf_off + 23] = 0x02 | (0 if mono else 0x20) # FPF_DISKFONT | optional FPF_PROPORTIONAL
    h0[tf_off + 24:tf_off + 26] = wbe16(xsize)
    h0[tf_off + 26:tf_off + 28] = wbe16(baseline)
    h0[tf_off + 28:tf_off + 30] = wbe16(max(1, ysize // 12))
    h0[tf_off + 32] = lo
    h0[tf_off + 33] = hi
    h0[tf_off + 34:tf_off + 38] = wbe32(cd_off)
    h0[tf_off + 38:tf_off + 40] = wbe16(modulo)
    h0[tf_off + 40:tf_off + 44] = wbe32(cl_off)
    h0[tf_off + 44:tf_off + 48] = wbe32(cs_off)
    h0[tf_off + 48:tf_off + 52] = wbe32(ck_off)

    hunk0 = bytes(h0) + char_data + pad_cl + char_loc + char_space + char_kern
    if len(hunk0) & 3:
        hunk0 += b"\x00" * (4 - (len(hunk0) & 3))
    nlongs = len(hunk0) // 4

    relocs = [tf_off + 34, tf_off + 40, tf_off + 44, tf_off + 48]
    return (
        wbe32(0x000003F3) + wbe32(0) + wbe32(1) + wbe32(0) + wbe32(0) + wbe32(nlongs) +
        wbe32(0x000003E9) + wbe32(nlongs) + hunk0 +
        wbe32(0x000003EC) + wbe32(len(relocs)) + wbe32(0) + b"".join(wbe32(r) for r in relocs) + wbe32(0) +
        wbe32(0x000003F2)
    )

# ==================== Pure-Python WOFF 1.0 Encoder ====================
def build_woff_from_sfnt(sfnt_bytes):
    flavor = sfnt_bytes[0:4]
    ntbl = rbe16(sfnt_bytes, 4)
    entries = []
    for i in range(ntbl):
        p = 12 + i * 16
        tag = sfnt_bytes[p:p + 4]
        csum = rbe32(sfnt_bytes, p + 4)
        off = rbe32(sfnt_bytes, p + 8)
        ln = rbe32(sfnt_bytes, p + 12)
        entries.append((tag, csum, off, ln))
    entries.sort(key=lambda e: e[0])

    # Compute totalSfntSize (padded table blocks)
    total_sfnt = 12 + ntbl * 16 + sum((ln + 3) & ~3 for _, _, _, ln in entries)
    dir_end = 44 + ntbl * 20
    data_blob = bytearray()
    wdir = bytearray()
    for tag, csum, off, ln in entries:
        raw = sfnt_bytes[off:off + ln]
        comp = zlib.compress(raw, 6)
        payload = comp if len(comp) < len(raw) else raw
        t_off = dir_end + len(data_blob)
        data_blob += payload
        if len(data_blob) & 3:
            data_blob += b"\x00" * (4 - (len(data_blob) & 3))
        wdir += tag + wbe32(t_off) + wbe32(len(payload)) + wbe32(ln) + wbe32(csum)

    total_len = dir_end + len(data_blob)
    hdr = (
        b"wOFF" + flavor + wbe32(total_len) + wbe16(ntbl) + wbe16(0) +
        wbe32(total_sfnt) + wbe16(1) + wbe16(0) +
        wbe32(0) + wbe32(0) + wbe32(0) + wbe32(0) + wbe32(0)
    )
    return hdr + bytes(wdir) + bytes(data_blob)

# ==================== Pure-Python Smooth Bezier CGI2 v2 Intellifont Compiler ====================
def _sfnt_tables(data):
    nt = rbe16(data, 4)
    tbls = {}
    for i in range(nt):
        p = 12 + i * 16
        tag = data[p:p + 4].decode("latin1")
        tbls[tag] = (rbe32(data, p + 8), rbe32(data, p + 12))
    return tbls

def _sfnt_cmap4(data, cmap_off):
    nt = rbe16(data, cmap_off + 2)
    sub_off = None
    for i in range(nt):
        pid, eid, off = rbe16(data, cmap_off + 4 + i * 8), rbe16(data, cmap_off + 6 + i * 8), rbe32(data, cmap_off + 8 + i * 8)
        if pid in (0, 3) and rbe16(data, cmap_off + off) == 4:
            sub_off = cmap_off + off
            if pid == 3 and eid == 1:
                break
    if sub_off is None:
        return {}
    seg_cnt = rbe16(data, sub_off + 6) // 2
    end_off = sub_off + 14
    start_off = end_off + seg_cnt * 2 + 2
    delta_off = start_off + seg_cnt * 2
    range_off = delta_off + seg_cnt * 2
    cp_map = {}
    for s in range(seg_cnt):
        ec = rbe16(data, end_off + s * 2)
        sc = rbe16(data, start_off + s * 2)
        id_d = rbes16(data, delta_off + s * 2)
        id_r = rbe16(data, range_off + s * 2)
        if sc == 0xFFFF:
            break
        for cp in range(sc, min(ec + 1, 256)):
            if id_r == 0:
                gid = (cp + id_d) & 0xFFFF
            else:
                addr = range_off + s * 2 + id_r + (cp - sc) * 2
                g = rbe16(data, addr)
                gid = ((g + id_d) & 0xFFFF) if g else 0
            if gid:
                cp_map[cp] = gid
    return cp_map

def _sfnt_glyph_contours(data, glyf_off, loca_list, gid, depth=0):
    if depth > 6 or gid < 0 or gid + 1 >= len(loca_list):
        return []
    gs, ge = loca_list[gid], loca_list[gid + 1]
    if ge <= gs or gs + 10 > len(data) - glyf_off:
        return []
    p = glyf_off + gs
    nc = rbes16(data, p)
    p += 10
    if nc == 0:
        return []
    if nc > 0:
        ends = [rbe16(data, p + i * 2) for i in range(nc)]
        p += nc * 2
        ilen = rbe16(data, p)
        p += 2 + ilen
        npts = ends[-1] + 1
        flags = []
        while len(flags) < npts:
            f = data[p]; p += 1
            flags.append(f)
            if f & 0x08:
                rep = data[p]; p += 1
                flags.extend([f] * rep)
        flags = flags[:npts]
        xs = []
        x = 0
        for f in flags:
            if f & 0x02:
                dx = data[p]; p += 1
                x += dx if (f & 0x10) else -dx
            elif not (f & 0x10):
                x += rbes16(data, p); p += 2
            xs.append(x)
        ys = []
        y = 0
        for f in flags:
            if f & 0x04:
                dy = data[p]; p += 1
                y += dy if (f & 0x20) else -dy
            elif not (f & 0x20):
                y += rbes16(data, p); p += 2
            ys.append(y)
        contours = []
        s = 0
        for e in ends:
            contours.append([(xs[k], ys[k], bool(flags[k] & 0x01)) for k in range(s, e + 1)])
            s = e + 1
        return contours
    else:
        # Composite glyph
        out = []
        while True:
            fl = rbe16(data, p); sub_gid = rbe16(data, p + 2); p += 4
            if fl & 0x0001:
                a1 = rbes16(data, p); a2 = rbes16(data, p + 2); p += 4
            else:
                a1 = struct.unpack_from("b", data, p)[0]
                a2 = struct.unpack_from("b", data, p + 1)[0]
                p += 2
            m00, m01, m10, m11 = 1.0, 0.0, 0.0, 1.0
            if fl & 0x0008:
                s = rbes16(data, p) / 16384.0; p += 2
                m00 = m11 = s
            elif fl & 0x0040:
                m00 = rbes16(data, p) / 16384.0
                m11 = rbes16(data, p + 2) / 16384.0; p += 4
            elif fl & 0x0080:
                m00 = rbes16(data, p) / 16384.0
                m01 = rbes16(data, p + 2) / 16384.0
                m10 = rbes16(data, p + 4) / 16384.0
                m11 = rbes16(data, p + 6) / 16384.0; p += 8
            dx, dy = (a1, a2) if (fl & 0x0002) else (0, 0)
            for c in _sfnt_glyph_contours(data, glyf_off, loca_list, sub_gid, depth + 1):
                out.append([(int(round(px * m00 + py * m10 + dx)),
                             int(round(px * m01 + py * m11 + dy)), on) for px, py, on in c])
            if not (fl & 0x0020):
                break
        return out

def _contours_to_cgi_cmds(contours, scale):
    cmds = []
    for pts in contours:
        n = len(pts)
        if n < 2:
            continue
        def sc(p):
            return int(round(p[0] * scale)), int(round(p[1] * scale))
        # Find starting on-curve point
        first_on = -1
        for i, (_, _, on) in enumerate(pts):
            if on:
                first_on = i; break
        if first_on >= 0:
            seq = pts[first_on:] + pts[:first_on]
            sx, sy = sc(seq[0])
            cmds.append((1, sx, sy))
            i = 1
            while i < len(seq):
                if seq[i][2]:
                    lx, ly = sc(seq[i])
                    cmds.append((2, lx, ly))
                    i += 1
                else:
                    cx, cy = sc(seq[i])
                    if i + 1 < len(seq):
                        if seq[i + 1][2]:
                            ex, ey = sc(seq[i + 1])
                            i += 2
                        else:
                            mx = (seq[i][0] + seq[i + 1][0]) * 0.5
                            my = (seq[i][1] + seq[i + 1][1]) * 0.5
                            ex, ey = sc((mx, my))
                            i += 1
                    else:
                        ex, ey = sx, sy
                        i += 1
                    cmds.append((3, cx, cy, ex, ey))
            cmds.append((4,))
        else:
            # All points off-curve: start at midpoint of last and first
            mx0 = (pts[-1][0] + pts[0][0]) * 0.5
            my0 = (pts[-1][1] + pts[0][1]) * 0.5
            sx, sy = sc((mx0, my0))
            cmds.append((1, sx, sy))
            for i in range(n):
                cx, cy = sc(pts[i])
                np_pt = pts[(i + 1) % n]
                ex, ey = sc(((pts[i][0] + np_pt[0]) * 0.5, (pts[i][1] + np_pt[1]) * 0.5))
                cmds.append((3, cx, cy, ex, ey))
            cmds.append((4,))
    return cmds

def build_cgif_v2_from_ttf(ttf_path, is_fixed=False):
    """Compile real Liberation TTF outlines + kern pairs into smooth quadratic-Bezier CGI2 v2 .type."""
    with open(ttf_path, "rb") as f:
        data = f.read()
    tbls = _sfnt_tables(data)
    head_off = tbls["head"][0]
    src_upem = rbe16(data, head_off + 18)
    loca_fmt = rbes16(data, head_off + 50)
    hhea_off = tbls["hhea"][0]
    src_asc = rbes16(data, hhea_off + 4)
    src_desc = rbes16(data, hhea_off + 6)
    num_hmtx = rbe16(data, hhea_off + 34)
    nglyphs_all = rbe16(data, tbls["maxp"][0] + 4)
    loca_off = tbls["loca"][0]
    if loca_fmt == 0:
        loca_list = [rbe16(data, loca_off + i * 2) * 2 for i in range(nglyphs_all + 1)]
    else:
        loca_list = [rbe32(data, loca_off + i * 4) for i in range(nglyphs_all + 1)]
    hmtx_off = tbls["hmtx"][0]
    glyf_off = tbls["glyf"][0]
    cp_map = _sfnt_cmap4(data, tbls["cmap"][0])

    # Normalize to 1000 upem for clean CGI2 precision
    upem = 1000
    scale = upem / float(src_upem)
    asc = int(round(src_asc * scale))
    desc = int(round(src_desc * scale))

    cps = sorted([c for c in range(32, 256) if not (127 <= c <= 159) and c in cp_map])
    gid_to_cp = {}
    for c in cps:
        gid_to_cp.setdefault(cp_map[c], c)

    entries = []
    blob = bytearray()
    base_off = 20 + len(cps) * 12
    for cp in cps:
        gid = cp_map[cp]
        hidx = min(gid, num_hmtx - 1)
        adv = int(round(rbe16(data, hmtx_off + hidx * 4) * scale))
        contours = _sfnt_glyph_contours(data, glyf_off, loca_list, gid)
        cmds = _contours_to_cgi_cmds(contours, scale)
        off = base_off + len(blob)
        entries.append((cp, adv, len(cmds), off))
        for cm in cmds:
            op = cm[0]
            blob.append(op)
            if op in (1, 2):
                blob += wbes16(cm[1]) + wbes16(cm[2])
            elif op == 3:
                blob += wbes16(cm[1]) + wbes16(cm[2]) + wbes16(cm[3]) + wbes16(cm[4])

    # Extract format-0 kern pairs for encoded ISO-8859-1 codepoints
    kern_pairs = {}
    if "kern" in tbls:
        koff, klen = tbls["kern"]
        if klen >= 4:
            nt_k = rbe16(data, koff + 2)
            p = koff + 4
            for _ in range(nt_k):
                if p + 6 > koff + klen:
                    break
                st_len = rbe16(data, p + 2)
                cov = rbe16(data, p + 4)
                if (cov >> 8) == 0 and (cov & 1) and p + 14 <= koff + klen:
                    npairs = rbe16(data, p + 6)
                    qp = p + 14
                    for _j in range(npairs):
                        if qp + 6 > p + st_len:
                            break
                        lg = rbe16(data, qp); rg = rbe16(data, qp + 2); kv = rbes16(data, qp + 4)
                        qp += 6
                        if kv != 0 and lg in gid_to_cp and rg in gid_to_cp:
                            lcp, rcp = gid_to_cp[lg], gid_to_cp[rg]
                            kern_pairs[(lcp << 16) | rcp] = int(round(kv * scale))
                p += max(6, st_len)

    kern_off = base_off + len(blob)
    kern_blob = bytearray()
    for key in sorted(kern_pairs.keys()):
        kern_blob += wbe32(key) + wbes16(kern_pairs[key])
    if len(kern_pairs) == 0:
        kern_off = 0

    flags = 1 if is_fixed else 0
    hdr = b"CGI2" + wbe16(upem) + wbes16(asc) + wbes16(desc) + wbe16(len(entries)) + \
          wbe32(kern_off) + wbe16(len(kern_pairs)) + wbe16(flags)
    tbl = b"".join(wbe16(cp) + wbes16(adv) + wbe16(nc) + wbe16(0) + wbe32(off) for cp, adv, nc, off in entries)
    return hdr + tbl + bytes(blob) + bytes(kern_blob)

# ==================== Binary .info (Planar + GlowIcons ARGB) ====================
def build_info_bytes(wb_type, color_top=(0x55,0x80,0xBB), default_tool=None, tooltypes=None, drawer_pos=None):
    w, h = 40, 36
    def mk_img(selected=False):
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        dr = ImageDraw.Draw(im)
        r, g, b = color_top
        acc = (238, 170, 34, 255) if selected else (r, g, b, 255)
        if wb_type == 1: # WBDISK
            dr.rectangle([3, 9, 36, 29], fill=(170,170,170,255), outline=(0,0,0,255))
            dr.rectangle([5, 11, 34, 21], fill=acc)
            dr.rectangle([28, 23, 33, 27], fill=(68,200,85,255))
        elif wb_type == 2: # WBDRAWER
            if selected:
                dr.rectangle([3, 8, 36, 22], fill=acc, outline=(0,0,0,255))
                dr.rectangle([8, 4, 30, 18], fill=(255,255,255,255), outline=(80,80,80,255))
                dr.rectangle([2, 16, 37, 32], fill=(180,180,180,255), outline=(0,0,0,255))
            else:
                dr.rectangle([3, 8, 36, 29], fill=acc, outline=(0,0,0,255))
                dr.rectangle([5, 13, 34, 26], fill=(180,180,180,255), outline=(255,255,255,255))
            dr.rectangle([15, 18, 24, 21], fill=(239,184,56,255), outline=(0,0,0,255))
        elif wb_type == 5: # WBGARBAGE
            dr.rectangle([10, 10, 29, 31], fill=(170,170,170,255), outline=(0,0,0,255))
            dr.rectangle([8, 6 if not selected else 2, 31, 10 if not selected else 6], fill=acc, outline=(0,0,0,255))
            for x in (14, 19, 24): dr.line([(x, 14), (x, 27)], fill=(90,90,90,255), width=2)
        elif wb_type == 3: # WBTOOL
            dr.rectangle([4, 5, 35, 30], fill=(175,175,175,255), outline=(0,0,0,255))
            dr.rectangle([6, 7, 33, 12], fill=(46,105,181,255))
            dr.rectangle([7, 14, 32, 27], fill=acc, outline=(255,255,255,255))
            dr.rectangle([11, 18, 18, 22], fill=(255,255,255,255))
            dr.rectangle([21, 18, 29, 20], fill=(0,0,0,255))
        else: # WBPROJECT
            dr.polygon([(7,4), (27,4), (33,10), (33,31), (7,31)], fill=(255,255,255,255), outline=(0,0,0,255))
            dr.rectangle([10, 8, 24, 13], fill=acc)
            for y in (17, 21, 25): dr.line([(10, y), (29, y)], fill=(100,100,100,255))
        if selected:
            dr.rectangle([2, 3, 37, 32], outline=(240,180,40,255))
        px = bytearray()
        for p in (im.get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata()):
            px += bytes([p[3], p[0], p[1], p[2]]) # BE ARGB
        return bytes(px)

    nrm_argb = mk_img(False)
    sel_argb = mk_img(True)
    # 78-byte DiskObject header
    hdr = bytearray(78)
    hdr[0:2] = wbe16(0xE310); hdr[2:4] = wbe16(1)
    hdr[12:14] = wbe16(w); hdr[14:16] = wbe16(h)
    hdr[22:26] = wbe32(0); hdr[26:30] = wbe32(0) # skip legacy planar, GlowIcons ARGB provides crisp color!
    hdr[48] = wb_type
    hdr[50:54] = wbe32(1 if default_tool else 0)
    hdr[54:58] = wbe32(1 if tooltypes else 0)
    hdr[58:62] = wbe32(0x80000000); hdr[62:66] = wbe32(0x80000000)
    hdr[66:70] = wbe32(1 if drawer_pos else 0)
    hdr[74:78] = wbe32(16384)
    out = bytes(hdr)
    if drawer_pos:
        lx, ly, lw, lh = drawer_pos
        dd = bytearray(56)
        dd[0:2] = wbe16(lx); dd[2:4] = wbe16(ly); dd[4:6] = wbe16(lw); dd[6:8] = wbe16(lh)
        dd[50:54] = wbe32(1) # DDFLAGS_SHOWICONS
        out += bytes(dd)
    if default_tool:
        tb = default_tool.encode("ascii") + b"\x00"
        out += wbe32(len(tb)) + tb
    if tooltypes:
        out += wbe32((len(tooltypes) + 1) * 4)
        for tt in tooltypes:
            tb = tt.encode("ascii") + b"\x00"
            out += wbe32(len(tb)) + tb
    # Append OS 3.2/3.5 FORM ICON (FACE + ARGB)
    argb_payload = nrm_argb + sel_argb
    face_payload = wbe16(w) + wbe16(h) + bytes([2, 0]) + wbe16(0x0101) + wbe32(0)
    form_sz = 4 + (8 + len(face_payload)) + (8 + len(argb_payload))
    out += b"FORM" + wbe32(form_sz) + b"ICON"
    out += b"FACE" + wbe32(len(face_payload)) + face_payload
    out += b"ARGB" + wbe32(len(argb_payload)) + argb_payload
    return out

# ==================== Sample Media Generators (ILBM/PNG/BMP/JPG/8SVX/WAV/ANIM) ====================
def make_boing_frame(w, h, offset_x=0):
    im = Image.new("RGB", (w, h), (150, 150, 155))
    dr = ImageDraw.Draw(im)
    for y in range(0, h, 16): dr.line([(0, y), (w, y)], fill=(115, 60, 120))
    for x in range(0, w, 16): dr.line([(x, 0), (x, h)], fill=(115, 60, 120))
    cx, cy, r = w // 2 + offset_x, h // 2, min(w, h) // 3
    for py in range(cy - r, cy + r + 1):
        for px in range(cx - r, cx + r + 1):
            dx, dy = px - cx, py - cy
            if dx*dx + dy*dy <= r*r:
                u = int((math.atan2(dx, math.sqrt(max(1, r*r - dx*dx - dy*dy))) + math.pi) * 6 / math.pi)
                v = int((dy + r) * 6 / (2 * r))
                im.putpixel((px, py), (225, 35, 35) if ((u + v) & 1) else (248, 248, 248))
    return im

def encode_ilbm_bytes(im, nplanes=4):
    w, h = im.size
    qim = im.quantize(colors=(1 << nplanes))
    pal = qim.getpalette()[:(1 << nplanes) * 3]
    row_bytes = ((w + 15) // 16) * 2
    body = bytearray()
    for y in range(h):
        for bp in range(nplanes):
            row = bytearray(row_bytes)
            for x in range(w):
                idx = qim.getpixel((x, y))
                if idx & (1 << bp):
                    row[x >> 3] |= (0x80 >> (x & 7))
            body += row
    bmhd = wbe16(w) + wbe16(h) + wbes16(0) + wbes16(0) + bytes([nplanes, 0, 0, 0]) + wbe16(0) + bytes([10, 11]) + wbe16(w) + wbe16(h)
    chunks = b"BMHD" + wbe32(len(bmhd)) + bmhd
    cmap = bytes(pal)
    chunks += b"CMAP" + wbe32(len(cmap)) + cmap + (b"\x00" if len(cmap) & 1 else b"")
    chunks += b"BODY" + wbe32(len(body)) + bytes(body) + (b"\x00" if len(body) & 1 else b"")
    return b"FORM" + wbe32(4 + len(chunks)) + b"ILBM" + chunks

def build_8svx_chime(path):
    rate = 8000
    n = rate // 2
    samples = bytearray()
    for i in range(n):
        t = i / rate
        env = max(0.0, 1.0 - t * 2.0)
        v = (math.sin(2*math.pi*440*t) + 0.5*math.sin(2*math.pi*554.37*t) + 0.4*math.sin(2*math.pi*659.25*t)) * 50 * env
        samples.append(int(max(-127, min(127, v))) & 0xFF)
    vhdr = wbe32(n) + wbe32(0) + wbe32(0) + wbe16(rate) + bytes([1, 0]) + wbe32(0x10000)
    chunks = b"VHDR" + wbe32(len(vhdr)) + vhdr + b"BODY" + wbe32(len(samples)) + bytes(samples)
    with open(path, "wb") as f: f.write(b"FORM" + wbe32(4 + len(chunks)) + b"8SVX" + chunks)

def build_wav_tone(path):
    rate = 11025
    n = rate // 2
    pcm = bytearray()
    for i in range(n):
        t = i / rate
        env = max(0.0, 1.0 - t * 1.8)
        v = int(128 + 90 * env * math.sin(2 * math.pi * 523.25 * t))
        pcm.append(max(0, min(255, v)))
    fmt = struct.pack("<HHIIHH", 1, 1, rate, rate, 1, 8)
    riff = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(pcm)) + bytes(pcm)
    with open(path, "wb") as f: f.write(b"RIFF" + struct.pack("<I", len(riff)) + riff)

def _smf_vlq(v):
    out = [v & 0x7F]
    v >>= 7
    while v > 0:
        out.append((v & 0x7F) | 0x80)
        v >>= 7
    return bytes(reversed(out))

def build_demo_midi(path):
    """Build a valid multi-track Standard MIDI File (Format 1, 120 BPM, 480 PPQ)."""
    ppq = 480
    # Track 0: tempo & metadata (500,000 us/quarter = 120 BPM)
    t0 = bytearray()
    name0 = b"AmigaOS68k Demo"
    t0 += _smf_vlq(0) + b"\xFF\x03" + _smf_vlq(len(name0)) + name0
    t0 += _smf_vlq(0) + b"\xFF\x51\x03" + bytes([0x07, 0xA1, 0x20])
    t0 += _smf_vlq(0) + b"\xFF\x58\x04\x04\x02\x18\x08"
    t0 += _smf_vlq(0) + b"\xFF\x2F\x00"

    # Track 1: Melody (Channel 0, Program 0 Acoustic Grand Piano)
    t1 = bytearray()
    name1 = b"Melody"
    t1 += _smf_vlq(0) + b"\xFF\x03" + _smf_vlq(len(name1)) + name1
    t1 += _smf_vlq(0) + bytes([0xC0, 0x00])
    melody = [(60, 240), (64, 240), (67, 240), (72, 480),
              (71, 240), (69, 240), (67, 480),
              (65, 240), (64, 240), (62, 240), (60, 720)]
    for note, dur in melody:
        t1 += _smf_vlq(0) + bytes([0x90, note, 100])
        t1 += _smf_vlq(dur) + bytes([0x80, note, 0])
    t1 += _smf_vlq(0) + b"\xFF\x2F\x00"

    # Track 2: Bassline (Channel 1, Program 33 Fingered Bass)
    t2 = bytearray()
    name2 = b"Bassline"
    t2 += _smf_vlq(0) + b"\xFF\x03" + _smf_vlq(len(name2)) + name2
    t2 += _smf_vlq(0) + bytes([0xC1, 33])
    bass = [(48, 720), (43, 720), (45, 720), (41, 480), (43, 480), (48, 720)]
    for note, dur in bass:
        t2 += _smf_vlq(0) + bytes([0x91, note, 92])
        t2 += _smf_vlq(dur) + bytes([0x81, note, 0])
    t2 += _smf_vlq(0) + b"\xFF\x2F\x00"

    hdr = b"MThd" + wbe32(6) + wbe16(1) + wbe16(3) + wbe16(ppq)
    blob = hdr
    for trk in (t0, t1, t2):
        blob += b"MTrk" + wbe32(len(trk)) + bytes(trk)
    with open(path, "wb") as f:
        f.write(blob)

def main():
    sys_dir = sys.argv[1]
    dirs = [
        "C", "S", "L", "L/FileSystem_Trans", "Libs", "Libs/Picasso96", "Rexxc", "Expansion",
        "Fonts", "Fonts/_Bullet", "Fonts/_TrueType", "Fonts/_OpenType",
        "Prefs", "Prefs/Presets", "Prefs/Presets/Backdrops", "Prefs/Presets/Pointers",
        "Prefs/Presets/Sounds", "Prefs/Presets/Palettes", "Prefs/Presets/IconSets",
        "Prefs/Env-Archive/Sys",
        "System", "Tools", "Tools/Commodities", "Utilities", "WBStartup",
        "Devs", "Devs/DataTypes", "Devs/Monitors", "Devs/DOSDrivers", "Devs/Keymaps", "Devs/Printers", "Devs/AHI", "Devs/AudioModes", "Devs/MIDI", "Devs/Scanners",
        "Storage", "Storage/Monitors", "Storage/DOSDrivers", "Storage/Keymaps", "Storage/Printers", "Storage/DataTypes",
        "Classes", "Classes/DataTypes", "Classes/Gadgets", "Classes/Images",
        "Modules",
        "Locale", "Locale/Catalogs", "Locale/Countries", "Locale/Languages", "Locale/Help/english",
        "Samples", "Samples/Web", "Samples/CrossPlatform", "Downloads", "Trashcan",
    ]
    for d in dirs:
        os.makedirs(os.path.join(sys_dir, d), exist_ok=True)

    # 1. Real Open-Source TrueType (.ttf), OpenType CFF (.otf) & WOFF 1.0 (.woff) fonts
    ttfs = [
        ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", False),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", False),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf", False),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf", False),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", True),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", True),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Oblique.ttf", True),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-BoldOblique.ttf", True),
        ("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", False),
        ("/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf", False),
        ("/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf", False),
        ("/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf", False),
        ("/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf", False),
        ("/usr/share/fonts/truetype/liberation/LiberationSerif-Bold.ttf", False),
        ("/usr/share/fonts/truetype/liberation/LiberationSerif-Italic.ttf", False),
        ("/usr/share/fonts/truetype/liberation/LiberationSerif-BoldItalic.ttf", False),
    ]
    for src, is_fixed in ttfs:
        if os.path.exists(src):
            bn = os.path.basename(src)
            shutil.copy2(src, os.path.join(sys_dir, "Fonts", "_TrueType", bn))
            stem = os.path.splitext(bn)[0]
            with open(os.path.join(sys_dir, "Fonts", f"{stem}.otag"), "wb") as f:
                f.write(build_otag("truetype", stem, f"SYS:Fonts/_TrueType/{bn}",
                                   space_w=600 if is_fixed else 278, is_fixed=is_fixed))

    otfs = [
        "/usr/share/fonts/opentype/tlwg/Loma.otf",
        "/usr/share/fonts/opentype/tlwg/Loma-Bold.otf",
        "/usr/share/fonts/opentype/tlwg/Loma-Oblique.otf",
        "/usr/share/fonts/opentype/tlwg/Loma-BoldOblique.otf",
    ]
    for src in otfs:
        if os.path.exists(src):
            bn = os.path.basename(src)
            shutil.copy2(src, os.path.join(sys_dir, "Fonts", "_OpenType", bn))
            stem = os.path.splitext(bn)[0]
            with open(os.path.join(sys_dir, "Fonts", f"{stem}.otag"), "wb") as f:
                f.write(build_otag("opentype", stem, f"SYS:Fonts/_OpenType/{bn}", space_w=278, is_fixed=False))

    # Build zlib-compressed WOFF 1.0 asset from Loma.otf
    loma_src = "/usr/share/fonts/opentype/tlwg/Loma.otf"
    if os.path.exists(loma_src):
        with open(loma_src, "rb") as f:
            sfnt = f.read()
        woff_bytes = build_woff_from_sfnt(sfnt)
        with open(os.path.join(sys_dir, "Fonts", "_OpenType", "Loma.woff"), "wb") as f:
            f.write(woff_bytes)
        with open(os.path.join(sys_dir, "Fonts", "LomaWOFF.otag"), "wb") as f:
            f.write(build_otag("opentype", "LomaWOFF", "SYS:Fonts/_OpenType/Loma.woff", space_w=278, is_fixed=False))

    # 1b. Microsoft TrueType Core Fonts for the Web (host-installed via ttf-mscorefonts-installer)
    ms_dir = "/usr/share/fonts/truetype/msttcorefonts"
    ms_fixed = {"Andale_Mono", "Courier_New", "Courier_New_Bold", "Courier_New_Italic", "Courier_New_Bold_Italic"}
    ms_staged = []
    if os.path.isdir(ms_dir):
        for fn in sorted(os.listdir(ms_dir)):
            src = os.path.join(ms_dir, fn)
            if os.path.islink(src) or not os.path.isfile(src) or not fn.lower().endswith(".ttf"):
                continue
            stem = os.path.splitext(fn)[0]
            shutil.copy2(src, os.path.join(sys_dir, "Fonts", "_TrueType", fn))
            is_fix = stem in ms_fixed
            with open(os.path.join(sys_dir, "Fonts", f"{stem}.otag"), "wb") as f:
                f.write(build_otag("truetype", stem, f"SYS:Fonts/_TrueType/{fn}",
                                   space_w=600 if is_fix else 278, is_fixed=is_fix))
            ms_staged.append(fn)
    if ms_staged:
        with open(os.path.join(sys_dir, "Fonts", "Microsoft_Web_Fonts.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write("Microsoft TrueType Core Fonts for the Web\n")
            f.write("=========================================\n")
            f.write("Families: Andale Mono, Arial, Arial Black, Comic Sans MS, Courier New,\n")
            f.write("Georgia, Impact, Times New Roman, Trebuchet MS, Verdana, Webdings.\n\n")
            f.write(f"Installed files ({len(ms_staged)}) in SYS:Fonts/_TrueType/ with .otag descriptors:\n")
            for fn in ms_staged:
                f.write(f"  {fn}\n")
            f.write("\nNote: Installed on the build host via ttf-mscorefonts-installer (MS EULA).\n")

    # 1c. Google Web Fonts Pack (OFL / Apache 2.0)
    gf_candidates = [
        # Metric-compatible Office replacements (Google Crosextra)
        ("/usr/share/fonts/truetype/crosextra/Carlito-Regular.ttf", False),
        ("/usr/share/fonts/truetype/crosextra/Carlito-Bold.ttf", False),
        ("/usr/share/fonts/truetype/crosextra/Carlito-Italic.ttf", False),
        ("/usr/share/fonts/truetype/crosextra/Carlito-BoldItalic.ttf", False),
        ("/usr/share/fonts/truetype/crosextra/Caladea-Regular.ttf", False),
        ("/usr/share/fonts/truetype/crosextra/Caladea-Bold.ttf", False),
        ("/usr/share/fonts/truetype/crosextra/Caladea-Italic.ttf", False),
        ("/usr/share/fonts/truetype/crosextra/Caladea-BoldItalic.ttf", False),
        # Roboto & Roboto Condensed
        ("/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Regular.ttf", False),
        ("/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Bold.ttf", False),
        ("/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Italic.ttf", False),
        ("/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-BoldItalic.ttf", False),
        ("/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-Regular.ttf", False),
        ("/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-Bold.ttf", False),
        ("/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-Italic.ttf", False),
        ("/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-BoldItalic.ttf", False),
        # Open Sans, Lato, Montserrat
        ("/usr/share/fonts/truetype/open-sans/OpenSans-Regular.ttf", False),
        ("/usr/share/fonts/truetype/open-sans/OpenSans-Bold.ttf", False),
        ("/usr/share/fonts/truetype/open-sans/OpenSans-Italic.ttf", False),
        ("/usr/share/fonts/truetype/open-sans/OpenSans-BoldItalic.ttf", False),
        ("/usr/share/fonts/truetype/lato/Lato-Regular.ttf", False),
        ("/usr/share/fonts/truetype/lato/Lato-Bold.ttf", False),
        ("/usr/share/fonts/truetype/lato/Lato-Italic.ttf", False),
        ("/usr/share/fonts/truetype/lato/Lato-BoldItalic.ttf", False),
        ("/usr/share/fonts/truetype/montserrat/Montserrat-Regular.ttf", False),
        ("/usr/share/fonts/truetype/montserrat/Montserrat-Bold.ttf", False),
        ("/usr/share/fonts/truetype/montserrat/Montserrat-Italic.ttf", False),
        ("/usr/share/fonts/truetype/montserrat/Montserrat-BoldItalic.ttf", False),
        # Ubuntu & Ubuntu Mono
        ("/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf", False),
        ("/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf", False),
        ("/usr/share/fonts/truetype/ubuntu/Ubuntu-RI.ttf", False),
        ("/usr/share/fonts/truetype/ubuntu/Ubuntu-BI.ttf", False),
        ("/usr/share/fonts/truetype/ubuntu/UbuntuMono-R.ttf", True),
        ("/usr/share/fonts/truetype/ubuntu/UbuntuMono-B.ttf", True),
        ("/usr/share/fonts/truetype/ubuntu/UbuntuMono-RI.ttf", True),
        ("/usr/share/fonts/truetype/ubuntu/UbuntuMono-BI.ttf", True),
        # Developer & Noto Mono
        ("/usr/share/fonts/truetype/firacode/FiraCode-Regular.ttf", True),
        ("/usr/share/fonts/truetype/firacode/FiraCode-Bold.ttf", True),
        ("/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Regular.ttf", True),
        ("/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Bold.ttf", True),
        ("/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Italic.ttf", True),
        ("/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-BoldItalic.ttf", True),
        ("/usr/share/fonts/truetype/noto/NotoMono-Regular.ttf", True),
        ("/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf", True),
        ("/usr/share/fonts/truetype/noto/NotoSansMono-Bold.ttf", True),
        # OpenType Google Web Fonts
        ("/usr/share/fonts/opentype/inter/Inter-Regular.otf", False),
        ("/usr/share/fonts/opentype/inter/Inter-Bold.otf", False),
        ("/usr/share/fonts/opentype/inter/Inter-Italic.otf", False),
        ("/usr/share/fonts/opentype/inter/Inter-BoldItalic.otf", False),
        ("/usr/share/fonts/opentype/ebgaramond/EBGaramond12-Regular.otf", False),
        ("/usr/share/fonts/opentype/ebgaramond/EBGaramond12-Bold.otf", False),
        ("/usr/share/fonts/opentype/ebgaramond/EBGaramond12-Italic.otf", False),
        ("/usr/share/fonts/truetype/inconsolata/Inconsolata.otf", True),
    ]
    # Add PT Sans / PT Serif if installed (fonts-paratype)
    pt_dir = "/usr/share/fonts/truetype/paratype"
    if os.path.isdir(pt_dir):
        for fn in sorted(os.listdir(pt_dir)):
            if fn.lower().endswith(".ttf") and fn.startswith(("PTS", "PTN")):
                gf_candidates.append((os.path.join(pt_dir, fn), False))
    # Add downloaded Google Fonts pack (/usr/local/share/fonts/google-web-fonts/)
    gf_dl_dir = "/usr/local/share/fonts/google-web-fonts"
    if os.path.isdir(gf_dl_dir):
        for fn in sorted(os.listdir(gf_dl_dir)):
            if fn.lower().endswith((".ttf", ".otf")):
                gf_candidates.append((os.path.join(gf_dl_dir, fn), False))
    gf_staged = []
    seen_gf = set()
    for src, is_fix in gf_candidates:
        if not os.path.isfile(src):
            continue
        bn = os.path.basename(src)
        if bn in seen_gf:
            continue
        seen_gf.add(bn)
        ext = os.path.splitext(bn)[1].lower()
        stem = os.path.splitext(bn)[0]
        if ext == ".otf":
            sub = "_OpenType"
            eng = "opentype"
        else:
            sub = "_TrueType"
            eng = "truetype"
        shutil.copy2(src, os.path.join(sys_dir, "Fonts", sub, bn))
        with open(os.path.join(sys_dir, "Fonts", f"{stem}.otag"), "wb") as f:
            f.write(build_otag(eng, stem, f"SYS:Fonts/{sub}/{bn}",
                               space_w=600 if is_fix else 278, is_fixed=is_fix))
        gf_staged.append((bn, sub))
    if gf_staged:
        with open(os.path.join(sys_dir, "Fonts", "Google_Web_Fonts.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write("Google Web Fonts Pack (OFL / Apache 2.0)\n")
            f.write("========================================\n")
            f.write(f"Installed files ({len(gf_staged)}) in SYS:Fonts/_TrueType/ and _OpenType/ with .otag descriptors:\n")
            for bn, sub in gf_staged:
                f.write(f"  {sub}/{bn}\n")
    print(f"[build_wb_assets] Web fonts staged: MS Core={len(ms_staged)}, Google={len(gf_staged)}")

    # 2. ISO-8859-1 Clean-room Amiga Bitmap .font + AMBF size files (10/10 standard families + xen)
    bmp_specs = [
        ("topaz",     [8, 9, 11, 16],          "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", True),
        ("courier",   [11, 13, 15, 18, 24],    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", True),
        ("emerald",   [17, 20],                "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",     False),
        ("garnet",    [9, 16],                 "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", True),
        ("helvetica", [9, 11, 13, 15, 18, 24], "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",     False),
        ("opal",      [9, 12],                 "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",     False),
        ("ruby",      [8, 12, 15],             "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",     False),
        ("sapphire",  [14, 19],                "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf",    False),
        ("times",     [11, 13, 15, 18, 24],    "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf",    False),
        ("xen",       [9, 11, 13],             "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",     False),
    ]
    for name, sizes, pil_src, mono in bmp_specs:
        fd = os.path.join(sys_dir, "Fonts", name)
        os.makedirs(fd, exist_ok=True)
        with open(os.path.join(sys_dir, "Fonts", f"{name}.font"), "wb") as f:
            f.write(build_fch(name, sizes))
        for sz in sizes:
            with open(os.path.join(fd, str(sz)), "wb") as f:
                f.write(build_ambf_from_pil(pil_src, sz, mono=mono))

    # Authentic AmigaOS Hunk DiskFontHeader (0x000003F3 / DFH_ID 0x0F80) for diamond/12,18,20
    dia_dir = os.path.join(sys_dir, "Fonts", "diamond")
    os.makedirs(dia_dir, exist_ok=True)
    with open(os.path.join(sys_dir, "Fonts", "diamond.font"), "wb") as f:
        f.write(build_fch("diamond", [12, 18, 20]))
    dia_src = "/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf"
    if not os.path.exists(dia_src):
        dia_src = "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf"
    for sz in [12, 18, 20]:
        with open(os.path.join(dia_dir, str(sz)), "wb") as f:
            f.write(build_hunk_diskfont_from_pil("diamond", dia_src, sz, mono=False))

    # 3. Clean-room Smooth Bezier Compugraphic Intellifont (.otag + .font + CGI2 v2 .type with kern)
    cgi_specs = [
        ("CGTimes",       "/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf", False),
        ("CGTriumvirate", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",  False),
        ("LetterGothic",  "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",  True),
    ]
    for fam, src, is_fixed in cgi_specs:
        tpath = os.path.join(sys_dir, "Fonts", "_Bullet", f"{fam}.type")
        with open(tpath, "wb") as f:
            f.write(build_cgif_v2_from_ttf(src, is_fixed=is_fixed))
        with open(os.path.join(sys_dir, "Fonts", f"{fam}.otag"), "wb") as f:
            f.write(build_otag("bullet", fam, f"SYS:Fonts/_Bullet/{fam}.type",
                               space_w=600 if is_fixed else 250, is_fixed=is_fixed))
        with open(os.path.join(sys_dir, "Fonts", f"{fam}.font"), "wb") as f:
            f.write(build_fch(fam, [12, 18, 24]))

    # 4. Canonical AmigaOS 3.1/3.2 SYS:C/ & SYS:Rexxc/ Command Descriptors
    c_cmds = [
        "AddBuffers", "AddDataTypes", "Alias", "Ask", "Assign", "Avail",
        "BindDrivers", "Break", "CD", "ChangeTaskPri", "Cls", "Compare", "ConClip", "Copy",
        "CPU", "CPUCheck", "CRC32", "DAControl", "Date", "Delete", "Devs", "Dir",
        "DiskChange", "DiskDoctor", "Echo", "Ed", "Edit", "Else", "EndCLI",
        "EndIf", "EndShell", "EndSkip", "Eval", "Execute", "FailAt",
        "FastMemFirst", "Fault", "FileNote", "FixFonts", "Flush", "Get",
        "GetEnv", "Group", "Help", "History", "IconX", "If", "Info", "Install", "IPrefs",
        "Join", "Lab", "Libs", "List", "LoadModule", "LoadMonDrvs", "LoadResource",
        "LoadWB", "Lock", "MagTape", "MakeDir", "MakeLink", "MakePath", "MD5Sum", "Mount", "NewCLI",
        "NewShell", "Open", "Owner", "Path", "Prompt", "Protect", "Quit", "Reboot",
        "Relabel", "RemRAD", "Rename", "RequestChoice", "RequestFile",
        "RequestString", "Resident", "Run", "Search", "Set", "SetClock",
        "SetDate", "SetEcho", "SetEnv", "SetFont", "SetKeyboard", "SetMap", "SetPatch", "SetCPU",
        "Shutdown", "Skip", "Sort", "Stack", "Status", "Touch", "Type", "UnAlias", "UnSet",
        "UnSetEnv", "Version", "Wait", "WBRun", "Which", "Why",
        "Zip", "UnZip", "7z", "LHA", "DTInfo",
        "MountImage", "Unmount", "Dismount", "Rar", "UnRar",
        "GZip", "GunZip", "BZip2", "BunZip2", "XZ", "UnXZ",
        "Tar", "UnArc", "FlexCat", "elf2hunk", "ndk-gcc",
    ]
    for cn in c_cmds:
        cp = os.path.join(sys_dir, "C", cn)
        with open(cp, "w") as f:
            f.write(f"#!AMIGACMD {cn}\n$VER: {cn} 47.1 (25.12.2026) AmigaOS68k Clean-Room\n")
        os.chmod(cp, 0o755)

    rexxc_cmds = ["RX", "RXC", "RXLIB", "RXSET", "TCO", "TCC", "TE", "TS", "HI", "WaitForPort"]
    for rn in rexxc_cmds:
        rp = os.path.join(sys_dir, "Rexxc", rn)
        with open(rp, "w") as f:
            f.write(f"#!AMIGACMD {rn}\n$VER: {rn} 36.23 (25.12.2026) AmigaOS68k Clean-Room\n")
        os.chmod(rp, 0o755)

    # 5. DataType descriptors in SYS:Devs/DataTypes/ (v47.5: 171+ registered DataTypes)
    _dt_v474 = {
        "ACBM", "AmigaIcon", "FTXT", "MOD", "16SV", "DMS", "XPK", "Hunk", "AmigaFont", "SMUS",
        "DEGAS", "NEO", "GEMIMG", "YM", "AtariST", "ATR", "TOS", "AtariARC",
        "PICT", "MacPaint", "ICNS", "CAF", "MacBin", "DMG", "MachO", "Plist", "RSRC",
        "Koala", "SID", "D64", "T64", "C64PRG", "PETSCII", "CBMARC",
        "PCX", "FLI", "VOC", "ANSI", "DOSEXE", "DBF", "DOSARC",
        "TIFF", "CUR", "WMF", "PE", "OLE2", "WinMeta", "VHD",
        "XPM", "ELF", "DEB", "RPM", "CPIO", "ZSTD", "LinuxDoc",
    }
    _dt_v475 = {
        "MAUD", "HEAD", "WORD", "PREF", "IFF",
        "FAXX", "DEEP", "RGFX", "RGBX", "YUVN", "NAIL", "IFFPBM", "REKO",
        "PSD", "DDS", "SunRaster", "SGI", "QRT", "MSP", "WBMP", "ZXSCR",
        "RISCOSSprite", "QL", "PalmIMG", "PCD", "JP2", "AVIF", "HEIC", "JXL",
        "CR2", "WPG", "BeScreen", "DXF", "XFig", "AMF", "PostScript", "VTX",
        "QOA", "WavPack", "AMR", "AAC", "Bonk", "AUD", "SMP", "TX16W",
        "HSN", "MacSND", "RSND", "CDXL", "FILM", "MNG", "DFA",
        "Binary", "Directory", "DocDT", "LZX", "Catalog", "TTF", "Script",
    }
    for dt in ["ILBM", "PNG", "BMP", "JPEG", "GIF", "WEBP", "TGA", "PNM", "QOI", "ICO",
               "ASCII", "AmigaGuide", "8SVX", "WAV", "MP3", "MP2", "FLAC", "AIFF", "AU", "MIDI",
               "ANIM", "AVI", "MPG", "MP4", "PDF", "ZIP", "7Z", "GZIP", "TAR", "LHA",
               "RAR", "BZIP2", "XZ", "LHZ", "ADF", "ADZ", "HDF", "ISO", "BINCUE", "DISKIMG",
               "HTML", "CSS", "JavaScript", "JSON", "XML", "SVG", "WOFF", "WOFF2", "Ogg",
               "WebM", "Brotli", "WASM", "MHTML",
               "Markdown", "Office", "SQLite", "CSV", "YAML"] + sorted(_dt_v474) + sorted(_dt_v475):
        with open(os.path.join(sys_dir, "Devs", "DataTypes", dt), "w") as f:
            ver = "47.5" if dt in _dt_v475 else ("47.4" if dt in _dt_v474 else ("47.3" if dt in ("Markdown", "Office", "SQLite", "CSV", "YAML") else "47.2"))
            f.write(f"DATATYPE={dt}\nVERSION={ver}\n$VER: {dt} {ver} (29.12.2026)\n")
        with open(os.path.join(sys_dir, "Devs", "DataTypes", f"{dt}.info"), "wb") as f:
            f.write(build_info_bytes(4, (100,140,200)))

    # 5b. Real Amiga Monitor Definitions (DEVS:Monitors/ active + Storage/Monitors/ optional)
    def write_monitor(folder, name, mon_id, chipset, hscan, vscan, max_depth, aspect, scanlines, interlace, mono, modes, col, extra_tooltypes=None):
        p = os.path.join(sys_dir, folder, "Monitors", name)
        lines = [
            f"$VER: {name} 47.1 (20.12.2026) AmigaOS68k Monitor Driver",
            f"MONITOR_NAME={name}",
            f"MONITOR_ID=0x{mon_id:08X}",
            f"CHIPSET={chipset}",
            f"HSCAN_KHZ={hscan}",
            f"VSCAN_HZ={vscan}",
            f"MAX_DEPTH={max_depth}",
            f"ASPECT={aspect}",
            f"SCANLINES={1 if scanlines else 0}",
            f"INTERLACE={1 if interlace else 0}",
            f"MONO={1 if mono else 0}",
        ]
        for entry in modes:
            if len(entry) == 7:
                mid, mname, mw, mh, mdep, mflg, mpfmt = entry
                lines.append(f"MODE=0x{mid:08X},{mname},{mw},{mh},{mdep},0x{mflg:X},{mpfmt}")
            else:
                mid, mname, mw, mh, mdep, mflg = entry
                lines.append(f"MODE=0x{mid:08X},{mname},{mw},{mh},{mdep},0x{mflg:X}")
        with open(p, "w") as f:
            f.write("\n".join(lines) + "\n")
        tts = [
            f"MONITOR_ID=0x{mon_id:08X}",
            f"CHIPSET={chipset}",
            f"HSCAN_KHZ={hscan}",
            f"VSCAN_HZ={vscan}",
            f"MAX_DEPTH={max_depth}",
            f"ASPECT={aspect}",
            f"SCANLINES={'YES' if scanlines else 'NO'}",
            f"INTERLACE={'YES' if interlace else 'NO'}",
            f"MONO={'YES' if mono else 'NO'}",
        ]
        if extra_tooltypes:
            tts.extend(extra_tooltypes)
        with open(p + ".info", "wb") as f:
            f.write(build_info_bytes(3, col, tooltypes=tts))

    # Active monitors loaded at boot by LoadMonDrvs (flag bits: 1=ASPECT_4_3, 2=SCANLINES, 4=INTERLACE, 8=OCS_12BIT, 16=MONO_A2024, 32=OVERSCAN, 64=VESA_NATIVE)
    write_monitor("Devs", "PicassoIV", 0x50021000, "PICASSO96", "31-95", "60-85", 32, "1:1", False, False, False, [
        (0x50021000, "PicassoIV:320x240 8bit",     320,  240,  8, 0x00, 1),
        (0x50021001, "PicassoIV:320x240 16bit",    320,  240, 16, 0x00, 4),
        (0x50021002, "PicassoIV:320x240 32bit",    320,  240, 32, 0x00, 6),
        (0x50021100, "PicassoIV:640x480 8bit",     640,  480,  8, 0x40, 1),
        (0x50021101, "PicassoIV:640x480 16bit",    640,  480, 16, 0x40, 4),
        (0x50021102, "PicassoIV:640x480 24bit",    640,  480, 24, 0x40, 2),
        (0x50021103, "PicassoIV:640x480 32bit",    640,  480, 32, 0x40, 6),
        (0x50021200, "PicassoIV:800x600 8bit",     800,  600,  8, 0x40, 1),
        (0x50021201, "PicassoIV:800x600 16bit",    800,  600, 16, 0x40, 4),
        (0x50021202, "PicassoIV:800x600 24bit",    800,  600, 24, 0x40, 2),
        (0x50021203, "PicassoIV:800x600 32bit",    800,  600, 32, 0x40, 6),
        (0x50021300, "PicassoIV:1024x768 8bit",   1024,  768,  8, 0x40, 1),
        (0x50021301, "PicassoIV:1024x768 16bit",  1024,  768, 16, 0x40, 4),
        (0x50021302, "PicassoIV:1024x768 24bit",  1024,  768, 24, 0x40, 2),
        (0x50021303, "PicassoIV:1024x768 32bit",  1024,  768, 32, 0x40, 6),
        (0x50021400, "PicassoIV:1280x720 16bit",  1280,  720, 16, 0x40, 4),
        (0x50021401, "PicassoIV:1280x720 32bit",  1280,  720, 32, 0x40, 6),
        (0x50021402, "PicassoIV:1280x1024 32bit", 1280, 1024, 32, 0x40, 6),
        (0x50021500, "PicassoIV:1600x1200 32bit", 1600, 1200, 32, 0x40, 6),
        (0x50021501, "PicassoIV:1920x1080 32bit", 1920, 1080, 32, 0x40, 6),
    ], (35, 95, 195), extra_tooltypes=[
        "BOARDTYPE=PicassoIV", "DISPLAYCHAIN=YES", "MEMORYCLOCK=50", "NOPLANAR2CHUNKYBLITS=NO"
    ])
    with open(os.path.join(sys_dir, "Devs", "Picasso96Settings"), "w") as f:
        f.write("$VER: Picasso96Settings 2.40 (20.12.2026)\n"
                "BOARD=PicassoIV\nMANUF=2167\nPROD=24\nVRAM_BASE=0x40000000\nVRAM_MB=16\n"
                "MEMORYCLOCK=50\nDISPLAYCHAIN=YES\n"
                "FORMATS=CLUT,R5G6B5PC,R8G8B8,A8R8G8B8,YUV422\n")
    write_monitor("Devs", "RTG_GOP", 0x50001000, "RTG", "48.3", "60", 32, "1:1", False, False, False, [
        (0x50001100, "RTG 640x480",   640,  480, 32, 0x40),
        (0x50001200, "RTG 800x600",   800,  600, 32, 0x40),
        (0x50001300, "RTG 1024x768", 1024,  768, 32, 0x40),
        (0x50001400, "RTG 1280x720", 1280,  720, 32, 0x40),
    ], (45, 115, 195))
    write_monitor("Devs", "VESA", 0x50011000, "VESA", "31-85", "60-85", 32, "1:1", False, False, False, [
        (0x50011000, "VESA 320x200 (0x10F)",   320,  200, 32, 0x01),
        (0x50011101, "VESA 640x400 (0x100)",   640,  400, 32, 0x40),
        (0x50011112, "VESA 640x480 VGA",       640,  480, 32, 0x40),
        (0x50011115, "VESA 800x600 SVGA",      800,  600, 32, 0x40),
        (0x50011118, "VESA 1024x768 XGA",     1024,  768, 32, 0x40),
        (0x5001111B, "VESA 1280x1024 SXGA",   1280, 1024, 32, 0x40),
        (0x50011120, "VESA 1280x720 HD720",   1280,  720, 32, 0x40),
        (0x50011122, "VESA 1280x800 WXGA",    1280,  800, 32, 0x40),
        (0x50011124, "VESA 1360x768 WXGA",    1360,  768, 32, 0x40),
        (0x50011126, "VESA 1440x900 WXGA+",   1440,  900, 32, 0x40),
        (0x50011128, "VESA 1600x1200 UXGA",   1600, 1200, 32, 0x40),
        (0x5001112A, "VESA 1680x1050 WSXGA+", 1680, 1050, 32, 0x40),
        (0x5001112C, "VESA 1920x1080 FHD",    1920, 1080, 32, 0x40),
    ], (55, 145, 185))
    write_monitor("Devs", "PAL", 0x00021000, "AGA", "15.6", "50", 8, "4:3", True, False, False, [
        (0x00021000, "PAL Low Res",         320, 256, 8, 0x0B),
        (0x00021004, "PAL Low Res Laced",   320, 512, 8, 0x0F),
        (0x00029000, "PAL High Res",        640, 256, 8, 0x0B),
        (0x00029004, "PAL High Res Laced",  640, 512, 8, 0x07),
        (0x00029020, "PAL SuperHigh Res",  1280, 256, 8, 0x0B),
    ], (195, 105, 45))
    write_monitor("Devs", "NTSC", 0x00011000, "AGA", "15.7", "60", 8, "4:3", True, False, False, [
        (0x00011000, "NTSC Low Res",        320, 200, 8, 0x0B),
        (0x00011004, "NTSC Low Res Laced",  320, 400, 8, 0x0F),
        (0x00019000, "NTSC High Res",       640, 200, 8, 0x0B),
        (0x00019004, "NTSC High Res Laced", 640, 400, 8, 0x07),
    ], (175, 75, 75))
    write_monitor("Devs", "Multiscan", 0x00031000, "AGA", "29.3", "58", 8, "4:3", False, False, False, [
        (0x00039024, "Multiscan Productivity", 640, 480, 8, 0x01),
        (0x00039025, "Multiscan Laced",        640, 960, 8, 0x05),
    ], (65, 150, 95))
    write_monitor("Devs", "DblPAL", 0x000A1000, "AGA", "27.5", "48", 8, "4:3", False, False, False, [
        (0x000A9000, "DblPAL High Res",        640, 512, 8, 0x01),
        (0x000A1000, "DblPAL Low Res",         320, 512, 8, 0x01),
    ], (95, 130, 185))
    write_monitor("Devs", "DblNTSC", 0x00091000, "AGA", "27.5", "58", 8, "4:3", False, False, False, [
        (0x00099000, "DblNTSC High Res",       640, 400, 8, 0x01),
    ], (125, 110, 180))

    # Optional monitors in SYS:Storage/Monitors/ (double-click or copy to Devs:Monitors/ to activate)
    write_monitor("Storage", "Euro36", 0x00071000, "ECS", "15.8", "72", 4, "4:3", True, False, False, [
        (0x00079000, "Euro36 High Res", 640, 200, 4, 0x0B),
    ], (140, 140, 90))
    write_monitor("Storage", "Euro72", 0x00061000, "AGA", "31.4", "70", 8, "4:3", False, False, False, [
        (0x00069024, "Euro72 Productivity", 640, 400, 8, 0x01),
    ], (90, 150, 140))
    write_monitor("Storage", "Super72", 0x00081000, "AGA", "24.6", "72", 8, "4:3", False, False, False, [
        (0x00089024, "Super72 SuperHigh", 800, 600, 8, 0x01),
    ], (120, 100, 170))
    write_monitor("Storage", "A2024", 0x00041000, "ECS", "15.7", "15", 2, "4:3", False, False, True, [
        (0x00041000, "A2024 10Hz Mono", 1008, 800, 2, 0x11),
        (0x00049000, "A2024 15Hz Mono", 1024, 800, 2, 0x11),
    ], (115, 120, 115))
    write_monitor("Storage", "VGAOnly", 0x00051000, "ECS", "31.5", "60", 8, "4:3", False, False, False, [
        (0x00051000, "VGAOnly 640x480", 640, 480, 8, 0x01),
    ], (100, 110, 130))

    # 5c. DOSDrivers, Keymaps, Printers, MountList & System Config
    handler_drivers = {
        "Devs": [
            ("PIPE",    "L:Queue-Handler",   "PIPE: FIFO IPC stream"),
            ("AUX",     "L:Aux-Handler",     "AUX: interactive serial console"),
            ("SPEAK",   "L:Speak-Handler",   "SPEAK: Klatt speech synthesizer"),
            ("CON",     "L:Con-Handler",     "CON: cooked console"),
            ("RAW",     "L:Con-Handler",     "RAW: raw console"),
            ("KCON",    "L:KingCON-handler", "KCON: KingCON-compatible console"),
            ("KRAW",    "L:KingCON-handler", "KRAW: KingCON-compatible raw console"),
            ("VNC",     "L:ViNCEd-Handler",  "VNC: ViNCEd-compatible console"),
            ("APIPE",   "L:APipe-Handler",   "APIPE: command execution pipe"),
            ("AWNPIPE", "L:AWNPipe-Handler", "AWNPIPE: bidirectional ARexx GUI pipe"),
            ("MEM",     "L:MEM-Handler",     "MEM: raw memory stream"),
            ("ID",      "L:ID-Handler",      "ID: monotonic 16-digit ID generator"),
            ("NOP",     "L:NOP-Handler",     "NOP: bit-bucket sink alias"),
            ("INET",    "L:INET-Handler",    "INET: TCP stream socket alias"),
            ("URL",     "L:URL-Handler",     "URL: HTTP/HTTPS URL reader"),
            ("FTP",     "L:FTP-Handler",     "FTP: passive FTP RETR stream"),
            ("AHI",     "L:AHI-Handler",     "AHI: AHI PCM audio playback"),
            ("MIDI",    "L:MIDI-Handler",    "MIDI: raw MIDI output stream"),
            ("SPOOL",   "L:Spool-Handler",   "SPOOL: print/PDF spooler stream"),
            ("ROOT",    "L:root-handler",    "ROOT: virtual volume/assign directory"),
            ("USBPAR",  "L:Port-Handler",    "USBPAR: parallel-to-USB print engine (usbparallel.device)"),
            ("USBSER",  "L:Port-Handler",    "USBSER: host USB serial / printer redirect (usbserial.device)"),
            ("NETSER",  "L:Port-Handler",    "NETSER: serial-to-TCP network redirect (netserial.device)"),
        ],
        "Storage": [
            ("PRT",    "L:Port-Handler",   "PRT: printer spooler / USB print engine"),
            ("SER",    "L:Port-Handler",   "SER: USB serial / USB printer / TCP redirect"),
            ("PAR",    "L:Port-Handler",   "PAR: parallel-to-USB print engine"),
            ("NULL",   "L:Null-Handler",   "NULL: bit-bucket sink"),
            ("QUEUE",  "L:Queue-Handler",  "QUEUE: buffered FIFO queue"),
            ("TCP",    "L:TCP-Handler",    "TCP: raw TCP stream socket"),
            ("HTTP",   "L:HTTP-Handler",   "HTTP: HTTP/1.0 GET handler"),
            ("HTTPS",  "L:HTTPS-Handler",  "HTTPS: HTTPS GET handler"),
            ("CLIP",   "L:CLIP-Handler",   "CLIP: shared system clipboard"),
            ("FIFO",   "L:FIFO-Handler",   "FIFO: isolated named FIFO pipe"),
            ("AUDIO",  "L:AUDIO-Handler",  "AUDIO: PCM audio playback"),
            ("RANDOM", "L:RANDOM-Handler", "RANDOM: PRNG byte stream"),
            ("ZERO",   "L:ZERO-Handler",   "ZERO: infinite zero stream"),
            ("DEV",    "L:Device-Handler", "DEV: raw block device (PROTECT=DH?)"),
            ("PS",     "L:Spool-Handler",  "PS: PostScript print spooler"),
            ("PDF",    "L:Spool-Handler",  "PDF: PDF print spooler"),
            ("MS0",    "L:fat95",          "MS0: FAT95 volume template"),
            ("NTFS0",  "L:NTFileSystem3G", "NTFS0: NTFS-3G volume template"),
            ("SMB0",   "L:smb2-handler",   "SMB0: SMB2 share template"),
            ("NFS0",   "L:nfs-handler",    "NFS0: NFS share template"),
        ],
    }
    block_drivers = {
        "Devs": [
            ("PC0", "L:CrossDOSFileSystem", "mfm.device", 0,
             "Surfaces = 2\nBlocksPerTrack = 9\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 5\nBufMemType = 1\nDosType = 0x4D534400\n"),
            ("RAD", "", "ramdrive.device", 0,
             "Surfaces = 2\nBlocksPerTrack = 11\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 10\nBufMemType = 1\nDosType = 0x444F5303\n"),
            ("CD0", "L:CDFileSystem", "cd.device", 0,
             "Surfaces = 1\nBlocksPerTrack = 1\nBlockSize = 2048\nLowCyl = 0\nHighCyl = 333000\nBuffers = 30\nBufMemType = 1\nDosType = 0x43443031\n"),
        ],
        "Storage": [
            ("PC1", "L:CrossDOSFileSystem", "mfm.device", 1,
             "Surfaces = 2\nBlocksPerTrack = 9\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 5\nBufMemType = 1\nDosType = 0x4D534400\n"),
            ("DF0", "L:FastFileSystem", "trackdisk.device", 0,
             "Surfaces = 2\nBlocksPerTrack = 11\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 5\nBufMemType = 1\nDosType = 0x444F5303\n"),
            ("DF1", "L:FastFileSystem", "trackdisk.device", 1,
             "Surfaces = 2\nBlocksPerTrack = 11\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 5\nBufMemType = 1\nDosType = 0x444F5303\n"),
            ("DAC0", "L:FastFileSystem", "trackfile.device", 0,
             "Surfaces = 2\nBlocksPerTrack = 11\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 10\nBufMemType = 1\nDosType = 0x444F5303\n"),
            ("DAC1", "L:FastFileSystem", "trackfile.device", 1,
             "Surfaces = 2\nBlocksPerTrack = 11\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 10\nBufMemType = 1\nDosType = 0x444F5303\n"),
            ("DAC2", "L:FastFileSystem", "trackfile.device", 2,
             "Surfaces = 2\nBlocksPerTrack = 11\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 10\nBufMemType = 1\nDosType = 0x444F5303\n"),
            ("DAC3", "L:FastFileSystem", "trackfile.device", 3,
             "Surfaces = 2\nBlocksPerTrack = 11\nBlockSize = 512\nLowCyl = 0\nHighCyl = 79\nBuffers = 10\nBufMemType = 1\nDosType = 0x444F5303\n"),
        ],
    }
    for folder in ("Devs", "Storage"):
        for dname, handler, desc in handler_drivers[folder]:
            dp = os.path.join(sys_dir, folder, "DOSDrivers", dname)
            with open(dp, "w") as f:
                f.write(
                    f"/* {dname} DOSDriver ({desc}) */\n"
                    f"Handler = {handler}\n"
                    f"StackSize = 8192\nPriority = 5\nGlobVec = -1\nActivate = 1\n"
                )
            with open(dp + ".info", "wb") as f:
                f.write(build_info_bytes(4, (105, 130, 165), default_tool="C:Mount"))
        for dname, fs_hnd, dev_name, unit, geom in block_drivers[folder]:
            dp = os.path.join(sys_dir, folder, "DOSDrivers", dname)
            fs_line = f"FileSystem = {fs_hnd}\n" if fs_hnd else ""
            with open(dp, "w") as f:
                f.write(
                    f"/* {dname} DOSDriver ({dev_name} unit {unit}) */\n"
                    f"{fs_line}Device = {dev_name}\nUnit = {unit}\n"
                    f"{geom}StackSize = 8192\nPriority = 5\nGlobVec = -1\nActivate = 1\n"
                )
            with open(dp + ".info", "wb") as f:
                f.write(build_info_bytes(4, (105, 130, 165), default_tool="C:Mount"))

    for sdt in ["PCX", "TIFF", "MacPaint", "SunRaster"]:
        sp = os.path.join(sys_dir, "Storage", "DataTypes", sdt)
        with open(sp, "w") as f:
            f.write(f"DATATYPE={sdt}\nVERSION=47.1\n$VER: {sdt} 47.1 (25.12.2026) Storage DataType\n")
        with open(sp + ".info", "wb") as f:
            f.write(build_info_bytes(4, (100, 140, 200)))

    with open(os.path.join(sys_dir, "Devs", "MountList"), "w") as f:
        f.write(
            "/* AmigaOS68k Standard MountList */\n"
            "PIPE:\n  Handler = L:Queue-Handler\n  StackSize = 4096\n  Priority = 5\n  GlobVec = -1\n  Activate = 1\n#\n"
            "AUX:\n  Handler = L:Aux-Handler\n  StackSize = 4096\n  Priority = 5\n  GlobVec = -1\n  Activate = 1\n#\n"
            "SPEAK:\n  Handler = L:Speak-Handler\n  StackSize = 8192\n  Priority = 5\n  GlobVec = -1\n  Activate = 1\n#\n"
            "RAD:\n  Device = ramdrive.device\n  Unit = 0\n  Surfaces = 2\n  BlocksPerTrack = 11\n  BlockSize = 512\n  LowCyl = 0\n  HighCyl = 79\n  Buffers = 10\n  BufMemType = 1\n  DosType = 0x444F5303\n  Activate = 1\n#\n"
            "PC0:\n  FileSystem = L:CrossDOSFileSystem\n  Device = mfm.device\n  Unit = 0\n  Surfaces = 2\n  BlocksPerTrack = 9\n  BlockSize = 512\n  LowCyl = 0\n  HighCyl = 79\n  Buffers = 5\n  BufMemType = 1\n  DosType = 0x4D534400\n  Activate = 1\n#\n"
            "CD0:\n  FileSystem = L:CDFileSystem\n  Device = cd.device\n  Unit = 0\n  Surfaces = 1\n  BlocksPerTrack = 1\n  BlockSize = 2048\n  LowCyl = 0\n  HighCyl = 333000\n  Buffers = 30\n  BufMemType = 1\n  DosType = 0x43443031\n  Activate = 1\n#\n"
            "DAC0:\n  FileSystem = L:FastFileSystem\n  Device = trackfile.device\n  Unit = 0\n  Surfaces = 2\n  BlocksPerTrack = 11\n  BlockSize = 512\n  LowCyl = 0\n  HighCyl = 79\n  Buffers = 10\n  BufMemType = 1\n  DosType = 0x444F5303\n  Activate = 1\n#\n"
        )
    with open(os.path.join(sys_dir, "Devs", "NSDPatch.cfg"), "w") as f:
        f.write(
            "; AmigaOS68k NSD64 configuration\n"
            "DEVICE scsi.device 0..7 64BIT\n"
            "DEVICE pcblk.device 0..7 64BIT\n"
            "DEVICE trackdisk.device 0..3 64BIT\n"
            "DEVICE ramdrive.device 0..3 64BIT\n"
            "DEVICE trackfile.device 0..7 64BIT\n"
            "DEVICE mfm.device 0..3 64BIT\n"
            "DEVICE cd.device 0..3 NSD\n"
            "DEVICE carddisk.device 0 NSD\n"
        )
    with open(os.path.join(sys_dir, "Devs", "system-configuration"), "wb") as f:
        f.write(b"SYSCONF47\x00")

    def build_amkm_keymap(name):
        # 276 bytes: "AMKM" (4) + name[16] + Unshifted[80] + Shifted[80] + Alt[80] + dead[8][2] (16)
        unsh = bytearray([
            # 0x00..0x0F
            ord('`'), ord('1'), ord('2'), ord('3'), ord('4'), ord('5'), ord('6'), ord('7'),
            ord('8'), ord('9'), ord('0'), ord('-'), ord('='), ord('\\'), 0, ord('0'),
            # 0x10..0x1F
            ord('q'), ord('w'), ord('e'), ord('r'), ord('t'), ord('y'), ord('u'), ord('i'),
            ord('o'), ord('p'), ord('['), ord(']'), 0, ord('1'), ord('2'), ord('3'),
            # 0x20..0x2F
            ord('a'), ord('s'), ord('d'), ord('f'), ord('g'), ord('h'), ord('j'), ord('k'),
            ord('l'), ord(';'), ord('\''), 0, 0, ord('4'), ord('5'), ord('6'),
            # 0x30..0x3F
            ord('<'), ord('z'), ord('x'), ord('c'), ord('v'), ord('b'), ord('n'), ord('m'),
            ord(','), ord('.'), ord('/'), 0, ord('.'), ord('7'), ord('8'), ord('9'),
            # 0x40..0x4F
            ord(' '), 8, 9, 10, 10, 0x1B, 0x7F, 0, 0, 0, ord('-'), 0, 0, 0, 0, 0,
        ])
        shft = bytearray([
            # 0x00..0x0F
            ord('~'), ord('!'), ord('@'), ord('#'), ord('$'), ord('%'), ord('^'), ord('&'),
            ord('*'), ord('('), ord(')'), ord('_'), ord('+'), ord('|'), 0, ord('0'),
            # 0x10..0x1F
            ord('Q'), ord('W'), ord('E'), ord('R'), ord('T'), ord('Y'), ord('U'), ord('I'),
            ord('O'), ord('P'), ord('{'), ord('}'), 0, ord('1'), ord('2'), ord('3'),
            # 0x20..0x2F
            ord('A'), ord('S'), ord('D'), ord('F'), ord('G'), ord('H'), ord('J'), ord('K'),
            ord('L'), ord(':'), ord('"'), 0, 0, ord('4'), ord('5'), ord('6'),
            # 0x30..0x3F
            ord('>'), ord('Z'), ord('X'), ord('C'), ord('V'), ord('B'), ord('N'), ord('M'),
            ord('<'), ord('>'), ord('?'), 0, ord('.'), ord('7'), ord('8'), ord('9'),
            # 0x40..0x4F
            ord(' '), 8, 9, 10, 10, 0x1B, 0x7F, 0, 0, 0, ord('-'), 0, 0, 0, 0, 0,
        ])
        alt = bytearray(unsh)
        # Common AltGr accents/symbols (ISO-8859-1)
        alt[0x02] = ord('@'); alt[0x03] = 0xA3; alt[0x04] = 0xA4; alt[0x05] = 0xA5
        alt[0x12] = 0xA4; alt[0x13] = 0xAE; alt[0x20] = 0xE6; alt[0x22] = 0xF0
        alt[0x33] = 0xE7; alt[0x36] = 0xF1; alt[0x37] = 0xB5; alt[0x18] = 0xF8
        # dead[8][2]: {rawkey, accent} where 1=acute 2=grave 3=circ 4=tilde 5=diaeresis
        dead = []

        k = name.lower()
        if k == "gb":
            shft[0x02] = ord('"'); shft[0x03] = 0xA3; shft[0x2A] = ord('@')
            shft[0x0D] = ord('~'); unsh[0x0D] = ord('#'); alt[0x04] = 0xA4
            dead = [(0x00, 2)]
        elif k in ("d", "ch1", "ch2"):
            # QWERTZ
            unsh[0x15], shft[0x15] = ord('z'), ord('Z')
            unsh[0x31], shft[0x31] = ord('y'), ord('Y')
            unsh[0x0C] = 0xDF; shft[0x0C] = ord('?')
            shft[0x02] = ord('"'); shft[0x03] = 0xA7
            unsh[0x1A], shft[0x1A] = 0xFC, 0xDC  # ü/Ü
            unsh[0x29], shft[0x29] = 0xF6, 0xD6  # ö/Ö
            unsh[0x2A], shft[0x2A] = 0xE4, 0xC4  # ä/Ä
            alt[0x10] = ord('@'); alt[0x12] = 0xA4; alt[0x07] = ord('{')
            alt[0x08] = ord('['); alt[0x09] = ord(']'); alt[0x0A] = ord('}')
            alt[0x0C] = ord('\\'); alt[0x1B] = ord('~'); alt[0x30] = ord('|')
            dead = [(0x00, 3), (0x0D, 1)]
        elif k in ("f", "be", "cdn"):
            # AZERTY (f/be) or Canadian French (cdn)
            if k in ("f", "be"):
                unsh[0x10], shft[0x10] = ord('a'), ord('A')
                unsh[0x11], shft[0x11] = ord('z'), ord('Z')
                unsh[0x20], shft[0x20] = ord('q'), ord('Q')
                unsh[0x31], shft[0x31] = ord('w'), ord('W')
                unsh[0x29], shft[0x29] = ord('m'), ord('M')
                unsh[0x02] = 0xE9; shft[0x02] = ord('2')  # é
                unsh[0x07] = 0xE8; shft[0x07] = ord('7')  # è
                unsh[0x09] = 0xE7; shft[0x09] = ord('9')  # ç
                unsh[0x0A] = 0xE0; shft[0x0A] = ord('0')  # à
                alt[0x02] = ord('~'); alt[0x03] = ord('#'); alt[0x04] = ord('{')
                alt[0x05] = ord('['); alt[0x06] = ord('|'); alt[0x07] = ord('`')
                alt[0x08] = ord('\\'); alt[0x09] = ord('^'); alt[0x0A] = ord('@')
                alt[0x0B] = ord(']'); alt[0x0C] = ord('}')
            dead = [(0x1A, 3), (0x1B, 5), (0x0D, 2)]
        elif k in ("s", "dk", "n", "fi", "is"):
            unsh[0x1A], shft[0x1A] = 0xE5, 0xC5  # å/Å
            if k in ("dk", "n"):
                unsh[0x29], shft[0x29] = 0xE6, 0xC6  # æ/Æ
                unsh[0x2A], shft[0x2A] = 0xF8, 0xD8  # ø/Ø
            else:
                unsh[0x29], shft[0x29] = 0xF6, 0xD6  # ö/Ö
                unsh[0x2A], shft[0x2A] = 0xE4, 0xC4  # ä/Ä
            if k == "is":
                unsh[0x0B], shft[0x0B] = 0xFE, 0xDE  # þ/Þ
                unsh[0x1B], shft[0x1B] = 0xF0, 0xD0  # ð/Ð
            alt[0x02] = ord('@'); alt[0x03] = 0xA3; alt[0x04] = ord('$')
            alt[0x07] = ord('{'); alt[0x08] = ord('['); alt[0x09] = ord(']'); alt[0x0A] = ord('}')
            dead = [(0x0D, 1), (0x1B, 5)]
        elif k in ("i", "e", "pt", "po"):
            shft[0x02] = ord('"')
            if k == "e":
                unsh[0x29], shft[0x29] = 0xF1, 0xD1  # ñ/Ñ
                shft[0x03] = 0xB7; unsh[0x0C] = 0xA1; shft[0x0C] = 0xBF
                alt[0x02] = ord('@'); alt[0x03] = ord('#'); alt[0x04] = ord('~')
                alt[0x1A] = ord('['); alt[0x1B] = ord(']')
            elif k in ("pt", "po"):
                unsh[0x29], shft[0x29] = 0xE7, 0xC7  # ç/Ç
                unsh[0x1B] = ord('~')
            else:
                unsh[0x1A] = 0xE8; unsh[0x29] = 0xF2; unsh[0x2A] = 0xE0
            dead = [(0x0D, 1), (0x1A, 2), (0x1B, 4)]
        elif k == "usa2":
            # Dvorak layout
            dv_u = "'\",.pyfgcrl/=\\0123aoeuidhtns-456;qjkxbmwvz"
            for idx, ch in enumerate(dv_u[:14]):
                if idx < 14: unsh[0x10 + idx] = ord(ch)
            unsh[0x10], shft[0x10] = ord('\''), ord('"')
            unsh[0x11], shft[0x11] = ord(','), ord('<')
            unsh[0x12], shft[0x12] = ord('.'), ord('>')
            unsh[0x13], shft[0x13] = ord('p'), ord('P')
            unsh[0x14], shft[0x14] = ord('y'), ord('Y')
            unsh[0x15], shft[0x15] = ord('f'), ord('F')
            unsh[0x16], shft[0x16] = ord('g'), ord('G')
            unsh[0x17], shft[0x17] = ord('c'), ord('C')
            unsh[0x18], shft[0x18] = ord('r'), ord('R')
            unsh[0x19], shft[0x19] = ord('l'), ord('L')
            dead = [(0x00, 2)]
        elif k == "nl":
            shft[0x02] = ord('"'); alt[0x12] = 0xA4
            dead = [(0x00, 2), (0x0D, 1), (0x1A, 5), (0x1B, 4)]
        elif k in ("pl", "cz", "hu", "si"):
            if k in ("cz", "hu", "si"):
                unsh[0x15], shft[0x15] = ord('z'), ord('Z')
                unsh[0x31], shft[0x31] = ord('y'), ord('Y')
            if k == "pl":
                alt[0x20] = 0xB1; alt[0x33] = 0xE6; alt[0x12] = 0xEA
                alt[0x28] = 0xB3; alt[0x36] = 0xF1; alt[0x18] = 0xF3
                alt[0x21] = 0xB6; alt[0x32] = 0xBC; alt[0x31] = 0xBF
            dead = [(0x0D, 1), (0x1A, 5)]
        elif k == "tr":
            unsh[0x1A], shft[0x1A] = 0xF0, 0xD0
            unsh[0x1B], shft[0x1B] = 0xFC, 0xDC
            unsh[0x29], shft[0x29] = 0xFE, 0xDE
            unsh[0x2A], shft[0x2A] = 0xFD, 0xDD
            alt[0x10] = ord('@'); alt[0x12] = 0xA4
            dead = [(0x00, 3)]
        elif k == "gr":
            # Greek (keep ASCII Latin primary, AltGr toggles high-bit Latin-7 hints)
            alt[0x10] = 0xB1; alt[0x12] = 0xE5; alt[0x18] = 0xDF
            dead = [(0x0D, 1)]
        elif k == "ru":
            # Russian phonetic AltGr layer
            alt[0x10] = 0xD9; alt[0x12] = 0xD3; alt[0x20] = 0xC0
            dead = [(0x00, 2)]
        else:
            # usa1, usa0
            dead = [(0x00, 2)]

        nm_b = name.encode("ascii", errors="ignore")[:15].ljust(16, b"\x00")
        dead_b = bytearray(16)
        for idx, (rk, acc) in enumerate(dead[:8]):
            dead_b[idx * 2] = rk & 0x7F
            dead_b[idx * 2 + 1] = acc & 0xFF
        out = b"AMKM" + nm_b + bytes(unsh) + bytes(shft) + bytes(alt) + bytes(dead_b)
        assert len(out) == 276
        return out

    for km in ["usa1", "usa2", "gb", "d", "f", "i", "e", "s", "dk", "n", "ch1", "ch2", "cdn"]:
        kp = os.path.join(sys_dir, "Devs", "Keymaps", km)
        with open(kp, "wb") as f:
            f.write(build_amkm_keymap(km))
        with open(kp + ".info", "wb") as f:
            f.write(build_info_bytes(4, (130, 100, 175)))
    for km in ["be", "ch1", "ch2", "cz", "dk", "e", "f", "fi", "gb", "gr", "hu", "i", "is", "n", "nl", "pl", "po", "pt", "ru", "s", "si", "tr", "usa0"]:
        kp = os.path.join(sys_dir, "Storage", "Keymaps", km)
        with open(kp, "wb") as f:
            f.write(build_amkm_keymap(km))
        with open(kp + ".info", "wb") as f:
            f.write(build_info_bytes(4, (130, 100, 175)))

    for pn in ["GraphicsPDF", "Generic", "PostScript", "EpsonQ", "EpsonX", "HP_LaserJet", "HP_DeskJet"]:
        pp = os.path.join(sys_dir, "Devs", "Printers", pn)
        with open(pp, "w") as f:
            f.write(f"$VER: {pn} 47.1 (25.12.2026) AmigaOS68k Printer Driver\nPRINTER={pn}\nCOLOR=YES\n")
        with open(pp + ".info", "wb") as f:
            f.write(build_info_bytes(4, (135, 145, 160)))
    vendor_printers = [
        ("Epson_ESCP2", "EPSON", "ESCP2", "USB,WIFI"),
        ("Epson_ESCPR", "EPSON", "ESCPR", "USB,WIFI"),
        ("HP_PCL3_DeskJet", "HP", "PCL3GUI", "USB,WIFI"),
        ("HP_PCL5_LaserJet", "HP", "PCL5C", "USB,WIFI"),
        ("Canon_BJC_PIXMA", "CANON", "BJC", "USB,WIFI"),
        ("Canon_AirPrint_PWG", "CANON", "PWG-RASTER", "USB,WIFI"),
    ]
    for pn, vnd, pdl, trans in vendor_printers:
        pp = os.path.join(sys_dir, "Devs", "Printers", pn)
        with open(pp, "w") as f:
            f.write(
                f"$VER: {pn} 47.2 (25.12.2026) AmigaOS68k Vendor Printer Driver\n"
                f"PRINTER={pn}\nVENDOR={vnd}\nPDL={pdl}\nTRANSPORT={trans}\nCOLOR=YES\n"
            )
        with open(pp + ".info", "wb") as f:
            f.write(build_info_bytes(4, (115, 145, 180)))
    for pn in [
        "Brother_HR-15XL", "CalComp_ColorMaster", "CanonBJ", "CBM_MPS1000",
        "Diablo_630", "Diablo_Advantage_D25", "Epson_Stylus", "HP_DeskJet_500C",
        "HP_LaserJet_4", "HP_PaintJet", "IBM_Proprinter", "NEC_Pinwriter",
        "OKI_92", "Okidata_293I", "Qume_LetterPro_20", "Toshiba_P351C",
    ]:
        pp = os.path.join(sys_dir, "Storage", "Printers", pn)
        with open(pp, "w") as f:
            f.write(f"$VER: {pn} 47.1 (25.12.2026) AmigaOS68k Printer Driver\nPRINTER={pn}\n")
        with open(pp + ".info", "wb") as f:
            f.write(build_info_bytes(4, (135, 145, 160)))

    # 5d. Locale (30 FORM CTRY Countries, 15 Languages, 60 IFF FORM CTLG Catalogs, 9 Guides + per-command .help)
    def build_ctry_iff(lang, dec, grp, datefmt, timefmt, curr):
        payload = (
            lang.encode("ascii", errors="ignore")[:15].ljust(16, b"\x00")
            + dec.encode("latin1", errors="replace")[:3].ljust(4, b"\x00")
            + grp.encode("latin1", errors="replace")[:3].ljust(4, b"\x00")
            + datefmt.encode("ascii", errors="ignore")[:15].ljust(16, b"\x00")
            + timefmt.encode("ascii", errors="ignore")[:15].ljust(16, b"\x00")
            + curr.encode("latin1", errors="replace")[:7].ljust(8, b"\x00")
        )
        assert len(payload) == 64
        body = b"CTRY" + wbe32(len(payload)) + payload
        return b"FORM" + wbe32(4 + len(body)) + b"CTRY" + body

    country_defs = [
        ("argentina",      "espanol",    ",", ".", "%d/%m/%Y", "%H:%M:%S", "ARS"),
        ("australia",      "english",    ".", ",", "%d/%m/%Y", "%H:%M:%S", "AUD"),
        ("austria",        "deutsch",    ",", ".", "%d.%m.%Y", "%H:%M:%S", "EUR"),
        ("belgium",        "francais",   ",", ".", "%d/%m/%Y", "%H:%M:%S", "EUR"),
        ("brazil",         "portugues",  ",", ".", "%d/%m/%Y", "%H:%M:%S", "BRL"),
        ("canada",         "english",    ".", ",", "%Y-%m-%d", "%H:%M:%S", "CAD"),
        ("czech_republic", "czech",      ",", " ", "%d.%m.%Y", "%H:%M:%S", "CZK"),
        ("denmark",        "dansk",      ",", ".", "%d-%m-%Y", "%H:%M:%S", "DKK"),
        ("finland",        "suomi",      ",", " ", "%d.%m.%Y", "%H:%M:%S", "EUR"),
        ("france",         "francais",   ",", " ", "%d/%m/%Y", "%H:%M:%S", "EUR"),
        ("germany",        "deutsch",    ",", ".", "%d.%m.%Y", "%H:%M:%S", "EUR"),
        ("greece",         "greek",      ",", ".", "%d/%m/%Y", "%H:%M:%S", "EUR"),
        ("hungary",        "magyar",     ",", " ", "%Y.%m.%d", "%H:%M:%S", "HUF"),
        ("iceland",        "english",    ",", ".", "%d.%m.%Y", "%H:%M:%S", "ISK"),
        ("ireland",        "english",    ".", ",", "%d/%m/%Y", "%H:%M:%S", "EUR"),
        ("italy",          "italiano",   ",", ".", "%d/%m/%Y", "%H:%M:%S", "EUR"),
        ("japan",          "english",    ".", ",", "%Y/%m/%d", "%H:%M:%S", "JPY"),
        ("netherlands",    "nederlands", ",", ".", "%d-%m-%Y", "%H:%M:%S", "EUR"),
        ("new_zealand",    "english",    ".", ",", "%d/%m/%Y", "%H:%M:%S", "NZD"),
        ("norway",         "norsk",      ",", " ", "%d.%m.%Y", "%H:%M:%S", "NOK"),
        ("poland",         "polski",     ",", " ", "%d.%m.%Y", "%H:%M:%S", "PLN"),
        ("portugal",       "portugues",  ",", ".", "%d/%m/%Y", "%H:%M:%S", "EUR"),
        ("russia",         "english",    ",", " ", "%d.%m.%Y", "%H:%M:%S", "RUB"),
        ("slovenia",       "english",    ",", ".", "%d.%m.%Y", "%H:%M:%S", "EUR"),
        ("spain",          "espanol",    ",", ".", "%d/%m/%Y", "%H:%M:%S", "EUR"),
        ("sweden",         "svenska",    ",", " ", "%Y-%m-%d", "%H:%M:%S", "SEK"),
        ("switzerland",    "deutsch",    ".", "'", "%d.%m.%Y", "%H:%M:%S", "CHF"),
        ("turkey",         "english",    ",", ".", "%d.%m.%Y", "%H:%M:%S", "TRY"),
        ("united_kingdom", "english",    ".", ",", "%d/%m/%Y", "%H:%M:%S", "GBP"),
        ("usa",            "english",    ".", ",", "%Y-%m-%d", "%H:%M:%S", "USD"),
    ]
    for ctry, clang, cdec, cgrp, cdate, ctime, ccurr in country_defs:
        with open(os.path.join(sys_dir, "Locale", "Countries", f"{ctry}.country"), "wb") as f:
            f.write(build_ctry_iff(clang, cdec, cgrp, cdate, ctime, ccurr))
    languages = [
        "english", "deutsch", "francais", "espanol", "italiano",
        "svenska", "nederlands", "polski", "dansk", "norsk",
        "portugues", "suomi", "czech", "magyar", "greek",
    ]
    for lang in languages:
        with open(os.path.join(sys_dir, "Locale", "Languages", f"{lang}.language"), "w") as f:
            f.write(f"$VER: {lang}.language 47.1 (25.12.2026)\nLANGUAGE={lang}\n")

    def build_ctlg_iff(lang, ver_str, entries):
        def chunk(cid, payload):
            pad = b"\x00" if (len(payload) & 1) else b""
            return cid + wbe32(len(payload)) + payload + pad
        fver = (ver_str + "\x00").encode("latin1", errors="replace")
        lgb = (lang + "\x00").encode("latin1", errors="replace")
        strs = bytearray()
        for sid, text in entries:
            tb = text.encode("latin1", errors="replace") + b"\x00"
            pad_len = ((len(tb) + 3) & ~3) - len(tb)
            strs += wbe32(sid) + wbe32(len(tb)) + tb + (b"\x00" * pad_len)
        body = chunk(b"FVER", fver) + chunk(b"LANG", lgb) + chunk(b"STRS", bytes(strs))
        return b"FORM" + wbe32(4 + len(body)) + b"CTLG" + body

    cat_translations = {
        "deutsch":    {"wb_menu": "Workbench", "wb_open": "Öffnen", "wb_info": "Informationen", "save": "Speichern", "use": "Benutzen", "cancel": "Abbrechen", "ok": "OK", "err": "Fehler"},
        "francais":   {"wb_menu": "Workbench", "wb_open": "Ouvrir", "wb_info": "Information", "save": "Sauver", "use": "Utiliser", "cancel": "Annuler", "ok": "OK", "err": "Erreur"},
        "espanol":    {"wb_menu": "Workbench", "wb_open": "Abrir", "wb_info": "Información", "save": "Guardar", "use": "Usar", "cancel": "Cancelar", "ok": "Aceptar", "err": "Error"},
        "italiano":   {"wb_menu": "Workbench", "wb_open": "Apri", "wb_info": "Informazioni", "save": "Salva", "use": "Usa", "cancel": "Annulla", "ok": "OK", "err": "Errore"},
        "svenska":    {"wb_menu": "Workbench", "wb_open": "Öppna", "wb_info": "Information", "save": "Spara", "use": "Använd", "cancel": "Avbryt", "ok": "OK", "err": "Fel"},
        "nederlands": {"wb_menu": "Workbench", "wb_open": "Openen", "wb_info": "Informatie", "save": "Bewaar", "use": "Gebruik", "cancel": "Annuleer", "ok": "OK", "err": "Fout"},
        "polski":     {"wb_menu": "Workbench", "wb_open": "Otwórz", "wb_info": "Informacje", "save": "Zapisz", "use": "Użyj", "cancel": "Anuluj", "ok": "OK", "err": "Błąd"},
        "dansk":      {"wb_menu": "Workbench", "wb_open": "Åbn", "wb_info": "Information", "save": "Gem", "use": "Brug", "cancel": "Afbryd", "ok": "OK", "err": "Fejl"},
        "norsk":      {"wb_menu": "Workbench", "wb_open": "Åpne", "wb_info": "Informasjon", "save": "Lagre", "use": "Bruk", "cancel": "Avbryt", "ok": "OK", "err": "Feil"},
        "portugues":  {"wb_menu": "Workbench", "wb_open": "Abrir", "wb_info": "Informação", "save": "Gravar", "use": "Usar", "cancel": "Cancelar", "ok": "OK", "err": "Erro"},
    }
    for clang, tr in cat_translations.items():
        cdir = os.path.join(sys_dir, "Locale", "Catalogs", clang, "Sys")
        os.makedirs(cdir, exist_ok=True)
        specs = [
            ("workbench.catalog", [(1, tr["wb_menu"]), (2, tr["wb_open"]), (3, tr["wb_info"]), (4, tr["cancel"])]),
            ("dos.catalog", [(1, tr["err"]), (2, tr["ok"]), (3, f"AmigaDOS ({clang})")]),
            ("prefs.catalog", [(1, tr["save"]), (2, tr["use"]), (3, tr["cancel"])]),
            ("utilities.catalog", [(1, tr["wb_open"]), (2, tr["save"]), (3, tr["cancel"])]),
            ("commodities.catalog", [(1, tr["ok"]), (2, tr["cancel"]), (3, "Exchange")]),
            ("installer.catalog", [(1, tr["ok"]), (2, tr["cancel"]), (3, f"Installer ({clang})")]),
        ]
        for cname, cents in specs:
            with open(os.path.join(cdir, cname), "wb") as f:
                f.write(build_ctlg_iff(clang, f"$VER: {cname} 47.1 (25.12.2026)", cents))

    help_dir = os.path.join(sys_dir, "Locale", "Help", "english")
    guides = {
        "Workbench.guide": (
            "@database Workbench.guide\n"
            "@node MAIN \"AmI x64 v0.7 Reference\"\n"
            "Welcome to AmI x64 v0.7 (compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, AmigaDOS).\n\n"
            "Manuals:\n"
            "  @{\"AmigaDOS Commands\" link AmigaDOS.guide/MAIN}\n"
            "  @{\"AmI x64 Shell Guide\" link Shell.guide/MAIN}\n"
            "  @{\"Preferences\" link Prefs.guide/MAIN}\n"
            "  @{\"Utilities\" link Utilities.guide/MAIN}\n"
            "  @{\"Tools\" link Tools.guide/MAIN}\n"
            "  @{\"Commodities\" link Commodities.guide/MAIN}\n"
            "  @{\"DiskDoctor\" link DiskDoctor.guide/MAIN}\n"
            "  @{\"ARexx\" link ARexx.guide/MAIN}\n"
            "@endnode\n"
        ),
        "AmigaDOS.guide": (
            "@database AmigaDOS.guide\n"
            "@node MAIN \"AmI x64 Shell / AmigaDOS 3.1/3.2 Reference\"\n"
            "All C: commands reside in SYS:C/ and Rexxc:.\n"
            "Use 'Help <Command>' in AmI x64 Shell for full per-command usage.\n"
            "New OS 3.2 utilities: DiskDoctor, FastMemFirst, CRC32, WBRun, Open, Flush.\n"
            "@endnode\n"
        ),
        "Prefs.guide": (
            "@database Prefs.guide\n"
            "@node MAIN \"Workbench Preferences\"\n"
            "Preferences save IFF PREF files to ENV:Sys/ (Use) and ENVARC:Sys/ (Save).\n"
            "Presets live in SYS:Prefs/Presets/ (Backdrops, Pointers, Sounds, Palettes).\n"
            "@endnode\n"
        ),
        "Utilities.guide": (
            "@database Utilities.guide\n"
            "@node MAIN \"Workbench Utilities\"\n"
            "Includes MultiView, AmigaGuide, More, Clock, Say (Klatt 3-formant), UnArc, Installer.\n"
            "@endnode\n"
        ),
        "Tools.guide": (
            "@database Tools.guide\n"
            "@node MAIN \"Workbench Tools\"\n"
            "Includes Calculator, IconEdit, TextEdit, MEmacs, EditPad, ShowConfig, KeyShow,\n"
            "FontViewer, HDBackup, DiskImage, PrintFiles, PrintPreview, Scanner, AmigaWeb.\n"
            "Development IDEs live in SYS:Development/ (see Development.guide).\n"
            "@endnode\n"
        ),
        "Development.guide": (
            "@database Development.guide\n"
            "@node MAIN \"Development IDEs\"\n"
            "All AmI x64 IDEs live in SYS:Development/:\n"
            "AiXDev (C/C++/Make IDE), AiXAsm (68060 Assembler/Debugger IDE),\n"
            "BP7IDE (Turbo/Borland Pascal 7 IDE), PyIDE (Python 3.12 IDE),\n"
            "RustIDE (Rust 2021 IDE), AmigaBasic, and Ai-Basic (ABasiC).\n"
            "@endnode\n"
        ),
        "Commodities.guide": (
            "@database Commodities.guide\n"
            "@node MAIN \"Workbench Commodities\"\n"
            "Exchange manages all 16 brokers (commodities.library v47.2):\n"
            "Standard: AutoPoint, ClickToFront, Blanker (Ctrl+Alt+B), MouseBlanker,\n"
            "NoCapsLock, FKey (Ctrl+Alt+F), CrossDOS, DefIcons, IHelp (Ctrl+Alt+H).\n"
            "Aminet-inspired: EdgeSnap (Ctrl+Alt+S/Arrows), WinSwitcher (Alt+Tab),\n"
            "ClipHistory (Ctrl+Alt+V), ToolsMenu (Ctrl+Alt+T), TitleClock, MouseAccel.\n"
            "@endnode\n"
        ),
        "DiskDoctor.guide": (
            "@database DiskDoctor.guide\n"
            "@node MAIN \"DiskDoctor v47\"\n"
            "DiskDoctor checks volumes for directory, file, and .info icon integrity.\n"
            "CLI Usage: DiskDoctor [volume] [CHECK|REPAIR]\n"
            "GUI Usage: Launch SYS:System/DiskDoctor.\n"
            "@endnode\n"
        ),
        "ARexx.guide": (
            "@database ARexx.guide\n"
            "@node MAIN \"ARexx Scripting Reference\"\n"
            "ARexx 1.15 System-Wide Scripting Reference (AmigaOS 68k)\n"
            "\n"
            "Commands in REXXC: RexxMast, RX, RXC, RXLIB, RXSET, TS, TE, HI, TCO, TCC, WaitForPort.\n"
            "Workbench Integration: Top-level ARexx menu (Right-Amiga R) & .rexx/.rx double-click.\n"
            "Sample Scripts in REXX: test_ipc, sysinfo, theme_switch, commodity_ctl,\n"
            "  browser_open, helper_math, net_diag, amigawork_ctl.\n"
            "\n"
            "Function Libraries (4):\n"
            "  rexxsupport.library, rexxmathlib.library,\n"
            "  rexxdossupport.library (GETVAR/SETVAR/DELETEVAR/PATHPART/FILEPART/ADDPART/MATCHPATTERN),\n"
            "  rexxreqtools.library (RTEZREQUEST/RTGETSTRING/RTGETLONG/RTFILEREQUEST).\n"
            "\n"
            "Resident System Ports (20):\n"
            "  REXX, COMMAND, WORKBENCH, PRINTER, MULTIVIEW.1, AMIGAGUIDE.1,\n"
            "  TEXTEDIT.1, CALCULATOR.1, PREFS, COMMODITIES, EXCHANGE, AUDIO,\n"
            "  MIDI, SCANNER, HIGHMEM, GDRIVE, DATATYPES, NET, CLOCK.1, STORAGE.\n"
            "\n"
            "Dynamic POSIX ELF App Ports (9):\n"
            "  AMIGAWEB.1    (OPENURL/GETURL/GETTITLE/BACK/FORWARD/RELOAD/NEWTAB/CLOSETAB/MEMORY/QUIT)\n"
            "  BPIDE.1       (GETFILE/LINES/COMPILE/COMPILEGCC/VERSION/QUIT)\n"
            "  AMIGAPDF.1    (INFO/FILE/PAGES/MODE/SCROLL/VERSION/QUIT)\n"
            "  AMIGAJSON.1   (STATUS/FILE/STATS/QUERY/SCROLL/VERSION/QUIT)\n"
            "  AMIGAMD.1     (FILE/SIZE/SCROLL/VERSION/QUIT)\n"
            "  AMIWORK.1     (STATUS/APPS/MEMORY/LAUNCH/VERSION/QUIT)\n"
            "  AMITELNET.1   (STATUS/HOST/PORT/CONNECT/DISCONNECT/SEND/ECHO/VERSION/QUIT)\n"
            "  AMIGAWEBIRC.1 (STATUS/SERVER/CHANNEL/NICK/SEND/JOIN/VERSION/QUIT)\n"
            "  AMIGAFTP.1    (STATUS/HOST/PORT/USER/LOCALDIR/CONNECT/DISCONNECT/REFRESH/QUIT)\n"
            "\n"
            "Classes & Libraries:\n"
            "  arexx.class (OM_NEW/OM_GET/OM_DISPOSE/AM_HANDLEEVENT/AM_EXECUTE/AM_FLUSH)\n"
            "  rexxsyslib.library v45+ (CreateRexxHostPort, Get/SetRexxVarFromMsg, LaunchRexxScript)\n"
            "@endnode\n"
        ),
        "Shell.guide": (
            "@database Shell.guide\n"
            "@node MAIN \"AmI x64 Shell Guide\"\n"
            "AmI x64 Shell (AmigaDOS compatible) supports redirection (>, >>, <, >NIL:), aliases, scripts, history,\n"
            "and vertical/horizontal scrollbars. Type 'Help <cmd>' for command help.\n"
            "@endnode\n"
        ),
    }
    for gname, gbody in guides.items():
        gp = os.path.join(help_dir, gname)
        with open(gp, "w") as f:
            f.write(gbody)
        with open(gp + ".info", "wb") as f:
            f.write(build_info_bytes(4, (210, 165, 50), default_tool="SYS:Utilities/AmigaGuide"))

    cmd_help_extra = {
        "Copy": ("FROM/A,TO/A,ALL/S,CLONE/S,QUIET/S", "Copies files or entire directory trees.", "Copy S:Startup-Sequence RAM:Backup"),
        "Dir": ("DIR,OPT/K,ALL/S,DIRS/S,FILES/S,INTER/S,WIDE/S", "Displays drawers and files via Lock/Examine/ExNext (supports ROOT:, OPT A|D|F|I|W, INTER E/B/T/D/C/Q, WIDE or /W, and LS alias).", "Dir SYS: OPT A"),
        "List": ("DIR,ALL/S,FILES/S,DIRS/S,LFORMAT/K", "Displays detailed file info (size, bits, date).", "List SYS:C"),
        "DiskDoctor": ("VOL,CHECK/S,REPAIR/S", "Validates volume structure and .info icon headers.", "DiskDoctor DH0: CHECK"),
        "FastMemFirst": ("", "Prioritizes Fast/HighMem RAM ahead of Chip RAM.", "FastMemFirst"),
        "CRC32": ("FILE/A", "Computes IEEE 802.3 CRC-32 checksum of a file.", "CRC32 S:Startup-Sequence"),
        "WBRun": ("APP/A,ARGS/F", "Launches a Workbench application or icon from CLI.", "WBRun SYS:Tools/ReActionDemo"),
        "Open": ("PATH/A", "Opens a drawer, file, or application on Workbench.", "Open SYS:Samples/welcome.guide"),
        "Flush": ("", "Expunges unused libraries and devices from RAM.", "Flush"),
        "Libs": ("", "Lists all loaded Kickstart/Workbench libraries.", "Libs"),
        "Devs": ("", "Lists all registered devices and resources.", "Devs"),
        "Shutdown": ("", "Cleanly shuts down AmigaOS68k.", "Shutdown"),
        "MountGDrive": ("", "Mounts Google Drive as GDRIVE: system disk.", "MountGDrive"),
        "Help": ("TOPIC", "Displays help text for a shell command or guide.", "Help Copy"),
        "MakePath": ("PATH/M/A", "Creates a directory and any missing parent directories.", "MakePath RAM:a/b/c"),
        "MD5Sum": ("FILE/M/A", "Computes RFC 1321 MD5 checksum(s) of file(s).", "MD5Sum S:Startup-Sequence"),
        "Compare": ("FILE1/A,FILE2/A,QUIET/S", "Compares two files byte-for-byte (RC=0 equal, RC=5 differ).", "Compare RAM:a.txt RAM:b.txt"),
        "Touch": ("FILE/M/A", "Updates timestamp or creates empty file(s).", "Touch RAM:stamp.txt"),
        "Cls": ("", "Clears the AmI x64 Shell console screen.", "Cls"),
        "History": ("CLEAR/S", "Displays or clears interactive command history (!! / !<n>).", "History"),
        "SetEcho": ("ON/S,OFF/S", "Enables or disables command tracing during Execute scripts.", "SetEcho ON"),
        "Execute": ("FILE/A,ARGS/F", "Executes an AmigaDOS script (.KEY/.BRA/.KET/.DEF/.DOL/.DOT).", "Execute S:SPat Echo SYS:C/#?"),
        "If": ("NOT/S,WARN/S,ERROR/S,FAIL/S,EXISTS/S,VAL/S,EQ/NE/GT/GE/LT/LE", "Evaluates conditional branch with Else/EndIf.", "If VAL 10 GT 2"),
        "Skip": ("LABEL,BACK/S", "Skips forward to LABEL/EndSkip/EOF or backward with BACK.", "Skip BACK loop"),
        "EndSkip": ("", "Target for no-label Skip; returns WARN (5) on fallthrough.", "EndSkip"),
        "Lab": ("LABEL/A", "Defines a script jump label for Skip.", "Lab loop"),
        "Ask": ("PROMPT/A", "Prompts user; returns WARN (5) on Y/y, 0 otherwise.", "Ask \"Continue?\""),
        "Quit": ("RC/N", "Exits current Execute script or shell with returncode RC.", "Quit 5"),
        "FailAt": ("RCLIM/N", "Displays or sets script failure returncode threshold.", "FailAt 20"),
        "Eval": ("VALUE1/A,OP,VALUE2,TO/K,LFORMAT/K", "Evaluates 32-bit integer arithmetic/bitwise expressions.", "Eval 0x10 + 5"),
        "Echo": ("STRING/M,NOLINE/S,FIRST/K/N,LEN/K/N,TO/K", "Prints text with *N/*T/*E escapes.", "Echo \"Hello*NWorld\" NOLINE"),
        "Assign": ("NAME,TARGET/M,LIST/S,EXISTS/S,DISMOUNT/S,DEFER/S,PATH/S,ADD/S,REMOVE/S,VOLS/S,DIRS/S,DEVICES/S", "Manages logical device assignments.", "Assign SYS: EXISTS"),
        "Status": ("PROCESS/N,FULL/S,TCB/S,CLI=ALL/S,COM=COMMAND/K", "Lists active processes or returns PID for COMMAND.", "Status COMMAND Shell"),
    }
    for hcmd in list(c_cmds) + list(rexxc_cmds) + ["MountGDrive"]:
        fmt, desc, ex = cmd_help_extra.get(hcmd, ("[ARGS]", f"Standard AmigaOS 3.2 command: {hcmd}.", hcmd))
        with open(os.path.join(help_dir, f"{hcmd}.help"), "w") as f:
            f.write(f"NAME\n  {hcmd}\n\nFORMAT\n  {hcmd} {fmt}\n\nDESCRIPTION\n  {desc}\n\nEXAMPLE\n  {ex}\n")

    # 5e. Classes (all DataTypes incl. cross-platform + Aminet util/dtype v47.5 + all 39/39 ReAction/BOOPSI classes)
    _dt_cls_v474 = {
        "acbm", "amigaicon", "ftxt", "mod", "16sv", "dms", "xpk", "hunk", "amigafont", "smus",
        "degas", "neo", "gemimg", "ym", "atarist", "atr", "tos", "atariarc",
        "pict", "macpaint", "icns", "caf", "macbin", "dmg", "macho", "plist", "rsrc",
        "koala", "sid", "d64", "t64", "c64prg", "petscii", "cbmarc",
        "pcx", "fli", "voc", "ansi", "dosexe", "dbf", "dosarc",
        "tiff", "cur", "wmf", "pe", "ole2", "winmeta", "vhd",
        "xpm", "elf", "deb", "rpm", "cpio", "zstd", "linuxdoc",
    }
    _dt_cls_v475 = {
        "maud", "head", "word", "pref", "iff",
        "faxx", "deep", "rgfx", "rgbx", "yuvn", "nail", "iffpbm", "reko",
        "psd", "dds", "sunraster", "sgi", "qrt", "msp", "wbmp", "zxscr",
        "riscossprite", "ql", "palmimg", "pcd", "jp2", "avif", "heic", "jxl",
        "cr2", "wpg", "bescreen", "dxf", "xfig", "amf", "postscript", "vtx",
        "qoa", "wavpack", "amr", "aac", "bonk", "aud", "smp", "tx16w",
        "hsn", "macsnd", "rsnd", "cdxl", "film", "mng", "dfa",
        "binary", "directory", "docdt", "lzx", "catalog", "ttf", "script",
    }
    for dt_c in ["ilbm", "png", "bmp", "jpeg", "gif", "webp", "tga", "pnm", "qoi", "ico",
                 "ascii", "amigaguide", "8svx", "wav", "mp3", "mp2", "flac", "aiff", "au", "midi",
                 "anim", "animation", "avi", "mpg", "mp4", "pdf", "zip", "7z", "gzip", "tar", "lha",
                 "rar", "bzip2", "xz", "lhz", "adf", "adz", "hdf", "iso", "bincue", "diskimg",
                 "html", "css", "js", "json", "xml", "svg", "woff", "woff2", "ogg",
                 "webm", "brotli", "wasm", "mhtml",
                 "markdown", "office", "sqlite", "csv", "yaml",
                 "picture", "sound", "text", "movie", "archive", "diskimage"] + sorted(_dt_cls_v474) + sorted(_dt_cls_v475):
        with open(os.path.join(sys_dir, "Classes", "DataTypes", f"{dt_c}.datatype"), "w") as f:
            ver = "47.5" if dt_c in _dt_cls_v475 else ("47.4" if dt_c in _dt_cls_v474 else ("47.3" if dt_c in ("markdown", "office", "sqlite", "csv", "yaml", "picture", "text", "sound", "animation", "amigaguide") else "47.2"))
            f.write(f"$VER: {dt_c}.datatype {ver} (29.12.2026) ROM-resident\n")
    for gc in [
        "button", "checkbox", "chooser", "clicktab", "colorwheel", "datebrowser",
        "fuelgauge", "getcolor", "getfile", "getfont", "getscreenmode", "gradientslider",
        "integer", "layout", "listbrowser", "listview", "page", "palette",
        "radiobutton", "scroller", "sketchboard", "slider", "space", "speedbar",
        "string", "tabs", "tapedeck", "texteditor", "virtual",
    ]:
        with open(os.path.join(sys_dir, "Classes", "Gadgets", f"{gc}.gadget"), "w") as f:
            f.write(f"$VER: {gc}.gadget 47.10 (25.12.2026) ROM-resident\n")
    for ic in ["bevel", "bitmap", "drawlist", "glyph", "label", "led", "penmap"]:
        with open(os.path.join(sys_dir, "Classes", "Images", f"{ic}.image"), "w") as f:
            f.write(f"$VER: {ic}.image 47.10 (25.12.2026) ROM-resident\n")
    for wc in ["window.class", "requester.class", "arexx.class"]:
        with open(os.path.join(sys_dir, "Classes", wc), "w") as f:
            f.write(f"$VER: {wc} 47.10 (25.12.2026) ROM-resident\n")

    # 5f. L:, Libs:, Devs:, Expansion:, Modules/
    for lf in [
        "FastFileSystem", "CrossDOSFileSystem", "CDFileSystem", "Port-Handler",
        "Queue-Handler", "Aux-Handler", "Speak-Handler", "Con-Handler",
        "Null-Handler", "Ram-Handler", "Shell-Seg", "GDrive-Handler",
        "Disk-Validator", "ProfFileSystem",
        "TCP-Handler", "HTTP-Handler", "CLIP-Handler", "FIFO-Handler",
        "AUDIO-Handler", "RANDOM-Handler", "ZERO-Handler", "ENV-Handler",
        "KingCON-handler", "ViNCEd-Handler", "APipe-Handler", "AWNPipe-Handler",
        "Device-Handler", "MEM-Handler", "ID-Handler", "NOP-Handler",
        "INET-Handler", "HTTPS-Handler", "URL-Handler", "FTP-Handler",
        "AHI-Handler", "MIDI-Handler", "Spool-Handler", "root-handler",
        "fat95", "SmartFileSystem", "NTFileSystem3G", "smb2-handler",
        "nfs-handler", "HappyENV-Handler",
        "Debug-Handler", "Syslog-Handler", "Empty-Handler", "Tee-Handler",
        "Crypt-Handler", "XFH-Handler", "XPK-Handler", "GZip-Handler",
        "ARC-Handler", "TAR-Handler", "LHA-Handler", "ZIP-Handler", "XAD-Handler",
        "Tape-Handler", "BTNtape-Handler", "MWTape-Handler",
        "Plot-Handler", "PsPrt-Handler", "Play-Handler",
        "TTY-Handler", "UDP-Handler", "WebDAV-Handler",
        "Proc-Handler", "Hash-Handler", "Base64-Handler", "Sort-Handler",
        "Time-Handler", "StdIO-Handler", "BLA-Handler", "CMD-Handler",
        "RawDisk-Handler", "RCON-Handler", "AppCon-Handler", "Sphinx-Handler",
        "DropBox-Handler", "Cloud-Handler", "NPAR-Handler", "AuxSupport-Handler",
        "CacheCDFS", "AmiCDFS", "AsimCDFS",
    ]:
        with open(os.path.join(sys_dir, "L", lf), "w") as f:
            f.write(f"$VER: {lf} 47.2 (29.12.2026) AmigaOS68k Handler\n")
    for xlat in ["INTL.crossdos", "MAC.crossdos"]:
        with open(os.path.join(sys_dir, "L", "FileSystem_Trans", xlat), "w") as f:
            f.write(f"$VER: {xlat} 47.1 (25.12.2026) CrossDOS Translation Table\n")

    lib_versions = [
        ("680x0.library", "40.2"), ("68040.library", "46.15"), ("68060.library", "46.15"),
        ("mmu.library", "46.15"), ("version.library", "47.3"), ("workbench.library", "47.10"),
        ("expansion.library", "47.1"), ("dtclass.library", "47.3"), ("resource.library", "47.1"),
        ("icon.library", "47.4"), ("diskfont.library", "47.3"), ("bullet.library", "47.1"),
        ("datatypes.library", "47.5"), ("asl.library", "47.2"), ("gadtools.library", "47.2"),
        ("commodities.library", "47.2"), ("amigaguide.library", "47.1"), ("locale.library", "47.2"),
        ("keymap.library", "47.1"), ("iffparse.library", "47.1"), ("rexxsyslib.library", "47.1"),
        ("rexxsupport.library", "34.2"), ("rexxmathlib.library", "1.31"),
        ("mathffp.library", "47.1"), ("mathtrans.library", "47.1"),
        ("mathieeesingbas.library", "47.1"), ("mathieeesingtrans.library", "47.1"),
        ("mathieeedoubbas.library", "47.1"), ("mathieeedoubtrans.library", "47.1"),
        ("colorwheel.library", "47.1"), ("lowlevel.library", "47.1"),
        ("nonvolatile.library", "47.1"), ("realtime.library", "47.1"),
        ("translator.library", "47.1"), ("reqtools.library", "38.1436"),
        ("openurl.library", "7.11"), ("bsdsocket.library", "4.307"),
        ("cybergraphics.library", "52.0"), ("Picasso96API.library", "2.40"),
        ("rtg.library", "40.3994"), ("screennotify.library", "1.0"), ("camd.library", "40.1"),
    ]
    for libf, lver in lib_versions:
        with open(os.path.join(sys_dir, "Libs", libf), "w") as f:
            f.write(f"$VER: {libf} {lver} (25.12.2026) ROM-resident\n")

    for p96f, ver in [("rtg.library", "40.3994"), ("emulation.library", "41.400"),
                      ("PicassoIV.card", "7.47"), ("uaegfx.card", "3.10"), ("fastlayers.library", "40.1")]:
        with open(os.path.join(sys_dir, "Libs", "Picasso96", p96f), "w") as f:
            f.write(f"$VER: {p96f} {ver} (25.12.2026) AmigaOS68k Picasso96 ROM-resident\n")

    for devf, dver in [
        ("ahi.device", "6.6"), ("carddisk.device", "40.1"), ("cd.device", "40.1"),
        ("clipboard.device", "47.1"), ("mfm.device", "47.1"),
        ("midi.device", "40.1"), ("narrator.device", "37.7"), ("parallel.device", "47.1"),
        ("printer.device", "47.1"), ("ramdrive.device", "47.1"), ("scanner.device", "40.1"),
        ("scsi.device", "47.1"), ("serial.device", "47.1"), ("trackfile.device", "2.4"),
        ("ahci.device", "47.1"), ("nvme.device", "47.1"), ("usbscsi.device", "47.1"),
        ("usbhid.device", "47.1"), ("lpr.device", "47.1"), ("nullmodem.device", "47.1"),
        ("telser.device", "47.1"),
    ]:
        with open(os.path.join(sys_dir, "Devs", devf), "w") as f:
            f.write(f"$VER: {devf} {dver} (25.12.2026) AmigaOS68k ROM-resident\n")
    with open(os.path.join(sys_dir, "Devs", "postscript_init.ps"), "w") as f:
        f.write("%!PS-Adobe-3.0\n%%Title: AmigaOS68k PostScript Printer Prologue\n%%EndComments\n/amigaInit { initgraphics } def\n")

    for ahid in ["intelhda.audio", "filesave.audio"]:
        with open(os.path.join(sys_dir, "Devs", "AHI", ahid), "w") as f:
            f.write(f"$VER: {ahid} 6.6 (25.12.2026) AmigaOS68k AHIsub driver ROM-resident\n")
    with open(os.path.join(sys_dir, "Devs", "MIDI", "usbmidi"), "w") as f:
        f.write("$VER: usbmidi 40.1 (25.12.2026) AmigaOS68k CAMD USB-MIDI Driver\n"
                "DRIVER=usbmidi\nCLASS=0x01\nSUBCLASS=0x03\n"
                "CLUSTERS=usbmidi.in.0,usbmidi.out.0,usbmidi.thru.0,in.0,out.0\n"
                "IN=YES\nOUT=YES\nTHRU=YES\n")
    with open(os.path.join(sys_dir, "Devs", "MIDI", "usbmidi.info"), "wb") as f:
        f.write(build_info_bytes(4, (65, 165, 115)))

    scanner_descs = [
        ("Epson_ESCI",  "Epson", "ESC/I",      "USB",       "0x04B8", "0x0130"),
        ("Epson_eSCL",  "Epson", "eSCL",       "WiFi-eSCL", "0x04B8", "0x0000"),
        ("HP_SCL",      "HP",    "SCL",        "USB",       "0x03F0", "0x0101"),
        ("HP_eSCL",     "HP",    "eSCL",       "WiFi-eSCL", "0x03F0", "0x0000"),
        ("Canon_PIXMA", "Canon", "PIXMA/MFNP", "USB/BJNP",  "0x04A9", "0x1700"),
        ("Canon_eSCL",  "Canon", "eSCL",       "WiFi-eSCL", "0x04A9", "0x0000"),
    ]
    for sname, smfg, sproto, strans, svid, spid in scanner_descs:
        with open(os.path.join(sys_dir, "Devs", "Scanners", sname), "w") as f:
            f.write(f"$VER: {sname} 40.1 (25.12.2026) AmigaOS68k Scanner Driver\n"
                    f"VENDOR={smfg}\nPROTOCOL={sproto}\nTRANSPORT={strans}\n"
                    f"USB_VID={svid}\nUSB_PID={spid}\nMODES=COLOUR,GRAY8,BW1\n")
        with open(os.path.join(sys_dir, "Devs", "Scanners", f"{sname}.info"), "wb") as f:
            f.write(build_info_bytes(4, (90, 145, 195)))

    # Expansion AutoConfig descriptors
    for exp_n, manuf, prod, desc in [
        ("PicassoIV",      "2167", "24", "PicassoIV RTG-GOP Display Controller"),
        ("e1000e_Net",     "8086", "10d3", "Intel e1000e Gigabit Ethernet Controller"),
        ("IntelHDA_Audio", "8086", "2668", "Intel HD Audio (AHI 6.6)"),
        ("xHCI_USB",       "1b36", "000d", "xHCI USB 3.x Host Controller"),
    ]:
        ep = os.path.join(sys_dir, "Expansion", exp_n)
        with open(ep, "w") as f:
            f.write(f"$VER: {exp_n} 47.1 (25.12.2026)\nMANUF={manuf}\nPRODUCT={prod}\nDESC={desc}\n")
        with open(ep + ".info", "wb") as f:
            f.write(build_info_bytes(4, (115, 125, 145)))

    # Modules README & S: helper scripts (Startup-Sequence/User-Startup written by mkusbimg.py)
    mod_rm = os.path.join(sys_dir, "Modules", "README.txt")
    with open(mod_rm, "w") as f:
        f.write("SYS:Modules/ - Place disk/RAM-loadable Hunk .library/.device modules here.\n"
                "Run 'LoadModule LIST' or 'LoadModule AUTO' in AmI x64 Shell.\n")
    with open(mod_rm + ".info", "wb") as f:
        f.write(build_info_bytes(4, (75, 120, 185), default_tool="SYS:Utilities/More"))

    s_scripts = {
        "SPat": ".key com/a,pat/a,opt1,opt2\n.bra {\n.ket }\nList {pat} FILES NOHEAD LFORMAT \"{com} *\"%s%s*\" {opt1} {opt2}\" TO T:spat_{$$}.tmp\nExecute T:spat_{$$}.tmp\nDelete >NIL: T:spat_{$$}.tmp\n",
        "DPat": ".key com/a,pat/a,opt1,opt2\n.bra {\n.ket }\nList {pat} DIRS NOHEAD LFORMAT \"{com} *\"%s%s*\" {opt1} {opt2}\" TO T:dpat_{$$}.tmp\nExecute T:dpat_{$$}.tmp\nDelete >NIL: T:dpat_{$$}.tmp\n",
        "PCD": ".key dir\n.bra {\n.ket }\nSet _pcd_cur \"`CD`\"\nIf \"{dir}\" EQ \"\"\n  If EXISTS ENV:OLDCD\n    CD \"$OLDCD\"\n  EndIf\nElse\n  CD \"{dir}\"\nEndIf\nSetEnv OLDCD \"$_pcd_cur\"\nUnSet _pcd_cur\n",
        "Ed-Startup": "; AmigaOS68k Ed Startup\n",
        "Shell-Startup": "; AmI x64 Shell Startup Script\nPrompt \"%N.%S> \"\nAlias ll List ALL\nAlias cls Echo \"*E[2J*E[H\" NOLINE\n",
        "Network-Startup": "; AmigaOS68k Network Startup (DHCP auto-configured by e1000e)\n",
    }
    for sname, sbody in s_scripts.items():
        sp = os.path.join(sys_dir, "S", sname)
        if not os.path.exists(sp):
            with open(sp, "w") as f:
                f.write(sbody)
            os.chmod(sp, 0o755)

    def build_ahim_iff(drv_name, mode_defs):
        def iff_chunk(cid, payload):
            pad = b"\x00" if (len(payload) & 1) else b""
            return cid + wbe32(len(payload)) + payload + pad
        chunks = iff_chunk(b"AUDN", drv_name.encode("ascii") + b"\x00")
        for mid, mname, bits, max_ch, stereo, hifi, min_f, max_f, realtime in mode_defs:
            pairs = [
                (0x80000064, mid),                    # AHIDB_AudioID
                (0x80000067, 1),                      # AHIDB_Volume
                (0x80000068, 1),                      # AHIDB_Panning
                (0x80000069, 1 if stereo else 0),     # AHIDB_Stereo
                (0x8000006A, 1 if hifi else 0),       # AHIDB_HiFi
                (0x8000006E, bits),                   # AHIDB_Bits
                (0x8000006F, max_ch),                 # AHIDB_MaxChannels
                (0x80000070, min_f),                  # AHIDB_MinMixFreq
                (0x80000071, max_f),                  # AHIDB_MaxMixFreq
                (0x8000007D, 1 if realtime else 0),   # AHIDB_Realtime
            ]
            name_off = (len(pairs) + 2) * 8  # +1 for AHIDB_Name, +1 for TAG_DONE
            pairs.append((0x8000806D, name_off))      # AHIDB_Name
            buf = bytearray()
            for tg, dt in pairs:
                buf += wbe32(tg) + wbe32(dt)
            buf += wbe32(0) + wbe32(0)                # TAG_DONE
            buf += mname.encode("ascii") + b"\x00"
            chunks += iff_chunk(b"AUDM", bytes(buf))
        return b"FORM" + wbe32(4 + len(chunks)) + b"AHIM" + chunks

    intelhda_ahim = build_ahim_iff("intelhda", [
        (0x001E0001, "IntelHDA:HiFi 16 bit stereo++", 16, 32, True,  True,  8000, 48000, True),
        (0x001E0002, "IntelHDA:16 bit stereo++",      16, 32, True,  False, 8000, 48000, True),
        (0x001E0003, "IntelHDA:HiFi 16 bit mono",     16, 32, False, True,  8000, 48000, True),
        (0x001E0004, "IntelHDA:16 bit mono",          16, 32, False, False, 8000, 48000, True),
        (0x001E0005, "IntelHDA:HiFi 32 bit stereo++", 32, 32, True,  True,  8000, 96000, True),
    ])
    with open(os.path.join(sys_dir, "Devs", "AudioModes", "INTELHDA"), "wb") as f:
        f.write(intelhda_ahim)
    filesave_ahim = build_ahim_iff("filesave", [
        (0x001F0001, "Filesave:HiFi 16 bit stereo++", 16, 32, True,  True,  8000, 48000, False),
    ])
    with open(os.path.join(sys_dir, "Devs", "AudioModes", "FILESAVE"), "wb") as f:
        f.write(filesave_ahim)

    # 5g. Prefs/Presets/ (6 ILBM Backdrops, 3 ILBM Pointers, 3 8SVX Sounds, 4 Palettes)
    def write_ilbm_preset(subdir, name, w, h, fn, nplanes=4):
        im = Image.new("RGB", (w, h), (150, 150, 155))
        dr = ImageDraw.Draw(im)
        fn(im, dr, w, h)
        p = os.path.join(sys_dir, "Prefs", "Presets", subdir, name)
        with open(p, "wb") as f:
            f.write(encode_ilbm_bytes(im, nplanes))
        with open(p + ".info", "wb") as f:
            f.write(build_info_bytes(4, (140, 100, 175), default_tool="SYS:Utilities/MultiView"))

    write_ilbm_preset("Backdrops", "Classic_Grid.ilbm", 64, 64, lambda im, dr, w, h: (
        dr.rectangle([0, 0, w-1, h-1], fill=(160, 160, 165)),
        [dr.line([(i, 0), (i, h)], fill=(130, 130, 140)) for i in range(0, w, 16)],
        [dr.line([(0, i), (w, i)], fill=(130, 130, 140)) for i in range(0, h, 16)],
    ))
    write_ilbm_preset("Backdrops", "Amiga_Check.ilbm", 64, 64, lambda im, dr, w, h: (
        [dr.rectangle([x, y, x+7, y+7], fill=(145, 150, 160) if ((x+y)//8)&1 else (175, 180, 188))
         for y in range(0, h, 8) for x in range(0, w, 8)],
    ))
    write_ilbm_preset("Backdrops", "OS32_Slate.ilbm", 64, 64, lambda im, dr, w, h: (
        [dr.line([(0, y), (w, y)], fill=(110+y//2, 120+y//2, 138+y//2)) for y in range(h)],
    ))
    write_ilbm_preset("Backdrops", "Boing_Tile.ilbm", 64, 64, lambda im, dr, w, h: (
        dr.rectangle([0, 0, w-1, h-1], fill=(145, 145, 150)),
        dr.ellipse([12, 12, 52, 52], fill=(220, 45, 45), outline=(255, 255, 255)),
    ))
    write_ilbm_preset("Backdrops", "Marble.ilbm", 64, 64, lambda im, dr, w, h: (
        [[im.putpixel((x, y), (165 + int(20*math.sin(x*0.2 + y*0.15)), 165 + int(20*math.sin(x*0.2 + y*0.15)), 172 + int(18*math.sin(x*0.2 + y*0.15))))
          for x in range(w)] for y in range(h)],
    ))
    write_ilbm_preset("Backdrops", "Blueprint.ilbm", 64, 64, lambda im, dr, w, h: (
        dr.rectangle([0, 0, w-1, h-1], fill=(35, 75, 135)),
        [dr.line([(i, 0), (i, h)], fill=(70, 120, 185)) for i in range(0, w, 16)],
        [dr.line([(0, i), (w, i)], fill=(70, 120, 185)) for i in range(0, h, 16)],
    ))
    for pname, col1, col2 in [
        ("Classic_OS31.ilbm", (220, 60, 40), (20, 20, 20)),
        ("Modern_OS32.ilbm",  (60, 130, 220), (255, 255, 255)),
        ("HighContrast.ilbm", (255, 230, 0), (0, 0, 0)),
    ]:
        write_ilbm_preset("Pointers", pname, 32, 32, lambda im, dr, w, h, c1=col1, c2=col2: (
            dr.rectangle([0, 0, w-1, h-1], fill=(170, 170, 170)),
            dr.polygon([(4, 2), (4, 24), (10, 18), (15, 28), (19, 26), (14, 16), (22, 16)], fill=c1, outline=c2),
        ), nplanes=3)

    def write_8svx_freq(path, freqs, dur_s=0.35):
        rate = 8000
        n = int(rate * dur_s)
        samples = bytearray()
        for i in range(n):
            t = i / rate
            env = max(0.0, 1.0 - t / dur_s)
            v = sum(math.sin(2*math.pi*fr*t) for fr in freqs) * (80.0 / len(freqs)) * env
            samples.append(int(max(-127, min(127, v))) & 0xFF)
        vhdr = wbe32(n) + wbe32(0) + wbe32(0) + wbe16(rate) + bytes([1, 0]) + wbe32(0x10000)
        chunks = b"VHDR" + wbe32(len(vhdr)) + vhdr + b"BODY" + wbe32(len(samples)) + bytes(samples)
        with open(path, "wb") as f:
            f.write(b"FORM" + wbe32(4 + len(chunks)) + b"8SVX" + chunks)
        with open(path + ".info", "wb") as f:
            f.write(build_info_bytes(4, (65, 165, 90), default_tool="SYS:Utilities/MultiView"))

    write_8svx_freq(os.path.join(sys_dir, "Prefs", "Presets", "Sounds", "Beep.8svx"), [880.0], 0.2)
    write_8svx_freq(os.path.join(sys_dir, "Prefs", "Presets", "Sounds", "Chime.8svx"), [440.0, 554.37, 659.25], 0.45)
    write_8svx_freq(os.path.join(sys_dir, "Prefs", "Presets", "Sounds", "Boing.8svx"), [220.0, 330.0], 0.35)

    for pal_n, colors in [
        ("OS31_4Color.pre",   ["#AAAAAA", "#000000", "#FFFFFF", "#6688BB"]),
        ("MagicWB_8Color.pre",["#959595", "#000000", "#FFFFFF", "#3B67A2", "#7B7B7B", "#AFAFAF", "#AA907C", "#FFA997"]),
        ("OS32_Glow.pre",     ["#BBBBBC", "#111111", "#FFFFFF", "#4477BB", "#888899", "#CCCCCC", "#EEAA44", "#55AA77"]),
        ("Classic_13.pre",    ["#0055AA", "#FFFFFF", "#000022", "#FF8800"]),
    ]:
        pp = os.path.join(sys_dir, "Prefs", "Presets", "Palettes", pal_n)
        with open(pp, "w") as f:
            f.write(f"$VER: {pal_n} 47.1 (25.12.2026)\nPALETTE={','.join(colors)}\n")
        with open(pp + ".info", "wb") as f:
            f.write(build_info_bytes(4, (220, 90, 70)))

    # 5h. Prefs/Env-Archive/Sys/ DefIcons (56 GlowIcons + deficons.prefs)
    for dfi, wt, col in [
        ("def_disk", 1, (46,105,181)), ("def_RAM", 1, (185,155,40)), ("def_drawer", 2, (95,125,175)),
        ("def_tool", 3, (150,150,155)), ("def_project", 4, (70,120,190)), ("def_trashcan", 5, (130,130,135)),
        ("def_picture", 4, (200,70,70)), ("def_sound", 4, (65,165,90)), ("def_ascii", 4, (75,120,185)),
        ("def_text", 4, (75,120,185)), ("def_guide", 4, (210,165,50)), ("def_amigaguide", 4, (210,165,50)),
        ("def_pdf", 4, (190,55,55)), ("def_monitor", 3, (60,120,190)),
        ("def_ilbm", 4, (210,60,60)), ("def_png", 4, (200,70,90)), ("def_jpeg", 4, (195,80,75)),
        ("def_bmp", 4, (210,110,40)), ("def_gif", 4, (210,75,75)), ("def_webp", 4, (195,65,95)),
        ("def_8svx", 4, (60,170,90)), ("def_wav", 4, (60,170,105)), ("def_midi", 4, (65,165,115)),
        ("def_mp3", 4, (60,175,95)), ("def_flac", 4, (45,150,110)),
        ("def_anim", 4, (215,110,45)), ("def_mp4", 4, (215,115,40)), ("def_avi", 4, (205,100,45)),
        ("def_mpg", 4, (195,90,55)), ("def_movie", 4, (215,120,40)),
        ("def_zip", 4, (70,100,175)), ("def_7z", 4, (85,80,170)), ("def_archive", 4, (80,95,165)),
        ("def_rar", 4, (110,80,175)), ("def_bzip2", 4, (75,110,170)), ("def_xz", 4, (65,95,160)),
        ("def_lha", 4, (85,95,155)), ("def_tar", 4, (75,105,160)), ("def_gzip", 4, (70,105,170)),
        ("def_adf", 4, (45,130,195)), ("def_hdf", 4, (55,115,180)), ("def_iso", 4, (80,145,205)),
        ("def_diskimage", 4, (50,125,190)),
        ("def_html", 4, (35,120,210)), ("def_rexx", 4, (145,95,155)), ("def_script", 4, (130,120,80)),
        ("def_c", 4, (60,130,180)), ("def_h", 4, (80,140,190)), ("def_font", 4, (110,110,190)),
        ("def_keymap", 4, (130,100,175)), ("def_prefs", 4, (185,65,65)), ("def_kickstart", 4, (165,75,150)),
        ("def_cd0", 1, (80,145,205)), ("def_df0", 1, (45,130,195)), ("def_pc0", 1, (70,150,110)),
        ("def_rad", 1, (185,155,40)),
    ]:
        with open(os.path.join(sys_dir, "Prefs", "Env-Archive", "Sys", f"{dfi}.info"), "wb") as f:
            f.write(build_info_bytes(wt, col, default_tool=("SYS:Tools/AmigaPDF" if dfi == "def_pdf" else None)))
    with open(os.path.join(sys_dir, "Prefs", "Env-Archive", "Sys", "deficons.prefs"), "w") as f:
        f.write("$VER: deficons.prefs 47.1 (25.12.2026)\nMODE=DATATYPE_MATCH\nCOUNT=56\n")

    # 5i. Prefs/Env-Archive/Sys/ 17 canonical NDK 3.2R4 IFF FORM PREF files
    def build_iff_pref(chunks, prhd_ver=0, prhd_type=0, prhd_flags=0):
        body = bytearray(b"PREF")
        prhd = struct.pack(">BBI", prhd_ver, prhd_type, prhd_flags)
        for cid, data in [(b"PRHD", prhd)] + list(chunks):
            assert len(cid) == 4
            body += cid + struct.pack(">I", len(data)) + data
            if len(data) & 1:
                body += b"\x00"
        return b"FORM" + struct.pack(">I", len(body)) + bytes(body)

    def _put_s(buf, off, cap, s):
        raw = s.encode("ascii")[:cap - 1]
        buf[off:off + len(raw)] = raw

    envarc_sys = os.path.join(sys_dir, "Prefs", "Env-Archive", "Sys")
    # 1. font.prefs (3x FONT 156B)
    font_chunks = []
    for ftype, fname, fsz in [(0, "DejaVuSans.ttf", 12), (1, "topaz.font", 8), (2, "DejaVuSans.ttf", 12)]:
        fb = bytearray(156)
        struct.pack_into(">H", fb, 14, ftype)
        fb[16] = 1; fb[17] = 0; fb[18] = 0
        struct.pack_into(">H", fb, 24, fsz)
        _put_s(fb, 28, 128, fname)
        font_chunks.append((b"FONT", bytes(fb)))
    with open(os.path.join(envarc_sys, "font.prefs"), "wb") as f:
        f.write(build_iff_pref(font_chunks))

    # 2. palette.prefs (PALT 400B + PRST 4B)
    pal_b = bytearray(400)
    def_pens = [0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1]
    for i, pen in enumerate(def_pens):
        struct.pack_into(">H", pal_b, 16 + i * 2, pen)
        struct.pack_into(">H", pal_b, 80 + i * 2, pen)
    struct.pack_into(">H", pal_b, 16 + 24, 0xFFFF)
    struct.pack_into(">H", pal_b, 80 + 24, 0xFFFF)
    def_cols = [
        (0xAA,0xAA,0xAA), (0x00,0x00,0x00), (0xFF,0xFF,0xFF), (0x66,0x88,0xBB),
        (0xEE,0x44,0x44), (0x44,0xAA,0x44), (0xEE,0xAA,0x22), (0x77,0x77,0x77),
    ]
    for i, (r, g, b) in enumerate(def_cols):
        off = 144 + i * 8
        struct.pack_into(">HHHH", pal_b, off, i, r * 0x0101, g * 0x0101, b * 0x0101)
    struct.pack_into(">H", pal_b, 144 + 64, 0xFFFF)
    with open(os.path.join(envarc_sys, "palette.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"PALT", bytes(pal_b)), (b"PRST", struct.pack(">I", 0))]))

    # 3. wbpattern.prefs (3x PTRN 24B+64B + WPCL 16B)
    ptrn_chunks = []
    for which, pat_id in [(0, 1), (1, 0), (2, 0)]:
        pb = bytearray(24 + 64)
        struct.pack_into(">HHBBH", pb, 16, which, 0, 0, 2, 64)
        for y in range(16):
            p0 = (0xAAAA if (y & 1) else 0x5555) if pat_id == 1 else 0x0000
            struct.pack_into(">H", pb, 24 + y * 2, p0)
        ptrn_chunks.append((b"PTRN", bytes(pb)))
    ptrn_chunks.append((b"WPCL", struct.pack(">IIII", 1, 0, 0xFFAAAAAA, 0xFF989898)))
    with open(os.path.join(envarc_sys, "wbpattern.prefs"), "wb") as f:
        f.write(build_iff_pref(ptrn_chunks))

    # 4. screenmode.prefs (SCRM 28B + SFLG 4B)
    scrm_b = bytearray(28)
    struct.pack_into(">IHHHH", scrm_b, 16, 0x50001300, 1024, 768, 32, 1)
    with open(os.path.join(envarc_sys, "screenmode.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"SCRM", bytes(scrm_b)), (b"SFLG", struct.pack(">I", 1 << 6))]))

    # 5. overscan.prefs (OSCN 36B + OBRD 4B)
    oscn_b = bytearray(36)
    struct.pack_into(">IHHHH", oscn_b, 4, 0xFEDCBA89, 0, 1024, 0, 768)
    struct.pack_into(">IHHHHHH", oscn_b, 16, 0x50001300, 0, 0, 1024, 768, 1024, 768)
    with open(os.path.join(envarc_sys, "overscan.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"OSCN", bytes(oscn_b)), (b"OBRD", struct.pack(">I", 0xFF0A0C10))]))

    # 6. pointer.prefs (PNTR 32B + PRST 4B)
    pntr_b = bytearray(32)
    struct.pack_into(">HHHHHHHH", pntr_b, 16, 0, 1, 16, 16, 2, 16, 0, 0)
    with open(os.path.join(envarc_sys, "pointer.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"PNTR", bytes(pntr_b)), (b"PRST", struct.pack(">I", 0))]))

    # 7. input.prefs (INPT 44B)
    inpt_b = bytearray(44)
    _put_s(inpt_b, 0, 16, "usa1")
    struct.pack_into(">HIIIIIIH", inpt_b, 16, 1, 0, 400000, 0, 500000, 0, 40000, 1)
    with open(os.path.join(envarc_sys, "input.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"INPT", bytes(inpt_b))]))

    # 8. locale.prefs (LCLE 860B)
    lcle_b = bytearray(860)
    _put_s(lcle_b, 16, 32, "United States")
    _put_s(lcle_b, 48, 30, "english")
    struct.pack_into(">iI", lcle_b, 348, 0, 0)
    struct.pack_into(">II", lcle_b, 356 + 16, 0x55534120, 1)
    lcle_b[356 + 24] = 1
    _put_s(lcle_b, 356 + 25, 48, "%d-%b-%y %H:%M:%S")
    with open(os.path.join(envarc_sys, "locale.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"LCLE", bytes(lcle_b))]))

    # 9. icontrol.prefs (ICTL 38B)
    ictl_b = bytearray(38)
    struct.pack_into(">HHIBBBBH", ictl_b, 16, 50, 0x0040, 0x0000004D, ord('N'), ord('M'), ord('V'), ord('B'), 47)
    struct.pack_into(">I", ictl_b, 34, 1)
    with open(os.path.join(envarc_sys, "icontrol.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"ICTL", bytes(ictl_b))]))

    # 10. workbench.prefs (WBNC 50B + WBTF)
    wbnc_b = bytearray(50)
    struct.pack_into(">III", wbnc_b, 0, 8192, 2000, 0)
    struct.pack_into(">HHHH", wbnc_b, 12, 3, 3, 3, 3)
    struct.pack_into(">H", wbnc_b, 20, 0)
    struct.pack_into(">I", wbnc_b, 22, 30)
    struct.pack_into(">HH", wbnc_b, 26, 1, 1)
    struct.pack_into(">I", wbnc_b, 30, 0x00010000)
    struct.pack_into(">HH", wbnc_b, 34, 1, 0)
    struct.pack_into(">H", wbnc_b, 40, 1)
    struct.pack_into(">II", wbnc_b, 42, 16, 7)
    with open(os.path.join(envarc_sys, "workbench.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"WBNC", bytes(wbnc_b)), (b"WBTF", b"%v% (%e %p%)\x00")]))

    # 11. printer.prefs (PTXT 64B + PUNT 56B + PDEV 52B + PRNT 320B)
    ptxt_b = bytearray(64)
    _put_s(ptxt_b, 16, 30, "generic_pdf")
    struct.pack_into(">HHHHHHHHH", ptxt_b, 46, 0, 0, 0, 66, 0, 0, 5, 75, 1)
    punt_b = bytearray(56)
    struct.pack_into(">II", punt_b, 16, 0, 0)
    _put_s(punt_b, 24, 32, "parallel.device")
    pdev_b = bytearray(52)
    struct.pack_into(">I", pdev_b, 16, 0)
    _put_s(pdev_b, 20, 32, "Unit 0")
    prnt_b = bytearray(320)
    struct.pack_into(">BBBBBBBBBBBB", prnt_b, 0, 0, 0, 0, 1, 0, 0, 36, 1, 1, 0, 0, 0)
    _put_s(prnt_b, 12, 128, "/tmp/PrintSpool/output.pdf")
    struct.pack_into(">BBH", prnt_b, 140, 0, 0, 631)
    _put_s(prnt_b, 208, 64, "/ipp/print")
    with open(os.path.join(envarc_sys, "printer.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"PTXT", bytes(ptxt_b)), (b"PUNT", bytes(punt_b)),
                                (b"PDEV", bytes(pdev_b)), (b"PRNT", bytes(prnt_b))]))

    # 12. printergfx.prefs (PGFX 38B)
    pgfx_b = bytearray(38)
    struct.pack_into(">HHHHBBHHB", pgfx_b, 16, 0, 2, 0, 8, 0, 0, 0, 0, 4)
    with open(os.path.join(envarc_sys, "printergfx.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"PGFX", bytes(pgfx_b))]))

    # 13. printerps.prefs (PSPD 124B)
    pspd_b = bytearray(124)
    pspd_b[16] = 0; pspd_b[17] = 0
    struct.pack_into(">IIIII", pspd_b, 20, 1, 595275, 841889, 300, 300)
    pspd_b[40] = 0; pspd_b[41] = 0; pspd_b[42] = 0; pspd_b[43] = 1
    struct.pack_into(">IIIIII", pspd_b, 52, 36000, 36000, 36000, 36000, 10000, 2000)
    struct.pack_into(">IIII", pspd_b, 84, 36000, 36000, 523275, 769889)
    pspd_b[100] = 0; pspd_b[101] = 2; pspd_b[102] = 0
    pspd_b[112] = 0; pspd_b[113] = 6; pspd_b[115] = 3
    with open(os.path.join(envarc_sys, "printerps.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"PSPD", bytes(pspd_b))]))

    # 14. sound.prefs (SOND 284B + SFRQ 4B)
    sond_b = bytearray(284)
    struct.pack_into(">HHHHHH", sond_b, 16, 0, 1, 0, 48, 252, 120)
    with open(os.path.join(envarc_sys, "sound.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"SOND", bytes(sond_b)), (b"SFRQ", struct.pack(">I", 880))]))

    # 15. serial.prefs (SERL 34B)
    serl_b = bytearray(34)
    struct.pack_into(">IIIIBBBBB", serl_b, 12, 0, 115200, 4096, 4096, 1, 1, 0, 8, 1)
    with open(os.path.join(envarc_sys, "serial.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"SERL", bytes(serl_b))]))

    # 16. asl.prefs (ASL  26B)
    asl_b = bytearray(26)
    struct.pack_into(">BBBBHHBB", asl_b, 16, 0, 1, 0, 0, 10, 10, 50, 60)
    with open(os.path.join(envarc_sys, "asl.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"ASL ", bytes(asl_b))]))

    # 17. reaction.prefs (RACT 546B + RXEX 8B)
    ract_b = bytearray(546)
    struct.pack_into(">HHHHHHHHH", ract_b, 0, 1, 0, 2, 1, 1, 0, 1, 0, 1)
    struct.pack_into(">H", ract_b, 22, 8)
    struct.pack_into(">H", ract_b, 30, 12)
    _put_s(ract_b, 34, 128, "topaz.font")
    _put_s(ract_b, 162, 128, "DejaVuSans.ttf")
    with open(os.path.join(envarc_sys, "reaction.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"RACT", bytes(ract_b)), (b"RXEX", struct.pack(">IBBBB", 1, 1, 0, 0, 0))]))

    # 18. iconset.prefs (ICST 64B: id=3 os32, flags=1 override) + 9 clean-room icon sets
    icst_b = bytearray(64)
    struct.pack_into(">II", icst_b, 0, 3, 1)
    _put_s(icst_b, 8, 32, "os32")
    with open(os.path.join(envarc_sys, "iconset.prefs"), "wb") as f:
        f.write(build_iff_pref([(b"ICST", bytes(icst_b))]))
    _script_dir = os.path.dirname(os.path.abspath(__file__))
    if _script_dir not in sys.path:
        sys.path.insert(0, _script_dir)
    import build_iconsets
    build_iconsets.build_all_iconsets(os.path.join(sys_dir, "Prefs", "Presets", "IconSets"))
    with open(os.path.join(sys_dir, "Locale", "Help", "english", "ICONSET.help"), "w") as f:
        f.write(
            "ICONSET — AmI x64 v0.7 Icon Set Selector\n"
            "Usage: ICONSET [LIST | SHOW | SET <slug|name|id> [SAVE] [BORDERLESS|FRAMED] | MATCH [SAVE] | RESCAN]\n"
            "Built-in clean-room sets: os13, os20, os31, os32, os4, mac, windows, beos, next.\n"
            "Custom packs placed in SYS:Prefs/Presets/IconSets/<Name>/ are auto-discovered.\n"
        )

    # 6. Authentic Sample Media Files (Colour + Monochrome)
    samp = os.path.join(sys_dir, "Samples")
    boing = make_boing_frame(192, 144, 0)
    with open(os.path.join(samp, "boing.ilbm"), "wb") as f: f.write(encode_ilbm_bytes(boing, 4))
    boing.save(os.path.join(samp, "amiga_logo.png"), "PNG")
    boing.save(os.path.join(samp, "palette_test.bmp"), "BMP")
    boing.save(os.path.join(samp, "workbench_demo.jpg"), "JPEG", quality=88)

    mg = Image.new("RGB", (192, 144), (244, 244, 244))
    md = ImageDraw.Draw(mg)
    md.rectangle([4, 4, 187, 139], outline=(32, 32, 32), width=2)
    md.rectangle([12, 12, 179, 32], fill=(48, 48, 48))
    md.text((22, 17), "AMIGA 68060 MONO", fill=(255, 255, 255))
    for i in range(16):
        g = int(i * 255 / 15)
        md.rectangle([12 + i * 10, 42, 21 + i * 10, 68], fill=(g, g, g), outline=(64, 64, 64))
    for x in range(12, 180, 16):
        md.line([(x, 78), (x, 128)], fill=(140, 140, 140), width=1)
    for y in range(78, 129, 12):
        md.line([(12, y), (179, y)], fill=(140, 140, 140), width=1)
    md.ellipse([54, 80, 138, 126], outline=(0, 0, 0), width=2)
    md.line([(12, 128), (179, 78)], fill=(20, 20, 20), width=2)
    mg.save(os.path.join(samp, "mono_schematic.bmp"), "BMP")

    bw = Image.new("RGB", (192, 144), (255, 255, 255))
    bd = ImageDraw.Draw(bw)
    bd.rectangle([3, 3, 188, 140], outline=(0, 0, 0), width=3)
    for i in range(0, 192, 12):
        bd.line([(i, 6), (i, 36)], fill=(0, 0, 0), width=1)
    for y in range(44, 132, 8):
        for x in range(12, 180, 8):
            if ((x // 8) + (y // 8)) % 2 == 0:
                bd.rectangle([x, y, x + 7, y + 7], fill=(0, 0, 0))
    bd.rectangle([48, 56, 144, 118], fill=(255, 255, 255), outline=(0, 0, 0), width=3)
    bd.text((62, 74), "1-BIT MONO", fill=(0, 0, 0))
    bd.text((66, 92), "IFF ILBM", fill=(0, 0, 0))
    row_bytes = ((192 + 15) // 16) * 2
    ilbm_body = bytearray()
    for y in range(144):
        row = bytearray(row_bytes)
        for x in range(192):
            if bw.getpixel((x, y))[0] >= 128:
                row[x >> 3] |= (0x80 >> (x & 7))
        ilbm_body += row
    bmhd = wbe16(192) + wbe16(144) + wbes16(0) + wbes16(0) + bytes([1, 0, 0, 0]) + wbe16(0) + bytes([10, 11]) + wbe16(192) + wbe16(144)
    cmap = bytes([0, 0, 0, 255, 255, 255])
    chunks = b"BMHD" + wbe32(len(bmhd)) + bmhd + b"CMAP" + wbe32(len(cmap)) + cmap + b"BODY" + wbe32(len(ilbm_body)) + bytes(ilbm_body)
    with open(os.path.join(samp, "mono_1bit.ilbm"), "wb") as f:
        f.write(b"FORM" + wbe32(4 + len(chunks)) + b"ILBM" + chunks)

    build_8svx_chime(os.path.join(samp, "chime.8svx"))
    build_wav_tone(os.path.join(samp, "tone.wav"))
    build_demo_midi(os.path.join(samp, "demo_song.mid"))
    f1 = encode_ilbm_bytes(make_boing_frame(160, 120, -20), 4)
    f2 = encode_ilbm_bytes(make_boing_frame(160, 120, 0), 4)
    f3 = encode_ilbm_bytes(make_boing_frame(160, 120, 20), 4)
    anim_body = f1 + f2 + f3
    with open(os.path.join(samp, "bounce.anim"), "wb") as f:
        f.write(b"FORM" + wbe32(4 + len(anim_body)) + b"ANIM" + anim_body)
    with open(os.path.join(samp, "readme.txt"), "w") as f:
        f.write("Welcome to AmI x64 v0.7 (Workbench 3.1/3.2 compatible)!\n"
                "All Kickstart/Workbench libraries, Intuition, Font engines\n"
                "(Bitmap, Intellifont, TrueType, OpenType CFF), Icons, Datatypes,\n"
                "Monitors (RTG_GOP, PAL, NTSC, Multiscan, DblPAL, A2024, Euro36/72),\n"
                "Commodities, Tools, Utilities, and Prefs are 100% clean-room.\n")
    with open(os.path.join(samp, "welcome.guide"), "w") as f:
        f.write(
            "@database AmigaOS68k\n"
            "@node MAIN \"Welcome to AmigaOS68k Workbench 3.2\"\n"
            "AmI x64 Rom v.07 / AmI x64 v0.7 (compat. Kickstart 40.68 / Workbench 47.10) on MC68060\n"
            "Explore topics:\n"
            "  @{\"Font Engines\" link FONTS}  @{\"Datatypes\" link DT}  @{\"GNU & POSIX\" link GNU}\n"
            "@endnode\n"
            "@node FONTS \"Four Clean-Room Font Engines\"\n"
            "1. Amiga Bitmap (.font / AMBF / Hunk DFH)\n"
            "2. Compugraphic Intellifont (.otag / CGI2 .type)\n"
            "3. TrueType (.ttf/.ttc: DejaVu, Liberation)\n"
            "4. OpenType CFF / WOFF 1.0 (.otf/.woff: Loma)\n"
            "  @{\"Back to Main\" link MAIN}\n"
            "@endnode\n"
            "@node DT \"DataTypes v47.2\"\n"
            "Pictures: ILBM, PNG, BMP, JPEG (Prog), GIF, WebP, TGA, PNM, QOI, ICO, PDF.\n"
            "Audio: 8SVX, WAV (PCM/Float/ADPCM), AIFF, AU, MP3, MP2, FLAC.\n"
            "Video: ANIM, AVI, MPG (MPEG-1+MP2), MP4 (H.264+MP3).\n"
            "Archives: ZIP, 7z/7zip (LZMA/LZMA2), TAR.GZ, TAR, LHA.\n"
            "  @{\"Back to Main\" link MAIN}\n"
            "@endnode\n"
            "@node GNU \"POSIX + glibc 2.39 + Native GCC 13.3\"\n"
            "Full native compilation inside AmI x64 Shell: gcc, g++, make, bash, coreutils.\n"
            "  @{\"Back to Main\" link MAIN}\n"
            "@endnode\n"
        )

    # 6b. Modern Sample Images, Audio, Video & Archives
    # Animated 4-frame GIF89a
    g_frames = [make_boing_frame(160, 120, ox) for ox in (-24, 0, 24, 0)]
    g_frames[0].save(os.path.join(samp, "anim_boing.gif"), save_all=True, append_images=g_frames[1:], duration=120, loop=0)
    # Lossless VP8L WebP
    boing.save(os.path.join(samp, "modern_lossless.webp"), "WEBP", lossless=True)
    # Progressive JPEG
    boing.save(os.path.join(samp, "progressive.jpg"), "JPEG", quality=85, progressive=True)
    # Indexed PNG with tRNS transparency
    p_rgba = boing.convert("RGBA")
    p_idx = p_rgba.convert("P", palette=Image.ADAPTIVE, colors=32)
    p_idx.save(os.path.join(samp, "pal_alpha.png"), "PNG", transparency=0)
    # Uncompressed 24-bit TGA
    boing.save(os.path.join(samp, "sample.tga"), "TGA")
    # Clean-room QOI image
    def write_qoi(im, out_p):
        rgb_im = im.convert("RGB")
        qw, qh = rgb_im.size
        buf = bytearray(b"qoif" + wbe32(qw) + wbe32(qh) + bytes([3, 0]))
        for r, g, b in (rgb_im.get_flattened_data() if hasattr(rgb_im, "get_flattened_data") else rgb_im.getdata()):
            buf += bytes([0xFE, r, g, b])
        buf += bytes([0, 0, 0, 0, 0, 0, 0, 1])
        with open(out_p, "wb") as f: f.write(buf)
    write_qoi(make_boing_frame(96, 72, 0), os.path.join(samp, "sample.qoi"))

    # 16-bit stereo PCM WAV (440 Hz L / 660 Hz R chord, 0.5 s)
    wav16_p = os.path.join(samp, "tone_16bit.wav")
    rate16 = 22050
    nf16 = rate16 // 2
    s16_raw = bytearray()
    for i in range(nf16):
        t = i / float(rate16)
        env = max(0.0, 1.0 - t * 1.4)
        l = int(max(-32000, min(32000, 18000 * env * math.sin(2 * math.pi * 440.0 * t))))
        r = int(max(-32000, min(32000, 18000 * env * math.sin(2 * math.pi * 660.0 * t))))
        s16_raw += struct.pack("<hh", l, r)
    fmt16 = struct.pack("<HHIIHH", 1, 2, rate16, rate16 * 4, 4, 16)
    riff16 = b"WAVEfmt " + struct.pack("<I", 16) + fmt16 + b"data" + struct.pack("<I", len(s16_raw)) + bytes(s16_raw)
    with open(wav16_p, "wb") as f: f.write(b"RIFF" + struct.pack("<I", len(riff16)) + riff16)

    # Real ffmpeg/lame/7z samples (with clean fallbacks when tools are unavailable)
    ffmpeg_bin = shutil.which("ffmpeg")
    sevenz_bin = shutil.which("7z") or shutil.which("7zz")
    if ffmpeg_bin:
        with tempfile.TemporaryDirectory() as td:
            # 1) IMA ADPCM WAV
            subprocess.run([ffmpeg_bin, "-y", "-loglevel", "error", "-i", wav16_p, "-ac", "1", "-ar", "11025",
                            "-c:a", "adpcm_ima_wav", os.path.join(samp, "tone_adpcm.wav")], check=True)
            # 2) MP3 with ID3v2 Title/Artist metadata
            subprocess.run([ffmpeg_bin, "-y", "-loglevel", "error", "-i", wav16_p, "-ac", "1", "-ar", "44100",
                            "-b:a", "64k", "-metadata", "title=Amiga Chord", "-metadata", "artist=AmigaOS68k",
                            os.path.join(samp, "melody.mp3")], check=True)
            # 3) FLAC lossless audio
            subprocess.run([ffmpeg_bin, "-y", "-loglevel", "error", "-i", wav16_p, "-ac", "1", "-ar", "22050",
                            "-metadata", "TITLE=Amiga FLAC", "-metadata", "ARTIST=AmigaOS68k",
                            os.path.join(samp, "lossless.flac")], check=True)
            # 4) Build 16-frame animated PNG sequence for real H.264 MP4, MJPEG AVI, MPEG-1 MPG
            for fi in range(16):
                ox = int(32 * math.sin(2.0 * math.pi * fi / 16.0))
                make_boing_frame(160, 120, ox).save(os.path.join(td, f"f_{fi:03d}.png"))
            subprocess.run([ffmpeg_bin, "-y", "-loglevel", "error", "-framerate", "10",
                            "-i", os.path.join(td, "f_%03d.png"), "-i", wav16_p, "-shortest",
                            "-c:v", "mjpeg", "-q:v", "8", "-c:a", "pcm_s16le", "-ac", "1", "-ar", "11025",
                            os.path.join(samp, "clip.avi")], check=True)
            subprocess.run([ffmpeg_bin, "-y", "-loglevel", "error", "-framerate", "25",
                            "-i", os.path.join(td, "f_%03d.png"), "-i", wav16_p, "-shortest",
                            "-c:v", "mpeg1video", "-q:v", "6", "-c:a", "mp2", "-b:a", "64k", "-ar", "44100", "-ac", "1",
                            os.path.join(samp, "movie.mpg")], check=True)
            subprocess.run([ffmpeg_bin, "-y", "-loglevel", "error", "-framerate", "10",
                            "-i", os.path.join(td, "f_%03d.png"), "-i", os.path.join(samp, "melody.mp3"), "-shortest",
                            "-c:v", "libx264", "-profile:v", "baseline", "-level", "2.1", "-pix_fmt", "yuv420p",
                            "-g", "16", "-bf", "0", "-crf", "26", "-c:a", "copy", "-movflags", "+faststart",
                            os.path.join(samp, "demo_h264.mp4")], check=True)

    # Multi-file archives: ZIP (DEFLATE), TAR.GZ, LHA (-lh0-), 7z (LZMA2)
    with tempfile.TemporaryDirectory() as td:
        f_a = os.path.join(td, "hello.txt")
        f_b = os.path.join(td, "notes.txt")
        with open(f_a, "w") as f: f.write("Hello from AmigaOS68k DataTypes v47.2 archive!\n")
        with open(f_b, "w") as f: f.write("Clean-room ZIP, 7z/LZMA2, TAR.GZ, TAR, and LHA extraction.\n" * 4)
        # ZIP (DEFLATE)
        with zipfile.ZipFile(os.path.join(samp, "pack_demo.zip"), "w", compression=zipfile.ZIP_DEFLATED) as zf:
            zf.write(f_a, "hello.txt")
            zf.write(f_b, "sub/notes.txt")
        # TAR.GZ
        with tarfile.open(os.path.join(samp, "pack_demo.tar.gz"), "w:gz") as tf:
            tf.add(f_a, arcname="hello.txt")
            tf.add(f_b, arcname="sub/notes.txt")
        # LHA (-lh0- level 0)
        lha_buf = bytearray()
        for arc_nm, src_p in [("hello.txt", f_a), ("notes.txt", f_b)]:
            data = open(src_p, "rb").read()
            nb = arc_nm.encode("ascii")
            hdr_body = b"-lh0-" + struct.pack("<II", len(data), len(data)) + struct.pack("<I", 0) + bytes([0x20, 0x00, len(nb)]) + nb + struct.pack("<H", 0)
            csum = sum(hdr_body) & 0xFF
            lha_buf += bytes([len(hdr_body), csum]) + hdr_body + data
        lha_buf += b"\x00"
        with open(os.path.join(samp, "pack_demo.lha"), "wb") as f: f.write(lha_buf)
        # 7z (LZMA2 via 7z CLI when present)
        if sevenz_bin:
            out_7z = os.path.join(samp, "pack_demo.7z")
            if os.path.exists(out_7z): os.remove(out_7z)
            subprocess.run([sevenz_bin, "a", "-t7z", "-m0=lzma2", "-mx=5", out_7z, "hello.txt", "notes.txt"],
                           cwd=td, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        # TAR.BZ2 and TAR.XZ
        with tarfile.open(os.path.join(samp, "pack_demo.tar.bz2"), "w:bz2") as tf:
            tf.add(f_a, arcname="hello.txt")
            tf.add(f_b, arcname="sub/notes.txt")
        with tarfile.open(os.path.join(samp, "pack_demo.tar.xz"), "w:xz") as tf:
            tf.add(f_a, arcname="hello.txt")
            tf.add(f_b, arcname="sub/notes.txt")
        # LHZ (-lh0- level 0)
        with open(os.path.join(samp, "pack_demo.lhz"), "wb") as f:
            f.write(lha_buf)
        # RAR5 (Store, CRC32-verified headers and payloads matching dt_archive_codecs.c)
        def rar5_vint(v):
            out = bytearray()
            while True:
                b = v & 0x7F
                v >>= 7
                if v:
                    out.append(b | 0x80)
                else:
                    out.append(b)
                    break
            return bytes(out)
        def rar5_hdr(body):
            sz_b = rar5_vint(len(body))
            crc = zlib.crc32(sz_b + body) & 0xFFFFFFFF
            return struct.pack("<I", crc) + sz_b + body
        rar_buf = bytearray(b"Rar!\x1A\x07\x01\x00")
        rar_buf += rar5_hdr(rar5_vint(1) + rar5_vint(0) + rar5_vint(0)) # HEAD_MAIN
        for arc_nm, src_p in [("hello.txt", f_a), ("sub/notes.txt", f_b)]:
            payload = open(src_p, "rb").read()
            nb = arc_nm.encode("utf-8")
            fcrc = zlib.crc32(payload) & 0xFFFFFFFF
            fb = (rar5_vint(2) + rar5_vint(0x02) + rar5_vint(len(payload)) +
                  rar5_vint(0x04) + rar5_vint(len(payload)) + rar5_vint(0x20) +
                  struct.pack("<I", fcrc) + rar5_vint(0) + rar5_vint(0) +
                  rar5_vint(len(nb)) + nb)
            rar_buf += rar5_hdr(fb) + payload
        rar_buf += rar5_hdr(rar5_vint(5) + rar5_vint(0) + rar5_vint(0)) # HEAD_ENDARC
        with open(os.path.join(samp, "pack_demo.rar"), "wb") as f:
            f.write(rar_buf)

    # 6c. Authentic Disk Image Containers (ADF, ADZ, HDF with T_LIST, ISO9660+Joliet, raw BIN/CUE, FAT12 IMG)
    def amiga_blk_csum(blk):
        s = 0
        for i in range(128):
            if i == 5: continue
            s = (s + rbe32(blk, i * 4)) & 0xFFFFFFFF
        return (-s) & 0xFFFFFFFF

    def amiga_hash(name):
        h = len(name)
        for ch in name:
            c = ord(ch)
            if 97 <= c <= 122: c -= 32
            h = ((h * 13) + c) & 0x7FF
        return h % 72

    def amiga_boot_csum(bb):
        s = 0
        for i in range(256):
            if i == 1: continue
            v = rbe32(bb, i * 4)
            s += v
            if s > 0xFFFFFFFF:
                s = (s & 0xFFFFFFFF) + 1
        return (~s) & 0xFFFFFFFF

    def build_amiga_disk_image(total_blocks, vol_name, files, is_ffs):
        img = bytearray(total_blocks * 512)
        root_blk = total_blocks // 2
        bm_blk = root_blk + 1
        dpb = 512 if is_ffs else 488
        # Bootblock
        img[0:4] = b"DOS\x01" if is_ffs else b"DOS\x00"
        struct.pack_into(">I", img, 8, root_blk)
        struct.pack_into(">I", img, 4, amiga_boot_csum(img[0:1024]))
        used = {0, 1, root_blk, bm_blk}
        next_blk = [2]
        def alloc_blk():
            while next_blk[0] in used:
                next_blk[0] += 1
            b = next_blk[0]
            assert b < total_blocks and b < (127 * 32 + 2), f"Amiga image out of bitmap range: {b}"
            used.add(b)
            next_blk[0] += 1
            return b
        def set_bname(blk, off, name):
            nb = name.encode("ascii")[:30]
            blk[off] = len(nb)
            blk[off + 1:off + 1 + len(nb)] = nb
        def finalize_blk(bn, blk):
            struct.pack_into(">I", blk, 20, amiga_blk_csum(blk))
            img[bn * 512:(bn + 1) * 512] = blk
        # Root block
        root = bytearray(512)
        struct.pack_into(">I", root, 0, 2)       # T_HEADER
        struct.pack_into(">I", root, 12, 72)     # ht_size
        struct.pack_into(">I", root, 312, 0xFFFFFFFF) # bm_flag valid
        struct.pack_into(">I", root, 316, bm_blk)     # bm_pages[0]
        set_bname(root, 432, vol_name)
        struct.pack_into(">I", root, 508, 1)     # ST_ROOT
        dir_blks = {"": (root_blk, root)}
        def link_entry(parent_blk, name, child_bn):
            h = amiga_hash(name)
            cur = rbe32(parent_blk, 24 + h * 4)
            struct.pack_into(">I", parent_blk, 24 + h * 4, child_bn)
            return cur
        def ensure_dir(dpath):
            if dpath in dir_blks:
                return dir_blks[dpath]
            parts = dpath.split("/")
            pname = "/".join(parts[:-1])
            dname = parts[-1]
            p_bn, p_blk = ensure_dir(pname)
            bn = alloc_blk()
            chain = link_entry(p_blk, dname, bn)
            db = bytearray(512)
            struct.pack_into(">I", db, 0, 2)   # T_HEADER
            struct.pack_into(">I", db, 4, bn)
            set_bname(db, 432, dname)
            struct.pack_into(">I", db, 496, chain)
            struct.pack_into(">I", db, 500, p_bn)
            struct.pack_into(">I", db, 508, 2) # ST_USERDIR
            dir_blks[dpath] = (bn, db)
            return bn, db
        for fpath, data in files:
            parts = fpath.split("/")
            dpath = "/".join(parts[:-1])
            fname = parts[-1]
            p_bn, p_blk = ensure_dir(dpath)
            hbn = alloc_blk()
            chain = link_entry(p_blk, fname, hbn)
            hdr = bytearray(512)
            struct.pack_into(">I", hdr, 0, 2)          # T_HEADER
            struct.pack_into(">I", hdr, 4, hbn)
            struct.pack_into(">I", hdr, 12, 72)
            struct.pack_into(">I", hdr, 324, len(data))
            set_bname(hdr, 432, fname)
            struct.pack_into(">I", hdr, 496, chain)
            struct.pack_into(">I", hdr, 500, p_bn)
            struct.pack_into(">I", hdr, 508, 0xFFFFFFFD) # ST_FILE
            nblk = (len(data) + dpb - 1) // dpb
            cur_ext_bn, cur_ext_buf, ext_cnt = hbn, hdr, 0
            prev_db, prev_dblk = 0, None
            first_db = 0
            for i in range(nblk):
                slot = i % 72
                if i > 0 and slot == 0:
                    new_ext = alloc_blk()
                    struct.pack_into(">I", cur_ext_buf, 8, ext_cnt)
                    struct.pack_into(">I", cur_ext_buf, 504, new_ext)
                    if cur_ext_bn != hbn:
                        finalize_blk(cur_ext_bn, cur_ext_buf)
                    cur_ext_bn, ext_cnt = new_ext, 0
                    cur_ext_buf = bytearray(512)
                    struct.pack_into(">I", cur_ext_buf, 0, 16) # T_LIST
                    struct.pack_into(">I", cur_ext_buf, 4, new_ext)
                    struct.pack_into(">I", cur_ext_buf, 12, 72)
                    struct.pack_into(">I", cur_ext_buf, 500, hbn)
                    struct.pack_into(">I", cur_ext_buf, 508, 0xFFFFFFFD)
                dbn = alloc_blk()
                chunk = data[i * dpb:(i + 1) * dpb]
                dblk = bytearray(512)
                if is_ffs:
                    dblk[:len(chunk)] = chunk
                    img[dbn * 512:(dbn + 1) * 512] = dblk
                else:
                    struct.pack_into(">I", dblk, 0, 8)     # T_DATA
                    struct.pack_into(">I", dblk, 4, hbn)
                    struct.pack_into(">I", dblk, 8, i + 1)
                    struct.pack_into(">I", dblk, 12, len(chunk))
                    dblk[24:24 + len(chunk)] = chunk
                    if prev_dblk is not None:
                        struct.pack_into(">I", prev_dblk, 16, dbn)
                        finalize_blk(prev_db, prev_dblk)
                    prev_db, prev_dblk = dbn, dblk
                if i == 0: first_db = dbn
                struct.pack_into(">I", cur_ext_buf, 24 + (71 - slot) * 4, dbn)
                ext_cnt += 1
            if not is_ffs and prev_dblk is not None:
                finalize_blk(prev_db, prev_dblk)
            struct.pack_into(">I", cur_ext_buf, 8, ext_cnt)
            if cur_ext_bn != hbn:
                finalize_blk(cur_ext_bn, cur_ext_buf)
            struct.pack_into(">I", hdr, 16, first_db)
            finalize_blk(hbn, hdr)
        for bn, blk in dir_blks.values():
            finalize_blk(bn, blk)
        # Bitmap block (bit=1 FREE, bit=0 USED)
        bm = bytearray(512)
        for b in range(2, min(total_blocks, 127 * 32 + 2)):
            if b not in used:
                bi = b - 2
                lw = 1 + (bi // 32)
                bit = bi % 32
                struct.pack_into(">I", bm, lw * 4, rbe32(bm, lw * 4) | (1 << bit))
        bsum = sum(rbe32(bm, i * 4) for i in range(1, 128)) & 0xFFFFFFFF
        struct.pack_into(">I", bm, 0, (-bsum) & 0xFFFFFFFF)
        img[bm_blk * 512:(bm_blk + 1) * 512] = bm
        return bytes(img)

    # 1) 880 KiB Amiga OFS floppy + .adz (gzip)
    adf_bytes = build_amiga_disk_image(1760, "DemoFloppy", [
        ("README.txt", b"Welcome to AmigaOS68k OFS Floppy Image (.adf)!\nMounted cleanly via container VFS.\n"),
        ("SubDir/hello.txt", b"Hello from SubDir inside floppy_demo.adf / .adz!\n"),
    ], is_ffs=False)
    with open(os.path.join(samp, "floppy_demo.adf"), "wb") as f:
        f.write(adf_bytes)
    with open(os.path.join(samp, "floppy_demo.adz"), "wb") as f:
        f.write(gzip.compress(adf_bytes, compresslevel=6))

    # 2) 2 MiB Amiga FFS hard disk image with > 40 KiB file exercising T_LIST extension blocks
    big_lines = [f"Line {i:04d}: AmigaOS68k FFS T_LIST extension block integrity test payload!\n" for i in range(620)]
    big_data = "".join(big_lines).encode("ascii") # ~42 KiB > 36 KiB direct limit!
    hdf_bytes = build_amiga_disk_image(4096, "AmigaHDF", [
        ("SYS_INFO.txt", b"AmigaOS68k 2 MiB FFS Hard Disk Image (.hdf)\nSupports full R/W and T_LIST >36 KiB files.\n"),
        ("BIGFILE.txt", big_data),
    ], is_ffs=True)
    with open(os.path.join(samp, "harddisk_demo.hdf"), "wb") as f:
        f.write(hdf_bytes)

    # 3) ISO 9660 + Joliet UCS-2BE CD-ROM image + raw 2352-byte Mode 1 BIN/CUE
    def iso_both16(v): return struct.pack("<H", v) + struct.pack(">H", v)
    def iso_both32(v): return struct.pack("<I", v) + struct.pack(">I", v)
    def iso_dir_rec(lba, size, is_dir, ident):
        rec = bytearray(33 + len(ident))
        rec[2:10] = iso_both32(lba)
        rec[10:18] = iso_both32(size)
        rec[18:25] = bytes([126, 12, 20, 12, 0, 0, 0]) # 2026-12-20
        rec[25] = 0x02 if is_dir else 0x00
        rec[28:32] = iso_both16(1)
        rec[32] = len(ident)
        rec[33:33 + len(ident)] = ident
        if len(rec) & 1: rec.append(0)
        rec[0] = len(rec)
        return bytes(rec)
    iso_files = [
        ("README.TXT;1", "README.TXT", b"Welcome to AmigaOS68k ISO 9660 + Joliet CD-ROM image!\n", False),
        ("LONG_JOL.TXT;1", "Long_Joliet_Demo.txt", b"This file tests UCS-2BE Joliet long filename decoding inside AmigaOS68k.\n", False),
        ("CD_INFO.TXT;1", "CD_INFO.TXT", b"Mounted from DOCS subdirectory inside cdrom_demo.iso / cdrom_raw.bin.\n", True),
    ]
    # Sectors: 16=PVD, 17=SVD(Joliet), 18=Term, 19=PVD root, 20=PVD DOCS, 21=Jol root, 22=Jol DOCS, 23+=files
    cur_lba = 23
    placed = []
    for p_id, j_id, data, in_docs in iso_files:
        placed.append((p_id, j_id, data, in_docs, cur_lba))
        cur_lba += max(1, (len(data) + 2047) // 2048)
    total_iso_secs = cur_lba + 2
    iso_img = bytearray(total_iso_secs * 2048)
    def build_dir_sec(self_lba, par_lba, docs_lba, is_docs, joliet):
        b = bytearray(iso_dir_rec(self_lba, 2048, True, b"\x00"))
        b += iso_dir_rec(par_lba, 2048, True, b"\x01")
        if not is_docs:
            did = "DOCS".encode("utf-16-be") if joliet else b"DOCS"
            b += iso_dir_rec(docs_lba, 2048, True, did)
        for p_id, j_id, data, in_docs, lba in placed:
            if in_docs == is_docs:
                fid = j_id.encode("utf-16-be") if joliet else p_id.encode("ascii")
                b += iso_dir_rec(lba, len(data), False, fid)
        return bytes(b).ljust(2048, b"\x00")
    iso_img[19*2048:20*2048] = build_dir_sec(19, 19, 20, False, False)
    iso_img[20*2048:21*2048] = build_dir_sec(20, 19, 20, True,  False)
    iso_img[21*2048:22*2048] = build_dir_sec(21, 21, 22, False, True)
    iso_img[22*2048:23*2048] = build_dir_sec(22, 21, 22, True,  True)
    for _, _, data, _, lba in placed:
        iso_img[lba*2048:lba*2048 + len(data)] = data
    def make_vd(is_joliet, root_lba):
        vd = bytearray(2048)
        vd[0] = 2 if is_joliet else 1
        vd[1:6] = b"CD001"
        vd[6] = 1
        if is_joliet:
            vd[8:40] = "AMIGAOS68K".encode("utf-16-be").ljust(32, b"\x00")
            vd[40:72] = "AMIGA_JOLIET".encode("utf-16-be").ljust(32, b"\x00")
            vd[88:91] = b"%/E" # Joliet UCS-2 Level 3
        else:
            vd[8:40] = b"AMIGAOS68K".ljust(32, b" ")
            vd[40:72] = b"AMIGA_DEMO_CD".ljust(32, b" ")
        vd[80:88] = iso_both32(total_iso_secs)
        vd[120:124] = iso_both16(1)
        vd[124:128] = iso_both16(1)
        vd[128:132] = iso_both16(2048)
        vd[156:190] = iso_dir_rec(root_lba, 2048, True, b"\x00")[:34]
        vd[881] = 1
        return bytes(vd)
    iso_img[16*2048:17*2048] = make_vd(False, 19)
    iso_img[17*2048:18*2048] = make_vd(True,  21)
    iso_img[18*2048:18*2048 + 7] = b"\xffCD001\x01"
    with open(os.path.join(samp, "cdrom_demo.iso"), "wb") as f:
        f.write(iso_img)
    # Raw 2352-byte Mode 1 BIN + CUE
    def bcd(x): return ((x // 10) << 4) | (x % 10)
    raw_bin = bytearray()
    sync = b"\x00" + b"\xff" * 10 + b"\x00"
    for s in range(total_iso_secs):
        lba_msf = s + 150
        mm = lba_msf // 4500
        ss = (lba_msf // 75) % 60
        ff = lba_msf % 75
        raw_bin += sync + bytes([bcd(mm), bcd(ss), bcd(ff), 0x01])
        raw_bin += iso_img[s*2048:(s+1)*2048] + b"\x00" * 288
    with open(os.path.join(samp, "cdrom_raw.bin"), "wb") as f:
        f.write(raw_bin)
    with open(os.path.join(samp, "cdrom_raw.cue"), "w") as f:
        f.write('FILE "cdrom_raw.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n')

    # 4) 1.44 MiB FAT12 PC floppy image (.img)
    fat_secs = 2880
    fat_img = bytearray(fat_secs * 512)
    fat_img[0:3] = b"\xEB\x3C\x90"
    fat_img[3:11] = b"MSDOS5.0"
    struct.pack_into("<HBHBHHBHHHII", fat_img, 11, 512, 1, 1, 2, 224, 2880, 0xF0, 9, 18, 2, 0, 0)
    fat_img[36:39] = bytes([0, 0, 0x29])
    struct.pack_into("<I", fat_img, 39, 0x12345678)
    fat_img[43:54] = b"PCFLOPPY   "
    fat_img[54:62] = b"FAT12   "
    fat_img[510:512] = b"\x55\xAA"
    fat_entries = [0xFF0, 0xFFF]
    def fat_alloc_data(payload):
        if not payload: return 0, 0
        start_c = len(fat_entries)
        n = (len(payload) + 511) // 512
        for i in range(n):
            c = start_c + i
            fat_entries.append(0xFFF if i == n - 1 else c + 1)
            sec = 33 + (c - 2)
            chunk = payload[i*512:(i+1)*512]
            fat_img[sec*512:sec*512 + len(chunk)] = chunk
        return start_c, len(payload)
    def fat_dirent(name83, attr, clus, size):
        e = bytearray(32)
        e[0:11] = name83.encode("ascii")[:11].ljust(11, b" ")
        e[11] = attr
        struct.pack_into("<HH", e, 22, 0x6000, 0x5D94) # 2026-12-20
        struct.pack_into("<HI", e, 26, clus, size)
        return bytes(e)
    d1_data = b"Welcome to AmigaOS68k FAT12 PC Floppy Image (.img)!\n"
    d2_data = b"Hello from SUB/PC_TEST.TXT inside pc_floppy.img!\n"
    c_dos, s_dos = fat_alloc_data(d1_data)
    c_sub = len(fat_entries); fat_entries.append(0xFFF)
    c_pct, s_pct = fat_alloc_data(d2_data)
    sub_dir = fat_dirent(".       ", 0x10, c_sub, 0) + fat_dirent("..      ", 0x10, 0, 0) + fat_dirent("PC_TEST TXT", 0x20, c_pct, s_pct)
    fat_img[(33 + c_sub - 2)*512:(33 + c_sub - 2)*512 + len(sub_dir)] = sub_dir
    root_dir = fat_dirent("PCFLOPPY   ", 0x08, 0, 0) + fat_dirent("DOSINFO TXT", 0x20, c_dos, s_dos) + fat_dirent("SUB        ", 0x10, c_sub, 0)
    fat_img[19*512:19*512 + len(root_dir)] = root_dir
    fat_tbl = bytearray(9 * 512)
    for i in range(0, len(fat_entries), 2):
        e0 = fat_entries[i]
        e1 = fat_entries[i + 1] if i + 1 < len(fat_entries) else 0
        o = (i // 2) * 3
        fat_tbl[o] = e0 & 0xFF
        fat_tbl[o + 1] = ((e0 >> 8) & 0x0F) | ((e1 & 0x0F) << 4)
        fat_tbl[o + 2] = (e1 >> 4) & 0xFF
    fat_img[1*512:10*512] = fat_tbl
    fat_img[10*512:19*512] = fat_tbl
    with open(os.path.join(samp, "pc_floppy.img"), "wb") as f:
        f.write(fat_img)

    # 6b. Downloads folder README + Welcome Web page + 13 Web Format Sample Fixtures
    dl_dir = os.path.join(sys_dir, "Downloads")
    with open(os.path.join(dl_dir, "README.txt"), "w") as f:
        f.write("AmigaOS68k Desktop Downloads Folder\n"
                "Default location: SYS:Downloads\n"
                "Relocate anytime using SYS:Prefs/Downloads (DownloadsPrefs).\n"
                "AmigaWeb saves all downloaded files directly here.\n")
    with open(os.path.join(dl_dir, "README.txt.info"), "wb") as f:
        f.write(build_info_bytes(4, (45, 125, 215), default_tool="SYS:Utilities/MultiView"))

    welcome_html = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Welcome to AmigaWeb (MC68060)</title>
<style>
  body { background: #101c2e; color: #e8eef6; font-family: sans-serif; margin: 16px; }
  h1 { color: #66b3ff; border-bottom: 2px solid #2b6cb0; padding-bottom: 6px; }
  .card { background: #1a2c47; border: 1px solid #3c6ea8; padding: 12px; margin: 10px 0; }
  .badge { color: #7ef0a6; font-weight: bold; }
</style>
</head>
<body>
  <h1>AmigaWeb 1.0 on AmigaOS68k (MC68060)</h1>
  <div class="card">
    <p>Powered by real upstream C ports: <span class="badge">mbedTLS 3.6</span>, <span class="badge">nghttp2</span>, <span class="badge">libcurl 8.11</span>, <span class="badge">Brotli</span>, <span class="badge">Lexbor</span>, <span class="badge">FreeType 2</span>, <span class="badge">libpng/libjpeg/libwebp/NanoSVG</span>, <span class="badge">QuickJS-NG</span>, <span class="badge">Wasm3</span>, and <span class="badge">Lua 5.4</span>.</p>
    <p id="js-out">JavaScript: pending...</p>
    <p id="lua-out">Lua 5.4: pending...</p>
  </div>
  <svg width="240" height="80" viewBox="0 0 240 80" xmlns="http://www.w3.org/2000/svg">
    <rect x="2" y="2" width="236" height="76" fill="#0d2238" stroke="#66b3ff" stroke-width="2"/>
    <circle cx="48" cy="40" r="24" fill="#e53e3e" stroke="#ffffff" stroke-width="2"/>
    <polygon points="100,60 124,18 148,60" fill="#48bb78"/>
    <path d="M168 56 L186 22 L204 56 L220 34" fill="none" stroke="#f6e05e" stroke-width="3"/>
  </svg>
  <script>
    console.log("AmigaWeb JS ES2023 active!");
    var el = document.getElementById("js-out");
    if (el) el.textContent = "JavaScript ES2023: 6 x 7 = " + (6 * 7);
  </script>
  <script type="text/lua">
    print("AmigaWeb Lua 5.4 active: 2^10 = " .. tostring(2^10))
  </script>
</body>
</html>
"""
    with open(os.path.join(samp, "welcome_web.html"), "w") as f:
        f.write(welcome_html)
    with open(os.path.join(samp, "welcome_web.html.info"), "wb") as f:
        f.write(build_info_bytes(4, (35, 120, 210), default_tool="SYS:Tools/AmigaWeb"))

    wdir = os.path.join(samp, "Web")
    with open(os.path.join(wdir, "sample.html"), "w") as f:
        f.write(welcome_html)
    with open(os.path.join(wdir, "sample.css"), "w") as f:
        f.write("/* AmigaWeb Sample CSS3 */\nbody { background: #101c2e; color: #e8eef6; margin: 16px; }\n"
                "h1 { color: #66b3ff; font-size: 20px; }\n"
                ".card { background: #1a2c47; border: 1px solid #3c6ea8; padding: 12px; }\n")
    with open(os.path.join(wdir, "sample.js"), "w") as f:
        f.write("// AmigaWeb Sample ES2023 Script\nconst greet = (n) => `Hello, ${n}!`;\n"
                "console.log(greet('MC68060'));\n")
    with open(os.path.join(wdir, "sample.json"), "w") as f:
        f.write('{"browser":"AmigaWeb","cpu":"MC68060","engines":["QuickJS-NG","Wasm3","Lua 5.4"],"https":true}\n')
    with open(os.path.join(wdir, "sample.xml"), "w") as f:
        f.write('<?xml version="1.0" encoding="UTF-8"?>\n'
                '<rss version="2.0"><channel><title>AmigaOS68k Feed</title>'
                '<item><title>AmigaWeb 1.0 Released</title>'
                '<description>Native MC68060 web browsing with TLS 1.3 and HTTP/2.</description></item>'
                '</channel></rss>\n')
    with open(os.path.join(wdir, "sample.svg"), "w") as f:
        f.write('<svg xmlns="http://www.w3.org/2000/svg" width="240" height="140" viewBox="0 0 240 140">\n'
                '  <rect x="4" y="4" width="232" height="132" fill="#183058" stroke="#66b3ff" stroke-width="3"/>\n'
                '  <circle cx="72" cy="70" r="36" fill="#d93b3b" stroke="#ffffff" stroke-width="3"/>\n'
                '  <polygon points="128,108 164,34 200,108" fill="#38a169" stroke="#f0fff4" stroke-width="2"/>\n'
                '  <line x1="20" y1="120" x2="220" y2="120" stroke="#f6e05e" stroke-width="3"/>\n'
                '  <path d="M24 28 L60 18 L96 28 L132 18" fill="none" stroke="#90cdf4" stroke-width="2"/>\n'
                '</svg>\n')
    # Minimal valid WOFF 1.0 header (44 bytes + 1 table dir entry)
    woff_hdr = struct.pack(">4sIIHHIHHIIIII",
                           b"wOFF", 0x00010000, 64, 1, 0, 128, 1, 0, 0, 0, 0, 0, 0)
    woff_tbl = struct.pack(">4sIIII", b"head", 64, 0, 54, 0)
    with open(os.path.join(wdir, "sample.woff"), "wb") as f:
        f.write(woff_hdr + woff_tbl)
    # Minimal valid WOFF2 header (48 bytes + 1 Base128 table entry for 'head' flag=1, orig=54)
    woff2_hdr = struct.pack(">4sIIHHIIHHIIIII",
                            b"wOF2", 0x00010000, 50, 1, 0, 128, 2, 1, 0, 0, 0, 0, 0, 0)
    with open(os.path.join(wdir, "sample.woff2"), "wb") as f:
        f.write(woff2_hdr + bytes([1, 54]))
    # Minimal valid Ogg Opus stream (OpusHead + OpusTags)
    def ogg_page(body, gran=0, seq=0, hdr_type=0):
        segs = bytes([len(body)])
        return struct.pack("<4sBBQIII B", b"OggS", 0, hdr_type, gran, 0x12345678, seq, 0, 1) + segs + body
    opus_head = b"OpusHead" + struct.pack("<BBHIhB", 1, 2, 312, 48000, 0, 0)
    vstr = b"AmigaWeb"
    c1 = b"TITLE=AmigaWeb Ogg Test"
    c2 = b"ARTIST=AmigaOS68k"
    opus_tags = (b"OpusTags" + struct.pack("<I", len(vstr)) + vstr +
                 struct.pack("<I", 2) + struct.pack("<I", len(c1)) + c1 +
                 struct.pack("<I", len(c2)) + c2)
    with open(os.path.join(wdir, "sample.ogg"), "wb") as f:
        f.write(ogg_page(opus_head, 0, 0, 2) + ogg_page(opus_tags, 48000, 1, 4))
    # Minimal valid WebM EBML header with VP9 + Opus + 320x180 pixel dimensions
    webm_bytes = (bytes([0x1A, 0x45, 0xDF, 0xA3, 0x9F, 0x42, 0x82, 0x84]) + b"webm" +
                  b"V_VP9\x00A_OPUS\x00" +
                  bytes([0xB0, 0x82]) + struct.pack(">H", 320) +
                  bytes([0xBA, 0x82]) + struct.pack(">H", 180))
    with open(os.path.join(wdir, "sample.webm"), "wb") as f:
        f.write(webm_bytes)
    # Minimal Brotli-framed uncompressed meta-block ("Hello Brotli on 68060!")
    br_payload = b"Hello Brotli on 68060!\n"
    # Pre-encoded RFC 7932 stream using host brotli if present, else valid uncompressed stub
    br_data = None
    try:
        r = subprocess.run(["brotli", "-c"], input=br_payload, capture_output=True, timeout=5)
        if r.returncode == 0 and r.stdout:
            br_data = r.stdout
    except Exception:
        pass
    if not br_data:
        # RFC 7932: WBITS=16 (bit0=0), ISLAST=0 (bit1=0), MNIBBLES=4 (bits2..3=0), MLEN-1 (bits4..19), ISUNCOMPRESSED=1 (bit20)
        m = len(br_payload) - 1
        hbits = (m << 4) | (1 << 20)
        br_data = bytes([hbits & 0xFF, (hbits >> 8) & 0xFF, (hbits >> 16) & 0xFF]) + br_payload + bytes([0x03])
    with open(os.path.join(wdir, "sample.br"), "wb") as f:
        f.write(br_data)
    # Valid WebAssembly binary exporting add(i32, i32) -> i32
    wasm_bytes = bytes([
        0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00, # magic + v1
        0x01, 0x07, 0x01, 0x60, 0x02, 0x7F, 0x7F, 0x01, 0x7F, # type (i32,i32)->i32
        0x03, 0x02, 0x01, 0x00,                         # func 0: type 0
        0x07, 0x07, 0x01, 0x03, ord('a'), ord('d'), ord('d'), 0x00, 0x00, # export "add"
        0x0A, 0x09, 0x01, 0x07, 0x00, 0x20, 0x00, 0x20, 0x01, 0x6A, 0x0B  # code: local.get 0+1; i32.add
    ])
    with open(os.path.join(wdir, "sample.wasm"), "wb") as f:
        f.write(wasm_bytes)
    # Valid MHTML archive wrapping HTML
    with open(os.path.join(wdir, "sample.mht"), "w") as f:
        f.write("MIME-Version: 1.0\r\n"
                "Content-Type: multipart/related; boundary=\"AMIGAWEB_BOUND\"\r\n\r\n"
                "--AMIGAWEB_BOUND\r\n"
                "Content-Type: text/html; charset=utf-8\r\n\r\n"
                "<html><head><title>MHTML Demo</title></head>"
                "<body><h1>AmigaWeb MHTML Archive</h1><p>Multipart web snapshot OK.</p></body></html>\r\n"
                "--AMIGAWEB_BOUND--\r\n")
    with open(os.path.join(wdir, "sample.md"), "w") as f:
        f.write("# AmigaWork Markdown Demo\n\n"
                "Welcome to **AmigaWeb 1.1** and **AmigaMarkdown** on MC68060.\n\n"
                "- Memory-optimized slab arenas\n"
                "- Shared bounded LRU image cache\n"
                "- Integrated [AmigaDrive](gdrive:///) support\n\n"
                "```c\nprintf(\"Hello AmigaOS68k!\\n\");\n```\n")
    with open(os.path.join(wdir, "sample.rtf"), "w") as f:
        f.write("{\\rtf1\\ansi{\\fonttbl\\f0 Courier;}"
                "\\f0\\fs24 AmigaOS68k Office DataType Demo\\par "
                "Rich Text Format parsed cleanly via datatypes.library v47.3.\\par}\n")
    import zipfile as _zf
    with _zf.ZipFile(os.path.join(wdir, "sample.docx"), "w", compression=_zf.ZIP_DEFLATED) as _dz:
        _dz.writestr("[Content_Types].xml",
                     '<?xml version="1.0" encoding="UTF-8"?>'
                     '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                     '<Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/></Types>')
        _dz.writestr("word/document.xml",
                     '<?xml version="1.0" encoding="UTF-8"?>'
                     '<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main">'
                     '<w:body><w:p><w:r><w:t>AmigaOS68k OOXML DOCX Sample</w:t></w:r></w:p>'
                     '<w:p><w:r><w:t>Decoded by clean-room office.datatype v47.3.</w:t></w:r></w:p>'
                     '</w:body></w:document>')
    import sqlite3 as _sq
    _sq_path = os.path.join(wdir, "sample.sqlite")
    if os.path.exists(_sq_path):
        os.remove(_sq_path)
    _con = _sq.connect(_sq_path)
    _con.execute("CREATE TABLE apps (id INTEGER PRIMARY KEY, name TEXT, lang TEXT)")
    _con.executemany("INSERT INTO apps (name, lang) VALUES (?, ?)", [
        ("AmigaWeb", "C"), ("AmigaFTP60", "C++"), ("AmiJS", "C/MuJS"), ("AmiWork", "C")
    ])
    _con.commit()
    _con.close()
    with open(os.path.join(wdir, "sample.csv"), "w") as f:
        f.write("App,Category,Language,MemoryKB\n"
                "AmigaWeb,Browser,C,1200\n"
                "AmigaWebIRC,IRC,C,180\n"
                "AmiTelnet,Telnet,C,64\n"
                "AmigaFTP60,FTP,C++,240\n"
                "AmiJS,JavaScript,C,320\n"
                "AmiWork,DevTool,C,220\n")
    with open(os.path.join(wdir, "sample.yaml"), "w") as f:
        f.write("[amigaweb]\n"
                "version: 1.1.0\n"
                "low_mem_limit_mb: 2\n"
                "image_cache_mb: 4\n"
                "js_runtime: quickjs-bounded\n"
                "schemes: [http, https, ftp, irc, telnet, github, gdrive, about]\n")
    # Aminet util/dtype v47.5 realistic sample files in SYS:Samples/AminetDT/
    adt_dir = os.path.join(sys_dir, "Samples", "AminetDT")
    os.makedirs(adt_dir, exist_ok=True)
    # 1. spectrum.scr (6912B ZX Spectrum 256x192 colorful checkerboard + attributes)
    _scr = bytearray(6912)
    for _y in range(192):
        _row_addr = ((_y & 0xC0) << 5) | ((_y & 0x07) << 8) | ((_y & 0x38) << 2)
        for _cx in range(32):
            _scr[_row_addr + _cx] = 0xAA if ((_y // 8 + _cx) & 1) else 0x55
    for _cy in range(24):
        for _cx in range(32):
            _ink = ((_cx + _cy) % 6) + 1
            _scr[6144 + _cy * 32 + _cx] = 0x40 | _ink
    with open(os.path.join(adt_dir, "spectrum.scr"), "wb") as f:
        f.write(_scr)
    # 2. drawing.dxf (AutoCAD DXF schematic)
    with open(os.path.join(adt_dir, "drawing.dxf"), "w") as f:
        f.write("0\nSECTION\n2\nENTITIES\n"
                "0\nLINE\n62\n4\n10\n20\n20\n20\n11\n300\n21\n20\n"
                "0\nLINE\n62\n4\n10\n300\n20\n20\n11\n300\n21\n220\n"
                "0\nLINE\n62\n4\n10\n300\n20\n220\n11\n20\n21\n220\n"
                "0\nLINE\n62\n4\n10\n20\n20\n220\n11\n20\n21\n20\n"
                "0\nCIRCLE\n62\n2\n10\n160\n20\n120\n40\n65\n"
                "0\nLINE\n62\n1\n10\n60\n20\n60\n11\n260\n21\n180\n"
                "0\nENDSEC\n0\nEOF\n")
    # 3. teletext.vtx (40x24 Viewdata / Teletext page with mosaic & color codes)
    _vtx = bytearray(b" " * (40 * 24))
    def _vrow(_r, _s):
        _b = _s.encode("latin1")[:40]
        _vtx[_r * 40:_r * 40 + len(_b)] = _b
    _vrow(0, "\x03 P100  AMIGAOS68K TELETEXT  29 DEC 2026")
    _vrow(2, "\x06\x1D\x04 AMINET DATATYPES v47.5 - 171 TYPES! ")
    _vrow(4, "\x13" + "\x7F" * 38)
    _vrow(6, "\x07 ALL 273 AMINET UTIL/DTYPE FORMATS")
    _vrow(8, "\x02 + IFF: FAXX DEEP RGFX RGB8 YUVN PBM")
    _vrow(10, "\x05 + GFX: PSD DDS SGI SUN QRT WBMP SCR")
    _vrow(12, "\x06 + SND: QOA WV AMR AAC AUD SMP TX16W")
    _vrow(14, "\x03 + ANM: CDXL FILM MNG/JNG DFA")
    _vrow(16, "\x01 + SYS: BINARY DIR LZX CTLG TTF DXF")
    _vrow(18, "\x14" + "\x7F" * 38)
    _vrow(21, "\x02 FAST  \x03 INDEX  \x06 NEXT  \x01 HELP")
    with open(os.path.join(adt_dir, "teletext.vtx"), "wb") as f:
        f.write(_vtx)
    # 4. deep_art.deep (IFF DEEP 64x48 RGB gradient)
    _dw, _dh = 64, 48
    _dbod = bytearray()
    for _y in range(_dh):
        for _x in range(_dw):
            _dbod.extend([_x * 4, _y * 5, 255 - _x * 3])
    _dgbl = struct.pack(">HHHH", _dw, _dh, 0, 1)
    _dpel = struct.pack(">I", 3)
    _deep_sz = 4 + (8 + len(_dgbl)) + (8 + len(_dpel)) + (8 + len(_dbod))
    with open(os.path.join(adt_dir, "deep_art.deep"), "wb") as f:
        f.write(b"FORM" + struct.pack(">I", _deep_sz) + b"DEEP" +
                b"DGBL" + struct.pack(">I", len(_dgbl)) + _dgbl +
                b"DPEL" + struct.pack(">I", len(_dpel)) + _dpel +
                b"DBOD" + struct.pack(">I", len(_dbod)) + _dbod)
    # 5. photo.psd (8BPS 64x48 RGB)
    _pr, _pg, _pb = bytearray(), bytearray(), bytearray()
    for _y in range(48):
        for _x in range(64):
            _pr.append((_x * 4) & 255)
            _pg.append((_y * 5) & 255)
            _pb.append(180)
    with open(os.path.join(adt_dir, "photo.psd"), "wb") as f:
        f.write(b"8BPS" + struct.pack(">H6sHIIHH", 1, b"\x00" * 6, 3, 48, 64, 8, 3) +
                struct.pack(">IIIH", 0, 0, 0, 0) + _pr + _pg + _pb)
    # 6. texture.dds (DXT1 16x16 compressed texture)
    _dds_hdr = bytearray(128)
    _dds_hdr[0:4] = b"DDS "
    struct.pack_into("<III", _dds_hdr, 4, 124, 0x1007, 16)
    struct.pack_into("<I", _dds_hdr, 16, 16)
    struct.pack_into("<II", _dds_hdr, 76, 32, 0x04)
    _dds_hdr[84:88] = b"DXT1"
    _dxt_blocks = bytearray()
    for _by in range(4):
        for _bx in range(4):
            _c0 = 0xF800 if ((_bx + _by) & 1) else 0x07E0
            _c1 = 0x001F
            _dxt_blocks += struct.pack("<HHI", _c0, _c1, 0x55AA55AA)
    with open(os.path.join(adt_dir, "texture.dds"), "wb") as f:
        f.write(_dds_hdr + _dxt_blocks)
    # 7. tone.qoa (spec-valid QOA audio file, 1 ch 11025Hz 40 samples)
    _qoa_hdr = b"qoaf" + struct.pack(">I", 40)
    _qoa_fh = struct.pack(">BBBBHH", 1, 0, 0x2B, 0x11, 40, 8 + 16 + 16)
    _qoa_lms = struct.pack(">8h", 0, 0, 0, 0, 0, 0, -8192, 16384)
    _qoa_sl = struct.pack(">Q", (6 << 60) | 0x0123456789ABCDE) * 2
    with open(os.path.join(adt_dir, "tone.qoa"), "wb") as f:
        f.write(_qoa_hdr + _qoa_fh + _qoa_lms + _qoa_sl)
    # 8. clip.cdxl (2-frame Commodore CDXL video + 8-bit PCM audio)
    _cdxl = bytearray()
    for _fr in range(2):
        _cw, _ch, _cp = 32, 24, 2
        _bpr = ((_cw + 15) >> 4) << 1
        _cm = struct.pack(">HHHH", 0x000, 0xF44, 0x4F4, 0x44F)
        _vid = bytes([0xAA if _fr == 0 else 0x55]) * (_bpr * _ch * _cp)
        _au = bytes([(i * 11) & 255 for i in range(64)])
        _csz = 32 + len(_cm) + len(_vid) + len(_au)
        _pan = struct.pack(">BBIII", 0, 0, _csz, 0, _fr) + struct.pack(">HHHHH", _cw, _ch, _cp, len(_cm), len(_au)) + b"\x00" * 8
        _cdxl += _pan + _cm + _vid + _au
    with open(os.path.join(adt_dir, "clip.cdxl"), "wb") as f:
        f.write(_cdxl)
    # 9. pack.lzx (Amiga LZX archive with 1 stored member)
    _lzx_pay = b"Hello from Amiga LZX Archive v47.5!\n"
    _lzx_nm = b"readme.txt"
    _lzx_eh = bytearray(31)
    struct.pack_into("<II", _lzx_eh, 2, len(_lzx_pay), len(_lzx_pay))
    _lzx_eh[11] = 0
    _lzx_eh[14] = len(_lzx_nm)
    with open(os.path.join(adt_dir, "pack.lzx"), "wb") as f:
        f.write(b"LZX\x00" + b"\x00" * 6 + _lzx_eh + _lzx_nm + _lzx_pay)
    # 10. app.catalog (IFF CTLG locale catalog)
    _lang = b"english\x00"
    _s1 = b"Welcome to AmigaOS68k"
    _s1_pad = _s1 + b"\x00" * ((4 - (len(_s1) & 3)) & 3)
    _strs = struct.pack(">II", 1, len(_s1)) + _s1_pad
    _ctlg_sz = 4 + 8 + len(_lang) + 8 + len(_strs)
    with open(os.path.join(adt_dir, "app.catalog"), "wb") as f:
        f.write(b"FORM" + struct.pack(">I", _ctlg_sz) + b"CTLG" +
                b"LANG" + struct.pack(">I", len(_lang)) + _lang +
                b"STRS" + struct.pack(">I", len(_strs)) + _strs)
    # 11. dump.rom (Binary hex viewer sample)
    with open(os.path.join(adt_dir, "dump.rom"), "wb") as f:
        f.write(b"\x00\x2F\x00\x00\x00\xF8\x00\x40AMIGA68060-ROM\x00\xDE\xAD\xBE\xEF" * 4)
    _pdf_stream = b"BT /F1 12 Tf 72 720 Td (AmigaOS68k AmigaPDF clean-room sample!) Tj ET\n"
    _pdf_objs = [
        b"1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n",
        b"2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n",
        b"3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>\nendobj\n",
        b"4 0 obj\n<< /Length " + str(len(_pdf_stream)).encode("ascii") + b" >>\nstream\n" + _pdf_stream + b"endstream\nendobj\n",
        b"5 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n",
        b"6 0 obj\n<< /Title (AmigaOS68k AmigaPDF Demo) >>\nendobj\n",
    ]
    _pdf_buf = bytearray(b"%PDF-1.4\n")
    _pdf_offs = [0]
    for _obj in _pdf_objs:
        _pdf_offs.append(len(_pdf_buf))
        _pdf_buf.extend(_obj)
    _xref_pos = len(_pdf_buf)
    _pdf_buf.extend(f"xref\n0 {len(_pdf_offs)}\n0000000000 65535 f \n".encode("ascii"))
    for _off in _pdf_offs[1:]:
        _pdf_buf.extend(f"{_off:010d} 00000 n \n".encode("ascii"))
    _pdf_buf.extend(
        f"trailer\n<< /Size {len(_pdf_offs)} /Root 1 0 R /Info 6 0 R >>\nstartxref\n{_xref_pos}\n%%EOF\n".encode("ascii")
    )
    with open(os.path.join(wdir, "sample.pdf"), "wb") as f:
        f.write(_pdf_buf)
    for wf in list(os.listdir(wdir)):
        if ".info.info" in wf:
            os.remove(os.path.join(wdir, wf))
    for wf in sorted(os.listdir(wdir)):
        if wf.endswith(".info"):
            continue
        with open(os.path.join(wdir, wf + ".info"), "wb") as f:
            f.write(build_info_bytes(4, (45, 130, 195), default_tool="SYS:Utilities/MultiView"))

    # 6b. Cross-Platform DataTypes v47.4 sample media (Amiga, Atari, Mac, Commodore, DOS, Windows, Linux)
    cpdir = os.path.join(sys_dir, "Samples", "CrossPlatform")
    # 1. Amiga ACBM (64x64 4-plane colorful stripes)
    _acbm_bmhd = struct.pack(">HHhhBBBBHBBHH", 64, 64, 0, 0, 4, 0, 0, 0, 0, 1, 1, 64, 64)
    _acbm_cmap = bytearray()
    for _i in range(16):
        _acbm_cmap.extend(((_i * 17) & 255, ((15 - _i) * 17) & 255, ((_i * 37) & 255)))
    _acbm_abit = bytearray(4 * 64 * 8)
    for _y in range(64):
        for _bx in range(8):
            _v = ((_y // 4 + _bx) % 16)
            for _pl in range(4):
                _bit = 0xFF if ((_v >> _pl) & 1) else 0x00
                _acbm_abit[_pl * 64 * 8 + _y * 8 + _bx] = _bit
    def _iff_chunk(cid, payload):
        pad = b"\x00" if (len(payload) & 1) else b""
        return cid + struct.pack(">I", len(payload)) + payload + pad
    _acbm_body = b"ACBM" + _iff_chunk(b"BMHD", _acbm_bmhd) + _iff_chunk(b"CMAP", bytes(_acbm_cmap)) + _iff_chunk(b"ABIT", bytes(_acbm_abit))
    with open(os.path.join(cpdir, "amiga_pic.acbm"), "wb") as f:
        f.write(b"FORM" + struct.pack(">I", len(_acbm_body)) + _acbm_body)

    # 2. Amiga ProTracker MOD
    _mod = bytearray(1084 + 1024 + 64)
    _mod[0:13] = b"AMIGA68K CHIP"
    _mod[20:26] = b"LEAD01"
    _mod[42:44] = struct.pack(">H", 32)
    _mod[45] = 64
    _mod[950] = 1
    _mod[951] = 127
    _mod[1080:1084] = b"M.K."
    for _i in range(64):
        _mod[1084 + 1024 + _i] = ((_i * 8) & 0xFF)
    with open(os.path.join(cpdir, "amiga_chip.mod"), "wb") as f:
        f.write(_mod)

    # 3. Atari ST DEGAS PI1 (320x200 16-color)
    _pi1 = bytearray(32034)
    _pi1[0:2] = struct.pack(">H", 0)
    _st_pal = [0x000,0x700,0x070,0x770,0x007,0x707,0x077,0x777,0x333,0x733,0x373,0x773,0x337,0x737,0x377,0x555]
    for _i, _c in enumerate(_st_pal):
        _pi1[2 + _i * 2:4 + _i * 2] = struct.pack(">H", _c)
    for _y in range(200):
        for _w in range(20):
            _ci = (_y // 16 + _w) % 16
            _off = 34 + _y * 160 + _w * 8
            for _pl in range(4):
                _pi1[_off + _pl * 2:_off + _pl * 2 + 2] = struct.pack(">H", 0xFFFF if ((_ci >> _pl) & 1) else 0x0000)
    with open(os.path.join(cpdir, "atari_gem.pi1"), "wb") as f:
        f.write(_pi1)

    # 4. Atari ST YM5! Chiptune
    _ym = bytearray(b"YM5!LeOnArD!")
    _ym.extend(struct.pack(">IIHIIIH", 4, 0, 0, 2000000, 50, 0, 0))
    _ym.extend(b"\x00" * (4 * 16))
    _ym.extend(b"Atari ST Demo\x00AmigaOS68k\x00YM5\x00End!")
    with open(os.path.join(cpdir, "atari_tune.ym"), "wb") as f:
        f.write(_ym)

    # 5. Apple Mac PICT v2 (512B leader + header + FillRect + EndPic)
    _pict = bytearray(512)
    _pict.extend(struct.pack(">HHHHH", 0, 0, 0, 64, 64))
    _pict.extend(struct.pack(">HH", 0x0011, 0x02FF))
    _pict.extend(struct.pack(">H", 0x0031) + struct.pack(">HHHH", 4, 4, 60, 60))
    _pict.extend(struct.pack(">H", 0x00FF))
    with open(os.path.join(cpdir, "mac_logo.pict"), "wb") as f:
        f.write(_pict)

    # 6. Apple Mac ICNS (embedding a compact PNG)
    _icns_png = io.BytesIO()
    make_boing_frame(32, 32, 0).save(_icns_png, "PNG")
    _ipb = _icns_png.getvalue()
    _ic_chunk = b"icp5" + struct.pack(">I", 8 + len(_ipb)) + _ipb
    with open(os.path.join(cpdir, "mac_icon.icns"), "wb") as f:
        f.write(b"icns" + struct.pack(">I", 8 + len(_ic_chunk)) + _ic_chunk)

    # 7. Commodore 64 Koala Painter (.koa, 10003 bytes)
    _koa = bytearray(10003)
    _koa[0:2] = b"\x00\x60"
    for _i in range(8000):
        _koa[2 + _i] = 0xAA if ((_i // 8) % 2 == 0) else 0x55
    for _i in range(1000):
        _koa[8002 + _i] = (((_i % 40) % 15 + 1) << 4) | ((_i // 40) % 15 + 1)
        _koa[9002 + _i] = ((_i % 15) + 1)
    _koa[10002] = 6
    with open(os.path.join(cpdir, "c64_art.koa"), "wb") as f:
        f.write(_koa)

    # 8. Commodore 1541 D64 Disk Image (174848 bytes, with HELLO PRG)
    _d64 = bytearray(174848)
    def _d64_off(t, s):
        sec = sum((21 if k <= 17 else 19 if k <= 24 else 18 if k <= 30 else 17) for k in range(1, t))
        return (sec + s) * 256
    _bam = _d64_off(18, 0)
    _d64[_bam:_bam + 4] = bytes([18, 1, 0x41, 0])
    _dname = b"AMIGA68K C64 DISK\xa0\xa0"[:16]
    _d64[_bam + 0x90:_bam + 0xA0] = _dname
    _dir = _d64_off(18, 1)
    _d64[_dir:_dir + 2] = bytes([0, 0xFF])
    _d64[_dir + 2:_dir + 5] = bytes([0x82, 1, 0]) # PRG at T1/S0
    _fn = b"HELLO" + b"\xa0" * 11
    _d64[_dir + 5:_dir + 21] = _fn
    _d64[_dir + 30:_dir + 32] = struct.pack("<H", 1)
    _fsec = _d64_off(1, 0)
    _prg = b"\x01\x08HELLO FROM C64 D64!\x00"
    _d64[_fsec:_fsec + 2] = bytes([0, 2 + len(_prg) - 1])
    _d64[_fsec + 2:_fsec + 2 + len(_prg)] = _prg
    with open(os.path.join(cpdir, "c64_disk.d64"), "wb") as f:
        f.write(_d64)

    # 9. Commodore 64 PSID Music (.sid)
    _sid = bytearray(0x7C + 16)
    _sid[0:4] = b"PSID"
    _sid[4:16] = struct.pack(">HHHHHH", 2, 0x7C, 0x1000, 0x1000, 0x1003, 1)
    _sid[16:18] = struct.pack(">H", 1)
    _sid[0x16:0x16 + 10] = b"C64 ANTHEM"
    _sid[0x36:0x36 + 10] = b"AMIGAOS68K"
    _sid[0x7C] = 0x60 # RTS
    with open(os.path.join(cpdir, "c64_tune.sid"), "wb") as f:
        f.write(_sid)

    # 10. MS-DOS ZSoft PCX (128x64, 8bpp VGA RLE)
    _pcx = bytearray(128)
    _pcx[0:4] = bytes([0x0A, 5, 1, 8])
    _pcx[4:12] = struct.pack("<HHHH", 0, 0, 127, 63)
    _pcx[12:16] = struct.pack("<HH", 72, 72)
    _pcx[65] = 1
    _pcx[66:68] = struct.pack("<H", 128)
    for _y in range(64):
        for _x in range(0, 128, 32):
            _col = ((_y // 8 + _x // 32) * 16) & 0xFF
            _pcx.extend(bytes([0xC0 | 32, _col]))
    _pcx.append(0x0C)
    for _i in range(256):
        _pcx.extend(bytes([_i, (255 - _i), ((_i * 3) & 0xFF)]))
    with open(os.path.join(cpdir, "dos_art.pcx"), "wb") as f:
        f.write(_pcx)

    # 11. MS-DOS ANSI Art (.ans + SAUCE00)
    _ans = bytearray(b"\x1b[1;36m\xdb\xdb\xdb\xdb\x1b[1;33m AMIGAOS68K ANSI \x1b[1;35m\xb2\xb1\xb0\x1b[0m\r\n")
    _ans.append(0x1A)
    _sauce = bytearray(128)
    _sauce[0:7] = b"SAUCE00"
    _sauce[7:21] = b"DOS ANSI Demo "
    _sauce[42:52] = b"AmigaOS68k"
    _sauce[62:70] = b"RetroGrp"
    _ans.extend(_sauce)
    with open(os.path.join(cpdir, "dos_banner.ans"), "wb") as f:
        f.write(_ans)

    # 12. MS Windows TIFF (32x32 24bpp RGB LE)
    _tif_px = bytearray()
    for _y in range(32):
        for _x in range(32):
            _tif_px.extend(bytes([(_x * 8) & 255, (_y * 8) & 255, 160]))
    _tif = bytearray(b"II" + struct.pack("<HI", 42, 8))
    _tif.extend(struct.pack("<H", 7))
    _strip_off = 8 + 2 + 7 * 12 + 4
    _bps_off = _strip_off + len(_tif_px)
    _tif.extend(struct.pack("<HHII", 256, 4, 1, 32))
    _tif.extend(struct.pack("<HHII", 257, 4, 1, 32))
    _tif.extend(struct.pack("<HHII", 258, 3, 3, _bps_off))
    _tif.extend(struct.pack("<HHII", 259, 3, 1, 1))
    _tif.extend(struct.pack("<HHII", 262, 3, 1, 2))
    _tif.extend(struct.pack("<HHII", 273, 4, 1, _strip_off))
    _tif.extend(struct.pack("<HHII", 277, 3, 1, 3))
    _tif.extend(struct.pack("<I", 0))
    _tif.extend(_tif_px)
    _tif.extend(struct.pack("<HHH", 8, 8, 8))
    with open(os.path.join(cpdir, "win_photo.tif"), "wb") as f:
        f.write(_tif)

    # 13. MS Windows Shell Link (.lnk)
    _lnk = bytearray(76)
    _lnk[0:4] = struct.pack("<I", 0x0000004C)
    _lnk[20:24] = struct.pack("<I", 0x00000081)
    _lnk[52:56] = struct.pack("<I", 12345)
    with open(os.path.join(cpdir, "win_doc.lnk"), "wb") as f:
        f.write(_lnk)

    # 14. Linux X11 XPM (16x16 color diamond)
    _xpm = (
        '/* XPM */\nstatic char *icon_xpm[] = {\n"16 16 3 1",\n'
        '". c #102040",\n"# c #FFAA00",\n"o c #FFFFFF",\n'
    )
    for _y in range(16):
        _row = ""
        for _x in range(16):
            _d = abs(_x - 7) + abs(_y - 7)
            _row += "o" if _d <= 2 else ("#" if _d <= 5 else ".")
        _xpm += f'"{_row}"' + (",\n" if _y < 15 else "\n};\n")
    with open(os.path.join(cpdir, "linux_icon.xpm"), "w") as f:
        f.write(_xpm)

    # 15. Linux Debian .deb Package (ar archive)
    def _ar_entry(nm, data):
        hdr = f"{nm:<16}{'0':<12}{'0':<6}{'0':<6}{'100644':<8}{len(data):<10}`\n".encode("ascii")
        return hdr + data + (b"\n" if (len(data) & 1) else b"")
    with open(os.path.join(cpdir, "linux_pkg.deb"), "wb") as f:
        f.write(b"!<arch>\n" + _ar_entry("debian-binary", b"2.0\n") + _ar_entry("control.tar", b"Package: amigaos68k-demo\n"))

    for _cf in sorted(os.listdir(cpdir)):
        if _cf.endswith(".info"):
            continue
        with open(os.path.join(cpdir, _cf + ".info"), "wb") as f:
            f.write(build_info_bytes(4, (120, 145, 200), default_tool="SYS:Utilities/MultiView"))

    # 7. Authentic .info Icons for Disk, ALL Canonical Drawers, System, Utilities, Tools, Commodities, Prefs, WBStartup & Samples
    with open(os.path.join(sys_dir, "Disk.info"), "wb") as f: f.write(build_info_bytes(1, (46,105,181), drawer_pos=(90, 60, 560, 360)))
    drawer_defs = [
        ("System", (60,110,175)), ("Utilities", (60,145,110)), ("Tools", (185,115,45)),
        ("Development", (55,105,195)),
        ("Tools/Commodities", (155,75,160)), ("Prefs", (185,65,65)), ("Prefs/Presets", (175,90,90)),
        ("Prefs/Presets/Backdrops", (140,100,175)), ("Prefs/Presets/Pointers", (220,90,70)),
        ("Prefs/Presets/Sounds", (65,165,90)), ("Prefs/Presets/Palettes", (215,130,50)),
        ("Prefs/Presets/IconSets", (75,145,220)),
        ("Prefs/Env-Archive/Sys", (165,85,120)),
        ("Fonts", (110,110,190)), ("Fonts/_Bullet", (130,115,195)),
        ("Fonts/_TrueType", (120,125,205)), ("Fonts/_OpenType", (105,130,210)),
        ("Samples", (60,150,170)), ("Samples/Web", (45,130,195)), ("Samples/CrossPlatform", (120,145,200)), ("Downloads", (45,125,215)), ("Trashcan", (130,130,135)),
        ("WBStartup", (80,160,120)), ("Devs", (95,120,165)), ("Devs/Monitors", (60,120,195)),
        ("Devs/DOSDrivers", (105,130,165)), ("Devs/Keymaps", (130,100,175)), ("Devs/Printers", (135,145,160)),
        ("Devs/AHI", (65,165,135)), ("Devs/AudioModes", (75,155,120)), ("Devs/MIDI", (65,165,115)), ("Devs/Scanners", (90,145,195)), ("Libs/Picasso96", (55,115,205)),
        ("Devs/DataTypes", (100,140,200)), ("Storage", (115,125,135)), ("Storage/Monitors", (85,115,160)),
        ("Storage/DOSDrivers", (110,125,150)), ("Storage/Keymaps", (125,100,155)), ("Storage/Printers", (130,135,145)),
        ("Storage/DataTypes", (100,140,200)),
        ("Locale", (60,145,100)), ("Locale/Catalogs", (70,155,105)), ("Locale/Countries", (75,150,115)),
        ("Locale/Languages", (80,145,120)), ("Locale/Help", (210,165,50)), ("Locale/Help/english", (210,165,50)),
        ("Classes", (125,95,150)), ("Classes/DataTypes", (100,140,200)), ("Classes/Gadgets", (135,105,165)),
        ("Classes/Images", (150,115,175)), ("Expansion", (115,115,125)), ("Modules", (125,140,160)),
        ("C", (75,110,150)), ("S", (130,120,80)), ("L", (90,110,140)), ("L/FileSystem_Trans", (95,120,145)),
        ("Libs", (100,105,165)), ("Rexxc", (145,95,155)),
        ("NDK", (200,160,50)), ("MUI", (105,75,180)), ("MUI/Libs", (100,105,165)),
        ("MUI/Libs/mui", (120,85,185)), ("MUI/Demos", (75,145,195)), ("MUI/Docs", (205,165,65)),
        ("Documentation", (45,110,175)), ("Documentation/PDF", (190,55,55)),
        ("Demos", (215,65,65)),
        ("Apps", (55,130,210)),
        ("Apps/AiWriter", (55,115,195)),
        ("Apps/AiProText", (60,150,215)),
        ("Apps/AiSheet", (50,145,85)),
        ("Apps/AiPage", (155,85,175)),
        ("Apps/AmiGimp", (205,120,55)),
        ("Development/AmigaBasic", (60,155,115)),
        ("Development/Ai-Basic", (45,140,165)),
    ]
    for d, col in drawer_defs:
        wt = 5 if d == "Trashcan" else 2
        info_p = os.path.join(sys_dir, f"{d}.info")
        os.makedirs(os.path.dirname(info_p), exist_ok=True)
        with open(info_p, "wb") as f:
            f.write(build_info_bytes(wt, col, drawer_pos=(110, 80, 520, 320)))

    apps = {
        "System": [
            ("Shell",(43,76,126)), ("CLI",(43,76,126)), ("Format",(180,80,40)), ("HDToolBox",(110,110,120)),
            ("FixFonts",(180,140,40)), ("Intellifont",(200,150,40)), ("RexxMast",(80,130,180)),
            ("DiskCopy",(160,100,60)), ("NoFastMem",(130,90,90)), ("FastMemFirst",(80,155,110)),
            ("DiskDoctor",(195,95,55)), ("Find",(70,140,170)), ("Help",(70,160,120)), ("HDInstall",(165,95,60)),
        ],
        "Utilities": [
            ("MultiView",(200,65,65)), ("Clock",(70,130,200)), ("More",(120,140,160)),
            ("Say",(90,170,90)), ("AmigaGuide",(210,160,50)), ("UnArc",(175,115,50)), ("Installer",(65,145,185)),
        ],
        "Development": [
            ("AiXDev",(45,95,195)), ("AiXAsm",(65,90,210)), ("BP7IDE",(20,50,175)),
            ("PyIDE",(55,115,175)), ("RustIDE",(206,86,42)),
        ],
        "Tools": [
            ("Calculator",(68,170,85)), ("IconEdit",(200,100,60)), ("TextEdit",(70,120,190)),
            ("MEmacs",(70,120,190)), ("EditPad",(80,130,185)), ("Colors",(210,95,85)),
            ("ShowConfig",(120,120,140)), ("KeyShow",(140,100,180)), ("FontViewer",(220,170,40)),
            ("HDBackup",(145,115,65)), ("DiskImage",(55,130,195)),
            ("PrintFiles",(150,150,155)), ("PrintPreview",(110,145,195)), ("Scanner",(90,145,195)), ("AmigaWeb",(35,120,210)), ("CMD",(150,150,155)),
            ("AmigaWebIRC",(40,145,195)), ("AmiTelnet",(55,105,155)), ("AmigaFTP60",(65,155,115)), ("AmiJS",(205,165,45)),
            ("AmiWork",(95,125,185)), ("AmigaMarkdown",(70,135,175)), ("AmigaJSON",(175,125,55)), ("AmigaPDF",(185,60,60)),
            ("SysSpeed",(52,185,125)), ("KModCtl",(115,135,165)), ("AminetSearch",(45,155,205)), ("AiXHelp",(55,145,195)),
            ("GraphicDump",(150,150,155)), ("InitPrinter",(150,150,155)), ("PrepCard",(150,150,155)), ("Lacer",(150,150,155)),
            ("Aerion",(66,133,244)), ("ClipManager",(55,165,225)),
        ],
        "Tools/Commodities": [
            ("Exchange",(150,70,170)), ("AutoPoint",(90,140,190)), ("ClickToFront",(90,140,190)),
            ("Blanker",(50,60,120)), ("MouseBlanker",(80,90,120)), ("NoCapsLock",(180,90,80)),
            ("FKey",(200,140,40)), ("CrossDOS",(70,150,110)), ("DefIcons",(145,120,190)),
            ("IHelp",(65,140,210)),
            ("EdgeSnap",(75,150,195)), ("WinSwitcher",(105,125,205)), ("ClipHistory",(175,130,65)),
            ("ToolsMenu",(135,105,185)), ("TitleClock",(70,155,145)), ("MouseAccel",(180,105,90)),
            ("MailtoHandler",(66,133,244)),
        ],
        "Prefs": [
            ("Font",(215,170,40)), ("Palette",(220,90,70)), ("ScreenMode",(60,120,190)), ("Picasso96Mode",(55,115,205)), ("Overscan",(110,120,160)),
            ("WBPattern",(80,155,145)), ("Pointer",(230,90,60)), ("Time",(70,130,200)), ("Input",(130,130,140)),
            ("Locale",(60,145,100)), ("IControl",(110,120,160)), ("Printer",(150,150,155)), ("PrinterGfx",(130,140,170)),
            ("PrinterPS",(120,130,165)), ("Sound",(70,170,90)), ("AHI",(65,165,135)), ("MIDI",(65,165,115)), ("Scanner",(90,145,195)), ("Downloads",(45,125,215)), ("GDrive",(55,145,225)), ("MUI",(105,75,180)), ("Memory",(60,150,155)), ("Serial",(130,130,140)), ("ASL",(90,135,175)),
            ("DefIcons",(145,120,190)), ("Workbench",(65,125,180)), ("ReAction",(165,100,175)), ("Themes",(95,125,210)), ("IconSets",(75,145,220)), ("WBMenuPrefs",(185,95,165)),
            ("Mesa3D",(60,155,215)), ("X11Wayland",(70,130,195)), ("Internet",(40,145,230)), ("Clipboard",(55,165,225)),
        ],
        "MUI": [
            ("MUI",(105,75,180)), ("PSI",(85,125,195)),
        ],
        "Demos": [
            ("BoingBall",(220,45,45)), ("BobsDemo",(55,165,225)), ("PascalSprites",(85,190,95)),
        ],
    }
    app_tooltypes = {
        ("System", "Shell"): ["WINDOW=CON:0/20/640/240/AmI x64 Shell/CLOSE/AUTO", "FROM=S:Shell-Startup"],
        ("Utilities", "Clock"): ["DIGITAL=NO", "SECONDS=YES"],
        ("Utilities", "MultiView"): ["WINDOW=YES", "CLIPUNIT=0"],
        ("Utilities", "More"): ["WINDOW=YES"],
        ("Utilities", "AmigaGuide"): ["PUBSCREEN=Workbench"],
        ("Tools/Commodities", "IHelp"): ["CX_POPUP=YES", "CX_POPKEY=ctrl alt h", "CX_PRIORITY=0"],
        ("Tools/Commodities", "Blanker"): ["CX_POPUP=NO", "CX_POPKEY=ctrl alt b", "CX_PRIORITY=0"],
        ("Tools/Commodities", "FKey"): ["CX_POPUP=NO", "CX_POPKEY=ctrl alt f", "CX_PRIORITY=0"],
        ("Tools/Commodities", "EdgeSnap"): ["CX_POPUP=NO", "CX_POPKEY=ctrl alt s", "CX_PRIORITY=2"],
        ("Tools/Commodities", "WinSwitcher"): ["CX_POPUP=NO", "CX_POPKEY=lalt tab", "CX_PRIORITY=2"],
        ("Tools/Commodities", "ClipHistory"): ["CX_POPUP=NO", "CX_POPKEY=ctrl alt v", "CX_PRIORITY=1"],
        ("Tools/Commodities", "ToolsMenu"): ["CX_POPUP=NO", "CX_POPKEY=ctrl alt t", "CX_PRIORITY=1"],
        ("Tools/Commodities", "TitleClock"): ["CX_POPUP=NO", "CX_PRIORITY=0"],
        ("Tools/Commodities", "MouseAccel"): ["CX_POPUP=NO", "CX_PRIORITY=0"],
        ("Tools/Commodities", "MailtoHandler"): ["CX_POPUP=NO", "CX_POPKEY=ctrl alt e", "CX_PRIORITY=1"],
    }
    for sub, items in apps.items():
        os.makedirs(os.path.join(sys_dir, sub), exist_ok=True)
        for nm, col in items:
            p = os.path.join(sys_dir, sub, nm)
            if sub == "Prefs" and nm == "Scanner": wbapp = "ScannerPrefs"
            elif sub == "Prefs" and nm == "Downloads": wbapp = "DownloadsPrefs"
            elif sub == "Prefs" and nm == "GDrive": wbapp = "GDrivePrefs"
            elif sub == "Prefs" and nm == "Clipboard": wbapp = "ClipboardPrefs"
            elif nm == "MUI": wbapp = "MUIPrefs"
            elif sub == "Prefs" and nm == "Memory": wbapp = "MemPrefs"
            else: wbapp = nm
            with open(p, "w") as f: f.write(f"WBAPP={wbapp}\n")
            with open(p + ".info", "wb") as f:
                f.write(build_info_bytes(3, col, tooltypes=app_tooltypes.get((sub, nm))))
    os.makedirs(os.path.join(sys_dir, "MUI", "Demos"), exist_ok=True)
    with open(os.path.join(sys_dir, "MUI", "Demos", "MUIShowcase.info"), "wb") as f:
        f.write(build_info_bytes(3, (75, 145, 195)))
    os.makedirs(os.path.join(sys_dir, "Tools"), exist_ok=True)
    with open(os.path.join(sys_dir, "Tools", "ReActionDemo.info"), "wb") as f:
        f.write(build_info_bytes(3, (110, 130, 200)))

    # Google Drive System Disk Connector (DEVS:DOSDrivers/GDRIVE, C:MountGDrive, ENVARC:GDrive/config.ini)
    dd_gd = os.path.join(sys_dir, "Devs", "DOSDrivers", "GDRIVE")
    with open(dd_gd, "w") as f:
        f.write(
            "/* Google Drive System Disk MountList (GDRIVE: / GD0: / /mnt/gdrive) */\n"
            "Handler    = L:GDrive-Handler\n"
            "Device     = gdrive.device\n"
            "Unit       = 0\n"
            "FileSystem = GDRIVE\n"
            "Config     = ENVARC:GDrive/config.ini\n"
            "Buffers    = 64\n"
            "Mount      = 1\n"
        )
    with open(dd_gd + ".info", "wb") as f:
        f.write(build_info_bytes(1, (66, 133, 244), tooltypes=["ACTIVATE=1"]))
    mgd = os.path.join(sys_dir, "C", "MountGDrive")
    with open(mgd, "w") as f:
        f.write("#!AMIGACMD MountGDrive\n$VER: MountGDrive 47.1 (25.12.2026) AmigaOS68k Clean-Room\n")
    os.chmod(mgd, 0o755)
    gd_env = os.path.join(sys_dir, "Prefs", "Env-Archive", "GDrive")
    os.makedirs(gd_env, exist_ok=True)
    with open(os.path.join(gd_env, "config.ini"), "w") as f:
        f.write(
            "[gdrive]\n"
            "api_base=https://www.googleapis.com/drive/v3\n"
            "upload_base=https://www.googleapis.com/upload/drive/v3\n"
            "token_url=https://oauth2.googleapis.com/token\n"
            "device_url=https://oauth2.googleapis.com/device/code\n"
            "client_id=\n"
            "client_secret=\n"
            "refresh_token=\n"
            "label=GoogleDrive\n"
            "cacert=/etc/ssl/certs/ca-certificates.crt\n"
            "auto_sync=1\n"
            "insecure=0\n"
        )

    # Populate WBStartup commodities with authentic DONOTWAIT / STARTPRI / CX_POPUP ToolTypes
    wbstartup_items = [
        ("ClickToFront", (90,140,190), 0),
        ("AutoPoint",    (90,140,190), -1),
        ("Blanker",      (50,60,120),  -2),
        ("MouseBlanker", (80,90,120),  -3),
        ("NoCapsLock",   (180,90,80),  -4),
        ("FKey",         (200,140,40), -5),
        ("CrossDOS",     (70,150,110), -6),
        ("DefIcons",     (145,120,190),-7),
        ("IHelp",        (65,140,210), -8),
        ("EdgeSnap",     (75,150,195), -9),
        ("WinSwitcher",  (105,125,205),-10),
        ("ClipHistory",  (175,130,65), -11),
        ("ToolsMenu",    (135,105,185),-12),
        ("TitleClock",   (70,155,145), -13),
        ("MouseAccel",   (180,105,90), -14),
        ("MailtoHandler",(66,133,244), -15),
        ("AmiDock",      (56,140,220), -10),
    ]
    # MAILTO: DOSDriver mountlist entry
    dd_mt = os.path.join(sys_dir, "Devs", "DOSDrivers", "MAILTO")
    os.makedirs(os.path.dirname(dd_mt), exist_ok=True)
    with open(dd_mt, "w") as f:
        f.write(
            "/* MAILTO: DOS device handler (Aerion Email Client) */\n"
            "Handler   = L:mailto-handler\n"
            "Stacksize = 8192\n"
            "Priority  = 5\n"
            "GlobVec   = -1\n"
            "Startup   = \"AERION\"\n"
        )
    with open(dd_mt + ".info", "wb") as f:
        f.write(build_info_bytes(4, (66, 133, 244), tooltypes=["ACTIVATE=1"]))
    for nm, col, pri in wbstartup_items:
        p = os.path.join(sys_dir, "WBStartup", nm)
        with open(p, "w") as f: f.write(f"WBAPP={nm}\n")
        with open(p + ".info", "wb") as f:
            f.write(build_info_bytes(3, col, tooltypes=["DONOTWAIT", f"STARTPRI={pri}", "CX_POPUP=NO"]))
    # Default AmiDock preferences in ENVARC:Sys/amidock.prefs
    envarc_sys = os.path.join(sys_dir, "Prefs", "Env-Archive", "Sys")
    os.makedirs(envarc_sys, exist_ok=True)
    with open(os.path.join(envarc_sys, "amidock.prefs"), "w") as f:
        f.write(
            "# AmiDock 1.0 Preferences\n"
            "POSITION=BOTTOM\n"
            "MAGNIFY=1\n"
            "AUTOHIDE=0\n"
            "ITEMS=Shell,Web,MultiView,TextEdit,BP7 IDE,SysSpeed,Prefs,Calc\n"
        )

    mv_samples = [
        ("boing.ilbm",(210,50,50)), ("amiga_logo.png",(210,50,50)), ("palette_test.bmp",(210,110,40)),
        ("workbench_demo.jpg",(200,70,90)), ("mono_schematic.bmp",(120,120,120)), ("mono_1bit.ilbm",(60,60,60)),
        ("welcome.guide",(220,170,40)), ("chime.8svx",(60,170,90)),
        ("tone.wav",(60,170,90)), ("demo_song.mid",(65,165,115)), ("bounce.anim",(210,110,40)), ("readme.txt",(70,120,190)),
        ("anim_boing.gif",(210,70,70)), ("modern_lossless.webp",(195,65,95)),
        ("progressive.jpg",(200,75,90)), ("pal_alpha.png",(200,60,80)),
        ("sample.tga",(190,80,70)), ("sample.qoi",(185,70,100)),
        ("tone_16bit.wav",(60,170,90)), ("tone_adpcm.wav",(55,165,95)),
        ("melody.mp3",(55,180,85)), ("lossless.flac",(45,155,105)),
        ("demo_h264.mp4",(220,120,40)), ("clip.avi",(210,105,45)), ("movie.mpg",(200,90,55)),
    ]
    for nm, col in mv_samples:
        if os.path.exists(os.path.join(samp, nm)):
            with open(os.path.join(samp, nm + ".info"), "wb") as f:
                f.write(build_info_bytes(4, col, default_tool="SYS:Utilities/MultiView"))
    for nm, col in [("pack_demo.zip",(70,100,175)), ("pack_demo.7z",(85,80,170)),
                    ("pack_demo.tar.gz",(75,110,165)), ("pack_demo.lha",(85,95,155)),
                    ("pack_demo.lhz",(85,95,155)), ("pack_demo.rar",(110,80,175)),
                    ("pack_demo.tar.bz2",(75,110,170)), ("pack_demo.tar.xz",(65,95,160)),
                    ("floppy_demo.adf",(45,130,195)), ("floppy_demo.adz",(45,130,195)),
                    ("harddisk_demo.hdf",(55,115,180)), ("cdrom_demo.iso",(80,145,205)),
                    ("cdrom_raw.bin",(80,145,205)), ("cdrom_raw.cue",(80,145,205)),
                    ("pc_floppy.img",(50,125,190))]:
        if os.path.exists(os.path.join(samp, nm)):
            with open(os.path.join(samp, nm + ".info"), "wb") as f:
                f.write(build_info_bytes(4, col, default_tool="SYS:Utilities/UnArc"))

    # Stage AmI x64 launch splash logo & whoosh sound assets
    repo_root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    logo_src = os.path.join(repo_root, "assets", "branding", "ami_x64_logo_tagline_cutout.png")
    presets_dir = os.path.join(sys_dir, "Prefs", "Presets")
    os.makedirs(presets_dir, exist_ok=True)
    if os.path.exists(logo_src):
        shutil.copy2(logo_src, os.path.join(presets_dir, "AmI_x64_Logo.png"))
        shutil.copy2(logo_src, os.path.join(samp, "amix64_logo.png"))
        with open(os.path.join(samp, "amix64_logo.png.info"), "wb") as f:
            f.write(build_info_bytes(4, (30, 90, 210), default_tool="SYS:Utilities/MultiView"))
        try:
            from PIL import Image as _PILImage
            _im = _PILImage.open(logo_src).convert("RGBA")
            _bbox = _im.getbbox()
            if _bbox:
                _pad = 12
                _x0 = max(0, _bbox[0] - _pad)
                _y0 = max(0, _bbox[1] - _pad)
                _x1 = min(_im.width, _bbox[2] + _pad)
                _y1 = min(_im.height, _bbox[3] + _pad)
                _im = _im.crop((_x0, _y0, _x1, _y1))
            _tw = 660
            _th = max(1, int(round(_im.height * (_tw / float(_im.width)))))
            _im = _im.resize((_tw, _th), _PILImage.Resampling.LANCZOS)
            _px = _im.tobytes()  # R,G,B,A
            # Convert RGBA -> big-endian ARGB (m68k native ULONG layout)
            _out = bytearray(16 + _tw * _th * 4)
            _out[0:4] = b"AMIX"
            struct.pack_into(">III", _out, 4, _tw, _th, 1)
            _j = 16
            for _i in range(0, len(_px), 4):
                _r, _g, _b, _a = _px[_i], _px[_i + 1], _px[_i + 2], _px[_i + 3]
                _out[_j] = _a
                _out[_j + 1] = _r
                _out[_j + 2] = _g
                _out[_j + 3] = _b
                _j += 4
            with open(os.path.join(presets_dir, "amix64_splash.argb"), "wb") as _f:
                _f.write(_out)
            print(f"[build_wb_assets] Staged AmI x64 splash logo: {_tw}x{_th} ARGB ({len(_out)//1024} KiB)")
        except Exception as _e:
            print(f"[build_wb_assets] Warning: could not build amix64_splash.argb: {_e}")

    # Synthesize a crisp 0.78 s stereo 22050 Hz cinematic whoosh WAV
    try:
        _sr = 22050
        _n = int(_sr * 0.78)
        _rng = 0x5A17C3D1
        _lp_l = _bp_l = _lp_r = _bp_r = 0.0
        _phase = 0.0
        _pcm = bytearray(_n * 4)
        for _i in range(_n):
            _t = _i / float(_n - 1)
            # Smooth bell-shaped whoosh envelope (fast rise, silky tail)
            _env = (math.sin(math.pi * _t) ** 1.35) * (1.0 - 0.15 * _t)
            # Sweep resonant bandpass cutoff: 180 Hz -> 2600 Hz -> 620 Hz
            _sweep = math.sin(math.pi * (_t ** 0.78))
            _fc = 180.0 + 2420.0 * (_sweep ** 1.15)
            _f = 2.0 * math.sin(math.pi * min(_fc, _sr * 0.35) / _sr)
            _q = 0.42
            # Xorshift32 noise
            _rng ^= ((_rng << 13) & 0xFFFFFFFF)
            _rng ^= (_rng >> 17)
            _rng ^= ((_rng << 5) & 0xFFFFFFFF)
            _nl = ((_rng & 0xFFFF) / 32768.0) - 1.0
            _rng ^= ((_rng << 13) & 0xFFFFFFFF)
            _rng ^= (_rng >> 17)
            _rng ^= ((_rng << 5) & 0xFFFFFFFF)
            _nr = ((_rng & 0xFFFF) / 32768.0) - 1.0
            # State-variable bandpass filter L/R
            _hp_l = _nl - _lp_l - _q * _bp_l
            _bp_l += _f * _hp_l
            _lp_l += _f * _bp_l
            _hp_r = _nr - _lp_r - _q * _bp_r
            _bp_r += _f * _hp_r
            _lp_r += _f * _bp_r
            # Subtle airy harmonic sheen
            _phase += 2.0 * math.pi * (240.0 + 760.0 * _sweep) / _sr
            _shimmer = 0.14 * math.sin(_phase) * (_sweep ** 1.5)
            # Left->right gentle pan during dissolve
            _pan = 0.25 + 0.50 * _t
            _pan_l = math.cos(_pan * math.pi * 0.5) * 1.15
            _pan_r = math.sin(_pan * math.pi * 0.5) * 1.15
            _sl = max(-1.0, min(1.0, ((_bp_l * 0.85 + _lp_l * 0.22 + _shimmer) * _env * _pan_l)))
            _sr_s = max(-1.0, min(1.0, ((_bp_r * 0.85 + _lp_r * 0.22 + _shimmer) * _env * _pan_r)))
            struct.pack_into("<hh", _pcm, _i * 4, int(_sl * 24000.0), int(_sr_s * 24000.0))
        _wav = bytearray(44)
        _wav[0:4] = b"RIFF"
        struct.pack_into("<I", _wav, 4, 36 + len(_pcm))
        _wav[8:16] = b"WAVEfmt "
        struct.pack_into("<IHHIIHH", _wav, 16, 16, 1, 2, _sr, _sr * 4, 4, 16)
        _wav[36:40] = b"data"
        struct.pack_into("<I", _wav, 40, len(_pcm))
        _wav.extend(_pcm)
        with open(os.path.join(presets_dir, "amix64_whoosh.wav"), "wb") as _wf:
            _wf.write(_wav)
        with open(os.path.join(samp, "amix64_whoosh.wav"), "wb") as _wf:
            _wf.write(_wav)
        with open(os.path.join(samp, "amix64_whoosh.wav.info"), "wb") as _wf:
            _wf.write(build_info_bytes(4, (60, 170, 90), default_tool="SYS:Utilities/MultiView"))
    except Exception as _e:
        print(f"[build_wb_assets] Warning: could not build amix64_whoosh.wav: {_e}")

    print(f"[build_wb_assets] Populated canonical Workbench 3.1/3.2 layout (C:, Rexxc:, Monitors, Storage, Locale, Classes, WBStartup, Fonts, DataTypes v47.4, Samples + CrossPlatform + Containers) in {sys_dir}")

if __name__ == "__main__":
    main()
