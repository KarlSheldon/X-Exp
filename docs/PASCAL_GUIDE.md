# Borland Pascal 7.0 with Objects & Free Pascal SDK Guide (MC68060)

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

AmigaOS68k includes a **100% clean-room native MC68060 Pascal toolchain and full OS SDK** supporting both classic **Borland Pascal 7.0 with Objects** (`{$MODE TP}`) and modern **Free Pascal** (`{$MODE OBJFPC}{$H+}`), with dual execution backends (`-Tamiga` AmigaDOS Hunk and `-Tposix` ELF32), **44 Pascal units**, **13 `.inc` include headers**, **`libbp7sdk_{amiga,posix}.a`**, **13 example programs**, and a classic Borland-blue Workbench GUI + VT100 `--tui` IDE (`bp` / `fp`).

## Toolchain & SDK Layout

| Binary / Path | Purpose |
| --- | --- |
| `/usr/bin/bpc` (symlinks: `tpc`, `fpc`) | Clean-room native MC68060 Pascal compiler (`pascal/compiler/`, `PAS_MAX_UNITS=96`, `-Fi` include path support) |
| `/usr/bin/bp` (symlink: `fp`, Workbench `BP7IDE`) | Classic Borland-blue Workbench GUI (`768×544` ARGB) + VT100 `--tui` IDE (`pascal/ide/`) |
| `/usr/share/bp7/lib/libbp7rtl_{amiga,posix}.a` | Core BP7/FPC runtime libraries (freestanding Hunk & glibc ELF32) |
| `/usr/share/bp7/lib/libbp7sdk_{amiga,posix}.a` | Enhanced SDK runtime (`bp7_sdk_gfx`, `bp7_sdk_gfx2d3d`, `bp7_sdk_audio`, `bp7_sdk_net_rexx`, `bp7_sdk_sys_io`) |
| `/usr/share/bp7/include/*.inc` | 13 shared constant/type/LVO include headers |
| `/usr/share/bp7/units/*.pas` | 44 clean-room Pascal units covering BP7, Turbo Vision, Graphics/2D/3D, Audio, Network, ARexx, Print/Scan, USB & System |
| `/usr/share/bp7/examples/*.pas` | 13 ready-to-compile demonstration programs |
| `SYS:Libs/*.library` | 18 on-disk Hunk shared libraries including `amigavector`, `warp3d`, `amigasoundfx`, `poseidon`, and upgraded `ptreplay` |
| `build/linux-full/bpc_host` | Host cross-compiler (`bpc_host -Tamiga` / `-Tposix`) for CI/dev builds |

## ABI Notes (Dual Target `-Tamiga` & `-Tposix`)

- **Pointer Return ABI:** m68k GCC returns pointers (`void *`, `char *`) in `%a0` and integers (`uint32_t`, `int32_t`) in `%d0`. All SDK C functions bound to Pascal `: Pointer` or `: PChar` return `void *` / `char *`.
- **String Parameter ABI:** All `external` Pascal unit string parameters use `ShortString` (`const uint8_t *`), so `-Mtp` (`bpc`) and `-Mobjfpc` (`fpc`) share one exact ABI (with `pas_codegen.c` routing `const ShortString` literals through `emit_as_sstr_ptr`).
- **Hunk Purity:** `libbp7rtl_amiga.a`, `libbp7sdk_amiga.a`, and all 18 on-disk `SYS:Libs/*.library` files avoid 64-bit integer div/mod helpers, guaranteeing **0 `elf2hunk` warnings**.
- **Directory Safety:** `file_readable()` checks `S_ISREG(st.st_mode)` via `stat()`, preventing `uses Locale` / `uses Devices` from matching `SYS:Locale` directories on PFS3.

## Complete Unit Catalog (44 `.pas` Units)

- **Core RTL & BP7 (6):** `System`, `SysUtils`, `Dos`, `Crt`, `Strings`, `Objects`
- **Turbo Vision (5):** `Drivers`, `Views`, `Menus`, `Dialogs`, `App`
- **Graphics, Blitter, Sprites, 2D/Vector & 3D (7):** `Graphics`, `Blitter`, `Sprites`, `Gfx2D`, `VectorGfx`, `Warp3D`, `Gfx3D`
- **Sound, SFX, MOD, MIDI & Input Sampling (6):** `Audio`, `AHI`, `SoundFX`, `ModPlayer`, `Midi`, `AudioInput`
- **Network & ARexx (4):** `Network`, `Sana2`, `Internet`, `ARexx`
- **Native AmigaOS, System, Print/Scan, USB & DriverKit (16):** `Exec`, `AmigaDOS`, `Intuition`, `Workbench`, `SystemExt`, `MuManual`, `HighMem`, `DataTypes`, `Commodities`, `Locale`, `Keymap`, `Devices`, `Printing`, `Scanning`, `USB`, `DriverKit`

## Include Headers (13 `.inc` Files in `/usr/share/bp7/include/`)

`amiga_types.inc`, `lvo_offsets.inc`, `blitter.inc`, `sprites.inc`, `gfx2d.inc`, `gfx3d.inc`, `audio.inc`, `network.inc`, `arexx.inc`, `printing.inc`, `scanning.inc`, `usb.inc`, `driverkit.inc`.

