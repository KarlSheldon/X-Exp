#!/usr/bin/env python3
"""
Clean-room zero-dependency Markdown -> ISO 32000-1 PDF 1.4 typesetting engine
for AmI x64 v0.7 / AmI x64 Rom v.07 / AmI x64 Shell documentation.

Generates all 10 manuals in docs/pdf/ plus docs/pdf/catalog.txt (consumed by
AmI x64 Help 1.0). Uses standard PDF Base-14 Type1 fonts, /FlateDecode streams,
clickable TOC /Link annotations, and hierarchical /Outlines bookmarks.
"""
import argparse
import os
import re
import subprocess
import sys
import textwrap
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GUIDES_DIR = os.path.join(ROOT, "docs", "guides")
OUT_DIR = os.path.join(ROOT, "docs", "pdf")

MANUALS = [
    ("01_ROM_AND_SHELL_GUIDE.md",
     "01_AiX_ROM_and_Shell_Guide.pdf",
     "rom-shell", "Core OS",
     "AmI x64 Rom v.07 & AmI x64 Shell User Guide",
     "UEFI boot, MC68060/FPU/MMU/JIT, SetCPU, >4 GiB High-Mem, RAD:, Dual-ABI, 107 AmigaDOS commands & ARexx 1.15"),
    ("02_DESKTOP_AND_THEMES_GUIDE.md",
     "02_AiXBench_Desktop_and_Themes_Guide.pdf",
     "desktop-themes", "Core OS",
     "AmI x64 v0.7 Desktop, Themes & Preferences Guide",
     "Desktop navigation, 13-Theme Live Engine, AmiDock, 16 Commodities, 29 Prefs editors & toolbars"),
    ("03_GNU_COMPILERS_AND_NDK_GUIDE.md",
     "03_GNU_Compilers_and_NDK_Guide.pdf",
     "gnu-ndk", "Development",
     "GNU 13.3.0 Compilers & NDK 3.2R4 Guide",
     "Native C/C++/Fortran/Obj-C/Obj-C++ + libobjc, Binutils/GDB, NDK archives, ndk-gcc, elf2hunk & FlexCat"),
    ("04_PASCAL_AND_EDITORS_GUIDE.md",
     "04_Pascal_and_Editors_Guide.pdf",
     "pascal-editors", "Development",
     "Borland Pascal 7, Free Pascal & Editors Guide",
     "bpc/tpc/fpc dual-target compiler, BP7IDE menus, 45 SDK units, 14 includes & bundled editors"),
    ("05_AIXDEV_IDE_AND_CONVERTER_GUIDE.md",
     "05_AiXDev_IDE_and_Converter_Guide.pdf",
     "aixdev-conv", "Development",
     "AmI x64 Dev 1.0 IDE & Legacy Amiga Converter Guide",
     "Unified GNU+Pascal IDE, 10-language highlighting, amigaconv (7 legacy toolchains) & AminetSearch pipeline"),
    ("06_INTERNET_WEB_AND_AMIGAWORK_GUIDE.md",
     "06_Internet_Web_and_AmigaWork_Guide.pdf",
     "internet-apps", "Apps & Web",
     "Internet, Web, AmigaWork, AmigaPDF 2.0 & AmI x64 Help Guide",
     "AmigaWeb 2.0, AminetSearch, AmiWork, FTP/Telnet/IRC, AmiJS, AmigaPDF 2.0, AmI x64 Help 1.0 & GDRIVE:"),
    ("07_TOOLS_UTILITIES_AND_MEDIA_GUIDE.md",
     "07_System_Tools_Utilities_and_Media_Guide.pdf",
     "tools-media", "Apps & Media",
     "System Tools, Utilities & DataTypes v47.4 Guide",
     "SysSpeed, ShowConfig, KModCtl, Disk/Font/Media tools, Say, MultiView & all 120 DataTypes"),
    ("08_HARDWARE_IO_DRIVERS_GUIDE.md",
     "08_Hardware_Graphics_Audio_Print_Scan_Guide.pdf",
     "hardware-io", "Hardware",
     "Hardware, Graphics, Audio, Print, Scan & Install Guide",
     "RTG, BOBs/Blitter, GPU PAT-WC, AHI, USB-MIDI, Print/Scan drivers, USB/VM formats & Windows VS build"),
    ("09_STANDARD_LIBS_AND_DEVICES_REF.md",
     "09_Standard_Libraries_and_Devices_Reference.pdf",
     "std-libs", "Reference",
     "Standard AmigaOS 3.1/3.2 Libraries & Devices Reference",
     "85 FD modules / 1,201 LVOs, 43 SYS:Libs, 39 ReAction classes, ClassAct, MUI 3.8/5 & 30 Exec devices"),
    ("10_CUSTOM_LIBS_HANDLERS_REF.md",
     "10_Custom_Libraries_Handlers_and_Extensions_Reference.pdf",
     "custom-libs", "Reference",
     "Custom Libraries, Handlers & Extensions Reference",
     "toolbar.library, highmem, SYS_AMIGA_LVO, 20 Aminet .library ports, 18+ handlers & 7 .kmod drivers"),
]

