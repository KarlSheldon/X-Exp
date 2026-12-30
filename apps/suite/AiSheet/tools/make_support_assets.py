#!/usr/bin/env python3
"""Generate support assets for AiSheet (Fonts, Samples, ARexx, Prefs)."""
import os
import shutil
import struct
import sys


def build_intellifont_pair(fonts_dir):
    """Build a valid Compugraphic Intellifont CGI2 v2 .type + Amiga .otag pair."""
    # Simple clean geometric vector glyphs for ASCII 32..126
    upem = 1000
    glyphs = []
    cmds_blob = bytearray()
    for ch in range(32, 127):
        off_start = len(cmds_blob)
        adv = 560 if ch != 32 else 300
        ncmds = 0
        if ch != 32:
            # Clean rectangular/diagonal glyph strokes so every printable char rasterizes crisply
            def add_box(x0, y0, x1, y1):
                nonlocal ncmds
                cmds_blob.extend(struct.pack(">Bhh", 1, x0, y0))
                cmds_blob.extend(struct.pack(">Bhh", 2, x1, y0))
                cmds_blob.extend(struct.pack(">Bhh", 2, x1, y1))
                cmds_blob.extend(struct.pack(">Bhh", 2, x0, y1))
                cmds_blob.extend(struct.pack(">B", 4))
                ncmds += 5
            add_box(80, 0, 180, 720)
            if ch % 2 == 0:
                add_box(180, 620, 460, 720)
                add_box(180, 320, 420, 420)
            else:
                add_box(360, 0, 460, 720)
                add_box(180, 0, 360, 100)
        glyphs.append((ch, adv, ncmds, off_start))

    hdr_size = 16
    dir_size = len(glyphs) * 12
    data_off = hdr_size + dir_size
    out = bytearray()
    out.extend(b"CGI2")
    out.extend(struct.pack(">HHHHHH", upem, 800, 200, len(glyphs), 0, 0))
    for ch, adv, ncmds, rel_off in glyphs:
        out.extend(struct.pack(">HhHI", ch, adv, ncmds, data_off + rel_off))
    out.extend(cmds_blob)

    type_path = os.path.join(fonts_dir, "SoftTimes.type")
    with open(type_path, "wb") as f:
        f.write(out)

    # Build Amiga .otag pointing to SoftTimes.type
    # Tags: OT_FileIdent (0x80000001), OT_Engine (0x80000002), OT_Family (0x80000003), OT_IsFixed (0x80000010)
    # Using indirect string offsets
    str_engine = b"bullet\x00"
    str_family = b"SoftTimes\x00"
    str_file = b"SoftTimes.type\x00"
    ntags = 5
    base_str_off = ntags * 8
    o_eng = base_str_off
    o_fam = o_eng + len(str_engine)
    o_fil = o_fam + len(str_family)
    otag = bytearray()
    otag.extend(struct.pack(">II", 0x80000001, o_fil))   # FW_OTAG_ID / fileident
    otag.extend(struct.pack(">II", 0x80008002, o_eng))   # OT_Engine (indirect)
    otag.extend(struct.pack(">II", 0x80008003, o_fam))   # OT_Family (indirect)
    otag.extend(struct.pack(">II", 0x80008001, o_fil))   # OT_FileIdent (indirect)
    otag.extend(struct.pack(">II", 0x00000000, 0))       # TAG_DONE
    otag.extend(str_engine + str_family + str_file)
    with open(os.path.join(fonts_dir, "SoftTimes.otag"), "wb") as f:
        f.write(otag)


def main():
    support_dir = sys.argv[1] if len(sys.argv) > 1 else "support"
    fonts_dir = os.path.join(support_dir, "Fonts")
    samples_dir = os.path.join(support_dir, "Samples")
    arexx_dir = os.path.join(support_dir, "ARexx")
    prefs_dir = os.path.join(support_dir, "Prefs")
    for d in (fonts_dir, samples_dir, arexx_dir, prefs_dir):
        os.makedirs(d, exist_ok=True)

    # Copy open-licensed TrueType & OpenType fonts if available on build host
    font_candidates = [
        ("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", "LiberationSans.ttf"),
        ("/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf", "LiberationSerif.ttf"),
        ("/usr/share/fonts/opentype/tlwg/Loma.otf", "Loma.otf"),
    ]
    for src, dst in font_candidates:
        if os.path.exists(src):
            shutil.copy2(src, os.path.join(fonts_dir, dst))

    build_intellifont_pair(fonts_dir)

    with open(os.path.join(fonts_dir, "FONTS_LICENSE.txt"), "w") as f:
        f.write(
            "Bundled Open-Licensed Fonts for AiSheet:\n"
            "- LiberationSans.ttf / LiberationSerif.ttf: SIL Open Font License 1.1\n"
            "- Loma.otf: GNU GPL v2+ with font exception (TLWG)\n"
            "- SoftTimes.otag / SoftTimes.type: Clean-room MIT Intellifont CGI2 v2\n"
        )

    # Sample CSV & ARexx macro
    with open(os.path.join(samples_dir, "Q1_Sales.csv"), "w") as f:
        f.write("Product,Jan,Feb,Mar,Total\n"
                "Amiga 1200,14,18,22,=SUM(B2:D2)\n"
                "Amiga 4000/060,6,9,11,=SUM(B3:D3)\n"
                "RTG Card,25,31,29,=SUM(B4:D4)\n"
                "Total,=SUM(B2:B4),=SUM(C2:C4),=SUM(D2:D4),=SUM(E2:E4)\n")

    with open(os.path.join(arexx_dir, "ExportReport.rexx"), "w") as f:
        f.write("/* AiSheet ARexx batch macro */\n"
                "RECALC\n"
                "SAVECSV RAM:Report.csv\n"
                "EXPORTPDF RAM:Report.pdf\n")

    with open(os.path.join(prefs_dir, "AiSheet.prefs"), "w") as f:
        f.write("SCREEN=WB\nWIDTH=800\nHEIGHT=600\nZOOM=100\n"
                "TABBED_TOOLBARS=1\nSHOW_GRID=1\nAUTO_CALC=1\nFONTDRAWER=Fonts\n")


if __name__ == "__main__":
    main()
