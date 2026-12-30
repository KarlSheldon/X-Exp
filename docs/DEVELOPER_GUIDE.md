# AmI x64 v0.7 Developer Guide

**AmI x64 v0.7** (with **AmI x64 Rom v.07** and **AmI x64 Shell**) is a clean-room multitasking MC68060 operating system compatible with **Workbench 3.1/3.2**, **Kickstart 3.1/3.2**, **AmigaDOS 3.1/3.2**, and POSIX / glibc 2.39, running on post-2015 x86_64 Intel/AMD PCs via a bare-metal UEFI microkernel and JIT/MMU MC68060 emulation. For application compatibility, all system components and queried version numbers across Exec, Kickstart/ROM, Workbench, and libraries continue to report as Workbench/Kickstart 3.1/3.2 (`40.68` / `40.42` / `v47.x`).

## Architecture Overview

```
+----------------------------------------------------------------------+
|  User Applications                                                    |
|   - Classic AmigaOS 3.1/3.2 Hunk binaries (0x000003F3, Exec LVOs)    |
|   - Borland Pascal 7.0 w/ Objects & Free Pascal (bpc/tpc/fpc, bp/fp) |
|   - POSIX / glibc 2.39 / GNU m68k ELF32 binaries (TRAP #0 syscalls)  |
|   - Hybrid POSIX + AmigaOS ELF32 apps (libamiga_elf.a, syscall #499) |
|   - ARexx scripts (RexxMast MsgPort IPC) & AMPL OS Plugins           |
+----------------------------------------------------------------------+
|  AmI x64 Rom v.07 / AmI x64 v0.7 (KS 40.68 / WB 47.10 compat.)    |
|   exec, dos, intuition, graphics, layers, utility, datatypes v47.3,  |
|   (58 types incl. Web + markdown/office/sqlite/csv/yaml),            |
|   icon, diskfont, bullet (CGI2/TTF/OTF/WOFF), gadtools, asl,         |
|   commodities, amigaguide, locale, keymap, iffparse, workbench,      |
|   rexxsyslib, bsdsocket v4.307 (WaitSelect/SetErrnoPtr/TagList),       |
|   cybergraphics v41, Picasso96API v2/PicassoIV,                      |
|   rtg.library v40, ahi.device v6.6 (intelhda.audio), printer PDF 1.4,  |
|   camd.library v40.1, midi.device v40.1 (USB-MIDI 1.0),                |
|   scanner.device v40.1 (Canon/HP/Epson USB+WiFi, 10 encoders),         |
|   muimaster.library v20.68060 (MUI 3.8/5, 16 built-in MCCs),           |
|   ReAction classes (window/requester/arexx/gadgets/glyph),             |
|   reqtools v38 (ASL file/font/screenmode), openurl v7, resource v44,   |
|   highmem.library v1.0 (PV_HMEM >4 GiB, 2032 MiB bank switch, RAD:)    |
+----------------------------------------------------------------------+
|  Multi-FS & Container VFS (PFS3, OFS/FFS, ISO9660+Joliet/RR, FAT,    |
|   exFAT, NTFS, ext2/3/4, HFS+, ArchiveFS, GDriveFS, BIN/CUE)         |
+----------------------------------------------------------------------+
|  MC68060 CPU/FPU/MMU Engine + x86_64 JIT (cpu_m68060/)               |
|  Host x86_64 UEFI Microkernel + Loadable .kmod Drivers (host_ukernel)|
+----------------------------------------------------------------------+
```

## Dual-ABI Execution Model

AmigaOS68k natively executes two binary formats via `exec_any_binary()`:

1. **AmigaDOS Hunk Executables (`HUNK_HEADER` = `0x000003F3`)**
   - Loaded by `hunk_amiga_exec()` (up to 2 MiB, 16 hunks, `HUNK_CODE`, `HUNK_DATA`, `HUNK_BSS`, `HUNK_RELOC32`, `HUNK_RELOC32SHORT`, `HUNK_DREL32`; skips `HUNK_SYMBOL`, `HUNK_DEBUG`, `HUNK_NAME`, `HUNK_EXT`).
   - Entry receives CLI argument string in `A0` (newline-terminated) and length in `D0`, returning status code in `D0`.
   - `AbsExecBase` is mapped at address `$00000004`.
   - Built with `ndk-gcc` (default mode) using `amiga_hunk.ld`, `crt0_amiga.o`, `libamiga.a`, and `elf2hunk`, or with `bpc`/`tpc`/`fpc -Tamiga`.

