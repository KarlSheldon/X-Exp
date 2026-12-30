# Canon, HP & Epson USB / WiFi Scanner Drivers (`scanner.device` v40.1)

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

Clean-room flatbed & network scanner subsystem supporting **Canon**, **HP**, and **Epson** USB and WiFi scanners, all **10 `GID_PICTURE` DataType output encoders**, interactive preview & crop controls, pixel output scaling, direct **Scan-to-PDF**, and direct **Copy-to-Printer** (with pre-print Output Settings Requester).

## Drivers (`DEVS:Scanners/`)

| Driver ID | Descriptor | Vendor | Protocol | Transport | USB VID |
| --- | --- | --- | --- | --- | --- |
| `SCAN_DRV_EPSON_ESCI` (0) | `Epson_ESCI` | Epson | ESC/I | USB Bulk | `0x04B8` |
| `SCAN_DRV_EPSON_ESCL` (1) | `Epson_eSCL` | Epson | eSCL AirScan (HTTP XML) | WiFi-eSCL | — |
| `SCAN_DRV_HP_SCL` (2) | `HP_SCL` | HP | SCL | USB Bulk | `0x03F0` |
| `SCAN_DRV_HP_ESCL` (3) | `HP_eSCL` | HP | eSCL AirScan (HTTP XML) | WiFi-eSCL | — |
| `SCAN_DRV_CANON_PIXMA` (4) | `Canon_PIXMA` | Canon | PIXMA/MFNP / BJNP-Scan | USB Bulk / WiFi-BJNP (`8612`) | `0x04A9` |
| `SCAN_DRV_CANON_ESCL` (5) | `Canon_eSCL` | Canon | eSCL AirScan (HTTP XML) | WiFi-eSCL | — |

> **Transport note:** WiFi scanners use standard IP protocols (eSCL HTTP/XML + mDNS `_uscan._tcp.local`, Canon BJNP-Scan UDP/TCP port `8612`) over the active Ethernet/bridged LAN interface. On bare-metal PCs, USB Still Image (`0x06`) and Epson/HP/Canon vendor-specific (`0xFF`) bulk interfaces run through xHCI; under QEMU without physical USB scanner passthrough, `host_ukernel/drivers/usb_scanner.c` provides a built-in `virtual-usb-scanner` backend returning calibration test charts alongside live TCP/UDP mock servers.

## Paravirtual MMIO (`PV_SCAN_BASE = 0xFF00B000`)

| Offset | Register | Description |
| --- | --- | --- |
| `0x00` | `STATUS` | Bit 0: scanner online |
| `0x04` | `CMD` | `1`=RESET, `2`=GET_INFO, `3`=XFER_OUT, `4`=XFER_IN |
| `0x08` | `ARG0` | Optional endpoint/argument |
| `0x0C` | `BUF_PA` | Guest buffer physical address |
| `0x10` | `LEN` | Byte length |
| `0x14` | `RES` | Result byte count (`0xFFFFFFFF` on error) |
| `0x18` | `VID_PID` | `(vid << 16) | pid` |

## 10 `GID_PICTURE` DataType Output Encoders

Every encoder is 100% clean-room C11 (zero floats, zero VLAs, zero `<math.h>`):
`PNG` (0), `JPEG` baseline SOF0 integer 8×8 DCT (1), `BMP` (2), `ILBM` 24/8/1-plane (3), `GIF89a` LZW (4), `WebP` VP8L lossless (5), `TGA` (6), `PNM` P6/P5/P4 (7), `QOI` (8), `ICO` PNG-in-ICO (9).

All support `Colour` (24-bit RGB), `Gray8`, and `B&W 1-bit` modes plus integer crop, brightness/contrast (`-50..+50`), and exact pixel output scaling (free or aspect-locked).

## `scanner.device` v40.1 LVOs (`<proto/scanner.h>`, `<amigaos68k/scanner_vendors.h>`)

- `-42` `Scan_GetPrefs(out)`
- `-48` `Scan_SetPrefs(in)`
- `-54` `Scan_Discover(probe_host, out_list, max_out)`
- `-60` `Scan_Acquire(prefs, out_img)`
- `-66` `Scan_CropScale(src, crop, prefs, out_img)`
- `-72` `Scan_SaveFormat(img, path, fmt)`
- `-78` `Scan_SavePDF(img, path)`
- `-84` `Scan_CopyToPrinter(img, prefs)`

Extended `DoIO` commands: `SCAN_CMD_GETINFO` (`0x8101`), `SCAN_CMD_GETPREFS` (`0x8104`), `SCAN_CMD_SETPREFS` (`0x8105`). Preferences persist in EA IFF-85 `FORM PREF / SCAN` (`ENV:/ENVARC:Sys/scanner.prefs`).

## Workbench Apps & CLI Commands

- **Default Scanner App (`SYS:Tools/Scanner`, CLI `Scanner [BW|GRAY|COLOR] [CROP x,y,w,h] [SCALE w,h] [COPYREQ]`):** Interactive preview canvas with mouse-drag crop rectangle and corner handles, numeric crop/scale controls, 10-format save, direct Scan-to-PDF, and Copy-to-Printer (opening the Print Preview & Output Settings Requester when enabled).
- **Scanner Preferences (`SYS:Prefs/Scanner`, CLI `ScannerPrefs [DRIVERS|DISCOVER [host:port]|STATUS|DRIVER ...|TRANSPORT ...|HOST ...|PORT ...|MODE ...|DPI ...|FORMAT ...|PRINTER ...|SAVE]`):** Driver, transport, WiFi host/port, mode/DPI/format, copy printer settings, discovery button, and IFF persistence.
- **CLI Scanner (`Scan`):** `Scan [PREVIEW] [DRIVER ...] [TRANSPORT USB|ESCL|BJNP|VIRTUAL] [HOST ip] [PORT n] [MODE COLOR|GRAY|BW] [DPI n] [CROP x,y,w,h] [SCALE w,h] [ASPECT ON|OFF] [FORMAT png|jpg|bmp|ilbm|gif|webp|tga|pnm|qoi|ico] [FILE path | PDF path] [COPY | REQUEST] [PRINTER ...] [PRNTRANS ...] [PRNHOST ip] [PRNPORT n]`.

## NDK Example

```sh
ndk-gcc -o RAM:scan_demo NDK:Examples/AmigaOS68k/09_scanner_demo.c
RAM:scan_demo
```
