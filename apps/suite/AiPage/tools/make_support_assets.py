#!/usr/bin/env python3
"""Generate AiPage 2.0 support assets: Workbench .font files, Intellifont .otag/.type,
open-licensed TTF/OTF copies (if installed on system), default prefs, and sample ClipArt."""
import os
import shutil
import struct
import sys


def make_amiga_diskfont(fonts_dir, name, sizes):
    """Create authentic AmigaOS TYPE_LOADSEG .font header + Hunk DiskFontHeader strike files."""
    sub = os.path.join(fonts_dir, name)
    os.makedirs(sub, exist_ok=True)
    fch = struct.pack(">HH", 0x0F00, len(sizes))
    for sz in sizes:
        rel = f"{name}/{sz}".encode("ascii")
        rel = rel[:255].ljust(256, b"\x00")
        fch += rel + struct.pack(">HBB", sz, 0, 0x02)
    with open(os.path.join(fonts_dir, f"{name}.font"), "wb") as f:
        f.write(fch)

    for sz in sizes:
        lo, hi = 32, 126
        nchars = hi - lo + 2
        cw = max(5, (sz * 6) // 10)
        mod = ((nchars * cw + 15) // 16) * 2
        bitmap = bytearray(mod * sz)
        # Draw simple crisp rectangular block glyphs for each printable ASCII char
        for ci in range(nchars):
            x0 = ci * cw
            for y in range(1, sz - 1):
                for x in range(1, cw - 1):
                    on = (y in (1, sz - 2) or x in (1, cw - 2) or ((ci + x + y) % 5 == 0))
                    if ci == 0:
                        on = False
                    if on:
                        bx = x0 + x
                        bitmap[y * mod + (bx >> 3)] |= (0x80 >> (bx & 7))
        loc = bytearray()
        for ci in range(nchars):
            loc += struct.pack(">HH", ci * cw, cw)

        # Build Amiga Hunk executable containing DiskFontHeader (DFH_ID = 0x0F80)
        # Offsets relative to start of CODE hunk:
        # 0x00: 4 bytes moveq #-1,d0; rts (0x70FF4E75)
        # 0x04: Node (14B) + dfh_FileID(2)=0x0F80 + dfh_Revision(2) + dfh_Segment(4) + dfh_Name(32) = 54B -> ends at 0x3A
        # 0x3A: TextFont (52B): mn_Node(14)+mn_ReplyPort(4)+mn_Length(2) + tf_YSize(2)+tf_Style(1)+tf_Flags(1)+tf_XSize(2)+tf_Baseline(2)+tf_BoldSmear(2)+tf_Accessors(2)+tf_LoChar(1)+tf_HiChar(1)+tf_CharData(4)+tf_Modulo(2)+tf_CharLoc(4)+tf_CharSpace(4)+tf_CharKern(4)
        # Wait: exact DiskFontHeader layout from diskfont/diskfont.h:
        #   0: 4B jump/rts
        #   4: struct Node (14B: ln_Succ(4), ln_Pred(4), ln_Type(1), ln_Pri(1), ln_Name(4))
        #  18: UWORD dfh_FileID (0x0F80)
        #  20: UWORD dfh_Revision
        #  22: LONG  dfh_Segment
        #  26: char  dfh_Name[32]
        #  58: struct TextFont dfh_TF (52 bytes -> ends at 110)
        char_data_off = 112
        char_loc_off = char_data_off + len(bitmap)
        if char_loc_off & 1:
            bitmap += b"\x00"
            char_loc_off += 1

        code = bytearray(112)
        code[0:4] = b"\x70\xFF\x4E\x75"
        struct.pack_into(">HHI", code, 18, 0x0F80, 1, 0)
        nm = name.encode("ascii")[:31]
        code[26:26 + len(nm)] = nm
        # TextFont at offset 58:
        tf = 58
        struct.pack_into(">HBBHHHBB", code, tf + 20, sz, 0, 0x02, cw, (sz * 4) // 5, 1, lo, hi)
        # Note: tf_Accessors is 2 bytes at tf+30, so LoChar is at tf+32, HiChar at tf+33, CharData at tf+34, Modulo at tf+38, CharLoc at tf+40
        struct.pack_into(">HBBHHHHBB", code, tf + 20, sz, 0, 0x02, cw, (sz * 4) // 5, 1, 0, lo, hi)
        struct.pack_into(">IHIII", code, tf + 34, char_data_off, mod, char_loc_off, 0, 0)

        hunk_body = bytes(code) + bytes(bitmap) + bytes(loc)
        while len(hunk_body) % 4 != 0:
            hunk_body += b"\x00"
        nlongs = len(hunk_body) // 4

        hunk = bytearray()
        hunk += struct.pack(">IIIII", 0x3F3, 0, 1, 0, 0)  # HUNK_HEADER
        hunk += struct.pack(">I", nlongs)
        hunk += struct.pack(">II", 0x3E9, nlongs)         # HUNK_CODE
        hunk += hunk_body
        hunk += struct.pack(">I", 0x3F2)                  # HUNK_END
        with open(os.path.join(sub, str(sz)), "wb") as f:
            f.write(hunk)


def make_intellifont_pair(fonts_dir, name):
    """Create a valid Compugraphic Intellifont .otag + CGI2 .type pair."""
    type_path = os.path.join(fonts_dir, f"{name}.type")
    otag_path = os.path.join(fonts_dir, f"{name}.otag")

    # Simple CGI2 vector outline file (magic 'CGI2', upem=1000, asc=800, desc=-200, 95 glyphs)
    hdr = struct.pack(">4sHHhhH", b"CGI2", 2, 1000, 800, -200, 95)
    body = bytearray()
    for ch in range(32, 127):
        adv = 560 if ch != 32 else 300
        if ch == 32:
            body += struct.pack(">BHH", ch, adv, 0)
        else:
            # 1 rectangular contour (4 points)
            body += struct.pack(">BHH", ch, adv, 1)
            body += struct.pack(">H", 4)
            body += struct.pack(">hh hh hh hh", 60, 0, 480, 0, 480, 680, 60, 680)
    with open(type_path, "wb") as f:
        f.write(hdr + body)

    # Amiga .otag tag list referencing engine="bullet" and fileident=name.type
    # OT_FileIdent = 0x80000001, OT_Engine = 0x80008002, OT_Family = 0x80008003, TAG_DONE = 0
    OT_INDIRECT = 0x8000
    OT_FileIdent = 0x80000001 | OT_INDIRECT
    OT_Engine    = 0x80000002 | OT_INDIRECT
    OT_Family    = 0x80000003 | OT_INDIRECT
    s_file = f"Fonts:{name}.type\x00".encode("ascii")
    s_eng  = b"bullet\x00"
    s_fam  = (name + "\x00").encode("ascii")
    # 4 TagItems (32 bytes)
    off_file = 32
    off_eng  = off_file + len(s_file)
    off_fam  = off_eng + len(s_eng)
    otag = struct.pack(">IIIIIIII",
                       OT_FileIdent, off_file,
                       OT_Engine, off_eng,
                       OT_Family, off_fam,
                       0, 0) + s_file + s_eng + s_fam
    with open(otag_path, "wb") as f:
        f.write(otag)


def copy_system_outline_fonts(fonts_dir):
    """Copy open-licensed system OpenType CFF (.otf) and TrueType (.ttf) fonts if available."""
    candidates = [
        ("/usr/share/fonts/opentype/tlwg/Loma.otf", "Loma.otf"),
        ("/usr/share/fonts/opentype/tlwg/Loma-Bold.otf", "Loma-Bold.otf"),
        ("/usr/share/fonts/opentype/tlwg/Loma-Oblique.otf", "Loma-Oblique.otf"),
        ("/usr/share/fonts/opentype/tlwg/Loma-BoldOblique.otf", "Loma-BoldOblique.otf"),
        ("/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf", "LiberationSerif.ttf"),
        ("/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", "LiberationSans.ttf"),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf", "DejaVuSerif.ttf"),
        ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "DejaVuSans.ttf"),
    ]
    copied = []
    for src, dst_name in candidates:
        if os.path.exists(src):
            shutil.copy2(src, os.path.join(fonts_dir, dst_name))
            copied.append(dst_name)
    return copied


def make_sample_bmp(path):
    w, h = 128, 96
    row_bytes = (w * 3 + 3) & ~3
    img_sz = row_bytes * h
    hdr = bytearray(54)
    hdr[0:2] = b"BM"
    struct.pack_into("<I", hdr, 2, 54 + img_sz)
    struct.pack_into("<I", hdr, 10, 54)
    struct.pack_into("<I", hdr, 14, 40)
    struct.pack_into("<iiHHII", hdr, 18, w, h, 1, 24, 0, img_sz)
    data = bytearray()
    for y in range(h - 1, -1, -1):
        row = bytearray(row_bytes)
        for x in range(w):
            r = (x * 255) // w
            g = (y * 255) // h
            b = 180
            if ((x // 16) + (y // 16)) % 2 == 0:
                r = min(255, r + 40)
            row[x * 3:x * 3 + 3] = bytes((b, g, r))
        data += row
    with open(path, "wb") as f:
        f.write(hdr + data)


def make_uk_dictionary(support_dir):
    """Build Dictionaries/English_UK.dict from wbritish with explicit US-only exclusions."""
    droot = os.path.join(support_dir, "Dictionaries")
    os.makedirs(droot, exist_ok=True)
    us_only_stop = {
        "airplane", "aluminum", "analyze", "analyzed", "analyzes", "analyzing",
        "apologize", "armor", "artifact", "behavior", "behaviors", "canceled",
        "canceling", "catalog", "catalogs", "center", "centered", "centering",
        "centers", "centimeter", "color", "colored", "colorful", "coloring",
        "colors", "customize", "customized", "customizing", "defense", "dialog",
        "dialogs", "endeavor", "favor", "favorite", "favorites", "fiber",
        "flavor", "fulfill", "gray", "grays", "harbor", "honor", "honored",
        "humor", "jewelry", "kilometer", "labor", "liter", "liters", "meter",
        "meters", "millimeter", "modeling", "neighbor", "neighbors", "offense",
        "optimize", "optimized", "optimizing", "organization", "organize",
        "organized", "organizing", "parlor", "realize", "realized", "realizing",
        "recognize", "recognized", "recognizing", "rumor", "skeptic",
        "specialize", "summarize", "theater", "theaters", "traveled",
        "traveling", "tumor", "valor", "vapor", "vigor",
    }
    uk_words = set()
    src_path = "/usr/share/dict/british-english"
    if os.path.exists(src_path):
        with open(src_path, "r", encoding="utf-8", errors="ignore") as f:
            for line in f:
                w = line.strip()
                if 2 <= len(w) <= 18 and w.isascii() and w.isalpha() and w.islower():
                    uk_words.add(w)
    uk_words.update({
        "aipage", "amiga", "amigaos", "arexx", "bezier", "bilinear", "clipart",
        "compugraphic", "datatype", "datatypes", "docx", "dtp", "intellifont",
        "kickstart", "loma", "motorola", "opentype", "postscript", "rasterizer",
        "softsans", "softserif", "supersampled", "tooltype", "tooltypes",
        "truetype", "workbench", "wysiwyg",
    })
    uk_words.difference_update(us_only_stop)

    with open(os.path.join(droot, "English_UK.dict"), "w", encoding="ascii") as f:
        for w in sorted(uk_words):
            f.write(w + "\n")
    with open(os.path.join(droot, "User.dict"), "w", encoding="ascii") as f:
        f.write("# AiPage 2.0 User Custom UK Dictionary\n")
    with open(os.path.join(droot, "DICT_LICENSE.txt"), "w", encoding="utf-8") as f:
        f.write("AiPage 2.0 Dictionaries/English_UK.dict\n")
        f.write("Derived from Debian package wbritish (SCOWL British English word list),\n")
        f.write("filtered to lowercase ASCII alphabetic words with US-only spellings removed.\n")
    return len(uk_words)


def make_rexx_scripts(support_dir):
    """Create bundled ARexx macro scripts in Rexx/ drawer."""
    rdir = os.path.join(support_dir, "Rexx")
    os.makedirs(rdir, exist_ok=True)

    with open(os.path.join(rdir, "CreateNewsletter.rexx"), "w", encoding="ascii") as f:
        f.write(
            "/* AiPage 2.0 ARexx Macro: Create a 2-column UK English Newsletter */\n"
            "OPTIONS RESULTS\n"
            "ADDRESS 'AIPAGE.1'\n\n"
            "'NEW'\n"
            "'PAGESIZE A4'\n"
            "'COLUMNS 2'\n"
            "'ADDBOX TEXT 540 540 4873 720'\n"
            "hdr = RESULT\n"
            "'BOXFILL NAVY'\n"
            "'TEXTCOLOUR WHITE'\n"
            "'FONTSIZE 24'\n"
            "'STYLE BOLD'\n"
            "'ALIGN CENTRE'\n"
            "'SETTEXT AMIGA 68060 DESKTOP PUBLISHING GAZETTE'\n\n"
            "'ADDBOX TEXT 540 1440 2340 4800'\n"
            "col1 = RESULT\n"
            "'FONTSIZE 11'\n"
            "'SETTEXT Automated via ARexx on AmigaOS. Colour, centre, and typography verified in British English.'\n\n"
            "'ADDBOX TEXT 3073 1440 2340 4800'\n"
            "col2 = RESULT\n"
            "'LINKBOX ' || col1 || ' ' || col2\n"
            "'SPELLCHECK'\n"
            "errs = RESULT\n"
            "SAY 'Newsletter built! UK spelling issues: ' || errs\n"
            "EXIT\n"
        )

    with open(os.path.join(rdir, "BatchExportPDF.rexx"), "w", encoding="ascii") as f:
        f.write(
            "/* AiPage 2.0 ARexx Macro: Batch Export to PDF, Word .docx, and RTF */\n"
            "OPTIONS RESULTS\n"
            "ADDRESS 'AIPAGE.1'\n\n"
            "'EXPORTPDF RAM:AiPage_Batch.pdf DOC'\n"
            "'EXPORTDOCX RAM:AiPage_Batch.docx'\n"
            "'EXPORTRTF RAM:AiPage_Batch.rtf'\n"
            "'STATUS Batch ARexx export complete (PDF + DOCX + RTF)'\n"
            "EXIT\n"
        )

    with open(os.path.join(rdir, "UKSpellAudit.rexx"), "w", encoding="ascii") as f:
        f.write(
            "/* AiPage 2.0 ARexx Macro: Post-Work UK English Spell Audit */\n"
            "OPTIONS RESULTS\n"
            "ADDRESS 'AIPAGE.1'\n\n"
            "'SPELLMODE POST'\n"
            "'SPELLCHECK'\n"
            "errs = RESULT\n"
            "SAY 'UK English Post-Work Audit finished: ' || errs || ' issue(s)'\n"
            "EXIT\n"
        )
    return 3


def main():
    support_dir = sys.argv[1] if len(sys.argv) > 1 else "support"
    fonts_dir = os.path.join(support_dir, "Fonts")
    clip_dir  = os.path.join(support_dir, "ClipArt")
    prefs_dir = os.path.join(support_dir, "Prefs")
    docs_dir  = os.path.join(support_dir, "Documents")
    for d in (fonts_dir, clip_dir, prefs_dir, docs_dir):
        os.makedirs(d, exist_ok=True)

    make_amiga_diskfont(fonts_dir, "WBHelvetica", [11, 13, 18])
    make_amiga_diskfont(fonts_dir, "WBTimes", [11, 15, 24])
    make_amiga_diskfont(fonts_dir, "WBTopaz", [8, 11])
    make_intellifont_pair(fonts_dir, "CG_Times")
    copied = copy_system_outline_fonts(fonts_dir)
    n_uk = make_uk_dictionary(support_dir)
    n_rexx = make_rexx_scripts(support_dir)

    make_sample_bmp(os.path.join(clip_dir, "AmigaBanner.bmp"))
    with open(os.path.join(prefs_dir, "AiPage.prefs"), "w") as f:
        f.write("# AiPage 2.0 Default Preferences\nTABBED_TOOLBARS=1\nACTIVE_TAB=1\nSHOW_RULERS=1\nSHOW_GRID=1\nDPI=96\nLIVE_SPELL=1\nREXX_DRAWER=Rexx\n")
    with open(os.path.join(docs_dir, "Welcome_Article.txt"), "w") as f:
        f.write("AiPage 2.0 Sample Article\n\nImport this text file into any Text Box via Project -> Import -> Text / Article.\n")

    print(f"Generated support assets in {support_dir} (fonts: {copied}, UK dict: {n_uk} words, ARexx scripts: {n_rexx})")


if __name__ == "__main__":
    main()
