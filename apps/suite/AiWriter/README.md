# AiWiter 1.0 (Amiga 68060 Word Processor)

Native **Motorola 68060** word processor for AmigaOS 3.1+ named **`AiWiter`**, cross-compiled with GCC (`m68k-amigaos-gcc -m68060 -m68881 -O2 -std=c99 -noixemul`).

Uses **`toolbar.library` v47.1** (window-attached menus and docked action toolbar) with automatic graceful fallback to stock AmigaOS 3.1/3.2 `gadtools.library` pull-down menus and built-in 3D-beveled toolbars. Supports **Workbench (`-WB`)**, **CyberGraphX v40+ RTG (`-CL` / `--rtg`)**, and **native AGA (`-CN` / `--aga`)** displays.

## Highlights

- **Configurable Stacked Top Toolbars & `Toolbars` Menu**:
  - 9 full menus (`Project`, `Edit`, `Page`, `Toolbars`, `Text`, `Graphics`, `Extras`, `Styles`, `ARexx`) with Right-Amiga shortcuts.
  - All three toolbars sit horizontally at the top of the window — zero side toolbar stealing page width:
    1. **Action Toolbar** (28 px): New, Open, Save, Print | Cut, Copy, Paste, Undo | Bold, Italic, Underline | Find, Speller, Zoom Out, Zoom In (native `toolbar.library` v47 `TB_DOCK_TOP` or built-in 3D bevels).
    2. **Format Toolbar** (26 px): Style, Font, Size, P/B/I/U, Left/Center/Right/Full justification, 1/1½/2/V spacing, L/R/C/D tab stop selectors, Hyphenation toggle, Body/LM/RM Master Page selectors, Ruler toggle.
    3. **Drawing Toolbar** (28 px): Text I-beam, Select Graphic, Line, Ortho-Line, Box, Oval, Crop | Insert ILBM, Bring Front, Send Back | Page Setup.
  - The **`Toolbars`** menu toggles **Tabbed Toolbars** (compact `Action` | `Format` | `Drawing` tab strip showing **1 toolbar row per tab** with a quick `Stack` toggle button) or switches back to stacked rows, toggles each bar independently (`Action Toolbar`, `Format Toolbar`, `Drawing Toolbar`), and includes **Show All Toolbars** / **Hide All Toolbars**. State persists in `Prefs/AiWiter.prefs` (`SHOW_TB_ACTION`, `SHOW_TB_FORMAT`, `SHOW_TB_DRAW`, `TABBED_TOOLBARS`).
  - Horizontal & Vertical Rulers with Left/Right Margin markers, First-Line Indent, Hyphen Hot-Zone shade, and click-to-place Tab Stops.
  - WYSIWYG paper sheet on grey pasteboard with page tab, section tab, margin/column guides, embedded graphics, selection highlights, proportional H/V scrollbars, and bottom status bar (`Ln`, `Pos`, `|< < Page X/Y > >|`, word count, interactive `[-]` zoom `[+]`, `Fit`/`FW`/`FP`, optional DPI badge, clickable `UK:Live`/`UK:Man`/`UK:Chk` spell toggle, status).
- **Enhanced Display Scaling**:
  - 25%–400% zoom, **Fit Page Width** (`FW`), and **Fit Whole Page** (`FP`).
  - DPI-aware layout (72/96/120/144 DPI presets + automatic AGA non-laced 72×36 2:1 pixel aspect correction).
  - Pure-integer 16.8 bilinear ILBM scaling and smooth horizontal panning.
