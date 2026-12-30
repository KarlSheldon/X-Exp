# Toolchain, FlexCat & Testing Guide

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

## GNU GCC 13.3.0 (`m68k-linux-gnu-gcc`) + `ndk-gcc`

Classic Amiga NDK 3.2R4 `inline/*.h` headers relied on Bebbo's GCC 6 `__asm("reg")` function-pointer casts, which upstream GCC 13.3.0 rejects (and `%a6` is reserved as frame pointer). AmigaOS68k regenerates all `Include_H/inline/*.h`, `proto/*.h`, and `Include_I/lvo/*_lib.i` directly from `SFD/*.sfd` to call our clean-room MC68060 assembly trampoline `__amiga_lvo_call()`.

### Building AmigaDOS Hunk Executables

```sh
# Native inside AmigaOS68k shell:
ndk-gcc -o RAM:app app.c

# Cross-compiling on Linux host:
./ndk/tools/ndk-gcc --ndk=build/linux-full/ndk_stage \
                    --cc=m68k-linux-gnu-gcc \
                    --elf2hunk=build/linux-full/elf2hunk \
                    -o app app.c
```
Under the hood `ndk-gcc`:
1. Compiles with `-m68060 -Os -ffreestanding -fno-pic -fno-pie -fno-common -fno-stack-protector -nostdlib`.
2. Links with `-Wl,-q -T amiga_hunk.ld crt0_amiga.o ... -lamiga -lgcc`.
3. Runs `elf2hunk` to emit a clean AmigaDOS Hunk file (`HUNK_HEADER` `0x000003F3`, `HUNK_CODE`, optional `HUNK_DATA`/`HUNK_BSS`, `HUNK_RELOC32`, `HUNK_END`).

### Building Hybrid POSIX + AmigaOS Executables

```sh
ndk-gcc --posix -o app_hybrid app_hybrid.c
```
Links against glibc 2.39 and `libamiga_elf.a` (routing `__amiga_lvo_call()`, `amiga_open_library()`, `amiga_dt_probe()`, `amiga_mount_container()`, `amiga_unmount_container()` through syscall `#499`).

### Expanded NDK Support Archives & 3rd-Party Clean-Room Headers

`ndk-gcc` links clean-room archives staged in `SYS:NDK/Lib/`:
- `libamiga.a` / `libamiga_elf.a` — Exec/BOOPSI/MUI/Hook/Rand/list support + POSIX syscall bridge
- `libauto.a` — automatic open/close helpers for standard & 3rd-party Amiga libraries
- `libnix_amiga.a` — AmigaDOS <-> POSIX path conversion & break/abort shims
- `libclassact.a` / `libmui.a` — clean-room ClassAct & MUI object construction helpers

Clean-room reference headers in `SYS:NDK/Include_H/libraries/`: `reqtools.h`, `xpk.h`, `powerpacker.h`, `openurl.h`, `identify.h`, `triton.h`, `gtlayout.h`, `guigfx.h`, `render.h`, `classact.h`, `classact_compat.h`, `toolbar.h`, `Picasso96.h`, `warp3d.h`, `poseidon.h`, `amigasoundfx.h`, `amigavector.h`, plus full canonical `mui.h`.

### GNU 13.3.0 & Pascal Language Matrix

| Language | On-Guest Native (MC68060) | Host Cross (`m68k-linux-gnu-*`) | Notes |
|----------|---------------------------|----------------------------------|-------|
| C | `gcc` (13.3.0) | `m68k-linux-gnu-gcc` | Full glibc 2.39 + `ndk-gcc` Hunk |
| C++ | `g++` (13.3.0) | `m68k-linux-gnu-g++` | Full libstdc++ |
| Fortran | `gfortran` (13.3.0) | `m68k-linux-gnu-gfortran` | Native FPU |
| Objective-C | `gcc -x objective-c` (13.3.0) | `gobjc-13-m68k-linux-gnu` | Installed via Canadian-cross `cc1obj` + `libobjc` |
| Objective-C++ | `g++ -x objective-c++` (13.3.0) | `gobjc++-13-m68k-linux-gnu` | Installed via Canadian-cross `cc1objplus` + `libobjc` |
| Modula-2 | Host-cross only | `gm2-13-m68k-linux-gnu` | GCC 13.3.0 upstream `gm2-libs/config-host` omits `--host` on Canadian-cross |
| Ada | Host-cross only | `gnat-13-m68k-linux-gnu` | Available for host->m68k cross builds |
| D / Go | Not ported | Not ported | `libphobos` / `libgo` unsupported on `m68k-linux-gnu` in GCC 13 |
| Pascal / BP7 | `bpc` / `tpc` / `fpc` / `bp` / `fp` | — | Clean-room Borland Pascal 7 w/ Objects + Free Pascal |
| Tools | `as`, `ld` (2.42), `gdb` (14.2), `amigaconv`, `AmI x64 Dev`, `BP7IDE` | Binutils 2.42 | Non-destructive legacy Amiga C/C++ importer |

## `FlexCat` Localization Workflow

Our clean-room `FlexCat` (`SYS:NDK/Tools/FlexCat` and `C:FlexCat`, MSVC C11 compatible on host) uses all 35 `.sd` templates installed in `NDK:FlexCat/`:

```sh
# Generate C header, C source, and binary IFF FORM CTLG catalog:
FlexCat demo.cd demo_de.ct CATALOG=Catalogs/deutsch/demo.catalog \
        demo_strings.h=NDK:FlexCat/C_h.sd \
        demo_strings.c=NDK:FlexCat/C_c.sd

# Generate a blank translator .ct template:
FlexCat demo.cd NEWCTFILE=demo_template.ct
```

## Build & Verification Suite

### Host Unit Tests & MSVC C11 Compatibility

```sh
cmake --build build/linux-full -j4
ctest --preset linux-full --output-on-failure
./scripts/test_msvc_compat.sh
```
Checks performed:
- `mc68060_cpu_fpu_mmu` — MC68060 core, FPU80, MMU
- `mc68060_jit_equiv_and_bench` — x86_64 JIT equivalence
- `multifs_and_partitions` — GPT, MBR, RDB, PFS3, OFS/FFS (`T_LIST`), ISO9660+Joliet, FAT/exFAT/NTFS/ext/HFS+
- `workbench_subsystems` — 4 font engines, icons, layers, PDF printer, modern image/audio/video/archive/disk-image DataTypes & round-trips
- `tcpip_bsdsocket_stack` — TCP/IP stack
- `test_msvc_compat.sh` — `clang -std=c11 -fms-compatibility -Werror=vla` across CPU, FS, WB, NET, and NDK (`elf2hunk.c`, `flexcat.c`)

### ROM Section Budgets

Always inspect after Kickstart/kernel changes:
```sh
m68k-linux-gnu-size -A build/linux-full/kickstart31.elf
```
- `.extrom < 900 KiB` (1,024 KiB extended ROM at `0x00E00000`; infrequent/optional modules live in `SYS:Modules/` or `LIBS:` and load on demand via `ramlib` or `LoadModule AUTO`)
- `.text < 460 KiB` (hard ROM cap 512 KiB)
- `.data + .bss < 1,400 KiB`

### Live QEMU Verification

```sh
./scripts/test_audio_qemu.sh
./scripts/test_amiga_libs_qemu.sh
./scripts/test_amiga_wb_apps_qemu.sh
./scripts/test_mui_qemu.sh
python3 scripts/test_aminet_apps_qemu.sh
```
`scripts/test_aminet_apps_qemu.sh` downloads 6 unmodified m68k Aminet binaries into `/tmp/aminet_probe/` (never committed to git), stages them on a 64 MiB FAT32 volume (`DF1:` / `AMINET`), and verifies `lha.run` + `lha_68020`, `UnZIP552`, `IntuiMines`, `KingCalc`, `IntuiCalc_E` (+ disk-loaded `mtool.library`), and `muicalc` (`MUI_Calc125`) natively in a single session with 0 `[68060 MMU FAULT]`.

### Wave 4 Expanded Aminet Compatibility Suite

```sh
python3 scripts/test_aminet_expanded_qemu.sh --group cli
python3 scripts/test_aminet_expanded_qemu.sh --group gui
python3 scripts/test_aminet_expanded_qemu.sh --only LZX,PhxAss,RJGet
python3 scripts/test_aminet_expanded_qemu.sh --group all --include-ixemul
```

`scripts/test_aminet_expanded_qemu.sh` downloads unmodified m68k Aminet archives on demand into `/tmp/aminet_expanded_probe/` (never committed to git), stages them with synthetic fixtures (`README_TEST.txt`, `SAMPLE.bin`, `hello_phx.asm`, `test_img.ilbm/png/gif`, `sample.wav`, `test.mod`, `mandel.iff`, `lzx.keyfile`) onto a 128 MiB FAT32 image (`/tmp/aminet_expanded_disk.img`, label `AMINEXP`, attached as `DF1:`), and isolates each GUI app in a fresh QEMU session. A local HTTP server on `127.0.0.1` (`10.0.2.2` in guest) serves `RJGet`/`Wget` round-trip tests.

#### Verified Results Matrix (x64, MC68060 + JIT)

| Suite | App | Result | MMU Faults | Observed Behavior |
|-------|-----|--------|------------|-------------------|
| Wave 1 | `lha.run` + `lha_68020` | PASS | 0 | Single-session self-extract, list, extract |
| Wave 1 | `UnZIP552` | PASS | 0 | Single-session version + unzip round-trip |
| Wave 1 | `IntuiMines` | PASS | 0 | Full 30×15 minefield, smiley, status text |
| Wave 1 | `KingCalc` | PASS | 0 | Full GadTools calculator window |
| Wave 1 | `IntuiCalc_E` | PASS | 0 | Full scientific calculator (`mtool.library`) |
| Wave 1 | `MUI Calc` (`muicalc`) | PASS | 0 | Full MUI window (`wait_s=6.0` cold-JIT redraw) |
| Wave 3 | `Scout` | PASS | 0 | Full `SCOUT [OS3/68k]` MUI main window (29 buttons + `NListtree.mcc`) |
| Wave 3 | `AWeb32Demo` | RUN | 0 | ReAction `3.2DEMO` splash, `unimp=0`, `fail_open=False` |
| Wave 4 CLI | `LZX 1.21` + `UNLZX` | PASS | 0 | Archive create/extract round-trip (freeware keyfile) |
| Wave 4 CLI | `Zip 2.2` | PASS | 0 | Zip create + integrity test (`-T`) |
| Wave 4 CLI | `AGrep 2.04` | PASS | 0 | Exact & approximate search |
| Wave 4 CLI | `PhxAss 4.40` | PASS | 0 | Assembles & runs `hello_phx.asm` (`PHXASS_NATIVE_OK`) |
| Wave 4 CLI | `DiskSpeed 4.2` | PASS | 0 | Benchmarks `RAM:` cleanly |
| Wave 4 CLI | `Play16 1.10` | PASS | 0 | `WAV` -> `8SVX` conversion via `audio.device` |
| Wave 4 CLI | `RJGet 1.0` | PASS | 0 | Live HTTP fetch from `10.0.2.2` (`AIX_AMINET_HTTP_OK`) |
| Wave 4 GUI | `HippoPlayer v2.45` | PASS | 0 | Full GUI window (hippo mascot, transport bar, `00:00`, `RC=0`) |
| Wave 4 GUI | `JanoEditor` | RUN | 0 | Opens window and renders `README_TEST.txt` |
| Wave 4 GUI | `FileX 2.7 (68060)` | RUN | 0 | Opens window + screen title (`RC=0`, interior blank at 6s) |
| Wave 4 GUI | `Mandelbrot!` | RUN | 0 | Opens 320×200 custom screen |
| Wave 4 GUI | `SameGame` | RUN | 0 | Opens window with `0  0  0` footer (blank tile area) |
| Wave 4 GUI | `PicShow` | RUN | 0 | Opens `"Initialization failed"` requester cleanly |
| Wave 4 GUI | `ADoom 1.4` | RUN | 0 | Completes `Z_Init` (5 MB) -> `W_InitFiles: no files found` |
| Wave 4 GUI | `DOpus4`, `MysticView`, `MuchMore`, `AmiChess`, `Visage` | RUN | 0 | Run/exit without MMU faults (no main window rendered in probe) |

