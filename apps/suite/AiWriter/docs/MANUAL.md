# AiWiter 1.0 — User Manual

Native Motorola 68060 Amiga word processor with window-attached menus, configurable stacked top toolbars, anti-aliased outline fonts, enhanced display scaling, and PDF/DOCX/RTF export.

## 1. User Interface & Stacked Top Toolbars

All three toolbars are stacked horizontally at the top of the window (leaving the full horizontal width free for the document canvas and vertical ruler). Toggle each toolbar independently from the **`Toolbars`** menu, via ARexx, via CLI flags, or via Workbench ToolTypes:

1. **Action Toolbar** (28 px): New, Open, Save, Print | Cut, Copy, Paste, Undo | Bold, Italic, Underline | Find, Speller, Zoom Out, Zoom In. Uses `toolbar.library` v47.1 (`TB_DOCK_TOP` with `TB_SetWindowMenu`) when available, or built-in 3D-beveled buttons automatically.
2. **Format Toolbar** (26 px):
   - **Style**, **Font** (lists built-in bitmap and loaded TrueType/OpenType CFF/Intellifont faces), **Point Size** (8–36 pt)
   - **Style toggles**: `P` (Plain), `B` (Bold), `I` (Italic), `U` (Underline)
   - **Justification**: Left, Center, Right, Full
   - **Line Spacing**: Single (`1`), `1½`, Double (`2`), Variable (`V`)
   - **Tab Stop Alignment**: Left (`L`), Right (`R`), Center (`C`), Decimal (`D`)
   - **Hyphenation** toggle (`H`)
   - **Section Selectors**: `Body`, `LM` (Left Master), `RM` (Right Master)
   - **Ruler Mode** cycle (`Rul`: None → Top → Top+Side)
3. **Drawing Toolbar** (28 px): Text I-beam, Select Graphic, Line, Ortho-Line, Box, Oval, Crop | Insert ILBM, Bring Front, Send Back | Page Setup.

Visibility and layout preferences persist in `Prefs/AiWiter.prefs` (`SHOW_TB_ACTION`, `SHOW_TB_FORMAT`, `SHOW_TB_DRAW`, `TABBED_TOOLBARS`).

### Tabbed Toolbars Mode (1 Row per Tab)
Enable **Toolbars → Tabbed Toolbars** (or **Project → Preferences → Toolbar Layout**, `--tabbed-toolbars`, `TABBEDBARS=YES`, or `TOOLBAR TABBED ON`) to display a compact 20 px tab strip (`Action` | `Format` | `Drawing`) showing **one toolbar row at a time**, saving vertical workspace height. Click the **`Stack`** button on the right edge of the tab bar to return to stacked rows. Hiding the currently active tab falls back automatically to the next enabled tab; hiding all three hides the tab strip too.

### Rulers, Scaling & Status Bar
- Click anywhere along the **Horizontal Ruler** to place a tab stop using the active alignment (`L`/`R`/`C`/`D`).
- The **Status Bar** displays `Ln` (vertical inches), `Pos` (horizontal inches), first/prev/next/last page buttons (`|<`, `<`, `>`, `>|`), current `Page X/Y` (click to Go To Page), word count (`W:N`), interactive zoom controls (`[-]` `[100%]` `[+]` `[Fit/FW/FP]`, click zoom percentage to reset 100%, click `Fit` to cycle Fit Width → Fit Page → 100%), optional DPI badge when non-72 DPI, clickable **`UK:Live` / `UK:Man` / `UK:Chk`** spell mode badge, and status messages.
- **Display Scaling**: Zoom spans 25%–400% with stepped Zoom In/Out, Fit Page Width, Fit Whole Page, proportional H/V scrollbars, pure-integer 16.8 bilinear ILBM scaling, and DPI/aspect correction (72/96/120/144 DPI plus AGA non-laced 72×36). Configure in **Project → Preferences** (`Screen DPI`), CLI (`--zoom`, `--dpi`), ARexx (`VIEW`, `DPI`), or ToolTypes (`ZOOM=`, `DPI=`).

