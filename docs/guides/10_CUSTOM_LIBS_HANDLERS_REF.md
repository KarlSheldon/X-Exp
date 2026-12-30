# Manual 10: Custom Libraries, Handlers & Extensions Reference

> **AmI x64 v0.7 Documentation Suite** | **Manual 10 of 10** | **Scope:** Every new, custom, non-standard, and Aminet extension library, DOS mount handler, paravirtual register interface, POSIX bridge op, and `.kmod` driver.

## 1. New Clean-Room OS Extension Libraries

### `toolbar.library` v47.1 — Window-Attached Menus & 4-Edge Toolbars

- **Binary:** `SYS:Libs/toolbar.library` (`libs/aminet/toolbar_lib.c`, 0 B ROM cost), kernel engine `m68k_kernel/gui/win_toolbar_core.c`, header `<libraries/toolbar.h>`.
- **Dock Edges:** `TB_DOCK_TOP` (0), `TB_DOCK_BOTTOM` (1), `TB_DOCK_LEFT` (2), `TB_DOCK_RIGHT` (3), `TB_DOCK_MENUBAR` (4).
- **Graphics & Flags:** `TBG_ARGB32`, `TBG_IMAGE`, `TBG_BUILTIN` (`TBI_NEW=1`..`TBI_FOLDER=24`), `TBF_SEPARATOR`, `TBF_DISABLED`, `TBF_TOGGLE`, `TBF_CHECKED`, `TBF_SHOWLABEL`.

| LVO | Function | Registers | Purpose |
|---:|---|---|---|
| `-30` | `TB_CreateA` | `a0=tags` | Create toolbar strip |
| `-36` | `TB_Dispose` | `a0=strip` | Free toolbar strip |
| `-42` | `TB_AddTileA` | `a0=strip, a1=tags` | Append icon/tile via TagList |
| `-48` | `TB_AddTileStruct` | `a0=strip, a1=tile` | Append tile struct |
| `-54` | `TB_AttachWindow` | `a0=win, a1=strip, d0=edge` | Dock strip to window edge |
| `-60` | `TB_DetachWindow` | `a0=win, d0=edge` | Detach strip |
| `-66` | `TB_SetTileAttrsA` | `a0=strip, d0=id, a1=tags` | Update tile state/label/icon |
| `-72` | `TB_GetTileAttrsA` | `a0=strip, d0=id, a1=tags` | Query tile attributes |
| `-78` | `TB_SetWindowMenu` | `a0=win, a1=menu, d0=attach` | Attach fixed menu bar to window top |
| `-84` | `TB_GetWindowMenuMode` | `a0=win` | Query window-menu mode |
| `-90` | `TB_TriggerTile` | `a0=win, d0=edge, d1=id` | Trigger tile programmatically |
| `-96` | `TB_GetStripRect` | `a0=win, d0=edge, a1=box` | Return docked strip bounding rect |
| `-102` | `TB_SetVisible` | `a0=win, d0=edge, d1=vis` | Show/hide strip |
| `-108` | `TB_RefreshWindowChrome` | `a0=win` | Redraw chrome & adjust border |

Intuition/ReAction/MUI tags: `WFLG_WINDOWMENU`, `WA_WindowMenu`, `WA_ToolbarTop..Right`, `WINDOW_WindowMenu`, `WINDOW_Toolbar*`, `MUIA_Window_WindowMenu`, `MUIA_Window_Toolbar*`.

### `highmem.library` v1.0 (`PV_HMEM` @ `$FF00C000`)

12 LVOs (`-30..-96`) providing >4 GiB PC RAM discovery, 2032 MiB bank switching at `$80000000`, 16 MiB supervisor aperture at `$F2000000`, pinned Exec Fast RAM, 64-bit extents, and `RAD:` creation/removal.

### `classact.library` v41.2 & Theme Engine (`THME`)

