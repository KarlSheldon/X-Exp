# Manual 07: System Tools, Utilities & DataTypes v47.4 Guide

> **AmI x64 v0.7 Documentation Suite** | **Manual 07 of 10** | **Coverage:** All `SYS:System/`, `SYS:Utilities/`, `SYS:Tools/` apps + **120** DataTypes.

## 1. System & Diagnostic Tools (`SYS:System/` & `SYS:Tools/`)

| Application | Drawer | Function & Mode |
|---|---|---|
| **`SysSpeed 1.0`** | `SYS:Tools/` | 7-suite benchmark (`CPU MIPS`, `FPU MFLOPS`, `Mem R/W/Copy`, `RTG Blit`, `Disk Seq R/W`) vs A500..A4060 baselines; ARexx `SYSSPEED.1` |
| **`ShowConfig`** | `SYS:Tools/` | Displays CPU, FPU, MMU, Kickstart/WB compat versions, Exec/POSIX/HighMem RAM, AutoConfig boards, GPU |
| **`KModCtl`** | `SYS:Tools/` | Persistent GUI displaying all 7 loaded x86_64 microkernel `.kmod` drivers with live Refresh |
| **`NoFastMem` / `FastMemFirst`** | `SYS:System/` | Memory allocation priority GUIs & CLI commands reporting Exec & POSIX pools |
| **`RexxMast`** | `SYS:System/` | ARexx server control GUI displaying live status & registered message ports |
| **`Find`** | `SYS:System/` | Scrollable file/text finder (up to 64 hits) |
| **`CLI` / `Shell`** | `SYS:System/` | Launches **AmI x64 Shell** console window |

## 2. Disk, Partition & Archive Tools

| Application | Drawer | Function |
|---|---|---|
| **`HDToolBox`** | `SYS:System/` | Partition & RDB manager for AHCI/NVMe/USB/SCSI disks |
| **`HDInstall`** | `SYS:System/` | Persistent GUI installer to clone/install AmI x64 onto an internal hard drive |
| **`HDBackup`** | `SYS:Tools/` | GUI archive backup/verify utility (`Tar cf` / `Tar tf`) |
| **`DiskDoctor`** | `SYS:System/` | Volume consistency & `.info` icon header validator/repairer (GUI + CLI) |
| **`DiskCopy`** | `SYS:System/` | Track-by-track volume/image copier |
| **`Format`** | `SYS:System/` | Initializes `PFS3`, `FFS`, or `FAT32` volumes |
| **`DiskImage`** | `SYS:Tools/` | GUI helper for mounting/unmounting `.adf`, `.adz`, `.hdf`, `.iso`, `.bin/.cue`, `.img` |
| **`UnArc`** | `SYS:Utilities/` | GUI extractor for `.zip`, `.lha`/`.lzh`, `.7z`, `.tar*`, `.gz`, `.bz2`, `.xz`, `.rar` |
| **`Installer`** | `SYS:Utilities/` | Standard AmigaOS Installer script runner |

## 3. Fonts, Graphics, Desktop & Hardware Utilities

| Application | Drawer | Function |
|---|---|---|
| **`Intellifont` / `FixFonts`** | `SYS:System/` | Manage Compugraphic Intellifont outlines (`CGTimes`, `CGTriumvirate`, `LetterGothic`) & rebuild `.font` tables |
| **`FontViewer`** | `SYS:Tools/` | Preview Bitmap (11 families), Intellifont (3), TrueType (16), OpenType (4), and WOFF (1) fonts |
| **`IconEdit`** | `SYS:Tools/` | Pixel editor for Amiga planar & GlowIcons `.info` files |
| **`KeyShow`** | `SYS:Tools/` | Interactive visual keyboard layout viewer (26+ `AMKM` keymaps) |
| **`Colors`** | `SYS:Tools/` | Quick Workbench palette inspector |
| **`Clock`** | `SYS:Utilities/` | Analog/digital desktop clock (ARexx `CLOCK.1`) |
| **`Calculator`** | `SYS:Tools/` | Workbench calculator (ARexx `CALCULATOR.1`) |
| **`Say`** | `SYS:Utilities/` | Klatt-80 5-formant cascade/parallel speech synthesizer (`narrator.device` v37.7, 16 kHz, Male/Female, Natural/Robotic, ARPAbet view) |
| **`MultiView`** | `SYS:Utilities/` | Universal DataTypes viewer for all 120 formats (ARexx `MULTIVIEW.1`) |
| **`AmigaGuide`** | `SYS:Utilities/` | Hypertext `.guide` browser with retrace history (ARexx `AMIGAGUIDE.1`) |
| **`CMD`** | `SYS:Tools/` | Redirect/capture parallel & serial printer output to file (GUI) |
| **`InitPrinter`** | `SYS:Tools/` | Reset & initialize printer device state (GUI) |
| **`PrintFiles` / `PrintPreview`** | `SYS:Tools/` | File printing & pre-print preview/output settings requester |
| **`Scanner`** | `SYS:Tools/` | Canon/HP/Epson B&W & Colour scanner app (preview, crop, scale, copy, Scan-to-PDF) |
| **`PrepCard`** | `SYS:Tools/` | PCMCIA/`carddisk.device` status & preparation GUI |
| **`Lacer`** | `SYS:Tools/` | Interlace / monitor display toggle GUI |
| **`GraphicDump`** | `SYS:Tools/` | Dump active screen/window graphics to printer |

