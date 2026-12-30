#!/usr/bin/env python3
"""Generate AmiGimp 3.2 support assets (Prefs, GIMP .gpl palette, ARexx scripts, sample artwork)."""
import os
import sys


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "support"
    for d in ("Prefs", "Palettes", "Brushes", "Samples", "Rexx", "Docs"):
        os.makedirs(os.path.join(root, d), exist_ok=True)

    with open(os.path.join(root, "Prefs", "AmiGimp.prefs"), "w", encoding="utf-8") as f:
        f.write(
            "# AmiGimp 3.2.1 Preferences (Amiga 68060)\n"
            "WIDTH=1024\n"
            "HEIGHT=680\n"
            "TOOLBAR=YES\n"
            "WINMENU=YES\n"
            "RIBBON=YES\n"
            "DOCKS=YES\n"
            "RULERS=YES\n"
            "GRID=NO\n"
            "ENHANCED_SCALING=YES\n"
            "DPI=96\n"
            "ASPECT_2X=AUTO\n"
            "CLIPUNIT=0\n"
            "AREXX_PORT=AMIGIMP.1\n"
        )

    gpl_colors = [
        (0, 0, 0, "Black"), (34, 32, 52, "Deep Slate"), (69, 40, 60, "Plum"),
        (102, 57, 49, "Umber"), (143, 86, 59, "Sienna"), (223, 113, 38, "Amiga Orange"),
        (217, 160, 102, "Sand"), (238, 195, 154, "Peach"), (251, 242, 54, "Yellow"),
        (153, 229, 80, "Lime"), (106, 190, 48, "Green"), (55, 148, 110, "Teal"),
        (75, 105, 47, "Moss"), (82, 75, 36, "Olive"), (50, 60, 57, "Pine"),
        (63, 63, 116, "Indigo"), (48, 96, 130, "Steel Blue"), (91, 110, 225, "Royal"),
        (99, 155, 255, "Sky Blue"), (95, 205, 228, "Cyan"), (203, 219, 252, "Ice"),
        (255, 255, 255, "White"), (155, 173, 183, "Silver"), (132, 126, 135, "Pewter"),
        (105, 106, 106, "Grey"), (89, 86, 82, "Charcoal"), (118, 66, 138, "Violet"),
        (172, 50, 50, "Crimson"), (217, 87, 99, "Coral"), (215, 123, 186, "Rose"),
        (143, 151, 74, "Sage"), (138, 111, 48, "Ochre"),
    ]
    with open(os.path.join(root, "Palettes", "Amiga32.gpl"), "w", encoding="utf-8") as f:
        f.write("GIMP Palette\nName: Amiga 32 Artist\nColumns: 8\n#\n")
        for r, g, b, name in gpl_colors:
            f.write(f"{r:3d} {g:3d} {b:3d}\t{name}\n")

    with open(os.path.join(root, "Brushes", "Brushes.txt"), "w", encoding="utf-8") as f:
        f.write(
            "AmiGimp 3.2 Procedural Brush Set\n"
            "================================\n"
            "1. Round Soft (adjustable hardness)\n"
            "2. Round Hard (pixel-crisp)\n"
            "3. Square Block\n"
            "4. Calligraphy Nib\n"
            "5. Star Sparkle\n"
            "6. Airbrush Soft Spray\n"
            "7. Charcoal Grain\n"
            "8. Crosshatch Pen\n"
        )

    # Sample ARexx Scripts
    with open(os.path.join(root, "Rexx", "Demo_ARexx.rexx"), "w", encoding="utf-8") as f:
        f.write(
            "/* AmiGimp 3.2 ARexx Demo Script */\n"
            "ADDRESS 'AMIGIMP.1'\n"
            "OPTIONS RESULTS\n"
            "SCALING SMOOTH\n"
            "VIBRANCE\n"
            "NEWTEXTLAYER \"ARexx 68060\"\n"
            "GETINFO\n"
        )

    with open(os.path.join(root, "Rexx", "Batch_Export.rexx"), "w", encoding="utf-8") as f:
        f.write(
            "/* Export current composition to PNG and Amiga IFF ILBM */\n"
            "ADDRESS 'AMIGIMP.1'\n"
            "EXPORTPNG RAM:output.png\n"
            "EXPORTILBM RAM:output.ilbm\n"
        )

    w, h = 160, 120
    ppm_path = os.path.join(root, "Samples", "ColorBars.ppm")
    with open(ppm_path, "wb") as f:
        f.write(f"P6\n{w} {h}\n255\n".encode("ascii"))
        bars = [
            (235, 235, 235), (235, 235, 16), (16, 235, 235), (16, 235, 16),
            (235, 16, 235), (235, 16, 16), (16, 16, 235), (16, 16, 16),
        ]
        row = bytearray()
        for x in range(w):
            c = bars[(x * 8) // w]
            row.extend(c)
        for _ in range(h):
            f.write(row)

    print(f"Generated AmiGimp support assets in {root}")


if __name__ == "__main__":
    main()