- **Rich Word Processing, Outline & Intuition/Workbench Typography**:
  - Built-in anti-aliased **TrueType (`.ttf`/`.ttc`)**, **OpenType CFF (`.otf`)**, and **Compugraphic Intellifont (`.type`/`.otag` + native AmigaOS `bullet.library` v39+ bridge)** outline font engine using pure C99 integer/fixed-point math with a 4×4 supersampled scanline rasterizer, 128-slot lazy LRU glyph cache, and pair kerning.
  - Native **Amiga Intuition / Workbench font** support (`[WB]`, `.font` + Hunk `DiskFontHeader` `DFH_ID=0x0F80` parser for host & `vamos`, plus `diskfont.library` `OpenDiskFont`/`AvailFonts`, live Workbench/Intuition screen font registration, and native ASL `FontRequester` via **Text → Workbench Font…** `R-Amiga+-` or the **`WB Font…`** button in Font Picker). Renders crisp 1:1 native strikes and smooth 4×4 integer supersampled AA when scaled/styled.
  - Classic built-in `SoftSerif`, `SoftSans`, `Topaz`, and `Courier` fallback slots remain available (8–96 pt, bold, italic with oblique %, underline, double underline, strikethrough, super/subscript, width %, small/all caps, 8 colors).
  - Bundled open-licensed fonts under `Fonts/`: `LiberationSerif.ttf` (TTF), `LiberationSans.ttf` (TTF), `Loma.otf` (OpenType CFF), `SoftTimes.otag`/`.type` (Intellifont `CGI2` v2), plus authentic Amiga `TYPE_LOADSEG` disk fonts `WBHelvetica.font` (11/13/18), `WBTimes.font` (11/15/24), and `WBTopaz.font` (8/11) — see `Fonts/FONTS_LICENSE.txt` and `Documents/FontShowcase.fw`.
  - Named styles (`No Style`, `Body Text`, `Headline`, `Subhead 1`, `Subhead 2`, `Outline 1`–`Outline 4`) and outline Promote/Demote.
  - 32-level undo stack, Copy/Paste Ruler, dynamic `DATE`/`TIME`/`PAGE`/`MERGE` fields, paragraph sorting, document statistics, 1–4 snaking columns, Master Pages, Headers & Footers, and extended cursor navigation.
- **Wide Document Formats, DataTypes & Full IFF Clipboard**:
  - Native big-endian **IFF `FORM SWRT`** save/load with `.BAK` backup option, table-row metadata (`table_flags`), and portable `FONT` table chunk remapping (including `FW_FONTTYPE_AMIGAFONT`).
  - Magic-first + extension-aware **Open / Save** auto-routing across: **SWRT (`.fw`)**, **Microsoft Word `.docx` (OOXML)** (read store+DEFLATE / write ZIP), **OpenDocument `.odt`** (read/write), **Enhanced RTF (`.rtf`)** (read/write with `fonttbl`/`colortbl`/tables), **HTML5 (`.html`/`.htm`)** (read/write with inline CSS & `<table>`), **Markdown (`.md`)** (read/write with GFM pipe tables), **AmigaGuide (`.guide`)** (read/write), **IFF `FORM FTXT`** (read with ANSI SGR bold/italic/underline/color / write), **Plain ASCII (`.txt`)**, **CSV (`.csv`)**, **PDF 1.4 (`.pdf`)** (exact `xref`, Base-14 Type 1 fonts, shaded/bordered tables, vector shapes & 24-bit RGB Image XObjects), and **PostScript Level 2 (`.ps`)**.
  - **Built-in & Native DataTypes Importers** (`datatypes.library` `GID_PICTURE`, `GID_TEXT`, `DTST_FILE`, `DTST_CLIPBOARD` fallback + pure C99 RFC 1951 Inflate & decoders):
    - **Graphics**: IFF `FORM ILBM` (1–8b CMAP + ByteRun1 + 24-bit planar) & `FORM PBM` (8-bit DeluxePaint), **PNG** (Gray/RGB/Indexed/GA/RGBA + `tRNS`), **BMP** (1/4/8/24/32-bit BI_RGB), **GIF** (GIF87a/89a LZW + transparency + interlace), **PNM** (P1–P6), **TGA** (types 2/3/10/11), plus AmigaOS DataTypes picture fallback. Encodes imported graphics to 24-bit ByteRun1 `FORM ILBM`.
    - **Spreadsheets & Tables**: **XLSX** (DEFLATE OOXML `sharedStrings.xml` + sheet XML), **ODS** (DEFLATE OpenDocument with `number-columns-repeated`), **SYLK (`.slk`)**, **DIF (`.dif`)**, **CSV**, and **TSV** — imported as formatted WYSIWYG tables with auto column widths, shaded headers, alternating row tint, borders, and right-aligned numeric columns.
    - **Sample assets**: `Documents/ImportShowcase.fw`, `Documents/BudgetQ4.{csv,slk,dif,xlsx,ods}`, `ClipArt/AmigaChart.png`, `ClipArt/AmigaBadge.bmp`, `ClipArt/AmigaStar.gif`.
  - **Enhanced IFF Clipboard Support**:
    - Native AmigaOS `iffparse.library` units **0–9** (with `CAT`/`LIST` container unwrap, `CLIPUNIT` ToolType / `CLIP_UNIT` pref / quick unit buttons `0–9`).
    - Rich text (`FORM FTXT` `CHRS` + `AWRT` attrs + **`AWPF` paragraph/table formatting** preserving `table_flags` and tab stops), **vector graphics (`FORM AWGR` / `GRFX`)**, bitmap graphics (`FORM ILBM`/`PBM` + DataTypes `DTST_CLIPBOARD` fallback), and **UTF-8 → Latin-1 normalization** on external text.
    - **16-slot Clipboard History** ring buffer with FNV-1a deduplication, pinning, eviction of oldest unpinned items, and interactive **Clipboard Manager & History** dialog (`R-Amiga+Y`, clickable **`C:0`** status-bar badge, `--clip-manager`).
    - **Paste Special (`R-Amiga+H`)**: Rich/Default, **Plain Text**, **Formatting Only (Format Painter)**, **As Table** (CSV/TSV/GFM pipe), and **Smart Auto-Detect** (RTF/HTML/Markdown/Table/ANSI/UTF-8).
    - **Copy Special**: **Append Copy**, **Append Cut**, and **Copy As** (Plain Text, HTML5, Markdown, RTF), plus clipboard file Load/Save.
  - Vector drawing tools (Line, Ortho-Line, Box, Rounded Box, Oval, Bring Front / Send Back, Lock / Unlock) and **CSV Print Merge**.