### Outline & Intuition/Workbench Fonts (`Fonts/` Drawer)
AiWiter natively renders anti-aliased **TrueType (`.ttf`/`.ttc`)**, **OpenType CFF (`.otf`)**, **Compugraphic Intellifont (`.otag` + `CGIF`/`CGI2` `.type`, plus AmigaOS `bullet.library` v39+ bridge)**, and **Amiga Intuition / Workbench bitmap fonts (`[WB]`, `.font` + Hunk `DiskFontHeader` `DFH_ID=0x0F80`, `diskfont.library` `OpenDiskFont`/`AvailFonts`, active screen font, and native ASL `FontRequester`)** inside documents. Workbench fonts render crisp 1:1 native strikes and smooth 4×4 integer supersampled anti-aliasing when scaled or styled. Bundled fonts live in `Fonts/` (`LiberationSerif.ttf`, `LiberationSans.ttf`, `Loma.otf`, `SoftTimes.otag`/`.type`, `WBHelvetica.font`, `WBTimes.font`, `WBTopaz.font`; see `Fonts/FONTS_LICENSE.txt`) and are demonstrated in `Documents/FontShowcase.fw`. Use **Text → Open Font…** (`R-Amiga+=`), **Text → Font Picker…**, or **Text → Workbench Font…** (`R-Amiga+-`) to load or apply fonts.

### UK English Inline Spell Checker (`Dictionaries/` Drawer)
AiWiter includes an inline **UK English** spell checker backed by `Dictionaries/English_UK.dict` (**72,804** words derived from `wbritish`/SCOWL, with `Dictionaries/DICT_LICENSE.txt` and `User.dict` overrides) that underlines typos and US-only spellings (`color`, `center`, `gray`, `organize`, `favorite`, `dialog`, `catalog`, `defense`, `traveling`, `canceled`, etc.) with a vivid **red wavy underline** beneath the baseline. Try `Documents/UKSpellDemo.fw` to preview valid UK spellings alongside flagged mistakes.
- **Live mode (while working)** — enabled by default (`LIVE_SPELL=1`). Toggle with **Extras → Live Spell Check (UK)**, **Project → Preferences → UK Spell**, the status-bar **`UK:Live`/`UK:Man`** badge, CLI `--live-spell` / `--manual-spell`, ToolType `LIVESPELL=YES|NO`, or ARexx `LIVESPELL ON|OFF|TOGGLE`.
- **Manual mode (after working)** — switch Live mode off to write without underlines, then run **Extras → Check Spelling Inline** (or ARexx `CHECKINLINE` / CLI `--check-inline`) to mark issues in red (`UK:Chk`), or **Extras → Speller…** (`F7`) to step through UK suggestions (`color→colour`, `teh→the`, `speling→spelling`). Clear underlines with **Extras → Clear Spell Marks** (or ARexx `CLEARSPELL`).

## 2. Menus Reference

| Menu | Commands |
| --- | --- |
| **Project** | New, Open, Save (extension-aware), Save As, Save As Format (DOCX, ODT, RTF, HTML5, Markdown, AmigaGuide), Export (PDF, PostScript, ASCII, IFF FTXT, CSV), Import (Any/DataType, Text/Document, Table/Spreadsheet), Print, Print Merge, Page Setup, Preferences, About, Quit |
| **Edit** | Undo, Cut, Copy, Paste, Paste Special (`H`, Plain Text, Formatting Only, As Table, Smart Auto), Copy Special (Append Copy/Cut, Copy As Plain/HTML/Markdown/RTF), Clipboard (Clipboard Manager `Y`, Load/Save File, Next Unit, Units 0–3, Clear), Clear, Select All, Insert/Update Date/Time/Page/Merge, Copy/Paste Ruler |
| **Page** | Fit Page Width, Fit Whole Page, View 25%–400%, Insert/Remove Page Break, Go To Page, Body/Left Master/Right Master/Header/Footer, Cycle Rulers |
| **Toolbars** | Tabbed Toolbars (1 row/tab), Action Toolbar, Format Toolbar, Drawing Toolbar (independent checkmarks), Show All Toolbars, Hide All Toolbars |
| **Text** | Open Font…, Font Picker…, Workbench Font… (`-`), SoftSerif/SoftSans/Topaz/Courier, Normal/Bold/Italic/Underline/StrikeThru, Type Specs, Paragraph & Tabs |
| **Graphics** | Insert Graphic… (ILBM/PNG/BMP/GIF/PNM/TGA/DT), Insert Table/Sheet… (XLSX/ODS/SYLK/DIF/CSV/TSV), Settings, Bring To Front, Send To Back, Lock, Unlock, Delete Object |
| **Extras** | Find, Replace, Speller (`F7`), Check Spelling Inline, Clear Spell Marks, Live Spell Check (UK), Thesaurus, Sort Ascending/Descending, Statistics, Help (`F1`) |
| **Styles** | Define, No Style, Body Text, Headline, Subhead 1, Subhead 2, Promote/Demote Outline |
| **ARexx** | Other…, `AMacro_1`–`AMacro_5` |

