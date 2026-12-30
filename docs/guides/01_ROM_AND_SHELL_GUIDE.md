# Manual 01: AmI x64 Rom v.07 & AmI x64 Shell User Guide

> **AmI x64 v0.7 Documentation Suite** | **Manual 01 of 10** | **Compatibility:** Kickstart 3.1/3.2 (`40.68`), Workbench 3.1/3.2 (`40.42`), AmigaDOS 3.1/3.2, ARexx 1.15, POSIX `glibc 2.39`.

## 1. System Architecture & Branding

**AmI x64 Rom v.07** is a clean-room dual-kernel operating system pairing a UEFI **x86_64 microkernel** with a native **MC68060 CPU/FPU/MMU** execution environment and an **AmigaOS 3.1/3.2** compatible Kickstart/Exec/DOS/Intuition layer.

| Component | Display Brand | Compatibility Version Reported |
|---|---|---|
| ROM / Kernel | **AmI x64 Rom v.07** | Kickstart `40.68` (3.1/3.2 compatible) |
| Desktop Environment | **AmI x64 v0.7** | Workbench `40.42` (3.1/3.2 compatible) |
| Command Shell | **AmI x64 Shell** | AmigaDOS 3.1/3.2 Shell + POSIX `glibc 2.39` |

All non-compatibility banners, titlebars, and About boxes use the **AmI x64** names, while `exec.library`, `version.library`, `SysBase->LibNode.lib_Version`, and DOS version queries return `40.68`/`40.42` so classic Amiga software installs and runs unmodified.

## 2. Boot Sequence & UEFI Microkernel

1. **UEFI Bootloader (`BOOTX64.EFI`):** Locates ACPI RSDP, GOP framebuffer (`1024x768` default), loads `ukernel.elf`, `kickstart31.rom` (512 KiB -> `$00F80000`), `kickstart31_ext.rom` (1 MiB -> `$00E00000`), and all **7** host `.kmod` expansion drivers before calling `ExitBootServices`.
2. **Host x86_64 Microkernel (`host_ukernel/`):**
   - Initializes Physical Memory Manager (PMM) discovering both low (`< 4 GiB`) and high (`>= 4 GiB`) PC RAM pools.
   - Configures ACPI/LAPIC/IOAPIC/SMP, PAT Write-Combining (`PAT4=WC` in `MSR 0x277`), PCI/PCIe enumeration, xHCI USB 3.x, AHCI/NVMe block devices, PS/2 HID, Intel HDA/AC'97 audio, USB-MIDI 1.0, USB scanners, and `e1000e`/`virtio-net` Ethernet.
   - Loads `.kmod` ELF64 driver modules dynamically (`sample_drv`, `gfx_rtg`, `gpu_intel`, `gpu_amd`, `gpu_nvidia`, `audio_ac97`, `printer_spool`).
3. **MC68060 Cold Boot:** Allocates guest RAM from PMM, initializes the 32 MiB write-through block cache, registers `PV_HMEM` (`$FF00C000`) and `PV_CPUCTL` (`$FF00D000`), brings up the x86_64 JIT recompiler (16 MiB RWX arena), mounts `SYS:` (`DH0:` PFS3), `ESP` (`DH1:` FAT32), starts `RexxMast` (`REXX`), obtains DHCP, loads monitors, and opens **AmI x64 v0.7**.

## 3. MC68060 CPU, FPU, MMU & `C:SetCPU`

The clean-room MC68060 engine supports full integer, IEEE 754 soft-80 FPU, 3-level MMU translation, and dynamic x86_64 JIT compilation. To maximize compatibility with older 68000, 68010, 68020, 68030, and 68040 software, use **`C:SetCPU`** controlled via paravirtual register page `PV_CPUCTL` (`$FF00D000`).

### `SetCPU` Command Reference

| Option / Flag | Purpose |
|---|---|
| `68000` / `68010` / `68020` / `68030` / `68040` / `68060` | Select CPU compatibility profile (`AttnFlags` + privilege semantics) |
| `FPU=NONE\|68881\|68882\|040\|060` | Enable/disable or match FPU exception model |
| `FPCR=<hex>` | Program Floating-Point Control Register |
| `MMU=ON\|OFF` | Enable/disable 3-level MC68060 MMU page translation |
| `[NO]CACHE` / `INSTCACHE` / `DATACACHE` / `COPYBACK` / `BRANCHCACHE` / `SUPERSCALAR` / `JIT` | Toggle CACR/PCR cache and JIT flags |
| `MOVESR` / `ADDR24` / `SELFMOD` / `ISP` / `FPSP` | Legacy 68000 `MOVE SR`, 24-bit address masking, self-modifying code flush, ISP/FPSP traps |
| `ENFORCER` / `FASTROM` | Enable page-0 Enforcer hit logging (allows `$0004` AbsExecBase reads) / FastROM |
| `MAP <addr> <size> <WP\|RW\|NOCACHE\|CACHE>` | Manipulate real 3-level PTE protection attributes via `mmu.library` |
| `RUN <cmd>` | Snapshot current profile, run `<cmd>` under temporary settings, then restore |
| `CHECK` / `DUMP` / `RESET` | Print current CPU/FPU/MMU state, counters, or reset to MC68060 defaults |

