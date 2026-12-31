#!/usr/bin/env python3
"""One-off generator for the width tables in src/ptfont.cpp.

Helvetica metrics come from Liberation Sans, Times metrics from Liberation Serif
(metric-compatible with Arial/Helvetica and Times New Roman), scaled to a 1000 unit em.
Covers Latin-1 codes 32..255 (undefined 127..159 get the space width).
Usage: python3 tools/gen_fontmetrics.py   -> rewrites the block between the GENERATED markers in src/ptfont.cpp
"""
import os, re, sys
from fontTools.ttLib import TTFont

DIR = "/usr/share/fonts/truetype/liberation"
FAMS = [("HELV", "LiberationSans"), ("TIMES", "LiberationSerif")]
STYLES = ["Regular", "Bold", "Italic", "BoldItalic"]   # index = bold + 2*italic

def widths(path):
    f = TTFont(path)
    cmap = f.getBestCmap(); hmtx = f["hmtx"]; upm = f["head"].unitsPerEm
    def w(cp):
        g = cmap.get(cp)
        return round(hmtx[g][0] * 1000.0 / upm) if g else None
    sp = w(32)
    out = []
    for c in range(32, 256):
        v = w(c) if not (127 <= c <= 159) else None
        if c == 0xA0: v = sp
        if c == 0xAD and v is None: v = w(0x2D)
        out.append(sp if v is None else v)
    return out

lines = []
for name, base in FAMS:
    for si, st in enumerate(STYLES):
        ws = widths(os.path.join(DIR, "%s-%s.ttf" % (base, st)))
        lines.append("// %s %s" % (name, st))
        lines.append("static const unsigned short %s_%d[224] = {" % (name, si))
        for i in range(0, 224, 16):
            lines.append("    " + ",".join(str(x) for x in ws[i:i + 16]) + ",")
        lines.append("};")
block = "\n".join(lines) + "\n"

target = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "ptfont.cpp")
src = open(target).read()
new = re.sub(r"(// ---- GENERATED BEGIN[^\n]*\n).*?(// ---- GENERATED END)", lambda m: m.group(1) + block + m.group(2), src, flags=re.S)
if new == src and block not in src:
    sys.exit("markers not found")
open(target, "w").write(new)
print("ok")