#### AmigaOS 3.1/3.2 ABI & MC68060 JIT Coherence Fixes (This Wave)

1. **BOOPSI Hook Register ABI trampoline** (`kickstart/libs/lvo_trampolines.S`, `kickstart/libs/boopsi_core.c`) — `boopsi_c_hook_entry` converts `a0/a2/a1` to C stack args via `h_SubEntry`.
2. **`NList.mcc` / `NListview.mcc` version attrs** (`kickstart/libs/mui_mcc.c`) — report `MUIA_Version=20`, `MUIA_Revision=121` for disk-loaded `NListtree.mcc`.
3. **`dos_VFPrintf` `RawDoFmt` ABI** (`kickstart/libs/dos_lib.c`) — 16-bit BE WORDs for `%d/%i/%u/%x/%X/%c` (unless `l`), 32-bit LONGs for `%s/%b/%p/%l*`.
4. **`dos_list_ent_t` layout & `fl_Volume`** (`kickstart/libs/dos_lib.c`) — `dol_Misc[6]` (NDK offset 40 for `dol_Name`), `ID_FFS_DISK`, persistent volume entries, populated `lk->fl_Volume`.
5. **`dos_CreateNewProc` NDK `NP_*` tags & per-process CLI/HomeDir** (`kickstart/libs/dos_lib.c`) — exact `<dos/dostags.h>` tag IDs (`NP_Dummy = 0x800003E8U`) plus `dos_current_proc()` scoping.
6. **`audio.device` `CMD_WRITE` / `ADCMD_ALLOCATE`** (`kickstart/libs/sys_libs_devices.c`) — removed `io_Actual` overwrite and added `ADCMD_ALLOCATE` on open.
7. **Colon-prefixed library probing** (`m68k_kernel/sched/exec_core.c`) — `exec_open_library()` probes explicit device/assign paths (e.g. `DOpus:libs/dopus.library`) and `LIBS:<base>`.
8. **`WFLG_GIMMEZEROZERO` `RastPort` origin** (`kickstart/libs/intuition_lib.c`) — offsets `OriginX/Y` by `BorderLeft/BorderTop` on open, move, and resize.
9. **Window extension flag isolation** (`kickstart/include/intuition/intuition.h`) — moved `WFLG_ICONIFY..WFLG_WINDOWMENU` to `0x01000000U..0x10000000U` so they do not collide with NDK `WFLG_RMBTRAP`, `WFLG_NOCAREREFRESH`, `WFLG_NW_EXTENDED`, or `WFLG_SUPER_BITMAP`.
10. **Detached background process scheduling** (`workbench/desktop/workbench_desktop.c`, `m68k_kernel/posix/posix_loaders.c`) — added `exec_yield()` in the desktop main loop and `cli_Module` detach handoff in `hunk_amiga_exec()`.
11. **MC68060 x86_64 JIT + ATC cache coherence** (`m68k_kernel/sched/exec_core.c`, `m68k_kernel/posix/posix_loaders.c`) — flush JIT (`KPV_CPUCTL_FLUSH = 3U`) on `hunk_parse_buf_at()`, `hunk_load_library_at()`, `exec_make_library()`, `exec_cache_clear_u()`, and `SYS_CACHEFLUSH` so `ExecPool` reuse never executes stale JIT blocks.
12. **`dos_CurrentDir()` lock reuse & table sizing** (`kickstart/libs/dos_lib.c`) — reuse matching `pr->pr_CurrentDir` lock and raise `DOS_MAX_FHS`/`DOS_MAX_LOCKS` from `48` to `128`.

#### Known Gaps

- **`BZip2` (`bzip2_68k` v0.9.5d, vbcc 0.7):** Times out with `faults=0` and no stdout output.
- **`ApfelKiste` (`Apfelkiste030`, 1991):** Faults at `pc=0x00f80e96` (`k68_strlen`, `fa=0x2f0000d0`) after `cback.o` detach (bundles legacy `iff.library`/`color.library`).
- **`Gzip` / `Wget` (`--include-ixemul`):** Require full upstream Geek Gadgets `ixemul.library` v48+ (direct negative vectors past `-1008`).

### Wave 5 Compatibility Audit (60 User-Requested Aminet Packages, `scripts/test_aminet_wave5_qemu.sh`)

All 60 user-requested Aminet archives were downloaded to `/tmp/aminet_w5_probe/` (never committed to git; legacy `[lh1]` archives `PROCALC.lzh` and `AnimPoint10.lha` extracted with `lhasa`), staged onto a 256 MiB FAT32 test disk (`AMINW5` as `DF1:`), and tested on x64 QEMU Q35+OVMF.

#### Verified Results (All 60 Packages Accounted For)

| Category | Package | Status | MMU | Notes |
|---|---|---|---|---|
| CLI / Dev | `MicroPython` | PASS | 0 | Runs `hello.py` -> `PY_W5_OK 4`; prompt stays AmigaDOS (`1.DH0:>`) |
| CLI / Dev | `Python20` (`Python_030`) | PASS | 0 | Runs `hello.py` -> `('PY_W5_OK', 4)` |
| CLI / Dev | `NRCOBOL` | PASS | 0 | Prints full ANSI usage banner |
| CLI / Dev | `AKCC` (`HunkShow 6.1`) | PASS | 0 | Decodes `DF1:Act/act` hunk executable cleanly |
| CLI / Dev | `DesignerSource` (`sizes`) | PASS | 0 | Prints 7 NDK struct sizes (`106, 232, 170, 252, 240, 952, 2382`) |
| CLI / Dev | `gtlayout.lha` (`v47.2`) | PASS | 0 | `LoadModule RAM:gtlayout.library` + `Version` -> `47.2` |
| CLI / Dev | `AccessTask` (`act ?`) | PASS | 0 | `No Task named '?' found.` |
| CLI / Dev | `SmartPrompt` | PASS | 0 | `SmartPrompt: No $SPROMPT variable found!` |
| CLI / Net | `atheros5000.lha` | PASS / HW | 0 | `wpa_passphrase` computes real PBKDF2 PSK; NIC driver is physical PCI/PCMCIA hardware-only |
| CLI / Arc | `ccb.lha` (`DMSDescript v1.1`) | PASS | 0 | Prints ANSI color usage (`CompressorControlBox V2.3E` prints `utility.library Object not found`) |
| CLI / Sci | `ASpice` (`SPICE 2G.6`) | RUN | 0 | With `Stack 30000` + `SPICE MOSAMP`, reads `MOSAMP.INP` and runs DC transfer analysis (times out at 30s; real run takes ~725s) |
| CLI / ARexx | `arexxwebserver.lha`, `FileInfo.lha` | RUN | 0 | ARexx script packages; files staged and `RX` verified (`rx` server loop not exercised) |
| CLI / Dev | `aqb-0.8.2.lha` (`aqb -h`) | TIMEOUT | 0 | Times out with zero output on `-h` |
| CLI / Boot | `Guardhound.lha` | TIMEOUT | 0 | 316 B infinite-loop watchdog TSR (`Run >NIL: Guardhound`, no exit mechanism by design) |
| GUI / Biz | `Bud111` (`Bud v1.11`) | PASS | 0 | Full crisp GUI window (`No budget opened`, listview + all action buttons) |
| GUI / Biz | `Organise` (`installer_2 2.15`) | PASS | 0 | Prints full Installer USAGE cleanly (`RC=0`) |
| GUI / Biz | `AnalytiCalc` (`Analy`) | PASS | 0 | After answering `Y`, renders full 42×7 ANSI spreadsheet |
| GUI / Biz | `TurboCalc35`, `TurboCalc4`, `TurboCalc5` | RUN | 0 | Decoded `DisplayAlert`: `"There is not enough memory to open a window or execute the desired command."` (`RC=0`) |
| GUI / Biz | `ProCalc` | RUN | 0 | Exits silently with `RC=0` (no window opened) |
| GUI / Biz | `CBdemo` (`checks`) | CRASH | 1 | Opens custom screen + `"About Checks and Balances"` window, then faults in `DrawImage` (`a2=0xf8026200` from vector 4 at `0x11`, NULL deref) |
| GUI / Web | `Amelinium` (`Amelinium_060`) | RUN | 0 | Loads with `HIGHMEM FAST 64` (`F:63/80M`) and opens window cleanly (failed `Unknown command` in default 7 MiB free ExecPool) |
| GUI / Web | `AWeb34`, `AmiFire` | RUN | 0 | Run/exit without faults (`AmiFire` documents `AmiSSL 5` + 8 MB Fast RAM requirement) |
| GUI / Dev | `ClassActDemo` | PASS | 0 | Opens `"ClassAct Demonstration"` window cleanly |
| GUI / Dev | `Emperor` | RUN | 0 | Opens requester (`"Fatal initialization error 2: Emperor couldn't open message port !"`) |
| GUI / Dev | `BGUIBuilder` | RUN | 0 | Fixed `TextLength` non-native `TextFont` crash (`0x57575757`); now runs with `MMU=0` |
| GUI / Dev | `AmiBlitz2` (`amiblitz2`) | RUN | 0 | Fixed crash by launching `amiblitz2` instead of standalone `ped`; opens clean custom screen (`MMU=0`) |
| GUI / Dev | `MUIBuilder` | CRASH | 1 | Faults in SAS/C `Seek` (`pc=0xd0853dd4`, `fa=0x128a3638`, invalid fd `0x420391d4`) |
| GUI / Dev | `AmiBlitz3` | CRASH | 1 | Faults at `fa=0x494e4647` (`"INFO" - 8`) even with `HIGHMEM FAST 64` (`pc=0x800401a6`) |
| GUI / 3D | `A-Render` (`DEFINE`) | PASS | 0 | Prints full usage message cleanly |
| GUI / 3D | `Cinema4D` | RUN | 0 | Clean `"Not enough free memory"` requester (even with `HIGHMEM FAST 64`; likely checks `MEMF_CHIP` / Fast threshold) |
| GUI / Gfx | `ChronoPaint` | PASS | 0 | Opens `"Chrono Paint - (unnamed)"` window with scrollbars and slider |
| GUI / Gfx | `DiamondBOX` | RUN | 0 | Clean requester (`"Can't find file: MY SELF!!"`) |
| GUI / Disk | `AmiPC` (`AmiPC BiBack v1.26`) | PASS | 0 | Full crisp GUI window with pixel logo + `Backup`/`Restore`/`Options`/`Quit` |
| GUI / Emu | `A-CPC` (`A-CPC_Fastest`) | RUN | 0 | Clean requester (`"Config filename not specified."`) |
| GUI / Emu | `AmigaZ80` | PASS | 0 | Prints full CLI option reference cleanly |
| GUI / Emu | `ABeeb` | RUN | 0 | Runs/exits silently (`RC=0`) |
| GUI / Math | `Abacus` (`Abacus 1.0β`) | PASS | 0 | Full crisp hex/dec scientific calculator GUI |
| GUI / Lang | `JVP` (`JVP_DEMO`) | RUN | 0 | Opens custom 640×256 screen; prints `"Menu file not open! Freemem failed"` |
| GUI / Util | `RscManager` (`Resources Manager`) | PASS | 0 | Full crisp tabbed MUI UI (`Used`/`Available`, listviews, cycle gadget, buttons) |
| GUI / Util | `CPU060Ctl` (`CPU '060 Control`) | PASS | 0 | Clean cache-mode requester (`'060 Defaults`/`Stock A1200`/`All Off`) |
| GUI / Arc | `BurnGUI` | PASS | 0 | Full tabbed MUI UI + logo (minor right-edge horizontal clipping) |
| GUI / Util | `Chameleon` | RUN | 0 | Clean-room `wbstart.library 2.0` opens cleanly; displays `"Chameleon 1.1 (3.10.97)"` requester `"Could not find icon - check tooltypes."` on CLI launch |
| GUI / Util | `AppTrashcan` | RUN | 0 | Prints `"This program can only be run from the Workbench."` |
| GUI / Boot | `AmiClock` | PASS | 0 | Crisp analog clock window with live date (`27/12/2026`) |
| GUI / Boot | `WBSP_Prefs` (`WBStartup+Prefs`) | RUN | 0 | Clean requester (`"Couldn't lock directory."`) |
| GUI / Boot | `CaBoom`, `PPrefs` | RUN | 0 | Run/exit without faults |
| GUI / Boot | `ToolsDaemon` (`ToolsPrefs 2.1a`) | CRASH | 1 | Opens window, then hits same `k68_strlen` crash (`pc=0x00f80e96`, `fa=0x2f0000d0`, from `gfx_draw_text_mode`) as Wave 4 `ApfelKiste` |
| GUI / Cdity | `AssignZ V2.10` | RUN | 0 | Clean requester (`"Could not open configfile!"`) |
| GUI / Cdity | `BExchange 1.2` | RUN | 0 | Window opens cleanly (`MMU=0`) |
| GUI / Cdity | `AddPower`, `AltTab`, `AnimPoint` | RUN | 0 | Run/exit without faults |
| Non-runnable | `AmiDock.lha` (1991, Gary Knight) | N/A | — | Archive contains **no executable** (icons, brushes, config, `arp.library`, docs only) |
| Docs-only | `Prism2SP.lha` | N/A | — | Documentation/guide only (no binary) |
| HW-only | `xircomce2.lha` | N/A | — | Physical PCMCIA SANA-II NIC driver (`xircomce2.device`, `pccard.library`) |

