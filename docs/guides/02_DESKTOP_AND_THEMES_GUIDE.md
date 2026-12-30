# Manual 02: AmI x64 v0.7 Desktop, Themes & Preferences Guide

> **AmI x64 v0.7 Documentation Suite** | **Manual 02 of 10** | **Compatibility:** Workbench 3.1/3.2 (`40.42`), Kickstart 3.1/3.2 (`40.68`), AmigaOS GlowIcons/ColorIcons, ReAction OS 3.2.

## 1. Desktop Overview

**AmI x64 v0.7** provides a complete Amiga Workbench 3.1/3.2-compatible graphical desktop running at `1024x768x32` RTG by default:

- **Screen Title Bar:** Displays `AmI x64 v0.7` on the left and configurable **`TitleClock`** output (`[RTG 1024x768] E:<ExecFree> P:<PosixFree> MM-DD HH:MM:SS`) on the right. Right-click anywhere on the top bar for pull-down menus.
- **Desktop Icons:** Volume icons (`AmigaSys`, `RAM Disk`, `ESP`, optional `GDRIVE:`), `Downloads` shortcut, `Trashcan`, and left-out shortcuts (`Shell`, `AmigaWeb`, `FontViewer`, `MultiView`, `Clock`, `Calculator`, `Exchange`, `Welcome`).
- **Scrollable Drawers & Windows:** Every Intuition drawer, shell, preference editor, utility, and tool window exposes proportional vertical and horizontal scrollbars with drag-thumb, track-paging, and arrow stepping.
- **GlowIcons & DefIcons:** Ships **56 `def_*.info` GlowIcons** in `ENVARC:Sys/` plus automatic type-based double-click dispatch (`.pdf` -> `AmigaPDF`, `.rexx`/`.rx` -> `RX`, `.guide` -> `AmigaGuide`, images/audio/video/archives -> `MultiView`).

### Top-Level Screen Menus

| Menu | Key Entries |
|---|---|
| **Workbench** | Backdrop, Execute Command, Redraw All, Update All, Last Message, About `AmI x64 v0.7`, Quit |
| **Window** | New Drawer, Open Parent, Close, Clean Up, Select Contents, Show (`Only Icons`/`All Files`), View By (`Icon`/`Name`/`Date`/`Size`) |
| **Icons** | Open (`O`), Information (`I`), Snapshot (`S`), Leave Out (`L`), Put Away (`P`), Empty Trash |
| **Tools** | `Shell` (`W`), `Clock`, `Calculator`, `MultiView`, `TextEdit`, `BP7IDE`, `FontViewer`, `Exchange`, `Print...`, `Scanner...`, `MUI Prefs`, `Memory Prefs`, `ShowConfig`, `Find...`, `AmigaMarkdown`, `AmigaJSON`, `AmigaPDF`, `ResetWB`, `Themes Prefs...`, `IconSets Prefs...` |
| **Internet** | `AmigaWeb`, `AmigaWebIRC`, `AmiTelnet`, `AmigaFTP60`, `AmiWork`, `GDrive Prefs`, `Downloads Prefs` |
| **ARexx** | Execute ARexx (`R`), Open `SYS:REXX`, `sysinfo.rexx`, Quick Theme Switchers, `ARexx.guide` |
| **Help** | `AmI x64 Help Documentation Center...`, Quick PDF Guides (`ROM & Shell`, `Desktop & Themes`, `Compilers & IDE`, `Libraries & Handlers`), `AmigaPDF Viewer...`, About `AmI x64 v0.7` |

## 2. Live 13-Theme Engine & 9 Icon Sets (`SYS:Prefs/Themes` & `SYS:Prefs/IconSets`)

**AmI x64 v0.7** features a zero-reboot live theme engine (`m68k_kernel/gui/theme_engine.c`) persisted in `ENV:Sys/theme.prefs` and `ENVARC:Sys/theme.prefs` (`FORM PREF` `THME` chunk). Cold boot defaults to **`[2] wb31` (Workbench 3.1/3.2)**.