## 4. DataTypes v47.4 Complete Format Matrix (120 `.datatype` Files)

`datatypes.library` v47.4 registers **113+ decoders** backed by **120 `.datatype` classes** in `SYS:Classes/DataTypes/`, viewable via `MultiView` or inspected via `DTInfo <file>`.

| Platform / Family | Formats Supported |
|---|---|
| **Images & Documents** | `ILBM`/`IFF`, `PNG`, `BMP`, `JPEG`, `GIF` (incl. GIF89a anim), `WebP`, `TGA`, `PNM` (`PBM`/`PGM`/`PPM`), `QOI`, `ICO`, `PDF 1.4`, `TIFF`, `CUR`/`ANI`, `WMF`/`EMF`, `XPM`/`XBM`, `ASCII`, `AmigaGuide`, `Markdown`, `Office` (`DOCX`/`XLSX`/`PPTX`/`RTF`), `SQLite`, `CSV`, `YAML` |
| **Audio & Speech** | `8SVX`, `16SV`/`MAUD`, `WAV` (PCM/ADPCM), `AIFF`, `AU`, `MP3`, `MP2`, `FLAC`, `OGG`/`Opus`, `MIDI`/`RMID` (GM synth), `MOD`/`MED`/`S3M`/`XM`/`IT`, `CAF`, `VOC`, `SID`, `YM`/`SNDH` |
| **Video & Animation** | `ANIM`, `AVI` (MJPEG), `MPEG-1`, `MP4` (H.264 baseline), `WebM`, `FLI`/`FLC` |
| **Web Formats** | `HTML`, `CSS`, `JavaScript`, `JSON`, `XML`/`RSS`/`Atom`, `SVG`/`SVGZ`, `WOFF`, `WOFF2`, `Brotli`, `WASM`, `MHTML` |
| **Archives & Disk Images** | `ZIP`, `7z`, `GZip`, `BZip2`, `XZ`, `Tar`, `LHA`/`LZH`, `LHZ`, `RAR` (4/5), `ADF`, `ADZ`, `HDF`, `ISO` (9660/Joliet/RR), `BIN`/`CUE`, `IMG`/`IMA`, `DMS`, `XPK`, `VHD`/`VMDK`/`VDI`, `DMG` |
| **Amiga Retro** | `ACBM`, `AmigaIcon`/`GlowIcon`, `FTXT`, `Hunk` (`0x03F3`), `AmigaFont`, `SMUS`/`DR2D` |
| **Atari** | `DEGAS` (`PI1-3`/`PC1-3`), `NEOchrome`, `GEM IMG`/`XIMG`, `ST`/`MSA`/`STX`, `ATR`/`XEX`, `TOS` (`0x601A`), `ARC`/`ZOO`/`ARJ` |
| **Apple Mac** | `PICT` v1/v2, `MacPaint`, `ICNS`, `MacBinary`/`SIT`/`HQX`, `Mach-O`, `PLIST` (`bplist00`/XML), `Resource Fork`/AppleDouble |
| **Commodore** | `Koala`/`ArtStudio`, `D64`/`D71`/`D81`, `T64`/`TAP`, `PRG`/`P00`/`CRT`, `PETSCII`, `LNX` |
| **MS-DOS / Windows / Linux** | `PCX`, `ANSI`/`NFO`/`DIZ`, `MZ`/`LE`/`COM`, `dBASE`/`WordPerfect`, `CAB`/`PAK`/`WAD`, `PE32`/`PE32+`/`NE`, `OLE2` CFBF, `LNK`/`CHM`/`HLP`/`INI`, `ELF32`/`64`, `DEB`/`ar`, `RPM`, `CPIO`, `Zstd`/`LZ4`/`LZMA`, `man`/`desktop`/`diff`/`sh` |
