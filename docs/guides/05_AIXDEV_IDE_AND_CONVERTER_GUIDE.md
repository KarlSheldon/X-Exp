# Manual 05: AmI x64 Dev 1.0 Unified IDE & Legacy Amiga Converter Guide

> **AmI x64 v0.7 Documentation Suite** | **Manual 05 of 10** | **Binaries:** `/usr/bin/aixdev` (`SYS:Tools/AiXDev`), `/usr/bin/amigaconv` | **ARexx:** `AIXDEV.1`

## 1. Overview

**`AmI x64 Dev 1.0`** is the unified modern GUI Integrated Development Environment for **AmI x64 v0.7**, bringing together GNU 13.3.0 compilers, Borland Pascal 7 / Free Pascal, multi-file projects (`.aixproj`), syntax highlighting across 10 languages, a built-in legacy Amiga C/C++ converter (`amigaconv`), and ARexx automation from `AminetSearch`.

`AmI x64 Dev` uses **`toolbar.library` v47.1** for its window-attached menu bar and docked top icon strip. **`BP7IDE` remains installed alongside `AmI x64 Dev`** and opens in one click from the `BP7IDE` toolbar button.

## 2. Window Layout, Menus & Toolbar

- **Window-Attached Menus:**
  - `File`: `New`, `Open`, `Save`, `Quit`
  - `Project`: `Open Project (.aixproj)`, `Import Legacy C/C++...`, `Close Project`
  - `Build`: `Compile`, `Build Project`, `Run`, `Clean`
  - `Language`: `C`, `C++`, `Pascal`, `Fortran`, `Objective-C`, `Objective-C++`, `Assembly`
  - `Tools`: `AminetSearch`, `BP7IDE`, `AmI x64 Shell`
  - `Help`: `AmI x64 Help`, `About AmI x64 Dev 1.0`
- **Top Icon Toolbar:** `New`, `Save`, `Import`, `Compile`, `Build`, `Run`, `Explor`, `BP7IDE`.
- **Workspace Panes:**
  - **Left:** `PROJECT EXPLORER` showing active project name, detected legacy toolchain, and source/header tree.
  - **Center:** Dark-themed line-numbered code editor with live keyword/string/comment/preprocessor syntax highlighting.
  - **Bottom:** Tabbed **`Build Output`** and **`Conversion Report`** log panes.

## 3. Syntax Highlighting (10 Languages)

| Language | Extensions | Build Command |
|---|---|---|
| **C** | `.c`, `.h` | `/usr/bin/gcc -O2` |
| **C++** | `.cpp`, `.cc`, `.cxx`, `.hpp` | `/usr/bin/g++ -O2` |
| **Pascal / BP7** | `.pas`, `.pp`, `.inc` | `/usr/bin/bpc` |
| **Fortran** | `.f`, `.f90`, `.f95` | `/usr/bin/gfortran -O2` |
| **Objective-C** | `.m` | `/usr/bin/gcc -O2 -x objective-c -lobjc` |
| **Objective-C++** | `.mm` | `/usr/bin/g++ -O2 -x objective-c++ -lobjc` |
| **M68k Assembly** | `.s`, `.asm` | `/usr/bin/as` |
| **Makefile** | `Makefile`, `SMakefile`, `LMKFile`, `.mk` | `/usr/bin/make` |
| **ARexx** | `.rexx`, `.rx` | `RX` |
| **Legacy Amiga C/C++** | Auto-detected | Converted via `amigaconv` -> GCC 13 |

## 4. Legacy Amiga C/C++ Converter (`amigaconv`)

`amigaconv` converts classic Amiga source trees **non-destructively** into a fresh output directory ready for **GCC 13.3.0** and **NDK 3.2R4**. All **7** popular Amiga toolchains are supported and automatically detected:

| # | Toolchain | Auto-Detection Markers | Automatic Transformations |
|---|---|---|---|
| 1 | **Lattice C** | `LMKFile`, `LC.opt` | Strips `__saveds`/`__far`/`__near`/`__chip`/`__fast`, rewrites Lattice pragmas & includes |
| 2 | **SAS/C & C++** | `SMakefile`, `SCOPTIONS` | Converts `register __a0..__a6/__d0..__d7`, strips `__asm`/`__interrupt`, remaps `<pragmas/*>` |
| 3 | **HiSoft C/C++** | `*.hpr` | Rewrites HiSoft qualifiers, project metadata, and old Amiga header names |
| 4 | **StormC** | `*.storm`, `*.¶` | Upgrades `<iostream.h>` -> `<iostream>`, normalizes GCC-safe C++ syntax |
| 5 | **VBCC** | `vc` Makefiles, `__reg("d0")` | Strips `__reg("..")` and `vc` flags, maps link libs to `-lauto -lamiga` |
| 6 | **Maxon C/C++** | `*.mcp`, `*.project` | Normalizes legacy C++ includes, strips Maxon qualifiers, emits GNU `Makefile` |
| 7 | **Older Amiga GCC** | `-noixemul` Makefiles | Replaces legacy GCC 2.95/3.4 flags with GCC 13.3.0 + `-lnix_amiga -lauto -lamiga` |

### Output Directory Contents

- **`amiga_legacy_compat.h`** — Safe GCC 13 / `glibc 2.39` / `libstdc++` header avoiding collisions with reserved C/C++ macros (`__asm`, `__d0..__d7`, `__a0..__a6`, `__aligned` are stripped inline during conversion rather than redefined).
- **`Makefile`** — Wired to `gcc`/`g++` with `-I/sys/NDK/Include_H -L/sys/NDK/Lib -lauto -lamiga`.
- **`<project>.aixproj`** — AmI x64 Dev project manifest recording toolchain, language, and file list.
- **`CONVERSION_REPORT.txt`** — Detailed summary of converted sources, headers, rewritten qualifiers, removed pragmas, include rewrites, and C++ upgrades.

### Standalone CLI Syntax

```text
amigaconv --src <in_dir> --out <out_dir> \
          [--toolchain auto|lattice|sasc|hisoft|stormc|vbcc|maxon|oldgcc] \
          [--name <proj_name>]
```

```text
1.SYS:> amigaconv --src /sys/Downloads/Aminet/HelloWB_src --out /tmp/hellowb_cli
```

## 5. `AminetSearch` -> `AmI x64 Dev` Automated Workflow

1. Launch **`AminetSearch`** (`SYS:Tools/AminetSearch`).
2. Filter by section **`dev`** and locate a `[SRC]` package (e.g., `HelloWB_src.lha`).
3. Click **`->IDE`**. `AminetSearch` unpacks to `<Downloads>/Aminet/<pkg>`, connects to ARexx port **`AIXDEV`**, sends `IMPORT "<unpacked>" "<out>"`, converts the legacy source, displays the report, and invokes `COMPILE`.

## 6. CLI Options & ARexx Port (`AIXDEV`)

```text
AmI x64 Dev [--import <src_dir> <out_dir>] [--project <proj.aixproj>] [--open <file>] [--hold-ms <ms>]
```

| ARexx Verb | Action |
|---|---|
| `OPEN <file>` | Open file into editor buffer |
| `OPEN_PROJECT <file.aixproj>` | Load project manifest & explorer tree |
| `IMPORT "<src>" "<out>" [toolchain]` | Run `amigaconv` and open resulting project |
| `COMPILE` | Compile active file |
| `BUILD` | Build full project via generated `Makefile` |
| `STATUS` | Return active project/file/build state |
| `QUIT` | Close `AmI x64 Dev` cleanly |
