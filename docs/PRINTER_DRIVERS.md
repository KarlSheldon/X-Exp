# AmigaOS68k Printer Drivers (PDF, Epson, HP & Canon — USB & WiFi)

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

AmigaOS68k provides a clean-room `printer.device` v40.2 spooler supporting the default **Graphics PDF 1.4** driver alongside native **Epson**, **HP**, and **Canon** PDL drivers over both **USB** and **WiFi (network IP)** transports.

## Supported Drivers

| ID | CLI Alias | Driver | PDL / Wire Format | Colour & Mono |
|---:|-----------|--------|-------------------|---------------|
| 0 | `PDF` | Graphics PDF 1.4 (default) | ISO 32000-1 PDF 1.4 (`/RunLengthDecode`) | RGB24, Gray8, 1-bit B&W |
| 1 | `ESCP2` | Generic ESC/P2 | `ESC @` / text & raster | Mono & Colour |
| 2 | `PS` | PostScript Level 2 | `%!PS-Adobe-2.0` | Mono & Colour |
| 3 | `RAW` | Raw Text / USB | Unmodified bytes | N/A |
| 4 | `EPSON_ESCP2` | Epson ESC/P2 | `ESC @`, `ESC ( G/U/C/c/K/r`, `ESC .`, `ESC ( v` | 4-plane CMYK & 1-bit K |
| 5 | `EPSON_ESCPR` | Epson ESC/P-R | EJL 1284.4 + `REMOTE1` + `ESC q` (`st/sp/ds/sd/ep/ej`) | RGB24 & Gray8 (PackBits) |
| 6 | `HP_PCL3` | HP PCL 3 / PCL 3 GUI | UEL + PJL `PCL3GUI`, `ESC *b2M`, `ESC *b..V/W` | RGB planar & 1-bit K |
| 7 | `HP_PCL5` | HP PCL 5c / PJL | UEL + PJL, `ESC *v6W` CID, `ESC *b2M`, `ESC *b..W` | RGB24 & Gray8 (PackBits) |
| 8 | `CANON_BJC` | Canon BJ / BJC / PIXMA | `ESC [ K`, `BJLSTART..BJLEND`, `ESC ( a/b/c/d/l/p/A/e` | 4-plane CMYK & 1-bit K |
| 9 | `CANON_PWG` | Canon AirPrint PWG | `RaS2` + 1796 B BE header + PWG PackBits | sRGB24 & sGray8 |

Printer descriptor files live in `SYS:Devs/Printers/` (`Epson_ESCP2`, `Epson_ESCPR`, `HP_PCL3_DeskJet`, `HP_PCL5_LaserJet`, `Canon_BJC_PIXMA`, `Canon_AirPrint_PWG`, plus `GraphicsPDF`, `Generic`, `PostScript`, `EpsonQ`, `EpsonX`, `HP_LaserJet`, `HP_DeskJet`).

## Transports

- **File / Spool (`FILE`)**: Writes encoded PDF/PDL output to disk (default `/tmp/PrintSpool/output.pdf` for PDF) and mirrors the spool head to `printer_spool.kmod v1.2`.
- **USB Printer Class 1.0 (`USB`)**: Uses the host xHCI USB Printer Class driver (`host_ukernel/drivers/hda_printer.c`) with `GET_DEVICE_ID` (`0xA1`/`0x00`), `GET_PORT_STATUS` (`0xA1`/`0x01`), `SOFT_RESET` (`0x21`/`0x02`), Bulk-OUT (`<= 16 KiB` chunks), and Bulk-IN (`<= 4 KiB` chunks). Known USB Vendor IDs:
  - Epson: `0x04B8`
  - HP: `0x03F0`
  - Canon: `0x04A9`
- **WiFi IPP/2.0 (`IPP`, default TCP port `631`, URI `/ipp/print`)**: Sends RFC 8010/8011 `Get-Printer-Attributes` (`0x000B`) and `Print-Job` (`0x0002`) over HTTP/1.1 `POST` (`Content-Type: application/ipp`). Works with modern AirPrint/Mopria Epson, HP, and Canon WiFi printers.
- **WiFi Raw TCP (`RAW9100`, default TCP port `9100`)**: Streams encoded PDL directly over TCP (AppSocket / JetDirect / Epson / HP / Canon network port 9100).
- **WiFi Canon BJNP (`BJNP`, default UDP/TCP port `8611`)**: Supports UDP discovery (`0x01`) and TCP job framing (`0x10` start job, `0x21` print data chunks, `0x11` end job).

