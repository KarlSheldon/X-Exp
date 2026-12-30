#!/usr/bin/env python3
"""
Extracts clean-room reference checklists (AmigaDOS 3.1 command templates,
ARexx built-in functions, Kickstart library names, and RDB notes) from
cached OCR PDFs in /tmp/amigadev_books into docs/specs/.
"""
import os
import re
import subprocess
import sys

BOOKS_DIR = sys.argv[1] if len(sys.argv) > 1 else "/tmp/amigadev_books"
OUT_DIR = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "docs", "specs"
)

def pdftotext(path, max_pages=None):
    cmd = ["pdftotext", "-layout"]
    if max_pages:
        cmd += ["-l", str(max_pages)]
    cmd += [path, "-"]
    res = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    return res.stdout if res.returncode == 0 else ""

def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    dos_pdf = os.path.join(BOOKS_DIR, "AmigaDOS_Quick_Reference.pdf")
    if os.path.exists(dos_pdf):
        txt = pdftotext(dos_pdf, max_pages=40)
        cmds = sorted(set(re.findall(r"(?m)^\s*([A-Z][A-Za-z0-9]{1,18})\s+[A-Z0-9_/,\s=-]{3,}", txt)))
        with open(os.path.join(OUT_DIR, "amigados_commands.md"), "w") as f:
            f.write("# AmigaDOS 3.1 Reference Checklists (extracted from AmigaDOS Quick Reference)\n\n")
            f.write("## Detected Command Headings\n\n")
            for c in cmds[:200]:
                f.write(f"- `{c}`\n")
            f.write("\n## Raw Excerpt (first 6000 chars)\n\n```text\n")
            f.write(txt[:6000])
            f.write("\n```\n")
        print(f"Wrote amigados_commands.md ({len(txt)} chars scanned)")

    inc_pdf = os.path.join(BOOKS_DIR, "Includes_and_Autodocs_3rd.pdf")
    if os.path.exists(inc_pdf):
        txt = pdftotext(inc_pdf, max_pages=25)
        libs = sorted(set(re.findall(r"\b([a-z0-9_]+\.(?:library|device|resource))\b", txt)))
        with open(os.path.join(OUT_DIR, "lvo_tables.md"), "w") as f:
            f.write("# Kickstart 3.1 Library/Device/Resource Index (from RKR Includes & Autodocs 3rd Ed)\n\n")
            for l in libs:
                f.write(f"- `{l}`\n")
            f.write("\n## Raw TOC Excerpt\n\n```text\n")
            f.write(txt[:5000])
            f.write("\n```\n")
        print(f"Wrote lvo_tables.md ({len(libs)} modules indexed)")

    arexx_pdf = os.path.join(BOOKS_DIR, "Amiga_OS_3.1_ARexx.pdf")
    if os.path.exists(arexx_pdf):
        txt = pdftotext(arexx_pdf, max_pages=25)
        with open(os.path.join(OUT_DIR, "arexx_spec.md"), "w") as f:
            f.write("# ARexx Specification Notes (from AmigaOS 3.1 ARexx Manual)\n\n```text\n")
            f.write(txt[:5000])
            f.write("\n```\n")
        print(f"Wrote arexx_spec.md ({len(txt)} chars scanned)")

    hd_pdf = os.path.join(BOOKS_DIR, "Amiga_Hard_Drive_Users_Guide.pdf")
    if os.path.exists(hd_pdf):
        txt = pdftotext(hd_pdf, max_pages=25)
        with open(os.path.join(OUT_DIR, "rdb_spec.md"), "w") as f:
            f.write("# Amiga Hard Drive / RDB Reference Notes\n\n```text\n")
            f.write(txt[:5000])
            f.write("\n```\n")
        print(f"Wrote rdb_spec.md ({len(txt)} chars scanned)")

if __name__ == "__main__":
    main()