| ID | Slug | Display Name | Visual Style |
|---:|------|--------------|--------------|
| 0 | `wb13` | Workbench 1.3 | Classic Amiga blue, white & orange square chrome |
| 1 | `wb20` | Workbench 2.0 | 4-color grey 3D bevels |
| 2 | `wb31` | Workbench 3.1/3.2 | Refined OS 3.2 default with slate-blue titlebars |
| 3 | `wb4` | Workbench 4 | Glossy sapphire/silver OS 4 bevels |
| 4 | `mac7` | Mac OS 7 | Monochrome System 7 pinstripes |
| 5 | `aqua` | Mac OS X Aqua | Brushed gel silver + traffic-light gadgets |
| 6 | `macos` | Mac OS Current | Light frosted flat chrome |
| 7 | `win95` | Windows 95 | Teal desktop + classic grey raised 3D frames |
| 8 | `winxp` | Windows XP | Luna royal blue titlebars + warm beige |
| 9 | `win11` | Windows 11 | Fluent light Mica hairlines + crisp blue desktop |
| 10 | `beos` | BeOS | Yellow left-tab titlebars |
| 11 | `next` | NeXT PC | Black titlebars + charcoal desktop |
| 12 | `gem` | GEM | Double-bordered black GEM frames |

```text
1.SYS:> THEME LIST
1.SYS:> THEME SET win95 SAVE
1.SYS:> ICONSET LIST
1.SYS:> ICONSET SET os4 SAVE
1.SYS:> ICONSET MATCH
```

**Icon Set Selector (`SYS:Prefs/IconSets`):** Includes **9 clean-room self-designed icon sets** (`os13`, `os20`, `os31`, `os32` default, `os4`, `mac`, `windows`, `beos`, `next`), each with 16 dual-state Normal/Selected `40x36` `FORM ICON` `.info` files (144 total in `SYS:Prefs/Presets/IconSets/`), persisted in `ENVARC:Sys/iconset.prefs` (`ICST` chunk). Custom user-dropped `.info` packs placed under `SYS:Prefs/Presets/IconSets/<PackName>/` are auto-discovered via **Rescan**.

## 3. AmiDock 1.0 Floating Application Dock

`AmiDock` (`/usr/bin/amidock`, `SYS:WBStartup/AmiDock`) is a borderless floating rounded capsule (`740x76`) anchored at the top or bottom of the screen:

- **Launcher Tiles (8):** `Shell`, `Web`, `MultiView`, `TextEdit`, `BP7 IDE`, `SysSpeed`, `Prefs`, `Calc` with hover magnification (`40px` -> `50px`) and tooltip pills.
- **Live Dockies (4):** `CPU` load/profile, `MEM` Exec/POSIX free meters, `CLK` live clock, and `Trash`.
- **Configuration:** Persisted in `ENVARC:Sys/amidock.prefs` (`POSITION`, `MAGNIFY`, `AUTOHIDE`, `ITEMS`).
- **ARexx Port (`AMIDOCK`):** `PING`, `STATUS`, `POSITION <TOP|BOTTOM>`, `ADD`, `REMOVE`, `HOVER`, `LAUNCH`, `SAVE`, `QUIT`.

## 4. Window-Attached Menus & 4-Edge Toolbars (`toolbar.library` v47.1)

Applications such as `AminetSearch`, `AmI x64 Dev`, `AmigaPDF 2.0`, and `AmI x64 Help 1.0` render Windows-style **window-attached menu bars** flush under their titlebars and **icon/tile toolbars** docked along any of the four window edges (`TOP`, `BOTTOM`, `LEFT`, `RIGHT`). Strips support arbitrary tile sizes, separators, toggle/checked/disabled states, tooltips, built-in GlowIcons (`TBG_BUILTIN`), custom `ARGB32` bitmaps, and menu-equivalent `IDCMP_MENUPICK` dispatch.