## 3. Supported File Formats, DataTypes & Enhanced Clipboard

### Document Load & Save
- **IFF `FORM SWRT`** (`.fw`): Native big-endian format storing `FVER`, `DOCP`, `FONT` (portable font table with name/path remapping), `STYL`, `ATTR`, `SECT` (Body, Left/Right Master, Header, Footer, plus `table_flags` in byte 23), and `GRFX` (vector objects + embedded raw IFF ILBM).
- **Microsoft Word OOXML** (`.docx`): Import (Store + RFC 1951 DEFLATE, headers/footers, styles, `<w:tbl>` tables) & Export (ZIP archive with 9 OOXML parts + `<w:tbl>`).
- **OpenDocument Text** (`.odt`): Import & Export (`content.xml`, styles, tables).
- **Enhanced RTF** (`.rtf`): Import & Export (dynamic `{\fonttbl}`, `{\colortbl}`, page setup, `\header`/`\footer`, `\trowd` tables, `\'XX`, `\uN`).
- **HTML5** (`.html`/`.htm`): Import & Export (inline CSS styling, headings, `<table>`).
- **Markdown** (`.md`): Import & Export (headings, bold/italic, GFM pipe tables).
- **AmigaGuide** (`.guide`): Import & Export (nodes, text attributes).
- **PDF 1.4** (`.pdf`): Export with exact `xref` table, Base-14 Type 1 fonts (`WinAnsiEncoding`), shaded/bordered tables, vector shapes, and 24-bit RGB Image XObjects.
- **IFF `FORM FTXT`**: Standard Amiga clipboard/text exchange (`CHRS` with ANSI SGR bold/italic/underline/color import).
- **Plain ASCII (`.txt`)**, **CSV (`.csv`)**, **PostScript Level 2 (`.ps`)**, and **CSV Print Merge**.

### Graphics & Spreadsheet/Table DataTypes Importers
- **Graphics** (`datatypes.library` `GID_PICTURE` fallback + built-in decoders): **IFF ILBM** (1–8b CMAP + ByteRun1 + 24-bit), **IFF PBM** (8-bit chunky), **PNG** (Gray/RGB/Indexed/GA/RGBA + `tRNS`), **BMP** (1/4/8/24/32-bit BI_RGB), **GIF** (GIF87a/89a LZW + transparency + interlace), **PNM** (P1–P6), **TGA** (types 2/3/10/11). Encodes to 24-bit ByteRun1 `FORM ILBM` on insert (`ClipArt/AmigaChart.png`, `AmigaBadge.bmp`, `AmigaStar.gif`).
- **Spreadsheets & Tables**: **XLSX** (DEFLATE OOXML `sharedStrings.xml` + sheet XML), **ODS** (DEFLATE OpenDocument with `table:number-columns-repeated`), **SYLK** (`.slk`), **DIF** (`.dif`), **CSV**, and **TSV** (`Documents/BudgetQ4.{csv,slk,dif,xlsx,ods}`, `Documents/ImportShowcase.fw`). Auto-computes column widths, shaded headers, alternating rows, borders, and right-aligned numeric tabs.
- **Text DataTypes fallback**: Native `datatypes.library` (`GID_TEXT`) for unrecognized text-bearing files on AmigaOS.

### Enhanced IFF Clipboard (`iffparse.library`, Units 0–9 & 16-Slot History)
- **Rich Text & Tables**: `FORM FTXT` containing `CHRS` + `AWRT` character attributes + **`AWPF` paragraph formats** (preserving `table_flags`, tab stops, alignment, spacing, and indents across documents). External `FORM FTXT` is normalized via UTF-8 → Latin-1.
- **Vector & Bitmap Graphics**: `FORM AWGR` (`GRFX` chunk) for Line/Ortho/Box/RoundBox/Oval vector graphics, `FORM ILBM`/`PBM` for bitmaps, and `DTST_CLIPBOARD` DataTypes picture fallback on AmigaOS. Unwraps IFF `CAT ` / `LIST` containers automatically.
- **16-Slot History & Clipboard Manager (`R-Amiga+Y` / clickable `C:0` status badge / `--clip-manager`)**: Deduplicates by FNV-1a hash, supports pinning (survives ring eviction and unpinned clear), unit buttons `0–9` with live content summary, and Load/Save clipboard files.
- **Paste Special (`R-Amiga+H`)**: Rich/Default, **Plain Text**, **Formatting Only (Format Painter)**, **As Table** (CSV/TSV/GFM pipe), and **Smart Auto-Detect** (RTF/HTML/Markdown/Table/ANSI/UTF-8).
- **Copy Special**: **Append Copy**, **Append Cut**, and **Copy As** (Plain Text, HTML5, Markdown, RTF).
- Select active clipboard unit `0–9` via **Clipboard Manager**, **Edit → Clipboard**, **Project → Preferences**, `CLIP_UNIT` in `Prefs/AiWiter.prefs`, `CLIPUNIT` ToolType, `--clip-unit <0..9>`, or ARexx `CLIPUNIT`.

