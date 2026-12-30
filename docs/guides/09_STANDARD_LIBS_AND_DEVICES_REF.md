# Manual 09: Standard AmigaOS 3.1/3.2 Libraries & Devices Reference

> **AmI x64 v0.7 Documentation Suite** | **Manual 09 of 10** | **Audit Score:** **85** FD-mapped modules, **1,201** LVOs, **39/39** ReAction classes, **30/30** Exec devices (`scripts/audit_ndk32_lvos.py`, `scripts/audit_devices_handlers.py`).

## 1. Core ROM-Resident Kickstart & Workbench Libraries

All standard Kickstart/Workbench 3.1/3.2 libraries report `40.x`–`47.x` compatible versions, match **180/180** verified NDK 3.2R4 struct field offsets, and support GCC 13.3.0 via `__amiga_lvo_call()`.

| Library | Version | Key Capabilities |
|---|---|---|
| `exec.library` | `40+` | Tasks, Semaphores, MsgPorts, Memory Pools, Interrupts, `SetFunction`, `CachePreDMA`/`PostDMA`, `SumKickData` |
| `dos.library` | `40+` | Files, Locks, `Examine`/`ExNext`, `ReadArgs`, `DoPkt`/`SendPkt`, `LockRecord`, `LoadSeg`/`HUNK_OVERLAY`, `CreateProc` |
| `intuition.library` | `47.x` | Screens, Windows, Scrollbars, Gadgets, Menus, Modal `Request()`, `WA_WindowMenu`, `WA_Toolbar*` |
| `graphics.library` | `47.x` | Planar/RTG `BitMap`, `RastPort`, OCS/ECS/AGA Blitter, GELs/BOBs/VSprites, Regions, DisplayInfo, `TextFont` |
| `layers.library` | `47.x` | Smart/simple clipping, `CreateUpfrontHookLayer`, `HideLayer`/`ShowLayer`, `DoHookClipRects`, `BackFill` |
| `utility.library` | `47.x` | `TagItem`, `Stricmp`, `VSNPrintf`, `SDivMod64`/`UDivMod64`, Hooks, Date conversions |
| `datatypes.library` | `47.4` | Universal object loader across **120** `.datatype` classes (`GID_PICTURE`, `SOUND`, `MOVIE`, `ARCHIVE`, `DISKIMAGE`, `DOCUMENT`) |
| `dtclass.library` | `47.3` | Base DataType engine (`ObtainEngine`) |
| `icon.library` | `44+` | Planar + GlowIcons (`FORM ICON` ARGB), ToolTypes, DefIcons |
| `diskfont.library` / `bullet.library` | `47.x` | Bitmap, Compugraphic Intellifont (`CGI2`), TrueType, OpenType/WOFF |
| `gadtools.library` / `asl.library` | `47.x` | Classic gadgets, menus, File/Font/ScreenMode requesters |
| `commodities.library` | `47.2` | All 28 NDK 3.2R4 LVOs (`-30..-204` incl. `CopyBrokerList`, `FreeBrokerList`, `BrokerCommand`, `MatchIX`) |
| `amigaguide.library` | `47.x` | Hypertext `.guide` parsing & navigation |
| `locale.library` / `keymap.library` | `47.x` | 30 `FORM CTRY` countries, 60 `FORM CTLG` catalogs, 26+ `AMKM` keymaps, AltGr & dead keys |
| `iffparse.library` | `47.x` | EA IFF-85 streaming (`InitIFFasDOS`, `InitIFFasFile`, `FORM PREF/CTLG/ILBM/8SVX`) |
| `workbench.library` | `47.x` | AppIcons, AppWindows, AppMenuItems |
| `rexxsyslib.library` | `45/47` | Full ARexx 1.15 IPC, `CreateRexxHostPort`, `GetRexxVarFromMsg`, `LaunchRexxScript` |
| `bsdsocket.library` | `4.x` | BSD TCP/IP, `WaitSelect`, `SetErrnoPtr`, `SocketBaseTagList`, DNS cache |
| `expansion.library` | `40+` | AutoConfig boards (incl. PicassoIV Zorro III `2167`/`24`) |
| `lowlevel.library` / `realtime.library` / `nonvolatile.library` | `40+` | Joyport/keys, Players/Conductors, NVRAM storage |
| `translator.library` | `43.1` | Clean-room English -> ARPAbet phoneme translation for `narrator.device` |
| `mathffp` / `mathtrans` / `mathieee*` | `40+` | Motorola FFP & IEEE 754 single/double math libraries |
| `version.library` / `colorwheel.library` | `40+` | Compatibility version queries & colorwheel helper |
| `680x0` / `68040` / `68060` / `mmu.library` | `46.15` | Real CPU/FPU/MMU introspection & PTE attribute control (`SetPropertiesA`, `GetPropertiesA`) |

## 2. All 43 On-Disk `SYS:Libs/*.library` Files

