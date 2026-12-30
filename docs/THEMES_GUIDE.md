# AmI x64 v0.7 — 13-Theme Engine Guide

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

AmI x64 v0.7 includes a live, zero-reboot **13-theme window chrome, menu, palette, and desktop pattern engine** (`m68k_kernel/gui/theme_engine.c`), persisted in `ENV:Sys/theme.prefs` and `ENVARC:Sys/theme.prefs` as an IFF `FORM PREF` chunk (`THME`). Cold boot defaults to **`[2] wb31` (Workbench 3.1/3.2)**.

## Available Themes (13 Presets)

| ID | Slug | Display Name | Chrome Style & Palette |
|---:|------|--------------|------------------------|
| 0 | `wb13` | Workbench 1.3 | Classic Amiga blue background, white/orange accents, sharp square gadgets |
| 1 | `wb20` | Workbench 2.0 | Classic 4-color grey 3D bevel with recessed borders |
| 2 | `wb31` | Workbench 3.1/3.2 | Refined OS 3.2 default with subtle slate-blue active titlebar |
| 3 | `wb4` | Workbench 4 | Glossy sapphire/silver OS 4 bevels & deep blue desktop |
| 4 | `mac7` | Mac OS 7 | System 7 monochrome horizontal pinstripe titlebars |
| 5 | `aqua` | Mac OS X Aqua | Brushed gel silver chrome + red/yellow/green traffic-light buttons |
| 6 | `macos` | Mac OS Current | Light frosted flat chrome with minimal hairlines |
| 7 | `win95` | Windows 95 | Classic teal desktop + raised grey 3D beveled frames |
| 8 | `winxp` | Windows XP | Luna royal-blue rounded gradient titlebars + warm beige panels |
| 9 | `win11` | Windows 11 | Fluent light Mica hairlines + crisp blue backdrop |
| 10 | `beos` | BeOS | Iconic yellow left-aligned tab titlebars |
| 11 | `next` | NeXT PC | Solid black titlebars + charcoal desktop |
| 12 | `gem` | GEM | Atari/PC GEM double-bordered black window frames |

## Switching Themes via GUI (`SYS:Prefs/Themes`)

1. Open `SYS:Prefs/Themes` (from the `Prefs` drawer or type `THEMES` in `AmI x64 Shell`).
2. Select any of the 13 presets from the scrollable list — the embedded **live preview box** updates immediately showing window chrome, titlebar, buttons (`OK` / `Cancel`), and text field styling.
3. Choose:
   - **Save** — applies live and writes `ENV:Sys/theme.prefs` + `ENVARC:Sys/theme.prefs` (persists across reboots).
   - **Use** — applies live and writes `ENV:Sys/theme.prefs` only (reverts on reboot).
   - **Cancel** — restores the previous active theme and closes the window.

## Switching Themes via Shell CLI (`THEME`)

```text
THEME LIST                 List all 13 presets (* marks active theme)
THEME SHOW                 Display current theme ID, slug, and name
THEME SET <name|slug|id>   Switch theme immediately (session only)
THEME SET win95 SAVE       Switch theme and persist to ENVARC:Sys/theme.prefs
```

## ARexx & Compatibility Notes

- The `WORKBENCH` ARexx port supports live theme changes (e.g., `RX REXX:theme_switch.rexx OS32|MAGICWB|RETRO13|DARK`).
- Changing themes updates active windows, ReAction gadgets, menus, `toolbar.library` icon strips, and `AmI x64 Shell` chrome instantaneously with **zero reboot**.
- Queried system versions (`Kickstart 40.68` / `Workbench 40.42`) never change across themes.

## Icon Set Selector (`SYS:Prefs/IconSets` & `ICONSET` CLI)

AmI x64 v0.7 ships **9 clean-room original icon sets** (`image/build_iconsets.py`, 16 dual-state Normal/Selected `40x36` ARGB `FORM ICON` `.info` files per pack = **144 icons** in `SYS:Prefs/Presets/IconSets/<slug>/`). Well-known Aminet packs (`StandardMagicWB.lha`, `StandardGlowIcons.lha`, NewIcons, Ken's Icons, MasonIcons) are freeware/postcardware or derived from proprietary artwork without permissive redistribution licenses, and AROS Gorilla derives from GNOME Gorilla — so all built-in sets are self-designed clean-room art, while user-dropped `.info` packs are auto-discovered.

| ID | Slug | Display Name | Style |
|---:|------|--------------|-------|
| 0 | `os13` | AmigaOS 1.3 | 4-color flat blue/white/orange/black WB 1.3 |
| 1 | `os20` | AmigaOS 2.0 | 4-color grey/white/black/blue embossed WB 2.0 |
| 2 | `os31` | AmigaOS 3.1 (MagicWB) | 8-color shaded slate, steel-blue & peach |
| 3 | `os32` | AmigaOS 3.2 (GlowIcons) | Default 32-bit gradient icons + amber glow |
| 4 | `os4` | AmigaOS 4 (Glossy) | Glossy sapphire/cyan ARGB + specular sheen |
| 5 | `mac` | Mac OS (Aqua/Finder) | Aluminum drives, glossy Aqua folders & mesh trash |
| 6 | `windows` | Windows (Explorer) | Golden manila folders, 3D drives & recycling bin |
| 7 | `beos` | BeOS (Isometric) | Isometric tilted warm-gold, teal & RGB-accent icons |
| 8 | `next` | NeXTSTEP (Mono 3D) | Monochrome grayscale 3D tiles & NeXT cube drives |

### GUI & CLI Usage
- Open **`SYS:Prefs/IconSets`** (from `Prefs`, **Tools → IconSets Prefs...**, or `ICONSET` in `AmI x64 Shell`). Features a live **2×4 icon showcase**, Normal/Selected toggle, **Skin All `.info` Icons** toggle, **Borderless** toggle, **Match Theme**, **Rescan**, and `Save`/`Use`/`Cancel` (`ENVARC:Sys/iconset.prefs`, `FORM PREF` `ICST` chunk).
- Drop any custom `.info` pack (using `<role>.info` or `def_<role>.info` filenames plus optional `manifest.txt`) into `SYS:Prefs/Presets/IconSets/<CustomPack>/` and click **Rescan** or run `ICONSET RESCAN`.

```text
ICONSET LIST                          List all 9 built-in + custom icon sets
ICONSET SHOW                          Show active set, override & borderless flags
ICONSET SET <slug|name|id> [SAVE] [BORDERLESS|FRAMED]
ICONSET MATCH [SAVE]                  Switch to the icon set matching the active theme
ICONSET RESCAN                        Discover custom packs in SYS:Prefs/Presets/IconSets/
```

