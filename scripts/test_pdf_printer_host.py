#!/usr/bin/env python3
"""Host-side Poppler validation for clean-room Graphics PDF 1.4 Printer Driver.

Generates PDFs via build/linux-full/test_workbench_subsystems --dump-pdfs <tmpdir>,
validates every PDF with pdfinfo, pdftoppm -png -r 72, and pdftotext, checks
page geometry, copy counts, text extraction, chromatic colour output, and
strictly achromatic monochrome output.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

from PIL import Image

REPO = "/home/antigravity/AmigaDev"
BIN = os.path.join(REPO, "build/linux-full/test_workbench_subsystems")
ASSETS = os.path.join(REPO, "build/linux-full/wb_assets")


def run_cmd(args):
    res = subprocess.run(args, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"Command failed ({res.returncode}): {' '.join(args)}\nSTDERR:\n{res.stderr}\nSTDOUT:\n{res.stdout}")
    return res.stdout, res.stderr


def parse_pdfinfo(path):
    out, err = run_cmd(["pdfinfo", path])
    if err.strip():
        raise RuntimeError(f"pdfinfo stderr on {path}: {err}")
    info = {}
    for line in out.splitlines():
        if ":" in line:
            k, v = line.split(":", 1)
            info[k.strip()] = v.strip()
    return info


def analyze_png(png_path):
    img = Image.open(png_path).convert("RGB")
    px = list(getattr(img, "get_flattened_data", img.getdata)())
    chromatic = 0
    non_white = 0
    non_black = 0
    max_chroma = 0
    for r, g, b in px:
        mx = max(r, g, b)
        mn = min(r, g, b)
        diff = mx - mn
        if diff > max_chroma:
            max_chroma = diff
        if diff > 30:
            chromatic += 1
        if r < 245 or g < 245 or b < 245:
            non_white += 1
        if r > 10 or g > 10 or b > 10:
            non_black += 1
    return {
        "size": img.size,
        "total": len(px),
        "chromatic": chromatic,
        "max_chroma": max_chroma,
        "non_white": non_white,
        "non_black": non_black,
    }


def main():
    if not os.path.exists(BIN):
        print(f"FAIL: missing binary {BIN}", file=sys.stderr)
        return 1
    tmp = tempfile.mkdtemp(prefix="amiga_pdf_test_")
    try:
        out, _ = run_cmd([BIN, ASSETS, "--dump-pdfs", tmp])
        print(out.strip())

        expected = {
            "boing_colour.pdf":      {"pages": 1, "w": 595, "h": 842, "mode": "color"},
            "amiga_mono_gray.pdf":   {"pages": 1, "w": 595, "h": 842, "mode": "mono"},
            "palette_mono_1bit.pdf": {"pages": 1, "w": 595, "h": 842, "mode": "mono"},
            "auto_mono_gray.pdf":    {"pages": 1, "w": 595, "h": 842, "mode": "mono"},
            "auto_mono_1bit.pdf":    {"pages": 1, "w": 595, "h": 842, "mode": "mono"},
            "readme_colour.pdf":     {"pages": 1, "w": 595, "h": 842, "mode": "color", "text": "Welcome to AmigaOS68k"},
            "readme_mono.pdf":       {"pages": 1, "w": 595, "h": 842, "mode": "mono",  "text": "Welcome to AmigaOS68k"},
            "landscape_letter.pdf":  {"pages": 2, "w": 792, "h": 612, "mode": "color"},
            "testpage_colour.pdf":   {"pages": 1, "w": 595, "h": 842, "mode": "color"},
            "testpage_mono.pdf":     {"pages": 1, "w": 595, "h": 842, "mode": "mono"},
        }

        for name, spec in expected.items():
            pdf_path = os.path.join(tmp, name)
            if not os.path.isfile(pdf_path):
                raise RuntimeError(f"Missing generated PDF: {pdf_path}")

            info = parse_pdfinfo(pdf_path)
            pages = int(info.get("Pages", "0"))
            if pages != spec["pages"]:
                raise RuntimeError(f"{name}: expected {spec['pages']} pages, got {pages}")

            ps_str = info.get("Page size", "")
            m = re.match(r"(\d+(?:\.\d+)?)\s*x\s*(\d+(?:\.\d+)?)", ps_str)
            if not m:
                raise RuntimeError(f"{name}: unparseable Page size '{ps_str}'")
            pw, ph = round(float(m.group(1))), round(float(m.group(2)))
            if abs(pw - spec["w"]) > 1 or abs(ph - spec["h"]) > 1:
                raise RuntimeError(f"{name}: expected page size {spec['w']}x{spec['h']}, got {pw}x{ph}")

            if "text" in spec:
                txt, err = run_cmd(["pdftotext", pdf_path, "-"])
                if err.strip():
                    raise RuntimeError(f"{name}: pdftotext stderr: {err}")
                if spec["text"] not in txt:
                    raise RuntimeError(f"{name}: pdftotext missing '{spec['text']}'\nGOT:\n{txt[:300]}")

            prefix = os.path.join(tmp, "render_" + os.path.splitext(name)[0])
            _, err = run_cmd(["pdftoppm", "-png", "-r", "72", "-f", "1", "-l", "1", pdf_path, prefix])
            if err.strip():
                raise RuntimeError(f"{name}: pdftoppm stderr: {err}")
            png_path = prefix + "-1.png"
            if not os.path.isfile(png_path):
                png_path = prefix + "-01.png"
            if not os.path.isfile(png_path):
                raise RuntimeError(f"{name}: pdftoppm did not emit PNG at {prefix}-1.png")

            stats = analyze_png(png_path)
            if stats["non_white"] == 0 or stats["non_black"] == 0:
                raise RuntimeError(f"{name}: blank rendered page stats={stats}")
            if spec["mode"] == "color":
                if stats["chromatic"] == 0:
                    raise RuntimeError(f"{name}: expected chromatic colour pixels, got stats={stats}")
            else:
                if stats["max_chroma"] != 0:
                    raise RuntimeError(f"{name}: mono PDF had non-gray pixels max_chroma={stats['max_chroma']}")

            print(
                f"  [OK] {name:22s} {pages}pg {pw}x{ph}pt "
                f"size={os.path.getsize(pdf_path):6d}B mode={spec['mode']:5s} "
                f"chromatic={stats['chromatic']:6d} max_chroma={stats['max_chroma']}"
            )

        print(f"\n[PDF-HOST] PASS: All {len(expected)} PDFs validated with Poppler (pdfinfo/pdftoppm/pdftotext)!")
        return 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