# US Letter geometry (points)
PAGE_W = 612.0
PAGE_H = 792.0
MARGIN_L = 48.0
MARGIN_R = 48.0
MARGIN_T = 56.0
MARGIN_B = 50.0
CONTENT_W = PAGE_W - MARGIN_L - MARGIN_R  # 516 pt


def pdf_sanitize(text):
    """Map common Unicode symbols to clean ASCII/Latin-1 for Base-14 Type1 fonts."""
    repl = {
        "\u2014": "--", "\u2013": "-", "\u2018": "'", "\u2019": "'",
        "\u201c": '"', "\u201d": '"', "\u2026": "...", "\u2022": "*",
        "\u2192": "->", "\u2190": "<-", "\u2194": "<->", "\u00d7": "x",
        "\u00b0": " deg", "\u2265": ">=", "\u2264": "<=", "\u00b6": "P",
        "\u00a0": " ",
    }
    for k, v in repl.items():
        text = text.replace(k, v)
    out = []
    for ch in text:
        o = ord(ch)
        if 32 <= o <= 126:
            out.append(ch)
        elif o == 9:
            out.append("    ")
        else:
            out.append(" ")
    return "".join(out)


def pdf_esc(text):
    s = pdf_sanitize(text)
    return s.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")


def strip_md_inline(text):
    """Remove simple inline Markdown markers for crisp plain-text rendering."""
    s = text
    s = re.sub(r"`([^`]+)`", r"\1", s)
    s = re.sub(r"\*\*([^*]+)\*\*", r"\1", s)
    s = re.sub(r"\*([^*]+)\*", r"\1", s)
    s = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", s)
    return pdf_sanitize(s)


def est_width(text, font_size, mono=False):
    # Slightly conservative width estimate so lines never overflow margins
    factor = 0.60 if mono else 0.51
    return len(text) * font_size * factor


def wrap_line(text, max_w, font_size, mono=False):
    if not text:
        return [""]
    max_chars = max(8, int(max_w / (font_size * (0.60 if mono else 0.52))))
    return textwrap.wrap(text, width=max_chars, break_long_words=True, break_on_hyphens=True) or [""]