2. **POSIX / glibc 2.39 ELF32 Executables (`\x7fELF`, `EM_68K`)**
   - Executed in isolated MC68060 MMU user address space (`0x01000000`–`0xBFFFFFFF`).
   - Supports static and dynamically linked glibc 2.39 binaries (`PT_INTERP` `/lib/ld.so.1`), full `fork`/`execve`/`mmap`/`epoll`/`pthread`/BSD sockets (108/108 dynamic, 107/107 static compliance), plus full GNU toolchain (`gcc`, `g++`, `binutils`, `make`, `bash`, `bzip2`, `xz`, `flex`, `bison`, `perl`, `autoconf`, `automake`, `libtool`, `pkgconf`).
   - Hybrid programs link `-lamiga_elf` (`ndk-gcc --posix`) or `bpc`/`fpc -Tposix` to call AmigaOS libraries, probe DataTypes, open Workbench ARGB surfaces, mount containers, and drive `GDRIVE:` through syscall `#499` (`SYS_AMIGA_LVO`).

## Memory Map (Guest MC68060)

| Range | Purpose |
| --- | --- |
| `0x00000004` | `AbsExecBase` (`SysBase`) pointer |
| `0x00100000`–`0x002FFFFF` | Kernel `.data` / `.bss` |
| `0x00300000`–`0x00DFFFFF` | Kernel heap (`K68_KHEAP_BASE`, 11 MiB) |
| `0x00E00000`–`0x00EFFFFF` | Extended ROM (`.extrom`, 1 MiB max) |
| `0x00F80000`–`0x00FFFFFF` | Kickstart 3.1 ROM (`.vectors` + `.text`, 512 KiB max) |
| `0x01000000`–`0xBFFFFFFF` | POSIX user VA space (stack top `0xBFF00000`, `mmap` at `0x40000000`) |
| `0x80000000`–`0xFEFFFFFF` | Bank-switched extended PC RAM window (2032 MiB per bank; bank-0 prefix optionally pinned as Exec Fast RAM) |
| `0xD0000000`–`0xD0FFFFFF` | Shared Exec window (`PA 0x01000000..0x01FFFFFF`) |
| `0xD1000000`–`0xF0FFFFFF` | Supervisor linear physical RAM window (`K68_PHYS_WIN_VA` `0xCF000000` + PA `0x02000000..0x21FFFFFF`, `512 MiB` POSIX pool max) |
| `0xF2000000`–`0xF2FFFFFF` | Sliding 16 MiB supervisor `PV_HMEM` aperture |
| `0xFF000000`–`0xFF00CFFF` | Paravirtualized hardware bridge MMIO (`PV_MIDI` at `0xFF00A000`, `PV_SCAN` at `0xFF00B000`, `PV_HMEM` at `0xFF00C000`) |

> **Important for hybrid apps:** Kernel `SYS_AMIGA_LVO` automatically translates user pointers in `[0x01000000, 0xC0000000)` through the process MMU table and `k68_phys_to_kva()`.

## `SYS:NDK` Layout & Assigns

Boot `S:Startup-Sequence` sets:
- `NDK:` → `SYS:NDK`
- `INCLUDE:` → `NDK:Include_H`
- `AUTODOCS:` → `NDK:Autodocs`
- `MUI:` → `SYS:MUI` (and `LIBS: MUI:Libs ADD`)
- `NDK:Tools` added to `Path` (and `FlexCat`, `elf2hunk`, `ndk-gcc` copied to `C:` and `/usr/local/bin`).

| Directory | Contents |
| --- | --- |
| `NDK:Include_H/` | GNU GCC 13.3.0-adapted NDK 3.2R4 headers, regenerated `inline/*.h` & `proto/*.h`, `SDI_*.h`, Warp3D/CyberGraphX/MUI extras, and `amigaos68k/*.h` OS extension headers |
| `NDK:Include_I/` | MC68060 assembly includes and regenerated `lvo/*_lib.i` equates |
| `NDK:Autodocs/` | Text & AmigaGuide (`AG/`) Autodocs from NDK 3.2R4 |
| `NDK:FD/`, `NDK:SFD/` | Library Function Descriptor & SFD tables (89 SFDs) |
| `NDK:Lib/` | `crt0_amiga.o`, `libamiga.a`, `libamiga_elf.a`, `amiga_hunk.ld`, `flexcat/` |
| `NDK:Tools/` | `ndk-gcc`, `elf2hunk`, `FlexCat` |
| `NDK:FlexCat/` | All 35 `.sd` source description templates from `AmigaSDK-gcc` |
| `NDK:Docs/` | Developer guides (`.md` + `.guide`), `INDEX.guide`, and `DevKits/` (Warp3D, Installer, NSDPatch, NDK 3.9 tutorials) |
| `NDK:Examples/AmigaOS68k/` | 13 ready-to-compile Hunk, DataTypes, FlexCat, Intuition, POSIX-hybrid, RTG/Picasso96, AHI audio, USB-MIDI/CAMD, Scanner, WB surface, MUI showcase, external `.mcc`, and ReAction demos |

