# AiSheet 1.0 (Amiga 68060 Spreadsheet)

![AiSheet 1.0 Screenshot](docs/screenshot.png)

Native **Motorola 68060** English spreadsheet for AmigaOS 3.1+ inspired by Softwood's **Final Calc**, named **`AiSheet`**, cross-compiled with GCC (`m68k-amigaos-gcc -m68060 -m68881 -O2 -std=c99 -noixemul`).

Uses **`toolbar.library` v47.1** (window-attached menus `WA_WindowMenu` and docked top toolbar `TB_DOCK_TOP`) with automatic graceful fallback to stock AmigaOS 3.1/3.2 `gadtools.library` pull-down menus and built-in 3D-beveled toolbars. Supports **Workbench (`-WB`)**, **CyberGraphX v40+ RTG (`-CL` / `--rtg`)**, and **native AGA (`-CN` / `--aga`)** displays.

## Highlights

- **Tabbed Top Toolbars & 9 Full Menus**:
  - Menus: `Project`, `Edit`, `View`, `Toolbars`, `Format`, `Sheet`, `Data`, `Insert`, `ARexx` with Right-Amiga shortcuts.
  - **Tabbed Toolbars across the top** (`Home` | `Format` | `Insert` | `Data`) showing 1 clean action row per tab with a one-click `Stack` toggle button (and independent switching via the `Toolbars` menu).
  - Formula bar with active cell coordinate box, `fx` helper, and live editing field.
  - Bottom multi-sheet tabs (`Sheet1`, `Sheet2`, `Sheet3`, `[+]`) and status bar with live selection `Sum`, `Avg`, `Cnt`, active font badge, and zoom indicator.
