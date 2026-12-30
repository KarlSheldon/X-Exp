# AiPage 2.0 User Manual (Amiga 68060 Desktop Publishing)

## 1. Overview

**AiPage 2.0** is a native Motorola **68060** Desktop Publishing (DTP) application for AmigaOS 3.1+, inspired by **Gold Disk Professional Page 2.0** and enhanced with modern tabbed top toolbars, unified outline & Workbench typography, Amiga IFF Clipboard, DataTypes import/export, PDF 1.4 export (document, sheet, or selection), and Microsoft Word (`.docx`) / RTF saving.

## 2. Requirements & Installation

- **CPU**: Motorola 68060 (with 68881/68882-compatible FPU)
- **OS**: AmigaOS 3.1 / 3.2 / 3.9 (Kickstart v39+)
- **Display**: Workbench, CyberGraphX v40+ RTG (24/32-bit ARGB), or native AGA
- **Optional Libraries**: `toolbar.library` v47+ (window-attached menus & docked toolbar), `bullet.library` v39+ (Compugraphic Intellifont), `datatypes.library` v39+, `iffparse.library` v37+, `asl.library` v38+

Unpack the `AiPage` archive to any drawer on your hard drive (e.g., `Work:AiPage/`). Double-click the **AiPage** Workbench icon or run `AiPage` from Shell.

## 3. Workspace Layout

1. **Menu Bar** (`Project`, `Page`, `Box`, `Style`, `Edit`, `Toolbars`) — attached to the window via `toolbar.library` v47 when present, or standard Intuition/GadTools screen menus.
2. **Tabbed Top Toolbars**:
   - **File & View**: Document I/O, PDF/DOCX quick export, Clipboard, Undo, Zoom, Grid/Snap/Rulers.
   - **Tools**: Pointer, Text Edit, Text Box, Graphic Box, Rule/Line, Shaded Rect, Oval, Hand Pan, Mop, Link Boxes, Front/Back, Clone, Lock, Wrap, Delete.
   - **Typography**: Font Picker, Workbench Font Requester, Load Outline Font, Size, Style (`P/B/I/U`), Alignment (`L/C/R/J`), Leading, Color, Style Tags, Fill & Border.
   - **Insert & Export**: Insert Text/Graphic Boxes, DataTypes Import/Export, PDF (Doc / Sheet / Selection), Word `.docx`, RTF, Page management.
   - Click **Stack** (or toggle `Toolbars → Tabbed Toolbars`) to view toolbars stacked instead of tabbed.
3. **Horizontal & Vertical Rulers**: Shows inches with live red pointer tracking lines.
4. **Pasteboard & Page Sheet**: Displays margins, column guides, snap grid, template overlay, and all editable boxes.
5. **Status Bar**: Professional Page 2.0 Page Navigator (`|< < Pg X/Y > >|`), active box dimensions, font/size, zoom, clipboard unit, and live status.

## 4. Working with Boxes & Text

- **Create a Box**: Select `TBox`, `GBox`, `Line`, `Rect`, or `Oval` on the `Tools` tab and drag on the page, or click `+Text` / `+Gfx` on the `Insert & Export` tab.
- **Move & Resize**: Use the `Ptr` (Pointer) tool. Drag inside a box to move it; drag any of the 8 corner/edge handles to resize it. Arrow keys nudge the selected box (hold Shift for larger steps).
- **Edit Text Inline**: Double-click any Text Box (or choose the `Text` tool and click inside). Type normally, use arrow keys/Home/End/Backspace/Delete/Enter, and press `Esc` to exit text editing.
- **Link Text Boxes**: Click `Link`, click the source Text Box, then click the destination Text Box.
- **Templates (Master Pages)**: Use `Page → Make Template` or `Page → Edit Odd/Even Template` to place recurring headers, footers, and `%P` page numbers.

## 5. Fonts (Workbench, TrueType, OpenType, Intellifont)

- **Font Picker** (`Style → Font Picker…` or `Fonts` button): Lists all loaded `[BMP]`, `[WB]`, `[TTF]`, `[OTF]`, and `[IF]` faces.
- **Workbench / Intuition Fonts** (`Style → Workbench Font…` or `WBFont` button): Opens the native ASL Font Requester and loads the chosen Amiga `.font` via `diskfont.library`.
- **Outline Fonts** (`Style → Open Outline Font…` or `TTF+` button): Opens any `.ttf`, `.ttc`, `.otf`, `.type`, or `.otag` file. Fonts placed in `Fonts/` are automatically scanned on startup.

## 6. Clipboard, DataTypes, PDF & Word Export

- **Amiga Clipboard**: `Cut` / `Copy` / `Paste` use `iffparse.library` on units 0–9 (`Edit → Cycle Clipboard Unit`). Copies text as `FORM FTXT` and graphics as `FORM ILBM`; pastes external FTXT, ILBM, or DataTypes `DTST_CLIPBOARD` pictures.
- **DataTypes Import/Export**: Import PNG, BMP, PPM, IFF ILBM/PBM, FTXT, ASCII, or any installed AmigaOS DataType via `Project → Import`. Export graphics/sheets as IFF ILBM or BMP via `Project → Export → DataType Graphic…`.
- **PDF 1.4 Export**:
  - `Project → Export → PDF Document (.pdf)…` — all pages
  - `Project → Export → PDF Current Sheet…` — active page only
  - `Project → Export → PDF Selection…` — currently selected box cropped to its bounds