## Quick Start

```sh
# Build a classic AmigaDOS Hunk executable
ndk-gcc -o RAM:hello NDK:Examples/AmigaOS68k/01_hello_hunk.c
RAM:hello world

# Build a hybrid POSIX/glibc + AmigaOS LVO ELF32 executable
ndk-gcc --posix -o RAM:hybrid NDK:Examples/AmigaOS68k/05_posix_amiga_hybrid.c
RAM:hybrid

# Build & run RTG/Picasso96, AHI v6.6 audio, USB-MIDI/CAMD, and Scanner demos
ndk-gcc -o RAM:rtg_demo NDK:Examples/AmigaOS68k/06_rtg_picasso96_demo.c
ndk-gcc -o RAM:ahi_demo NDK:Examples/AmigaOS68k/07_ahi_audio_demo.c
ndk-gcc -o RAM:midi_demo NDK:Examples/AmigaOS68k/08_midi_camd_demo.c
ndk-gcc -o RAM:scan_demo NDK:Examples/AmigaOS68k/09_scanner_demo.c
RAM:rtg_demo
RAM:ahi_demo
RAM:midi_demo
RAM:scan_demo

# Compile a localization catalog with FlexCat
FlexCat demo.cd demo_de.ct CATALOG=Catalogs/deutsch/demo.catalog \
        demo_strings.h=NDK:FlexCat/C_h.sd demo_strings.c=NDK:FlexCat/C_c.sd

# Build & run POSIX-hybrid Workbench ARGB surface & DownloadsPrefs demo
ndk-gcc --posix -o RAM:wb_surface NDK:Examples/AmigaOS68k/10_wb_surface_demo.c
RAM:wb_surface

# MUI 3.8 / MUI 5 showcase, external custom class, Prefs & PSI
ndk-gcc -o MUI:Libs/mui/DemoGauge.mcc NDK:Examples/AmigaOS68k/12_mui_external_mcc.c
ndk-gcc -o RAM:MUIShowcase NDK:Examples/AmigaOS68k/11_mui_showcase.c
RAM:MUIShowcase --selftest
MUIPrefs
PSI

# Extended PC High-Memory (>4 GiB), 2032 MiB bank switching & RAD: RAM drives
HIGHMEM INFO
HIGHMEM SELFTEST 4
HIGHMEM BANK 2
HIGHMEM FAST 128
RAD SIZE=3072 NAME=BigRAM
MemPrefs
REMRAD RAD

# Google Drive System Disk (see docs/GDRIVE_CONNECTOR.md)
MountGDrive
GDrivePrefs
Dir GDRIVE:

# Borland Pascal 7.0 with Objects / Free Pascal & IDE (see docs/PASCAL_GUIDE.md)
bpc -Tamiga /usr/share/bp7/examples/hello_bp7.pas -o /tmp/hello_bp7
/tmp/hello_bp7
fpc -Tposix /usr/share/bp7/examples/fpc_modern.pas -o /tmp/fpc_modern
/tmp/fpc_modern
bp /usr/share/bp7/examples/hello_bp7.pas

# Launch AmigaWeb 1.5 browser (icon toolbar, menus, favourites, downloads list, save/print op 26, search engines, strict-TLS ca-fast.crt)
AmigaWeb --url https://example.com/
AmigaWeb --search-engine google --search "amiga 68060"
AmigaWeb --save-page --open-downloads --url SYS:Samples/welcome_web.html
AmigaWeb --print-page --url SYS:Samples/welcome_web.html
AmigaWeb --http2 --full-ca --url https://example.com/
AmigaWeb --low-mem --mem-stats --perf-stats --devtools-memory --url about:memory
AmigaWeb --url about:plugins
AmigaWeb --url RAD:.aw_cache
AmigaWeb --js-engine mujs --no-spawn --url SYS:Samples/Web/sample.sqlite
AmigaWebIRC --no-tls irc://127.0.0.1:6667/#amiga
AmiJS -e "print(21*2)"
qjs -e "console.log(6*7)"
lua -e "print(2^10)"

# Disk/RAM-loaded Hunk modules off ROM (SYS:Modules/, LIBS:, PROGDIR:)
LoadModule LIST
LoadModule AUTO
LoadModule SYS:Modules/mycustom.library

# Verify unmodified real 68k Aminet apps natively in QEMU (stages into /tmp/aminet_disk.img)
python3 scripts/test_aminet_apps_qemu.sh
python3 scripts/test_aminet_apps_qemu.sh --only intuicalc

# Klatt 3-formant speech synthesizer (narrator.device v37.7 @ 16 kHz S16LE) & interactive ReAction demo
DEVS                                      # lists narrator.device v37.7
Say "Amiga Workbench 3.2 ready"           # speaks via Intel HDA DMA @ 16 kHz
Say                                       # opens GUI with Pitch/Speed/Male-Female/ARPAbet readout
WBRun SYS:Tools/ReActionDemo              # stays open interactively (Close / Esc / Ctrl-C to exit)
SYS:Tools/ReActionDemo --selftest --hold 3

# Audit 100% NDK 3.2R4 public LVO coverage, neg_sz tables, and register ABI signatures
python3 scripts/audit_ndk32_lvos.py --fd-dir /path/to/NDK3.2R4/FD
python3 scripts/test_amiga_libs_qemu.sh   # runs live m68k Hunk LVO checks (incl. OS 3.2 blocks 12a..12h)

# Audit AmigaOS 3.1/3.2 Workbench disk contents (drawers, .info, 10/10 fonts, 39/39 ReAction, 60 CTLG catalogs, Help, Presets)
python3 scripts/audit_wb_disk.py

# New standard Workbench utilities, commodity & CLI commands
Help Copy                                 # per-command help from SYS:Locale/Help/english/Copy.help
Help DiskDoctor                           # help for DiskDoctor
DiskDoctor DH0: CHECK                     # CLI volume & .info check (or omit args for GUI window)
FastMemFirst                              # prioritize Fast/HighMem RAM & print Exec/POSIX free memory
CRC32 S:Startup-Sequence                  # IEEE 802.3 CRC-32 checksum
HDBackup                                  # launch HDBackup GUI (Tar cf / Tar tf)
DiskImage                                 # launch DiskImage GUI (MountImage / Unmount / DAControl INFO)
IHelp                                     # launch IHelp hotkey reference commodity (Ctrl+Alt+H)

# Audit AmigaDOS 3.1/3.2 commands, templates, script structures & S: scripts
python3 scripts/audit_amigados.py
python3 scripts/test_amigados_qemu.sh

# New AmigaDOS 3.1/3.2 commands & script features
MakePath RAM:mp/a/b/c                     # recursive directory creation
Touch RAM:mp/a/b/c/empty.txt              # create empty file / touch timestamp
MD5Sum RAM:a.txt                          # RFC 1321 MD5 checksum
Compare RAM:a.txt RAM:b.txt               # byte/line diff (RC=0 equal, RC=5 differ)
Status COMMAND Shell                      # ReadArgs process/command query
History                                   # 32-slot command history (!! / !<n>)
SetEcho ON                                # trace Execute script lines (SetEcho OFF to stop)
Cls                                       # clear console
Copy ?                                    # ReadArgs template help (85 templates; incl. If ?)
Echo "P=$Prompt F=$FailAt"                # quote $Prompt because it contains '>'
SPat Echo RAM:mp/a/b/c/#?                 # +s S: script auto-execution
DPat Echo RAM:mp/a/#?
PCD RAM:mp/a/b                            # toggles previous CD via ENV:OLDCD

# Audit standard AmigaOS 3.1/3.2 Exec devices (23), NSD/NSD64/TD64/ETD, ABI offsets & 11 DOS handlers
python3 scripts/audit_devices_handlers.py
python3 scripts/test_devices_handlers_qemu.sh

# Device, Mount, DAControl & handler redirection examples
DEVS                                      # lists all 23 Exec devices & 10 resources
Mount                                     # mounts DEVS:DOSDrivers/#?
Mount RAD: FROM DEVS:MountList            # parses #-delimited MountList with /* */ & ; comments
Assign DEVICES                            # lists 11 handlers + mounted DOSDrivers
DAControl INFO                            # reports DA0..DA3 (trackfile.device v2.4) & physical disks
Echo >NULL: discarded                     # routes non-FS redirection through dos_Open/Write/Close
Echo >SPEAK: hi                           # prints "[SPEAK:] HH IH" and speaks via narrator.device
```
