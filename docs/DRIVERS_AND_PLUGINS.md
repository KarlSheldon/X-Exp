# Drivers, Plugins, Monitors & Filesystems

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

## Host x86_64 Microkernel Modules (`.kmod`)

Loadable bare-metal x86_64 hardware drivers live on the FAT32 ESP at `\boot\kmods\*.kmod` (`sample_drv.kmod`, `gfx_rtg.kmod`, `audio_ac97.kmod`, `printer_spool.kmod`).

Compile a `.kmod` module using Clang:
```sh
clang --target=x86_64-unknown-elf -ffreestanding -mno-red-zone \
      -mno-sse -mno-sse2 -mno-mmx -mgeneral-regs-only -fno-pic \
      -fno-stack-protector -O2 -Wall -Ihost_ukernel/include \
      -c my_drv_kmod.c -o my_drv.kmod
```
See `NDK:Include_H/amigaos68k/kmod.h` and `host_ukernel/drivers/kmods/` for the descriptor ABI (`magic = 'KMOD'`, `api_version = 1`).

## User-Facing AMPL OS Plugins (`SYS:Plugins/*.plugin`)

AMPL plugins extend AmigaDOS commands, DataTypes, and ARexx functions without recompiling Kickstart:
```ini
AMPL
NAME=HelloCmd
VERSION=1.0
KIND=DOS
CMD=HelloPlug
EXEC=Echo "[Plugin HelloCmd] Dynamic AMPL DOS plugin active!"
```
Supported `KIND` values: `DOS`, `DATATYPE`, `AREXX`.

## Monitor Drivers & VESA Modes (`DEVS:Monitors/`)

Active monitor definitions are loaded by `LoadMonDrvs` from `SYS:Devs/Monitors/`:
- `RTG_GOP` (`0x50001000`): 640×480, 800×600, 1024×768, 1280×720 (32-bit ARGB)
- `VESA` (`0x50011000`): 320×200 through 1920×1080 FHD (`0x5001112C`)
- `PAL`, `NTSC`, `Multiscan`, `DblPAL`, `DblNTSC` (with authentic 4:3 aspect, scanlines, interlace flags)

Optional monitors reside in `SYS:Storage/Monitors/` (`Euro36`, `Euro72`, `Super72`, `A2024` mono, `VGAOnly`). Copy to `DEVS:Monitors/` to activate.

## Default Graphics PDF 1.4 Printer Driver

Configured via `SYS:Prefs/Printer` (persisted as EA IFF-85 `FORM PREF / PRNT` in `ENVARC:Sys/printer.prefs`):
- Supports Colour (`AUTO_RGB`, `FORCE_RGB`), Monochrome Gray8, and 1-bit B&W (`BAYER`, `THRESHOLD`, `HALFTONE` dithers).
- Outputs named PDF 1.4 files (default `/tmp/PrintSpool/output.pdf`) with integrated `PrintPreview`.
- CLI tools: `PrintFiles`, `GraphicDump`, `InitPrinter`, `PrintPreview`, `PrinterPrefs`.

## USB-MIDI 1.0 & CAMD (`DEVS:MIDI/usbmidi`)

Class `0x01`/SubClass `0x03` USB-MIDI 1.0 host driver with `virtual-usb-midi` fallback under QEMU, bridged via `PV_MIDI` (`0xFF00A000`) to `midi.device` v40.1 and `camd.library` v40.1 (clusters `usbmidi.in.0`, `usbmidi.out.0`, `usbmidi.thru.0`, `in.0`, `out.0`).
- Supports MIDI IN/OUT/THROUGH routing, SysEx, loopback, `SYS:Prefs/MIDI`, `MidiCtl`, `MidiPlay`, and the `MIDI` DataType (`MThd`/`RMID`). See `docs/MIDI_DRIVER.md`.

## Canon, HP & Epson USB / WiFi Scanners (`DEVS:Scanners/`)

Class `0x06` (Still Image) + vendor Class `0xFF` (`0x04B8` Epson, `0x03F0` HP, `0x04A9` Canon) USB bulk driver with `virtual-usb-scanner` fallback under QEMU, bridged via `PV_SCAN` (`0xFF00B000`) to `scanner.device` v40.1.
- Supports WiFi eSCL AirScan (HTTP/XML + mDNS `_uscan._tcp.local`) and Canon BJNP-Scan (`8612`) over Ethernet/bridged LAN, 10 `GID_PICTURE` DataType encoders (`PNG`/`JPEG`/`BMP`/`ILBM`/`GIF`/`WebP`/`TGA`/`PNM`/`QOI`/`ICO`), crop & exact pixel scaling, direct Scan-to-PDF, and Copy-to-Printer with pre-print requester. See `docs/SCANNER_DRIVERS.md`.

## Filesystems & Virtual Mountable Containers

Native partition/filesystem drivers:
- **Amiga:** `PFS3` (primary system disk), `OFS`, `FFS` (full R/W including `T_LIST` extension blocks for files > 36 KiB).
- **PC / Linux / Apple:** `FAT12`, `FAT16`, `FAT32`, `exFAT`, `NTFS`, `ext2`/`ext3`/`ext4`, `HFS+`.
- **Optical:** `ISO 9660` with `Joliet` (UCS-2BE long filenames) and `Rock Ridge` (`NM`/`PX`).
- **Archives:** Virtual `ArchiveFS` (`FS_TYPE_ARCHIVE = 16`).

Mount or inspect any supported disk image or archive from AmI x64 Shell:
```sh
Mount SYS:Samples/floppy_demo.adf
Mount SYS:Samples/cdrom_demo.iso
Mount SYS:Samples/cdrom_raw.cue
Mount SYS:Samples/pack_demo.7z
Dir IMG0:
Type IMG0:README.TXT
Unmount IMG0:
```
R/W persistence works directly on `.adf`, `.hdf`, and `.img` files; `.adz`, `.iso`, `.bin`/`.cue`, and archives mount read-only. Double-clicking containers in Workbench opens `SYS:Utilities/UnArc` (with **Mount Vol**, **Extract**, and **Pack→ZIP** controls), and mounted virtual volumes automatically appear as disk icons on the Workbench desktop!

## CLI Compression & DataType Commands

| Command | Action |
| --- | --- |
| `DTInfo <file>` | Probe file DataType group, codec, dimensions, sample rate, archive or disk-image metadata |
| `Zip` / `UnZip` | Create / list / extract DEFLATE `.zip` archives |
| `7z` | Create (`7z a`) / list (`7z l`) / extract (`7z x`) `.7z` archives (LZMA/LZMA2 read, Copy write) |
| `LHA` | Create (`LHA a`) / list (`LHA l`) / extract (`LHA x`) `.lha`/`.lhz` archives |
| `Rar` / `UnRar` | Create (RAR5 Store) / list / extract `.rar` archives |
| `GZip` / `GunZip` | Compress / decompress `.gz` |
| `BZip2` / `BunZip2` | Compress / decompress `.bz2` (BWT+MTF+Huffman) |
| `XZ` / `UnXZ` | Compress / decompress `.xz` (LZMA2) |
| `Tar` | Create / list / extract `.tar`, `.tar.gz`, `.tar.bz2`, `.tar.xz` |
| `Mount` / `MountImage` / `Unmount` / `Dismount` | Mount and unmount disk images & archive containers |
