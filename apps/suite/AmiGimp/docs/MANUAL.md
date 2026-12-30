# AmiGimp 3.2.1 User Manual

## 1. System Requirements

- **CPU**: Motorola 68060 with FPU (`-m68060 -m68881 -O2 -noixemul`)
- **OS**: AmigaOS 3.1 / 3.2+ (`intuition.library` v39+, `graphics.library` v39+, `gadtools.library` v39+)
- **Display**: CyberGraphX v40+ / Picasso96 RTG or native AGA/Workbench fallback
- **Optional Libraries**: `toolbar.library` v47.1+, `rexxsyslib.library` v36+, `asl.library` v38+, `iffparse.library` v37+, `datatypes.library` v39+

## 2. Interface & Icon-Bearing Tabbed Ribbon

- **Window Menu Bar**: `File`, `Edit`, `Select`, `View`, `Image`, `Layer`, `Colors`, `Filters`, `ARexx`.
- **Tabbed Icon/Text Ribbon**: 5 tabs (`File & Edit`, `Paint & Draw`, `Select & Xform`, `Layers & Colors`, `Filters (NDE)`), each with a 16×16 tab icon and dedicated 16×16 icon+text buttons.
- **Left Dock**: 19-tool GIMP Toolbox, FG/BG color swatches, and Tool Options.
- **Right Dock**: Icon-labeled tabs for `Layers`, `Channels`, `Paths`, `History` (upper) and `Color`, `Brush`, `Swatches`, `Histogram` (lower).
- **Status Bar**: Live `(X,Y)`, dimensions, layer index, clipboard unit, status message, `[Smooth]`/`[Pixel]` enhanced scaling toggle, `[96dpi]` DPI cycle button, and `[-]` `100%` `[+]` `[Fit]` zoom controls.

## 3. Enhanced On-Screen Scaling

- **Enhanced Bilinear Scaling**: Uses pure-integer 16.8 fixed-point bilinear interpolation for smooth zoomed display (toggle via `View → Enhanced Bilinear Scaling`, Ribbon `Scale` button, status bar `Smooth`/`Pixel`, or ARexx `SCALING SMOOTH|NEAREST`).
- **DPI Scaling**: Cycle `72 / 96 / 120 / 144 DPI` via `View → Cycle Screen DPI` or status bar.
- **AGA 2:1 Aspect Ratio**: Auto-detected on native non-laced AGA screens (`>=600x<=300`), toggleable via `View → AGA 2:1 Aspect Ratio` or `--aspect-2x`.

## 4. Full Amiga IFF Clipboard (Units 0–9)

- Copy/Cut active layer or selection as 24-bit ByteRun1 `FORM ILBM` (or Text Layers as `FORM FTXT`).
- Supports `Copy Visible`, `Paste as New Layer`, `Paste into Active Layer`, `Paste Clipboard Text Layer`, `Cycle Clipboard Unit (0-9)`, `Clipboard Info`, `Clear Clipboard`, and AmigaOS `DTST_CLIPBOARD` picture fallback.

## 5. Full DataTypes Import & Export

- **Import**: Pure-C PNG (with RFC 1951 inflate), IFF ILBM/PBM, BMP, TGA, PPM, XCF, IFF FTXT, and plain text, plus native `datatypes.library` (`GID_PICTURE` & `GID_TEXT`) fallback.
- **Export**: Composited image, active selection (`Export Selection...`), or Text Layer (`Export IFF FTXT Text...`) to PNG, ILBM, BMP, TGA, PPM, XCF, or FTXT.

## 6. ARexx Port (`AMIGIMP.1`)

Send commands to `AMIGIMP.1` from any AmigaOS ARexx script or via `ARexx → Run ARexx Script...`:

```rexx
/* Example AmiGimp 3.2 ARexx Script */
ADDRESS 'AMIGIMP.1'
OPTIONS RESULTS
SCALING SMOOTH
DPI 96
VIBRANCE
NEWTEXTLAYER "Rendered on Amiga 68060"
EXPORTPNG RAM:amigimp_out.png
EXPORTILBM RAM:amigimp_out.ilbm
GETINFO
SAY RESULT
```