- **`classact.library` v41.2** (`libs/aminet/classact_lib.c`): Clean-room bridge exposing ClassAct 2.0/3.3 gadget/window initialization helpers for legacy apps.
- **13-Theme Engine** (`m68k_kernel/gui/theme_engine.c`): Non-standard `ENV:/ENVARC:Sys/theme.prefs` (`FORM PREF` `THME` chunk) storing active preset (`0..12`) across all Intuition/ReAction/MUI/toolbar windows.

## 2. Clean-Room Aminet Hunk `.library` Ports (`libs/aminet/` — 0 B ROM Cost)

All **47** on-disk Hunk `.library` binaries built from clean-room C modules in `libs/aminet/` (44 in `SYS:Libs/` + 3 XPK compressors in `SYS:Libs/Compressors/`):

| Library | Version | Header | Purpose |
|---|---|---|---|
| `powerpacker.library` | `36.10` | `libraries/powerpacker.h` | PP20 decrunch/file loading |
| `xpkmaster.library` | `5.2` | `libraries/xpk.h` | Unified compression/encryption dispatcher |
| `xpkNONE` / `xpkSQSH` / `xpkNUKE` | `1.x` | `SYS:Libs/Compressors/` | XPK sub-libraries (Store, LZ77, RLE) |
| `asyncio.library` | `40.6` | `libraries/asyncio.h` | Buffered async file I/O |
| `identify.library` | `43.1` | `libraries/identify.h` | Hardware/board/alert identification |
| `render.library` | `40.8` | `render/render.h` | Histogram, quantization, dithering |
| `guigfx.library` | `20.0` | `guigfx/guigfx.h` | Picture/DrawHandle conversion & scaling |
| `popupmenu.library` | `10.8` | `libraries/popupmenu.h` | Context popup menus |
| `screennotify.library` | `1.0` | `libraries/screennotify.h` | Workbench close/open notifications |
| `ptreplay.library` | `6.6` | `libraries/ptreplay.h` | ProTracker MOD playback + `PTMixPCM` (`-174`) |
| `rexxtricks.library` | `38.6` | `libraries/rexxtricks.h` | Extended ARexx utility functions |
| `ixemul.library` | `48.0` | — | POSIX compatibility shim for older Aminet apps |
| `amigavector.library` | `1.0` | `libraries/amigavector.h` | 2D vector paths, Bezier, AA lines, affine xform |
| `warp3d.library` | `4.0` | `libraries/warp3d.h` | Software 3D context, Z-buffer, flat/Gouraud tris |
| `amigasoundfx.library` | `1.0` | `libraries/amigasoundfx.h` | Waveform synth, ADSR, echo, low-pass, mixer |
| `poseidon.library` | `4.x` | `libraries/poseidon.h` | USB device enumeration & VID/PID lookup |
| `toolbar.library` | `47.1` | `libraries/toolbar.h` | Window-attached menus & 4-edge toolbars |
| `classact.library` | `41.2` | `libraries/classact.h` | ClassAct 2.0/3.3 compatibility helpers |
| `wbstart.library` | `2.x` | `libraries/wbstart.h` | Launch Workbench apps with WBStartup message |
| `mpega.library` | `2.x` | `libraries/mpega.h` | Clean-room MPEG audio stream decoding |
| `agl.library` / `aglu.library` / `aglut.library` | `3.x` | `GL/gl.h`, `GL/glu.h`, `GL/glut.h` | Clean-room StormMesa OpenGL/GLU/GLUT subset |
| `gtlayout.library` | `47.2` | `libraries/gtlayout.h` | GadTools layout engine (44 LVOs `-30..-282`) |
| `inovamusic.library` | `3.1` | `libraries/inovamusic.h` | MOD/MED/OKTA/OldST/PP20 music player (24 LVOs `-30..-168`) |
| `candogfx.library` | `1.0` | `libraries/candogfx.h` | ILBM brush/palette/wipe/text helpers (19 LVOs `-30..-138`) |
| `cando.library` | `3.0` | `libraries/cando.h` | CanDo v3 `FORM DECK` runtime (17 LVOs `-30..-126`) |
| `fifo.library` | `38.4` | `libraries/fifo.h` | Matt Dillon named FIFO library (6 LVOs `-30..-60`) |
| `filesysbox.library` | `54.2` | `libraries/filesysbox.h` | FUSE-compatible filesystem layer (14 LVOs `-30..-108`) |
| `usergroup.library` | `4.5` | `libraries/usergroup.h` | AmiTCP POSIX uid/gid/passwd/group/crypt (39 LVOs `-30..-258`) |
| `codesets.library` | `6.22` | `libraries/codesets.h` | UTF-8/16/32, ISO-8859-1/15, CP1252, Amiga-1251, Base64 (27 LVOs) |
| `z.library` | `51.2` | `libraries/z.h` | Clean-room zlib 1.2.13 API (41 LVOs `-30..-270`) |
| `zlib.library` | `3.2` | `libraries/zlib.h` | `.gz` file & memory compression (20 LVOs `-30..-144`) |
| `xfdmaster.library` | `39.15` | `libraries/xfdmaster.h` | GZip/PP20/XPK/IMP! decrunch + Hunk check (22 LVOs) |
| `xadmaster.library` | `13.1` | `libraries/xadmaster.h` | ZIP/TAR/GZIP/LHA unarchiving + CRC16/32 (25 LVOs) |
| `iff.library` | `23.2` | `libraries/iff.h` | FORM reader/writer + ByteRun1 ILBM (19 LVOs `-30..-150`) |
| `newicon.library` | `40.1` | `libraries/newicon.h` | NewDiskObject + ChunkyImage remap (9 LVOs `-30..-78`) |
| `boards.library` | `3.1` | `libraries/boards.h` | Expansion board ID lookup & `FindConfigDev` (6 LVOs) |
| `disassembler.library` | `40.5` | `libraries/disassembler.h` | MC680x0 disassembler + `ds_PutProc` callback (bias `-66`) |
| `cdplayer.library` | `37.0` | `libraries/cdplayer.h` | Virtual CD-DA drive, TOC & volume (12 LVOs, `io_ptr` in `a5`) |
| `ttengine.library` | `7.2` | `libraries/ttengine.h` | Scalable text rendering + `TT_Pixmap` (17 LVOs) |
| `triton.library` | `6.115` | `libraries/triton.h` | Intuition-backed Triton GUI windows (35 LVOs `-30..-234`) |
| `bgui.library` | `41.11` | `libraries/bgui.h` | BOOPSI GUI class registry & layout helpers (28 LVOs) |
| `amigaini.library` | `6.0` | `libraries/amigaini.h` | In-memory INI `[Group]`/`Key=Value` parser/writer (30 LVOs) |
| `jpeg.library` | `6.2` | `libraries/jpeg.h` | JFIF marker scanner + baseline DCT encode/decode (10 LVOs) |