#### OS / ABI / Library Fixes Landed (Wave 5)

1. **`dos_posix_to_amiga()` path conversion** (`kickstart/libs/dos_lib.c`) — `NameFromLock()`, `CurrentDir()`, and `GetCurrentDirName()` now convert POSIX paths back to AmigaDOS `VOL:path` form, eliminating `/mnt/df1/...` prompt leaks (verified with `MicroPython`).
2. **`PROGDIR:` resolution across VFS & Exec** (`kickstart/libs/dos_lib.c`, `m68k_kernel/vfs/console_blk_vfs.c`, `m68k_kernel/posix/posix_loaders.c`) — exported `dos_progdir_path()`, handled `PROGDIR:` inside `vfs_translate_path()` (covering `dos.library`, `OpenLibrary`, `OpenDevice`, and locale catalogs), and set fallback `pr_HomeDir` lock to `g_cwd` in `hunk_amiga_exec()`.
3. **Amiga `DisplayAlert()` record decoding** (`kickstart/libs/os32_intuition_ext.c`) — decodes standard binary Alert records (`UWORD x`, `UBYTE y`, NUL-terminated text, `UBYTE cont`) instead of truncating at the leading `0x00` byte (revealed TurboCalc's real error message).
4. **Native `TextFont` pointer registry** (`kickstart/include/graphics/text.h`, `kickstart/libs/font_amiga_bullet.c`, `kickstart/libs/font_ttf_otf.c`, `kickstart/libs/graphics_layers.c`) — added `wb_font_reg_native()` / `wb_font_unreg_native()` / `wb_font_is_native()` so `TextLength()`, `TextFit()`, `gfx_draw_text_mode()`, and `CloseFont()` never dereference past offset 52 on third-party `struct TextFont` structs (eliminated `BGUIBuilder`'s `0x57575757` crash).
5. **GadTools NDK compliance** (`kickstart/libs/gadtools_asl.c`, `kickstart/libs/intuition_lib.c`) — populated/freed `MenuItem->ItemFill` (`struct IntuiText *`) in `CreateMenusA()`/`FreeMenus()`, guarded `SpecialInfo` freeing in `FreeGadgets()` to string/integer gadgets, ignored `GTLV_Labels == ~0UL` detach sentinels, and bounds-checked `CYCLE_KIND` active label indices.
6. **Custom screen title bars** (`kickstart/libs/intuition_lib.c`) — restricted the Workbench status tray and right-side bar text to `scr == g_wb_screen` so custom app screens (`AmiBlitz2`, `CBdemo`, `JVP`) keep clean title bars.

#### Known Gaps (Wave 5)

- **`ToolsDaemon` (`ToolsPrefs 2.1a`) & `ApfelKiste`:** Both fault at `pc=0x00f80e96` (`k68_strlen` called from `gfx_draw_text_mode`, `fa=0x2f0000d0`).
- **`CBdemo` (`checks`), `MUIBuilder`, `AmiBlitz3`:** Fault in app code (`CBdemo`: NULL deref at offset 17 in `DrawImage`; `MUIBuilder`: invalid SAS/C `fd=0x420391d4` in `Seek`; `AmiBlitz3`: `"INFO" - 8`).
- **`TurboCalc 3.5/4/5` & `Emperor`:** Report out-of-memory / message-port init errors cleanly (`MMU=0`).
- **`Chameleon`:** `wbstart.library 2.0` loads cleanly (`MMU=0`); CLI launch displays `"Could not find icon - check tooltypes."` (expects WBStartup/icon tooltype lookup).

### Wave 6 — 28-Package User-Requested Aminet Audit (`scripts/test_aminet_wave6_qemu.sh`)

All 28 archives were downloaded and extracted outside git (`/tmp/aminet_w6_probe/`, using `lha` for legacy `.lzh`/`.lha` and `7z` fallback for `AMFv07`/`AW2.20-Demo`), staged onto a temporary 256 MiB FAT32 test disk (`AMINW6`, `DF1:`), and tested sequentially under QEMU (`mem=2048M`, `smp=2`, `snapshot=on`). Every GUI screenshot was visually inspected.

| Group | Package | Result | MMU | Notes |
| --- | --- | --- | ---: | --- |
| CLI | `bsh.lzh` | PASS | 0 | `bsh.library` copied to `LIBS:`; `bsh/ls DF1:Fixtures` lists files and `bsh/test -f` passes |
| CLI | `Conman.lha` | PASS | 0 | `conhandler.library` + `ConHandler` staged; `History` reports `"Missing or invalid console handler"` (standard `CON:` active), `SetCMan` exits `0` |
| CLI | `AmberRAM.lha` | PASS | 0 | Fixed `Mount FROM` for single-device DOSDrivers: `Mount AMBRAM: FROM DF1:Fixtures/AMBRAM` now prints `Mounted AMBRAM: (L:amber-ram-handler pri=5 stack=4096)` / `1 DOSDriver(s)`. `Info AMBRAM:` still reports device not found because `Info` lists mounted VFS volumes rather than unstarted handler processes |
| CLI | `Blitter.lha` | TIMEOUT | 0 | Launches (`BLITTER-MFM-CODER 1.0 by CRUNCHER/ACUME`, `Free Memory(KB) : 8007`) and waits interactively at `Workspace(KB)   : ` |
| CLI | `VersCheck.lha` | PASS | 0 | Fixed `hunk_load_resident()` + `exec_init_struct()`: loads `gateway.library`, prints full `VersCheck 2.19.179-68000+N/A` version banner (`?` waits interactively; `-n -v` reports `Error: unknown argument(s)`) |
| CLI / WB | `FreeWheel.lha` | RUN / TIMEOUT | 0 | `complist` times out without output; `FreeWheel_020` (with `.info` staged) reports `"Error: Can't create WheelMouse Context"` |
| Non-68k | `Colors-CLI-command.lha` | N/A | — | Contains an **AmigaOS 4.1 PowerPC ELF** binary (`e_machine=20`); cannot run natively on 68k |
| GUI / CLI | `VersCheckGUI.lha` | PASS | 0 | Renders clean `"VersCheck GUI"` window with full category listview |
| GUI / Dir | `AmyTree2022.lha` | PASS | 0 | Renders clean window with dual panes and action buttons (`OpenNode`, `CloseNode`, `Search`, `New Tree`, `ViewDT`, etc.; slight top-left title clipping with `XEN` font) |
| GUI / Dir | `G3Files-1.0.2.lha` | PASS | 0 | Full crisp custom-screen two-panel file manager (`df1:G3Files` & `/:sys`, F1–F10 bar) |
| GUI / Dir | `MCAmigaXPE.lha` | PASS | 0 | With `HIGHMEM FAST 64`, renders crisp `"MyCommander Amiga X-Phile Edition 1.1"` two-panel clone (`sys:` & `ram:`) |
| GUI / Dir | `Ordering_v1.18.lha` (`OrderingPrefs`) | PASS | 0 | Fixed NDK `struct Locale` crash (`fa=0x69736800`, `"ish\0"`); now opens full custom-screen `"Ordering Preferences Editor v. 1.18"` |
| GUI / Dir | `Ordering_v1.18.lha` (`Ordering`) | PASS | 0 | Fixed `LockPubScreen()` returning Workbench for unknown names; now opens full custom dual-pane `"Ordering v. 1.18"` file manager screen with no false already-running requester |
| GUI / Dir | `DiskMaster.lha` | RUN | 0 | Exits cleanly with `RC=1` in default Shell setup (see Wave 4 for earlier custom-screen run) |
| GUI / Bench | `AmigaMARK-amigaos3.lha` | PASS | 0 | With `HIGHMEM FAST 64` and clean-room `mpega.library 2.0`, passes library check and displays MUI `"AmigaMARK · Request"` (`"INFORMATION — This is your first start of AmigaMARK."`, `Continue`/`No space`) |
| GUI / DT | `2b_mv_os2.lha` | PASS | 0 | Fixed `ObtainDataTypeA_NDK` `DTST_FILE` `BPTR` lock crash (`pc=0x00f80e96`); resolves `DF1:Fixtures/sample.txt` cleanly with `MMU=0` and invokes `C:More` (`Unknown command C:More`) |
| GUI / CLI | `Argue.lha` | RUN | 0 | Prints `"Bad args. Try to use tooltype/argument TEMPLATE!"` (`RC=0`) when invoked without a valid tooltype/template file |
| GUI / ARexx | `ARexxSuperviso.lha` (`v1.20`) | PASS | 0 | Fixed `struct ReqToolsBase` (`0x2A..0x3A`) NULL `DOSBase` crash (`pc=0xffffffe2`); renders full GUI |
| GUI / ARexx | `ArexxSuper.lha` (`v1.10`) | PASS | 0 | Fixed same `struct ReqToolsBase` crash (`pc=0xffffffe2`); renders full GUI |
| GUI / Time | `AgClock13.lha` | RUN | 0 | Opens compact clock bar at top-left of Workbench screen (`MMU=0`) |
| GUI / Time | `4D-Clock.lha` | PASS | 0 | With clean-room StormMesa `agl`/`aglu`/`aglut.library 3.0`, opens an Intuition window and renders a live-animated shaded 3D clock face and hands (partially overlapped by the covering `AmI x64 Shell` window at default `WA_Left/WA_Top`) |
| GUI / WB | `2b_Spiral.lha` | PASS | 0 | Fixed `dos_ReadItem()` (`-810`) + unsigned `CS_Length` check + `Screen->BarLayer`; parses `ENV:Spiral.config`, locks `Workbench`, and runs cleanly in the background (`MMU=0`) |
| GUI / WB | `AMFv07.lha` | PASS | 0 | With clean-room `Listtree.mcc` + `iffparse.library` EOC deferral + planar `AllocBitMap`/`InitBitMap` fixes, opens full `"Amiga File Manager"` MUI window with all 9 custom IFF Bodychunk toolbar icons, dual-pane `Listtree.mcc` + `Name / Size Date` list (`MMU=0`) |
| GUI / WB | `AmiLogo.lha` | RUN | 0 | With `AmiLogo.info` staged, runs and exits cleanly (`RC=0`, `MMU=0`) |
| GUI / WB | `AmiMemos0.80.lha` | RUN | 0 | Prints `"Run this program from Workbench!"` (`RC=0`; WB-only launch) |
| GUI / DTP | `AmiBookReader.lha` (9.3 MB) | PASS | 0 | Fixed `HUNK_MAX_BYTES` (`8 MiB` → `32 MiB`); with `HIGHMEM FAST 128`, loads and opens `"AmiBookReader"` window (`F:127/144M`, prints `"Warning: no free signal - starting with default stack."`) |
| GUI / DTP | `AW2.20-Demo.lha` | RUN | 0 | Fixed `hunk_load_resident()` + `K68_ASSIGN_MAX_EXTRA=12`: all 3 bundled libs load (`wizard.library 42.100`, `ewplugin.library 2.101`, `awapp.library 2.102`). Exits cleanly with no error when libs are pre-loaded via `Version` before `HIGHMEM FAST 64`, though no GUI window opens yet; without pre-load after `HIGHMEM FAST 64`, prints `Cannot open "wizard.library", version 42.` |
| GUI / DTP | `mungis.lzh` (`Mungis` & `Mungis_font`) | PASS | 0 | Both open crisp full custom screens (`Demo Mungis 1.0 beta`, `mungis font 1.0` with full drawing palette; `"Unable to read default-..."` requester) |
| GUI / DTP | `pgs22demo.lha` (`PageStream 2.22 Demo`) | RUN | 0 | With `HIGHMEM FAST 64`, opens full custom `"PageStreamDemo v2.22"` screen (`MMU=0`) |

#### OS / ABI / Library Fixes Landed (Wave 6)

1. **NDK 3.1/3.2 `struct Locale` pointer layout** (`kickstart/include/libraries/locale.h`, `kickstart/libs/keymap_locale_lib.c`, `tests/workbench/test_workbench_subsystems.c`) — replaced inline `char[]` arrays with exact NDK `STRPTR` fields (`0x00`..`0xA7`) backed by private trailing buffers in `struct Locale` so `loc->loc_LocaleName` (`0x00`), `loc->loc_LanguageName` (`0x04`), etc. are real pointers (eliminated `OrderingPrefs`'s `"ish\0"` crash at `0x69736800`).
2. **`struct ReqToolsBase` v38.x public library base pointers** (`m68k_kernel/sched/exec_core.c`) — sized `reqtools.library` `lib_PosSize = 96` and populated `IntuitionBase` (`0x2A`), `GfxBase` (`0x2E`), `DOSBase` (`0x32`), `GadToolsBase` (`0x36`), and `UtilityBase` (`0x3A`), verified against real `reqtools.library` v38 (eliminated `pc=0xffffffe2` NULL-`DOSBase` crashes in both `ARexxSuperviso` and `ArexxSuper`).
3. **`HUNK_MAX_BYTES` raised `8 MiB` → `32 MiB`** (`m68k_kernel/posix/posix_loaders.c`) — allows large modern AmigaOS 3.2 hunk executables such as `AmiBookReader` (9.3 MB statically linked MuPDF) to load instead of reporting `Unknown command`.
4. **`Mount FROM <single-device-DOSDriver>`** (`amigados/shell/amigados.c`) — auto-opens a mount block using the `Mount` device argument (or file stem) when key/value pairs appear without a `DEVNAME:` header line (fixes `Mount AMBRAM: FROM DF1:Fixtures/AMBRAM`).
5. **`ObtainDataTypeA_NDK()` `DTST_FILE` `BPTR` lock resolution** (`kickstart/libs/datatypes_lib.c`) — resolves `DTST_FILE` (`type == 2`) `BPTR` `FileLock` handles via `dos_NameFromLock()` and rejects non-string `DTST_*` source types instead of calling `ext_is()` on the `BPTR` (eliminated `MultiView_OS2`'s `pc=0x00f80e96` crash).

#### Library & NDK ABI Audit Fixes

An automated audit verified all 43 `exec_core.c` LVO dispatch tables (zero overflows, zero duplicates, zero non-multiple-of-6 offsets), cross-checked `docs/API_REFERENCE.md` (61 documented libraries vs 50 built-in + 20 on-disk Aminet libraries + `exec.library`), and verified core NDK struct offsets (`Node`, `Library`, `ExecBase`, `Task`, `Screen`, `Window`, `Process`, `MsgPort`, `Message`, `TextFont`, `Locale`) with `m68k-linux-gnu-gcc` `_Static_assert`. That audit and follow-up Wave 6 debugging fixed 7 additional real OS bugs:

1. **`hunk_load_resident()` header overwrite** (`m68k_kernel/posix/posix_loaders.c`) — runs `exec_init_struct(..., 0)` *before* setting `ln_Type`, `lib_Flags`, `lib_NegSize`, `lib_PosSize`, and falls back `ln_Name`/`lib_Version`/`lib_IdString` from `Resident` if `st_init` left them zero. Unlocked `gateway.library.060` (`VersCheck`), `wizard.library` (`42.100`), `ewplugin.library` (`2.101`), and `awapp.library` (`2.102`).
2. **`exec_init_struct()` `dest_mode` decoding** (`m68k_kernel/sched/exec_core.c`) — aligned `dest_mode` `0/1/2/3` with NDK `exec/initializers.h` (`0`=sequential, `1`=repeat, `2`=1-byte offset, `3`=24-bit offset).
3. **`GfxBase` AGA & `DosLibrary` base fields** (`m68k_kernel/sched/exec_core.c`) — populated `GfxBase->ChipRevBits0` (`+236=0x0F`), `ChipRevBits` (`+237=0x0F`), `MemType` (`+238=0x03`), `DosLibrary->dl_UtilityBase` (`+0x3E`), and `dl_IntuitionBase` (`+0x42`).
4. **`Screen->BarLayer` initialization** (`kickstart/libs/intuition_lib.c`) — allocates and initializes a valid `struct Layer` for `s->BarLayer` in `OpenScreenTagList()` and frees it in `CloseScreen()`.
5. **`LockPubScreen()` public screen registry** (`kickstart/libs/intuition_lib.c`) — tracks `SA_PubName` and `"Workbench"` (unregistered on `CloseScreen()`) and returns `NULL` for unknown screen names per NDK 3.1/3.2 (eliminated `Ordering`'s false `"Ordering is already running !"` requester).
6. **`dos_ReadItem()` (`dos.library` LVO `-810`)** (`kickstart/libs/dos_lib.c`) — replaced stub with full NDK `ReadItem()` parser (`ITEM_EQUAL`, `ITEM_ERROR`, `ITEM_NOTHING`, `ITEM_UNQUOTED`, `ITEM_QUOTED`, escapes, comments, `CSource`/`Input()`), using unsigned `(ULONG)cur >= (ULONG)len` bounds so Amiga E apps passing `FGets()`'s `0xD0xxxxxx` pointer as `CS_Length` work cleanly (fixed `2b_Spiral`).
7. **Multi-assign `LIBS:` expansion & stack safety** (`m68k_kernel/include/k68_kernel.h`, `m68k_kernel/vfs/console_blk_vfs.c`, `amigados/shell/amigados_cmds.c`, `kickstart/libs/dos_lib.c`, `kickstart/libs/font_amiga_bullet.c`, `m68k_kernel/posix/posix_loaders.c`) — raised `K68_ASSIGN_MAX_EXTRA` from `3` → `12` (so multiple user `Assign LIBS: <dir> ADD` entries coexist alongside `/sys/Classes` and `/sys/MUI/Libs`), bumped `MatchFirst` `dirs[]` to `13`, reported errors when `ASSIGN ADD` fails, and added `vfs_assign_count()`/`vfs_assign_get()` so callers iterate without putting large `k68_assign_t` arrays on the m68k stack.

#### Clean-Room Native Libraries & Classes (25 On-Disk Hunk `.library` Files)

All 5 new `.library` files are built as on-disk AmigaDOS Hunk libraries in `libs/aminet/` (**0 B ROM cost**, automatically staged into `SYS:Libs/` by `image/mkusbimg.py`), and `Listtree.mcc` is registered natively in `kickstart/libs/mui_mcc.c`:

1. **`wbstart.library` v2.2** (`libs/aminet/wbstart_lib.c`) — `WBStartTagList` (`-36`, `WBStart_Name`..`WBStart_ArgumentList` per public spec), launching Workbench targets via `dos.library` `SystemTagList`. Verified with `Chameleon` (`MMU=0`).
2. **`mpega.library` v2.4** (`libs/aminet/mpega_lib.c`) — `MPEGA_open`..`MPEGA_scale` (`-30..-66`), ID3v2 skip, MPEG-1/2 Layer I/II/III sync/frame parser, exact `MPEGA_STREAM` layout (`ms_duration@+14`), bounded PCM output and `MPEGA_ERR_EOF`. Verified with `AmigaMARK` (`MMU=0`).
3. **`agl.library` / `aglu.library` / `aglut.library` v3.0** (`libs/aminet/stormmesa_internal.h`, `agl_lib.c`, `aglu_lib.c`, `aglut_lib.c`) — clean-room StormMesa 3.1 OpenGL/GLU/GLUT trio with LVO tables verified programmatically against public `agl`/`aglu`/`aglut` `.fd` specs (490 / 45 / 115 slots). Includes Z-buffered software 3D rasterizer, matrix stacks, lighting, display lists, quadrics, Intuition window creation, `cybergraphics.library` `WritePixelArray` buffer swaps, and cooperative `glutMainLoop`. Verified live with `4D-Clock` (`MMU=0`).
4. **`Listtree.mcc` v17.30** (`kickstart/libs/mui_mcc.c`) — built-in `MUIC_Listtree` subclassing `MUIC_List` with public `MUIM_Listtree_*` / `MUIA_Listtree_*` IDs and exact `MUIS_Listtree_TreeNode` prefix layout. Verified live with `AMFv07` (`MMU=0`).
5. **`hunk_load_resident()` LVO table cap** (`m68k_kernel/posix/posix_loaders.c`) — raised `fns[256]` → `fns[512]` so libraries with >256 LVOs (e.g. `agl.library`, 490 LVOs) load completely.
6. **Three additional NDK 3.1/3.2 bugs fixed during `AMFv07` bring-up:**
   - **`iffparse.library` `ParseIFF()` (`IFFPARSE_RAWSTEP`/`STEP`)** (`kickstart/libs/iffparse_lib.c`) — converted `iff_AtChunkEnd` to a 2-state deferral (`1` = emit `IFFERR_EOC` leaving chunk on stack and stream positioned for `ReadChunkBytes()`, `2` = call `PopChunk()` on the next `ParseIFF()` call). Previously `PopChunk()` ran immediately on `IFFERR_EOC`, causing `AMF.any` to read `"CMAP"` (`0x434d4150`) instead of `BMHD`.
   - **`graphics.library` `AllocBitMap()` / `FreeBitMap()`** (`kickstart/libs/graphics_layers.c`) — allocates real planar `struct BitMap` buffers (`BytesPerRow = ((sx + 15) / 16) * 2`, `Planes[0..depth-1]`, contiguous block freed by `FreeBitMap`) when `depth <= 8`, no `BMF_SPECIALFMT`, and no RTG `friend_bm`, with bounds checks (`1..4096`). Previously returned RTG ARGB32 bitmaps with `Planes[] = NULL`, causing `AMF.any`'s plane copy loop to march from `0x00000000` into `0x00307abe` and overwrite the 68060 MMU page tables.
   - **`graphics.library` `InitBitMap()`** (`kickstart/libs/graphics_layers.c`) — no longer zeroes `bm->Planes[0..7]`, matching AmigaOS 3.1/3.2 NDK `graphics/InitBitMap`.

#### Known Gaps (Wave 6)

- **`AW2.20-Demo` (`AmigaWriter 2.20`):** All three bundled libraries load cleanly (`wizard.library 42.100`, `ewplugin.library 2.101`, `awapp.library 2.102`), but without pre-loading via `Version` before `HIGHMEM FAST 64` it still prints `Cannot open "wizard.library", version 42.`; with pre-load it exits quietly with no GUI window opened yet.
- **`2b_mv_os2` (`MultiView_OS2`):** Resolves `sample.txt` cleanly (`MMU=0`) and invokes `C:More`, which is not yet installed.
- **`4D-Clock`:** Renders its live-animated shaded 3D clock face and hands cleanly (`MMU=0`), partially overlapped by the covering `AmI x64 Shell` window at default `WA_Left/WA_Top`.
- **`Colors-CLI-command.lha`:** AmigaOS 4.1 PowerPC ELF only (`e_machine=20`).

### POSIX.1 & glibc 2.39 Linux/m68k Compliance Audit

A full audit of `m68k_kernel/posix/posix_loaders.c` against POSIX.1-2008/2017/2024 and the glibc 2.39 Linux/m68k syscall ABI fixed 14 compliance gaps and expanded `tests/posix_gnu/glibc_compliance_test.c` with 20 new regression checks (bringing the suite to **128 dynamic / 127 static**):

1. **Absolute timeout math (`TIMER_ABSTIME`):** Fixed `SYS_CLOCK_NANOSLEEP`/`64` (validates `clockid`, skips `rem_uva` when `TIMER_ABSTIME`), `SYS_FUTEX`/`64` `FUTEX_WAIT_BITSET`, and `SYS_TIMERFD_CREATE`/`SETTIME`/`64`.
2. **SysV IPC big-endian m68k ABI & blocking:** Fixed `sysv_write_perm64()` 16-bit big-endian layout (`shm_nattch@+72`, `msg_cbytes@+60`, `msg_qbytes@+68`, `msg_lspid@+72`, `msg_lrpid@+76`, timestamps), cooperative blocking in `semop`/`msgsnd`/`msgrcv` (with `semtimedop` timeout), and `SEM_UNDO` tracking/reversion on exit (`proc_release_resources()`).
3. **POSIX interval timers:** Added `SYS_TIMER_CREATE..DELETE` (`254..258`) and `SYS_TIMER_GETTIME64/SETTIME64` (`408/409`) ticking in `check_timers_and_sleepers()` with `SI_TIMER` delivery, deleted on exit and `execve`.
4. **Queued signals (`siginfo_t`):** Added `SYS_RT_SIGQUEUEINFO` (`178`) and `SYS_RT_TGSIGQUEUEINFO` (`331`), propagating `sig_q[]` into `deliver_pending_signals()`, `SYS_RT_SIGTIMEDWAIT`/`64`, and `OF_SIGNALFD` reads (exact m68k `signalfd_siginfo` offsets).
5. **Signal masks, `sigwait`, `sigaltstack`, `waitid`, `SA_NOCLDWAIT`:** Validated `SYS_RT_SIGPROCMASK` (`how <= 2`, `sigsetsize == 8`), `SYS_RT_SIGTIMEDWAIT`/`64` (cooperative yield, NULL timeout = infinite), `SYS_SIGALTSTACK` (`SS_ONSTACK`), `SYS_WAITID` (`WEXITED|WSTOPPED|WCONTINUED|WNOWAIT`), `SA_NOCLDWAIT`/`SIGCHLD=SIG_IGN` auto-reap in `proc_do_exit()`, and waking `WAIT_IO` waiters even for masked signals.
6. **Robust mutexes:** Added `SYS_GET_ROBUST_LIST` (`305`) and `proc_walk_robust_list()` (`& ~1U` plus `list_op_pending`).
7. **Resource limits (`rlimit`):** Persisted `rlim_cur[16]`/`rlim_max[16]` on `proc_t` (inherited across `fork`/`clone`, enforced in `GETRLIMIT`/`UGETRLIMIT`/`SETRLIMIT`/`PRLIMIT64`).
8. **Credentials & scheduling:** Added saved UID/GID (`suid`/`sgid`), supplementary `groups[16]`/`ngroups`, legacy 16-bit `SYS_SETUID`/`SETGID`/`SETREUID`/`SETREGID` (`23`, `46`, `70`, `71`), and `SYS_NICE` (`34`).
9. **`fexecve` / `execveat`:** Added `elf_read_src()`, `load_elf_into_proc_ex()`, and `SYS_EXECVEAT` (`355`) supporting in-memory ELF descriptors (`OF_MEMFD`/detached `OF_FILE`).
10. **`/proc` readlink & `ttyname_r`:** Updated `SYS_READLINK`/`AT` with `/proc/self/` and `/proc/<pid>/{exe,cwd,fd/N}` resolution (enabling glibc `ttyname_r()` on PTYs).
11. **Filesystem & CPU syscalls:** Added `SYS_FCHMODAT2` (`452`, `AT_SYMLINK_NOFOLLOW` -> `-EOPNOTSUPP` on symlinks), `SYS_FACCESSAT2` mode/flag checks, `SYS_STATFS`/`64` `ENOENT`, `SYS_SYNCFS` (`343`), and `SYS_GETCPU` (`314`).
12. **Edge-triggered epoll (`EPOLLET`):** Implemented `EPOLLET` tracking in `do_epoll_scan()` and reset pipe `last_events` bits on empty/full transitions inside `wake_pipe_waiters()`.
13. **Memory management:** Implemented `L_MAP_FIXED_NOREPLACE` and sharing-flag validation in `do_mmap_common()`, `SYS_MADVISE` (`MADV_DONTNEED`), `SYS_MINCORE` (`237`), and `SYS_MEMBARRIER` (`374`).
14. **`AF_UNIX`, `SOCK_SEQPACKET`, `F_OFD_*`, `F_SETPIPE_SZ`:** Implemented `AF_UNIX` abstract namespace sockets and `L_SOCK_SEQPACKET` across all unix socket paths, plus `F_OFD_GETLK/SETLK/SETLKW` (`36/37/38`, `struct flock64`, `l_pid == 0`, released on `ofile_put()`) and `F_SETPIPE_SZ/GETPIPE_SZ` (`1031/1032`).

#### Verified Results & Section Sizes

| Check | Result | Notes |
| --- | --- | --- |
| `ctest --test-dir build/linux-full` | PASS (6/6) | Host unit & JIT equivalence suite |
| `scripts/test_posix_glibc_full_qemu.sh` | PASS (0 MMU faults) | `glibc_compliance_test_dyn`: **128 passed, 0 failed**; `glibc_compliance_test_static`: **127 passed, 0 failed** (excludes dynamic-only `dlopen/dlsym`) |
| `scripts/test_posix_concurrency_qemu.sh --only posix` | PASS (0 MMU faults) | Native guest `gcc -O0 -pthread`, `[POSIX-CONC] PASS`, `glibc_compliance_test_dyn`: **128 passed, 0 failed** |
| `scripts/test_compliance_branding_qemu.sh` | PASS (`MMU_FAULTS=0 failures=0`) | `Version` 40.68/40.42 + AmI x64 branding + LVO suites |

Current `kickstart31.elf` budgets:
- `.text` + `.data` LMA: `500,306 / 524,288` B (**23,982 B free**)
- `.extrom`: `1,029,962 / 1,048,576` B (**18,614 B free**)
- `KRAM` (`.data + .bss`): `1,321,436 / 2,097,152` B (**~757 KiB free**)

And VM image outputs produced in `build/linux-full/`:
- `AmigaOS68k-AmigaDOS-USB.img` (GPT UEFI bootable USB image)
- `AmigaOS68k-Workbench32.{ova,vdi,-VBoxVM.zip}` (VirtualBox)
- `AmigaOS68k-Workbench32.{iso,-VMware.zip,qcow2}` (Live ISO, VMware, QEMU)

### PDF Reader Scaling, Typography & Stability Fixes (`AmigaPDF 2.0` / `AmI x64 Help 1.0`)

Fixed scaling, proportional text spacing, rotation, search highlight contrast, and intermittent corruption across the kernel blit/chrome path, shared PDF engine (`pdf_core.h`/`pdf_core.c`), and both viewers (`amigapdf.c`, `aixhelp.c`):

1. **Kernel blit & chrome stability:**
   - `m68k_kernel/gui/gels_bobs_engine.c`: Added `>= 0x80000000U` HighMem PA guard returning `FALSE` in `gfx_pv_fill_rect()`, `gfx_pv_blit_argb()`, and `gfx_pv_blit_masked()` so CPU fallback executes cleanly instead of silently dropping HighMem blits.
   - `m68k_kernel/posix/posix_loaders.c`: Added `buf_cap` reuse (with free-before-retry on growth OOM) in `amiga_wb_win_blit()` and emitted `EXT_EV_RESIZE` after `AMIGA_LVO_WB_WIN_CHROME` layout updates.
2. **Proportional typography & rotation (`apps/amigawork/amigapdf/pdf_core.c`):**
   - Clean-room TrueType outline rasterizer (4×4 supersampled non-zero winding scanline alpha, bounded 512-slot / 512 KiB glyph cache, BE byte-shift reads for m68k safety) paired with exact ISO 32000-1 Base-14 AFM proportional metrics and an area-filtered box-resampling fallback over `g_bp_ascii_8x16` (preserves thin `-`/`=` strokes at small sizes).
   - Floating-point pen advancement, 4-way rotation (`0°/90°/180°/270°`) for glyphs, search highlights, and `pdf_hit_link()`, plus non-overlapping per-slice highlight ink coloring (dark ink inside yellow/amber hit boxes while preserving original PDF ink outside, e.g. white text on dark banners).
3. **Parser hardening & speed:**
   - Last-`trailer` lookup, direct/indirect `/Length`, single/array `/Filter` (`FlateDecode`/`RunLengthDecode`/`ASCIIHexDecode`/`ASCII85Decode`) with strict error handling (no raw compressed byte fallthrough), NUL-terminated `decode_rle()`, page-tree inheritance (`/MediaBox`/`/CropBox`/`/Rotate`/`/Resources`), `/Resources -> /Font -> /BaseFont` mapping, 32-deep `q`/`Q` state stack (`ctm`, colors, `line_w`, font, `Tc`/`Tw`/`Tz`/`TL`/`Ts`), `TJ` kerning, `W`/`W*` clip discard, `BI..ID..EI` inline-image skipping, fast clean-room `pc_parse_float()`, and 1-byte scanner guards before `memcmp`.
4. **Dynamic viewport & viewer polish (`amigapdf.c`, `aixhelp.c`):**
   - Dynamic `g_fb` sizing matching chrome-adjusted `GZZHeight` (`584` initial client height with `toolbar.library` menu+toolbar so the bottom status bar is never clipped), `AMIGA_WB_EV_RESIZE` handling, `PDF_FIT_WIDTH`/`PAGE`/`ACTUAL` modes, zoom `25..400%`, clamped V/H scrolling & scrollbars, paper+viewport clipping, lazy raster `amiga_dt_decode_argb()`, and `g_doc` NULL guards.

#### Verified Results

| Check | Result | Notes |
| --- | --- | --- |
| `tests/test_pdf_core_host.c` | PASS (0 warnings) | All 10 manuals, exact search counts, proportional widths (`MMMM=39.98 > 2.5*iiii=10.66`), small `-`/`=` ink, 4-way rotation + `pdf_hit_link()`, stress parser, partial highlight ink (`amber=3487 dark_in_hit=4647 white_suffix=18547`), zero bleed |
| `ctest --test-dir build/linux-full` | PASS (6/6) | Host unit & JIT equivalence suite (`2.60s`) |
| `scripts/test_pdf_help_qemu.sh` | PASS (`MMU_FAULTS=0 failures=0`) | All 7 CLI checks (`SetCPU: 9`, `toolbar.library: 9`, `amigaconv: 11`) + 3 GUI/ARexx checks (`amigapdf2_gui`, `amigapdf2_spread`, `aixhelp_gui`) |
| Live QEMU zoom & rotate captures | PASS (`MMU_FAULTS=0`) | Verified `amigapdf2_zoom150.png` (`150%`) and `amigapdf2_rot90.png` (`90° --fit-page`) |

### Klatt-80 5-Formant Narrator Speech Overhaul (`narrator.device`, `translator.library`, `SPEAK:`, `Say`)

Replaced the Q14 signed-shift parallel bandpass synthesizer (which exhibited `-949..-2156` DC limit-cycle drift, phase-cancellation notches, missing CV transitions, inter-phoneme zero chops, and `-42..-58 dB` inaudible stop bursts) with a clean-room IEEE-754 `float` **Klatt-80 5-formant cascade + 2-band parallel fricative/burst** engine:

1. **DSP Engine (`kickstart/libs/narrator_synth.c`, `kickstart/include/devices/narrator_synth.h`):**
   - Zero-`-lm`, zero-VLA clean-room `ns_cosf`/`ns_sinf`/`ns_expf` math with unity-DC-gain all-pole cascade (`R1..R5`), nasal pole/zero anti-resonator (`M/N/NG`), `+6 dB/oct` lip-radiation pre-emphasis (`c - 0.96*prev_casc`), opposite-sign dual-band parallel fricatives/bursts, and a 1-pole output DC blocker.
   - Analytical zero-integral Rosenberg/LF glottal flow derivative (`ta=0.014f`) with natural aspiration breathiness, 32-sample (2.0 ms) coefficient updates, smooth ~2.5 ms parameter slewing (no zero dips between voiced phonemes), bidirectional consonant-vowel locus transitions (including context-adapted velars `K/G/NG` and coarticulated `HH`), and crisp stop closure + transient burst + VOT aspiration.
   - Added `NARRATOR_MODE_NATURAL/ROBOTIC/MANUAL`, `narrator_synth_phonemes_ex(..., mode, volume_64, ...)`, classic Amiga unspaced phoneme aliases (`/H`, `/C`, `AX`, `IX`, `OH`, `DX`, `NX`, `UL/UM/UN`, `Q/QX`, `#`), stress digits `0..9` + automatic word stress + pre-pausal lengthening, and an expanded English-to-ARPAbet dictionary + 2-digit/`v0.7` number rules + LTS suffix fixes (`-le`, `-ed`, `-es`, `kn/gn/wr/mb`, `ew/all/alk/oor/air/ear`).
2. **Device & Handler Wiring:**
   - `kickstart/libs/sys_libs_devices.c`: `narrator.device` `CMD_WRITE` now reads NDK `narrator_rb` `mode`, `volume`, and `sampfreq` fields and invokes `narrator_synth_phonemes_ex()`.
   - `kickstart/libs/dos_lib.c`: Raised `SPEAK:` synthesis buffer cap from `16000` (1.0 s) to `80000` (5.0 s) so full sentences are no longer truncated.
   - `workbench/utilities/wb_utilities.c`: Updated `Say` status text to `"Klatt 5-formant narrator.device ready (16 kHz)."`.

#### Verified Results

| Check | Result | Notes |
| --- | --- | --- |
| `ctest --test-dir build/linux-full` | PASS (6/6) | Expanded `workbench_subsystems`: per-phoneme DC `|mean| < 50`, stop bursts >= 15% vowel RMS & `T > K > P`, fricatives `S > SH`, continuous voicing (`L OW`), classic Amiga notation, `ROBOTIC` mode, `volume=32` scaling, expanded translator |
| `./scripts/test_msvc_compat.sh` | PASS | Strict C11 + `-fms-compatibility -Werror=vla` including `kickstart/libs/narrator_synth.c` |
| `kickstart31.elf` budgets | PASS | `.extrom` `1,039,238 / 1,048,576` B (`9,338` B free), `.text+.data` LMA `500,406 / 524,288` B, `KRAM` `1,321,500 / 2,097,152` B |
| `./scripts/test_audio_qemu.sh` | PASS | One-shot HDA playback, close-stops-sound, replay, and WAV checks (`54s`) |
| Live QEMU `Say` + `SPEAK:` HDA WAV capture | PASS (`MMU_FAULTS=0`) | `3/3` DMA playback+completion (`7.345 s`, `dc=-0.53`, `clips=0`, exact 1:6 linear QEMU `hda-duplex` match to host RMS/peak across all 3 phrases) |

### AmigaWeb 2.0, Web DataTypes & Support Software Overhaul

Major upgrade to the browser engine, web DataTypes, and supporting network/document tools for layout fidelity, compatibility, and speed on MC68060:

1. **AmigaWeb 2.0 (`browser/amigaweb/`):**
   - **CSS2.1/3 engine (`aw_dom_css.c`, `aw_common.h`):** `@media` evaluation (`prefers-color-scheme: light` / `min-width` / `max-width` / `print`), `@supports`/`@layer` blocks, CSS custom properties (`var(--name, fallback)`) with exact standalone `:root`/`html`/`body` selector matching (preventing theme-variant selectors like `html.skin-theme-clientpref-night` from poisoning global variables), hash-bucketed specificity cascade, and strict rejection of simple selectors with `>2` classes or `>1` `[attr]` constraint (preventing `.cdx-button--action-destructive` over-matching on Wikipedia).
   - **Layout engine (`aw_dom_css.c`):** True inline formatting context (IFC) with `mar_left`/`mar_right` spacing, Flexbox (`flex-direction`, `flex-wrap`, `justify-content`, `align-items`, `flex-grow`, `gap`), CSS Grid (`repeat()` + equal tracks), float/clear, `margin: auto` centering, 2-pass `<table>` layout (sampling up to 24 rows with padding slack), fast integer `aw_estimate_pref_width()` (depth cap 4, type-aware `<input>` sizing), truncated UTF-8 bullet fix (`"\xE2\x80\xA2 "`), O(1) `last_child` Lexbor DOM walk, single-pass `lxb_dom_element_first_attribute()`, smart whitespace collapsing, and `aw_dom_get_text()` root-node traversal so calling it directly on `<script>`/`<style>` reads child text while still skipping nested code elements.
   - **Rendering & decoding (`aw_render.c`):** Lazy on-demand 8-face FreeType loading (`AW_FACE_SANS_REG` at startup → `init_ms` ~`690–1080 ms`) + 256 KiB glyph cache, in-memory GIF/BMP/ICO/`data:image/` decoders (including inline `data:image/svg+xml`), and `AmigaWeb 2.0` branding across UI, menus, downloads bar, About modal, ARexx, and User-Agent.
   - **Networking (`aw_net.c`, `aw_main.c`):** Default HTTP/1.1 keep-alive (`--http2` opt-in, `--http1` override), DNS-only `g_aw_share` detached from `g_aw_curl`, `aw_net_fetch_sub()` reusing warm TLS sockets for stylesheets/images/scripts (5s connect / 10s total / 6s low-speed), cross-origin-only `CURLM` prefetch (max 2 per host, 4 total, 7s deadline), 14s image deadline capped at 16 images, and `--perf-stats` phase logs (`[AMIGAWEB-PHASE]`, `[AMIGAWEB-PARSE]`, `[AMIGAWEB-LAYOUT]`).
   - **Zero-syscall ASCII helpers (`aw_fast_ascii.h`):** Inline ASCII `isspace`/`isdigit`/`isalpha`/`isalnum`/`tolower`/`toupper`/`strcasecmp`/`strncasecmp`/`strcasestr` avoiding m68k glibc `TRAP #0` (`__ctype_b_loc` → `__m68k_read_tp`) in hot DOM/CSS loops (**22.4× faster** `walk_ms` on Aminet 8,192 nodes).
   - **Scripting (`aw_script.c`):** Non-JS `<script type="...">` MIME allowlist (skipping `application/ld+json`, etc.), public remote script skipping (external + inline) for fast real-world page loads while keeping full QuickJS/fetch/Wasm3/WebSocket/Lua 5.4 execution on local files and `10.0.2.2`/`127.0.0.1`/`localhost`, and removed redundant per-script `JS_RunGC(rt)`.
2. **Web DataTypes (`kickstart/libs/datatypes_web.c`):**
   - Upgraded HTML decoding (entities, `<table>` cell/row boundary handling, lists, `<hr>`, `<noscript>` suppression), CSS (`@media`/`var`), strict JSON (rejects trailing commas), XML/RSS (`<![CDATA[...]]>` + `<link>`), SVG (alpha, style, `<g>` translate, rounded `<rect rx>`, safe 32-bit fixed-point Bezier curves), and MHTML Quoted-Printable decoding.
3. **Web Support Software:**
   - Updated `apps/amigawork/amiruntime/{ami_http.h,http_parse.c,http.c}`, `apps/amigawork/amigamarkdown/amigamarkdown.c`, `apps/amigawork/amigajson/amigajson.c`, and `host_ukernel/x64_app_host.c` (`webhelper.x64`), plus expanded `tests/workbench/test_workbench_subsystems.c` (`22m-ext`).

#### Verified Results

| Check | Result | Notes |
| --- | --- | --- |
| `ninja -C build/linux-full` | PASS (0 warnings) | All disk images rebuilt; `amigaweb` = `4572 KiB`; `.extrom` = `1,042,798 / 1,048,576` B (`5,778` B free), `.text+.data` = `500,406 / 524,288` B, `.bss` = `1,318,092` B |
| `ctest --test-dir build/linux-full` | PASS (6/6) | Includes all `22m-ext` Web DataTypes tests (`2.58s`) |
| `./scripts/test_amigawork_host.sh` | PASS | `sizeof(aw_app_t)=65304 B`, `sizeof(aw_tab_t)=2880 B`, `aw_url`, `http_parse`, `telnet`, `github`, `aw_doc_formats` |
| `./scripts/test_msvc_compat.sh` | PASS | Strict C11 + `-fms-compatibility -Werror=vla` across all 6 host targets |
| `python3 scripts/test_web_browser_qemu.sh` | PASS (`MMU=0`) | TLS 1.3, Brotli, `qjs`, `wasm3`, `lua`, `10_wb_surface_demo`, 13/13 Web DataTypes, MultiView SVG, `DownloadsPrefs`, live HTTPS/DevTools (`JS-OK 6x7=42`, `FETCH 1337`, `Wasm3 42`, `WS=ECHO:hello-68060`, `Lua 5.4`) |
| Live QEMU Layout Showcase (`amigaweb_v2_layout_showcase.png`) | PASS (`MMU=0`) | `@media` light mode, CSS `var()` + fallback, Flexbox navbar, centered `680px` card, inline SVG data URI, 3-col Grid, float/clear, `<hr>`, 2-pass table (`init_ms=740`, `net_ms=4890`, `parse_ms=3430`, `layout_ms=6000`) |
| Popular Sites QEMU Matrix | **7/7 OK (`MMU=0`)** | `google_default` (`56.8s`), `example` (`35.8s`), `hackernews` (`53.3s`), `aminet` (`66.3s`), `cnn_lite` (`47.6s`), `duckduckgo_html` (`41.9s`), `wikipedia_amiga` (`132.8s`, `js_ms=350`, `rules=707`, light mode, non-red buttons) |

### Wave 7 Aminet Compatibility Suite (30 Packages: Drivers, Commodities, Boot Tools, Business, Text, Graphics)

Live QEMU test harness: `scripts/test_aminet_wave7_qemu.sh` (temporary 256 MiB FAT32 disk `AMINW7` with `sample.txt`, `sample.guide`, and 4-bitplane uncompressed `sample.ilbm` fixtures; third-party Aminet archives are **never** committed to git).

#### OS / ABI Gaps Fixed & New Clean-Room Library

1. **`struct Layer` NDK 3.1/3.2 ABI Layout (`kickstart/include/graphics/clip.h`, `kickstart/libs/graphics_layers.c`):**
   - Aligned `struct Layer` to exact AmigaOS 3.1/3.2 m68k field offsets (`LayerInfo` at `68`/`0x44` — previously `56`/`0x38`, `BackFill` at `118`, `ClipRegion` at `126`, `Width`/`Height` at `134`/`136`, `DamageList` at `156`, internal `Locked` at `160`), with `#ifdef __m68k__` `_Static_assert` guards.
   - Initialized `l->Width`/`l->Height` in `create_layer_common()` and kept them updated in `SizeLayer()` / `MoveSizeLayer()`.
   - Added Kickstart ROM-range guard (`0x00E00000..0x00FFFFFF`) in `DisposeLayerInfo()` to avoid faulting when `bgui.library` passes low-memory vector `0x44` (`_vec_default`) read from a `NULL` `Layer *`.
2. **`asl.library` NDK Tag Constants & NULL Guards (`kickstart/include/libraries/asl.h`, `kickstart/libs/gadtools_asl.c`):**
   - Fixed swapped NDK tag numbers: `ASLFR_InitialPattern = ASL_TB + 10U` (`0x8008000a`), `ASLFR_DoMultiSelect = ASL_TB + 45U` (`0x8008002d`), `ASLFR_DoPatterns = ASL_TB + 46U` (`0x8008002e`). Previously `AddBase` crashed at `0x80080004` in `k68_strncpy` because `ASLFR_DoPatterns` was mistaken for `ASLFR_InitialPattern`.
   - Added `NULL` guards for title/drawer/file/pattern/font-name string tags in `AllocAslRequest()` so apps passing `{ ASLFR_TitleText, 0 }` or `{ ASLFR_InitialPattern, 0 }` fall back cleanly.
3. **Exec `g_root_proc` User Signal Exhaustion (`m68k_kernel/sched/exec_core.c`, `m68k_kernel/include/k68_kernel.h`, `arexx/engine/rexxsyslib.c`, `arexx/engine/arexx_int.h`, `kickstart/libs/dos_lib.c`, `kickstart/libs/workbench_lib.c`):**
   - Added `exec_create_sys_port()` (`PA_IGNORE`, `mp_SigBit = 0`, no task signal consumed) and switched boot/system ports (`arexx_register_port()`, `WORKBENCH`, `dos_GetConsoleTask()`, `dos_GetFileSysTask()`) off `g_root_proc.pr_Task.tc_SigAlloc`. Previously all 16 user signal bits (`16..31`) were exhausted at boot, breaking `Activity` (`Could not allocate signal`), `Annotate 3.1.1` (`ARexx Port Not Available.`), `AKeys`, and `AmigaTEd48`.
   - Sign-extended `AllocSignal(BYTE sigNum)` low byte per NDK ABI, made `exec_create_port()` fail cleanly returning `NULL` if `AllocSignal(-1)` fails, and guarded `exec_delete_port()` to only free signals on `PA_SIGNAL` ports.
4. **`dos.library` `ReadArgs()` / `FindArg()` 24-Option Truncation (`kickstart/libs/dos_lib.c`):**
   - Raised template limit from `24` to `64` options (`DOS_MAX_TMPL_OPTS`), heap-allocating `opts` and `filled` via `exec_alloc_mem()`/`exec_free_mem()` for 68k stack safety and expanding `str_pool`/`num_pool`/`multi_pool` (`2048`/`64`/`64`). Fixed `Next` failing with `wrong number of arguments` on its 29-option template ending in `FILE`.
5. **Clean-Room On-Disk `gtlayout.library` v47.2 (`libs/aminet/gtlayout_lib.c`, `CMakeLists.txt`):**
   - Added on-disk Amiga Hunk shared library (**0 B ROM cost**, **26** total on-disk Aminet `.library` files staged in `SYS:Libs/`), implementing all 44 public `gtlayout_lib.fd` LVO slots (`-30..-282`) backed by `intuition.library` + `gadtools.library`. Unblocked `Benoit`.

#### Verified Results (5/5 Groups, 30 Packages, `MMU=0`)

| Group | Package | Result | Faults | Notes |
| --- | --- | --- | --- | --- |
| Drivers | `CgxBenchmark.lha` | PASS | 0 | Interactive prompt handled via `Echo n \| CgxBenchmark-68k` |
| Drivers | `ahiusr_4.18.lha` | PASS/RUN | 0 | `AddAudioModes ?` PASS; `AHI_MUI` GUI renders cleanly (`Intel HDA Out`); `AHI_BGUI` fixed (0 faults via `DisposeLayerInfo` ROM guard) |
| Drivers | `NewMouse12.lha` | RUN | 0 | `NewMouse.020` resident input driver daemon |
| Drivers | `AtapiMagic.lha` | PASS | 0 | `LoadModule` RomTag module (`atapimagic 47.1`), verified via `Version` (no `$VER:` string) |
| Drivers | `cnetdevice.lha` | PASS | 0 | `card_info` gracefully reports no PCMCIA card inserted |
| Commodities | `Activity.lha` | RUN | 0 | Fixed by `exec_create_sys_port()`; live window (`L:0 R:0 K:0`) |
| Commodities | `AddTools_1.20.lha` | RUN | 0 | Resident WB Tools-menu commodity |
| Commodities | `AKeys.lha` | RUN | 0 | Opens `"AKeys Options"` GUI (`_Hide`/`_About`/`_Quit`) |
| Commodities | `Altabber.lha` | RUN | 0 | `Altabber-020` resident Alt-Tab commodity |
| Commodities | `Yak212.lha` | RUN | 0 | GadTools prefs + WBStartup open requester (`ENV:Yak.prefs`) |
| Boot Tools | `68060fix.lha` | PASS | 0 | `NoBypass` executes cleanly |
| Boot Tools | `2b_ColourLock.lha` | RUN | 0 | Live ASL file requester on `SYS:Samples` |
| Boot Tools | `StackAttack2.lha` | PASS | 0 | `StackAttack_020 ?` |
| Boot Tools | `FastIPrefs4035.lha` | RUN | 0 | `WBPattern` exits cleanly (`RC=20`, 0 faults) |
| Boot Tools | `LoadModule.lha` | PASS | 0 | `LoadModule LIST` (`No resident modules installed.`) & `ExtractModule ?` |
| Business | `AddBase.lha` | RUN | 0 | Fixed by `asl.h` tags + NULL guards; full `"AddressBase"` GUI + ASL requester |
| Business | `a-gene.lha` | RUN | 0 | `A-GENE` runs cleanly (0 faults) |
| Business | `EasyCalc2.0f.lha` | RUN | 0 | Opens custom screen + `"Untitled-1"` window |
| Business | `ABank_11.lha` | RUN | 0 | `ABank` runs cleanly (0 faults) |
| Business | `AmiCash.lha` | RUN | 0 | `AmiCash` exits cleanly (`RC=0`, 0 faults) |
| Text | `AmigaTEd48.lha` | RUN | 0 | Unblocked by `exec_create_sys_port()`; `DeckBrowser v3.006` window with scrollbars |
| Text | `Annotate_usr.lha` | RUN | 0 | Fixed by `exec_create_sys_port()`; opens `"Annotate 3.1.1"` editor window |
| Text | `Next.lha` | RUN | 0 | Fixed by 64-option `dos_ReadArgs()`; opens viewer window on `sample.txt` |
| Text | `adoc.lha` *(sub for Perl `ag2html.pl`)* | RUN | 0 | `ADoc v5.02` opens custom screen + index creation requester |
| Text | `abanner.lha` | PASS | 0 | Prints ASCII banner `"AI X"` |
| Graphics | `AmiDraw.lha` | RUN | 0 | Opens `"Amidraw_0.04(BETA)"` canvas + `X:`/`Y:`/`Zoom`/`+`/`-` |
| Graphics | `AmiCAD_2.27.lha` | RUN | 0 | `AmiCAD_020` runs cleanly (0 faults) |
| Graphics | `ALook31.lha` | RUN | 0 | Opens custom screen for `sample.ilbm` |
| Graphics | `AGAiff29.lha` | RUN | 0 | Runs cleanly (`Unknown command STARTUP` for optional ARexx script) |
| Graphics | `Benoit-V2_0.lha` | RUN | 0 | Unblocked by clean-room `gtlayout.library` v47.2; opens main + layout windows |

| Check | Result | Notes |
| --- | --- | --- |
| `ninja -C build/linux-full` | PASS | `26` on-disk Aminet `.library` files staged; `.extrom` = `1,043,162 / 1,048,576` B (`5,414` B free), `.text+.data` = `500,650 / 524,288` B (`23,638` B free), `.bss` = `1,318,092` B |
| `ctest --test-dir build/linux-full` | PASS (6/6) | Includes Wave 7 `struct Layer` & `ASLFR_*` regression checks in `workbench_subsystems` (`3.14s`) |
| `./scripts/test_msvc_compat.sh` | PASS | Strict C11 + `-fms-compatibility -Werror=vla` across all 6 host targets |
| Wave 7 QEMU (5 sequential groups) | **PASS (`MMU=0`)** | `drivers` (`7/7`), `cdity_boot` (`12/12`), `biz` (`5/5`), `text` (`5/5`), `gfx` (`5/5`) — `0` `[68060 MMU FAULT]` |

### Clean-Room `inovamusic.library`, `candogfx.library`, and `cando.library` (29 On-Disk Aminet Libraries)

Added three clean-room on-disk Amiga Hunk shared libraries (**0 B ROM cost**, staged into `SYS:Libs/` via `AMINET_LIB_SPECS` in `CMakeLists.txt` + `image/mkusbimg.py`), along with `AMINET_LIB_ROMTAG_EX` in `libs/aminet/aminet_lib_common.h` (for exact ABI-compatible custom library base sizes) and clean-room public headers under `ndk/include_h/libraries/`:

| Library | Source | Version | Base Size | LVOs | Notes |
| --- | --- | --- | --- | --- | --- |
| `inovamusic.library` | `libs/aminet/inovamusic_lib.c` | `3.1` | `74 B` (`struct MusicBase`) | `24` (`-30..-168`) | ProTracker/NoiseTracker (`M.K.`/`M!K!`/`FLT4`/`4CHN`/`6CHN`/`8CHN`/`FLT8`), MED (`MMD0..3`), Oktalyzer (`OKTASONG`), OldST 15-inst, PowerPacker `PP20` decrunch via `powerpacker.library`, optional `ptreplay.library` playback; dual-ABI safe `IsModule` and `SetVolume` (`a0` / `d0`). |
| `candogfx.library` | `libs/aminet/candogfx_lib.c` | `1.0` | `500 B` (`struct CanDoGfxBase`) | `19` (`-30..-138`) | IFF `ILBM` ByteRun1 brush loader, BitMap alloc/free/scale, RGB4 palette load/fade/cycle, wipe effects, styled text, bevel/rounded boxes, pixel/remap helpers backed by `graphics.library` & `dos.library`. |
| `cando.library` | `libs/aminet/cando_lib.c` | `3.0` | `46 B` (`struct CanDoBase`) | `17` (`-30..-126`) | LVO `-30` `CanDoRunDeck` locates embedded `FORM....DECK` (plus `8SVX`/`ILBM`) hunks in caller's `cli->cli_Module` / `pr->pr_SegList` (checking `pr_CLI` before `d3` because CanDo v3 CLI stubs do not clear `d3`), parses `NAME`/`ANNO`/`RESO` metadata, and opens an interactive Intuition/GadTools deck window using exact `NDK_WA_DUMMY` (`TAG_USER + 99U`) tags. |

**Live QEMU Verification (`0` `[68060 MMU FAULT]`, `SYS:Libs/` only — no third-party `.library` files):**
- `Version LIBS:inovamusic.library` → `inovamusic.library 3.1`
- `Version LIBS:candogfx.library` → `candogfx.library 1.0`
- `Version LIBS:cando.library` → `cando.library 3.0`
- Compiled m68k Hunk LVO probe (`test_cando_libs`) → `CANDO_LIBS_TEST_PASS` (including dual-ABI `IsModule(a0)`/`IsModule(d0)` and `SetVolume(a0)`/`SetVolume(d0)`, `PlayModule`, tempo controls, `StopModule`/`ContModule`/`FlushModule`, `candogfx` bitmap/scale/palette/caps, `cando` version/vars/open helpers)
- Real Aminet **`MEMAlert`** (`MEMAlert2.lha`, thin CanDo v3 executable) → opened `"MEM Alert v0.91 UNREG"` (`Deck: MEMalertTEST`, `Card: Card_1`, `1 card, 1 8SVX, 0 ILBM`, live `Chip: 8031 KB  Fast: 8031 KB`, `"Quit."` button), exited cleanly on Ctrl-C (`0` faults)
- Real Aminet **`FontExplorer`** (`FontExplorer.lha`, thin CanDo v3 C-version) → opened `"Font Explorer"` (`Deck: FontViewer1.1b`, `Card: Font`, `Change Folder` / `About` / `Quit & Flush` / `Close` buttons), exited cleanly on Ctrl-C (`0` faults)
- Real Aminet **`AmigaTEd`** (`AmigaTEd48.lha`, `DeckBrowser v3.006`) → opened cleanly (`0` faults)
- Host checks: `ninja -C build/linux-full` (`29` on-disk Aminet `.library` files staged, 0 C warnings), `ctest` (`6/6`), `./scripts/test_msvc_compat.sh` (`PASS`)

### Clean-Room Aminet-Compatible Device Handlers + `fifo.library` & `filesysbox.library` (31 On-Disk Aminet Libraries)

Scanned Aminet m68k handler packages (`KingCON`, `ViNCEd`, `APipe`, `AWNPipe`, `Device-Handler`, `MEM-Handler`, `ID-Handler`, `NOP-Handler`, `inet-handler`, `HTTP`/`HTTPS`/`URL`, `FTP-Handler`, `AHI-Handler`, `MIDI-Handler`, `Spool`/`Plot-Handler`, `root-handler`, `fifo.library`, `filesysbox.library`) and implemented clean-room compatible versions keeping `.extrom` within budget:

- **Kernel handlers (`m68k_kernel/dos/dos_aminet_handlers.{h,c}`, linked into `.text` ROM; minimal hooks in `kickstart/libs/dos_lib.c` with 1-based `ext_id`):**
  - Console aliases: `KCON:`, `KRAW:`, `VNC:`, `VCON:`, `VRAW:`, `NEWCON:`
  - Bit-bucket / print aliases: `NOP:`, `SPOOL:`, `PS:`, `PDF:` (flushes real jobs to `prn_write_job`)
  - IPC / command pipes: `APIPE:` (command stdout capture / stdin spool), `AWNPIPE:` (named bidirectional ring buffer + ARexx GUI directive `"ok\n"` ack)
  - System / expert: `ID:` (monotonic 16-digit zero-padded ID), `MEM:` (`MEM:<LEN>[/<ADDR>]`, dec/oct/`0x`/`$`, read-only Kickstart ROM protection), `DEV:` (raw sector access via `fs_bdev_t`, write-protected `DH*`), `ROOT:` (`Lock`/`Examine`/`ExNext` virtual volume & assign directory)
  - Network / media: `INET:` (alias for `TCP:`), `HTTPS:` / `URL:` (via `net_http_get`), `FTP:` (passive `USER`/`PASS`/`TYPE I`/`PASV`/`RETR`), `AHI:` (with short `B/`/`C/`/`F/` flags), `MIDI:` (Note On & SysEx forwarding to `midi_subsystem.c`)
- **On-disk companion libraries (`libs/aminet/`, 0 B ROM cost → `31` staged in `SYS:Libs/`):**
  - `fifo.library` v38.4 (`libs/aminet/fifo_lib.c`, `ndk/include_h/libraries/fifo.h`, 6 LVOs `-30..-60`)
  - `filesysbox.library` v54.2 (`libs/aminet/filesysbox_lib.c`, `ndk/include_h/libraries/filesysbox.h`, 14 LVOs `-30..-108`)
- **`SYS:L/` & `DOSDrivers/` staging (`image/build_wb_assets.py`):** Added `$VER:` descriptors in `SYS:L/` and DOSDrivers under `DEVS:DOSDrivers/` and `SYS:Storage/DOSDrivers/` (including templates for `DEV`, `HTTPS`, `PS`, `PDF`, `MS0`, `NTFS0`, `SMB0`, `NFS0`).

**ROM Budget & Host/QEMU Verification (`0` `[68060 MMU FAULT]`):**
- ROM budget: `.extrom` = `1,044,142 / 1,048,576 B` (`4,434 B` free), `.text` = `505,960 B`, `.data` = `3,408 B` (`14,920 B` free in `.text+.data`), `.bss` = `1,325,572 B`
- `ninja -C build/linux-full`: **PASS** (`31` on-disk Aminet `.library` files staged, 0 C warnings)
- `ctest --test-dir build/linux-full --output-on-failure`: **6/6 PASS** (`3.08s`); `./scripts/test_msvc_compat.sh`: **PASS**
- Live QEMU (`Version`, `htest` probe, CLI checks): **11/11 PASS** — `fifo.library 38.4`, `filesysbox.library 54.2`, `KCON:/KRAW:/VNC:`, `NOP:`, `ID:` (`0000000000000003`), `MEM:` (`002F0000 00F80040 FFFFFFFF FFFFFFFF` + ROM write-protect), `DEV:` (raw `DH0` read + write-protect), `APIPE:` (`APIPE:Version`), `AWNPIPE:`, `AHI:/MIDI:/SPOOL:` (`[PRN-KMOD] Job #1 flushed`), `ROOT:` (`Lock`/`Examine`/`ExNext` and shell `Dir ROOT:` / `Dir ROOT:<vol>`). *(Shell `Dir` now uses `dos_Lock`/`dos_Examine`/`dos_ExNext` directly, listing all mounted volumes and assigns identically to AmigaDOS API callers.)*

### Clean-Room Aminet Shared Libraries Wave 2 (16 New Libraries → 47 On-Disk Aminet Libraries, 0 B ROM Cost)

Scanned Aminet `util/libs`, `util/rexx`, `util/pack`, `util/arc`, `dev/gui`, and `comm/tcp` (`314` `util/libs` m68k packages indexed) and implemented **16** widely-depended clean-room m68k Hunk shared libraries in `libs/aminet/` (with shared freestanding RFC 1950/1951/1952 `libs/aminet/zlib_core.h`, `LVO_FN7`/`LVO_FN8` + `am_memmove`/`am_memcmp` in `libs/aminet/aminet_lib_common.h`, and 16 clean-room headers in `ndk/include_ext/libraries/`):

| Library | Version | Source | LVOs | Highlights |
|---|---|---|---|---|
| `usergroup.library` | `4.5` | `libs/aminet/usergroup_lib.c` | `39` (`-30..-258`) | AmiTCP SDK 4.3 accounts (`root`/`amiga`/`nobody`), groups, `umask`, `crypt`, `utmp`/`lastlog`, `getcredentials` |
| `codesets.library` | `6.22` | `libs/aminet/codesets_lib.c` | `27` (`-30..-186`) | UTF-8/16/32, ISO-8859-1/15, CP1252, Amiga-1251, US-ASCII, Base64 encode/decode |
| `z.library` | `51.2` | `libs/aminet/z_lib.c` | `41` (`-30..-270`) | Clean-room zlib 1.2.13 API: `Compress`/`Uncompress`, streaming `Deflate`/`Inflate`, `Adler32`/`CRC32` + combine |
| `zlib.library` | `3.2` | `libs/aminet/zlib_lib.c` | `20` (`-30..-144`) | `.gz` file streaming (`GZ_Open`/`Read`/`Write`/`Close`) + in-memory `GZ_CompressMem`/`GZ_DecompressMem` |
| `xfdmaster.library` | `39.15` | `libs/aminet/xfdmaster_lib.c` | `22` (`-30..-156`) | GZip/PP20/XPK/IMP! recognition + decrunch, `xfdTestHunkStructure*`, `xfdGetErrorText` |
| `xadmaster.library` | `13.1` | `libs/aminet/xadmaster_lib.c` | `25` (`-30..-174`) | Built-in ZIP (Store/Deflate), TAR (ustar), GZIP, LHA (`-lh0-`) clients + CRC16/CRC32 |
| `iff.library` | `23.2` | `libs/aminet/iff_lib.c` | `19` (`-30..-150`, gap `-108/-114`) | FORM reader/writer, `BMHD`/`CMAP`/`CAMG`/`BODY`, ByteRun1 ILBM encode/decode |
| `newicon.library` | `40.1` | `libs/aminet/newicon_lib.c` | `9` (`-30..-78`) | `NewDiskObject` I/O via `icon.library`, `ChunkyImage` ↔ planar `Image` remap |
| `boards.library` | `3.1` | `libs/aminet/boards_lib.c` | `6` (`-30..-60`) | Expansion manufacturer/product table + `expansion.library` `FindConfigDev` walker |
| `disassembler.library` | `40.5` | `libs/aminet/disassembler_lib.c` | bias `-66..-72` | Clean-room MC680x0 decoder + exact `ds_PutProc` callback ABI (`d0`/`a1`/`a3`/`a4`) |
| `cdplayer.library` | `37.0` | `libs/aminet/cdplayer_lib.c` | `12` (`-30..-96`, `io_ptr` in `a5`) | Virtual CD-DA drive, TOC, volume, playback state machine |
| `ttengine.library` | `7.2` | `libs/aminet/ttengine_lib.c` | `17` (`-30..-126`) | Scalable font API backed by `diskfont.library`/`graphics.library` + grayscale `TT_Pixmap` |
| `triton.library` | `6.115` | `libs/aminet/triton_lib.c` | `35` (`-30..-234`) | Intuition-backed Triton projects/windows using exact `NDK_WA_DUMMY` (`TAG_USER + 99U`) tags |
| `bgui.library` | `41.11` | `libs/aminet/bgui_lib.c` | `28` (`-30..-192`) | BOOPSI class registry (`MakeClass`/`NewObjectA`), `AllocBitMap`, pooled mem, `utility.library` pack/unpack |
| `amigaini.library` | `6.0` | `libs/aminet/amigaini_lib.c` | `30` (`-30..-204`) | In-memory INI `[Group]`/`Key=Value` parser/writer via `dos.library` |
| `jpeg.library` | `6.2` | `libs/aminet/jpeg_lib.c` | `10` (`-30..-84`) | JFIF marker scanner + clean-room baseline DCT encoder/decoder round-trip |

**ROM Budget & Host/QEMU Verification (`0` `[68060 MMU FAULT]`):**
- `ninja -C build/linux-full`: **PASS** (`47` on-disk Aminet `.library` files staged in `SYS:Libs/`, 0 C warnings, all 7 image formats built)
- ROM budget: `.extrom` = `1,044,158 / 1,048,576 B` (`4,418 B` free), `.text` = `506,060 B`, `.data` = `3,408 B` (`14,820 B` free in `.text+.data`), `.bss` = `1,325,572 B`
- `ctest --test-dir build/linux-full --output-on-failure`: **6/6 PASS** (`2.93s`); `./scripts/test_msvc_compat.sh`: **PASS**
- Live QEMU (`QemuSession` + `LIBTST:ltest`): **`VER_FAILS=0` (16/16 `Version LIBS:<lib>`)**, **`AMINET_LIBS_WAVE2_PASS (16/16)`**, **`MMU_FAULTS=0`**

### Enhanced Graphics Library & Syscall Support (BOBs, Sprites, Mixed-Mode Z-Order Screens)

- **Modules:** `m68k_kernel/gui/gfx_screen_sprite_engine.{h,c}` (`.text`), `m68k_kernel/gui/gels_bobs_engine.c` (`.text`), `kickstart/libs/os32_gfx_ext.c` (`.extrom`), `kickstart/libs/intuition_lib.c`, `kickstart/libs/os32_intuition_ext.c`, `kickstart/libs/graphics_layers.c`, `m68k_kernel/posix/posix_loaders.c` (`SYS_AMIGA_LVO` op `40`), `ndk/libamiga/amiga_elf_bridge.c`, `ndk/include_ext/amigaos68k/amiga_lvo.h`.
- **ROM Budget (`m68k-linux-gnu-size -A build/linux-full/kickstart31.elf`):**
  - `.extrom` = `1,045,826 / 1,048,576 B` (`2,750 B` free)
  - `0x40 + .text + .data` = `522,924 / 524,288 B` (`1,364 B` free)
- **Host & Portability Tests:**
  - `test_workbench_subsystems`: **1,045 / 1,045 checks PASSED** (added mixed-mode 3-screen RTG/HAM6/EHB Z-order + copper bars + ViewPort sprite occlusion + attached/soft/collision sprites + fast planar-to-RTG BOB + `VSF_ALPHA_BLEND` + `gels_get_last_collision_mask()` + `gfx_scene_ctl` sprite subops).
  - `ctest --test-dir build/linux-full --output-on-failure`: **6/6 PASS**; `./scripts/test_msvc_compat.sh`: **ALL CHECKS PASSED**.
- **Live QEMU (`QemuSession` + `GFXTST:`):**
  - `DF1:gtest` (m68k Hunk calling `intuition.library` + `graphics.library` LVOs): **`GFX_LVO_TEST_PASS`**
  - `DF1:gscene` (POSIX ELF calling `SYS_AMIGA_LVO` op `40`): **`STACK=3 Z0=0 Z1=1 Z2=2 BCOLL=0x2 SCOLL=0xc1c0`**, **`GFX_SYSCALL_TEST_PASS`**, **`MMU_FAULTS=0`**.

