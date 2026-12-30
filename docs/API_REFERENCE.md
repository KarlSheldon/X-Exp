# AmI x64 v0.7 API Reference (AmigaOS 3.1/3.2 Compatible)

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

## Core Kickstart & Workbench Libraries (ROM-Resident)

All NDK headers in `NDK:Include_H/proto/*.h` work with upstream `m68k-linux-gnu-gcc` 13.3.0 via the `__amiga_lvo_call()` trampoline (no Bebbo register-asm pointer casts required).

| Library | Key Capabilities |
| --- | --- |
| `exec.library` v40+ | Tasks, memory pools, `AllocMem`/`FreeMem`, `MsgPort`, `PutMsg`/`GetMsg`, Semaphores, `OpenLibrary`/`CloseLibrary`, `OpenDevice`/`DoIO` |
| `dos.library` v40+ | File I/O, Locks, `Examine`/`ExNext`, `ReadArgs`, `RunCommand`, `SystemTagList`, `LoadSeg`/`UnLoadSeg`, `PutStr`/`Printf`, local/global vars |
| `intuition.library` v40+ | Screens, Windows, Gadgets, Menus, IDCMP events, ReAction/BOOPSI classes, `EasyRequestArgs` |
| `graphics.library` v40+ | `BitMap`, `RastPort`, Blitter/ARGB alpha blits, text rendering, ModeID display database (RTG, VESA, PAL, NTSC, Multiscan, A2024) |
| `layers.library` v40+ | Smart/simple clipping regions, `CreateUpfrontLayer`, `WhichLayer`, `LAYERHIDDEN`, z-order swap |
| `utility.library` v40+ | `TagItem` traversal (`FindTagItem`, `NextTagItem`, `GetTagData`), `Stricmp`, 32-bit math, dates, Hooks |
| `datatypes.library` v47.2 | `ObtainDataTypeA`, `NewDTObjectA`, `DisposeDTObject`, `GetDTAttrsA`, modern media/archive/disk-image decoders & writers |
| `icon.library` v44+ | Classic planar + OS 3.5+ GlowIcons (`FORM ICON` ARGB), ToolTypes, DefIcons |
| `diskfont.library` / `bullet.library` | 4 font engines: Amiga Bitmap (`.font`/DFH), Compugraphic Intellifont (`CGI2`), TrueType (`.ttf`/`.ttc`), OpenType CFF / WOFF 1.0 |
| `gadtools.library` / `asl.library` | Classic gadgets, menus, file/font/screenmode requesters |
| `commodities.library` v47.2 | All 28 NDK 3.2R4 LVOs (`-30..-204` incl. `-186/-192/-198`), full RKRM `ParseIX`/`MatchIX`, `CxMsg` routing, `InvertKeyMap`/`AddIEvents`, 16 WB + Aminet-inspired commodities |
| `amigaguide.library` | Hypertext `.guide` parsing, node linking, retrace history |
| `locale.library` / `keymap.library` | IFF `FORM CTLG` `.catalog` loading (`OpenCatalogA`, `GetCatalogStr`), keyboard maps |
| `iffparse.library` | EA IFF-85 streaming parser & writer (`FORM`, `PREF`, `PRNT`, `CTLG`, `ILBM`, `8SVX`) |
| `workbench.library` / `rexxsyslib.library` | AppIcons, AppWindows, ARexx `RexxMsg` & `Argstring` IPC |
| `bsdsocket.library` | BSD TCP/IP sockets (`socket`, `connect`, `send`, `recv`, `WaitSelect`) |
| `cybergraphics.library` v41.20 | All 22 CyberGraphX RTG LVOs (`IsCyberModeID`, `BestCModeIDTagList`, `AllocCModeListTagList`, `LockBitMapTagList`, `ReadPixelArray`/`WritePixelArray`, `ScalePixelArray`, `WriteLUTPixelArray`, `DoCDrawMethodTagList`, `ExtractColor`) |
| `Picasso96API.library` v2.40 / `rtg.library` v40.3994 | All 28 Picasso96 RTG LVOs (`p96AllocBitMap`, `p96LockBitMap`, `p96OpenScreenTagList`, `p96WritePixelArray`/`p96ReadPixelArray`, `p96PIP_OpenTagList` live Workbench PIP windows, `p96GetRTGDataTagList`, `p96GetBoardDataTagList`, `p96EncodeColor`); PicassoIV Zorro III Autoconfig (`2167`/`24`, 16 MiB @ `0x40000000`) |
| `ahi.device` v6.6 / `DEVS:AHI/intelhda.audio` | Device-level (`CMD_WRITE` M8S/M8U/S8S/M16S/S16S/M32S/S32S) & all 20 Low-level LVOs (32-ch fixed-point mixer, pan/vol, master volume/echo DSP, `FORM AHIM` `AHI_LoadModeFile`), plus 15 AHIsub driver LVOs & `ENV:/ENVARC:Sys/ahi.prefs` (`AHIU`/`AHIG`) |
| `camd.library` v40.1 / `midi.device` v40.1 | All 34 CAMD LVOs (`-30..-228`), USB-MIDI 1.0 clusters (`usbmidi.in.0`/`out.0`/`thru.0`, `in.0`/`out.0`), `PutMidi`/`GetMidi`/`PutSysEx`/`GetSysEx`, IN→THRU→OUT routing, `MidiCtl`/`MidiPlay`/`MidiPrefs` |
| `scanner.device` v40.1 | 8 LVOs (`-42..-84`), Canon/HP/Epson USB & WiFi (eSCL/BJNP-Scan) drivers, 10 `GID_PICTURE` encoders, crop/scale, direct Scan-to-PDF, Copy-to-Printer |
| `muimaster.library` v20.68060 | MUI 3.8 / MUI 5 (29 LVOs `-30..-234`), BOOPSI ABI, standard classes, 16 built-in MCCs (`BetterString`, `Textinput`, `NList`, `NListview`, `NFloattext`, `NBalance`, `TextEditor`, `Textinputscroll`, `Busy`, `Lamp`, `Urltext`, `Hyperlink`, `TheButton`, `TheBar`, `TheBarVirt`, `Aboutbox`), disk `.mcc` loader (`MCC_Query`), `MUIPrefs`, `PSI` |
| `highmem.library` v1.0 | Extended PC High-Memory (`PV_HMEM` @ `0xFF00C000`, 12 LVOs `-30..-96`), >4 GiB PC RAM pool, 2032 MiB bank switching (`$80000000`), 16 MiB supervisor aperture (`$F2000000`), pinned Exec Fast RAM, 64-bit extents, user-sized `RAD:` RAM drives (`PFS3`/`FFS`/`FAT32`) |
| `reqtools.library` v38.1436 / `openurl.library` v7.11 / `resource.library` v44.1 | Clean-room requester toolkit, browser/URL dispatch, and ReAction `.resource` UI loader |
| ReAction BOOPSI classes | `window.class`, `requester.class`, `arexx.class`, `images/glyph.image`, and 22 gadgets (`layout`, `button`, `string`, `checkbox`, `chooser`, `listbrowser`, `integer`, `clicktab`, `scroller`, `slider`, `fuelgauge`, `radiobutton`, `space`, `speedbar`, `getfile`, `getfont`, `getscreenmode`, `texteditor`, `page`, etc.) |
| `mathieeedoub*` / `mathffp` | IEEE 754 & Motorola FFP math |

## DataTypes v47.2 Extensions (`<amigaos68k/datatypes_ext.h>`)

- **Pictures (`GID_PICTURE`):** `ilbm`, `png` (incl. indexed+tRNS), `bmp`, `jpeg` (baseline & progressive), `gif` (animated GIF89a → `GID_ANIMATION`), `webp` (VP8L lossless), `tga`, `pnm`, `qoi`, `ico`, `pdf`.
- **Audio (`GID_SOUND`):** `8svx`, `wav` (PCM 8/16/Float, IMA ADPCM), `aiff`, `au`, `mp3` (ID3v2 + ISO 11172-3 Layer III), `mp2`, `flac` (Vorbis comments), `midi` (SMF Format 0/1/2 + RIFF-RMID integer polyphonic GM synth & USB-MIDI streaming; attrs `MDTA_MidiFormat`, `MDTA_MidiTracks`, `MDTA_MidiBPM`, `MDTA_MidiEvents`).
- **Video (`GID_MOVIE`):** `anim`, `avi` (MJPEG+PCM), `mpg` (MPEG-1 Video + MP2 Audio), `mp4` (H.264 Constrained Baseline + MP3).
- **Archives (`GID_ARCHIVE` = `'arch'`):** `zip` (Deflate method 8), `7z`/`.7zip` (LZMA/LZMA2 + Copy writer), `gzip`, `bzip2`, `xz`, `tar` (`.tar`, `.tar.gz`, `.tar.bz2`, `.tar.xz`), `lha` (`-lh0-`, `-lh5-`), `lhz`, `rar` (RAR4/RAR5 Store + RAR5 writer).
- **Disk Images (`GID_DISKIMAGE` = `'disk'`):** `adf` (OFS/FFS), `adz` (gzip ADF), `hdf` (FFS/PFS3/RDB with `T_LIST` > 36 KiB support), `iso` (ISO 9660 + Joliet UCS-2BE + Rock Ridge), `bincue` (raw 2352-byte Mode 1 / Mode 2 XA), `diskimg` (`.img` FAT12/16/32, MBR/GPT).

Query extended disk image attributes via `GetDTAttrsA()`:
- `DIDTA_DiskFormat` (`DTA_Dummy + 0x200`)
- `DIDTA_Filesystem` (`DTA_Dummy + 0x201`)
- `DIDTA_VolumeLabel` (`DTA_Dummy + 0x202`)
- `DIDTA_Sectors` (`DTA_Dummy + 0x203`)
- `DIDTA_SectorSize` (`DTA_Dummy + 0x204`)
- `DIDTA_Partitions` (`DTA_Dummy + 0x205`)
- `DIDTA_MountedDev` (`DTA_Dummy + 0x206`)

## Hybrid POSIX ↔ AmigaOS Bridge (`SYS_AMIGA_LVO` = `#499`)

Header: `<amigaos68k/posix_bridge.h>`, `<amigaos68k/amiga_lvo.h>`, and `m68k_kernel/include/gdrive_ipc.h` (link with `-lamiga_elf`).

| `op` (`d1`) | Constant | Arguments (`d2..d5`) | Returns (`d0`) |
| --- | --- | --- | --- |
| `0` | `AMIGA_LVO_OPENLIB` | `d2=name_uva`, `d3=version` | Library base pointer (or `0`) |
| `1` | `AMIGA_LVO_CLOSELIB` | `d2=lib_base` | `0` |
| `2` | `AMIGA_LVO_CALL` | `d2=lib_base`, `d3=neg_lvo`, `d4=regs14_uva`, `d5=ptr_mask` (`0xFFFFFFFF` = auto) | LVO return `d0` (also written to `regs14[0]`) |
| `3` | `AMIGA_LVO_MOUNT` | `d2=image_uva`, `d3=dev_hint_uva`, `d4=out_dev32_uva` | `0` on success, negative errno on error |
| `4` | `AMIGA_LVO_UNMOUNT` | `d2=dev_uva` | `0` on success, negative errno on error |
| `5` | `AMIGA_LVO_DTPROBE` | `d2=path_uva`, `d3=amiga_dt_info_t_uva` | `0` or `-ENOENT` |
| `6` | `AMIGA_LVO_SYSBASE` | — | `AbsExecBase` pointer |
| `7..15` | Workbench Surface / Downloads / DT ARGB | See `amiga_lvo.h` | Window handle (`>=0`), bytes, or `0`/errno |
| `16` | `GD_IPC_MOUNT` | `d2=gdrive_ipc_mount_t_uva` | `0` on success (`FS_TYPE_GDRIVE=17`) |
| `17` | `GD_IPC_UNMOUNT` | — | `0` on success |
| `18` | `GD_IPC_CLEAR_TREE` | — | `0` on success |
| `19` | `GD_IPC_PUT_NODE` | `d2=gdrive_ipc_node_t_uva` | `0` on success |
| `20` | `GD_IPC_POP_OP` | `d2=gdrive_ipc_op_t_uva` | `1` if op popped, `0` if empty |
| `21` | `GD_IPC_ACK_OP` | `d2=gdrive_ipc_ack_t_uva` | `0` on success |
| `22` | `GD_IPC_STATUS` | `d2=gdrive_ipc_status_t_uva` | `0` on success |
| `23` | `GD_IPC_SET_QUOTA` | `d2=gdrive_ipc_quota_t_uva` | `0` on success |

C wrapper functions in `libamiga_elf.a`:
```c
void *amiga_sysbase(void);
void *amiga_open_library(const char *name, unsigned long version);
void  amiga_close_library(void *lib_base);
int   amiga_mount_container(const char *image_path, const char *dev_hint, char out_dev[32]);
int   amiga_unmount_container(const char *dev_or_path);
int   amiga_dt_probe(const char *path, amiga_dt_info_t *out_info);
```

## Public Extension Headers (`NDK:Include_H/amigaos68k/`)

- `amiga_lvo.h` — `__amiga_lvo_call()`, `amiga_dt_info_t`, `amiga_wb_event_t`, hybrid helpers including `SYS_AMIGA_LVO` ops `7..15` (`amiga_wb_win_open/blit/poll_event/set_title/close`, `amiga_wb_open_file/drawer`, `amiga_downloads_get_dir/set_dir`, `amiga_dt_decode_argb`) and ops `24..26` (`amiga_mem_query`, `amiga_dt_decode_text`, `amiga_wb_print_window`, `amiga_wb_print_file`)
- `datatypes_ext.h` — `GID_ARCHIVE`, `GID_DISKIMAGE`, `DIDTA_*`, `MDTA_Midi*`
- `mount_container.h` — Container mount CLI & `FS_TYPE_ARCHIVE` (`16`)
- `printer_pdf.h` — `amiga_prn_prefs_t`, paper/color/dither constants
- `printer_vendors.h` — Epson/HP/Canon USB & WiFi printer drivers & pre-print preview/requester API
- `scanner_vendors.h` — Canon/HP/Epson USB & WiFi scanner drivers, 10-format picture encoders, PDF & copy API
- `midi_usb.h` — USB-MIDI 1.0 packetizer/parser, `midi.device` commands, CAMD v40.1 structs/tags
- `plugin.h` — AMPL `.plugin` manifest constants
- `kmod.h` — Host x86_64 `.kmod` module descriptor ABI
- `vesa.h` — VESA (`0x5001xxxx`), RTG (`0x5000xxxx`), PAL/NTSC/Multiscan/A2024 ModeIDs
- `highmem.h` — `PV_HMEM` (`0xFF00C000`), `highmem.library` v1.0 bank switching, 64-bit extents, Exec Fast RAM, and `RAD:` RAM drive API
- `posix_bridge.h` — `SYS_AMIGA_LVO` (`499`) opcodes (`0..26`, including `gdrive_ipc.h` `16..23`, `amiga_mem_query` `24`, `amiga_dt_decode_text` `25`, and `amiga_wb_print_window`/`amiga_wb_print_file` `26`)
- `commodities_ext.h` — `struct BrokerCopy`, `COF_ACTIVE`, `CXCMD_LIST_CHG`, and `__amiga_lvo_call()` m68k wrappers for `CopyBrokerList` (`-186`), `FreeBrokerList` (`-192`), `BrokerCommand` (`-198`)