## 4. ARexx Host, Macro Recorder & Commands (RC: 0=OK, 5=Warn, 10=Fail, 20=Args, 100=Unknown)

- **Native Public Host Port (`rexxsyslib.library` v36+)**: Automatically registers `AIWITER.1`..`AIWITER.99` (or `--arexx-port <name>` / `PORTNAME=` ToolType) on the Intuition `Wait()` loop with `OPTIONS RESULTS` (`rm_Result2` argstring only when `RC=0`), `SetRexxVar`/`GetRexxVar` stem variables (`-lamiga`), and async outbound script launch via RexxMast.
- **Built-in Script Interpreter**: Runs `.rexx` scripts when RexxMast is absent (`--arexx`, host, `vamos`) supporting nested comments, `;` clauses, `OPTIONS RESULTS`/`FAILAT`, `SAY`, `EXIT`, `PARSE VAR`, variables/stems, expressions, built-in string/math functions (`LENGTH`, `UPPER`, `LOWER`, `SUBSTR`, `LEFT`, `RIGHT`, `STRIP`, `WORD`, `WORDS`, `POS`, `INDEX`, `ABS`, `MAX`, `MIN`, `DATATYPE`, `COPIES`, `REVERSE`), `IF/THEN/ELSE`, and `DO`/`END` loops with `LEAVE`/`ITERATE`.
- **ARexx Console & Macro Recorder (`R-Amiga+D`, clickable `RX`/`REC` badge, `--arexx-console`)**: Quick `M1`–`M5` buttons, `Run File…`, `Cmd:` execute input, scrollable RC-colored log, and macro recording (`Record`/`Stop Rec`, `Play Rec`, `Save Rec…`). Includes `AMacro_1`–`AMacro_5.rexx` and `BuildReport.rexx`.
- **Command Groups (~115 commands)**:
  - *Host/Session*: `VERSION`, `PORTNAME|GETPORT`, `STATUS [msg]`, `BEEP`, `SCREENTOFRONT|BACK`, `WINDOWTOFRONT|BACK`, `REDRAW|REFRESH`, `LOCKGUI`, `UNLOCKGUI`, `HELP`, `RX|EXEC <file>`, `GETVAR`, `SETVAR`, `LASTERROR`, `LASTRESULT`, `RECORDSTART|STOP|PLAY|SAVE|STATUS`, `AREXXCONSOLE`, `REQUESTNOTIFY|CHOICE|STRING`, `QUIT|EXIT`.
  - *Document/Files/Merge/Prefs*: `NEW`, `OPEN`, `SAVE`, `SAVEAS`, `CLEAR`, `CLOSE`, `FILENAME|GETFILENAME`, `ISMODIFIED`, `SETMODIFIED`, `EXPORTPDF|DOCX|ODT|RTF|HTML|MD|GUIDE|CSV|ASCII|FTXT|PS`, `IMPORT`, `IMPORTTEXT`, `IMPORTGFX`, `IMPORTTABLE`, `PRINT`, `PRINTMERGE`, `SAVEPREFS`, `LOADPREFS`.
  - *Editing/Cursor/Selection/Queries/Sections*: `TYPE`, `NEWLINE`, `UNDO`, `BACKSPACE`, `DELETE`, `DELETESEL`, `DELETEWORD`, `DELETEPARA`, `MOVECURSOR <dir> [SELECT]`, `SETPOS <p> <c>`, `SELECT <p0> <c0> <p1> <c1>`, `SELECTALL`, `SELECTWORD`, `SELECTPARA`, `CLEARSEL|DESELECT`, `GETCURSOR [STEM s]`, `GETPARACOUNT`, `GETTEXT [p|ALL]`, `GETSEL`, `GETWORD`, `INSERTDATE|TIME|PAGENO|MERGE`, `UPDATEDATE|TIME|MERGE`, `INSERTPAGEBREAK|REMOVEPAGEBREAK`, `SECTION [BODY|LMASTER|RMASTER|HEADER|FOOTER]`.
  - *Tables*: `INSERTTABLE <rows> <cols>`, `SETCELL <r> <c> <text>`, `GETCELL <r> <c>`.
  - *Typography/Paragraph/Styles/Fonts*: `OPENFONT`, `WBFONT`, `FONT`, `FONTSIZE`, `LISTFONTS [STEM s]`, `GETFONT [STEM s]`, `STYLE <kind> [ON|OFF|TOGGLE]`, `POSITION`, `TEXTWIDTH`, `CASE`, `COLOR`, `OBLIQUE`, `ALIGN`, `SPACING`, `HYPHEN`, `INDENT`, `ADDTAB`, `CLEARTABS`, `COPYRULER`, `PASTERULER`, `APPLYSTYLE`, `DEFINESTYLE`, `GETSTYLES [STEM s]`, `OUTLINE`, `GETPARA [STEM s]`.
  - *Search/Page/Graphics*: `FIND`, `FINDCASE`, `FINDNEXT`, `REPLACE`, `REPLACEALL`, `SORT`, `PAGESIZE`, `ORIENTATION`, `COLUMNS`, `MARGINS`, `FIRSTPAGE`, `GETPAGESETUP [STEM s]`, `TOOL`, `DRAWLINE|ORTHO|BOX|ROUNDBOX|OVAL`, `SELECTGFX`, `MOVEGFX`, `RESIZEGFX`, `GFXFRONT|BACK|LOCK`, `DELETEGFX`, `GFXCOUNT`, `GETGFX [i] [STEM s]`.
  - *Clipboard*: `CUT`, `COPY`, `PASTE`, `PASTEPLAIN`, `PASTESTYLE`, `PASTETABLE`, `PASTESMART`, `COPYAPPEND`, `CUTAPPEND`, `COPYAS <PLAIN|HTML|MD|RTF>`, `CLIPUNIT`, `COPYUNIT`, `PASTEUNIT`, `CLIPINFO`, `CLIPHIST`, `CLIPPASTEHIST`, `CLIPPIN`, `CLIPDELHIST`, `CLIPCLEARHIST`, `CLIPMANAGER`, `CLIPCOPYTEXT`, `CLIPGETTEXT`, `CLIPIMPORT`, `CLIPEXPORT`, `CLIPCLEAR`.
  - *View/Prefs/Speller*: `GOTOPAGE`, `VIEW`, `DPI`, `RULER`, `GUIDES`, `UNITS`, `BACKUP`, `GETVIEW [STEM s]`, `GETATTR <key>`, `TOOLBAR`, `STATISTICS|STATS [STEM s]`, `SPELLCHECK`, `SPELLCOUNT`, `ADDWORD`, `SUGGEST`, `THESAURUS`, `LIVESPELL`, `CHECKINLINE`, `CLEARSPELL`.