### Additional Clean-Room NDK Linker Archives & 3rd-Party Headers

- **Archives (`NDK:Lib/`):** `libauto.a`, `libnix_amiga.a`, `libclassact.a`, `libmui.a`.
- **Headers (`NDK:Include_H/libraries/`):** `reqtools.h`, `openurl.h`, `triton.h`, `gtlayout.h`, `classact.h`, `inovamusic.h`, `candogfx.h`, `cando.h`, `fifo.h`, `filesysbox.h`, `usergroup.h`, `codesets.h`, `z.h`, `zlib.h`, `xfdmaster.h`, `xadmaster.h`, `iff.h`, `newicon.h`, `boards.h`, `disassembler.h`, `cdplayer.h`, `ttengine.h`, `bgui.h`, `amigaini.h`, `jpeg.h`.

## 3. All 32+ DOS Mount Handlers (`SYS:L/` & `DEVS:DOSDrivers/`)

| Handler | Mount Name | Standard / New | Description |
|---|---|---|---|
| **`GDrive-Handler`** | `GDRIVE:` (`GD0:`) | **NEW** | Google Drive virtual filesystem (`FS_TYPE_GDRIVE=17`) via `/usr/sbin/gdrived` |
| **`HTTP-Handler`** | `HTTP:` | **NEW** | Read-only HTTP/HTTPS GET stream (64 KiB spool buffer) |
| **`HTTPS-Handler` / `URL-Handler`** | `HTTPS:` / `URL:` | **NEW** | URL-scheme HTTP/HTTPS stream reader (`URL:http://...`) |
| **`FTP-Handler`** | `FTP:` | **NEW** | Passive FTP `RETR` stream (`FTP:[user:pass@]host[:port]/path`) |
| **`TCP-Handler` / `INET-Handler`** | `TCP:` / `INET:` | **NEW** | Direct BSD TCP stream (`TCP:host/port`, GeekGadgets `INET:`) |
| **`AUDIO-Handler` / `AHI-Handler`** | `AUDIO:` / `AHI:` | **NEW** | Direct PCM audio playback (`FREQUENCY/`/`F/`, `BITS/`/`B/`, `CHANNELS/`/`C/`) |
| **`MIDI-Handler`** | `MIDI:` | **NEW** | Raw MIDI Note On & SysEx stream to `midi_subsystem.c` |
| **`CLIP-Handler`** | `CLIP:` | **NEW** | Clipboard unit stream I/O (`CLIP:0`) |
| **`FIFO-Handler`** | `FIFO:` | **NEW** | Named inter-process FIFO streams (paired with `fifo.library`) |
| **`APipe-Handler`** | `APIPE:` | **NEW** | Command execution pipe (`APIPE:<cmd>` stdout capture / stdin spool) |
| **`AWNPipe-Handler`** | `AWNPIPE:` | **NEW** | Named bidirectional pipe with ARexx GUI directive `"ok\n"` ack |
| **`Device-Handler`** | `DEV:` | **NEW** | Raw block device/volume access (`DH*` write-protected by default) |
| **`MEM-Handler`** | `MEM:` | **NEW** | Raw memory stream `MEM:<LEN>[/<START>]` (dec/oct/`0x`/`$`, ROM write-protected) |
| **`ID-Handler`** | `ID:` | **NEW** | Monotonic 16-digit zero-padded unique decimal ID generator |
| **`root-handler`** | `ROOT:` | **NEW** | Virtual directory listing all mounted volumes & assigns (`Lock`/`Examine`/`ExNext`) |
| **`Spool-Handler`** | `SPOOL:` / `PS:` / `PDF:` | **NEW** | Direct print/PDF spooler streams via `prn_write_job` |
| **`Null-Handler` / `NOP-Handler`** | `NULL:` / `NOP:` | **NEW** | Bit-bucket sink/EOF stream (matches `NIL:`) |
| **`RANDOM-Handler`** | `RANDOM:` | **NEW** | PRNG byte stream |
| **`ZERO-Handler`** | `ZERO:` | **NEW** | Infinite zero-byte stream / sink |
| **`KingCON-handler` / `ViNCEd-Handler`** | `KCON:` / `KRAW:` / `VNC:` / `VCON:` / `VRAW:` / `NEWCON:` | **Aminet** | Cooked/raw console handler aliases |
| **`ENV-Handler`** | `ENV:` | **Standard+** | Lazy `ENV:` -> `ENVARC:` fallback on read |
| **`Ram-Handler`** | `RAM:` | Standard | Dynamic Exec/POSIX RAM disk |
| **`Con-Handler`** | `CON:` / `RAW:` | Standard | Interactive/raw console |
| **`Aux-Handler`** | `AUX:` | Standard | Interactive serial handler |
| **`Port-Handler`** | `PRT:`/`SER:`/`PAR:` | Standard | Printer, serial & parallel streams |
| **`Queue-Handler`** | `PIPE:`/`QUEUE:` | Standard | Named command pipes |
| **`Speak-Handler`** | `SPEAK:` | Standard | Klatt-80 5-formant speech output (5.0 s / 80,000-sample buffer) |
| **`ProfFileSystem`** | `DH0:` / `SYS:` | Standard+ | Primary PFS3 filesystem |
| **`FastFileSystem`** | `DF0:` / `RAD:` | Standard | Classic Amiga OFS/FFS |
| **`CrossDOSFileSystem`** | `PC0:` / `DH1:` | Standard | FAT12/16/32 cross-platform disk access |
| **`CDFileSystem`** | `CD0:` | Standard | ISO 9660 / Joliet / Rock Ridge |

