# Manual 03: GNU 13.3.0 Compilers & NDK 3.2R4 Guide

> **AmI x64 v0.7 Documentation Suite** | **Manual 03 of 10** | **Target:** MC68060 big-endian (`glibc 2.39` POSIX + AmigaDOS Hunk)

## 1. GNU Compiler Suite Overview

**AmI x64 v0.7** ships a real Canadian-cross-built **GNU Compiler Collection 13.3.0** + **Binutils 2.42** + **GDB 14.2** natively on `SYS:` (`/usr/bin`, `/usr/libexec/gcc/m68k-linux-gnu/13.3.0/`).

| Language | Binary / Flag | Runtime Library | Availability |
|---|---|---|---|
| **C** (C11/C17/C23, LTO, OpenMP) | `/usr/bin/gcc` | `libc.so.6`, `libgomp.a` | **Native MC68060 (on-guest)** |
| **C++** (C++17/C++20, Exceptions) | `/usr/bin/g++` | `libstdc++.so.6` | **Native MC68060 (on-guest)** |
| **Fortran** (F77/F90/F95) | `/usr/bin/gfortran` | `libgfortran.a` | **Native MC68060 (on-guest)** |
| **Objective-C** | `/usr/bin/gcc -x objective-c` (`cc1obj`) | `libobjc.a`, `libobjc.so.4` | **Native MC68060 (on-guest)** |
| **Objective-C++** | `/usr/bin/g++ -x objective-c++` (`cc1objplus`) | `libobjc.a`, `libstdc++.so.6` | **Native MC68060 (on-guest)** |
| **M68k Assembly** | `/usr/bin/as` | — | **Native MC68060 (on-guest)** |
| **Modula-2** | `gm2-13-m68k-linux-gnu` | `libm2pim` | **Host cross-compiler only** |
| **Ada** | `gnat-13-m68k-linux-gnu` | `libgnat` | **Host cross-compiler only** |
| **D / Go** | — | — | Not supported on `m68k` in GCC 13.3.0 |

> **Upstream GCC 13 `m68k` Notes:** Modula-2 Canadian-cross fails upstream in `gcc/m2/Make-lang.in` (`m2/gm2-libs/config-host` omits `--host=m68k-linux-gnu` when `build != host`). `libphobos` (D) and `libgo` (Go) have no `m68k-linux-gnu` port in GCC 13.3.0. All other GNU languages including Objective-C and Objective-C++ with `libobjc` run natively inside **AmI x64 Shell**.

## 2. Common Compilation Recipes

```text
; C with optimization + Link-Time Optimization
/usr/bin/gcc -O2 -flto hello.c -o hello

; C with OpenMP multithreading (SMP worker offload)
/usr/bin/gcc -O2 -fopenmp omp_demo.c -o omp_demo

; C++17 with exceptions
/usr/bin/g++ -std=c++17 -O2 app.cpp -o app

; Fortran 90/95
/usr/bin/gfortran -O2 matrix.f90 -o matrix

; Objective-C & Objective-C++ with GNU libobjc runtime
/usr/bin/gcc -O2 -x objective-c app.m -lobjc -o app_objc
/usr/bin/g++ -O2 -x objective-c++ app.mm -lobjc -o app_objcxx
```

## 3. Binutils 2.42, GDB 14.2 & Build Tools

- **Binutils:** `as`, `ld`, `ar`, `ranlib`, `nm`, `objdump`, `objcopy`, `readelf`, `strip`, `strings`, `size`.
- **Debugger:** `gdb` 14.2 with full DWARF-4/5 symbols, disassembly, register dumps, and batch mode:
  ```text
  /usr/bin/gcc -g -O0 prog.c -o prog
  /usr/bin/gdb -batch -ex "disassemble main" -ex "info registers" prog
  ```
- **Build Automation:** GNU `make`, `autoconf`, `automake`, `libtool`, `flex`, `bison`, `pkg-config`, `bash`.

## 4. NDK 3.2R4 & Expanded Linker Archives (`SYS:NDK/`)

`SYS:NDK/` (`NDK:`) provides complete headers, linker archives, documentation, and **13+ buildable examples**:

### Directory Layout

- `NDK:Include_H/` — Standard AmigaOS 3.2R4 headers (`exec/`, `dos/`, `intuition/`, `graphics/`, `libraries/`, `datatypes/`, `devices/`, `reaction/`, `classes/`, `gadgets/`, `images/`, `rexx/`, `mui/`)
- `NDK:Include_H/amigaos68k/` — Extension headers (`amiga_lvo.h`, `datatypes_ext.h`, `highmem.h`, `midi_usb.h`, `printer_pdf.h`, `printer_vendors.h`, `scanner_vendors.h`, `commodities_ext.h`, `posix_bridge.h`, `vesa.h`, `kmod.h`, `plugin.h`)
- `NDK:Include_H/libraries/` — Clean-room 3rd-party headers: `reqtools.h`, `openurl.h`, `triton.h`, `gtlayout.h`, `classact.h`, `toolbar.h`, `mui_clean.h`, `amigavector.h`, `warp3d.h`, `amigasoundfx.h`, `poseidon.h`
- `NDK:Lib/` — Expanded static linker libraries:

| Archive | Contents |
|---|---|
| `libamiga.a` | Classic AmigaOS LVO stubs (`__amiga_lvo_call` safe for GCC 13) |
| `libamiga_elf.a` | POSIX <-> AmigaOS `SYS_AMIGA_LVO` (#499) bridge library |
| `libauto.a` | Auto-open/auto-close constructors for core OS libraries (GCC/libnix compatible) |
| `libnix_amiga.a` | Minimal `-noixemul` C/OS helper runtime for legacy Amiga sources |
| `libclassact.a` | ClassAct 2.0/3.3 gadget/window helper wrappers |
| `libmui.a` | MUI 3.8/5 helper wrappers and BOOPSI dispatchers |

## 5. Building Classic AmigaDOS Hunk Executables (`ndk-gcc` & `elf2hunk`)

Use `ndk-gcc` to compile standard C source with GCC 13.3.0 and emit a clean **AmigaDOS Hunk (`0x03F3`)** executable runnable on both **AmI x64 v0.7** and classic Kickstart 3.1/3.2 Amigas:

```bash
ndk-gcc -o my_app my_app.c -lamiga -lauto -lnix_amiga -lclassact -lmui
```

`elf2hunk` converts ELF32 relocatable binaries into AmigaDOS Hunk executables (`HUNK_CODE`, `HUNK_DATA`, `HUNK_BSS`, `HUNK_RELOC32`). `FlexCat` compiles `.cd` / `.ct` translation descriptors into IFF `FORM CTLG` `.catalog` files.

## 6. Hybrid POSIX + AmigaOS Development

POSIX programs linked with `-lamiga_elf` can open Workbench windows, attach menus/toolbars, query memory/CPU/GPU, decode DataTypes, print, scan, and speak ARexx directly:

```c
#include <amigaos68k/amiga_lvo.h>
int win = amiga_wb_win_open("Demo", 640, 480, AMIGA_WB_WIN_MENU);
amiga_wb_win_blit(win, argb_pixels, 640, 480);
amiga_wb_win_close(win);
```
