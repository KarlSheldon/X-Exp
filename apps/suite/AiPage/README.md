# AiPage 2.0 (Amiga 68060 Desktop Publishing)

![AiPage 2.0 WYSIWYG Workspace](docs/screenshot.png)

Native **Motorola 68060** Desktop Publishing suite for **AmigaOS 3.1+**, inspired by **Gold Disk Professional Page 2.0** and cross-compiled with GCC (`m68k-amigaos-gcc -m68060 -m68881 -O2 -std=c99 -noixemul`).

Uses **`toolbar.library` v47.1** (window-attached menus and docked action toolbar) with automatic graceful fallback to stock AmigaOS 3.1/3.2 `gadtools.library` pull-down menus and built-in 3D-beveled **tabbed top toolbars**. Supports **Workbench**, **CyberGraphX v40+ RTG**, and **native AGA** displays.

## Highlights

- **Tabbed Top Toolbars & Professional Page 2.0 Menus**:
  - 6 full menus (`Project`, `Page`, `Box`, `Style`, `Edit`, `Toolbars`) with Right-Amiga shortcuts and `toolbar.library` v47 window-attached menu support.
  - **Tabbed Toolbars across the top** (default ON, with one-click `Stack` toggle):
    1. **File & View**: New, Open, Save, PDF, DOCX, Cut, Copy, Paste, Undo, Zoom (`Z-`, `100%`, `Z+`, `FW`, `FP`), Grid, Snap, Rulers, **Spell** (Post-Work check), **Live** (UK live toggle).
    2. **Tools**: Pointer (`Ptr`), Text Edit (`Text`), Text Box (`TBox`), Graphic Box (`GBox`), Rule/Line (`Line`), Shaded Rect (`Rect`), Oval (`Oval`), Hand Pan (`Hand`), Mop (`Mop`), Link Boxes (`Link`), Front, Back, Clone, Lock, Wrap, Delete.
    3. **Typography**: Font Picker (`Fonts`), Workbench Font (`WBFont`), Load Outline (`TTF+`), Size (`Sz-`/`Sz+`), Plain/Bold/Italic/Underline (`P`/`B`/`I`/`U`), Align (`L`/`C`/`R`/`J`), Leading (`Ld-`/`Ld+`), Text Color, Style Tags (`Head`/`Body`/`Quote`), Box Fill & Border.
    4. **Insert & Export**: Insert Text Block (`+Text`), Insert Graphic Box (`+Gfx`), Import DataType/Graphic/Text, Export PDF (Document / Current Sheet / Selected Box), Save Word `.docx`, Save RTF, Export DataType Graphic, Add Page, Page Setup, Alter Box.
  - Horizontal & Vertical Rulers with live cursor tracking, column & margin guides, snap-to-grid, Odd/Even **Template (Master) Pages**, proportional H/V scrollbars, and bottom Page Navigator (`|< < Pg X/Y > >|`) with interactive `UK:Live`/`UK:Post`, `Chk`, `[-]` `100%` `[+]` `FW` `FP` & `96dpi` controls.
- **UK English Spell Checker (Live In-Work & Post-Work Modes)**:
  - Backed by a bundled **63,482-word British English dictionary** (`Dictionaries/English_UK.dict`) plus a persistent user dictionary (`Dictionaries/User.dict`), strictly rejecting US-only spellings (`color`, `center`, `gray`, `realize`, `organize`, `catalog`, etc.) and suggesting their British English equivalents (`colour`, `centre`, `grey`, `realise`, `organise`, `catalogue`).
  - **Live (In-Work) Mode** (`UK:Live` / `Live` toolbar button / `Edit → Live Spell Check (UK)`): Draws crisp red wavy squiggle underlines beneath misspelled or non-UK words inside text blocks as you type and edit.
  - **Post-Work (Manual) Mode** (`UK:Post` / `--post-spell`): Disables live underlines while writing, and lets you run a full-document pass on demand via `Edit → Check Spelling (Post-Work)…`, the `Spell` toolbar icon, or the status-bar `Chk` button. Opens the interactive **UK Speller** dialog (`1–5` Replace with capitalisation preserved, `I` Ignore, `L` Learn to `User.dict`, `N` Next, `Esc` Close).
  - Preference persisted via `LIVE_SPELL=1|0` and `DICT_DRAWER=Dictionaries` in `Prefs/AiPage.prefs`.
