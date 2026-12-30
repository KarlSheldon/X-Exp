# AmI x64 Dev 1.0 — Unified GNU & Pascal IDE + Legacy Amiga C/C++ Converter

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

`AmI x64 Dev` (`/usr/bin/aixdev`, `SYS:Tools/AiXDev`) integrates single-file and multi-file project development using the `toolbar.library` v47.1 window-attached menu bar and docked top icon toolbar. **`BP7IDE` remains installed alongside `AmI x64 Dev`** and is directly accessible from the `BP7IDE` toolbar button and `Tools` menu.

## Supported Languages & Compiler Availability

### Native On-Guest MC68060 Compilers (Pre-Installed on `SYS:`)

| Language | File Extensions | Compiler / Flags | Status |
|---|---|---|---|
| **C** | `.c`, `.h` | `/usr/bin/gcc` (C11/C17/C23, LTO, OpenMP) | On-guest native MC68060 |
| **C++** | `.cpp`, `.cc`, `.cxx`, `.hpp` | `/usr/bin/g++` (C++17/C++20) | On-guest native MC68060 |
| **Fortran** | `.f`, `.f90`, `.f95` | `/usr/bin/gfortran` (Fortran 90/95) | On-guest native MC68060 |
| **Objective-C** | `.m` | `/usr/bin/gcc -x objective-c -lobjc` (`cc1obj`) | On-guest native MC68060 |
| **Objective-C++** | `.mm` | `/usr/bin/g++ -x objective-c++ -lobjc` (`cc1objplus`) | On-guest native MC68060 |
| **Pascal / BP7** | `.pas`, `.pp`, `.inc` | `/usr/bin/bpc` (`tpc`, `fpc`) | On-guest native MC68060 |
| **M68k Assembly** | `.s`, `.asm` | `/usr/bin/as` (Binutils 2.42) | On-guest native MC68060 |
| **Makefile / ARexx** | `Makefile`, `SMakefile`, `LMKFile`, `.rexx`, `.rx` | `make` / `RX` | Syntax highlighting + runner |

### Host Cross-Compilers & Upstream GCC 13 `m68k` Notes

| Language | Host Cross Tool | Status |
|---|---|---|
| **Modula-2** | `gm2-13-m68k-linux-gnu` | Host cross-compiler (upstream GCC 13 `m2/gm2-libs/config-host` omits `--host=m68k-linux-gnu` in Canadian-cross builds) |
| **Ada** | `gnat-13-m68k-linux-gnu` | Host cross-compiler |
| **D (`libphobos`) / Go (`libgo`)** | — | Not supported for `m68k-linux-gnu` in upstream GCC 13.3.0 |

## Legacy Amiga C/C++ Converter (`amigaconv`)

Auto-detects and converts projects non-destructively from all **7** classic Amiga toolchains:
1. **Lattice C** (`LMKFile`, `LC.opt`)
2. **SAS/C & C++** (`SMakefile`, `SCOPTIONS`)
3. **HiSoft C/C++** (`*.hpr`)
4. **StormC** (`*.storm`, `*.¶`)
5. **VBCC** (`vc` Makefiles, `__reg("d0")`)
6. **Maxon C/C++** (`*.mcp`, `*.project`)
7. **Older Amiga GCC** (2.95/3.4 `-noixemul` Makefiles)

Outputs into a clean target directory containing:
- `amiga_legacy_compat.h` (safe GCC 13 / `glibc 2.39` / `libstdc++` compatibility macros)
- `Makefile` (configured for `gcc`/`g++` + `-I/sys/NDK/Include_H -L/sys/NDK/Lib -lauto -lamiga`)
- `<name>.aixproj` (AmI x64 Dev project manifest)
- `CONVERSION_REPORT.txt` (summary of rewritten qualifiers, removed pragmas, header updates, and C++ upgrades)

Standalone CLI usage:
```text
amigaconv --src <in_dir> --out <out_dir> [--toolchain auto|lattice|sasc|hisoft|stormc|vbcc|maxon|oldgcc] [--name <proj>]
```

## GUI Toolbar, Menus & Keyboard Workflow

- **Window-Attached Menus:** `File` (`New`, `Open`, `Save`, `Quit`), `Project` (`Open Project`, `Import Legacy C/C++`, `Close`), `Build` (`Compile`, `Build Project`, `Run`, `Clean`), `Language` (`C`, `C++`, `Pascal`, `Fortran`, `Obj-C`, `Obj-C++`, `Asm`), `Tools` (`AminetSearch`, `BP7IDE`, `Shell`), `Help` (`AmI x64 Help`, `About AmI x64 Dev`).
- **Top Icon Toolbar:** `New`, `Save`, `Import`, `Compile`, `Build`, `Run`, `Explor`, `BP7IDE`.
- **Panes:** Left `PROJECT EXPLORER`, syntax-highlighted line-numbered editor, and bottom tabbed `Build Output` / `Conversion Report` pane.

## ARexx Port (`AIXDEV`)

- `OPEN <file>` — open source file in editor
- `OPEN_PROJECT <proj.aixproj>` — load project manifest into Project Explorer
- `IMPORT "<src_dir>" "<out_dir>" [toolchain]` — convert legacy Amiga C/C++ project and open it
- `COMPILE` / `BUILD` / `STATUS` / `QUIT` — drive builds programmatically (used by `AminetSearch` `->IDE`)
