# AmigaOS68k — Multi-Format VM & Live Media Guide

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

All release images are built cleanly from the verified GPT UEFI disk image (`AmigaOS68k-AmigaDOS-USB.img`) and ship with `.sha256` verification sidecars.

## 1. Hybrid UEFI Live ISO (`AmigaOS68k-Workbench32.iso`)
- **Structure:** Hybrid ISO 9660 + El Torito UEFI (`0xEF`, 16 MiB FAT16 ESP) + Protective MBR/GPT containing the `AmigaSys` PFS3 volume.
- **Usage:**
  - **QEMU / KVM (optical SATAPI CD-ROM):**
    ```bash
    qemu-system-x86_64 -machine q35 -m 2048M -smp 2 \
      -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
      -drive if=pflash,format=raw,file=OVMF_VARS_4M.fd \
      -drive id=cd0,if=none,format=raw,readonly=on,file=AmigaOS68k-Workbench32.iso \
      -device ide-cd,drive=cd0 \
      -netdev user,id=net0 -device e1000e,netdev=net0
    ```
  - **Bare-metal / USB stick:** Write directly with `dd if=AmigaOS68k-Workbench32.iso of=/dev/sdX bs=4M status=progress` (or BalenaEtcher/Rufus in DD mode).
  - **HDD Install:** Boot live and run `HDInstall` from the AmigaDOS shell to partition, format, and install onto an internal NVMe or SATA disk.
  - Note: Optical media registers as read-only removable `cd0` via the clean-room AHCI SATAPI driver.

## 2. VMware Workstation / Fusion / ESXi (`AmigaOS68k-Workbench32-VMware.zip`)
- Contains `AmigaOS68k-Workbench32.vmdk` (`monolithicSparse`), `AmigaOS68k-Workbench32.vmx`, and this guide.
- **Preconfigured hardware:** UEFI firmware, 2 vCPUs, 2048 MiB RAM, AHCI SATA (`sata0:0`), Intel `e1000e` NAT NIC, Intel HD Audio (`hdaudio`), USB 3.x (`usb_xhci`), 64 MiB SVGA.
- **Usage:** Unzip and open `AmigaOS68k-Workbench32.vmx` in VMware Workstation/Fusion (or import the VMDK into ESXi with EFI firmware enabled).

## 3. Proxmox VE / KVM / libvirt (`AmigaOS68k-Workbench32.qcow2`)
- Compressed QCOW2 (`compat=1.1`), ready for direct import or snapshots.
- **QEMU CLI:**
  ```bash
  qemu-system-x86_64 -machine q35 -m 2048M -smp 2 \
    -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
    -drive if=pflash,format=raw,file=OVMF_VARS_4M.fd \
    -drive id=disk0,if=none,format=qcow2,file=AmigaOS68k-Workbench32.qcow2 \
    -device ide-hd,drive=disk0 \
    -netdev user,id=net0 -device virtio-net-pci,netdev=net0,disable-modern=on
  ```
- **Proxmox VE:** `qm importdisk <vmid> AmigaOS68k-Workbench32.qcow2 local-lvm`, attach as SATA (`sata0`), set BIOS to `OVMF (UEFI)`, disable Secure Boot, and attach Intel `e1000e` or VirtIO NIC.

## 4. VirtualBox 6.x / 7.x (`AmigaOS68k-Workbench32.ova` / `-VBoxVM.zip`)
- See [VIRTUALBOX_VM.md](VIRTUALBOX_VM.md) for import steps (preconfigured with EFI, AHCI SATA, PS/2 mouse/keyboard, Intel HDA audio, and Intel `82540EM` NAT networking).

## Networking & APFS Notes
- **Networking:** Both Intel `e1000`/`e1000e` and legacy `virtio-net-pci` auto-configure via DHCP at boot. Use `IfConfig`, `Ping`, `NetStat`, and `WGet` in AmigaDOS, or `bsdsocket.library v4.307` / POSIX sockets.
- **APFS:** Clean-room unencrypted APFS volumes (`apfs_fs_flags & 1`) support full read/write + `Format ... APFS` with Fletcher-64 `obj_phys_t` checksum verification. Encrypted or bare container volumes mount read-only safely.
