# Manual 08: Hardware, Graphics, Audio, Print, Scan & Install Guide

> **AmI x64 v0.7 Documentation Suite** | **Manual 08 of 10** | **Coverage:** RTG, BOBs/Blitter, GPU Accel, AHI, USB-MIDI, Print/Scan, USB/VM Install.

## 1. RTG Graphics, BOBs/GELs & Upgraded Blitter

- **Picasso96 & CyberGraphX RTG:** Full 28-LVO `Picasso96API.library` v2.40 and 22-LVO `cybergraphics.library` v41.20 supporting 32-bit ARGB, 16-bit, 8-bit, and classic planar Amiga screenmodes (`PAL`, `NTSC`, `Multiscan`, `A2024`, `VESA`, `RTG`).
- **BOBs / GELs / AnimOb Engine (`m68k_kernel/gui/gels_bobs_engine.c`):** Exact NDK 3.2 `VSprite`, `Bob`, `DBufPacket`, `GelsInfo`, `AnimComp`, and `AnimOb` structs with `InitGels`, `InitMasks`, `AddBob`/`RemIBob` (`SAVEBACK`), `SortGList`, 2-pass `DrawGList`, pixel-accurate `DoCollision`, and `Animate`. Supports `VSF_RTG_ARGB32` for 32-bit color sprites/BOBs.
- **Upgraded Blitter (`graphics.library`):** ECS/AGA `BLTSIZV`/`BLTSIZH`, Inclusive/Exclusive Area Fill, Hardware Line Mode, `BLTZERO`, `BltBitMapMask` (plane mask), `BltClear`, `BltPattern`, `QBlit`/`QBSBlit`, and `ClipRect`-aware `BltMaskBitMapRastPort`.

## 2. Hardware GPU Acceleration & PAT Write-Combining

The x86_64 microkernel sets **`PAT4=WC` (`MSR 0x277`)** and remaps up to 64 MiB of GOP/VRAM as write-combining (`vmm_map_wc()`), delivering dramatic RTG blit speedups. Three vendor-specific `.kmod` drivers register automatically via PCI class `0x03`:

| Driver Module | Supported Hardware | Encoder Pipeline |
|---|---|---|
| **`gfx_rtg.kmod` v2.0** | Generic GOP / QEMU Bochs / VMware SVGA II | PAT-WC + 64-bit paired-pixel fill/copy/bswap |
| **`gpu_intel.kmod`** | Intel GMA / HD / Iris / Xe / Arc (Gen4–Xe2) | BCS blitter command packets |
| **`gpu_amd.kmod`** | AMD Radeon R300 / GCN / RDNA1–4 / APU | SDMA / RBBM blitter packets |
| **`gpu_nvidia.kmod`** | NVIDIA GeForce / RTX (NV04–Blackwell) | `PMC_BOOT_0` + NV2D engine packets |

Guest programs query and accelerate fills/blits through paravirtual `PV_FB_GPU_*` (`CMD 8..12`) and POSIX `amiga_gpu_ctl()` (`SYS_AMIGA_LVO` op `38`).

## 3. Audio (`ahi.device` v6.6) & USB-MIDI 1.0

- **AHI v6.6:** Supports Intel HDA (`DEVS:AHI/intelhda.audio`) and AC'97 (`audio_ac97.kmod`), 32-channel fixed-point mixer, echo/master volume DSP, all 20 low-level LVOs, 15 AHIsub LVOs, and **input sampling (`CMD_READ`)** via a 32 KiB S16LE capture ring buffer. Configure in `SYS:Prefs/AHI` and `SYS:Prefs/Sound`.
- **USB-MIDI 1.0 (`midi.device` v40.1, `camd.library` v40.1):** All 34 CAMD LVOs (`-30..-228`), USB-MIDI IN/OUT/THRU routing (`usbmidi.in.0`/`out.0`/`thru.0`), SysEx transfers, and a built-in integer polyphonic GM synthesizer for `MIDI` DataType playback in `MultiView`. Configure in `SYS:Prefs/MIDI`.

## 4. Printing System (Preview & Output Requester)

**Every print path opens a modeless Print Preview & Output Settings Requester** before sending output:

- **Default Driver:** Clean-room **Graphics PDF 1.4** (`printer_pdf.c`) with `/RunLengthDecode` compression, A4/Letter/Fanfold, Portrait/Landscape, Auto-RGB/Gray8/Mono1, and dithering options.
- **Vendor Drivers (`m68k_kernel/printer/printer_vendors.c`):** Native **Epson** (ESC/P2, ESC/P-R), **HP** (PCL3/5/6), and **Canon** (BJ/BJL) over **USB** and **WiFi (network IP)**.
- **Configuration & Tools:** `SYS:Prefs/Printer`, `SYS:Prefs/PrinterGfx`, `SYS:Prefs/PrinterPS`, `SYS:Tools/PrintFiles`, `SYS:Tools/PrintPreview`, `SYS:Tools/CMD`, `SYS:Tools/InitPrinter`.

> **WiFi Note:** WiFi printers and scanners are accessed over IP through your Ethernet/bridged LAN interface (or QEMU SLIRP user networking). Native 802.11 radio/WPA3 firmware drivers are not included.

## 5. Scanning System (`scanner.device` v40.1)

Native drivers for **Canon**, **HP**, and **Epson** USB and WiFi (`eSCL` / `BJNP-Scan`) scanners:

- **Preferences:** `SYS:Prefs/Scanner` selects vendor, transport (USB/WiFi IP), DPI (`75`–`600`), and default paper size.
- **Default `Scanner` App (`SYS:Tools/Scanner`):**
  - Scan in **Black & White**, **Grayscale**, or **Colour**.
  - Live **Preview** & **Crop** rectangle controls + **Output Scale** (width x height in pixels).
  - Save directly to **any DataType-supported picture format** (`ILBM`, `PNG`, `BMP`, `JPEG`, `GIF`, `WebP`, `TGA`, `PNM`, `QOI`, `TIFF`).
  - **Copy Direct** to chosen printer (invoking Print Preview requester).
  - **Scan to PDF Direct** generating a clean ISO 32000-1 PDF 1.4 document.

## 6. Installation, Release Formats & Building

| Release Artifact | Target Platform | Quick Launch |
|---|---|---|
| `AmigaOS68k-AmigaDOS-USB.img` | Bare-metal UEFI USB / HDD | `dd if=AmigaOS68k-AmigaDOS-USB.img of=/dev/sdX bs=4M conv=fsync` |
| `AmigaOS68k-Workbench32.iso` | Hybrid UEFI Live CD/ISO | Boot directly in UEFI VM or burn/write in DD mode |
| `AmigaOS68k-Workbench32.vdi` | VirtualBox Disk | Attach to SATA/AHCI controller, enable EFI |
| `AmigaOS68k-Workbench32.ova` | VirtualBox Appliance | `File -> Import Appliance...` |
| `AmigaOS68k-Workbench32-VBoxVM.zip` | Ready VirtualBox VM | Extract & open `.vbox` |
| `AmigaOS68k-Workbench32-VMware.zip` | VMware Workstation/Fusion/ESXi | Extract & open `.vmx` |
| `AmigaOS68k-Workbench32.qcow2` | QEMU / KVM / Proxmox | Boot with OVMF + `-vga vmware` or `-device virtio-vga` |

**Windows Visual Studio 2022/2026:** Open the repository via CMake presets (`vs2022-msvc-host` for host tests/tools or `vs2022-wsl-full` for full OS image builds). See `docs/BUILD_WINDOWS_VS.md` for details.
