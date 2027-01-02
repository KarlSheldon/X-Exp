<p align="center">
  <img src="assets/branding/ami_x64_logo_tagline_cutout.png" alt="AmI x64 — Ami Compatible OS on X64 PC" width="460" />
</p>

# AmI x64 **X-Exp** v0.8 (Experimental x64-Bridge Accelerated Fork)

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)

> **Experimental Fork (`X-Exp`) — x64 & VirtualBox Only:** This fork accelerates **DataTypes**, **Intuition / RTG drawing**, and **AmigaWeb** using the new native **x86_64 Paravirtual Bridge (`PV_XEXP_BASE = 0xFF012000`)** while retaining full **MC68060 / AmigaOS 3.1/3.2** system-level compatibility (Kickstart `40.68` / Workbench `40.42`) via automatic transparent 68k fallback.
>
> **Targets:** Builds **x86_64 UEFI USB image (`AmigaOS68k-AmigaDOS-USB.img`)** and **VirtualBox VM bundle (`X-Exp-Workbench32.vdi`, `.ova`, `-VBoxVM.zip`)** only (`-DXEXP_BUILD_VM_FORMATS=OFF` by default). Prebuilt releases are published in the **X-Exp** Google Drive folder.

## X-Exp Native x86_64 Acceleration Bridge (`0xFF012000`)

| Subsystem | Bridge Opcodes | Accelerated Path |
|---|---|---|
| **Intuition / RTG Drawing** (`kickstart/libs/graphics_layers.c`) | `FILL_RECT`, `GRAD_RECT`, `BLIT_COPY`, `BLIT_ALPHA`, `BLEND_RECT`, `XOR_RECT` | Zero-copy native x86_64 fills, opaque/alpha blits, and bilinear scaled blits across unclipped & ClipRect-clipped RTG windows |
| **DataTypes** (`kickstart/libs/datatypes_lib.c`) | `DT_RGB24/RGBA32/BGRA32/GRAY8/CLUT8_TO_ARGB`, `DT_BYTERUN1`, `DT_PLANAR_TO_CHUNKY`, `DT_SCALE_BILINEAR`, `DT_ADLER32`, `DT_CRC32` | Native x86_64 image bilinear scaling (`dt_scale_argb_fit`), EA IFF-85 `ByteRun1` PackBits unpack, planar-to-chunky + CLUT8 conversion |
| **AmigaWeb Browser** (`browser/amigaweb/aw_render.c`) | `AMIGA_LVO_XEXP_ACCEL` (`d1=56`), `AMIGA_LVO_XEXP_STATS` (`d1=57`) | User-mode URP-safe native x86_64 RGBA→ARGB swizzle, image downscaling, solid/alpha rect fills, vertical gradients, FNV-1a/ASCII/blur ops |

```bash
# Build X-Exp (x64 + VirtualBox ONLY)
cmake -S . -B build/xexp -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_HOST_TESTS=ON -DBUILD_M68K_OS=ON -DBUILD_UEFI_TARGET=ON \
  -DBUILD_USB_IMAGE=ON -DXEXP_BUILD_VM_FORMATS=OFF
cmake --build build/xexp -j$(nproc)
ctest --test-dir build/xexp --output-on-failure
```

---

## Edition / Fork Family