See `docs/WEB_BROWSER_AND_SCRIPTING.md` for `AmigaWeb`, the 13 upstream C web/scripting library ports (`mbedTLS`, `Brotli`, `nghttp2`, `libcurl`, `Lexbor`, `libpng`, `libjpeg-turbo`, `libwebp`, `FreeType 2`, `QuickJS-NG`, `Wasm3`, `Lua 5.4`, `NanoSVG`), the 13 Web Format DataTypes, and `DownloadsPrefs`.

See `docs/MUI_GUIDE.md` for clean-room MUI 3.8 / MUI 5 (`muimaster.library` v20.68060), built-in & disk `.mcc` custom classes, `MUIPrefs`, `PSI`, and NDK Examples 11–12.

See `docs/HIGH_MEMORY.md` for >4 GiB PC RAM discovery, 2032 MiB bank switching, pinned Exec Fast RAM, `highmem.library` v1.0, `HIGHMEM`/`RAD`/`REMRAD`, and `MemPrefs`.

See `docs/GDRIVE_CONNECTOR.md` for the Google Drive System Disk (`GDRIVE:` / `GD0:` / `/mnt/gdrive`, `FS_TYPE_GDRIVE=17`, `/usr/sbin/gdrived`, `MountGDrive`, `GDrivePrefs`, `ENVARC:GDrive/config.ini`).

See `docs/PASCAL_GUIDE.md` for clean-room Borland Pascal 7.0 with Objects (`bpc`/`tpc`), Free Pascal (`fpc`), 16 units, 4 examples, dual `-Tamiga` Hunk / `-Tposix` ELF32 backends, and the classic blue GUI/TUI IDE (`bp`/`fp`).

## NDK 3.2R4 Binary ABI & Native System-Friendly 68k App Compatibility

- **Struct Layout & BPTR Alignment:** 180/180 field offsets across 25 core NDK 3.2R4 structs match verbatim with zero mismatches (guarded by m68k `_Static_assert` checks across `intuition_lib.c`, `dos_lib.c`, and `exec_core.c`).
  - `dos_fh_t` begins with the exact 44-byte NDK `struct FileHandle` prefix (`fh_Port`, `fh_Type`), wired to dedicated `g_dos_con_task` / `g_dos_fs_task` `MsgPort`s and initialized on `pr_ConsoleTask` / `pr_FileSystemTask`.
  - `dos_lock_t` begins with the exact 20-byte NDK `struct FileLock` prefix (`fl_Link`, `fl_Key`, `fl_Access`, `fl_Task`, `fl_Volume`).
  - `dos_try_dispatch_packet()` handles DOS packets on both console and filesystem ports (`ACTION_WAIT_CHAR`, `ACTION_IS_FILESYSTEM`, `ACTION_SET_DATE`, `SET_PROTECT`, `SET_COMMENT`, `FLUSH`, `INHIBIT`, `SCREEN_MODE`).
  - `g_root_proc`, `g_root_cli`, and CLI BSTR buffers are `_Alignas(4)` for valid `MKBADDR()` BPTRs; `dos_SetProgramName()` updates `cli->cli_CommandName` as a BSTR.
- **98 Newly Wired Core LVOs:** 38 `intuition.library`, 25 `graphics.library`, 17 `dos.library` (including `CreateProc` `-138` with authentic `SegArray` `pr_SegList`), 13 `layers.library`, and 5 `icon.library`.
- **Library Base Fields & Planar Rendering:** `exec_sync_lib_bases()` keeps `IntuitionBase` (`ActiveWindow`@52, `ActiveScreen`@56, `FirstScreen`@60, `MouseY`@68, `MouseX`@70, `Seconds`@72, `Micros`@76) and `GfxBase` (`DefaultFont`@154) synchronized. `DrawImage()` supports planar 1–8 bitplanes and 32-bit ARGB via a palette LUT and stack buffer (≤512 px).
- **Hunk Runtime & On-Demand Disk/RAM Modules:**
  - `k68_exec_hunk_entry_ex()` provides a `64 KiB` stack, `A6=g_sysbase`, and AmigaDOS CLI `4(%sp)` usable stack size (`65280`), with `dos_Exit()` unwinding cleanly via `k68_hunk_unwind()`.
  - `hunk_parse_file()` handles `HUNK_OVERLAY` (`0x3F5`, opening the overlay BPTR `FileHandle` into `seg0+8` and closing on `hunk_free_seglist()`) and adds `+16 B` tail slack for classic SAS/C `dbf` BSS-clear loops.
  - `hunk_load_resident()` scans all hunks, supports up to 256 library vectors, invokes `exec_init_struct()`, passes BPTR seglist in `A0`, and mirrors `d0 -> a0` in `k68_call_lib_init()`.
  - `LoadModule` supports `LIST`, `AUTO` (preloading `.library`/`.device` from `SYS:Modules/` into RAM), and `<path>`, while `ramlib` (`exec_open_library`) probes `LIBS:`, `MUI:Libs/`, `MUI:Libs/mui/`, `SYS:Classes/`, `PROGDIR:Libs/`, `PROGDIR:`, and `<cwd>/`.

## Workbench Scrollbars, Interactive ReAction & Klatt Formant Narrator (`narrator.device`)

- **Intuition Scrollbar Engine (`intuition_lib.c` / `intuition.h`):**
  - Extended `struct Window` strictly past its 136-byte NDK 3.2R4 prefix with `ContentW`, `ContentH`, `ScrollX`, `ScrollY`, and `CustomScroll`.
  - `intuition_set_scroll(win, content_w, content_h, scroll_x, scroll_y)` computes proportional `VertBody`/`VertPot` and `HorizBody`/`HorizPot` clamped cleanly to content bounds; `intuition_sync_auto_scroll()` maintains bounds automatically across `OpenWindowTagList()` and `SizeWindow()` for auto-scroll windows.
  - Scrollbar input supports proportional arrow stepping, track paging (above/below/left/right of knob), zero-jump knob dragging (`g_scroll_grab_off`), and inner-window clipping without altering classic non-scroll 3rd-party window borders.
  - All Workbench Drawers, `AmI x64 Shell`, `MultiView`/`More`/`AmigaGuide`, `TextEdit`, `Find` (64 hits), `UnArc`, `HDToolBox`, `ShowConfig`, `FontViewer`, Tools, Utilities, Scanner, Commodities, and Prefs windows expose working vertical & horizontal scrollbars.
- **ReAction Interactive Windows (`reaction_classes.c`, NDK Example 13):**
  - `window.class` `WM_OPEN` supplies `WA_IDCMP` (`CLOSEWINDOW | MOUSEBUTTONS | VANILLAKEY | RAWKEY | NEWSIZE`), `WFLG_HASZOOM | WFLG_SIZEGADGET`, and `MinWidth`/`MinHeight`; `RXK_STRING`/`RXK_INTEGER` support focus bevel, caret rendering, and inline keyboard editing.
  - `SYS:Tools/ReActionDemo` runs an interactive `Wait(sigmask | SIGBREAKF_CTRL_C)` + `WM_HANDLEINPUT` loop (interactive `OK` fuelgauge update, checkbox status, `Close` / `Esc` / close-gadget / `Ctrl-C` exit). Pass `--selftest [--hold N]` (CLI) or `SELFTEST` (WBStartup) for automated non-interactive runs.
- **Klatt 3-Formant Speech Synthesizer (`narrator.device` v37.7, `translator.library` v43.1):**
  - `kickstart/libs/narrator_synth.c` implements a clean-room English-to-ARPAbet translator (`narrator_translate_english()`, wired into `trans_Translate()`) and a pure Q14 integer 16 kHz Klatt-style 3-formant parallel bandpass resonator synthesizer (`narrator_synth_phonemes()`, `narrator_synth_text()`, `narrator_play_pcm16()`).
  - Features a 40+ phoneme table (`F1/F2/F3`, `B1/B2/B3`, diphthong glides, stop closure/burst/aspiration, fricative bandpass), phrase-level `F0` declination with `?` rise, Male/Female vocal tract scaling, coarticulation interpolation, and explicit little-endian `S16LE` serialization for big-endian MC68060 -> Intel HDA DMA playback.
  - `exec_core.c` registers `narrator.device` v37.7; `sys_libs_devices.c` handles `CMD_WRITE`/`CMD_STOP`/`CMD_FLUSH`/`CMD_RESET`, honoring `narrator_rb` `rate`, `pitch`, and `sex`. Workbench `Say` exposes a Male/Female Voice cycle selector, live ARPAbet phoneme readout, and 16 kHz playback.

## AmigaOS 3.2 / NDK 3.2R4 Library Completeness (100.0% Public LVO Coverage)

- **Audit Score (`scripts/audit_ndk32_lvos.py`):**
  - **1,167 / 1,167 (100.0%)** genuine public NDK 3.2R4 LVOs implemented across all 76 FD modules (excluding 10 `*Private*` slots), expanded from the 849 / 1,167 (72.8%) baseline.
  - **0** missing public LVOs, **0** undersized `neg_sz` jump tables, **0** register signature mismatches.
- **New Clean-Room Extension Modules (`kickstart/libs/`):**
  - `os32_gfx_ext.c`: 74 `graphics.library` LVOs including `Flood`, `BltMaskBitMapRastPort`, `BitMapScale` (via `bm_ARGB`), `ScalerDiv`, `WeighTAMatch`, `FindColor`, `SetRPAttrsA`/`GetRPAttrsA`, `GfxNew`/`GfxAssociate`/`GfxLookUp`/`GfxFree`, region boolean ops (`XorRectRegion`/`OrRegionRegion`/`XorRegionRegion`/`AndRegionRegion`), `SetRGB32CM`, `ScrollRasterBF`, `AreaEllipse`, View/Copper/DBuf/GELs/Sprites.
  - `os32_intuition_ext.c`: remaining `intuition.library` LVOs plus 2-arg `ShowWindow_v46` wrapper delegating to `ShowWindow`.
  - `os32_libs_ext.c`: remaining public LVOs across `amigaguide`, `commodities`, `datatypes`, `dtclass` (`ObtainEngine`), `diskfont`, `gadtools`, `icon`, `iffparse`, `locale`, `workbench`, `rexxsyslib` v45/v47, `expansion`, `lowlevel` (`ll_SetJoyPortAttrsA`), `realtime`, `console`, `ramdrive`, `card.resource`, `trackfile.device` v2.4, `68040`/`68060`/`680x0`, and `mmu.library`.
- **Core Library & Device Enhancements:**
  - `exec.library` (`exec_core.c`, `exec/types.h`): added `struct Interrupt` and 20 LVOs (`InitCode`, `Alert`, `Debug`, `SuperState`, `UserState`, `SetIntVector`/`AddIntServer`/`RemIntServer`/`Cause`, `SetExcept`, `AllocTrap`/`FreeTrap`, `Procure`/`Vacate`, `SumKickData`, `AddMemList`, `ColdReboot`, `CachePreDMA`, `CachePostDMA`, `AddMemHandler`/`RemMemHandler`, `ObtainQuickVector`), plus 68060 format-0 `Supervisor`+`RTE` trampoline, `SetSR` preserving `0x2000`, and `GetCC`.
  - `dos.library` (`dos_lib.c`): added 22 LVOs (`DoPkt`/`SendPkt`/`WaitPkt`/`ReplyPkt`/`AbortPkt`, 64-slot `LockRecord`/`LockRecords`/`UnLockRecord`/`UnLockRecords`, `AddDosEntry`/`RemDosEntry`, `Format`, `InternalLoadSeg`/`InternalUnLoadSeg`, 64-slot `AddSegment`/`FindSegment`/`RemSegment`, `CliInitNewcli`/`CliInitRun`, `VolumeRequestHook`, `DoShellMethodTagList`, `ScanStackToken`).
  - `layers.library` (`graphics_layers.c`, `graphics/clip.h`): appended `BackFill` (`struct Layer`) and `BlankHook` (`struct Layer_Info`); added 15 LVOs (`InitLayers`, `SwapBitsRastPortClipRect`, `FattenLayerInfo`, `ThinLayerInfo`, `MoveLayerInFrontOf`, `CreateUpfrontHookLayer`, `CreateBehindHookLayer`, `InstallLayerHook`, `InstallLayerInfoHook`, `SortLayerCR`, `DoHookClipRects`, `LayerOccluded`, `HideLayer`, `ShowLayer`, `SetLayerInfoBounds`).
  - `utility.library` (`utility_lib.c`): added `VSNPrintf` (`-312`), `Strncpy` (`-438`), `Strncat` (`-444`), `SDivMod64` (`-450`), and pure 32-bit restoring shift-subtract `UDivMod64` (`-456`).
  - Core OS 3.2 library versions aligned to `47.x`; `dtclass.library` v47.3 and 5 core datatypes (`picture`, `text`, `sound`, `animation`, `amigaguide.datatype` v47.3) registered.
  - `trackfile.device` v2.4 (8 virtual ADF/HDF units with full LVO table `-42..-84` and `CMD_READ`/`WRITE`/`UPDATE`/`CLEAR`/`TD_FORMAT`/`MOTOR`/`CHANGENUM`/`CHANGESTATE`/`PROTSTATUS`/`GETGEOMETRY`), `680x0.library` v40.2 (`-30..-48`), `68040.library`/`68060.library` v46.15 (`-222`), and `mmu.library` v46.15 (`-30..-240`).