Plus **`MountImage` Container VFS (`FS_TYPE_ARCHIVE=16`)** mounting `.adf`, `.adz`, `.hdf`, `.iso`, `.bin/.cue`, `.img`, and archives, and **`RAD:` High-Mem RAM Drives** (`RAD0:`..`RAD3:`).

## 4. `SYS_AMIGA_LVO` (#499) Hybrid POSIX <-> AmigaOS Bridge

Header: `<amigaos68k/amiga_lvo.h>` (link `-lamiga_elf`).

| Opcode | Wrapper / Function | Purpose |
|---:|---|---|
| `0..6` | `amiga_open_library`, `close_library`, `__amiga_lvo_call`, `mount_container`, `unmount_container`, `dt_probe`, `sysbase` | Core Exec/Library/VFS/DT bridge |
| `7..15` | `amiga_wb_win_open[_at]/blit/poll_event/set_title/close`, `open_file/drawer`, `downloads_get/set_dir`, `dt_decode_argb` | Workbench ARGB surface GUI & Downloads |
| `16..23` | `GD_IPC_MOUNT..GD_IPC_SET_QUOTA` | `gdrived` <-> kernel `GDRIVE:` IPC |
| `24..26` | `amiga_mem_query`, `amiga_dt_decode_text`, `amiga_wb_print_window/file` | HighMem stats, DT text decode, Print Preview |
| `27..30` | `amiga_rexx_send/exec/port_open/close/poll/reply` | Hybrid ARexx 1.15 IPC bridge |
| `31` | `amiga_cpu_query` | Live `PV_CPUCTL` profile/cycles/insns |
| `32..36` | `amiga_audio_ctl`, `net_ctl`, `printer_ctl`, `scanner_ctl`, `usb_enum` | Audio/MIDI, Net, Print, Scan & USB APIs |
| `37` | `amiga_wb_win_chrome` | Window-attached menus & 4-edge toolbars |
| `38` | `amiga_gpu_ctl` | Hardware GPU info, accel fill & accel blit |
| `39` | `amiga_mem_list_tasks/read/write` | Safe memory & task inspection |
| `40` | `amiga_gfx_scene_ctl` (`scr_*`, `spr_*`, `bob_*`) | Mixed-mode Z-order screens (RTG/HAM6/HAM8/EHB), AGA/ViewPort sprites & alpha-blended BOBs |

## 5. Paravirtual Control Pages & Microkernel `.kmod` Drivers

- **`PV_HMEM` (`$FF00C000`):** Extended >4 GiB RAM pool, 2 GiB bank selector, `RAD:` extents.
- **`PV_CPUCTL` (`$FF00D000`):** CPU profile (`68000`–`68060`), FPU, MMU, Enforcer, ATC/JIT flush, cycle/insn counters.
- **`PV_FB_GPU_*` (`0x58..0x7C`, `CMD 8..12`):** Hardware GPU accel fill, minterm/alpha/colorkey blit, masked BOB blit, info string, VBlank wait.
- **7 Loadable x86_64 `.kmod` Drivers:** `sample_drv.kmod`, `gfx_rtg.kmod` (v2.0 PAT-WC), `gpu_intel.kmod`, `gpu_amd.kmod`, `gpu_nvidia.kmod`, `audio_ac97.kmod`, `printer_spool.kmod` (v1.2).
