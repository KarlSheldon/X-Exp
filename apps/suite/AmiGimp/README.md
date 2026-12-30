# AmiGimp 3.2 (Amiga 68060 Port of GIMP 3.2)

![AmiGimp 3.2 Workspace](docs/screenshot.png)

Native **Motorola 68060** image manipulation and raster/vector studio for **AmigaOS 3.1+**, modeled on **GIMP 3.2** (`https://download.gimp.org/gimp/v3.2/`) and cross-compiled with GCC (`m68k-amigaos-gcc -m68060 -m68881 -O2 -std=c99 -noixemul`).

Uses **`toolbar.library` v47.1** for window-attached menus (`WA_WindowMenu` / `TB_SetWindowMenu`) and a docked **icon + text ribbon toolbar** (`TBF_SHOWLABEL`), with automatic graceful fallback to stock AmigaOS 3.1/3.2 `gadtools.library` pull-down menus and a built-in dark-slate **GIMP 3.2 tabbed icon/text ribbon** with 16×16 icons on every tab header, ribbon button, and dock tab. Supports **CyberGraphX v40+ / Picasso96 RTG** and native **AGA / Workbench** displays.

## Highlights

- **Full ARexx Support (`rexxsyslib.library` + `AMIGIMP.1`)**:
  - Public AmigaOS ARexx port (`AMIGIMP.1`..`AMIGIMP.9`) integrated directly into the Intuition `Wait()` event loop with standard `RC` and `RESULT` (`CreateArgstring`) replies.
  - 60+ ARexx commands covering image I/O, DataTypes, layers, non-destructive filters, painting, selections, clipboard, enhanced scaling, and queries (`GETWIDTH`, `GETHEIGHT`, `GETLAYERS`, `GETINFO`, `VERSION`).
  - `ARexx` menu (`Run ARexx Script...` + 4 built-in macros), bundled `Rexx/*.rexx` sample scripts, and CLI `--rx` / `--rx-script` batch automation.
- **Enhanced On-Screen Scaling**:
  - Toggleable **16.8 fixed-point bilinear smooth scaling** (`Smooth` vs `Pixel` nearest-neighbor) optimized for Motorola 68060.
  - **DPI-aware display scaling** (`72 / 96 / 120 / 144 DPI`) + **AGA/PAL/NTSC 2:1 non-laced pixel aspect ratio correction** (auto-detected on native AGA screens, toggleable via `View` menu, status bar, CLI, or ARexx).
  - Smooth 13-step zoom (`25%`–`800%`), **Fit Window**, **Fit Width**, and **Fit Selection**.
- **Full Amiga IFF Clipboard Support (Units 0–9)**:
  - Native `iffparse.library` Clipboard units **0–9**: Copy/Cut/Paste selection regions or layers as 24-bit ByteRun1 **IFF `FORM ILBM`** and Text Layers as **IFF `FORM FTXT`**.
  - **Copy Visible**, **Paste as New Layer**, **Paste into Active Layer**, **Paste Clipboard Text Layer**, **Clear Clipboard**, **Clipboard Info**, and native `datatypes.library` `DTST_CLIPBOARD` picture fallback.
- **Full DataTypes Import & Export**:
  - **Import**: Pure-C decoders for **PNG** (8-bit Gray/RGB/Indexed/GA/RGBA + RFC 1951 inflate), **IFF `FORM ILBM` / `PBM`**, **BMP** (24/32-bit), **TGA**, **PPM**, **XCF**, **IFF `FORM FTXT`**, and plain text (as GIMP 3.2 Text Layer), plus native AmigaOS `datatypes.library` (`GID_PICTURE` & `GID_TEXT`) fallback.
  - **Export**: Export Composited Image, **Selection Region**, or **IFF `FORM FTXT`** text to PNG, 24-bit ByteRun1 ILBM, BMP, TGA, PPM, XCF, or FTXT.
- **Icons on Tabbed / Ribbon Toolbars & Docks**:
  - 16×16 procedural ARGB32 icons on **every Ribbon Tab header** (`File & Edit`, `Paint & Draw`, `Select & Xform`, `Layers & Colors`, `Filters (NDE)`), every Ribbon action button (with text labels), every Right Dock tab (`Layers`, `Channels`, `Paths`, `History`, `Color`, `Brush`, `Swatches`, `Histogram`), and the `toolbar.library` v47 docked strip.
- **GIMP 3.2 Non-Destructive Workflow**:
  - **Vector Layers** (`[V]`) and **Text Layers** (`[T]`) with `Rasterize` / `Revert Rasterize`, **Non-Destructive Filters (`[fx]`)**, **Overwrite Paint Mode**, **Vibrance**, and **CMYK Total Ink Coverage %**.

## Building

```sh
# Build host binary + run automated regression suite + generate Workbench icons & support assets
make host-test host icon assets

# Cross-compile Amiga 68060 executable + icons + support assets
./build-amiga.sh
```

## CLI Usage

```text
AmiGimp [options] [image.xcf|png|ilbm|bmp|ppm|tga|ftxt]
  --width <px>          Window width (default 1024)
  --height <px>         Window height (default 680)
  --zoom <25..800>      Initial zoom percentage
  --enhanced-scaling    Enable 16.8 fixed-point bilinear scaling (default)
  --nearest-scaling     Use crisp nearest-neighbor pixel scaling
  --dpi <36..288>       Override screen DPI (72/96/120/144)
  --aspect-2x           Enable AGA/PAL/NTSC 2:1 pixel aspect correction
  --clip-unit <0..9>    Amiga IFF clipboard unit
  --rx <command>        Execute an ARexx command and print RESULT
  --rx-script <file>    Execute an ARexx script file (.rexx)
  --export <file>       Export composited image (.png/.ilbm/.bmp/.tga/.ppm/.xcf)
  --dump <out.png>      Render full GIMP 3.2 workspace screenshot to PNG/PPM
  --info                Print image info and exit
  --version             Print version and exit
```

## Documentation

- [User Manual](docs/MANUAL.md)
- [AmigaGuide Manual](docs/AmiGimp.guide)

## License

MIT License — see [LICENSE](LICENSE).