```text
1.SYS:> SetCPU CHECK
1.SYS:> SetCPU 68020 ADDR24 MOVESR RUN SYS:Tools/OldApp
1.SYS:> SetCPU RESET
```

## 4. Extended PC Memory (>4 GiB), Bank Switching & `RAD:`

Because the 32-bit MC68060 architecture addresses at most 4 GiB simultaneously, **AmI x64 Rom v.07** exposes host PC RAM beyond 4 GiB via **`PV_HMEM` (`$FF00C000`)** and **`highmem.library` v1.0**:

- **2032 MiB Bank-Switched Window:** Mapped at `$80000000` (with 16 MiB supervisor aperture at `$F2000000`) to switch 2 GiB slabs from the extended PC RAM pool transparently.
- **Pinned Exec Fast RAM:** Assign host pool slabs directly into Exec memory lists for classic Amiga applications.
- **User-Sized `RAD:` RAM Drives (`RAM:` / `RAD0:`..`RAD3:`):** Create persistent reboot-surviving RAM disks backed by extended PC memory (`PFS3`, `FFS`, or `FAT32`).
- **GUI Management:** Open `SYS:Prefs/Memory` (`MemPrefs`) to inspect low/high RAM pools, bank count, `RAD:` drives, and adjust allocations live.

```text
1.SYS:> HIGHMEM INFO
1.SYS:> RAD CREATE 512 PFS3
1.SYS:> REMRAD RAD0:
```

## 5. Dual-ABI Execution Model

**AmI x64 Rom v.07** runs both classic Amiga executables and modern POSIX programs natively under the same Exec/VFS kernel:

