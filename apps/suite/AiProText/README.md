# AiProText

A ProText-style text editor for AmI x64 (AmigaOS68k, MC68060), written in C++17.

Inspired by Arnor's freeware **Protext** (<https://www.aptanet.org/protext/>); the user and
reference manuals were used as the functional specification. No Arnor code or data is used.
Licence: MIT (see `LICENSE`).

## What is in it

* Text editing with Latin-1 text, undo/redo (grouped), undelete stack, place markers 0-9,
  F9 block markers, box (column) mode, insert/overwrite, word wrap, auto-indent.
* Selection by **Shift+arrows**, **left-button drag**, double-click (word), triple-click (line).
* Cut / copy / paste through the system clipboard (`CLIP:0`, IFF FTXT aware).
* **Window-attached menus**, a **toolbar with tooltips** and a **tabbed ribbon** (all native
  system chrome, using the toolbar/ribbon support of the Workbench window API).
* Up to 36 documents with a tab strip.
* Search / replace with case, whole word, `?` and `*` wildcards, ignore-spacing, backwards,
  ask-each / replace-all / replace-in-block.
* Proofing: spell check (uses the English_UK word list that ships with AiWriter), live
  misspelling underline, Auto Correct (`support/Dictionaries/AutoCorrect.txt`), glossary
  expansion on Tab (`Glossary.txt`), thesaurus, word count with word frequencies, calculator.
* Number tools: add column of figures, number lines, sort lines.
* **ARexx**: port `PROTEXT`, about 60 commands (see below), macros, script runner.
* **Conversion** (import and export): text (Latin-1, UTF-8, CP437, Atari ST, ASCII), RTF, HTML,
  Markdown, IFF FTXT; WordStar import; line-ending conversion (LF/CRLF/CR).
* **Printing**: the ProText stored-command layout language (`>TM >BM >SM >EM >OM >HM >FM >PL >LS
  >RJ >LA >CP >NC >HE >FO >EH >OH >EF >OF >PA >OP >EP >PC >EC >CE >FN >IN >DM >PN >SA ...`),
  page setup dialog, columns, footnotes, odd/even headers/footers, roman numbering,
  landscape, copies, page ranges, odd/even only, **print preview**, PDF and PostScript export,
  system print (printer or PDF requester), page-image print, and the mail-merge commands
  (`>DF >RU >SV >IF >EL >EI >RP ...`, `&variables&`).

## Keys

| Key | Action | Key | Action |
|---|---|---|---|
| Arrows | move | Shift+arrows | select |
| Ctrl+Left/Right | word | Ctrl+Up/Down | paragraph |
| Home / End | line start/end | Ctrl+Home/End | document start/end |
| Ctrl+A | select all | Ctrl+B | box mode |
| Ctrl+C / X / V | copy / cut / paste | Ctrl+Z / Y | undo / redo |
| Ctrl+D | delete line | Ctrl+E | delete to end of line |
| Ctrl+F / R | find / replace | Ctrl+G | go to line/page/column/marker |
| Ctrl+K | clear block markers | Ctrl+L | previous position |
| Ctrl+N / O / S | new / open / save | Ctrl+P | print |
| Ctrl+T | transpose characters | Ctrl+U | undelete |
| Ctrl+W | close document | Ctrl+Q | quit |
| F1 | help | F2 | spell word |
| F3 | find next | F4 | replace |
| F5 | print preview | F6 | thesaurus |
| F7 | word count | F8 / Ins | insert / overwrite |
| F9 | block marker | F10 | copy block here |
| Ctrl+Del | delete block | Tab | tab (or glossary expand) |

Deliberate difference from ProText: Ctrl+Z is *undo* and Ctrl+A is *select all* (modern
bindings); ProText's block marker is on F9.

## ARexx commands (port `PROTEXT`)

`OPEN f`, `NEW`, `SAVE`, `SAVEAS f`, `CLOSE`, `QUIT`, `INSERT t`, `SETTEXT t`, `GETTEXT`,
`GETLINE [n]`, `GETCURSOR`, `SETCURSOR line col`, `SELECT from to`, `GETSELECTION`, `GETWORD`,
`LINES`, `FIND t`, `REPLACE a TO b`, `REPLACEALL a TO b`, `GOTO n`, `CUT`, `COPY`, `PASTE`,
`UNDO`, `REDO`, `FORMAT`, `UPPER`, `LOWER`, `TITLE`, `SORT [DESC]`, `WORDCOUNT`, `DOCS`,
`SWITCH n`, `GETINFO`, `IMPORT fmt path`, `EXPORT fmt path`, `PRINT`, `PREVIEW`, `PAGES`,
`EXPORTPDF p`, `EXPORTPS p`, `SETOPT key val`, `MACRO RECORD|STOP|PLAY`, `RUNSCRIPT p`,
`MERGE`, `CMD name`, `HELP`.  Text arguments understand `\n`, `\t`, `\\`.
Formats for `IMPORT`/`EXPORT`: `txt utf8 cp437 atarist ascii rtf html md ftxt ws(import)`.
`SETOPT` keys: `rm tm bm sm fontsize paper landscape wrap insert spell autocorrect justify header footer`.

Start-up options: `aiprotext [files] [--rexx "COMMAND"]...`; each `--rexx` is executed after the
window opens and its result is printed on the console as `[PROTEXT-REXX] RC=.. RES=..`.

Sample scripts are in `support/ARexx/`.

## Layout language (stored commands)

A line beginning with `>` is a stored command and is never printed; a line beginning with `<` is
a ruler. Sizes may be given in inches (`1"`), mm, cm, or as a bare number in tenths of an inch.
Example:

```
>TM 1"
>BM 1"
>HE AiProText letter                      Page %
>FO Confidential
>RJ ON
```

See `examples/letter.txt` and `examples/merge.txt`.

## Printing notes

* **Print** writes the laid-out text (margins, headers, page breaks) to `SYS:T` and hands it to the
  system print requester (a real printer if configured, otherwise the PDF default).
* **Export PDF / PostScript** write the full layout (proportional-free Courier with bold, italic,
  underline) directly.
* **Print page image** prints the preview rendering of the current page.

## Known limits (honest list)

* No split-screen view, no on-screen ruler editing, no proportional fonts in print output (Courier
  family only), no DOCX/ODT import, no spell-checker language other than the bundled English list,
  and the thesaurus is a small built-in list unless `Thesaurus.dat` from AiWriter is present.
* Macros record menu/ribbon commands and typed text, not raw key strokes.
* Mouse-wheel scrolling relies on the system sending the NewMouse wheel codes (0x7A/0x7B).

## Build

Host unit tests: `cd tests && g++ -std=c++17 -I../src test_core.cpp ../src/pt*.cpp -o /tmp/ptt && /tmp/ptt`

Target: `ninja aiprotext_m68k` (part of `suite_apps_m68k`). The binary is staged as
`SYS:Apps/AiProText/AiProText` (and `/usr/bin/aiprotext`).