- **UK English Inline Spell Checker, Thesaurus & ARexx**:
  - **Inline UK English Spell Checker** backed by `Dictionaries/English_UK.dict` (**72,804** words derived from `wbritish`/SCOWL with explicit US-only spelling rejection, US→UK direct suggestions such as `color→colour` / `center→centre` / `gray→grey`, transposition/core tiebreakers, single-allocation arena loader for 68060 speed, and `User.dict` overrides; see `Dictionaries/DICT_LICENSE.txt` and sample `Documents/UKSpellDemo.fw`).
  - Underlines spelling mistakes and US-only spellings directly beneath the baseline with a crisp **red wavy squiggle** (`0xFFD81818`).
  - Two selectable modes: **Live (while working)** (default ON) or **Manual (check after working)** — switch via **Extras → Live Spell Check (UK)**, **Extras → Check Spelling Inline**, **Extras → Clear Spell Marks**, **Project → Preferences → UK Spell**, or the clickable **`UK:Live` / `UK:Man` / `UK:Chk`** status-bar badge. Persists via `LIVE_SPELL` in `Prefs/AiWiter.prefs`.
  - Built-in Speller dialog (`F7`), Thesaurus synonym lookup, and **Full AmigaOS ARexx Support**:
    - Native `rexxsyslib.library` v36+ public host port (`AIWITER.1`..`.99`, or custom `--arexx-port` / `PORTNAME=` ToolType) wired directly into the Intuition `Wait()` loop, with `RXCOMM` dispatch, `OPTIONS RESULTS` (`CreateArgstring` when `rc == 0 && RXFF_RESULT`), `SetRexxVar`/`GetRexxVar` stem variables (via `-lamiga`), and async outbound script dispatch to RexxMast.
    - **Built-in ARexx script interpreter** (for CLI `--arexx`, host builds, `vamos`, and OS setups without RexxMast): nested comments, `;` clauses, `OPTIONS RESULTS`/`FAILAT`, `SAY`, `EXIT`, `PARSE VAR`, variables & compound stems, expressions, built-in string/math functions, `IF/THEN/ELSE`, and `DO`/`END` loops with `LEAVE`/`ITERATE`.
    - **~115 ARexx commands** across Host/Session, Document/Files/Merge/Prefs, Cursor/Selection/Text Queries, Sections, Tables (`INSERTTABLE`/`SETCELL`/`GETCELL`), Typography/Styles/Outline/Fonts, Page Setup, Vector Graphics, Enhanced Clipboard, View/Toolbars, Speller/Thesaurus, and Macro Recording.
    - **ARexx Console & Macro Manager** (`R-Amiga+D`, clickable **`RX`/`REC`** status-bar badge, `--arexx-console`) with quick `M1`–`M5` buttons, `Run File…`, `Cmd:` execute box, scrollable RC-colored log, and **Macro Recorder** (`Record`/`Stop Rec`, `Play Rec`, `Save Rec…`, coalescing consecutive typing). Includes upgraded `AMacro_1`–`AMacro_5.rexx` and `BuildReport.rexx`.

## Building

```sh
# Run host regression tests (15/15) + generate assets & Workbench icons
make host-test icon

# Cross-compile Amiga 68060 executable + icons + support assets
# (uses Docker amigadev/crosstools:m68k-amigaos if m68k-amigaos-gcc is not on PATH)
./build-amiga.sh
```

## CLI Usage