def parse_markdown(md_text):
    """Parse Markdown into a sequence of structured layout blocks."""
    lines = md_text.splitlines()
    blocks = []
    i = 0
    while i < len(lines):
        raw = lines[i]
        stripped = raw.strip()

        if not stripped:
            i += 1
            continue

        # Fenced code block
        if stripped.startswith("```"):
            lang = stripped[3:].strip()
            code_lines = []
            i += 1
            while i < len(lines) and not lines[i].strip().startswith("```"):
                code_lines.append(pdf_sanitize(lines[i]))
                i += 1
            i += 1  # consume closing fence
            blocks.append(("code", lang, code_lines))
            continue

        # Headings
        m = re.match(r"^(#{1,3})\s+(.+)$", stripped)
        if m:
            lvl = len(m.group(1))
            blocks.append(("heading", lvl, strip_md_inline(m.group(2))))
            i += 1
            continue

        # Blockquote / callout
        if stripped.startswith(">"):
            qlines = []
            while i < len(lines) and lines[i].strip().startswith(">"):
                qlines.append(strip_md_inline(lines[i].strip()[1:].strip()))
                i += 1
            blocks.append(("quote", " ".join(x for x in qlines if x)))
            continue

        # Markdown table
        if stripped.startswith("|") and i + 1 < len(lines) and re.match(r"^\|[\s:\-|]+\|?$", lines[i + 1].strip()):
            def split_row(rline):
                parts = [c.strip() for c in rline.strip().strip("|").split("|")]
                return [strip_md_inline(p) for p in parts]
            header = split_row(stripped)
            i += 2  # skip header + separator
            rows = []
            while i < len(lines) and lines[i].strip().startswith("|"):
                rows.append(split_row(lines[i]))
                i += 1
            blocks.append(("table", header, rows))
            continue

        # Bullet / numbered list
        bm = re.match(r"^[-*+]\s+(.+)$", stripped)
        nm = re.match(r"^(\d+)\.\s+(.+)$", stripped)
        if bm:
            item_lines = [strip_md_inline(bm.group(1))]
            i += 1
            while i < len(lines) and lines[i].startswith("  ") and lines[i].strip() and not re.match(r"^[-*+]\s+", lines[i].strip()):
                item_lines.append(strip_md_inline(lines[i].strip()))
                i += 1
            blocks.append(("bullet", "*", " ".join(item_lines)))
            continue
        if nm:
            num_lbl = nm.group(1) + "."
            item_lines = [strip_md_inline(nm.group(2))]
            i += 1
            while i < len(lines) and lines[i].startswith("  ") and lines[i].strip() and not re.match(r"^\d+\.\s+", lines[i].strip()):
                item_lines.append(strip_md_inline(lines[i].strip()))
                i += 1
            blocks.append(("bullet", num_lbl, " ".join(item_lines)))
            continue

        # Horizontal rule
        if re.match(r"^-{3,}$|^\*{3,}$", stripped):
            blocks.append(("hr",))
            i += 1
            continue

        # Paragraph
        plines = []
        while i < len(lines):
            cur = lines[i].strip()
            if not cur or cur.startswith("#") or cur.startswith("```") or cur.startswith(">") or cur.startswith("|") or re.match(r"^[-*+]\s+", cur) or re.match(r"^\d+\.\s+", cur):
                break
            plines.append(strip_md_inline(cur))
            i += 1
        if plines:
            blocks.append(("para", " ".join(plines)))
    return blocks