`68040.library`, `68060.library`, `680x0.library`, `Picasso96API.library`, `amigaguide.library`, `asl.library`, `bsdsocket.library`, `bullet.library`, `camd.library`, `colorwheel.library`, `commodities.library`, `cybergraphics.library`, `datatypes.library`, `diskfont.library`, `dtclass.library`, `expansion.library`, `gadtools.library`, `icon.library`, `iffparse.library`, `keymap.library`, `locale.library`, `lowlevel.library`, `mathffp.library`, `mathieeedoubbas.library`, `mathieeedoubtrans.library`, `mathieeesingbas.library`, `mathieeesingtrans.library`, `mathtrans.library`, `mmu.library`, `nonvolatile.library`, `openurl.library`, `realtime.library`, `reqtools.library`, `resource.library`, `rexxmathlib.library`, `rexxsupport.library`, `rexxsyslib.library`, `rtg.library`, `screennotify.library`, `translator.library`, `version.library`, `workbench.library` *(plus Aminet Hunk ports in Manual 10)*.

## 3. ReAction OS 3.2, ClassAct 2.0/3.3 & Clean-Room MUI 3.8/5

### All 39/39 ReAction / BOOPSI Classes (`SYS:Classes/`)

- **Core Classes:** `window.class`, `requester.class`, `arexx.class`, `resource.library`
- **Gadgets:** `layout`, `button`, `string`, `checkbox`, `chooser`, `listbrowser`, `integer`, `clicktab`, `scroller`, `slider`, `fuelgauge`, `radiobutton`, `space`, `speedbar`, `getfile`, `getfont`, `getscreenmode`, `getcolor`, `palette`, `sketchboard`, `texteditor`, `page`, `datebrowser`, `virtual`, `colorwheel`, `gradientslider`, `tapedeck`, `tabs`, `listview`
- **Images:** `bevel`, `bitmap`, `drawlist`, `glyph`, `label`, `led`, `penmap`

**ClassAct 2.0/3.3:** Supported via both built-in BOOPSI classes and disk `classact.library` v41.2 (verified against Aminet `ClassAct_CTEx` and `DiskMaster2`).

### Clean-Room MUI 3.8 / MUI 5 (`muimaster.library` v20.68060)

29 LVOs (`-30..-234`), full BOOPSI ABI, `MUIPrefs`, `PSI`, disk `.mcc` plugin loader (`MCC_Query`), plus **17 built-in MCCs**: `BetterString`, `Textinput`, `NList`, `NListview`, `NFloattext`, `NBalance`, `TextEditor`, `Textinputscroll`, `Busy`, `Lamp`, `Urltext`, `Hyperlink`, `TheButton`, `TheBar`, `TheBarVirt`, `Aboutbox`, and `Listtree`.

## 4. All 30/30 Exec Devices (`SYS:Devs/*.device`)

All devices implement `OpenDevice`/`CloseDevice`, `NSCMD_DEVICEQUERY` (`0x4000`), exact NDK 3.2R4 ABI offsets, and return `IOERR_NOCMD` (`-3`) for unsupported commands.

| Group | Devices | Notes / Standards |
|---|---|---|
| **Storage (8)** | `scsi.device`, `pcblk.device`, `ahci.device`, `nvme.device`, `usbscsi.device`, `trackdisk.device`, `mfm.device`, `carddisk.device` | TD64, NSD64 (`0xC000..0xC003`), `ETD_*`, `HD_SCSICMD` |
| **Virtual Disks (3)** | `ramdrive.device`, `trackfile.device` v2.4, `cd.device` 40.1 | `RAD:`, 8 ADF/HDF units (`TF*` 106-byte `TrackFileUnitData`), `CD_INFO` |
| **Console & Input (5)** | `console.device`, `input.device`, `keyboard.device`, `gameport.device`, `usbhid.device` | `NSDEVTYPE_INPUT`, rawkey/IEvents |
| **Serial, Net & Comm (5)** | `serial.device`, `parallel.device`, `amiganet.device`, `nullmodem.device`, `telser.device` | `IOExtSer@80`, `IOExtPar@52`, **SANA-II v2**, Hayes AT over TCP |
| **Audio, Speech & MIDI (3)** | `audio.device`, `ahi.device` v6.6, `midi.device` v40.1 | `IOAudio@34/38`, `NSDEVTYPE_AUDIOARD=8`, USB-MIDI 1.0 |
| **Imaging & Print (3)** | `printer.device` v40.2, `lpr.device`, `scanner.device` v40.1 | PDF/Epson/HP/Canon USB+WiFi, eSCL/BJNP |
| **Core Utility (3)** | `timer.device`, `clipboard.device`, `narrator.device` v37.7 | Multi-unit clipboard + `CBD_CHANGEHOOK`, Klatt-80 5-formant cascade/parallel speech (16 kHz) |

## 5. Key RTG Libraries

- **`cybergraphics.library` v41.20:** 22 LVOs (`IsCyberModeID`, `BestCModeIDTagList`, `LockBitMapTagList`, `ReadPixelArray`/`WritePixelArray`, `ScalePixelArray`, `WriteLUTPixelArray`, `DoCDrawMethodTagList`).
- **`Picasso96API.library` v2.40 / `rtg.library` v40.3994:** 28 LVOs (`p96AllocBitMap`, `p96LockBitMap`, `p96OpenScreenTagList`, `p96PIP_OpenTagList`, `p96GetBoardDataTagList` reporting live GPU chip/VRAM).