- **Full ARexx Host & Macro Scripting (`AIPAGE.1`)**:
  - Native AmigaOS **`rexxsyslib.library` v36+** public ARexx host port (`AIPAGE.1`, auto-incrementing `AIPAGE.2`… or custom via `--rexx-port` / `REXXPORT=` ToolType), integrated into the `Wait()` event loop with `OPTIONS RESULTS` (`CreateArgstring`) support and standard return codes (`0` OK, `5` Warn, `10` Error, `20` Fatal).
  - **60+ ARexx Commands** covering documents (`NEW`, `OPEN`, `SAVE`, `INFO`, `QUIT`), pages & templates (`ADDPAGE`, `DELETEPAGE`, `GOTOPAGE`, `PAGESIZE`, `COLUMNS`, `TEMPLATE`), boxes (`ADDBOX`, `SELECTBOX`, `BOXINFO`, `MOVEBOX`, `RESIZEBOX`, `CLONEBOX`, `LINKBOX`, `BOXFILL`, `BOXBORDER`), typography (`SETTEXT`, `INSERTTEXT`, `GETTEXT`, `FONT`, `LOADFONT`, `FONTSIZE`, `STYLE`, `ALIGN`, `TEXTCOLOUR`, `STYLETAG`), clipboard & DataTypes (`CUT`, `COPY`, `PASTE`, `IMPORT`, `IMPORTGFX`, `IMPORTTEXT`), export (`EXPORTPDF`, `EXPORTDOCX`, `EXPORTRTF`, `EXPORTDT`, `SCREENSHOT`), scaling (`ZOOM`, `DPI`, `ASPECT`), and UK spell checking (`SPELLMODE`, `SPELLCHECK`, `SPELLWORD`, `SPELLLEARN`).
  - Run macros directly from **Project → Run ARexx Macro…** (`Amiga-R`, dispatches to `RexxMast` on AmigaOS with built-in fallback interpreter) or via CLI (`--rexx <script.rexx>`, `--rexx-cmd "<cmd>"`). Includes 3 ready-to-run macros in `Rexx/` (`CreateNewsletter.rexx`, `BatchExportPDF.rexx`, `UKSpellAudit.rexx`).
- **Enhanced Display Scaling**:
  - Smooth 25%–400% zoom steps (`25, 33, 50, 67, 75, 100, 125, 150, 200, 300, 400%`), **Fit Page Width** (`FW`), **Fit Whole Page** (`FP`), **Fit Selection** (`FS`), and cursor/viewport-centered zooming.
  - DPI-aware X/Y scaling (`72 / 96 / 120 / 144 DPI` presets + automatic Amiga AGA/PAL/NTSC non-laced **2:1 pixel aspect ratio** correction, persisted via `DPI` and `ASPECT_2X` in `Prefs/AiPage.prefs`).
  - Pure-integer **16.8 fixed-point bilinear** graphic scaling (fast on MC68060, zero FPU inner loop) and **2×2 supersampled anti-aliased** bitmap fallback font scaling alongside 4×4 supersampled outline font rendering.
- **Full Outline & Intuition/Workbench Typography**:
  - **TrueType (`.ttf` / `.ttc`)**, **OpenType CFF (`.otf`)**, and **Compugraphic Intellifont (`.type` / `.otag` + native `bullet.library` v39+ bridge)** via pure C99 integer/fixed-point 4×4 supersampled anti-aliased scanline rasterizer with 128-slot LRU glyph cache and kerning.
  - **Intuition / Workbench Fonts**: Native `diskfont.library` (`OpenDiskFont`/`AvailFonts`), live Workbench screen font registration, `.font` + Amiga Hunk `DiskFontHeader` (`DFH_ID=0x0F80`) parser, and native ASL `FontRequester` (`Style → Workbench Font…`).
  - Built-in fallback slots (`SoftSerif`, `SoftSans`, `Topaz`, `Courier`) plus bundled Workbench & Intellifont assets under `Fonts/`.
- **Editable Text & Graphic Blocks**:
  - Click and drag to create, move, and resize Text Boxes, Graphic Boxes, Rules, Shaded Rectangles, and Ovals.
  - Double-click any Text Box (or use the Text tool) to edit copy inline on the page with live word-wrap, alignment, style tags, and linked-box story flow.
  - Bring to Front / Send to Back, Clone, Lock/Unlock, Text Wrap (impermeable runaround), and 24-level Undo.