- **Save Formats**:
  - Native **IFF `FORM AIPG`** (`.aipg`) — lossless own format with embedded ILBM graphics and font table
  - **Microsoft Word (`.docx`)** — standard OOXML ZIP archive
  - **Rich Text Format (`.rtf`)** — compatible with Word, AiWriter, and cross-platform editors

## 7. UK English Spell Checker (Live & Post-Work)

AiPage 2.0 includes a native MC68060-optimised **British English** spell checker backed by a 63,482-word UK lexicon (`Dictionaries/English_UK.dict`) and a persistent personal dictionary (`Dictionaries/User.dict`). US-only spellings (`color`, `center`, `gray`, `realize`, `organize`, `catalog`, etc.) are rejected and mapped directly to British English (`colour`, `centre`, `grey`, `realise`, `organise`, `catalogue`).

- **Live In-Work Mode (`UK:Live`)**: Enabled by default (`LIVE_SPELL=1` in `Prefs/AiPage.prefs`, or pass `--live-spell`). Draws crisp red wavy squiggle underlines beneath misspelled or US-only words inside text boxes as you work.
- **Post-Work Manual Mode (`UK:Post`)**: Click `UK:Live` on the status bar, click `Live` on the `File & View` toolbar, toggle `Edit → Live Spell Check (UK)`, or launch with `--post-spell`. Live squiggles stay off until you trigger a post-work pass via `Edit → Check Spelling (Post-Work)…` (`Amiga-L`), the `Spell` toolbar button, or the `Chk` status-bar button.
- **Interactive UK Speller Dialog**: Steps through every flagged word across all pages, highlighting the page and text box. Press `1`–`5` to replace (preserving initial capitalisation), `I` to ignore for the session, `L` to learn into `Dictionaries/User.dict`, `N` / `Enter` to skip to the next word, or `Esc` to close. Use `Edit → Clear Spell Marks` to hide post-work underlines.
- **CLI Batch Check**: Run `AiPage --spell document.aipg` to print all UK spelling issues and suggestions to stdout.

## 8. Full ARexx Support (`AIPAGE.1`)

AiPage 2.0 opens a native AmigaOS ARexx host port (`AIPAGE.1`, or `AIPAGE.2`… for multiple instances, overridable via `--rexx-port <name>` or `REXXPORT=` ToolType) using `rexxsyslib.library` v36+. External ARexx scripts can address `AIPAGE.1` with `OPTIONS RESULTS` to automate layout, typography, UK spell audits, and batch publishing.

- **Running Macros**: Choose **Project → Run ARexx Macro…** (`Amiga-R`) to launch any `.rexx` script from `Rexx/` via `RexxMast` (with automatic built-in script runner fallback). From Shell/CLI, use `--rexx <script.rexx>` or `--rexx-cmd "<command>"`.
- **Command Categories (60+ commands)**:
  - **Document**: `VERSION`, `PORTNAME`, `STATUS`, `NEW`, `OPEN`, `SAVE`, `SAVEAS`, `INFO`, `QUIT`
  - **Pages**: `ADDPAGE`, `DELETEPAGE`, `GOTOPAGE`, `GETPAGE`, `PAGECOUNT`, `PAGESIZE`, `COLUMNS`, `TEMPLATE`
  - **Boxes**: `ADDBOX`, `SELECTBOX`, `GETBOX`, `BOXCOUNT`, `BOXINFO`, `MOVEBOX`, `RESIZEBOX`, `DELETEBOX`, `CLONEBOX`, `BOXFRONT`, `BOXBACK`, `LOCKBOX`, `WRAPBOX`, `LINKBOX`, `UNLINKBOX`, `BOXFILL`, `BOXBORDER`
  - **Typography**: `SETTEXT`, `INSERTTEXT`, `GETTEXT`, `FONT`, `LOADFONT`, `FONTCOUNT`, `FONTLIST`, `FONTSIZE`, `STYLE`, `ALIGN`, `LEADING`, `TEXTCOLOR`/`TEXTCOLOUR`, `STYLETAG`
  - **Clipboard & DataTypes**: `CUT`, `COPY`, `PASTE`, `CLIPUNIT`, `UNDO`, `IMPORT`, `IMPORTGFX`, `IMPORTTEXT`
  - **Export**: `EXPORTPDF <path> [DOC|PAGE|SEL]`, `EXPORTDOCX`, `EXPORTRTF`, `EXPORTDT`, `SCREENSHOT`
  - **View & UK Spell**: `ZOOM`, `DPI`, `ASPECT`, `GRID`, `SNAP`, `RULERS`, `TAB`, `TOOLBARS`, `SPELLMODE`, `SPELLCHECK`, `SPELLWORD`, `SPELLLEARN`, `SPELLCLEAR`
- **Bundled Examples (`Rexx/`)**: `CreateNewsletter.rexx`, `BatchExportPDF.rexx`, and `UKSpellAudit.rexx`.
