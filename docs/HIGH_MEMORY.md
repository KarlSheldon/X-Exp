# Extended PC Memory (>4 GiB), 2 GiB Bank Switching & `RAD:` RAM Drives

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

The Motorola 68060 has a 32-bit physical address space (4 GiB max), while modern PCs typically carry 8 GiB, 16 GiB, or more RAM. AmigaOS68k exposes **all usable PC RAM** above and below 4 GiB through a three-layer architecture:

1. **x86_64 Microkernel Pool (`host_ukernel/mm/mm.c`, `mem_map.c`)**:
   - Classifies every UEFI memory map entry cleanly, fixes 4 GiB-straddling region accounting, and identity-maps all RAM above 4 GiB using 1 GiB (when supported by CPUID) or 2 MiB huge pages.
   - Manages all usable RAM ≥ 4 GiB (plus donatable low RAM above the 64 MiB DMA reserve) as 2 MiB chunks.
2. **Paravirtual Device `PV_HMEM` (`cpu_m68060/paravirt/pv_hmem.c`, MMIO `$FF00C000`)**:
   - **Bank Window (`$80000000..$FEFFFFFF`, 2032 MiB)**: Switches between up to 256 banks (~508 GiB ceiling) of lazily backed 2 MiB chunks. Switching banks flushes the 68060 software ATC and JIT cache automatically.
   - **Pinned Fast RAM Prefix (`PV_HMEM_PIN_BYTES`, offset `0x40`)**: Locks `[0, PIN_BYTES)` of the window to bank 0 so Exec Fast RAM remains permanently mapped across bank switches.
   - **Extents (16 concurrent handles, 64-bit offsets)**: Committed byte arrays exceeding 4 GiB accessed via synchronous DMA-like `READ`/`WRITE`/`ZERO` commands using a low guest-RAM bounce buffer (`<= 16 MiB` per device command; 64 KiB kernel bounce buffer).
3. **68060 Kernel Driver, `RAD:` & `highmem.library` (`m68k_kernel/mm/k68_hmem.c`, `m68k_kernel/vfs/hmem_rad.c`)**:
   - Maps a sliding 16 MiB supervisor aperture (`$F2000000`) over the currently selected 2032 MiB bank.
   - Dynamically scales guest RAM in `cpu_m68060/paravirt/paravirt_bridge.c` (`up to 512 MiB` direct RAM / `496 MiB` usable POSIX pool on `>= 2 GiB` PCs via `K68_PHYS_WIN_VA = $CF000000` → `$D1000000..$F0FFFFFF`, `POSIX_MAX_FRAMES = 131072`; `<= 256 MiB` on `<= 1 GiB` systems) while reserving ≥75% for `PV_HMEM`.
   - Scales the write-through block cache from total system RAM (`mm_total_ram_bytes()`) with low-PMM headroom guards: **`16 MiB`** (1 GiB), **`32 MiB`** (2 GiB+), **`64 MiB`** (4 GiB+).
   - Attaches pinned bank-0 Fast RAM (up to **`1024 MiB`**, `KHM_FASTRAM_MAX_MIB`) into Exec's `AllocMem`/`AvailMem` pool (Amiga-side callers only, keeping POSIX user-space pointers isolated).
   - Backs up to 4 extended RAM drives (`RAD:`, `RAD1:`..`RAD3:`) of user-defined size (e.g., 3072 MiB / 3 GiB on an 8 GiB PC) formatted with compact PFS3 (`-FS_TYPE_PFS3`, 2048 inodes), FFS, or FAT32. Drives survive `vfs_rescan_and_mount()`.
   - When `RAD:` unit 0 is active, `ramdrive.device` `CMD_READ`/`CMD_WRITE`/`TD_READ64`/`TD_WRITE64` automatically route through it.

## `PV_HMEM` MMIO Registers (`$FF00C000`)

| Offset | Register | Description |
|---|---|---|
| `0x00`/`0x04` | `TOTAL_LO`/`HI` | Total PC pool bytes (64-bit) |
| `0x08`/`0x0C` | `FREE_LO`/`HI` | Uncommitted PC pool bytes (64-bit) |
| `0x10`/`0x14` | `WIN_BASE`/`SIZE` | `$80000000` / `$7F000000` (2032 MiB) |
| `0x18`/`0x1C` | `BANK_SEL`/`BANK_COUNT` | Active bank (write switches + flushes ATC/JIT) / available banks |
| `0x20`..`0x30` | `HANDLE`, `OFF_LO`/`HI`, `LEN`, `BUF_PA` | Extent operation parameters |
| `0x34` | `CMD` | `1` ALLOC (MiB), `2` FREE, `3` READ, `4` WRITE, `5` ZERO, `6` MAP_BANK, `7` INFO, `8` QUERY_SIZE, `9` BANK_RELEASE |
| `0x38`/`0x3C` | `STATUS`/`RESULT` | Status (`0`=OK, `1`=EINVAL, `2`=ENOMEM, `3`=EBOUNDS, `4`=EBADH, `5`=ENODEV) and result |
| `0x40` | `PIN_BYTES` | Window prefix pinned to bank 0 (rounded to 2 MiB granules) |

## AmigaDOS Commands

```
HIGHMEM [INFO]                      ; Pool size, banks, active bank, Fast RAM, RAD count
HIGHMEM BANK <n>                    ; Switch 2032 MiB window ($80000000) to bank <n>
HIGHMEM SELFTEST [<banks>]          ; Write/verify unique patterns across 2 MiB boundaries
HIGHMEM FAST <MiB | OFF>            ; Attach/detach pinned bank-0 Exec Fast RAM
HIGHMEM RELEASE <bank>              ; Drop backing chunks of an unpinned bank

RAD SIZE=<MiB> [FS=PFS3|FFS|FAT32] [NAME=<label>]
RAD [LIST]                          ; List mounted extended RAM drives
REMRAD [<dev|label> | ALL]          ; Unmount RAD: and return all memory to PC pool

AVAIL                               ; Displays hmem row alongside chip/fast/total
MemPrefs [SHOW | FASTRAM <MiB> | RAD <MiB> [FS] [LABEL] | SAVE | RESET]
```

## Persistence (`ENVARC:Sys/highmem.prefs`)

`SYS:Prefs/Memory` (`MemPrefs`) edits and saves `ENVARC:Sys/highmem.prefs`, which is applied automatically on boot right after `vfs_init()`:
```ini
FASTRAM_MIB=128
RAD_MIB=3072
RAD_FS=PFS3
RAD_LABEL=BigRAM
```

## `highmem.library` v1.0 (NDK API)

Include `<proto/highmem.h>` and `<amigaos68k/highmem.h>` (SFD: `ndk/sfd_ext/highmem_lib.sfd`):
- `-30` `HM_GetInfo(struct HighMemInfo *info)`
- `-36` `HM_AllocExtent(ULONG mib)` / `-42` `HM_FreeExtent(ULONG handle)`
- `-48` `HM_ReadExtent(...)` / `-54` `HM_WriteExtent(...)` / `-60` `HM_ZeroExtent(...)`
- `-66` `HM_SelectBank(ULONG bank)` / `-72` `HM_CurrentBank()` / `-78` `HM_BankCount()`
- `-84` `HM_WindowPtr(ULONG win_off, ULONG len)`
- `-90` `HM_CreateRAD(ULONG mib, CONST_STRPTR fs, CONST_STRPTR label)` / `-96` `HM_RemoveRAD(CONST_STRPTR dev_or_label)`