| Repository | Target Architecture | Primary Output |
|---|---|---|
| **[KarlSheldon/X-Exp](https://github.com/KarlSheldon/X-Exp)** *(this repo)* | x86_64 UEFI PC, QEMU, VirtualBox | USB `.img`, **VirtualBox `.vdi`, `.ova`, `-VBoxVM.zip`** (x64 bridge accelerated) |
| **[KarlSheldon/AI-X](https://github.com/KarlSheldon/AI-X)** | x86_64 UEFI PC, QEMU, VirtualBox, VMware | USB `.img`, Live `.iso`, `.vdi`, `.ova`, `-VBoxVM.zip`, `-VMware.zip`, `.qcow2`, Windows QEMU `.zip` |
| **[KarlSheldon/Ai-X-Mac](https://github.com/KarlSheldon/Ai-X-Mac)** | Apple Silicon AArch64 (M4 / M5 / M6) | `BOOTAA64.EFI`, `ukernel_arm64.elf`, `Ai-X-Mac-UEFI-ARM64.img` |
| **[KarlSheldon/Ai-XPi](https://github.com/KarlSheldon/Ai-XPi)** | Raspberry Pi 5 (BCM2712 Cortex-A76) | Ready-to-flash `Ai-XPi-RPi5-SD.img`, `kernel_2712.img`, `BOOTAA64.EFI`, `ukernel_rpi5.elf` |
| **[KarlSheldon/Ai-X-Web](https://github.com/KarlSheldon/Ai-X-Web)** | Browser WebAssembly / JS / HTML5 | Static deployable `web/` (`aixweb.wasm`, `amigasys_web.img`, `index.html`, `serve.py`) |

---

## Included Applications & Subsystems

### Core OS & Kernel (`AmI x64 Rom v.07`)
- **MC68060 CPU/FPU/MMU + x86_64 JIT Recompiler:** Clean-room 68060 core with soft 80-bit FPU, F-line emulation, paged MMU, and dynamic x86_64 JIT arena.
- **`SetCPU` Profiles:** Switch CPU/cache/FPU/MMU behavior for `68000`–`68060` legacy software compatibility.
- **Memory & Storage:** Extended PC RAM (`PV_HMEM`) with 2032 MiB bank switching, `RAD0:`–`RAD3:` high-mem RAM drives, PFS3/OFS/FFS/FAT/exFAT/NTFS/ext/HFS+/ISO9660 support, xHCI/AHCI/NVMe block caching with 256 KiB adaptive read-ahead.
- **Drivers, Graphics & Security (`.kmod`):** 7 dynamically loaded ELF64 kernel modules (`sample_drv`, `gfx_rtg` ShadowFB+`movntiq` PAT-WC, `gpu_intel`, `gpu_amd`, `gpu_nvidia`, `audio_ac97`, `printer_spool`), **`cybergraphics.library` v52.0**, **Mesa 3D / OpenGL 3.3 / EGL 1.5 / GLES 3.0 / Vulkan 1.3 / WebGL / Warp3D v4.3** (x64 bridge + software fallback), and native **X11R7 / Wayland** display servers.
- **Wireless, Bluetooth & Host Bridge:** Clean-room IEEE 802.11i **WPA/WPA2** crypto engine (SHA-1/PBKDF2/PRF-512/AES-128-CCMP/4-Way handshake), **Roadshow / AmiTCP / Miami** stack compatibility + real **AmiSSL v5 (`Mbed TLS 3.6.2`)**, **Bluetooth L2CAP + HIDP**, and supervised **`x86Apps`** cross-CPU host bridge.

### Desktop, Clipboard & Shell (`AmI x64 v0.7` / `AmI x64 Shell`)
- **Launch Splash & Whoosh Dissolve:** Centered `AmI x64` logo (`SYS:Prefs/Presets/amix64_splash.argb`) waits for key or mouse press, then plays `amix64_whoosh.wav` over Intel HDA / AC'97 / Paula while dissolving via 8-frame Bayer ordered dither + alpha fade.
- **13-Theme Live Engine & 9 Icon Sets:** `wb13`–`gem` (ARexx-switchable live via `REXX:theme_switch.rexx`) and 9 switchable icon sets via `SYS:Prefs/IconSets` / `ICONSET`.
- **Desktop Suite:** `AmiDock`, `MagicMenu`, `TaskManager`, **16 Commodities**, **30+ Prefs editors** (incl. `Internet`, `Mesa/X11/Wayland`, `Clipboard`, `WBMenuEdit`, `DownloadsPrefs`, `DeviceSetup`, `Network`, `Bluetooth`, `Joypad`, `Shares`, `ScreenMode`, `Font`, `GDrivePrefs`), **`toolbar.library` v47.1**, and **`ribbon.library` v47.1** (MS Word-style tabbed ribbons).
- **Enhanced System Clipboard v47.2:** 16 units (`CLIP:0..15`, up to 4 MiB/unit, IFF `FTXT`/HTML/DataTypes), **`ClipManager`** (`/usr/bin/clipman`), and **`Clipboard Prefs`** (`/usr/bin/clipprefs`).
- **Typography & Web Fonts:** `127` `.otag` descriptors combining Amiga Bitmap/Intellifont, Liberation/DejaVu, **Microsoft TrueType Core Fonts** (`30` TTFs / 11 families via `scripts/install_web_fonts.sh`), and the **Google Web Fonts Pack** (`73` OFL/Apache TTF/OTF files); `AvailFonts()` supports up to `512` entries.
- **Shell & Automation:** **107/107** AmigaDOS commands (incl. `ls` alias & `dir /w`), **GNU Coreutils 9.5**, **ARexx 1.15** (20 resident + 14 POSIX ELF ports).

### Application Suite (`SYS:Apps/`), Internet & Productivity
| Application | Binary / Path | Description |
|---|---|---|
| **`AiWriter`** | `SYS:Apps/AiWriter/AiWriter` | Word processor (from `KarlSheldon/FinalWritter`, renamed to `AiWriter`) with native AmI x64 backend, 72,804-word UK English live spellchecker, manuals & examples. |
| **`AiPage`** | `SYS:Apps/AiPage/AiPage` | Desktop publishing / layout suite with `AIPAGE.1` ARexx host, native AmI x64 backend, manuals & examples. |
| **`AiSheet`** | `SYS:Apps/AiSheet/AiSheet` | Spreadsheet suite with `AISHEET.1` ARexx host, native AmI x64 backend, manuals & examples. |
| **`AmiGimp`** | `SYS:Apps/AmiGimp/AmiGimp` | Raster image editor with `AMIGIMP.1` ARexx host, 16.8 bilinear scaling, IFF clipboard & DataTypes I/O. |
| **`AmigaBasic`** | `SYS:Apps/AmigaBasic/AmigaBasic` | AmigaBASIC interpreter & IDE with native AmI x64 RTG graphics backend, manuals & examples. |
| **`ABasiC` (`Ai-Basic`)** | `SYS:Apps/Ai-Basic/ABasiC` | MetaComCo ABasiC-compatible interpreter with interactive online help, native RTG backend & docs. |
| **`Aerion Mail`** | `/usr/bin/aerion` | Native email client (adapted from `hkdb/aerion`) with `ribbon.library` tabbed toolbar, DataTypes rendering, Gmail/Google Contacts OAuth2 sync, ARexx `AERION.1`, `MAILTO:` handler & commodity. |
| **`AmigaWeb 2.0`** | `/usr/bin/amigaweb` | Tabbed HTTPS browser (`https://www.google.com/` default), CSS2.1/3 engine, prefers installed MS Core Fonts (`Arial`/`Times New Roman`/`Courier New`) with Liberation/DejaVu fallback, 13 upstream C libs (`mbedTLS 3.6.2`, `Brotli`, `nghttp2`, `libcurl 8.11.1`, `Lexbor 2.4.0`, `libpng`, `libjpeg-turbo`, `libwebp`, `FreeType 2`, `QuickJS-NG`, `Wasm3`, `Lua 5.4.7`, `NanoSVG`), GIF/BMP/ICO/SVG/WebP/WebM/Wasm, progress bar & DevTools. |
| **`AmI x64 Opus`** | `/usr/bin/aixopus` | Directory Opus-style dual-panel file manager with definable 4×16 button banks, Button Editor, viewer, toolbar & menus. |
| **`AmI x64 Packer`** | `/usr/bin/aixpacker` | Universal CLI archiver with `lha`/`lhz`/`zip`/`7zip`/`rar`/`dms`/`powerpacker`/`xpk` aliases. |
| **`AminetSearch 1.0`** | `/usr/bin/aminetsearch` | GUI package search across all 17 Aminet sections with direct unpack & `AmI x64 Dev` ARexx export. |
| **`AmiWork` Suite** | `/usr/bin/amiwork`, `amigaftp60`, `amitelnet`, `amigawebirc`, `amijs`, `amigamarkdown`, `amigajson` | Productivity launcher, dual-pane FTP, Telnet, TLS IRC, MuJS 1.3.12 JS, Markdown & JSON tools. |
| **`GDRIVE:`** | `/usr/sbin/gdrived` | Native Google Drive volume mount (`GDRIVE:`, `GD0:`) + `GDrivePrefs`. |
| **`AmigaPDF 2.0`** | `/usr/bin/amigapdf` | GUI + CLI PDF 1.4 viewer with `toolbar.library` menus, TrueType/AFM scaling, rotation, zoom, 2-Up spread, search & print preview. |
| **`AmI x64 Help 1.0`** | `/usr/bin/aixhelp` | Unified searchable PDF Help Center indexing all 10 manuals in `SYS:Documentation/PDF/`. |

### Development Suites & Compatibility Libraries
| Tool / Suite | Binary / Location | Description |
|---|---|---|
| **GNU 13.3.0 & Git** | `/usr/bin/gcc`, `g++`, `gfortran`, `git`, `wget`, `curl` | Native MC68060 C/C++/Fortran/Obj-C/Obj-C++, binutils, GDB, `glibc 2.39`, `ncurses 6.5`, `git 2.47.1`, `AmI x64 GitHub` GUI, **`MEmacs`** editor. |
| **`AmI x64 Dev 1.0`** | `/usr/bin/aixdev` | Unified asynchronous GUI IDE (GNU + Pascal) with non-blocking compile dialog, 10-language syntax highlighting & ARexx. |
| **`amigaconv`** | `/usr/bin/amigaconv` | Source/project converter for 7 legacy Amiga C/C++ toolchains (Lattice, SAS/C, HiSoft, StormC, VBCC, Maxon, old GCC). |
| **`AmI x64 Asm 1.0`** | `/usr/bin/aixasm` | Full MC68060 assembly IDE: editor, assembler, disassembler, debugger, profiler, monitor, hunk/hex/ASCII viewers, 98 `.i` includes, ARexx & Gemini AI search. |
| **`AmI x64 PyIDE 1.0` & Python 3.12** | `/usr/bin/aipyide`, `/usr/bin/python3`, `/usr/bin/pip3` | Static non-PIC **CPython 3.12.16** (`--disable-shared`, `-Wl,-export-dynamic`, 372 relocs, 3,649 PEP 552 `unchecked-hash` `.pyc` files, `OpenSSL 3`, `sqlite3` FTS5/JSON1, `ctypes`/`libffi`, `expat`, `zlib`, `bz2`, `lzma`, `curses`, `readline`), 64 MiB MC68060 JIT RWX arena, native **`arexx`** bridge, 48 pure-Python wheels (`/usr/share/python-wheels`), and full GUI IDE with syntax highlighting, REPL, built-in Help/`pydoc`, Pip manager, GitHub/Git integration & ARexx `PYIDE.1`. Built reproducibly via `posix_gnu/recipes/build_python3.sh`. |
| **Borland Pascal 7 / FPC** | `bpc`, `tpc`, `fpc`, `bp` (`BP7IDE`) | Dual-target Pascal compiler & IDE with 45 SDK units, 14 includes, 2D/3D/sprite/sound/net/ARexx/print/scan/USB support. |
| **OS Libraries, Devices & DataTypes** | `SYS:Libs/`, `SYS:Devs/`, `SYS:Classes/` | **85** FD modules / **1,201** LVOs, **103** on-disk Aminet Hunk `.library` files, **68** `.device` drivers, **39/39** ReAction classes, MUI (**17** MCCs), **EA IFF 85** full compliance, **171 DataTypes (`v47.5`)**, **18+** DOS handlers & **NDK 3.2R4**. |

### Media, Speech, Print/Scan & Demos
- **`MultiView` & 171 DataTypes (`v47.5`):** Full EA IFF 85, GIF/SVG/TIFF/ICO/WebP/WebM/MP3/MP4/OGG/FLAC, HTML/CSS/JSON/XML/RSS/MHTML/WOFF/WOFF2/Brotli/Wasm, plus Aminet `util/dtype` ports.
- **Speech (`narrator.device`, `translator.library`, `SPEAK:`, `Say`):** Clean-room IEEE-754 **Klatt-80 5-formant** synthesizer (16 kHz, Natural/Robotic/Manual modes).
- **Graphics, Audio, Print & Scan:** AHI + Intel HDA / AC'97, USB-MIDI 1.0, USB/network printer & scanner redirection, Canon/HP/Epson suites.
- **Benchmarks & Demos:** `SysSpeed`, **`BoingBall`**, **`BOBsDemo`**, **`PascalSprites`** (`SYS:Demos/pascal_sprite_demo.pas`).

---

## Building from Source (Linux — Ubuntu 24.04)

### 1. Install Dependencies & Web Fonts
```bash
sudo apt-get update && sudo apt-get install -y \
  cmake ninja-build clang lld nasm \
  gcc-m68k-linux-gnu binutils-m68k-linux-gnu \
  qemu-system-x86 qemu-utils ovmf \
  mtools dosfstools gdisk parted e2fsprogs ntfs-3g exfatprogs \
  zip python3 python3-pil poppler-utils cabextract

# Optional (recommended): install Microsoft TrueType Core Fonts (EULA) + Google Web Fonts Pack on build host
bash scripts/install_web_fonts.sh

# Build Python 3.12.16 + dependencies (bzip2-so, libffi, expat, sqlite3, readline) + pure-Python wheelhouse + arexx bridge
bash posix_gnu/recipes/build_python3.sh all
```

### 2. Configure & Build Full OS + Images
```bash
git clone https://github.com/KarlSheldon/AI-X.git AmigaDev
cd AmigaDev

# Generate all 10 PDF manuals + catalog.txt and verify via Poppler
python3 scripts/build_docs_pdf.py --verify

# Configure and build UEFI bootloader, ukernel, 7 .kmod drivers, Kickstart ROMs,
# AmigaDOS, Workbench, userland apps, suite apps, USB image, VDI/OVA/VBoxVM, ISO/VMware/QCOW2
cmake --preset linux-full
ninja -C build/linux-full
```

### 3. Run Host Tests & Audits
```bash
ctest --test-dir build/linux-full --output-on-failure
bash scripts/test_msvc_compat.sh
bash scripts/test_amigawork_host.sh
python3 scripts/audit_ndk32_lvos.py
python3 scripts/audit_amigados.py
python3 scripts/audit_devices_handlers.py
python3 scripts/audit_prefs.py
python3 scripts/audit_arexx.py
python3 scripts/audit_wb_disk.py
python3 scripts/audit_pascal_sdk.py
```

### 4. Test in QEMU (Linux)
```bash
cp /usr/share/OVMF/OVMF_VARS_4M.fd /tmp/OVMF_VARS_test.fd
qemu-system-x86_64 -machine q35 -m 2048M -smp 4 \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -drive if=pflash,format=raw,file=/tmp/OVMF_VARS_test.fd \
  -vga std -device qemu-xhci,id=xhci \
  -device usb-kbd,bus=xhci.0 -device usb-tablet,bus=xhci.0 \
  -drive id=usb0,if=none,format=qcow2,snapshot=on,file=build/linux-full/AmigaOS68k-Workbench32.qcow2 \
  -device usb-storage,bus=xhci.0,drive=usb0 \
  -netdev user,id=net0 -device e1000e,netdev=net0 \
  -audiodev none,id=snd0 -device ich9-intel-hda -device hda-duplex,audiodev=snd0 \
  -serial stdio
```

> **Sound:** `-audiodev none` is a muted backend. For audible AHI / MultiView / Prefs test sounds replace it with a real host backend:
> Linux `-audiodev pipewire,id=snd0` (or `pa,id=snd0` / `alsa,id=snd0`), macOS `-audiodev coreaudio,id=snd0`, Windows `-audiodev dsound,id=snd0` (or `sdl,id=snd0`).
> The guest always exposes an Intel HDA codec (`ich9-intel-hda` + `hda-duplex,audiodev=snd0`). Use `-audiodev wav,id=snd0,path=out.wav` to capture the output to a file.

---

## Windows Testing & Building

### Quick Testing on Windows (Bundled QEMU ZIP — No Install Required)
Download `AmigaOS68k-Workbench32-Windows-QEMU.zip` from the Google Drive **AmI x64** folder alongside the X64 images, extract it, and double-click **`run.bat`**.
- Optional flags: `run.bat --snapshot` (discard disk writes on exit), `run.bat --serial` (show serial console), `run.bat --mem 4096M`, `run.bat --whpx` (enable Windows Hypervisor acceleration with TCG fallback).

### Building with Visual Studio 2022 / 2026
See [`docs/BUILD_WINDOWS_VS.md`](docs/BUILD_WINDOWS_VS.md) for `vs2022-msvc-host` (native MSVC x64 host tests + Win64 JIT), `vs2022-clang-uefi`, and `vs2022-wsl-full` presets.

---

## PDF User Guides & Technical Reference Manuals (`docs/pdf/` & `SYS:Documentation/PDF/`)

1. [`01_AiX_ROM_and_Shell_Guide.pdf`](docs/pdf/01_AiX_ROM_and_Shell_Guide.pdf) — AmI x64 Rom v.07, Boot, MC68060, `SetCPU`, High-Mem/`RAD:`, Dual-ABI & AmI x64 Shell (107 AmigaDOS commands)
2. [`02_AiXBench_Desktop_and_Themes_Guide.pdf`](docs/pdf/02_AiXBench_Desktop_and_Themes_Guide.pdf) — AmI x64 v0.7 Desktop, 13-Theme Engine, AmiDock, 16 Commodities, 30+ Prefs & Toolbars
3. [`03_GNU_Compilers_and_NDK_Guide.pdf`](docs/pdf/03_GNU_Compilers_and_NDK_Guide.pdf) — GNU 13.3.0 (C/C++/Fortran/Obj-C/Obj-C++), Host Cross (M2/Ada), Binutils/GDB & NDK 3.2R4
4. [`04_Pascal_and_Editors_Guide.pdf`](docs/pdf/04_Pascal_and_Editors_Guide.pdf) — Borland Pascal 7 / Free Pascal, `BP7IDE`, 45 Units & All Text/Code Editors
5. [`05_AiXDev_IDE_and_Converter_Guide.pdf`](docs/pdf/05_AiXDev_IDE_and_Converter_Guide.pdf) — `AmI x64 Dev 1.0` Unified IDE & `amigaconv` (7 Legacy Amiga C/C++ Toolchains)
6. [`06_Internet_Web_and_AmigaWork_Guide.pdf`](docs/pdf/06_Internet_Web_and_AmigaWork_Guide.pdf) — `AmigaWeb 2.0`, `AminetSearch`, `AmiWork`, `AmigaPDF 2.0`, `AmI x64 Help 1.0`, `GDRIVE:` & Roadmap
7. [`07_System_Tools_Utilities_and_Media_Guide.pdf`](docs/pdf/07_System_Tools_Utilities_and_Media_Guide.pdf) — System Tools, Utilities, `Say` (Klatt-80 5-formant), `MultiView` & 171 DataTypes
8. [`08_Hardware_Graphics_Audio_Print_Scan_Guide.pdf`](docs/pdf/08_Hardware_Graphics_Audio_Print_Scan_Guide.pdf) — RTG, BOBs/Blitter, GPU Accel, AHI, USB-MIDI, Print/Scan, Install & VM Formats
9. [`09_Standard_Libraries_and_Devices_Reference.pdf`](docs/pdf/09_Standard_Libraries_and_Devices_Reference.pdf) — Standard AmigaOS 3.1/3.2 Libraries (85 FD / 1,201 LVOs), 39 ReAction Classes, MUI (17 MCCs) & 30 Devices
10. [`10_Custom_Libraries_Handlers_and_Extensions_Reference.pdf`](docs/pdf/10_Custom_Libraries_Handlers_and_Extensions_Reference.pdf) — Extension Libraries, `SYS_AMIGA_LVO`, 103 Aminet `.library` Ports, 18+ Handlers & 7 `.kmod`s

---

## License & Acknowledgements

This project is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see the full license text in [`LICENSE`](LICENSE).

All incorporated, adapted, and build-time upstream software, libraries, fonts, and technical standards are acknowledged in full in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md), including:

- **Application Suites:** **KarlSheldon** MC68060 suite — `AiWriter` (`FinalWritter`), `AmigaBasic`, `AiSheet`, `AiPage`, `Ai-Basic` (`ABasiC`), and `AmiGimp` (MIT License); **AmigaWork** suite (MIT License); **MuJS 1.3.12** / `AmiJS` (ISC License, Artifex Software); **Aerion** email client (adapted from [`hkdb/aerion`](https://github.com/hkdb/aerion)).
- **AmigaWeb 2.0 Upstream Libraries:** `Mbed TLS 3.6.2` (Apache-2.0 / GPL-2.0+), `Brotli 1.1.0` (MIT), `nghttp2 1.64.0` (MIT), `libcurl 8.11.1` (curl/MIT-like), `Lexbor 2.4.0` (Apache-2.0), `libpng 1.6.44` (libpng), `libjpeg-turbo 3.0.4` (IJG/BSD-3/zlib), `libwebp 1.4.0` (BSD-3), `FreeType 2.13.3` (FTL/GPL-2.0+), `QuickJS-NG 0.8.0` (MIT), `Wasm3 0.5.0` (MIT), `Lua 5.4.7` (MIT), `NanoSVG` (zlib).
- **GNU Toolchain, POSIX & Graphics:** `GCC 13.3.0`, `glibc 2.39`, `Binutils 2.42`, `GDB 14.2`, `GNU Make`, `Bash`, `Coreutils`, `wget`, `ncurses 6.5`, `Git 2.47.1`, `OpenSSL 3.0.15`, `Mesa 3D`, `zlib`, `bzip2`, `xz`, `Perl 5.38.2` (GPL-3.0 / LGPL-2.1 / GPL-2.0 / Apache-2.0 / MIT per upstream).
- **Typography:** **Google Web Fonts Pack** (SIL OFL 1.1 / Apache-2.0 / Ubuntu Font License); **Liberation** & **DejaVu** (OFL / Bitstream Vera); **Microsoft TrueType Core Fonts for the Web** (installed locally via `scripts/install_web_fonts.sh` under Microsoft's EULA — *not* redistributed in Git).
- **Specifications & Standards:** Clean-room reimplementations targeting documented **AmigaOS NDK 3.2R4**, **EA IFF 85 (1987)**, **POSIX / IEEE 1003.1**, **IEEE 802.11i (WPA/WPA2)**, **Bluetooth L2CAP/HIDP**, **SANA-II Rev 3**, **CyberGraphX**, **MUI**, **ClassAct/ReAction**, **Warp3D**, **AmiSSL**, **UEFI 2.x**, **X11R7**, and **Wayland** specifications. No copyrighted AmigaOS/Kickstart/Workbench ROM binaries are included.
- **Host-Staged Aminet Applications (`SYS:AminetApps/`):** 12 full m68k apps staged into individual hard-drive folders (22.09 MiB extracted, **0 B in ROM**, *not* committed to Git — fetch via `scripts/fetch_aminet_apps.py`): `AddBase`, `AmigaBase 2.6`, `AnalytiCalc 25.03B`, `FileX 2.7a`, `JanoEditor 1.01d`, `MCAmiga 1.1`, `Scout 3.6`, `AmigaMARK 1.1`, `MysticView 1.07`, `AmiDraw 0.04 beta`, `HippoPlayer 2.45`, and `AmiFire 0.9.704`.
- **Bundled Test Runner:** The Windows QEMU ZIP bundles upstream **QEMU** (`qemu-system-x86_64`) under GPL-2.0 (see `qemu/COPYING`).

*All trademarks (`Amiga`, `Kickstart`, `Workbench`, `AmigaDOS`, `ARexx`, `Microsoft`, `Windows`, `Apple`, `Mac`, `Raspberry Pi`, `Google`) belong to their respective owners.*

## AiProText

Included in `SYS:Apps`: a ProText-style editor (split screen, tab ruler, ribbon + toolbar, inline spell check, syntax highlighting, ARexx, .txt/.asc/.rtf/.doc, print layout). See `apps/suite/AiProText/docs/AiProText.md`. Inspired by Arnor ProText; no code copied.
