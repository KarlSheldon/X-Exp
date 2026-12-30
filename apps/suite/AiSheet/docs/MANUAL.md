# AiSheet 1.0 User Manual (Amiga 68060)

## 1. Overview
**AiSheet 1.0** is a native Motorola 68060 spreadsheet for AmigaOS 3.1/3.2 inspired by Softwood's **Final Calc** (English edition). It combines a fast sparse 3D spreadsheet engine with modern tabbed top toolbars, full Workbench/Intuition and outline font support (TrueType, OpenType, Intellifont), Amiga Clipboard and DataTypes integration, embedded graphics, editable text blocks, live charts, and multi-format import/export (PDF 1.4, Excel `.xlsx`/`.xls`, Lotus 1-2-3 `.wk1`, CSV/TSV, and native IFF `FORM ASHT`).

## 2. Requirements
- Amiga with **MC68060** CPU + FPU (or 68060 emulator such as WinUAE / FS-UAE / PiStorm / Vampire)
- AmigaOS 3.1 or 3.2
- Optional: `toolbar.library` v47+ (window menus & docked top toolbar; falls back automatically to `gadtools.library` menus and built-in 3D toolbars)
- Optional: `cybergraphics.library` v40+ / Picasso96 for 24/32-bit RTG display
- Optional: `datatypes.library` v39+, `iffparse.library`, `diskfont.library`, `bullet.library`

## 3. Workspace Layout
1. **Menu Bar** (`Project`, `Edit`, `View`, `Toolbars`, `Format`, `Sheet`, `Data`, `Insert`, `ARexx`)
2. **Tabbed Toolbars** (`Home`, `Format`, `Insert`, `Data`) across the top of the window — click any tab to switch tools, or click `Stack` / use `Toolbars -> Tabbed Toolbars` to toggle stacked mode.
3. **Formula Bar** — displays the active cell coordinate (e.g. `B4`), `fx` helper, and formula/value input field.
4. **Spreadsheet Grid** — sparse 3D grid supporting up to 16,384 columns (`A`..`XFD`) and 1,048,576 rows. Cell text length is dynamically allocated on the heap and bounded only by available Amiga RAM (up to 64 KB per cell).
5. **Sheet Tabs & Status Bar** — switch sheets, click `[+]` to add a sheet, view live Selection `Sum`, `Avg`, and `Cnt`, active font name, and zoom percentage.

## 4. Fonts (Intuition / Workbench, TrueType, OpenType, Intellifont)
- Open **Format -> Font Picker...** to select any loaded font (`[WB]` Intuition/Workbench diskfont, `[TTF]` TrueType, `[OTF]` OpenType CFF, `[IF]`/`[BLT]` Compugraphic Intellifont, or built-in bitmap fallback).
- Open **Format -> Workbench / Outline Font...** to pick any installed Workbench font via the ASL Font Requester or load a `.ttf`/`.otf`/`.otag`/`.type` file from disk.

## 5. Graphics, Editable Text Blocks & Charts
- **Insert Graphic**: Use **Insert -> Graphic (ILBM/DataType)...** to embed any IFF ILBM, BMP, PPM, or AmigaOS Picture DataType (PNG, JPEG, GIF, etc. if datatype is installed). Drag to move; drag the bottom-right corner handle to resize.
- **Insert Editable Text Block**: Use **Insert -> Editable Text Block** to place a floating rich text box over the grid. Click to select/move/resize; double-click (or press `F2` while selected) to edit its text inline; press `Enter` to commit.
- **Insert Chart**: Select a numeric range and choose **Insert -> Bar / Line / Pie Chart from Selection**.

## 6. Amiga Clipboard & DataTypes
- **Copy / Cut (`Amiga+C` / `Amiga+X`)**: Writes tab-delimited `FORM FTXT` to Amiga `clipboard.device` unit 0 so cells can be pasted directly into AiWriter, Wordworth, or any text editor.
- **Copy Selection as ILBM**: Renders the current selection to a 24-bit `FORM ILBM` on the Amiga Clipboard.
- **Paste (`Amiga+V`)**: Imports `FORM FTXT` text into cells starting at the cursor, or imports `FORM ILBM` from the clipboard as an embedded graphic.
- **DataTypes**: Use **Project -> Import DataType Image/Text...** and **Export DataType ILBM/FTXT...** to exchange data with any installed AmigaOS DataType.

## 7. Exporting PDF, Excel, Lotus 1-2-3 & CSV
- **PDF 1.4**: Choose **Project -> Export Sheet as PDF...** or **Export Selection PDF...** to produce a standalone PDF 1.4 document complete with styled cells, fills, borders, embedded graphics, text blocks, and vector charts.
- **Microsoft Excel**: Choose **Save As Excel (.xlsx)...** (multi-sheet OOXML preserving formulas) or **Save As Excel (.xls)...** (BIFF2).
- **Lotus 1-2-3**: Choose **Save As Lotus 1-2-3 (.wk1)...** (compatible with Lotus 1-2-3 and Final Calc `.wk1` import).
- **Comma Delimited**: Choose **Save As CSV...** (or `.tsv` for tab-delimited).

## 8. Keyboard Shortcuts
| Key | Action |
|---|---|
| Arrow keys / Tab | Move active cell |
| Shift + Arrows | Extend cell selection |
| Type / `F2` / `Enter` | Edit active cell (or selected Text Block) |
| `Esc` | Cancel edit or close dialog |
| `F9` / `Amiga+R` | Recalculate workbook |
| `Del` | Clear selected cells or delete selected object |
| `F1` | Open Quick Help |
| `Amiga+Z` / `Amiga+Y` | Undo / Redo |
| `Amiga+X` / `C` / `V` | Cut / Copy / Paste |
| `Amiga+B` / `I` / `U` | Bold / Italic / Underline |