```text
AiWiter                                       Launch GUI on Workbench screen
AiWiter -CL document.fw                       Custom CyberGraphX RTG screen
AiWiter -CN document.fw                       Custom native AGA screen
AiWiter --no-toolbar document.fw              Use built-in fallback toolbars
AiWiter --hide-action-bar doc.fw              Start with Action Toolbar hidden
AiWiter --hide-format-bar doc.fw              Start with Format Toolbar hidden
AiWiter --hide-draw-bar doc.fw                Start with Drawing Toolbar hidden
AiWiter --tabbed-toolbars doc.fw              Show toolbars as tabs (1 row/tab)
AiWiter --toolbar-tab <action|format|draw>    Select initial toolbar tab
AiWiter --live-spell doc.fw                   Enable live inline UK spell check
AiWiter --manual-spell doc.fw                 Disable live spell check (manual)
AiWiter --check-inline doc.fw                 Run inline UK check & mark errors
AiWiter --zoom <25..400|fit-width|fit-page> doc.fw
AiWiter --dpi <36..288> doc.fw                Override screen DPI scaling
AiWiter --clip-unit <0..9> doc.fw             Select initial IFF clipboard unit
AiWiter --clip-manager doc.fw                 Open Clipboard Manager & History
AiWiter --font path/to.ttf doc.fw             Load TTF/OTF/IF/WB .font (up to 8x)
AiWiter --wb-font name[:size] doc.fw          Load Intuition/WB font (up to 8x)
AiWiter --list-fonts                          List loaded bitmap, WB & outline fonts
AiWiter --import file doc.fw                  Import any text/table/graphic/DT file
AiWiter --import-gfx image doc.fw             Import PNG/BMP/GIF/PNM/TGA/ILBM/DT
AiWiter --import-table sheet doc.fw           Import XLSX/ODS/SYLK/DIF/CSV/TSV
AiWiter --dump out.ppm doc.fw                 Render WYSIWYG workspace to PPM
AiWiter --stats doc.fw                        Print document statistics
AiWiter --spell doc.fw                        Run spell check report
AiWiter --export-pdf out.pdf doc.fw           Export native PDF 1.4
AiWiter --export-docx out.docx doc.fw         Save as Word .docx (OOXML)
AiWiter --export-odt out.odt doc.fw           Save as OpenDocument .odt
AiWiter --export-rtf out.rtf doc.fw           Save as enhanced RTF
AiWiter --export-html out.html doc.fw         Save as HTML5 with inline CSS
AiWiter --export-md out.md doc.fw             Save as Markdown (GFM tables)
AiWiter --export-guide out.guide doc.fw       Save as AmigaGuide
AiWiter --export-csv out.csv doc.fw           Export tables as CSV
AiWiter --export-ps out.ps doc.fw             Export PostScript Level 2
AiWiter --export-txt out.txt doc.fw           Export plain ASCII
AiWiter --export-ftxt out.ftxt doc.fw         Export Amiga IFF FTXT
AiWiter --merge c.csv out.txt tpl.fw          Run Print Merge
AiWiter --arexx script.rexx doc.fw            Execute ARexx script
AiWiter --arexx-cmd "CMD ..." doc.fw          Run single ARexx command (up to 8x)
AiWiter --arexx-port <name>                   Custom ARexx port base name
AiWiter --arexx-console doc.fw                Open ARexx Console & Macro Manager
AiWiter --version                             Show version and target info
AiWiter --help                                Show CLI help
```

## Workbench ToolTypes (`AiWiter.info`)

- `SCREEN=WB|RTG|AGA`
- `WIDTH=800`
- `HEIGHT=600`
- `ZOOM=25..400|FITWIDTH|FITPAGE`
- `DPI=36..288`
- `TOOLBAR=YES|NO`
- `ACTIONBAR=YES|NO`
- `FORMATBAR=YES|NO`
- `DRAWBAR=YES|NO`
- `TABBEDBARS=YES|NO`
- `LIVESPELL=YES|NO`
- `CLIPUNIT=0..9`
- `PORTNAME=AIWITER`
- `WINMENU=YES|NO`
- `DOCDRAWER=Documents`
- `GFXDRAWER=ClipArt`
- `MACRODRAWER=ARexx`
- `FONTDRAWER=Fonts`
- `MAKEBACKUP`
- `STACK=262144`

## Documentation

- [User Manual](docs/MANUAL.md)
- [AmigaGuide Manual](docs/AiWiter.guide)
- [Build & Verification Record](docs/VERIFICATION.txt)

## License

MIT License — see [LICENSE](LICENSE).