class PDFBuilder:
    def __init__(self, title, subtitle, summary, doc_num):
        self.title = title
        self.subtitle = subtitle
        self.summary = summary
        self.doc_num = doc_num
        self.pages = []         # list of list[str] commands
        self.annots = []        # list of list[dict] link annots per page
        self.outlines = []      # list of (level, title, page_idx, y)
        self.cur_cmds = []
        self.cur_annots = []
        self.y = PAGE_H - MARGIN_T
        self.new_page()

    def new_page(self):
        if self.cur_cmds or not self.pages:
            if self.pages or self.cur_cmds:
                self.pages.append(self.cur_cmds)
                self.annots.append(self.cur_annots)
        self.cur_cmds = []
        self.cur_annots = []
        self.y = PAGE_H - MARGIN_T

    def ensure_space(self, needed):
        if self.y - needed < MARGIN_B:
            self.new_page()

    def rect(self, x, y, w, h, fill_rgb=None, stroke_rgb=None, line_w=0.6):
        cmds = []
        if fill_rgb is not None:
            cmds.append(f"{fill_rgb[0]:.3f} {fill_rgb[1]:.3f} {fill_rgb[2]:.3f} rg")
        if stroke_rgb is not None:
            cmds.append(f"{stroke_rgb[0]:.3f} {stroke_rgb[1]:.3f} {stroke_rgb[2]:.3f} RG {line_w:.2f} w")
        op = "B" if (fill_rgb is not None and stroke_rgb is not None) else ("f" if fill_rgb is not None else "S")
        cmds.append(f"{x:.2f} {y:.2f} {w:.2f} {h:.2f} re {op}")
        self.cur_cmds.append(" ".join(cmds))

    def text(self, x, y, s, font="/F1", size=9.5, rgb=(0.10, 0.12, 0.16)):
        esc = pdf_esc(s)
        self.cur_cmds.append(
            f"BT {font} {size:.1f} Tf {rgb[0]:.3f} {rgb[1]:.3f} {rgb[2]:.3f} rg "
            f"1 0 0 1 {x:.2f} {y:.2f} Tm ({esc}) Tj ET"
        )

    def draw_cover_banner(self, toc_entries):
        # Top navy hero banner
        bh = 98.0
        by = self.y - bh
        self.rect(MARGIN_L, by, CONTENT_W, bh, fill_rgb=(0.10, 0.21, 0.39))
        self.rect(MARGIN_L, by, CONTENT_W, 5.0, fill_rgb=(0.24, 0.62, 0.90))
        self.text(MARGIN_L + 16, by + 74, f"AI XBENCH 64 v0.7  |  AI X ROM v.07  |  MANUAL {self.doc_num:02d} OF 10",
                  font="/F2", size=8.5, rgb=(0.62, 0.82, 0.98))
        title_lines = wrap_line(self.title, CONTENT_W - 32, 18.0, mono=False)
        ty = by + 48
        for tl in title_lines[:2]:
            self.text(MARGIN_L + 16, ty, tl, font="/F2", size=17.5, rgb=(1.0, 1.0, 1.0))
            ty -= 20
        sub_lines = wrap_line(self.summary, CONTENT_W - 32, 8.8, mono=False)
        self.text(MARGIN_L + 16, by + 13, sub_lines[0], font="/F1", size=8.8, rgb=(0.86, 0.91, 0.97))
        self.y = by - 16

        # Compatibility pill strip
        self.rect(MARGIN_L, self.y - 20, CONTENT_W, 20, fill_rgb=(0.92, 0.95, 0.98), stroke_rgb=(0.72, 0.80, 0.90))
        self.text(MARGIN_L + 10, self.y - 13.5,
                  "Compatible with Kickstart 3.1/3.2 (40.68), Workbench 3.1/3.2 (40.42), AmigaDOS 3.1/3.2 & POSIX glibc 2.39",
                  font="/F3", size=8.2, rgb=(0.15, 0.25, 0.40))
        self.y -= 30

        # Reserve TOC block area (will be populated with real page numbers in finalize)
        if toc_entries:
            self.rect(MARGIN_L, self.y - 18, CONTENT_W, 18, fill_rgb=(0.16, 0.30, 0.50))
            self.text(MARGIN_L + 10, self.y - 13, "Table of Contents (Click to Jump)", font="/F2", size=9.5, rgb=(1, 1, 1))
            self.y -= 24
            toc_top = self.y
            toc_slots = []
            for h_title in toc_entries[:18]:
                self.ensure_space(16)
                slot_y = self.y - 10
                toc_slots.append((len(self.pages), slot_y, h_title))
                self.y -= 13.5
            self.rect(MARGIN_L, self.y - 2, CONTENT_W, 1.0, fill_rgb=(0.75, 0.80, 0.86))
            self.y -= 14
            return toc_slots
        return []

    def render_blocks(self, blocks):
        h2_targets = {}
        first_h1_seen = False
        for blk in blocks:
            kind = blk[0]
            if kind == "heading":
                _, lvl, txt = blk
                if lvl == 1 and not first_h1_seen:
                    first_h1_seen = True
                    self.outlines.append((1, txt, len(self.pages), self.y))
                    continue
                if lvl == 1:
                    self.ensure_space(34)
                    self.y -= 8
                    self.outlines.append((1, txt, len(self.pages), self.y))
                    self.text(MARGIN_L, self.y - 12, txt, font="/F2", size=14.0, rgb=(0.10, 0.21, 0.39))
                    self.y -= 17
                    self.rect(MARGIN_L, self.y, CONTENT_W, 1.5, fill_rgb=(0.24, 0.62, 0.90))
                    self.y -= 9
                elif lvl == 2:
                    self.ensure_space(30)
                    self.y -= 6
                    p_idx = len(self.pages)
                    h2_targets[txt] = p_idx
                    self.outlines.append((2, txt, p_idx, self.y))
                    self.text(MARGIN_L, self.y - 11, txt, font="/F2", size=11.5, rgb=(0.12, 0.26, 0.48))
                    self.y -= 14.5
                    self.rect(MARGIN_L, self.y, CONTENT_W, 0.7, fill_rgb=(0.72, 0.78, 0.86))
                    self.y -= 7
                else:
                    self.ensure_space(22)
                    self.y -= 4
                    self.text(MARGIN_L, self.y - 9.5, txt, font="/F2", size=9.8, rgb=(0.18, 0.32, 0.52))
                    self.y -= 14
            elif kind == "para":
                _, txt = blk
                wlines = wrap_line(txt, CONTENT_W, 9.0)
                self.ensure_space(len(wlines) * 12.2 + 6)
                for wl in wlines:
                    self.ensure_space(13)
                    self.text(MARGIN_L, self.y - 9, wl, font="/F1", size=9.0, rgb=(0.12, 0.14, 0.18))
                    self.y -= 12.2
                self.y -= 4.5
            elif kind == "quote":
                _, txt = blk
                wlines = wrap_line(txt, CONTENT_W - 22, 8.6)
                bh = len(wlines) * 11.6 + 10
                self.ensure_space(bh + 6)
                by = self.y - bh
                self.rect(MARGIN_L, by, CONTENT_W, bh, fill_rgb=(0.94, 0.96, 0.99), stroke_rgb=(0.80, 0.85, 0.92))
                self.rect(MARGIN_L, by, 3.5, bh, fill_rgb=(0.24, 0.62, 0.90))
                cy = self.y - 12
                for wl in wlines:
                    self.text(MARGIN_L + 11, cy, wl, font="/F3", size=8.6, rgb=(0.18, 0.24, 0.34))
                    cy -= 11.6
                self.y = by - 7
            elif kind == "bullet":
                _, marker, txt = blk
                indent = 16.0
                wlines = wrap_line(txt, CONTENT_W - indent, 8.9)
                self.ensure_space(14)
                for li, wl in enumerate(wlines):
                    self.ensure_space(12.5)
                    if li == 0:
                        self.text(MARGIN_L + 4, self.y - 9, marker, font="/F2", size=8.9, rgb=(0.16, 0.36, 0.62))
                    self.text(MARGIN_L + indent, self.y - 9, wl, font="/F1", size=8.9, rgb=(0.12, 0.14, 0.18))
                    self.y -= 12.0
                self.y -= 2.0
            elif kind == "code":
                _, lang, clines = blk
                wrapped = []
                for cl in clines:
                    if len(cl) > 88:
                        wrapped.extend(textwrap.wrap(cl, width=88, break_long_words=True) or [""])
                    else:
                        wrapped.append(cl)
                bh = len(wrapped) * 10.2 + 12
                if bh > PAGE_H - MARGIN_T - MARGIN_B - 20:
                    # Emit line by line if huge
                    for cl in wrapped:
                        self.ensure_space(12)
                        self.rect(MARGIN_L, self.y - 10.5, CONTENT_W, 10.8, fill_rgb=(0.94, 0.95, 0.97))
                        self.text(MARGIN_L + 8, self.y - 8, cl, font="/F4", size=7.8, rgb=(0.10, 0.16, 0.24))
                        self.y -= 10.5
                    self.y -= 5
                else:
                    self.ensure_space(bh + 6)
                    by = self.y - bh
                    self.rect(MARGIN_L, by, CONTENT_W, bh, fill_rgb=(0.94, 0.95, 0.97), stroke_rgb=(0.76, 0.80, 0.86))
                    cy = self.y - 12
                    for cl in wrapped:
                        self.text(MARGIN_L + 8, cy, cl, font="/F4", size=7.8, rgb=(0.10, 0.16, 0.24))
                        cy -= 10.2
                    self.y = by - 7
            elif kind == "table":
                _, header, rows = blk
                ncols = max(1, len(header))
                # Estimate proportional column widths from max content lengths
                weights = [max(6, len(header[c])) for c in range(ncols)]
                for r in rows:
                    for c in range(min(ncols, len(r))):
                        weights[c] = max(weights[c], min(44, len(r[c])))
                wsum = float(sum(weights))
                col_ws = [CONTENT_W * (w / wsum) for w in weights]

                def draw_table_row(cells, is_hdr=False, alt=False):
                    fnt = "/F2" if is_hdr else "/F1"
                    fsz = 7.7 if ncols >= 4 else 8.2
                    cell_lines = []
                    max_l = 1
                    for ci in range(ncols):
                        val = cells[ci] if ci < len(cells) else ""
                        wl = wrap_line(val, max(24.0, col_ws[ci] - 8.0), fsz)
                        cell_lines.append(wl)
                        if len(wl) > max_l:
                            max_l = len(wl)
                    rh = max_l * (fsz + 2.4) + 6.0
                    self.ensure_space(rh + 2)
                    ry = self.y - rh
                    fill = (0.14, 0.27, 0.46) if is_hdr else ((0.95, 0.97, 0.99) if alt else (1.0, 1.0, 1.0))
                    self.rect(MARGIN_L, ry, CONTENT_W, rh, fill_rgb=fill, stroke_rgb=(0.74, 0.79, 0.86), line_w=0.5)
                    cx = MARGIN_L
                    for ci in range(ncols):
                        if ci > 0:
                            self.rect(cx, ry, 0.4, rh, fill_rgb=(0.74, 0.79, 0.86))
                        ty = self.y - fsz - 3.0
                        tcol = (1.0, 1.0, 1.0) if is_hdr else (0.12, 0.14, 0.18)
                        for wl in cell_lines[ci]:
                            self.text(cx + 4.0, ty, wl, font=fnt, size=fsz, rgb=tcol)
                            ty -= (fsz + 2.4)
                        cx += col_ws[ci]
                    self.y = ry

                self.ensure_space(34)
                draw_table_row(header, is_hdr=True)
                for ri, r in enumerate(rows):
                    if self.y - 20 < MARGIN_B:
                        self.new_page()
                        draw_table_row(header, is_hdr=True)
                    draw_table_row(r, is_hdr=False, alt=(ri % 2 == 1))
                self.y -= 8
            elif kind == "hr":
                self.ensure_space(12)
                self.rect(MARGIN_L, self.y - 4, CONTENT_W, 0.7, fill_rgb=(0.75, 0.80, 0.86))
                self.y -= 10
        return h2_targets

    def finalize_bytes(self, toc_slots, h2_targets):
        # Flush final page
        if self.cur_cmds:
            self.pages.append(self.cur_cmds)
            self.annots.append(self.cur_annots)
            self.cur_cmds = []
            self.cur_annots = []

        total_pages = len(self.pages)

        # Populate TOC text + clickable /Link annotations on page 0
        for p_idx, slot_y, h_title in toc_slots:
            tgt_page = h2_targets.get(h_title, 0)
            old_cur = self.cur_cmds
            self.cur_cmds = self.pages[p_idx]
            short = h_title if len(h_title) <= 68 else h_title[:65] + "..."
            self.text(MARGIN_L + 10, slot_y, short, font="/F1", size=8.6, rgb=(0.10, 0.28, 0.56))
            pstr = f"p. {tgt_page + 1}"
            self.text(PAGE_W - MARGIN_R - 36, slot_y, pstr, font="/F2", size=8.6, rgb=(0.10, 0.28, 0.56))
            self.cur_cmds = old_cur
            self.annots[p_idx].append({
                "rect": (MARGIN_L + 6, slot_y - 2, PAGE_W - MARGIN_R - 6, slot_y + 10),
                "target_page": tgt_page,
            })

        # Add running header & footer to every page
        for pi in range(total_pages):
            old_cur = self.cur_cmds
            self.cur_cmds = self.pages[pi]
            if pi > 0:
                self.text(MARGIN_L, PAGE_H - 30, self.title, font="/F2", size=7.8, rgb=(0.40, 0.45, 0.52))
                self.text(PAGE_W - MARGIN_R - 110, PAGE_H - 30, "AmI x64 v0.7 Docs", font="/F1", size=7.5, rgb=(0.45, 0.50, 0.58))
                self.rect(MARGIN_L, PAGE_H - 35, CONTENT_W, 0.5, fill_rgb=(0.80, 0.84, 0.88))
            self.rect(MARGIN_L, 34, CONTENT_W, 0.5, fill_rgb=(0.80, 0.84, 0.88))
            self.text(MARGIN_L, 22, "AmI x64 Rom v.07 / AmI x64 v0.7  |  AmigaOS 3.1/3.2 Compatible", font="/F1", size=7.4, rgb=(0.42, 0.46, 0.54))
            pg_lbl = f"Page {pi + 1} of {total_pages}"
            self.text(PAGE_W - MARGIN_R - 62, 22, pg_lbl, font="/F2", size=7.6, rgb=(0.25, 0.30, 0.40))
            self.cur_cmds = old_cur

        # Build PDF object table
        objs = []  # 1-indexed objects stored at idx obj_num-1
        def add_obj(body_bytes):
            objs.append(body_bytes)
            return len(objs)

        catalog_id = add_obj(b"")   # 1
        pages_id = add_obj(b"")     # 2
        info_id = add_obj(
            f"<< /Title ({pdf_esc(self.title)}) /Author (AmI x64 Documentation Team) "
            f"/Subject ({pdf_esc(self.summary)}) /Creator (build_docs_pdf.py) "
            f"/Producer (AmI x64 PDF 1.4 Generator) >>".encode("latin-1")
        )
        font_ids = {
            "/F1": add_obj(b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>"),
            "/F2": add_obj(b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>"),
            "/F3": add_obj(b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Oblique >>"),
            "/F4": add_obj(b"<< /Type /Font /Subtype /Type1 /BaseFont /Courier >>"),
            "/F5": add_obj(b"<< /Type /Font /Subtype /Type1 /BaseFont /Courier-Bold >>"),
        }
        font_res = " ".join(f"{k} {v} 0 R" for k, v in font_ids.items())

        # Reserve page IDs first so /Link annotations and /Outlines can reference them
        page_ids = [add_obj(b"") for _ in range(total_pages)]

        for pi in range(total_pages):
            stream_raw = "\n".join(self.pages[pi]).encode("latin-1", errors="replace")
            stream_cmp = zlib.compress(stream_raw, level=6)
            cid = add_obj(
                f"<< /Length {len(stream_cmp)} /Filter /FlateDecode >>\nstream\n".encode("latin-1")
                + stream_cmp + b"\nendstream"
            )
            annot_ids = []
            for an in self.annots[pi]:
                r = an["rect"]
                tp = page_ids[min(max(0, an["target_page"]), total_pages - 1)]
                aid = add_obj(
                    f"<< /Type /Annot /Subtype /Link /Border [0 0 0] "
                    f"/Rect [{r[0]:.2f} {r[1]:.2f} {r[2]:.2f} {r[3]:.2f}] "
                    f"/Dest [{tp} 0 R /Fit] >>".encode("latin-1")
                )
                annot_ids.append(aid)
            annot_str = f" /Annots [{' '.join(f'{a} 0 R' for a in annot_ids)}]" if annot_ids else ""
            objs[page_ids[pi] - 1] = (
                f"<< /Type /Page /Parent {pages_id} 0 R /MediaBox [0 0 {PAGE_W:.0f} {PAGE_H:.0f}] "
                f"/Resources << /Font << {font_res} >> >> /Contents {cid} 0 R{annot_str} >>"
            ).encode("latin-1")

        # Outlines (flat linked list pointing to exact page objects)
        outlines_root_id = 0
        if self.outlines:
            outlines_root_id = add_obj(b"")
            item_ids = [add_obj(b"") for _ in self.outlines]
            for oi, (lvl, otitle, opage, _oy) in enumerate(self.outlines):
                tp = page_ids[min(max(0, opage), total_pages - 1)]
                prev_s = f" /Prev {item_ids[oi - 1]} 0 R" if oi > 0 else ""
                next_s = f" /Next {item_ids[oi + 1]} 0 R" if oi + 1 < len(item_ids) else ""
                prefix = "  " if lvl >= 2 else ""
                objs[item_ids[oi] - 1] = (
                    f"<< /Title ({pdf_esc(prefix + otitle)}) /Parent {outlines_root_id} 0 R "
                    f"/Dest [{tp} 0 R /Fit]{prev_s}{next_s} >>"
                ).encode("latin-1")
            objs[outlines_root_id - 1] = (
                f"<< /Type /Outlines /First {item_ids[0]} 0 R /Last {item_ids[-1]} 0 R "
                f"/Count {len(item_ids)} >>"
            ).encode("latin-1")

        kids_str = " ".join(f"{pid} 0 R" for pid in page_ids)
        objs[pages_id - 1] = f"<< /Type /Pages /Kids [{kids_str}] /Count {total_pages} >>".encode("latin-1")
        out_ref = f" /Outlines {outlines_root_id} 0 R /PageMode /UseOutlines" if outlines_root_id else ""
        objs[catalog_id - 1] = f"<< /Type /Catalog /Pages {pages_id} 0 R{out_ref} >>".encode("latin-1")

        buf = bytearray()
        buf.extend(b"%PDF-1.4\n%\xe2\xe3\xcf\xd3\n")
        offsets = [0]
        for idx, body in enumerate(objs, start=1):
            offsets.append(len(buf))
            buf.extend(f"{idx} 0 obj\n".encode("latin-1"))
            buf.extend(body)
            buf.extend(b"\nendobj\n")
        xref_pos = len(buf)
        buf.extend(f"xref\n0 {len(objs) + 1}\n".encode("latin-1"))
        buf.extend(b"0000000000 65535 f \n")
        for off in offsets[1:]:
            buf.extend(f"{off:010d} 00000 n \n".encode("latin-1"))
        buf.extend(
            f"trailer\n<< /Size {len(objs) + 1} /Root {catalog_id} 0 R /Info {info_id} 0 R >>\n"
            f"startxref\n{xref_pos}\n%%EOF\n".encode("latin-1")
        )
        return bytes(buf), total_pages


def build_one(idx, src_md, out_pdf, slug, category, title, summary):
    src_path = os.path.join(GUIDES_DIR, src_md)
    out_path = os.path.join(OUT_DIR, out_pdf)
    with open(src_path, "r", encoding="utf-8") as f:
        md_text = f.read()
    blocks = parse_markdown(md_text)
    toc_entries = [b[2] for b in blocks if b[0] == "heading" and b[1] == 2]
    pdf = PDFBuilder(title, f"Manual {idx:02d}", summary, idx)
    toc_slots = pdf.draw_cover_banner(toc_entries)
    h2_targets = pdf.render_blocks(blocks)
    data, npages = pdf.finalize_bytes(toc_slots, h2_targets)
    with open(out_path, "wb") as f:
        f.write(data)
    return out_path, npages, len(data), len(pdf.outlines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--verify", action="store_true")
    args = ap.parse_args()

    os.makedirs(OUT_DIR, exist_ok=True)
    catalog_lines = []
    print("=== Building 10 AmI x64 v0.7 PDF Manuals ===")
    for idx, (src_md, out_pdf, slug, cat, title, summary) in enumerate(MANUALS, start=1):
        out_path, npages, nbytes, nout = build_one(idx, src_md, out_pdf, slug, cat, title, summary)
        catalog_lines.append(f"{out_pdf}|{slug}|{cat}|{title}|{npages}|{summary}")
        print(f"  [{idx:02d}] {out_pdf:56s} {npages:2d}p  {nbytes // 1024:3d} KiB  {nout:2d} bookmarks")

    cat_path = os.path.join(OUT_DIR, "catalog.txt")
    with open(cat_path, "w", encoding="utf-8") as f:
        f.write("\n".join(catalog_lines) + "\n")
    print(f"Wrote {cat_path} ({len(catalog_lines)} entries)")

    if args.verify:
        print("\n=== Verifying PDFs with Poppler (pdfinfo + pdftotext) ===")
        bad = 0
        for _, out_pdf, _, _, _, _ in MANUALS:
            p = os.path.join(OUT_DIR, out_pdf)
            info = subprocess.run(["pdfinfo", p], capture_output=True, text=True)
            txt = subprocess.run(["pdftotext", p, "-"], capture_output=True, text=True)
            m_pg = re.search(r"Pages:\s+(\d+)", info.stdout)
            pages = int(m_pg.group(1)) if m_pg else 0
            ok = (info.returncode == 0 and txt.returncode == 0 and pages >= 1 and len(txt.stdout.strip()) >= 400)
            print(f"  [{'PASS' if ok else 'FAIL'}] {out_pdf:56s} pages={pages} text_chars={len(txt.stdout)}")
            if not ok:
                bad += 1
                print(info.stderr)
        if bad:
            print(f"FAIL: {bad} PDF(s) failed Poppler verification")
            return 1
        print("PASS: All 10 PDF manuals verified cleanly with Poppler.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
