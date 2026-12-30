# Clean-Room MUI 3.8 / MUI 5 Support (`muimaster.library` v20.68060)

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

AmigaOS68k includes a 100% clean-room implementation of Magic User Interface (`muimaster.library` v20.60, ID `muimaster 20.68060 (MUI 3.8/5)`) compiled into the 1 MiB Extended Kickstart ROM (`$00E00000`).

## Architecture Overview

| Component | Source File | Responsibility |
|---|---|---|
| BOOPSI ABI Core | `kickstart/libs/boopsi_core.c` | `MakeClass`, `FreeClass`, `AddClass`, `RemoveClass`, `NewObjectA`, `DisposeObject`, `SetAttrsA`, `GetAttr`, `NextObject`, `INST_DATA` |
| MUI Core & LVOs | `kickstart/libs/mui_core.c` | All 29 `muimaster.library` LVOs (`-30..-234`), `Notify`, `Family`, `Menustrip`/`Menu`/`Menuitem`, `Application`, `Window`, `Aboutmui`, `Dataspace`, `Configdata`, `Datamap`, `Objectmap`, `Textdata`, `Process`, `Slave`, external `.mcc`/`.mcp` loader via `MCC_Query(0)` |
| Themes, Text & Layout | `kickstart/libs/mui_layout_draw.c` | 4 themes (`Classic`, `MagicWB`, `Modern`, `Contrast`), IFF `PREF`/`MUIP` save/load, `\33` text engine, 24 frame types, weighted `Group` layout solver, `Area` input/focus/short-help |
| Standard Widgets | `kickstart/libs/mui_widgets.c` | `Rectangle`, `Balance`, `Text`, `Fontdisplay`, `Image`, `Bitmap`, `Bodychunk`, `Pixmap`, `Dtpic`, `String`, `Argstring`, `Keyadjust`, `Gauge`, `Scale`, `Prop`, `Scrollbar`, `Numeric`, `Slider`, `Knob`, `Levelmeter`, `Numericbutton`, `Cycle`, `Radio`, `Register`, `Title`, `Virtgroup`, `Scrollgroup`, `Colorfield`, `Coloradjust`, `Palette`, `Pendisplay`, `Poppen`, `Gadget`, `Boopsi`, `Imagedisplay` |
| Lists & Popups | `kickstart/libs/mui_lists.c` | `List`, `Listview`, `Floattext`, `Dirlist`, `Imagebrowser`, `Volumelist`, `Scrmodelist`, `Applist`, `Cclist`, `Pubscreenlist`, `Popstring`, `Popobject`, `Poplist`, `Popscreen`, `Popasl` |
| Built-in MCCs | `kickstart/libs/mui_mcc.c` | `BetterString.mcc`, `Textinput.mcc`, `NList.mcc`, `NListview.mcc`, `NFloattext.mcc`, `NBalance.mcc`, `TextEditor.mcc`, `Textinputscroll.mcc`, `Busy.mcc`, `Lamp.mcc`, `Urltext.mcc`, `Hyperlink.mcc`, `TheButton.mcc`, `TheBar.mcc`, `TheBarVirt.mcc`, `Aboutbox.mcc` |
| Prefs & PSI | `workbench/prefs/wb_mui_prefs.c` | 5-tab `SYS:Prefs/MUI` (`MUI:MUI`) live-preview preferences app, `MUI:PSI` Public Screen Inspector, `MUIPrefs`/`MUI` & `PSI` CLI commands |

## `muimaster.library` LVO Table (Bias -30)

All 29 LVOs match the standard AmigaOS MUI 3.8/5 jump table:
- `-30` `MUI_NewObjectA` / `-36` `MUI_DisposeObject` / `-42` `MUI_RequestA`
- `-48` `MUI_AllocAslRequest` / `-54` `MUI_AslRequest` / `-60` `MUI_FreeAslRequest`
- `-66` `MUI_Error` / `-72` `MUI_SetError`
- `-78` `MUI_GetClass` / `-84` `MUI_FreeClass`
- `-90` `MUI_RequestIDCMP` / `-96` `MUI_RejectIDCMP` / `-102` `MUI_Redraw`
- `-108` `MUI_CreateCustomClass` / `-114` `MUI_DeleteCustomClass`
- `-120` `MUI_MakeObjectA` / `-126` `MUI_Layout`
- `-156` `MUI_ObtainPen` / `-162` `MUI_ReleasePen`
- `-168` `MUI_AddClipping` / `-174` `MUI_RemoveClipping`
- `-180` `MUI_AddClipRegion` / `-186` `MUI_RemoveClipRegion`
- `-192` `MUI_BeginRefresh` / `-198` `MUI_EndRefresh`
- `-216` `MUI_Show` / `-222` `MUI_Hide` / `-228` `MUI_LayoutObj` / `-234` `MUI_Offset`

## Disk Layout & Assigns

During boot, `S:Startup-Sequence` creates:
```
Assign MUI: SYS:MUI
Assign LIBS: MUI:Libs ADD
```
- `MUI:MUI` / `SYS:Prefs/MUI` — MUI Preferences GUI (`MUIPrefs`)
- `MUI:PSI` — Public Screen Inspector (`PSI`)
- `MUI:Libs/mui/` — Disk-loaded external Hunk `.mcc`/`.mcp` classes (includes `DemoGauge.mcc`)
- `MUI:Demos/MUIShowcase` — Compiled NDK Example 11 (`11_mui_showcase`)
- `MUI:Docs/MUI.guide` — AmigaGuide reference

## CLI Usage

```
MUIPrefs                                         ; Open 5-tab GUI (when Workbench is active)
MUIPrefs SHOW                                    ; Print active theme, spacing, class count
MUIPrefs THEME CLASSIC|MAGICWB|MODERN|CONTRAST [SAVE]
MUIPrefs SPACING <h> <v> [SAVE]
MUIPrefs SAVE | RESET | CLASSES | APPS
PSI [LIST]                                       ; Open PSI GUI or list public screens
```

Preferences persist in IFF `FORM PREF`/`MUIP` format at `ENV:MUI/Global.prefs` (Use) and `ENVARC:MUI/Global.prefs` (Save).

## NDK Support & Examples

- SFD: `ndk/sfd_ext/muimaster_lib.sfd` (generates GCC 13.3.0 `inline/muimaster.h`, `proto/muimaster.h`, `lvo/muimaster_lib.i`)
- Headers: `libraries/mui.h`, `clib/muimaster_protos.h`, `mui/*_mcc.h`
- Runtime: `libamiga.a` provides `CallHookPkt` (via `__amiga_call_hook`), `CallHook`, `DoMethodA`/`DoMethod`, `DoSuperMethodA`/`DoSuperMethod`, `CoerceMethodA`/`CoerceMethod`, `SetSuperAttrs`, and `DoSuperNew`.
- **`ndk/examples/11_mui_showcase.c`** (`MUI:Demos/MUIShowcase`): 4-tab Register showcase exercising standard widgets, notifications, `NList`, `TextEditor`, `TheBar`, `Busy`, `Lamp`, `Urltext`, `Dtpic`, `Dataspace`, private MCC, and disk-loaded `DemoGauge.mcc`. Supports `--selftest` and `--hold <sec>`.
- **`ndk/examples/12_mui_external_mcc.c`** (`MUI:Libs/mui/DemoGauge.mcc`): Clean-room Amiga Hunk shared library `.mcc` using `RTC_MATCHWORD` (`0x4AFC`), `RTF_AUTOINIT`, and `MCC_Query(0)` at LVO `-30`.