- **Memory-Bounded Dynamic Sparse Grid & Formula Engine**:
  - Sparse hash-table cell storage supporting up to **16,384 columns (`A`..`XFD`) × 1,048,576 rows**; empty cells consume zero RAM.
  - Cell text and formula buffers grow dynamically on the heap, bounded only by available Amiga RAM (`AvailMem(MEMF_ANY)`) up to a 64 KB safety cap per cell.
  - **120+ built-in Excel, Lotus 1-2-3, and SuperCalc functions**:
    - **Syntax**: Excel (`=FUNC`, `A1:C10`, `$A$1`, `Sheet2!A1`, `%`, `&`), Lotus 1-2-3 (`@FUNC`, `+A1+B1`, `A1..C10`, `#AND#`/`#OR#`/`#NOT#`), SuperCalc aliases (`AVG`, `STD`, `LOOKUP`, `ISNUM`, `ISTEXT`, `ERROR`, `NA`), and **Named Ranges**.
    - **Database (`D*`)**: `DSUM`, `DAVERAGE`/`DAVG`, `DCOUNT`, `DCOUNTA`, `DMIN`, `DMAX`, `DSTDEV`/`DSTD`, `DVAR`, `DGET`.
    - **Math & Trig**: `ABS`, `SIGN`, `INT`, `TRUNC`, `ROUND`, `ROUNDUP`, `ROUNDDOWN`, `MROUND`, `CEIL`/`CEILING`, `FLOOR`, `MOD`, `QUOTIENT`, `SQRT`, `POWER`/`POW`, `EXP`, `LN`, `LOG`, `LOG10`, `FACT`, `COMBIN`, `PERMUT`, `GCD`, `LCM`, `EVEN`, `ODD`, `PRODUCT`, `SUMPRODUCT`, `SUMSQ`, `RAND`, `RANDBETWEEN`, `PI`, `DEGREES`, `RADIANS`, `SIN`, `COS`, `TAN`, `ASIN`, `ACOS`, `ATAN`, `ATAN2`, `SINH`, `COSH`, `TANH`.
    - **Stats**: `SUM`, `AVERAGE`/`AVG`, `AVERAGEIF`, `MIN`, `MAX`, `COUNT`, `COUNTA`, `COUNTBLANK`, `COUNTIF`, `SUMIF`, `MEDIAN`, `MODE`, `STDEV`/`STDEV.S`/`STD`, `STDEVP`/`STDEV.P`, `VAR`/`VAR.S`, `VARP`/`VAR.P`, `AVEDEV`, `GEOMEAN`, `HARMEAN`, `LARGE`, `SMALL`, `RANK`, `PERCENTILE`, `QUARTILE`, `SLOPE`, `INTERCEPT`, `CORREL`.
    - **Lookup & Info**: `VLOOKUP`, `HLOOKUP`, `LOOKUP`, `XLOOKUP`, `INDEX`, `MATCH`, `CHOOSE`, `ROW`, `COLUMN`, `ROWS`, `COLUMNS`, `OFFSET`, `INDIRECT`, `ADDRESS`, `IF`, `IFS`, `IFERROR`, `IFNA`, `SWITCH`, `AND`, `OR`, `XOR`, `NOT`, `ISBLANK`, `ISERR`, `ISERROR`, `ISNA`, `ISNUMBER`/`ISNUM`, `ISTEXT`/`ISSTRING`, `ISEVEN`, `ISODD`, `TYPE`, `N`, `T`, `NA`, `ERROR`/`ERR`.
    - **Financial**: `PMT`, `FV`, `PV`, `NPV`, `IRR`, `RATE`, `NPER`, `TERM`, `CTERM`, `SLN`, `SYD`, `DDB`, `EFFECT`, `NOMINAL`.
    - **Text & Date/Time**: `LEN`/`LENGTH`, `LEFT`, `RIGHT`, `MID`, `UPPER`, `LOWER`, `PROPER`, `TRIM`, `CLEAN`, `CONCAT`/`CONCATENATE`, `TEXTJOIN`, `FIND`, `SEARCH`, `SUBSTITUTE`, `REPLACE`, `REPT`/`REPEAT`, `EXACT`, `VALUE`, `STRING`, `TEXT`, `FIXED`, `CHAR`, `CODE`, `S`, `TODAY`, `NOW`, `DATE`, `TIME`, `YEAR`, `MONTH`, `DAY`, `HOUR`, `MINUTE`, `SECOND`, `WEEKDAY`, `DAYS`, `DATEDIF`, `EDATE`, `EOMONTH`, `NETWORKDAYS`.
  - **Data Handling**: 64-level Undo/Redo, Row/Column Insert & Delete, Freeze Panes, Selection Sort (A-Z / Z-A), **Fill Down & Fill Right** (with relative/absolute `$` formula reference shifting), **Remove Duplicates**, **Text-to-Columns**, **Transpose Selection**, and **Named Ranges**.
- **Enhanced Screen & Display Scaling + Full Typography Engine (Intuition/Workbench + TrueType + OpenType + Intellifont)**:
  - **Whole-Screen Scaling (`View -> Screen Scale` / `--ui-scale`)**: Auto (adapts from `75%` compact on 640×256 HIRES up to `125%`/`150%`/`200%` on high-res 1280×1024–2560×1440 RTG screens) or manual `75%`, `100%`, `125%`, `150%`, `200%`, with crisp 2× integer doubling, 16.8 bilinear upscaling, area-averaging downscaling, automatic Workbench window fitting, and pixel-exact physical-to-logical mouse coordinate mapping.
  - **Sheet Zoom & Aspect Ratio**: 25%–400% sheet zoom, Fit Sheet Width / Fit Whole Sheet, configurable DPI (72/96/120/144), automatic Amiga screen pixel aspect-ratio detection via `GetDisplayInfoData()`, and adaptive image scaling.
  - **Intuition / Workbench Fonts**: Dynamic `AvailFonts()` enumeration of all installed ROM, Disk, and Scalable Workbench fonts (`diskfont.library` / `graphics.library`), ASL Font Requester selection, native scaled `OpenDiskFont` size matching with bilinear glyph scaling fallback, and scrollable Font Picker.
  - **TrueType (`.ttf`/`.ttc`)**, **OpenType CFF (`.otf`)**, and **Compugraphic Intellifont (`.type`/`.otag` + native `bullet.library` v39+ bridge)** with pure-C99 4×4 anti-aliased scanline rasterizer, `OS/2` metrics, pair kerning (`kern` / `CGI2` / `OT_TextKernPair`), UTF-8 & Amiga Latin-1 (`£`) decoding, and 128-slot LRU glyph cache.
  - Bundled open-licensed fonts in `Fonts/`: `LiberationSans.ttf`, `LiberationSerif.ttf`, `Loma.otf`, `SoftTimes.otag`/`.type`.