## 5. Cursor Key Functions

| Key | Action |
| --- | --- |
| `Left` / `Right` | Previous / Next character |
| `Up` / `Down` | Previous / Next paragraph/line |
| `Ctrl+Left` / `Ctrl+Right` | Previous / Next word |
| `Alt+Left` / `Alt+Right` | Previous / Next sentence |
| `Alt+Up` / `Alt+Down` | Previous / Next paragraph |
| `Ctrl+Alt+Left` / `Right` | Start / End of line |
| `Ctrl+Alt+Up` / `Down` | Start / End of document |
| `Shift` + any move | Extend selection |

## 6. Keyboard Shortcuts (Right-Amiga)

`N` New · `O` Open · `E` Import File/DataType · `T` Import Table/Sheet · `S` Save · `W` Save As · `P` Print · `Q` Quit · `Z` Undo · `X` Cut · `C` Copy · `V` Paste · `H` Paste Special · `Y` Clipboard Manager · `D` ARexx Console · `M` Run ARexx Script · `A` Select All · `B` Bold · `I` Italic · `U` Underline · `F` Find · `R` Replace · `L` Page Break · `G` Go To Page · `J` Bring Front · `K` Send Back · `0` Copy Ruler · `1` Paste Ruler · `3` Insert Date · `5` Insert Time · `7` Insert Page # · `=` Open Font · `-` Workbench Font · `[` Speller · `]` Thesaurus · `F1` Help · `F5` Statistics · `F7` Speller.