## Example Programs (13 Files in `/usr/share/bp7/examples/`)

| File | Highlights |
| --- | --- |
| `hello_bp7.pas` | `{$MODE TP}` OOP (`TShape`/`TRectObj` VMT), `ShortString`, `set of Char`, variant `record`, nested proc, `inline($4E/$71)`, FPU math |
| `fpc_modern.pas` | `{$MODE OBJFPC}` `class`/`override`/`is`, `try..except..raise`, `generic TBox<T>` |
| `tv_demo.pas` | Turbo Vision menu bar, status line, modal dialog, window, label & button |
| `amiga_native.pas` | Native AmigaDOS Hunk calling `PutStr`, `SysBase`/`AvailMem`, `OpenLibrary('intuition.library')` |
| `blitter_sprite_demo.pas` | 8 Amiga minterms (`$00`..`$F0`), alpha/colorkey/2× scale, classic + RTG sprite collision (GUI + headless) |
| `vector_2d_demo.pas` | `amigavector.library`, AA lines, gradients, circles, ellipses, cubic Bezier & affine transforms |
| `engine_3d_demo.pas` | Z-buffered lit 3D cube, pyramid & sphere + `warp3d.library` driver query alongside 2D vector panel (GUI + headless) |
| `sound_studio_demo.pas` | `amigasoundfx.library` synth + echo/LPF, `ptreplay.library` 4-ch `PTMixPCM` mixer, MIDI note, AHI playback & capture + RMS |
| `net_sana2_demo.pas` | IPv4 parse/format, UDP loopback echo, SANA-II query/MAC, URL parse, HTTP GET builder, DNS localhost |
| `arexx_host_demo.pas` | `rexxsyslib.library`, ARexx host port creation/poll/close, inline `RETURN 6 * 7` → `42` |
| `driver_template.pas` | Exec device driver RomTag (`0x4AFC`, `NT_DEVICE`) & IO reply skeleton |
| `library_template.pas` | Shared library RomTag (`0x4AFC`, `NT_LIBRARY`) & `FindTask` skeleton |
| `print_scan_usb_demo.pas` | `SystemExt`, `MuManual`, `HighMem`, `DataTypes`, `Commodities`, `Locale`, `Keymap`, `Printing`, `Scanning`, `USB` (`poseidon.library`) |

## Verification Suites

```sh
# Audit all 44 units, 13 .inc headers, SDK libs, Hunk libs & cross-compile all 13 examples x 2 targets
python3 scripts/audit_pascal_sdk.py

# Host cross-compile check (26 binaries, zero elf2hunk warnings)
bash pascal/tests/test_pascal_host.sh

# Live QEMU MC68060 verification suites (sequential, MMU faults=0)
python3 scripts/test_pascal_gfx_qemu.sh
python3 scripts/test_pascal_2d3d_qemu.sh
python3 scripts/test_pascal_audio_qemu.sh
python3 scripts/test_pascal_net_rexx_qemu.sh
python3 scripts/test_pascal_io_usb_qemu.sh
```

## Window-Attached Menus & Toolbars (`Toolbar.pas` / `toolbar.inc`)
- `Toolbar.pas` wraps `SYS:Libs/toolbar.library` v47.1 on `-Tamiga` and `SYS_AMIGA_LVO` op `37` (`amiga_wb_win_chrome`) on `-Tposix`.
- Example: `pascal/examples/toolbar_winmenu_demo.pas` (demonstrates a 5-menu window-attached menu bar plus 4 simultaneous docked strips: `TOP 36x32`, `LEFT 32x32`, `RIGHT 28x28`, `BOTTOM 48x24`, custom ARGB32 icon + built-in GlowIcons, and `IDCMP_MENUPICK` dispatch).
- QEMU test: `python3 scripts/test_toolbar_winmenu_qemu.sh`

## BOBs, Upgraded Blitter & GPU Acceleration (`Blitter.pas` / `Sprites.pas`)
- `Blitter.pas` / `blitter.inc`: adds `TGfxGPUInfo`, `TBlitNode`, `BLT_CLEANME`, `GPU_CAP_*`, `BltMaskBitMapRastPort`, `BltTemplate`, `BltPattern`, `BltClear`, `QBlit`, `QBSBlit`, and `GetGfxGPUInfo` (uses `PV_FB_*` on `-Tamiga` and `SYS_AMIGA_LVO` op `38` on `-Tposix`).
- `Sprites.pas` / `sprites.inc`: adds `TBob`, `TDBufPacket`, `TGelsInfo`, `TAnimComp`, `TAnimOb`, `InitMasks`, `InitGMasks`, `GetGBuffers`, `FreeGBuffers`, `AddAnimOb`, `Animate`, and `RemBob`.
- Example: `pascal/examples/bobs_blitter_gpu_demo.pas` (demonstrates GPU info query, Blitter minterms/scale/alpha/colorkey, and animated Z-sorted BOBs with collision detection).
- QEMU test: `python3 scripts/test_bobs_blitter_gpu_qemu.sh`