- **Enhanced Amiga Clipboard & Full DataTypes Import/Export**:
  - **Multi-Unit Amiga Clipboard (`iffparse.library` / `clipboard.device` units 0–9)**: Cycle active clipboard units (`Edit -> Cycle Clipboard Unit`), copy as `FORM FTXT` (TSV), RFC 4180 **CSV**, or `FORM ILBM` selection snapshots; smart Paste with auto-detected TSV/CSV parsing, inline cell/textblock editor paste, and direct `iffparse.library` `FORM ILBM` fallback decoding.
  - **Paste Special & 8-Slot Clipboard History**: Paste All (with `$`-preserving relative formula shifting & styles), Values Only, Formulas Only, Formats Only, and Paste Transpose, plus an 8-slot Clipboard History picker (`Edit -> Clipboard History...`).
  - **Amiga DataTypes (`datatypes.library` v39+)**: Import any installed Picture DataType (`GID_PICTURE` via `PDTM_READPIXELARRAY`) as an embedded graphic, import Text DataTypes (`GID_TEXT`) into cells, and export sheet/selection snapshots as IFF `FORM ILBM` or `FORM FTXT`.
- **Wide Format Save & Load Support + PDF Export**:
  - **Native**: Big-endian Amiga IFF **`FORM ASHT`** (`.asht`) Save & Load (all sheets, formulas, styles, column/row sizes, embedded graphics, editable text blocks, and charts).
  - **Microsoft Excel**: **`.xlsx`** (OOXML multi-sheet Save & Load), **`.xls`** (BIFF2/3/4/5/8 Save & Load), and **`.xml`** (Excel 2003 SpreadsheetML multi-sheet Save & Load).
  - **Lotus 1-2-3**: **`.wk1` / `.wks`** binary worksheet Save & Load.
  - **OpenDocument**: **`.ods`** (LibreOffice / OpenOffice Calc multi-sheet Save & Load with formulas).
  - **Classic Interchange**: **SYLK (`.slk`)** Save & Load (preserves values & formulas) and **DIF (`.dif`)** Save & Load (VisiCalc / SuperCalc / 1-2-3 / Excel).
  - **Web, Data & Amiga Text**: **HTML Table (`.html`/`.htm`)**, **JSON (`.json`)**, **CSV (`.csv`)**, **TSV/PRN/TXT (`.tsv`/`.txt`/`.prn`)**, and Amiga **IFF `FORM FTXT` (`.ftxt`)** Save & Load, with automatic extension & magic-byte detection.
  - **PDF 1.4 Export**: Export **active selection or whole sheet** as PDF 1.4 (exact `xref`, styled cells, fills, borders, embedded 24-bit RGB Image XObjects, editable text blocks, and vector charts).
- **Embedded Graphics, Editable Text Blocks & Charts**:
  - Insert movable/resizable **Graphics** (IFF ILBM, BMP, PPM, or any Amiga DataType image).
  - Insert **Editable Text Blocks** directly over the sheet (click to select/drag/resize, double-click or press `F2` to edit text inline).
  - Insert live **Bar, Line, and Pie Charts** bound to any cell range.
