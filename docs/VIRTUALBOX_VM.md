# Running AmigaOS68k Workbench 3.2 in VirtualBox

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

Pre-built **VirtualBox 6.1 / 7.0 / 7.1** images are available for Windows 11, macOS, and Linux — **zero VirtualBox Extension Pack required**.

## Option 1 — Import the `.ova` Appliance (Recommended)
1. Download `AmigaOS68k-Workbench32.ova` (and optional `.sha256`) from Google Drive `AmigaDev/releases/`.
2. Double-click `AmigaOS68k-Workbench32.ova` — or open VirtualBox and choose **File → Import Appliance…**
3. Review the settings, click **Finish** (Wait for the disk import), and click **Start**.

## Option 2 — Open the Ready-to-Add `.vbox` + `.vdi` VM Folder
1. Download and extract `AmigaOS68k-Workbench32-VBoxVM.zip`.
2. Open VirtualBox and choose **Machine → Add…**
3. Select `AmigaOS68k-Workbench32/AmigaOS68k-Workbench32.vbox` and click **Start**.

## Virtual Hardware Profile
| Component | Setting |
|---|---|
| Firmware | **UEFI (64-bit)** (includes `\EFI\BOOT\BOOTX64.EFI` and `startup.nsh` fallback) |
| OS Type | `Other/Unknown (64-bit)` |
| Chipset / Interrupts | `PIIX3` + `IOAPIC` enabled |
| CPU / RAM | `2 vCPU` (PAE + LongMode) / `2048 MiB` RAM |
| Display | `VMSVGA`, `64 MiB` VRAM (GOP 1024×768 ARGB32) |
| Storage | `AHCI SATA` (`AmigaSys` PFS3 `DH0:` + `ESP` FAT32 `DH1:`) |
| Input | `PS/2 Keyboard` & `PS/2 Mouse` (i8042 polled driver; optional **USB Tablet** on xHCI for seamless pointer integration) |
| Audio | `Intel HD Audio` (live Output Stream 0 DMA at 48 kHz 16-bit stereo) |

## Controls, Seamless Mouse & Live Audio
- **Mouse Capture (Default PS/2):** VirtualBox uses a relative PS/2 mouse by default. Click inside the VM window to capture the pointer; press your **Host Key** (default **Right Ctrl** on Windows/Linux, **Left Command** on macOS) to release.
- **Seamless Zero-Capture Pointer (USB Tablet):** Enable **Settings → USB → USB 3.0 (xHCI)** (requires Extension Pack on VirtualBox 6.x; built in on VirtualBox 7.x) and set **System → Motherboard → Pointing Device** to **USB Tablet**. AmigaOS68k binds the HID Report Descriptor automatically (`UK_HID_MOUSE_ABS`) with no pointer capture needed.
- **Sticky Menus:** **Right-click** anywhere to open the Workbench pull-down menu bar (click outside to dismiss).
- **Amiga Shortcut Keys:** **Left Alt** or **Right Windows / Command** triggers menu shortcuts (e.g., `E` = Execute Command, `Q` = Quit to AmigaDOS CLI).
- **Live Intel HDA Audio:** Play sound files with `MultiView SYS:Samples/chime.8svx` or `MultiView SYS:Samples/tone.wav` (click inside MultiView to replay), or run `Say Hello Amiga` from `AmI x64 Shell` for formant speech synthesis over Intel HDA DMA.

## Testing `HDPart`, `Format`, and `HDInstall` Inside VirtualBox
1. Open the VM's **Settings → Storage → Controller: SATA**.
2. Click **Add Hard Disk** → **Create** a second dynamic VDI (e.g., `1 GiB`).
3. Boot AmigaOS68k Workbench 3.2 and run inside `AmI x64 Shell`:
   ```
   HDPart LIST
   HDInstall TARGET sdb AUTO
   ```
   Detach the original disk or change boot order in VirtualBox to boot directly from the newly installed disk!

## Optional Serial Console Logging (COM1)
VirtualBox disables COM1 by default; AmigaOS68k auto-detects its absence cleanly. To capture kernel/CLI logs:
1. Open **Settings → Serial Ports → Port 1**.
2. Check **Enable Serial Port** (`COM1`, `IRQ 4`, `0x3F8`), set **Port Mode** to **Raw File**, and choose a log path.

## Troubleshooting
If the VM window opens and closes immediately, or shows a black screen:
1. **Check `VBox.log`:** In VirtualBox Manager, right-click `AmigaOS68k-Workbench32` → **Show Log…** (or open `%USERPROFILE%\VirtualBox VMs\AmigaOS68k-Workbench32\Logs\VBox.log` on Windows, `~/VirtualBox VMs/AmigaOS68k-Workbench32/Logs/VBox.log` on Linux/macOS).
2. **Graphics controller:** Try switching **Settings → Display → Graphics Controller** from `VMSVGA` to `VBoxVGA` (or `VBoxSVGA`) with `64 MB` VRAM and **3D Acceleration** disabled.
3. **Windows 11 Hyper-V / Memory Integrity (NEM):** If VirtualBox shows the green turtle icon in the status bar, Windows Hyper-V/Core Isolation is active and running VirtualBox through the slower NEM fallback. Keep **Nested Paging** enabled, or test with `1` vCPU.
4. **Audio backend:** If host audio initialization crashes VirtualBoxVM, temporarily uncheck **Settings → Audio → Enable Audio** to isolate the issue.
5. **VDI UUID mismatch after updating:** If VirtualBox reports `UUID {...} of the medium ... does not match the value {...} stored in the media registry (VirtualBox.xml)`, remove the old VM (**Remove → Keep files** or **File → Tools → Virtual Media Manager → Remove**, keeping the file on disk) and then re-add `AmigaOS68k-Workbench32.vbox`, or run:
   ```bat
   "C:\Program Files\Oracle\VirtualBox\VBoxManage.exe" closemedium disk "<path-to>\AmigaOS68k-Workbench32.vdi"
   ```
   (Add `VBoxManage` to your path or use the full path above; do not delete the `.vdi` file.)

