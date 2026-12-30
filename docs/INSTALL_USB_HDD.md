# Installing and Booting AmigaOS68k (USB & Internal Hard Drive)

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

## Flashing the UEFI Bootable USB Image
1. Download `AmigaOS68k-AmigaDOS-USB.img` and its `.sha256` from Google Drive `AmigaDev/releases/`.
2. Verify checksum on Windows PowerShell:
   ```powershell
   Get-FileHash AmigaOS68k-AmigaDOS-USB.img -Algorithm SHA256
   ```
3. Write the image to a USB flash drive (>= 512 MB) using **Rufus** (DD Image mode) or **balenaEtcher** or `dd` on Linux:
   ```bash
   sudo dd if=AmigaOS68k-AmigaDOS-USB.img of=/dev/sdX bs=4M status=progress conv=fsync
   ```

## Booting on a Post-2015 Intel or AMD PC
1. Enter UEFI Firmware Settings and disable **Secure Boot** (unsigned clean-room kernel).
2. Select the USB flash drive from the UEFI Boot Menu.
3. The system boots `BOOTX64.EFI` -> `ukernel.elf` -> MC68060 CPU/FPU/MMU -> Kickstart 3.1 -> `S:Startup-Sequence` -> **`1.SYS:>`** AmigaDOS 3.1 Shell.

## Partitioning, Formatting & Installing to an Internal SSD/HDD
At the `1.SYS:>` prompt:
- Inspect disks: `HDPart LIST`
- Interactive partition manager: `HDPart` (supports GPT, MBR, and Amiga RDB)
- Format any volume: `Format DRIVE DH0: NAME System PFS3 QUICK` (also supports `OFS`, `FFS`, `FAT12`, `FAT16`, `FAT32`, `EXFAT`, `EXT2`, `EXT3`, `EXT4`, `NTFS`, `HFS`, `HFSPLUS`)
- Guided or automatic install to an internal NVMe/SATA drive:
  ```
  HDInstall
  ```
  or unattended:
  ```
  HDInstall TARGET nvme0n1 AUTO
  ```
  This creates a GPT layout (64 MB FAT32 UEFI ESP + PFS3 `AmigaSys` `DH0:`), formats both volumes, copies `BOOTX64.EFI`, `ukernel.elf`, Kickstart ROMs, `.kmod` drivers, and `SYS:`, and verifies checksums. Reboot and remove the USB drive to boot directly from the internal disk.

## Bare-Metal Post-2015 Intel/AMD Hardware Verification Checklist
When booting on physical Intel/AMD UEFI hardware:
1. Disable **Secure Boot** and select the flashed USB drive in the UEFI boot menu.
2. Confirm **xHCI BIOS-to-OS ownership handoff** (`USBLEGSUP` ID=1, OS-Owned bit 24) completes cleanly and USB HID keyboard/mouse/tablet devices enumerate across up to 32 root-hub ports.
3. Confirm **AHCI BIOS/OS handoff** (`CAP2.BOH` / `BOHC` `OOS`/`BOS`/`BB`) and NVMe controller probing detect internal SATA/NVMe drives in `HDPart LIST`.
4. Confirm UEFI GOP display output, Workbench 3.2 desktop, **PicassoIV RTG** modes (`ScreenMode LIST`, `Picasso96Mode INFO`), and **Intel HDA / AHI v6.6** audio (`AHI INFO`, `NDK:Examples/AmigaOS68k/07_ahi_audio_demo`).
5. Run `HDPart` / `HDInstall` against an empty test SSD/HDD, reboot with USB removed, and verify standalone boot into Workbench 3.2.