- **Full Native AmigaOS ARexx Host (`rexxsyslib.library` v36+, `AISHEET.1`)**:
  - Opens a public AmigaOS ARexx `MsgPort` (`AISHEET.1`, `AISHEET.2`, ... or custom `--port`) integrated directly into the Intuition `Wait()` event loop, with full `OPTIONS RESULTS` (`CreateArgstring`) replies and `RC` return codes.
  - **55+ ARexx commands** covering workbook/file I/O (`OPEN`, `SAVE`, `SAVEAS`, `SAVEXLSX`, `SAVEWK1`, `SAVEODS`, `SAVECSV`, `EXPORTPDF`, `EXPORTPDFSEL`), cell/formula/selection access (`SETCELL`, `GETCELL`, `GETRAW`, `GETVALUE`, `GOTO`, `SELECT`, `GETCUR`, `GETSEL`, `DEFINENAME`), sheets/rows/columns (`ADDSHEET`, `SELECTSHEET`, `RENAMESHEET`, `INSERTROW`, `SETCOLWIDTH`), calculation & data tools (`RECALC`, `SORT`, `FILLDOWN`, `FILLRIGHT`, `REMOVEDUPES`, `TRANSPOSE`, `UNDO`, `REDO`), formatting & fonts (`SETBOLD`, `SETALIGN`, `SETFORMAT`, `SETFONT`, `SETFONTSIZE`), clipboard (`COPY`, `COPYCSV`, `PASTE`, `PASTEVALUES`, `PASTEFORMULAS`, `PASTEFORMATS`, `PASTETRANSPOSE`, `SETCLIPUNIT`), objects (`ADDTEXTBLOCK`, `ADDCHART`, `ADDIMAGE`, `DELETEOBJECT`), and view/scaling (`ZOOM`, `SETDPI`, `SCREENSCALE`, `TAB`, `VERSION`, `PORTNAME`).
  - `ARexx` menu includes **Execute ARexx Script...** (dispatches to RexxMast `REXX` port with automatic built-in batch fallback), **Run ARexx Command...** (interactive command prompt), and **Show ARexx Port Name**.

## Building

```sh
# Run host regression tests + generate assets & Workbench icons
make host host-test icon

# Cross-compile Amiga 68060 executable + icons + support assets
# (uses Docker amigadev/crosstools:m68k-amigaos if m68k-amigaos-gcc is not on PATH)
./build-amiga.sh
```

## CLI Usage

```text
AiSheet                                 Launch GUI on Workbench screen
AiSheet -CL budget.asht                 Custom CyberGraphX RTG screen
AiSheet -CN budget.asht                 Custom native AGA screen
AiSheet --stacked-toolbars budget.asht  Start with stacked toolbars
AiSheet --tab <home|format|insert|data> Select initial toolbar tab
AiSheet --font Fonts/Loma.otf           Load TTF/OTF/Intellifont
AiSheet --list-fonts                    List loaded WB/TTF/OTF/Intellifont fonts
AiSheet --export-pdf out.pdf file.asht  Export whole sheet to PDF 1.4
AiSheet --export-pdf-sel out.pdf f.asht Export selection to PDF 1.4
AiSheet --export-xlsx out.xlsx f.asht   Save as Microsoft Excel (.xlsx)
AiSheet --export-xls out.xls f.asht     Save as Microsoft Excel BIFF2 (.xls)
AiSheet --export-wk1 out.wk1 f.asht     Save as Lotus 1-2-3 (.wk1)
AiSheet --export-csv out.csv f.asht     Save as CSV (.csv)
AiSheet --dump preview.ppm file.asht    Render WYSIWYG screenshot to PPM
AiSheet --arexx script.rexx file.asht   Execute ARexx script
```

## Documentation

- [User Manual](docs/MANUAL.md)
- [AmigaGuide Manual](docs/AiSheet.guide)

## License

MIT License — see [LICENSE](LICENSE).