- **39 / 39 ReAction / BOOPSI Classes (`reaction_classes.c`, `exec_core.c`):**
  - Expanded from 26 to 39 classes by adding `gadgets/datebrowser.gadget` (`JulianWeekDay`, `JulianMonthDays`, `JulianLeapYear`), `gadgets/virtual.gadget` (`RefreshVirtualGadget`, `RethinkVirtualSize`), `images/drawlist.image`, `gadgets/getcolor.gadget`, `gadgets/palette.gadget`, `gadgets/sketchboard.gadget`, `gadgets/page.gadget`, `gadgets/colorwheel.gadget`, `gadgets/gradientslider.gadget`, `gadgets/tapedeck.gadget`, `gadgets/tabs.gadget`, `gadgets/listview.gadget`, and `images/led.image`.
- **Jump Table Size & Register ABI Fixes (`exec_core.c`, `lvo_trampolines.S`):**
  - Raised undersized `neg_sz` tables: `intuition=1236`, `utility=468`, `rexxsyslib=528`, `lowlevel=144`, `card=108`, `68060/68040=240`, `mmu=264`.
  - Fixed 10 real register/slot ABI bugs: `graphics GetBitMapAttr` (`-960`: `a0, d1`), `lowlevel QueryKeys` (`-54`: `a0, d1`), `exec CachePreDMA` (`-762`: returns `addr`) / `CachePostDMA` (`-768`: `exec_cache_clear_u()`), `card.resource` (`-78` `DeviceTuple(a0,a1)`, `-84` `IfAmigaXIP(a2)`), and 6 `mathffp.library` trampolines (`SPCmp`/`SPAdd`/`SPSub`/`SPMul`/`SPDiv` `d1, d0`; `SPTst` `d1`), with `ffp_SPSub`/`ffp_SPDiv` implementing exact NDK `D0 - D1` / `D0 / D1` semantics.
  - Fixed `cpu_m68060/fpu/fline_060.c` `FSAVE`/`FRESTORE` NULL-frame size (4 bytes instead of unconditionally popping 12 bytes, preserving `Supervisor()`+`RTE` stack frames used by SAS/C binaries such as Aminet `UnZip 5.52`), `dos_DoPkt` synchronous `NULL` reply port (no dangling stack pointer in `pr_MsgPort`), and `Loc_FormatString` hook dispatch via `CallHookPkt`.

## AmigaOS 3.1 / 3.2 Workbench Disk Completeness

- **Permanent Disk Audit (`scripts/audit_wb_disk.py`):**
  - Verifies **19 canonical drawers + 34 subdrawers** (all **53** with valid `0xE310` / GlowIcon `.info` files), including `L/FileSystem_Trans`, `Prefs/Presets/{Backdrops,Pointers,Sounds,Palettes}`, `Prefs/Env-Archive/Sys`, `Storage/{Monitors,DOSDrivers,Keymaps,Printers,DataTypes}`, `Classes/{DataTypes,Gadgets,Images}`, `Fonts/{_Bullet,_TrueType,_OpenType}`, `Locale/{Catalogs,Countries,Languages,Help/english}`, `Expansion`, and `Modules`.
- **New Standard Workbench Applications, Commodity & CLI Commands:**
  - `SYS:System/DiskDoctor` (`wb_app_diskdoctor`, `dcmd_diskdoctor`): scrollable `480x300` GUI and CLI volume checker (`DiskDoctor [VOL] [CHECK|REPAIR]`), walking drawers recursively and validating `.info` `0xE310` headers.
  - `SYS:System/FastMemFirst` (`wb_app_fastmemfirst`, `dcmd_fastmemfirst`): prioritizes Fast/HighMem RAM ahead of Chip RAM and reports Exec/POSIX memory availability.
  - `SYS:Tools/HDBackup` (`wb_app_hdbackup`): `420x230` GUI archive backup/verify wrapper (`Tar cf` / `Tar tf`).
  - `SYS:Tools/DiskImage` (`wb_app_diskimage`): `460x240` GUI disk image mount/unmount helper (`MountImage` / `Unmount` / `DAControl INFO`).
  - `SYS:Tools/Commodities/IHelp` & `SYS:WBStartup/IHelp` (`wb_app_ihelp`): 9th registered commodity (`CX_POPKEY=ctrl alt h`) opening a scrollable `440x280` Workbench hotkey reference window.
  - `SYS:C/CRC32` (`dcmd_crc32`): IEEE 802.3 CRC-32 checksum utility (`0x%08X  %u  %s`).
  - Expanded `SYS:C/` with `CRC32`, `Devs`, `DiskDoctor`, `FastMemFirst`, `Flush`, `Libs`, `Open`, `Shutdown`, `WBRun` (132 total `C:`/`Rexxc:` commands with valid headers and matching `.help` files).
  - Updated `wb_app_help()` to resolve `SYS:Locale/Help/english/<topic>.guide`, falling back to `Workbench.guide` and `SYS:Samples/welcome.guide`.
  - Upgraded `deficons_draw` (`wb_commodities.c`) to allocate 96 `wb_dirent_t` entries with scrolling for all 56 `def_*.info` GlowIcons.
- **Complete Fonts, Classes, Presets, Locale & DefIcons Assets (`image/build_wb_assets.py`):**
  - **Fonts (`SYS:Fonts/`):** **10/10** standard Amiga bitmap font families (`topaz`, `courier`, `diamond`, `emerald`, `garnet`, `helvetica`, `opal`, `ruby`, `sapphire`, `times`) + `xen`, **3/3** Intellifont families (`CGTimes`, `CGTriumvirate`, `LetterGothic` with `.font` + `.otag` + `_Bullet/*.type`), **16 TTF**, **4 OTF**, and **1 WOFF**.
  - **Classes (`SYS:Classes/`):** **39/39** ReAction/BOOPSI classes cross-checked against `g_rx_names[39]` in `m68k_kernel/sched/exec_core.c` and **65** `.datatype` files (including `animation.datatype`).
  - **System Drawers:** **42** `Libs/*.library`, **12** `Devs/*.device`, **13** `L/` handlers + **2** `L/FileSystem_Trans/` tables (`INTL`/`MAC.crossdos`), **4** `Expansion/` AutoConfig descriptors, `Modules/README.txt`, and all 5 `Storage/` subdrawers populated (`Monitors`: 5, `DOSDrivers`: 12 incl. `DAC0..DAC3`/`NULL`/`QUEUE`, `Keymaps`: 23, `Printers`: 16, `DataTypes`: 4).
  - **Prefs & DefIcons:** `SYS:Prefs/Presets/` ships **6** real IFF `ILBM` backdrops (`64x64`), **3** real IFF `ILBM` pointers (`32x32`), **3** real IFF `8SVX` sounds (`Beep`, `Chime`, `Boing`), and **4** `.pre` palettes; `ENVARC:Sys/` ships **56** `def_*.info` GlowIcons + `deficons.prefs`.
  - **Locale & Help:** **29** `.country` files, **15** `.language` files, **60** real IFF `FORM CTLG` catalogs (10 languages × 6 catalogs matching `loc_parse_catalog_mem()`), **9** cross-linked AmigaGuide manuals under `Locale/Help/english/`, and per-command `<Cmd>.help` for all **139** `C:`/`Rexxc:` commands.

## AmigaDOS 3.1 / 3.2 Commands & Script Engine

- **Permanent Audit (`scripts/audit_amigados.py`):**
  - Verifies **107 / 107** canonical AmigaOS 3.1/3.2 commands dispatched in `dos_dispatch_builtin_cmd()`, registered in `g_builtin_names[]` (**203** total entries), present as `SYS:C/` descriptors, and documented with `Locale/Help/english/<Cmd>.help`.
  - Verifies **78 / 78** required `<Cmd> ?` ReadArgs templates (**85** total in `g_cmd_templates[]`), **8 / 8** standard `S:` scripts, **21 / 21** script/shell feature checks, and **0** single-quote (`in_sq`) references in `amigados.c`.
- **New Commands (`amigados/shell/amigados.c`, `amigados/shell/amigados_cmds.c`):**
  - `MakePath PATH/M/A` — recursive directory creation.
  - `MD5Sum FILE/M/A` — streaming RFC 1321 MD5 checksum calculator.
  - `Compare FILE1/A,FILE2/A,QUIET/S` (alias `Diff`) — byte/line file comparison (RC=0 equal, RC=5 differ).
  - `Touch` — creates empty files or updates modification timestamps.
  - `Cls` — clears the console (`ESC[2J ESC[H`).
  - `History [CLEAR/S]` — 32-slot command history ring buffer (`dos_history_record()`, wired into both `dos_shell_loop()` and Workbench GUI/serial shells) with `!!` and `!<n>` recall.
  - `SetEcho [ON/S|OFF/S]` — toggles/reports per-command script tracing.
  - `Shell` / `CLI` aliases registered alongside `NewShell`/`NewCLI`.
- **Enhanced Built-ins & `dos.library` Parsing (`kickstart/libs/dos_lib.c`, `amigados_cmds.c`):**
  - Universal `<Cmd> ?` ReadArgs template output across `g_cmd_templates[]` (including explicit `IF ?` handling inside `run_single_stage()`).
  - `dos_read_args()` splits unquoted `KEYWORD=VALUE` tokens when the prefix matches a template option (restoring `=` otherwise) and handles inline `/F` and `/M` values.
  - `Set`/`SetEnv` strip outer double quotes after trailing `SAVE` handling and auto-create nested subdirectories in `ENV:`/`ENVARC:`.
  - `Status` upgraded to ReadArgs (`PROCESS/N,FULL/S,TCB/S,CLI=ALL/S,COM=COMMAND/K`).
  - `List LFORMAT` supports `%P` (directory with trailing `/`) and alternating `%S` (directory/filename when 2+ `%S` appear).
  - Prompt formatting adds `%D`/`%T`/`%F`/`%%`; `$Prompt` and `$FailAt` are exposed via `lookup_var_value()`.
- **Complete Script Structures & Shell Semantics:**
  - `Execute`: `.KEY`/`.K` aliases + `/S`, `/N`, `/M`, `/F`, and `/A` required-argument abort (`RC=10`, `dos_Fault(dos_ioerr())`); `.BRA`, `.KET`, `.DEF`/`.DEFAULT`, `.DOL`/`.DOLLAR`, `.DOT`, `{$$}` script depth ID, preserved `<...>` redirection tokens inside `.KEY` scripts, and `+` line continuation.
  - Control flow: `IF` accepts `VAL` anywhere, `NE`, and base-0 integer parsing (`k68_strtol`, e.g., `0x10`); no-label `SKIP` jumps to next `ENDSKIP` or EOF (`RC=0`); `SKIP BACK` searches backwards; `ENDSKIP` fallthrough sets `RC=5`.
  - Redirection, separators & quoting: `*>>` (append stdout+stderr), `><` (bidirectional), configurable `_mchar` multi-command separator and `_pchar` pipe, skipped-`IF` guard in `dos_run_command_line()`, and apostrophes treated as literal characters (never single quotes).
  - Auto-executing `S:` scripts: `fs_host_tool.c` sets `+s` (`0x40`) on `/S/*` non-`.info` files during `mkpfs3`; updated `S:SPat`, `S:DPat` (`{$$}` temp names), and `S:PCD` (`ENV:OLDCD` toggle).

## Standard Exec Devices, NSD & DOS Mount Handlers

- **Permanent Audits & Live MC68060 Verification:**
  - `scripts/audit_devices_handlers.py` — **8 / 8** static checks verifying all **23** registered Exec devices, dispatchers, `NSCMD_DEVICEQUERY`, NDK 3.2R4 ABI offsets, 64-bit/ETD/SCSI commands, all **11** DOS mount handlers, `Mount`/`DosList`/`DeviceProc`/`DAControl`, and `Devs/`/`L/` assets.
  - `scripts/test_devices_handlers_qemu.sh` — builds & stages a real NDK 3.2R4 m68k Hunk binary (`devtest`) onto a 64 MiB FAT32 volume (`DF1:`) and verifies CLI commands (`DEVS`, `Mount`, `Mount RAD: FROM DEVS:MountList`, `Assign DEVICES`, `DAControl INFO`, `Echo >NULL:`, `Echo >SPEAK:`) plus **24 / 24** live MC68060 checks with **0 MMU faults**.
- **23 Registered Exec Devices (`m68k_kernel/sched/exec_core.c`, `kickstart/libs/sys_libs_devices.c`):**
  - Core & Storage: `timer.device`, `scsi.device`, `pcblk.device`, `trackdisk.device`, `ramdrive.device` (`ramdrive_KillRAD0`/`KillRAD`), `trackfile.device` v2.4 (`TF*` tag parsing + real unit backing), `cd.device` 40.1 (`CD_INFO`, `CD_GETGEOMETRY` / `DG_CDROM`, 2048 B sectors), `mfm.device` 47.1 (720 KiB DOS floppy geometry), `carddisk.device` 40.1.
  - Console, Input, Net & Peripherals: `console.device`, `input.device`, `keyboard.device`, `gameport.device`, `amiganet.device` (`S2_*`), `serial.device`, `parallel.device`, `clipboard.device` (multi-unit isolation + `CBD_POST`/`CBD_CHANGEHOOK`), `printer.device`.
  - Audio, Speech, MIDI & Imaging: `audio.device`, `ahi.device` (`m68k_kernel/audio/ahi_device.c`), `narrator.device`, `midi.device` (`m68k_kernel/midi/midi_subsystem.c`), `scanner.device` (`m68k_kernel/scanner/scanner_vendors.c`).
  - Full `OpenDevice`/`CloseDevice` (`0xFFFFFFFFUL` closed sentinel), `NT_REPLYMSG` / `IOF_QUICK`, `NSCMD_DEVICEQUERY` (`0x4000`, `io_Length < 16` → `IOERR_BADLENGTH`), `TD_READ64..FORMAT64`, `NSCMD_TD_READ64..FORMAT64` (`0xC000..0xC003`, high 32-bit offset preserved from `io_Actual`), `ETD_*` (`iotd_Count` validation restricted via `is_etd_cmd()` to `0x8000..0xBFFF` so NSD64 `0xC000..0xC003` are never masked or falsely rejected), `HD_SCSICMD` (`0x00`/`0x03`/`0x12`/`0x1A`), and `IOERR_NOCMD` (`-3`) for unknown commands across all 23 devices.
