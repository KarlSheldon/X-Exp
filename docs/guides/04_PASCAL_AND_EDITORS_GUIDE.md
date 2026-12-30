# Manual 04: Borland Pascal 7, Free Pascal & Editors Guide

> **AmI x64 v0.7 Documentation Suite** | **Manual 04 of 10** | **Compilers:** Clean-room `bpc` / `tpc` / `fpc`, `BP7IDE` (`bp` / `fp`), 45 SDK Units, 14 Includes, 15 Dual-Target Examples.

## 1. Clean-Room Borland Pascal 7.0 with Objects & Free Pascal

**AmI x64 v0.7** ships a clean-room Turbo/Borland Pascal 7.0 with Objects and Free Pascal compatible compiler suite (`/usr/bin/bpc` with `tpc` and `fpc` symlinks) supporting two code-generation targets from the exact same source code:

| Target Flag | Output Format | Use Case |
|---|---|---|
| **`-Tamiga`** | AmigaDOS Hunk (`0x03F3`) | Native Kickstart 3.1/3.2 & **AmI x64** apps (0 `elf2hunk` warnings) |
| **`-Tposix`** | MC68060 ELF32 big-endian | Full `glibc 2.39` + `SYS_AMIGA_LVO` hybrid apps |

```text
1.SYS:> bpc -Tamiga /usr/share/bp7/examples/bobs_blitter_gpu_demo.pas -o /tmp/bob_hunk
1.SYS:> fpc -Tposix /usr/share/bp7/examples/toolbar_winmenu_demo.pas -o /tmp/tb_posix
1.SYS:> bpc --use-gcc hello.pas -o hello
```

Passing `--use-gcc` compiles the lowered intermediate C directly with GCC 13.3.0 for maximum optimization.

## 2. `BP7IDE` — Classic Blue Pascal IDE (`/usr/bin/bp`, `/usr/bin/fp`)

**`BP7IDE` remains installed alongside `AmI x64 Dev 1.0`** and provides the iconic Borland Pascal 7 blue editing environment with full menu coverage and live visual GCC compilation progress:

### `BP7IDE` Menu Bar

| Menu | Key Actions & Shortcuts |
|---|---|
| **File** | `New`, `Open` (`F3`), `Save` (`F2`), `Save As`, `Save All`, `Change Dir`, `Print`, `DOS Shell`, `Exit` (`Alt+X`) |
| **Edit** | `Undo`, `Redo`, `Cut`, `Copy`, `Paste`, `Clear`, `Show Clipboard` |
| **Search** | `Find`, `Replace`, `Search Again`, `Go to Line Number`, `Show Last Compiler Error` |
| **Run** | `Run` (`Ctrl+F9`), `Parameters`, `Program Reset`, `Go to Cursor`, `Trace Into`, `Step Over` |
| **Compile** | `Compile` (`Alt+F9`), `Make` (`F9`), `Build`, `Destination` (Memory/Disk/Hunk/POSIX), `Primary File`, `Information` |
| **Debug** | `Evaluate/Modify`, `Watches`, `Toggle Breakpoint`, `Call Stack`, `User Screen` |
| **Tools** | `Messages`, `Grep`, `Turbo Assembler`, `AmI x64 Dev` |
| **Options** | `Compiler`, `Memory Sizes`, `Linker`, `Debugger`, `Directories`, `Tools`, `Environment`, `Save Options` |
| **Window** | `Tile`, `Cascade`, `Close All`, `Refresh Display`, `Size/Move`, `Zoom` (`F5`), `Next` (`F6`) |
| **Help** | `Contents`, `Index`, `Topic Search` (`Ctrl+F1`), `About BP7IDE` |

**ARexx Port (`BPIDE`):** Supports external automation (`OPEN`, `COMPILE`, `BUILD`, `RUN`, `STATUS`, `QUIT`).

## 3. Complete Pascal SDK Units (45 Units & 14 Includes)

All units live in `/usr/share/bp7/units/` (`pascal/units/`) and link against `libbp7sdk_amiga.a` / `libbp7sdk_posix.a`:

| Category | Units |
|---|---|
| **Core & TP7/FPC Compat** | `System`, `SystemExt`, `SysUtils`, `Strings`, `Objects`, `Crt`, `App`, `Views`, `Dialogs`, `Menus` |
| **AmigaOS Core** | `Exec`, `Dos`, `AmigaDOS`, `Intuition`, `Workbench`, `DataTypes`, `Devices`, `Commodities`, `Keymap`, `Locale`, `MuManual`, `HighMem`, `ARexx` |
| **Graphics, 2D & 3D** | `Graphics`, `Blitter`, `Sprites`, `Gfx2D`, `Gfx3D`, `VectorGfx`, `Warp3D`, `Toolbar` |
| **Audio & Music** | `Audio`, `AudioInput`, `AHI`, `SoundFX`, `ModPlayer`, `Midi` |
| **I/O, Net & Hardware** | `Network`, `Internet`, `Sana2`, `Printing`, `Scanning`, `USB`, `Drivers`, `DriverKit` |

**Include files (`pascal/include/`, 14):** `amiga_types.inc`, `arexx.inc`, `audio.inc`, `blitter.inc`, `driverkit.inc`, `gfx2d.inc`, `gfx3d.inc`, `lvo_offsets.inc`, `network.inc`, `printing.inc`, `scanning.inc`, `sprites.inc`, `toolbar.inc`, `usb.inc`.

## 4. Bundled Text, Code & Structured Data Editors

In addition to `BP7IDE` and `AmI x64 Dev`, **AmI x64 v0.7** ships a complete suite of lightweight editors and viewers in `SYS:Tools/` and `SYS:Utilities/`:

| Tool | Location | Features |
|---|---|---|
| **`TextEdit`** | `SYS:Tools/TextEdit` | Scrollable Workbench GUI text editor with Load/Save/New, ARexx port `TEXTEDIT.1` |
| **`EditPad`** | `SYS:Tools/EditPad` | Compact Notepad-style Workbench text editor |
| **`MEmacs`** | `SYS:Tools/MEmacs` | Classic MicroEmacs-style Amiga programmer editor |
| **`Ed`** | `SYS:C/Ed` | Standard AmigaDOS screen/line editor |
| **`More`** | `SYS:Utilities/More` | Fast scrollable text pager for long logs and docs |
| **`AmigaMarkdown`** | `SYS:Tools/AmigaMarkdown` | Markdown viewer & `--to-html` converter (ARexx port `AMIGAMD.1`) |
| **`AmigaJSON`** | `SYS:Tools/AmigaJSON` | Syntax-colored JSON Workbench GUI + `--validate`/`--stats`/`--pretty`/`--minify`/`--query` (ARexx port `AMIGAJSON.1`) |

```text
1.SYS:> AmigaMarkdown --to-html README.md
1.SYS:> AmigaJSON --pretty SYS:Samples/Web/sample.json
1.SYS:> TextEdit SYS:S/User-Startup
```