> **WiFi / Network Hardware Note:** WiFi printers are reached over IP via the active Ethernet or bridged LAN interface (for example, when the AmigaOS68k PC connects to a router/switch bridging WiFi printers, or under QEMU SLIRP user networking). Native 802.11 PCIe/USB WiFi radio drivers and WPA3 firmware loading are not included.

## Discovery

- **USB IEEE-1284** via paravirt `PV_PRN_CMD = 4` (`GET_DEV_INFO`).
- **mDNS / DNS-SD** multicast (`224.0.0.251:5353`, MAC `01:00:5E:00:00:FB`) querying `_ipp._tcp.local`, `_pdl-datastream._tcp.local`, and `_bjnp._tcp.local` with compressed-label parsing.
- **Direct Host Probe** (`PrinterPrefs DISCOVER <ip>` or `<ip>:<port>`) probing IPP/2.0 and Canon BJNP directly when multicast is not bridged across subnets or NAT.

## CLI Usage

```text
PrinterPrefs DRIVERS
PrinterPrefs DISCOVER [host[:port]]
PrinterPrefs STATUS
PrinterPrefs DRIVER EPSON_ESCPR TRANSPORT IPP HOST 192.168.1.50 NETPORT 631 URI /ipp/print SAVE
PrinterPrefs DRIVER HP_PCL5 TRANSPORT RAW9100 HOST 192.168.1.60 NETPORT 9100
PrinterPrefs DRIVER CANON_BJC TRANSPORT BJNP HOST 192.168.1.70 NETPORT 8611
PrinterPrefs DRIVER CANON_PWG TRANSPORT IPP HOST 192.168.1.70 URI /ipp/print
PrintFiles SYS:Samples/readme.txt DRIVER HP_PCL3 TRANSPORT USB
GraphicDump DRIVER EPSON_ESCP2 TRANSPORT RAW9100 HOST 192.168.1.50
```

## Workbench GUI

Open `Prefs/Printer` to select **Driver** (10 entries), **Transport** (5 entries), **Port**, **Output/Host** (`...` ASL file picker for File mode or `Probe` button for WiFi), **IPP URI**, **Show Preview**, **Color**, **Dither**, **Paper**, **Orientation**, **Quality**, **Margin**, **Copies**, and **Discover**.

## Print Preview & Output Settings Requester (All 10 Drivers)

All interactive print paths open the unified **Print Preview & Output Settings Requester** (`628×474`) **before** any bytes are sent to disk, USB, or WiFi:

- **Workbench entry points:** `Tools -> Print...`, `PrintFiles`, `GraphicDump`, `TextEdit -> Print`, `MultiView -> [Print]`, and `PrinterPrefs -> Test Page`.
- **Live WYSIWYG Preview (Left Pane):** Works for **all 10 drivers** (`PDF`, `Generic ESC/P2`, `PostScript`, `Raw`, `Epson ESC/P2`, `Epson ESC/P-R`, `HP PCL 3 / GUI`, `HP PCL 5c / PJL`, `Canon BJ/BJC/PIXMA`, and `Canon AirPrint PWG`) via `prn_vendor_render_preview()`, showing aspect-accurate A4 / US Letter / Fanfold paper in Portrait or Landscape with margins, colour, 8-bit grayscale, or 1-bit Bayer/threshold/halftone dithering — updating live without transmitting data.
- **Output Settings (Right Pane):** Driver (10), Transport (5), Output/Host (`...` file picker), Port, `Discover`, `Probe`, IPP URI, Color, Dither, Paper, Orient, Quality, Margin, Copies, `Preview before print`, `Save Defaults`, `Reset`, and `Printer Prefs`.
- **Actions:** `Print` (commits settings and dispatches the job), `Save PDF...` (exports any previewed job as PDF 1.4 regardless of active driver), `Refresh`, and `Cancel` (exits without sending).
- **CLI usage:**

```text
PrintDialog SYS:Samples/boing.ilbm DRIVER EPSON_ESCPR TRANSPORT IPP HOST 192.168.1.50
PrintFiles SYS:Samples/boing.ilbm DRIVER HP_PCL5 TRANSPORT RAW9100 HOST 192.168.1.60 BW REQUEST
GraphicDump DRIVER CANON_PWG TRANSPORT IPP HOST 192.168.1.70 REQUEST
PrinterPrefs DRIVER EPSON_ESCP2 TESTPAGE REQUEST
PrintPreview
```

## Public Header & NDK

- `kickstart/include/libraries/printer_vendors.h`
- `ndk/include_ext/amigaos68k/printer_vendors.h`
- Implementation: `m68k_kernel/printer/printer_vendors.c` (linked into `.text` to preserve `.extrom` headroom).