- **Exact NDK 3.2R4 ABI Fixes:**
  - `ahi.device`: `NSCMD_DEVICEQUERY` now reports `NSDEVTYPE_AUDIOARD` (`8`), fixing the prior `11` (`NSDEVTYPE_SERIAL`) bug.
  - `serial.device`: `IOExtSer.io_Status` at offset `80` (`sizeof=82`), `io_Baud` at `60` (rejects `0`).
  - `parallel.device`: `IOExtPar.io_Status` at offset `52` (`sizeof=62`).
  - `audio.device`: `IOAudio.ioa_AllocKey@32`, `ioa_Data@34`, `ioa_Length@38`, `ioa_Period@42`, `ioa_Volume@44`, `ioa_Cycles@46`; `sys_dev_dispatch()` skips zeroing `io_Actual` (`32..35`) for `audio.device` so `ioa_AllocKey`/`ioa_Data` remain intact.
  - `narrator.device`: `mouth_rb.width@88`, `mouth_rb.height@89`.
  - `trackfile.device`: exact **106-byte** big-endian `TrackFileUnitData` (`tfud_Size@4=106`, `tfud_VolumeValid@42`, `tfud_VolumeName@44`, `tfud_FileSysSignature@88`, `tfud_CacheEnabled@96`) and `IPTR`-clean `TagItem.ti_Data` handling in `tf_apply_tags()` for 64-bit host safety.
- **11 Standard DOS Mount Handlers & Shell Redirection (`kickstart/libs/dos_lib.c`, `amigados/shell/amigados.c`):**
  - `NIL:`, `NULL:`, `CON:`, `RAW:`, `PIPE:<name>[/buf/num]`, `QUEUE:<name>`, `AUX:` (interactive serial), `SER:` (raw serial), `PRT:`, `PAR:`, `SPEAK:[OPT/...]` (phoneme synth capped at 16,000 samples / 1.0 s).
  - Handler-aware shell redirection: treats `NULL:` identically to `NIL:` and routes `<` / `>` / `>>` for non-filesystem handlers (`!dos_IsFileSystem(...)`) through `dos_Open`/`dos_Read`/`dos_Write`/`dos_Close`.
  - `g_mounted_devs[32]` with aligned `FileSysStartupMsg` (16 B) + `DosEnvec` (80 B), **112-entry** `DosList`, `DeviceProc()` (`NIL:`/`NULL:`→`NULL`/`IoErr=0`, unknown→`NULL`/`IoErr=218`, `SYS:` != `CON:`), and `DoPkt()` (`ACTION_IS_FILESYSTEM`, `ACTION_WAIT_CHAR`, `ACTION_DISK_INFO`, `ACTION_INFO`, `ACTION_MORE_CACHE`, `ACTION_WRITE_PROTECT`, `ACTION_DIE`).
- **Mount, DAControl & Disk Assets (`amigados.c`, `amigados_cmds.c`, `image/build_wb_assets.py`):**
  - `Mount DEVICE/M,FROM/K,QUIET/S`: supports `/* */` and `;` comments, 27 keywords (base-0 hex), `#`-delimited `MountList` blocks, `dos_register_mount_entry()`, and `TFStartUnitTagList()` auto-start.
  - `DAControl UNIT/N,INSERT/K,EJECT/S,START/S,STOP/S,WRITEPROTECT/S,INFO/S` driving `trackfile.device` v2.4; `Assign DEVICES` lists all 11 handlers + mounted DOSDrivers and `DISMOUNT` calls `dos_unmount_dev_entry()`.
  - Updated workbench assets: **14** `Devs/*.device` descriptors (added `cd.device` 40.1, `carddisk.device` 40.1), **14** `L/` handlers (added `Null-Handler`; fixed `PIPE`→`L:Queue-Handler`, `PRT`/`SER`/`PAR`→`L:Port-Handler`), geometry keys across `DOSDrivers`, expanded `Devs/MountList`, and updated `Devs/NSDPatch.cfg`.

## Native AmigaOS 3.1/3.2 Compatibility (Validated with WordWorth 2 Demo)

Verified unmodified Aminet `WordWorth2demo.lha` (`Ww AboutWordworth2` and the bundled `Wordworth2Demo` script) on live MC68060 AmigaOS68k QEMU with **0 `[68060 MMU FAULT]`**, clean modal `WWReq.library` requester interaction, and full Intellifont CG Palacio WYSIWYG rendering:

- **Hunk & Overlay Loader (`m68k_kernel/posix/posix_loaders.c`, `m68k_kernel/include/k68_kernel.h`, `kickstart/libs/dos_lib.c`):** Expanded segment limit to 83+ hunks and implemented `HUNK_OVERLAY` support.
- **NDK 3.2R4 `AvailFonts` & `AnchorPath` ABIs (`kickstart/include/libraries/diskfont.h`, `kickstart/libs/font_amiga_bullet.c`, `kickstart/libs/dos_lib.c`, `kickstart/libs/gadtools_asl.c`, `workbench/utilities/wb_utilities.c`, `workbench/utilities/wb_tools.c`):**
  - 10-byte NDK `struct AvailFonts` ABI with multi-assign `FONTS:` scanning (`AssignAdd` / `AssignLock(NULL)`).
  - Exact NDK `struct AnchorPath` / `AChain` layout for `MatchFirst()` / `MatchNext()` / `MatchEnd()`.
- **Cooperative Exec Scheduler & `GfxBase` Display Metrics (`m68k_kernel/sched/exec_core.c`, `kickstart/libs/lvo_trampolines.S`):**
  - 32-slot cooperative Exec task scheduler with async `CreateProc()` / `CreateNewProc()`, `AddPort()`, `Delay()`, `Forbid()` / `Permit()`.
  - Populated `GfxBase` display fields in `exec_sync_lib_bases()`: `DisplayFlags` (`+206 = 0x0004` PAL), `MaxDisplayRow` (`+212`), `MaxDisplayColumn` (`+214`), `NormalDisplayRows` (`+216`), `NormalDisplayColumns` (`+218`), `NormalDPMX` (`+220 = 1142` dots/m), and `NormalDPMY` (`+222 = 1200` dots/m) so scaling libraries like `WWReq.library` compute valid requester dimensions.
- **40-Byte Planar `BitMap` & `$00DFF000` Software Blitter Engine (`m68k_kernel/include/k68_kernel.h`, `m68k_kernel/mm/libk68_mm.c`, `kickstart/include/graphics/gfx.h`, `kickstart/libs/graphics_layers.c`, `kickstart/libs/os32_gfx_ext.c`, `kickstart/libs/lvo_trampolines.S`):**
  - Full 40-byte classic NDK planar `struct BitMap` support across `graphics.library`.
  - Reserved 4 KiB custom chip register page at `$00DFF000..$00DFFFFF` (`K68_CUSTOM_CHIP_BASE`), zeroed in `k68_heap_init()`.
  - Implemented host-testable OCS/ECS software Blitter engine `gfx_exec_hw_blitter_at()` / `gfx_flush_hw_blitter()` (supports full 32-bit Fast/Exec addresses, shifts, `FW`/`LW` masks, all 256 minterms, descending mode, `BLTSIZE` and ECS `BLTSIZV`/`BLTSIZH`), hooked into `WaitBlit`, `OwnBlitter`, `DisownBlitter`, `BltClear`, `BltTemplate`, `BltPattern`, `BltBitMap`, `BltBitMapRastPort`, and `BltMaskBitMapRastPort`.
  - Updated `lvo2_gfx_waitblit`, `lvo2_gfx_ownblit`, and `lvo2_gfx_disownblit` to preserve **all** registers (`%d0-%d7/%a0-%a6`) per the AmigaOS NDK contract.
- **NDK `TextFont` Strike Data (`kickstart/libs/font_amiga_bullet.c`, `kickstart/libs/font_ttf_otf.c`):**
  - Populated `tf_Message.mn_Node.ln_Name` across all font loaders and `tf_CharData` / `tf_Modulo` / `tf_CharLoc` / `tf_CharSpace` / `tf_CharKern` for built-in `topaz`, hunk diskfonts, and AMBF fonts.
- **Intuition Frame, Pointer & Modal Requester Support (`kickstart/include/intuition/intuition.h`, `kickstart/libs/intuition_lib.c`, `kickstart/libs/os32_intuition_ext.c`):**
  - `SetWindowTitles()` handles `NULL` titles and refreshes window frame/screen bar.
  - `RefreshWindowFrame()` temporarily saves/clears/restores `w->WLayer->ClipRegion` and guards pointer redraw on overlap.
  - `DisplayBeep()` guards `restore_pointer_under()` / `intuition_draw_pointer()` when the mouse pointer overlaps the screen bar (`ptr_in_bar`), preventing stale background boxes over client areas.
  - Added exact 112-byte NDK 3.2 `struct Requester`, `IDCMP_REQSET`/`REQVERIFY`/`REQCLEAR`, `GACT_ENDGADGET`/`GTYP_REQGADGET`, and modal `Request()`/`EndRequest()` with `ReqLayer`, backing-store pixel save/restore, `RefreshGList(g, w, req, n)`, and gadget click/release routing.

## DataTypes v47.4 Cross-Platform Expansion (`datatypes.library`, 113 Registered Formats)

Expanded clean-room `datatypes.library` (`kickstart/libs/datatypes_lib.c`, `kickstart/include/datatypes/datatypes.h`, `ndk/include_ext/amigaos68k/datatypes_ext.h`) from 58 to **113 registered DataTypes** (`MAX_DT_TYPES = 128`), adding **55 new real binary decoders** across all 7 target platforms with **120 `.datatype` class files** in `SYS:Classes/DataTypes/`, **113 descriptors** in `SYS:Devs/DataTypes/` (v47.4 + `.info`), and **15 live binary sample files** in `SYS:Samples/CrossPlatform/` (all MultiView-enabled with `.info` icons). All code is strict C11 (zero VLAs, zero GNU extensions, zero `<math.h>`, bounded memory scans, heap-allocated large scratch buffers for 68060 stack safety).

- **Existing Core / Modern / Web Formats (58):** `ilbm`, `png`, `bmp`, `jpeg`, `ascii`, `amigaguide`, `8svx`, `wav`, `anim`, `pdf`, `gif`, `webp`, `tga`, `pnm`, `qoi`, `ico`, `mp3`, `mp2`, `flac`, `aiff`, `au`, `avi`, `mpg`, `mp4`, `zip`, `7z`, `gzip`, `tar`, `lha`, `rar`, `bzip2`, `xz`, `lhz`, `adf`, `adz`, `hdf`, `iso`, `bincue`, `diskimg`, `midi`, `html`, `css`, `js`, `json`, `xml`, `svg`, `woff`, `woff2`, `ogg`, `webm`, `brotli`, `wasm`, `mhtml`, `markdown`, `office`, `sqlite`, `csv`, `yaml`.
- **Amiga (10 — `kickstart/libs/dt_retro_platforms.c`):** `acbm` (`FORM ACBM`), `amigaicon` (DiskObject `0xE310` & GlowIcon `FORM ICON`), `ftxt` (`FORM FTXT`), `mod` (ProTracker/OctaMED/S3M/XM/IT + chiptune synth), `16sv` (`16SV`/`MAUD`), `dms` (DiskMasher), `xpk` (`XPKF`/`PP20`/`PX20`), `hunk` (`0x03F3` + `$VER:`), `amigafont` (`0x0F00`/`0x0F02`/`.otag`), `smus` (`SMUS`/`DR2D`).
- **Atari (8 — `kickstart/libs/dt_retro_platforms.c`):** `degas` (`PI1-3`/`PC1-3`), `neo` (NEOchrome), `gemimg` (`.IMG`/`.XIMG`), `ym` (`YM2!..YM6!`/`SNDH`), `atarist` (`.ST`/`.MSA` RLE unpack/`.STX`), `atr` (`.ATR` DOS 2.0/2.5 + `.XEX`), `tos` (`0x601A` PRG/TOS/TTP/ACC), `atariarc` (`ARC`/`ZOO`/`ARJ`).
- **Apple Mac (9 — `kickstart/libs/dt_retro_platforms.c`):** `pict` (PICT v1/v2), `macpaint` (576x720 PackBits), `icns` (PNG/JPEG/`it32`/`ih32`/`il32`/`is32`), `caf` (integer IEEE-754 BE sample-rate decode), `macbin` (`SIT!`/`HQX`/MacBinary I–III), `dmg` (`koly`/DC42/HFS-DSK), `macho` (Mach-O 32/64 LE/BE & Universal Fat), `plist` (`bplist00` & XML), `rsrc` (Resource Fork & AppleSingle/AppleDouble).
- **Commodore (7 — `kickstart/libs/dt_retro_platforms.c`):** `koala` (Koala/ArtStudio/Doodle Pepto palette), `sid` (`PSID`/`RSID` + 3-voice synth), `d64` (`D64`/`D71`/`D81` BAM/dir walker + real extraction), `t64` (`T64`/`TAP` + extraction), `c64prg` (`P00`/`CRT`/`PRG`), `petscii`, `cbmarc` (`LNX`).
- **MS-DOS (7 — `kickstart/libs/dt_pc_unix_platforms.c`):** `pcx` (1/4/8/24-bit + EGA/VGA `0x0C` palette), `fli` (`FLI 0xAF11`/`FLC 0xAF12` multi-frame animation), `voc` (`Creative Voice File\x1A` Blocks 1/2/3/9), `ansi` (CP437 8x8 glyph + 16-color SGR + `SAUCE00`, plain-text `.nfo`/`.diz`), `dosexe` (`MZ`/`ZM`/`LE`/`LX` DOS4GW/`.COM`), `dbf` (dBASE III–V table & WordPerfect `\xFFWPC`), `dosarc` (`MSCF` CAB, `PACK` PAK, `IWAD`/`PWAD` WAD).
- **MS Windows (7 — `kickstart/libs/dt_pc_unix_platforms.c`):** `tiff` (LE/BE IFD0, 1/4/8/24/32bpp, None/PackBits, Photometric 0/1/2/3), `cur` (`.CUR` BMP/PNG payload & `RIFF ACON` `.ANI`), `wmf` (Aldus/standard WMF & EMF GDI vector rasterization), `pe` (`PE32`/`PE32+`/`NE`), `ole2` (CFBF FAT/directory streams), `winmeta` (`.LNK`, `.CHM` `ITSF`, `.HLP` `0x00035F3F`, `.INI`/`.INF`/`.REG`), `vhd` (`VHD` `conectix`, `VMDK` `KDMV`, `VDI` VirtualBox).
- **Linux / UNIX (7 — `kickstart/libs/dt_pc_unix_platforms.c`):** `xpm` (XPM `#RRGGBB`/`#RGB`/named/`None` & XBM LSB-first; heap-allocated color tables & row buffers), `elf` (ELF32/64 LE/BE), `deb` (Debian `.deb` / UNIX `ar`), `rpm` (`0xEDABEADB`), `cpio` (`070701`/`070702`/`070707`), `zstd` (Zstd `0xFD2FB528`, LZ4 `0x184D2204`, raw LZMA), `linuxdoc` (man troff, `.desktop`, `.service`, `.diff`/`.patch`, `.sh`).
- **Disk & Archive Extraction Hooks:** `dt_diskimage_extract_all()` (`filesystems/modules/dt_diskimage.c`) falls back to `dt_retro_disk_extract()` for `D64`/`D71`/`D81`; `dt_archive_extract_mem()` (`kickstart/libs/dt_archive_codecs.c`) falls back to `dt_retro_arc_extract()` (`T64`, `ARC`) and `dt_pcunix_arc_extract()` (`ar`/`.deb`, `cpio`, `PACK`, `IWAD`/`PWAD`).
- **Verification:** `test_workbench_subsystems` (**829 / 829** checks passing across all 113 DataTypes + D64/T64/PAK/DEB/CPIO extraction), `audit_wb_disk.py` (**120** `.datatype` files), `test_msvc_compat.sh` PASS, ROM `.extrom = 906,598 B` / `.text = 384,662 B`, live MC68060 MultiView verified with **0 `[68060 MMU FAULT]`** (`dt_cross_platform.png`).
- **MMU Fault Diagnostics (`m68k_kernel/mm/libk68_mm.c`):** Permanent register, stack, `A6` library name, `@pc` code words, and hunk offset dump on `[68060 MMU FAULT]`.