- **Amiga IFF Clipboard & Full DataTypes Import/Export**:
  - Native `iffparse.library` Clipboard units **0–9**: `FORM FTXT` text, `FORM ILBM` graphics, internal rich DTP box paste, and DataTypes `DTST_CLIPBOARD` picture fallback.
  - **DataTypes Import**: Pure-C decoders for IFF `FORM ILBM`/`PBM`, PNG, BMP, PPM, IFF `FORM FTXT`, and plain ASCII, plus native AmigaOS `datatypes.library` (`GID_PICTURE` & `GID_TEXT`) fallback.
  - **DataTypes Export**: Export selected graphic box or rendered page sheet to 24-bit ByteRun1 IFF `FORM ILBM`, 24-bit BMP, PPM, IFF `FORM FTXT`, or plain text.
- **Native Format, PDF 1.4, and Microsoft Word Export**:
  - **Own Format (`.aipg`)**: Big-endian Amiga IFF `FORM AIPG` container (`VERS`, `FONT`, `STAG`, `PAGE`, `BOXH` with embedded 24-bit ByteRun1 ILBM graphics) for lossless save/load.
  - **PDF 1.4 Export (`.pdf`)**: Export **Whole Document**, **Current Sheet (Page)**, or **Selected Box** with vector shapes, borders, fills, Base-14 Type 1 typography, and 24-bit RGB Image XObjects.
  - **Microsoft Word (`.docx`) & RTF (`.rtf`)**: Pure-C OOXML `.docx` ZIP writer and Enhanced RTF writer preserving pages, headings, styles, colors, alignment, and graphic frame annotations.

## Building

```sh
# Build host binary + run automated regression suite + generate Workbench icons & assets
make host-test host icon

# Cross-compile Amiga 68060 executable + icons + support assets
# (uses Docker amigadev/crosstools:m68k-amigaos if m68k-amigaos-gcc is not on PATH)
./build-amiga.sh
```

## CLI Usage

```text
AiPage [options] [document.aipg]
  --tabbed-toolbars           Use tabbed toolbars across top (default)
  --stacked-toolbars          Show toolbars stacked across top
  --tab <file|tools|type|ins> Select initial toolbar tab
  --no-toolbar                Disable toolbar.library (use built-in chrome)
  --zoom <25..400|fw|fp|fs>   Initial zoom percentage or Fit Width / Page / Selection
  --dpi <36..288>             Override screen DPI
  --aspect <1:1|2:1>          Pixel aspect ratio (2:1 for AGA non-laced)
  --clip-unit <0..9>          Select Amiga IFF clipboard unit
  --font <path>               Load TTF/OTF/Intellifont/WB .font
  --wb-font <name[:size]>     Load Intuition/Workbench font
  --list-fonts                List all loaded fonts and exit
  --import <file>             Import DataType graphic/text
  --export-pdf <out.pdf>      Export whole publication as PDF 1.4
  --export-pdf-page <out.pdf> Export current sheet as PDF 1.4
  --export-pdf-sel <out.pdf>  Export selected box as PDF 1.4
  --export-docx <out.docx>    Save publication as Microsoft Word .docx
  --export-rtf <out.rtf>      Save publication as Rich Text Format .rtf
  --export-dt <out.ilbm|bmp>  Export graphic/page via DataTypes/ILBM/BMP
  --live-spell                Enable live UK English in-work spell checking
  --post-spell / --manual-spell  Use post-work manual UK spell checking
  --spell                     Run post-work UK English spell check and exit
  --rexx-port <name>          Override ARexx host port name (default AIPAGE.1)
  --rexx <script.rexx>        Execute ARexx script against document
  --rexx-cmd "<cmd>"          Execute an ARexx command (up to 8x)
  --dump <out.ppm>            Render WYSIWYG workspace screenshot to PPM
  --info                      Print document summary and exit
  --version                   Print version and target info
```

## Documentation

- [User Manual](docs/MANUAL.md)
- [AmigaGuide Manual](docs/AiPage.guide)

## License

MIT License — see [LICENSE](LICENSE).