## 5. Commodities Suite (16 Included, `SYS:Tools/Commodities/`)

All 16 commodities are powered by `commodities.library` v47.2 (all 28 NDK 3.2R4 LVOs) and managed centrally via **`Exchange`**:

| Commodity | Default Hotkey | Purpose |
|---|---|---|
| **Exchange** | — | Central broker control panel (`Enable`/`Disable`/`Show`/`Hide`/`Remove`/`Refresh`) |
| **AutoPoint** | — | Focus-follows-mouse window activation |
| **Blanker** | — | Screen saver (`Starfield+Boing`, `Matrix`, `Plasma`, `DPMS Black`) |
| **ClickToFront** | `Double-click` | Bring window to front (Shift+dbl-click sends to back) |
| **ClipHistory** | `ctrl alt v` | 16-slot Unit-0 clipboard ring buffer with Paste (`InvertKeyMap`+`AddIEvents`) |
| **CrossDOS** | — | MS-DOS FAT12/16/32 floppy & media translation |
| **DefIcons** | — | File-type icon & default-tool association manager (56 `def_*.info`) |
| **EdgeSnap** | `ctrl alt s` | Window edge snapping & half/quarter tiling (`ctrl alt arrows`) |
| **FKey** | `ctrl alt f` | 12 configurable function-key macros (`ENVARC:FKey.prefs`) |
| **IHelp** | `ctrl alt h` | Quick-reference hotkey guide for all 16 commodities |
| **MouseAccel** | — | Pointer acceleration threshold/multiplier & L/R button swap |
| **MouseBlanker** | — | Auto-hide mouse pointer while typing |
| **NoCapsLock** | — | Disable accidental CapsLock key toggles |
| **TitleClock** | — | Workbench screen bar clock & memory formatter |
| **ToolsMenu** | `ctrl alt t` | 12-item customizable quick-launch menu (`ENVARC:ToolsMenu.cfg`) |
| **WinSwitcher** | `lalt tab` | Window switcher with `[Icon]` status, Switch/Iconify/Close |

## 6. Preferences Editors (`SYS:Prefs/` — 30 Editors)

All standard OS 3.2 editors save canonical big-endian IFF `FORM PREF` files (with 6-byte `PRHD` header) to `ENV:Sys/` (`Use`) and `ENVARC:Sys/` (`Save`). Run `C:IPrefs` to reload all active settings live.

| Category | Editors |
|---|---|
| **Display & Theme** | `ScreenMode` (`SCRM`), `Overscan` (`OSCN`), `Palette` (`PALT`), `WBPattern` (`PTRN`), `Font` (`FONT`), `Pointer` (`PNTR`), `Themes` (`THME`), `IconSets` (`ICST`), `Picasso96Mode`, `ReAction` (`RACT`), `MUI` |
| **Input & Locale** | `Input` (`INPT`), `Locale` (`LCLE` — 30 countries, 15 languages, 60 catalogs), `IControl` (`ICTL`), `Time` |
| **Audio, Print & Scan** | `Sound` (`SOND`), `AHI` (`AHIU`/`AHIG`), `MIDI`, `Printer` (`PTXT`/`PUNT`/`PDEV`/`PRNT`), `PrinterGfx` (`PGFX`), `PrinterPS` (`PSPD`), `Scanner`, `Serial` (`SERL`) |
| **System & Cloud** | `Workbench` (`WBNC`/`WBTF`), `ASL` (`ASL `), `DefIcons`, `Downloads` (`DNLD`), `Memory` (High-Mem & `RAD:`), `GDrive` (`GDRIVE:`) |

> **CLI Automation:** All canonical editors accept `FROM <file> USE`, `SAVE`, or `EDIT` templates in **AmI x64 Shell**.