| ABI | Format | Runtime & Capabilities |
|---|---|---|
| **Classic AmigaOS** | AmigaDOS Hunk (`0x03F3`, overlays `0x3F5`) | Full `exec`/`dos`/`intuition`/`graphics`/`layers`/`datatypes`/`mui`/`reaction` LVOs, `A6=SysBase`, 64 KiB stack |
| **Native POSIX** | MC68060 ELF32 big-endian | Full `glibc 2.39`, dynamic linking (`ld.so`), pthreads, NSS/DNS, BSD sockets, and `SYS_AMIGA_LVO` (#499) bridge |

Standard Workbench launchers (`WBRun`, `Open`, icon double-click) automatically dispatch Hunk binaries via `dos_LoadSeg()` and POSIX binaries via the ELF32 loader.

## 6. AmI x64 Shell & Complete AmigaDOS 3.1/3.2 Reference

**AmI x64 Shell** implements **107 / 107** canonical AmigaOS 3.1/3.2 commands (204 total built-in entries including aliases and extended utilities), universal `<Cmd> ?` ReadArgs templates, vertical/horizontal scrollbars, and full script structures.

### Command Categories

- **Files & Directories:** `Copy`, `Delete`, `Dir`, `List` (`LFORMAT %P/%S`), `MakeDir`, `MakeLink`, `MakePath`, `Rename`, `Search`, `Sort`, `Type`, `Join`, `Compare`/`Diff`, `Touch`, `Protect`, `FileNote`, `Group`, `Owner`, `CRC32`, `MD5Sum`, `Find`
- **Volumes & Disks:** `Assign`, `CD`, `DiskChange`, `DiskDoctor`, `Dismount`, `Format`, `Info`, `Install`, `Lock`, `Mount`, `MountImage`, `MountGDrive`, `Relabel`, `RemRAD`, `Unmount`, `DAControl`, `AddBuffers`
- **System & Memory:** `Avail`, `BindDrivers`, `CPU`, `CPUCheck`, `SetCPU`, `Date`, `SetClock`, `SetDate`, `Fault`, `FastMemFirst`, `Flush`, `IPrefs`, `LoadModule`, `LoadMonDrvs`, `LoadResource`, `LoadWB`, `Open`, `Reboot`, `Resident`, `SetFont`, `SetKeyboard`, `SetMap`, `SetPatch`, `Shutdown`, `Stack`, `Status`, `ChangeTaskPri`, `Break`, `Version`, `WBRun`, `Which`, `Why`
- **Shell & Scripting:** `Alias`, `UnAlias`, `Ask`, `Cls`, `Echo`, `Else`, `EndCLI`, `EndIf`, `EndShell`, `EndSkip`, `Eval`, `Execute`, `FailAt`, `Get`, `GetEnv`, `Help`, `History`, `IconX`, `If`, `Lab`, `NewCLI`, `NewShell`, `Path`, `Prompt`, `Quit`, `RequestChoice`, `RequestFile`, `RequestString`, `Run`, `Set`, `SetEcho`, `SetEnv`, `Skip`, `UnSet`, `UnSetEnv`, `Wait`, `WaitForPort`
- **Archives, Network & Development:** `Tar`, `GZip`, `GunZip`, `BZip2`, `BunZip2`, `XZ`, `UnXZ`, `Zip`, `UnZip`, `7z`, `LHA`, `Rar`, `UnRar`, `UnArc`, `WGet`, `DTInfo`, `FlexCat`, `elf2hunk`, `ndk-gcc`, `THEME`, `AmI x64 Help`, `AmigaPDF`, `AminetSearch`, `AmI x64 Dev`, `amigaconv`
- **ARexx (`REXXC:`):** `RX`, `RXC`, `RXLIB`, `RXSET`, `HI`, `TCC`, `TCO`, `TE`, `TS`, `WaitForPort`

### Scripting Rules & Redirection

- **Directives (`Execute`):** `.KEY`/`.K` (with `/S`, `/N`, `/M`, `/F`, `/A`), `.BRA`, `.KET`, `.DEF`/`.DEFAULT`, `.DOL`/`.DOLLAR`, `.DOT`, `{$$}` unique depth ID, `+` line continuation.
- **Control Flow:** `IF [NOT] VAL a EQ|NE|GT|GE|LT|LE b` ... `ELSE` ... `ENDIF`; `LAB <label>`, `SKIP [BACK] <label>`, `ENDSKIP`.
- **Redirection & Pipes:** `<`, `>`, `>>`, `*>>` (append stdout+stderr), `><` (bidirectional), `|` pipe, `;` multi-command separator. Non-filesystem handlers (`NULL:`, `NIL:`, `CON:`, `PIPE:`, `QUEUE:`, `CLIP:`, `AUDIO:`, `SPEAK:`, `TCP:`, `HTTP:`, `ZERO:`, `RANDOM:`) route transparently through `dos.library`.
- **Quoting:** Use double quotes `"..."` for strings with spaces. Apostrophes (`'`) are literal characters per AmigaDOS rules.
- **Help Integration:** Type `Help <Command>` for instant text help from `SYS:Locale/Help/english/<Command>.help`, or run `Help --gui` / `AmI x64 Help` to launch the searchable **PDF Documentation Center**.

## 7. ARexx 1.15 Automation

**AmI x64 Rom v.07** ships a full ARexx 1.15 interpreter (`RexxMast`, `rexxsyslib.library` v45/v47, `arexx.class`), **4 function libraries** (`rexxsupport`, `rexxmathlib`, `rexxdossupport`, `rexxreqtools`), **20 resident system ports** (`REXX`, `COMMAND`, `WORKBENCH`, `PRINTER`, `PREFS`, `COMMODITIES`, `EXCHANGE`, `AUDIO`, `MIDI`, `SCANNER`, `HIGHMEM`, `GDRIVE`, `DATATYPES`, `NET`, `CLOCK.1`, `STORAGE`, `MULTIVIEW.1`, `AMIGAGUIDE.1`, `TEXTEDIT.1`, `CALCULATOR.1`), and **14 live POSIX ELF app ports** (`AMIGAWEB`, `BPIDE`, `AMIGAPDF`, `AMIGAJSON`, `AMIGAMD`, `AMIWORK`, `AMITELNET`, `AMIGAWEBIRC`, `AMIGAFTP`, `AMIDOCK`, `SYSSPEED`, `AMINETSEARCH`, `AIXDEV`, `AIXHELP`).

```text
1.SYS:> RX REXX:sysinfo.rexx
1.SYS:> RX "ADDRESS 'WORKBENCH'; 'GETATTR CPU.PROFILE'; SAY RESULT"
```

## 8. Standard `S:` Startup Scripts

| Script | Role |
|---|---|
| `S:Startup-Sequence` | Primary boot script: mounts, assigns, `IPrefs`, `RexxMast`, `LoadMonDrvs`, `LoadWB` |
| `S:User-Startup` | User customizations, extra assigns, custom daemons |
| `S:Shell-Startup` | Prompt, aliases, history, and path settings for **AmI x64 Shell** |
| `S:SPat` / `S:DPat` / `S:PCD` | Pattern command wrappers (`{$$}` safe temp files) and previous-directory toggle |
| `S:Ed-Startup` / `S:ARexx-Startup` | Default editor & ARexx environment setup |
