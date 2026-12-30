# Building AmigaOS68k in Visual Studio 2022 / 2026 on Windows 11

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

## Prerequisites
1. **Visual Studio 2022 (17.8+) or Visual Studio 2026** with workloads:
   - *Desktop development with C++*
   - *C++ CMake tools for Windows*
   - *C++ Clang Compiler for Windows* (for native Windows UEFI `BOOTX64.EFI` and `ukernel.elf` builds)
2. **WSL2 (Ubuntu 24.04)** for building the 68060 OS components (`m68k_kernel`, `kickstart`, `amigados`, `arexx`, `tools`, `filesystems`) and assembling the GPT UEFI USB image:
   ```bash
   sudo apt-get update && sudo apt-get install -y \
     cmake ninja-build clang lld nasm gcc-m68k-linux-gnu binutils-m68k-linux-gnu \
     qemu-system-x86 qemu-utils ovmf mtools dosfstools gdisk parted e2fsprogs ntfs-3g exfatprogs zip python3 python3-pil
   ```

## Option A: Open Folder with CMakePresets (Recommended)
1. Download and extract `AmigaDev-src-amigados-checkin.tar.gz` from Google Drive `AmigaDev/src/`.
2. In Visual Studio: **File -> Open -> Folder...** and select `AmigaDev`.
3. Choose a configure preset:
   - `vs2022-msvc-host` — builds all 6 native MSVC x64 host binaries (`test_m68060`, `test_m68060_jit`, `run_68060_host`, `fs_host_tool`, `test_workbench_subsystems`, `test_tcpip_stack`) and enables all 5 `ctest` suites (`mc68060_cpu_fpu_mmu`, `mc68060_jit_equiv_and_bench`, `multifs_and_partitions`, `workbench_subsystems`, `tcpip_bsdsocket_stack`) natively on Windows 11 with zero WSL required. Includes the Win64 ABI MC68060 dynamic recompiler (`VirtualAlloc`, `FlushInstructionCache`, native x87 80-bit FPU lowering, direct block chaining).
   - `vs2022-clang-uefi` — builds `BOOTX64.EFI` and `ukernel.elf` natively on Windows with Clang/LLD.
   - `vs2022-wsl-full` — builds the full OS, `AmigaOS68k-AmigaDOS-USB.img`, and the VirtualBox `vbox_vm` outputs (`AmigaOS68k-Workbench32.ova`, `AmigaOS68k-Workbench32-VBoxVM.zip`, `AmigaOS68k-Workbench32.vdi`) inside WSL2.
4. Build via **Build -> Build All** and run tests via **Test -> Run All Tests** (or `ctest --preset vs2022-msvc-host`).
   On Linux, MSVC C11/VLA/portability checks can be run anytime with `./scripts/test_msvc_compat.sh`.

## Option B: Generate a Native `.sln` Solution
Run from PowerShell:
```powershell
.\scripts\generate_vs_solution.ps1 -WithClangUefi -BuildNow
```
Then open `build\vs2022-msvc-host\AmigaOS68k.sln` in Visual Studio.

## Running in VirtualBox
The `vbox_vm` CMake target (included in `ALL` when `qemu-img` is installed) automatically produces ready-to-import VirtualBox 6.x/7.x packages under `build/linux-full/`. See [VIRTUALBOX_VM.md](VIRTUALBOX_VM.md) for import, USB Tablet seamless mouse, Intel HDA audio, and `HDInstall` instructions.

## Native Windows 11 Visual Studio Verification Checklist
When building natively on a Windows 11 host (outside Linux `clang -fms-compatibility` CI):
1. Configure `vs2022-msvc-host` in Visual Studio (or `cmake --preset vs2022-msvc-host`) with zero WSL dependencies.
2. Build all 6 host targets (`test_m68060`, `test_m68060_jit`, `run_68060_host`, `fs_host_tool`, `test_workbench_subsystems`, `test_tcpip_stack`) at `/W4` and confirm 0 warnings/errors.
3. Run `ctest --preset vs2022-msvc-host --output-on-failure` and confirm all 5 suites pass, including `mc68060_jit_equiv_and_bench` (Win64 `VirtualAlloc`/`FlushInstructionCache` JIT backend).
4. Optionally configure and build `vs2022-clang-uefi` with *C++ Clang Compiler for Windows* to verify native `BOOTX64.EFI` and `ukernel.elf` output.