## Commodities v47.2 (`commodities.library` — All 28 NDK 3.2R4 LVOs) & 16 Workbench Commodities

- **Kernel Library (`kickstart/libs/commodities_lib.c`, `kickstart/include/libraries/commodities.h`, `kickstart/libs/lvo_trampolines.S`, `m68k_kernel/sched/exec_core.c`):**
  - Implements **all 28** NDK 3.2R4 LVOs (`-30` through `-204`): `CreateCxObj`, `CxBroker`, `ActivateCxObj`, `DeleteCxObj`, `DeleteCxObjAll`, `CxObjType`, `CxObjError`, `ClearCxObjError`, `SetCxObjPri`, `AttachCxObj`, `EnqueueCxObj`, `InsertCxObj`, `RemoveCxObj`, `SetTranslate`, `SetFilter`, `SetFilterIX`, `ParseIX`, `CxMsgType`, `CxMsgData`, `CxMsgID`, `DivertCxMsg`, `RouteCxMsg`, `DisposeCxMsg`, `InvertKeyMap`, `AddIEvents`, `CopyBrokerList` (`-186`), `FreeBrokerList` (`-192`), `BrokerCommand` (`-198`), and `MatchIX` (`-204`).
  - Exact 22-byte m68k `struct InputEvent` (with `ie_TimeMicro`) and `struct BrokerCopy` ABIs, exact `IEQUALIFIER_*` flags (including `NUMERICPAD`, `REPEAT`, `INTERRUPT`, `MULTIBROADCAST`, `MIDBUTTON`, `RELATIVEMOUSE`), priority-sorted broker registry (`MAX_BROKERS = 48`), `CxBroker()` starting inactive per RKRM (`NBU_UNIQUE`/`NBU_NOTIFY` posting `CXCMD_UNIQUE`), full RKRM `ParseIX`/`MatchIX` grammar (synonyms, negations, upstroke, keys, mouse buttons), live `CxMsg` routing/diversion/disposition, `InvertKeyMap` via `AskKeyMapDefault()`, and live `AddIEvents()` injection into Intuition (`cx_ievent_injector_cb`).
  - NDK extension header [`ndk/include_ext/amigaos68k/commodities_ext.h`](file:///home/antigravity/AmigaDev/ndk/include_ext/amigaos68k/commodities_ext.h) exposes `CopyBrokerList` (`-186`), `FreeBrokerList` (`-192`), and `BrokerCommand` (`-198`) via `__amiga_lvo_call()` (preserving GCC 13 m68k `%fp`/`%a6`).
  - Removed obsolete duplicate stubs from `os32_libs_ext.c`; wired `mui_core.c` to call `ActivateCxObj()` after `CxBroker()`; added `sys_clip_set_hook()` in `sys_libs_devices.c` for Unit-0 clipboard capture; added `intuition_set_win_snap_hook()`, `intuition_get_window_list()`, `intuition_set_mouse_accel()`, `intuition_set_button_swap()`, and `intuition_set_clicktofront_opts()` in `intuition_lib.c`.
- **Upgraded Standard Workbench Commodities (`workbench/utilities/wb_commodities.c`, 10 total):**
  - `Exchange` v47.2 (priority, `UI: Yes/No`, `PopKey`, active/total count, Show/Hide ghosting when `!cx_HasInterface`, `Enable`/`Disable`/`Remove`/`Enable All`/`Disable All`/`Refresh` via `BrokerCommand()`).
  - `AutoPoint` (Prefs UI), `ClickToFront` (configurable qualifier, single/double click, Shift+dbl-click send-to-back), `Blanker` (4 modes: Starfield+Boing, Matrix Rain, Plasma Waves, Black DPMS; safe default off/300s), `MouseBlanker`, `NoCapsLock`, `FKey` (12 configurable Run/Cycle/Text bindings persisted to `ENVARC:FKey.prefs` using `InvertKeyMap`+`AddIEvents`), `CrossDOS`, `DefIcons`, `IHelp` (live `CX_FILTER` popkey `ctrl alt h`, updated guide for all 16 commodities).
- **6 New Clean-Room Aminet-Inspired Commodities (`workbench/utilities/wb_commodities_ext.c`):**
  - `EdgeSnap` (`ctrl alt s` + `ctrl alt left/right/up/down`): edge-drag snapping & quarter/half tiling (Shift bypass, margin slider 4..48 px, test snap buttons).
  - `WinSwitcher` (`lalt tab` / `ctrl alt w`): lists all non-backdrop windows with `[Icon]` status, geometry, Switch/Unicon/Iconify/Close/Refresh.
  - `ClipHistory` (`ctrl alt v`): 16-slot Unit-0 clipboard ring buffer via `sys_clip_set_hook()` with Copy to Clip0, Type/Paste (`InvertKeyMap`+`AddIEvents`), and Clear.
  - `ToolsMenu` (`ctrl alt t`): 12-item custom quick-launch menu persisted to `ENVARC:ToolsMenu.cfg`.
  - `TitleClock`: configurable Workbench titlebar formatter (`wb_titleclock_format()` — date, seconds, 12h/24h, free Exec/POSIX memory).
  - `MouseAccel`: neutral-default (`thresh=0`, `1x`, normal buttons) acceleration threshold/multiplier and left/right button swap.
- **Desktop & Asset Integration:** `workbench_desktop.c` registers all 16 commodities, parses `CX_PRIORITY=` and `CX_POPKEY=` in `wb_run_wbstartup()`, dispatches all 16 UIs, and invokes `wb_titleclock_format()` in the screen bar; `build_wb_assets.py` ships all 16 items + ToolTypes + GlowIcons in `SYS:Tools/Commodities/` and `SYS:WBStartup/` and bumps `commodities.library` to `47.2`.
- **Verification:** `test_workbench_subsystems` (**898 / 898** checks passing, +69 new Commodities v47.2 tests across all 28 functions), `ctest` (**5 / 5**), permanent live MC68060 QEMU test `scripts/test_commodities_qemu.sh` (cross-compiled NDK 3.2R4 Hunk binary testing all LVOs incl. `-186/-192/-198`, `InvertKeyMap('A')+AddIEvents()` typing live into AmI x64 Shell, all 16 commodities verified in `SYS:Tools/Commodities/`, `MMU faults=0`, screenshots `commodities_exchange_v47.png` & `commodities_aminet_suite.png`).

## SYS:Prefs & `ENVARC:Sys` IFF `FORM PREF` (All 19 Apps / 17 Canonical Formats — NDK 3.2R4)

- **Portable Big-Endian Codec (`workbench/include/wb_prefs_iff.h`, `workbench/prefs/wb_prefs_iff.c`):**
  - Strict C11, host/m68k freestanding safe, explicit big-endian serialization/deserialization, zero VLAs/GNU extensions/`<math.h>`.
  - Writes a canonical 6-byte `PRHD` (`struct PrefHeader`: `ph_Version`, `ph_Type`, `ph_Flags`) as the first chunk of every `FORM PREF` file, with backward-compatible read fallbacks for legacy pre-47 chunks.
  - Exact NDK 3.2R4 m68k chunk IDs & byte sizes: `font.prefs` (`3× FONT` 156 B), `palette.prefs` (`PALT` 400 B), `wbpattern.prefs` (`3× PTRN` 24 B + 64 B bitmap), `screenmode.prefs` (`SCRM` 28 B), `overscan.prefs` (`OSCN` 36 B, `os_Magic=0xFEDCBA89`), `pointer.prefs` (`PNTR` 32 B), `input.prefs` (`INPT` 44 B), `locale.prefs` (`LCLE` 860 B incl. 504 B `CountryPrefs`), `icontrol.prefs` (`ICTL` 38 B), `workbench.prefs` (`WBNC` 50 B + `WBTF`), `printer.prefs` (`PTXT` 64 B + `PUNT` 56 B + `PDEV` 52 B + `PRNT` 320 B), `printergfx.prefs` (`PGFX` 38 B), `printerps.prefs` (`PSPD` 124 B), `sound.prefs` (`SOND` 284 B), `serial.prefs` (`SERL` 34 B), `asl.prefs` (`ASL ` 26 B), and `reaction.prefs` (`RACT` 546 B).
- **ROM `iffparse.library` DOS Streaming (`kickstart/libs/iffparse_lib.c`):**
  - Wired real `dos_Read()` / `dos_Write()` streaming on `iff->iff_Stream` (`BPTR`) for `InitIFFasDOS()` clients inside `OpenIFF()` / `CloseIFF()`.
- **Upgraded `SYS:Prefs/` Suite (`workbench/prefs/wb_prefs.c` — 19 Standard OS 3.2 + 8 Extended):**
  - Dedicated `IControl` (`ICTL`: timeout, hotkeys, opaque drag, coerce colors, snap menus, RTG mode promotion), `Workbench` (`WBNC`+`WBTF`: default stack, max name len, borderless/NewIcons/ColorIcons, backdrop, clock, PC vols, title format), and `PrinterGfx` (`PGFX`: aspect, shade, image, dithering, dimensions, threshold, density, center/intscale/anti-alias) editors.
  - Upgraded `Input`, `Locale` (country, units, 12h/24h, GMT offset), `Sound` (flash/beep, type, pitch, dur, vol), `Serial` (baud, bits, parity, stop, handshake, buffer), `PrinterPS` (mode, DPI, paper, orientation, font, shade, scale, margin), `ASL` (sort, order, drawers, hidden), `ReAction` (style, bevel, glyph, spacing, 3D flags), `Palette`, `WBPattern`, `ScreenMode`, `Overscan`, `Pointer`, `Font`, `Printer` (`prn_save_prefs_iff()` saves `PRHD`+`PTXT`+`PUNT`+`PDEV`+`PRNT` to both `ENV:Sys/` and `ENVARC:Sys/`), and `Picasso96Mode`.
- **CLI & `C:IPrefs` (`amigados/shell/amigados.c`, `wb_prefs_cli()`):**
  - `C:IPrefs` ensures `ENV:Sys/` exists, copies any missing `ENVARC:Sys/*.prefs` files into `ENV:Sys/`, and calls `wb_prefs_apply_all()` + `wb_desktop_apply_prefs()`.
  - All canonical Prefs commands support `FROM <file>`, `USE`, `SAVE`, `EDIT` CLI templates.
- **Pre-populated `ENVARC:Sys/` & Audits (`image/build_wb_assets.py`, `scripts/audit_prefs.py`, `scripts/audit_wb_disk.py`):**
  - All 17 canonical `.prefs` files pre-populated in `SYS:Prefs/Env-Archive/Sys/` with Workbench 3.2 defaults (`1024×768×32` `0x50001300`, `DejaVuSans.ttf 12`, `topaz.font 8`, `usa1`, `115200` baud).
- **Verification:** `audit_prefs.py` (3/3), `audit_wb_disk.py` (19/19), `test_msvc_compat.sh` PASS, `test_workbench_subsystems` (**934 / 934**), `ctest` (5/5), live MC68060 `scripts/test_prefs_qemu.sh` (NDK 3.2R4 Hunk `prefstest` via `InitIFFasDOS`, `IPrefs`, CLI `USE`, `MMU faults=0`, screenshots `prefs_os32_suite.png` & `prefs_io_editors.png`), ROM `.extrom = 953,508 B` / `.text = 384,590 B`.

## Intuition / ReAction Visual Polish & Unified Live Theming

- **Pure Integer Graphics Primitives (`kickstart/include/graphics/rastport.h`, `kickstart/libs/graphics_layers.c`):**
  - `ULONG gfx_argb_shade(ULONG argb, int delta)` — RGB channel shift clamped to `[0, 255]`, preserving `0xFF000000U` alpha.
  - `int gfx_argb_luma(ULONG argb)` — fast integer luminance `(r*3 + g*6 + b) / 10` in `[0, 255]` for automatic contrast selection across light and dark palettes.
  - `void gfx_fill_gradient_v_argb(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, ULONG top_argb, ULONG bot_argb)` — clipping- and layer-aware linear vertical ARGB gradient (no float, `<math.h>`, or VLAs).
- **Unified Host + ROM Live Theme Engine (`kickstart/include/intuition/intuition.h`, `kickstart/libs/reaction_classes.c`, `kickstart/libs/intuition_lib.c`):**
  - `rx_theme_t` (`style`, `bevel`, `glyph`, `spacing`, `title_gradient`, `prop_3d`, `label_3d`, `look_3d`, `simple_refresh`, `wb_borderless`, `win_pattern`, `pat_c0`, `pat_c1`, `palette[8]`), `rx_set_theme(const rx_theme_t *)`, `rx_get_theme(rx_theme_t *)`, and `intuition_theme_bevel_colors(base_argb, &shine, &shadow)`.
  - `intuition_draw_window_bg(win, rp)`, `intuition_theme_text_argb(rp)`, and `intuition_theme_accent_argb(rp)` apply active palette and `WBPattern` "Windows" pattern across all Intuition, Drawer, Prefs, Utility, Commodity, and ReAction windows.
  - Intuition rendering honors `Classic 3.1` / `Bevel 3.2` / `Modern Flat`, `Thin` / `Thick` / `Standard` bevels, `Standard` / `Simple` glyphs, vertical titlebar/button/screen-bar gradients, 3D proportional scrollbar & slider knobs with grip lines, and automatic high-contrast text (including dark palettes such as Retro OS 1.3).
  - ReAction (`reaction_classes.c`) dynamically reflows layout `spacing` (`0..8`), paints `WinPattern` backgrounds, applies gradient buttons/fuelgauges in `Bevel 3.2`, embossed `3D Label` highlights, 3D slider grips, and contrast-aware `FuelGauge` percentage text.
- **Live Propagation & Preview (`workbench/desktop/workbench_desktop.c`, `workbench/prefs/wb_prefs.c`, `amigados/shell/amigados.c`):**
  - `wb_desktop_apply_prefs()` pushes `rx_theme_t`, harmonizes `WBPattern` colors, updates screen & open standard window fonts live, and honors `wb_borderless` on icons.
  - `ReAction Preferences` previews changes live across all open windows on every gadget click and reverts cleanly on Cancel / Close.
  - `Palette`, `WBPattern`, `Font`, `ReAction` CLI `FROM ... USE` and `C:IPrefs` all call `wb_desktop_apply_prefs(); wb_desktop_redraw_all();`.
  - 44 hardcoded window background clears across `wb_prefs.c`, `wb_commodities.c`, `wb_commodities_ext.c`, `wb_scanner.c`, `wb_tools.c`, and `wb_utilities.c` now call `intuition_draw_window_bg(w, rp)`.
- **Verification:** `test_workbench_subsystems` (**945 / 945**), `scripts/test_theming_qemu.sh` (live 3-theme switch across open `SYS:Prefs`, `Palette`, `ReAction`, `Font`, and `ReActionDemo` windows, `MMU faults=0`, screenshots `theme_os32_bevel_live.png`, `theme_magicwb_pattern_live.png`, `theme_retro13_flat_live.png`).

## System-Wide ARexx 1.15, `arexx.class` & Hybrid POSIX Bridge

- **Dynamic ARexx Host Port Registry (`kickstart/include/rexx/storage.h`, `arexx/engine/rexxsyslib.c`):**
  - Dynamic **48-slot** registry (`MAX_AREXX_HOSTS = 48`): `arexx_register_port(name, fn, user_data)`, `arexx_unregister_port(name)`, `arexx_register_async_port(mp)`, `arexx_unregister_async_port(mp)`, `arexx_is_async_port(mp)`, `arexx_host_port_count()`.
  - `arexx_send_to_port_ex()` cooperatively yields (up to 5,000 ms via `k68_uptime_ms()` / `exec_yield()`) when targeting async ports (e.g., `arexx.class` apps and all 9 live POSIX ELF apps).
- **`rexxsyslib.library` v45+ LVOs (`kickstart/libs/os32_libs_ext.c`):**
  - `CreateRexxHostPort(basename)` (`-480`) auto-numbers slots (`BASENAME.1`..`.99`); `DeleteRexxHostPort(port)` (`-486`) drains/replies queued messages and frees port name.
  - `GetRexxVarFromMsg` (`-492`), `SetRexxVarFromMsg` (`-498`), `GetRexxBufferFromMsg` (`-516`) inspect and update the active ARexx script context (`arexx_get_active_var` / `arexx_set_active_var`) with `ENV:` / host fallback.
  - `LaunchRexxScript(script, replyport, ext, in, out)` (`-504`) executes inline or file scripts and replies a `RexxMsg` (`rm_Result1`/`rm_Result2`) onto `replyport` when provided.
- **Full NDK 3.2R4 ReAction `arexx.class` (`kickstart/libs/reaction_classes.c`):**
  - Implements `AREXX_HostName`, `AREXX_DefExtension`, `AREXX_Commands`, `AREXX_ErrorCode`, `AREXX_SigMask`, `AREXX_NoSlot`, `AREXX_ReplyHook`, `AREXX_MsgPort` across `OM_NEW`, `OM_GET`, and `OM_DISPOSE`.
  - Implements `AM_HANDLEEVENT` (`0x00590001`), `AM_EXECUTE` (`0x00590002`, `struct apExecute`), and `AM_FLUSH` (`0x00590003`) with DOS-style template parsing (`/N`, `/S`, `/F`, strings) and dual m68k register/stack callback dispatch (`A0=cmd, A1=rm`).
- **ARexx 1.15 Engine & 4 Resident Function Libraries (`arexx/engine/arexx.c`, `arexx/engine/arexx_bifs.c`):**
  - Live RTC `DATE()` (`N/S/U/E/O/I/B/C/D/M/W`) and `TIME()` (`N/S/M/H/C/L/E/R` backed by `k68_uptime_ms()`).
  - Full ARexx `ERRORTEXT(0..48)` table, `XRANGE`, `FORMAT` (fixed-point integer rounding), external function lookup (`REXX:<fn>.rexx` / `<fn>.rexx`).
  - `rexxsupport.library`: `ALLOCMEM`/`FREEMEM` (`GETSPACE`/`FREESPACE`), bounded safe `EXPORT`/`IMPORT`, `WAITPKT`, `GETARG`, `SHOWDIR`, `SHOWLIST`, `STATEF`.
  - `rexxmathlib.library`: `SIN`/`COS`/`TAN`/`ASIN`/`ACOS`/`ATAN`/`SINH`/`COSH`/`TANH`/`EXP`/`LOG`/`LOG10`/`SQRT`/`POW`/`FLOOR`/`CEIL`/`INT`.
  - `rexxdossupport.library`: `GETVAR`, `SETVAR`, `DELETEVAR`, `PATHPART`, `FILEPART`, `ADDPART`, `ABSOLUTEPATH`, `PARSEPATTERN`, `MATCHPATTERN` (Amiga `#?`/`*`/`?`).
  - `rexxreqtools.library`: `RTEZREQUEST`, `RTGETSTRING`, `RTGETLONG`, `RTFILEREQUEST` (non-blocking when headless or `NOUI`).
- **20 Resident System ARexx Ports (`arexx/engine/rexxsyslib.c`, `arexx/engine/arexx_ports.c`):**
  - Core 8 (expanded): `REXX`, `COMMAND`, `WORKBENCH`, `PRINTER`, `MULTIVIEW.1`, `AMIGAGUIDE.1`, `TEXTEDIT.1`, `CALCULATOR.1`.
  - Subsystem 12: `PREFS`, `COMMODITIES`, `EXCHANGE`, `AUDIO`, `MIDI`, `SCANNER`, `HIGHMEM`, `GDRIVE`, `DATATYPES` (113 formats), `NET` (`STATUS`/`INFO`/`RESOLVE`/`PING`), `CLOCK.1` (`TIME`/`DATE`/`TIMESTAMP`/`OPEN`), `STORAGE` (`VOLUMES`/`ASSIGNS`/`INFO`).
- **Hybrid POSIX ↔ ARexx Bridge & 9 Live ELF App Ports (`m68k_kernel/posix/posix_loaders.c`, `ndk/libamiga/amiga_elf_bridge.c`):**
  - **16-slot** `posix_rexx_port_t` table (`SYS_AMIGA_LVO` ops `27..30`): `amiga_rexx_send()`, `amiga_rexx_exec()`, `amiga_rexx_port_open()`/`close()`, `amiga_rexx_port_poll()`/`reply()` with automatic process-exit cleanup.
  - Wired across all 9 native GUI apps: `AMIGAWEB.1` (`browser/amigaweb/aw_main.c`), `BPIDE.1` (`pascal/ide/bp_ide.c`), `AMIGAPDF.1`, `AMIGAJSON.1`, `AMIGAMD.1`, `AMIWORK.1`, `AMITELNET.1`, `AMIGAWEBIRC.1`, `AMIGAFTP.1`.
- **Workbench Integration, Disk Scripts & Permanent Audit:**
  - `workbench/desktop/workbench_desktop.c`: `.rexx`/`.rx` double-click auto-exec (`RX <path>`), `Execute ARexx Script` dialog, top-level **`ARexx`** menu (`Execute ARexx...`, `Open SYS:REXX Drawer`, `System Info`, live theme presets, `ARexx Guide...`).
  - `image/mkusbimg.py` & `image/build_wb_assets.py`: `SYS:REXX/test_ipc.rexx`, `sysinfo.rexx`, `theme_switch.rexx`, `commodity_ctl.rexx`, `browser_open.rexx`, `helper_math.rexx`, `net_diag.rexx`, `amigawork_ctl.rexx`, and updated `ARexx.guide`.
  - Permanent auditor: `python3 scripts/audit_arexx.py` (7/7 checks covering all 20 resident ports, 9 ELF app ports, 4 ARexx libraries, v36/v45 LVOs, `arexx.class`, 11 `REXXC:` commands, Workbench menu/`.rexx` exec, and staged scripts/guide).

## `PV_CPUCTL` (`$FF00D000`), `C:SetCPU` & Real `680x0`/`68040`/`68060`/`mmu.library`

- **`PV_CPUCTL` Paravirtual Control Page (`$FF00D000`, `cpu_m68060/include/m68060.h`, `m68k_kernel/include/k68_kernel.h`):**
  - `0x00 MAGIC` (`0x43505536` = `"CPU6"`), `0x04 PROFILE` (`0/1/2/3/4/6` = `68000..68060`), `0x08 COMPAT` (`MOVESR`, `ADDR24`, `SELFMOD`, `ISP`, `FPSP`), `0x0C FPU_MODE` (`0/1/2/4/6`), `0x10 MMU_FLAGS` (`ENFORCER`, `FASTROM`).
  - `0x14 CACR`, `0x18 PCR`, `0x1C JIT`, `0x20 TC`, `0x24 URP`, `0x28 SRP`, `0x2C DTT0`, `0x30 FPCR`, `0x34 FPSR`.
  - `0x38 ENF_HITS`, `0x3C ENF_PC`, `0x40 ENF_VA`, `0x44/0x48 CYCLES_LO/HI`, `0x4C/0x50 INSNS_LO/HI`, `0x54 FLUSH` (write-only ATC/JIT flush).
- **CPU/FPU/MMU Compatibility Engine (`cpu_060.c`, `mmu_060.c`, `paravirt_bridge.c`):**
  - User-mode `MOVE from SR` (`0x40C0`): returns full `SR` on `68000` profile, `sr & 0x1F` with `MOVESR`, or raises `VEC_PRIV_VIOL`.
  - `fpu_mode == 0` raises `VEC_LINE_F`; interpreter fallback engaged when compat patches/Enforcer/`fpu_mode == 0`/`cpu_profile == 0` require it.
  - `ADDR24`: retries masked 24-bit VA (`va & 0x00FFFFFF`) on `TC.E==0` or invalid descriptor faults (supports both user mode and supervisor Hunk apps).
  - `ENFORCER`: allows user reads of AbsExecBase (`$0004..$0007`) silently; logs all other user page-0 data accesses and sinks writes safely.
- **Kernel MMU Helpers (`m68k_kernel/mm/libk68_mm.c`) & MuManual Libraries (`kickstart/libs/os32_libs_ext.c`):**
  - `mmu68_get_page_props()`, `mmu68_set_page_props()`, `mmu68_flush_all()` manipulate real 3-level 68060 PTE `WP`/`S`/cache-mode bits.
  - `680x0.library` (`-30` `CPUType`, `-36` `FPUType`, `-42` `MMUType`, `-48` `SetFPUExceptions`), `68040.library`/`68060.library` (`-222` `FPUControl`), `mmu.library` (`-48` `GetPageSize`, `-54` `GetMMUType`, `-84` `SetPropertiesA`, `-90` `GetPropertiesA`, `-96` `RebuildTree`, `-150` `DefaultContext`).
- **`C:SetCPU` CLI Command (`amigados/shell/amigados_cmds.c`):**
  - Profiles `68000..68060`, `FPU=NONE|68881|68882|040|060`, `FPCR=<hex>`, `MMU=ON|OFF`, `[NO]CACHE`/`INSTCACHE`/`DATACACHE`/`COPYBACK`/`BRANCHCACHE`/`SUPERSCALAR`/`JIT`/`MOVESR`/`ADDR24`/`SELFMOD`/`ISP`/`FPSP`/`FASTROM`/`ENFORCER`, `MAP <addr> <size> <WP|RW|NOCACHE|CACHE>`, `RESET`, `CHECK`, `DUMP`, `QUIET`, and scoped `RUN <cmd>` (snapshots and restores full `PV_CPUCTL_*` + `AttnFlags`).
  - Live `WORKBENCH` ARexx `GETATTR` additions: `CPU.PROFILE`, `CPU.FPU`, `CPU.ENFORCER`.

## Wave 2: App Compatibility Hardening & 14 On-Disk Aminet Hunk `.library` Ports

- **Custom Chip Safe Register Bridge (`cpu_m68060/paravirt/paravirt_bridge.c`):**
  - Intercepts `$00DFF000..$00DFFFFF` ONLY (leaving `$00BFxxxx` kernel heap untouched).
  - Live `VPOSR` (`$004`), `VHPOSR` (`$006`), `DMACONR` (`$002`, BBUSY=0), `POTGOR` (`$016`), `INTENAR` (`$01C`), `INTREQR` (`$01E`), `LISAID` (`$07C` = `0x00F8`), and bit-15 set/clear writes (`$096`, `$09A`, `$09C`) passing through to `s->ram`.
- **Exec & Intuition Hardening (`exec_core.c`, `intuition_lib.c`, `os32_intuition_ext.c`):**
  - `exec_set_function()` validates `JMP abs.l`, flushes ATC/JIT via `KPV_CPUCTL_FLUSH`, and updates `exec_sum_library()`.
  - `exec_open_library()` probes `LIBS:Compressors/<base>` for XPK sub-libraries.
  - `OpenScreenTagList()` honors `SA_Depth` and `SA_DisplayID`; `LockPubScreenList()` returns a genuine `PubScreenNode` (`"Workbench"`).
- **External ARexx Hunk Function Library Dispatch (`lvo_trampolines.S`, `rexxsyslib.c`, `arexx_bifs.c`, `arexx.c`):**
  - `k68_call_arexx_query()` (`d0=rc, a0=argstring`) + `rx_lib_call_external()` dispatches `ADDLIB()`-registered on-disk Hunk libraries via LVO `-30`.
  - `CALL` now supports both `CALL fn a, b` and `CALL fn(a, b)` parenthesized syntax.
- **14 On-Disk Clean-Room Aminet Hunk `.library` Files (`libs/aminet/`, 0 B ROM cost, NDK headers in `ndk/include_ext/`):**
  - `SYS:Libs/`: `powerpacker.library` (36.10), `xpkmaster.library` (5.2), `asyncio.library` (40.6), `identify.library` (43.1), `render.library` (40.8), `guigfx.library` (20.0), `popupmenu.library` (10.8), `screennotify.library` (1.0), `ptreplay.library` (6.6), `rexxtricks.library` (38.6), `ixemul.library` (48.0).
  - `SYS:Libs/Compressors/`: `xpkNONE.library`, `xpkSQSH.library` (LZ77), `xpkNUKE.library` (RLE).






## Wave 3: 7 New DOS Mount Handlers, Lazy `ENV:`, 7 New Exec Devices (30/30) & SANA-II v2

- **7 New DOS Mount Handlers (`kickstart/libs/dos_lib.c`, `amigados/shell/amigados_cmds.c`, `image/build_wb_assets.py`):**
  - `ZERO:` (infinite zero stream / sink), `RANDOM:` (PRNG byte stream), `FIFO:` (named FIFO streams backed by `"f:"` prefix in `g_pipes`), `CLIP:` (clipboard unit I/O via `sys_clip_read()`/`sys_clip_write()`), `AUDIO:` (PCM playback via `narrator_play_pcm16()`, capped at 16,000 samples), `TCP:` (socket stream via `net_dns_resolve()`/`bsd_socket()`/`bsd_connect()`/`bsd_send()`/`bsd_recv()`/`bsd_close_socket()`), `HTTP:` (read-only `net_http_get()` into 64 KiB spool buffer; writes fail with `ERR_FILE_PROTECTED`).
  - Lazy `ENV:` → `ENVARC:` fallback in `dos_Open()`.
  - `Type` (`type_one_file()`) routes `!dos_IsFileSystem(path)` through `dos_Open`/`dos_Read`/`dos_Close` (64 KiB cap).
  - Assets added in `Storage/DOSDrivers/` (7), `L/*-Handler` (8 incl. `ENV-Handler`), and `Devs/*.device` (7).
- **7 New Exec Devices (`m68k_kernel/sched/exec_core.c`, `kickstart/libs/sys_libs_devices.c` — 30/30 total):**
  - `ahci.device`, `nvme.device`, `usbscsi.device` (routed to `scsi.device` TD64/NSD64/`HD_SCSICMD` dispatcher).
  - `usbhid.device` (`NSDEVTYPE_INPUT`), `lpr.device` (`NSDEVTYPE_PRINTER` → `prn_write_job()`), `nullmodem.device` (2-unit loopback ring buffers), `telser.device` (Hayes AT `ATI`/`ATZ`/`ATDT <host>[:<port>]` over `bsd_socket()`).
- **SANA-II v2 Upgrade (`amiganet.device`):**
  - `DeviceLevel=2`, live statistics via `net_get_info()`, `S2_SANA2HOOK` (`0xC004`), and `S2_GETEXTENDEDGLOBALSTATS` (`0xC005`).

## Wave 4: International Locales, 30 `FORM CTRY` Countries & 26+ Binary `AMKM` Keymaps

- **Binary `AMKM` Disk-Loaded Keymaps (`image/build_wb_assets.py`, `kickstart/libs/keymap_locale_lib.c`):**
  - 276-byte binary format: `"AMKM"` magic (4 B) + `name[16]` + `Unshifted[80]` + `Shifted[80]` + `Alt[80]` + `dead[8][2]` (16 B; accents `1=acute, 2=grave, 3=circ, 4=tilde, 5=diaeresis`).
  - Emitted to `SYS:Devs/Keymaps/` (13) and `SYS:Storage/Keymaps/` (23) covering 26+ layouts (`usa1`, `usa2`, `usa0`, `gb`, `d`, `f`, `i`, `e`, `s`, `dk`, `n`, `fi`, `ch1`, `ch2`, `cdn`, `be`, `nl`, `pt`, `po`, `pl`, `cz`, `hu`, `is`, `si`, `tr`, `gr`, `ru`).
  - `keymap_load_by_name()` probes `KEYMAPS:`, `SYS:Devs/Keymaps/`, and `SYS:Storage/Keymaps/` (with built-in fallback for host tests); `keymap_load_amkm_mem()` parses from memory; `keymap_reset_dead()` resets accent state.
  - `MapRawKey()` supports Alt/AltGr layer (`km_Alt[]`), dead-key ISO-8859-1 accent composition, F1–F10 / Shift+F1–F10 (`\x9B0~`..`\x9B19~`), Help (`\x9B?~`), Insert (`\x9B40~`), PageUp (`\x9B6~`), PageDown (`\x9B5~`), Home (`\x9BH`), End (`\x9BF`).
- **30 `FORM CTRY` Country Files & Localized `locale.library` (`kickstart/libs/keymap_locale_lib.c`, `os32_libs_ext.c`):**
  - 30 structured IFF `FORM CTRY` files (84 B each: 12 B FORM header + 8 B `CTRY` chunk header + 64 B payload: `lang[16]`, `dec[4]`, `grp[4]`, `datefmt[16]`, `timefmt[16]`, `curr[8]`).
  - `OpenLocale()` loads `FORM CTRY` from `LOCALE:Countries/` or `SYS:Locale/Countries/` via `loc_parse_country_mem()`.
  - `GetLocaleStr()` (1..38: full/abbreviated weekdays & months) and `FormatDate()` (`%A/%a/%B/%b`) localized for English, Deutsch, Français, Español, and Italiano.
  - `Loc_FormatString()` adds positional specifier support (`%1$s`, `%2$ld`, `%1$lu`, `%2$lx`, `%1$c`).
- **`PREFS` ARexx Port (`arexx/engine/arexx_ports.c`):**
  - Added `KEYMAP [<name>]` and `LOCALE [<name>]` live switching verbs.

## Wave 5: AmiDock Floating Dock, Borderless WB Windows & `amiga_cpu_query()`

- **NDK / Kernel Bridge (`ndk/include_ext/amigaos68k/amiga_lvo.h`, `ndk/libamiga/amiga_elf_bridge.c`, `m68k_kernel/posix/posix_loaders.c`):**
  - `AMIGA_WB_WIN_BORDERLESS` (`0x0001`), `AMIGA_WB_WIN_POS` (`0x0002`), and `amiga_wb_win_open_at(title, x, y, w, h, flags)` (op `7`, clamped `64..1024 x 32..768`, `WFLG_BORDERLESS`).
  - `amiga_cpu_info_t` + `amiga_cpu_query(out)` (`SYS_AMIGA_LVO` op `31`), exposing live `PV_CPUCTL` profile, FPU, MMU, compat, CACR, cycle, and instruction counters to user mode.
- **AmiDock 1.0 (`apps/amidock/amidock.c`, `/usr/bin/amidock`, `SYS:WBStartup/AmiDock`, 17 KiB ELF, 186 B `.extrom` delta):**
  - Borderless bottom/top floating rounded glass capsule (`740x76`), 8 procedural GlowIcon tiles (`Shell`, `Web`, `MultiView`, `TextEdit`, `BP7 IDE`, `SysSpeed`, `Prefs`, `Calc`), hover magnification (`40->50px`) with tooltip pill, and 4 live dockies (`CPU`, `MEM`, `CLK`, `Trash`).
  - Persistent `ENVARC:Sys/amidock.prefs` (`POSITION`, `MAGNIFY`, `AUTOHIDE`, `ITEMS`).
  - ARexx port `AMIDOCK` (`AMIDOCK.1`): `PING`, `STATUS`, `POSITION <TOP|BOTTOM>`, `ADD`, `REMOVE`, `HOVER`, `LAUNCH`, `SAVE`, `QUIT`.
  - CLI flags: `--headless`/`--once`, `--selftest`, `--hover <idx>`, `--position <TOP|BOTTOM>`, `--hold-ms`/`--demo-ms <N>`.

## Wave 6: SysSpeed 1.0 System Benchmark Suite & 11-Port ARexx Audit

- **SysSpeed 1.0 (`apps/sysspeed/sysspeed.c`, `/usr/bin/sysspeed`, `SYS:Tools/SysSpeed`, 18 KiB ELF, 0 B ROM cost):**
  - 7 real measured benchmark suites using `CLOCK_MONOTONIC` and `amiga_cpu_query()` cycle/instruction counters with `volatile` sinks:
    1. `CPU Integer` (MIPS)
    2. `FPU Double` (MFLOPS, pure `+ - * /` — no `libm`)
    3. `Mem Read` (MB/s, 1 MiB sequential 32-bit read)
    4. `Mem Write` (MB/s, 1 MiB sequential 32-bit write)
    5. `Mem Copy` (MB/s, 1 MiB `memcpy`)
    6. `RTG Blit` (MPix/s, ARGB offscreen blend/copy)
    7. `Disk Seq R/W` (MB/s, 256 KiB write + read + unlink)
  - Dark-slate Workbench dashboard (`760x500`) comparing live scores against classic Amiga baselines (`A500`, `A1200`, `A3000`, `A4040`, `A4060`, `This Sys`), with `[Run All]`, `[Save Report]`, and `[Quit]`.
  - CLI flags: `--cli`, `--report <path>` (`RAM:` mapped to `/ram/`), `--selftest`, `--hold-ms <N>`.
  - ARexx port `SYSSPEED` (`SYSSPEED.1`): `PING`, `STATUS`, `RUN [idx|ALL]`, `RESULTS`, `EXPORT <path>`, `QUIT`.
- **`scripts/audit_arexx.py`:** Expanded to verify **11/11 POSIX ELF app ARexx ports** (adding `AMIDOCK` and `SYSSPEED`).

## Enhanced OS Subsystems & Complete Pascal SDK (Waves 1–6)

- **Unified Blitter & Sprite/GEL Engine (`kickstart/libs/graphics_layers.c`, `kickstart/libs/os32_gfx_ext.c`):**
  - `BltBitMap()` / `BltBitMapRastPort()` implement full Amiga minterm semantics (`$00` clear, `$30` `~S`, `$50` `~D`, `$60` XOR, `$80` AND, `$C0` copy, `$E0` OR/cookie-cut, `$F0` fill) across planar↔planar, planar→RTG, RTG→planar, and RTG↔RTG.
  - 32 sprite slots (`0..7` classic + `8..31` extended), classic word-pair & `'SPRD'` ARGB decoding via `AllocSpriteDataA()`, non-destructive GOP compositor hooks, and 32-slot GEL list (`InitGels`, `AddVSprite`, `AddBob`, `SortGList`, `DrawGList`, `DoCollision`, `SetCollision`).
- **On-Disk Shared Libraries (0 B ROM cost, 18 total in `SYS:Libs/`):**
  - `amigavector.library` (`ndk/include_ext/libraries/amigavector.h`): 2D vector path, affine transform, Bezier, AA lines, ellipses.
  - `warp3d.library` (`ndk/include_ext/libraries/warp3d.h`): software 3D context, Z-buffer, flat/Gouraud triangles, wireframe lines.
  - `amigasoundfx.library` (`ndk/include_ext/libraries/amigasoundfx.h`): sine/square/saw/tri/noise synthesis, envelope, echo, low-pass filter, mixer.
  - `poseidon.library` (`ndk/include_ext/libraries/poseidon.h`): USB device enumeration, VID/PID/class lookup.
  - `ptreplay.library`: upgraded with real 4-channel ProTracker `PTMixPCM` software mixer (LVO `-174`) and full sample-length parsing in `PTSetupMod`.
- **AHI Audio Input Sampling (`m68k_kernel/audio/ahi_device.c`):**
  - Enabled `m->record = TRUE`, added lazy 32 KiB S16LE capture ring buffer, mirrored playback into capture ring, real `CMD_READ` (with 440 Hz sine fallback), and exported `ahi_play_pcm_s16le()` / `ahi_capture_pcm()`.
- **New `SYS_AMIGA_LVO` (499) Operations (`m68k_kernel/posix/posix_loaders.c`, `ndk/libamiga/amiga_elf_bridge.c`, `ndk/include_ext/amigaos68k/amiga_lvo.h`):**
  - Op `32`: `amiga_audio_ctl(subop, buf, len, rate)` — play PCM, capture PCM, MIDI send note, MIDI status.
  - Op `33`: `amiga_net_ctl(subop, arg1, arg2)` — live IPv4/MAC/link/MTU query, DNS resolve.
  - Op `34`: `amiga_printer_ctl(subop, out_buf)` — printer status/prefs query, print test page.
  - Op `35`: `amiga_scanner_ctl(subop, out_buf)` — scanner prefs query, preview pixel count.
  - Op `36`: `amiga_usb_enum(out_buf, max_devs)` — enumerate xHCI / virtual USB devices (5 devices).
- **Pascal SDK (`pascal/sdk/`, `pascal/include/`, `pascal/units/`, `pascal/examples/`):**
  - `libbp7sdk_amiga.a` & `libbp7sdk_posix.a` (5 modules, `-ffunction-sections -fdata-sections`, 0 `elf2hunk` warnings).
  - **44 `.pas` units**, **13 `.inc` headers**, **13 example programs**, compiler `PAS_MAX_UNITS=96`, `-Fi` default include paths, `%a0` pointer return ABI, `const ShortString` literal conversion, and `S_ISREG()` directory filtering.
  - Audited by `scripts/audit_pascal_sdk.py`.

## Window-Attached Menus & 4-Edge Docked Toolbars (`toolbar.library` v47.1)
- **On-disk Hunk library:** `SYS:Libs/toolbar.library` (`libs/aminet/toolbar_lib.c`, 0 B ROM cost), NDK header `ndk/include_ext/libraries/toolbar.h`, kernel engine `m68k_kernel/gui/win_toolbar_core.c` (linked in `.text`).
- **LVOs (routing through `intuition.library` `IntuitionControlA` LVO `-1212`):**
  - `-30 TB_CreateA(a0=tags)`, `-36 TB_Dispose(a0=strip)`, `-42 TB_AddTileA(a0=strip, a1=tags)`, `-48 TB_AddTileStruct(a0=strip, a1=tile)`
  - `-54 TB_AttachWindow(a0=win, a1=strip, d0=dockEdge)`, `-60 TB_DetachWindow(a0=win, d0=dockEdge)`
  - `-66 TB_SetTileAttrsA(a0=strip, d0=tileID, a1=tags)`, `-72 TB_GetTileAttrsA(a0=strip, d0=tileID, a1=tags)`
  - `-78 TB_SetWindowMenu(a0=win, a1=menu, d0=attachToWindow)`, `-84 TB_GetWindowMenuMode(a0=win)`
  - `-90 TB_TriggerTile(a0=win, d0=dockEdge, d1=tileID)`, `-96 TB_GetStripRect(a0=win, d0=dockEdge, a1=outBox)`
  - `-102 TB_SetVisible(a0=win, d0=dockEdge, d1=visible)`, `-108 TB_RefreshWindowChrome(a0=win)`
- **Dock edges:** `TB_DOCK_TOP` (0), `TB_DOCK_BOTTOM` (1), `TB_DOCK_LEFT` (2), `TB_DOCK_RIGHT` (3), `TB_DOCK_MENUBAR` (4).
- **Graphics & states:** `TBG_ARGB32` (alpha/scaled), `TBG_IMAGE` (`struct Image *`), `TBG_BUILTIN` (`TBI_NEW=1`..`TBI_FOLDER=24`), `TBF_SEPARATOR`, `TBF_DISABLED`, `TBF_TOGGLE`, `TBF_CHECKED`, `TBF_SHOWLABEL`, hover tooltip pills, and menu-equivalent `IDCMP_MENUPICK` dispatch.
- **Intuition / ReAction / MUI Extensions:**
  - Intuition: `WFLG_WINDOWMENU`, `WA_WindowMenu`, `WA_ToolbarTop..Right`, `SetWindowMenuMode(win, attach)`.
  - ReAction `window.class`: `WINDOW_WindowMenu`, `WINDOW_ToolbarTop..Right`, `WMHI_MENUPICK`.
  - MUI `MUIC_Window`: `MUIA_Window_WindowMenu`, `MUIA_Window_ToolbarTop..Right`.
- **POSIX ELF Bridge (`SYS_AMIGA_LVO` op `37`):** `amiga_wb_win_chrome(handle, subop, arg1, arg2)`, `AMIGA_WB_WIN_MENU`, `AMIGA_WB_EV_MENUPICK` (8), `AMIGA_WB_EV_TOOLBAR` (9).

## AmigaOS 3.1/3.2 BOBs, Upgraded Blitter & GPU Acceleration
- **Headers:** `kickstart/include/graphics/gels.h`, `ndk/include_ext/graphics/gels.h`, `ndk/include_ext/hardware/blit.h`, `host_ukernel/include/gpu_hw.h`.
- **GELs / BOBs / AnimOb Engine (`m68k_kernel/gui/gels_bobs_engine.c`, `.text`):**
  - Exact NDK 3.2 `VSprite` (60B), `DBufPacket` (12B), `Bob` (32B), `collTable` (64B), `GelsInfo` (38B), `AnimComp` (38B), `AnimOb` (40B) + `VSF_RTG_ARGB32=0x0080`.
  - `InitGels`, `InitMasks`, `AddVSprite`, `RemVSprite`, `AddBob`, `RemIBob`, `SortGList` (`(Y,X)` + `Before`/`After` topological sort), 2-pass `DrawGList` (`SAVEBACK`, `DBuffer`, `BOBSAWAY`, `PlanePick`/`PlaneOnOff`, tight dirty rect), `SetCollision`, `DoCollision` (boundary `TOPHIT|BOTTOMHIT|LEFTHIT|RIGHTHIT` + pixel-accurate `CollMask`), `GetGBuffers`, `FreeGBuffers`, `InitGMasks`, `AddAnimOb`, `Animate` (`ANFRACSIZE=6`, `RINGTRIGGER`).
- **Upgraded Blitter (`kickstart/libs/graphics_layers.c`, `os32_gfx_ext.c`):**
  - ECS/AGA `BLTSIZV`/`BLTSIZH`, Inclusive/Exclusive Area Fill (`BLTCON1` bits 4/3/2 in `DESC=1`), Hardware Line Mode (`BLTCON1` bit 0), `BLTZERO` (`gfx_hw_blt_zero_flag()`), `BltBitMapMask` (LVO10 `%d7` plane mask + `LONG` return), `BltClear` (`flags & 4`/`flags & 2`), `BltPattern` (`AreaPtrn`/`AreaPtSz`), `BltMaskBitMapRastPort` (`ClipRect` + paravirt `CMD=10`), `QBlit`/`QBSBlit` (`CLEANME=0x40`).
- **Host GPU Acceleration (`host_ukernel/`):**
  - PAT Write-Combining (`PAT4=WC` in `MSR 0x277`, `vmm_map_wc()` capped at 64 MiB), `gpu_hw_common.c` (Intel Gen4–Xe2/Arc BCS, AMD R300–RDNA4/APU SDMA/RBBM, NVIDIA NV04–Blackwell `PMC_BOOT_0`/NV2D packet encoders + 64-bit paired-pixel fill/blit/copy/BE-bswap).
  - Loadable `.kmod` drivers (7 total): `gfx_rtg.kmod` v2.0, `gpu_intel.kmod`, `gpu_amd.kmod`, `gpu_nvidia.kmod`.
  - Paravirt `PV_FB_*` registers (`0x58..0x7C`) & `PV_FB_CMD` `8..12` (accel fill, blit minterm/alpha/colorkey, masked BOB blit, GPU info string, VBlank wait).
- **POSIX ELF Bridge (`SYS_AMIGA_LVO` op `38`):** `AMIGA_LVO_GPU_BLT_CTL` (`amiga_gpu_ctl`: subop 0 = query `amiga_gpu_info_t`, 1 = accel fill, 2 = accel blit).
- **VirtualBox Diagnostics:** `ukernel_main.c` only calls `acpi_poweroff()` on explicit `PV_SYS_CMD==1`; unexpected 68060 halts print `reason/PC/SR/FA/FSLW` to the framebuffer and stay open. `image/mkvbox.py` orders `<Hardware>` XML in standard VirtualBox XSD sequence.

## Reconciled System Totals & Waves B–F Additions

*(Authoritative totals verified against `scripts/audit_*.py`; earlier wave sections above reflect incremental counts at the time each wave landed.)*

- **FD-Mapped Modules / LVOs:** **85** modules, **1,201** LVOs (`scripts/audit_ndk32_lvos.py`).
- **Disk Shared Libraries (`SYS:Libs/`):** **43** `.library` files including **19** clean-room Aminet Hunk `.library` ports in `libs/aminet/` (added `amigavector`, `warp3d`, `amigasoundfx`, `poseidon`, `toolbar`, `classact` v41.2).
- **ReAction / BOOPSI Classes (`SYS:Classes/`):** **39 / 39** registered classes + ClassAct 2.0/3.3 compatibility.
- **Exec Devices (`SYS:Devs/`):** **30 / 30** standard & extended devices (NSD/TD64/NSD64/SANA-II v2).
- **DOS Mount Handlers (`SYS:L/`):** **18 / 18** handlers (standard + `GDrive`, `HTTP`, `TCP`, `AUDIO`, `CLIP`, `FIFO`, `Null`, `RANDOM`, `ZERO`) + **2** `FileSystem_Trans` tables.
- **DataTypes (`SYS:Classes/DataTypes/`):** **120** `.datatype` class files (v47.4 cross-platform + web + modern media).
- **Workbench Apps / Prefs / Commodities:** **16** Commodities (`SYS:Tools/Commodities/`), **29** Prefs editors (`SYS:Prefs/`), **107 / 107** canonical AmigaDOS commands, **7** x86_64 microkernel `.kmod` drivers.
- **ARexx 1.15 Ports:** **20** resident system ports + **14** live POSIX ELF app ports (`AMIGAWEB`, `BPIDE`, `AMIGAPDF`, `AMIGAJSON`, `AMIGAMD`, `AMIWORK`, `AMITELNET`, `AMIGAWEBIRC`, `AMIGAFTP`, `AMIDOCK`, `SYSSPEED`, `AMINETSEARCH`, `AIXDEV`, `AIXHELP` — see `scripts/audit_arexx.py`).
- **13-Theme Live Engine (`m68k_kernel/gui/theme_engine.c`):** Presets `wb13`, `wb20`, `wb31` (default), `wb4`, `mac7`, `aqua`, `macos`, `win95`, `winxp`, `win11`, `beos`, `next`, `gem`; persisted in `ENV:/ENVARC:Sys/theme.prefs` (`FORM PREF` `THME`); controlled via `SYS:Prefs/Themes` and `THEME [LIST|SHOW|SET <id|slug|name> [SAVE]]`.
- **AminetSearch 1.0 & AmI x64 Dev 1.0 / `amigaconv`:** GUI Aminet browser (`AMINETSEARCH` port) exporting & compiling into `AmI x64 Dev` (`AIXDEV` port) via ARexx; `amigaconv` converts Lattice C, SAS/C & C++, HiSoft C/C++, StormC, VBCC, Maxon C/C++, and older Amiga GCC projects. `BP7IDE` remains installed alongside `AmI x64 Dev`.
- **Expanded NDK & GCC 13.3.0 Compilers:** Clean-room linker archives `libauto.a`, `libnix_amiga.a`, `libclassact.a`, `libmui.a` + 3rd-party headers (`reqtools.h`, `openurl.h`, `triton.h`, `gtlayout.h`, `classact.h`). Native MC68060 compilers: `gcc`, `g++`, `gfortran`, `gcc -x objective-c` (`cc1obj`), `g++ -x objective-c++` (`cc1objplus`) + `libobjc.a`/`libobjc.so.4.0.0`, and `bpc`/`tpc`/`fpc` (45 units, 14 includes, 15 examples).
- **AmigaPDF 2.0 & AmI x64 Help 1.0 (`apps/amigawork/amigapdf/`, `apps/aixhelp/`):** Shared clean-room C11 PDF 1.4 engine (`pdf_core.c`, zlib `/FlateDecode`, `/Outlines`, `/Link` annotations, search, styled page renderer, thumbnails, 2-up spread, rotation, Light/Sepia/Night modes). `AmigaPDF 2.0` uses `toolbar.library` window-attached menus + docked icon toolbar; `AmI x64 Help 1.0` indexes all 10 PDF manuals in `SYS:Documentation/PDF/` with cross-manual search.

## Mixed-Mode Z-Order Screens, Enhanced Sprites & BOBs (Library & `SYS_AMIGA_LVO` op `40`)

- **New `.text` Engine (`m68k_kernel/gui/gfx_screen_sprite_engine.{h,c}`):** Moved View/ViewPort/DBufInfo and the sprite engine out of `kickstart/libs/os32_gfx_ext.c` (`.extrom`) into `.text`, keeping both ROM regions comfortably under budget (`.extrom` `1,045,826 / 1,048,576 B`, `0x40 + .text + .data` `522,924 / 524,288 B`).
- **Mixed-Mode Z-Order Screens (`intuition.library` + compositor):**
  - Appended `sc_DisplayID`, `sc_ModeFlags`, `sc_ScaleXNum/Den`, `sc_ScaleYNum/Den`, `sc_ZOrder` strictly after offset 346 of `struct Screen` (zero ABI breaks).
  - `OpenScreenTagList` parses `SA_Left`, `SA_Top`, `SA_DisplayID`, `SA_BitMap`, `SA_Colors`, `SA_Colors32`, `SA_Behind` and allocates independent per-screen backing `BitMap`s (planar `Planes[]` for classic/HAM/EHB modes, `BMF_RTG_ARGB32` for RTG modes) + `ColorMap`s + `RasInfo`.
  - `gfx_composite_screens_zorder()` composites open screens back-to-front with HAM6, HAM8, EHB (half-bright pens `32..63`), planar LUT, and RTG ARGB32 scanline decoders, aspect scaling, 2-px Amiga copper separator bars, and ViewPort-bound sprite Z-clipping. Preserves Workbench (`g_wb_screen`) contents directly when it shares `dst_bm`.
  - Fixed `ScreenDepth()` (`SDEPTH_TOFRONT=0`, `SDEPTH_TOBACK=1`), implemented `ScreenPosition()` (`SPOS_RELATIVE`/`SPOS_ABSOLUTE`/`SPOS_MAKEVISIBLE`), synced `ViewPort` offsets in `MoveScreen()`/`MakeScreen()`, and implemented real `AllocScreenBuffer()`/`FreeScreenBuffer()`/`ChangeScreenBuffer()` swaps with active-buffer free guard.
- **Enhanced Hardware Sprites (`SimpleSprite` + `ExtSprite`):**
  - ViewPort binding (`vp` inherits `ColorMap` pens `16..31` and is occluded by overlapping front screens in Z-order), AGA 16/32/64-px widths, `SPRITEA_XReplication`/`SPRITEA_YReplication` (1/2/4×), `GSTAG_SPRITE_NUM`, `GSTAG_ATTACHED` (aligned even/odd 16-color sprite pairs), `GSTAG_SOFTSPRITE`, configurable Z-priority (`gfx_sprite_set_zpriority()`), and pixel-accurate sprite-to-sprite & sprite-to-playfield collision bitmask (`gfx_sprite_get_collisions()` / `gfx_sprite_peek_collisions()`).
  - Real `MakeVPort`, `MrgCop`, `LoadView`, `ScrollVPort`, `AllocDBufInfo`/`FreeDBufInfo`, and `ChangeVPBitMap`.
- **Enhanced BOBs & GELs (`m68k_kernel/gui/gels_bobs_engine.c`):**
  - Fast direct ARGB32 scanline planar-to-RTG blitter using `ViewPort->ColorMap`/`RastPort->ColorMap` LUT (replacing per-pixel `SetAPen`/`WritePixel`), direct planar cookie-cut destination write, `VSF_ALPHA_BLEND` (`0x4000U`) true ARGB32 alpha blending (`a=1..254`) + paravirt 2D blit fast path for opaque unmasked BOBs, `InitMasks` alpha awareness, and `gels_get_last_collision_mask()` tracking pairwise + border hits in `DoCollision()`.
- **System-Call Bridge (`SYS_AMIGA_LVO` op `40`, `AMIGA_LVO_GFX_SCENE_CTL`):**
  - Shared ABI in `ndk/include_ext/amigaos68k/amiga_lvo.h`, marshaled safely with `u_copy_from`/`u_copy_to` and exact buffer sizing (`gfx_scene_spr_buf_bytes()`, `gfx_scene_bob_buf_bytes()`) in `m68k_kernel/posix/posix_loaders.c`, C wrappers in `ndk/libamiga/amiga_elf_bridge.c`, and screen/BOB handler body in `kickstart/libs/os32_gfx_ext.c` (`.extrom`) delegating sprite subops to `gfx_sprite_scene_op()` (`.text`).
  - Subops: Screens `0..6` (`SCR_OPEN`, `CLOSE`, `DEPTH`, `MOVE`, `SET_PALETTE`, `BLIT_RECT`, `QUERY_STACK`), Sprites `10..15` (`SPR_ALLOC`, `FREE`, `SET_PIXELS`, `MOVE`, `COLLISIONS`, `SHOW`), BOBs `20..25` (`BOB_CREATE`, `DESTROY`, `SET_PIXELS`, `UPDATE`, `DRAW_ALL`, `COLLISIONS`).


