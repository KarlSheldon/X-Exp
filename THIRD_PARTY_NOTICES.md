# Third-Party Notices & Acknowledgements

**AmI x64** (`AmI x64 v0.7`, `AmI x64 Rom v.07`, `AmI x64 Shell`) and its platform forks (**Ai-X Mac**, **Ai-XPi**, **Ai-X-Web**) are released under the **GNU General Public License v3.0** (see [`LICENSE`](LICENSE)).

Where source material, upstream open-source libraries, applications, fonts, or technical specifications are incorporated, adapted, or fetched at build time, they retain their respective upstream licenses and copyrights as acknowledged below.

---

## 1. Integrated Application Suites

| Component | Source / Author | License | Notes |
|---|---|---|---|
| **AiWriter** (`SYS:Apps/AiWriter`) | [KarlSheldon/FinalWritter](https://github.com/KarlSheldon/FinalWritter) — Karl Sheldon | MIT License | Renamed to `AiWriter` on disk and UI; native AmI x64 OS backend (`src/aix_plat.c`), manuals & UK English dictionary included. |
| **AmigaBasic** (`SYS:Apps/AmigaBasic`) | [KarlSheldon/AmigaBasic](https://github.com/KarlSheldon/AmigaBasic) — Karl Sheldon | MIT License | Native AmI x64 OS RTG backend (`src/aix_gfx.c`) and documentation included. |
| **AiSheet** (`SYS:Apps/AiSheet`) | [KarlSheldon/AiSheet](https://github.com/KarlSheldon/AiSheet) — Karl Sheldon | MIT License | Native AmI x64 OS backend (`src/aix_plat.c`), ARexx `AISHEET.1`, and docs included. |
| **AiPage** (`SYS:Apps/AiPage`) | [KarlSheldon/AiPage](https://github.com/KarlSheldon/AiPage) — Karl Sheldon | MIT License | Native AmI x64 OS backend (`src/aix_plat.c`), ARexx `AIPAGE.1`, and docs included. |
| **ABasiC / Ai-Basic** (`SYS:Apps/Ai-Basic`) | [KarlSheldon/Ai-Basic](https://github.com/KarlSheldon/Ai-Basic) — Karl Sheldon | MIT License | Native AmI x64 OS RTG backend (`src/aix_gfx.c`) and docs included. |
| **AmiGimp** (`SYS:Apps/AmiGimp`) | [KarlSheldon/AmiGimp](https://github.com/KarlSheldon/AmiGimp) — Karl Sheldon | MIT License | Native AmI x64 OS backend (`src/aix_plat.c`), ARexx `AMIGIMP.1`, and docs included. |
| **AmigaWork Suite** (`AmiRuntime`, `AmigaWebIRC`, `AmiTelnet`, `AmigaFTP60`, `AmiWork`, `AmigaDrive`) | Karl Sheldon (`apps/amigawork/THIRD-PARTY-NOTICES.txt`) | MIT License | Ported to MC68060 POSIX sockets, `mbedTLS 3.6.2`, and AmI x64 Workbench GUI. |
| **AmiJS** (`MuJS 1.3.12`) | Artifex Software, Inc. (`apps/amigawork/amijs/COPYING`) | ISC License | Embedded JavaScript interpreter for AmigaWork / CLI. |
| **Aerion Mail Client** (`apps/aerion/`) | Adapted from [hkdb/aerion](https://github.com/hkdb/aerion) | Upstream Open Source License | Ported with `ribbon.library` tabbed toolbar, DataTypes rendering, Gmail/Google Contacts OAuth2 sync, ARexx `AERION.1`, `MAILTO:` handler, and `MailtoHandler` commodity. |

---

## 2. AmigaWeb 2.0 & Multimedia Upstream Libraries

Fetched and built by `posix_gnu/recipes/build_web_sysroot.sh`:

| Library | Version | Upstream Source | License |
|---|---|---|---|
| **Mbed TLS** | `3.6.2` | [Mbed-TLS/mbedtls](https://github.com/Mbed-TLS/mbedtls) | Apache-2.0 OR GPL-2.0-or-later |
| **Brotli** | `1.1.0` | [google/brotli](https://github.com/google/brotli) | MIT |
| **nghttp2** | `1.64.0` | [nghttp2/nghttp2](https://github.com/nghttp2/nghttp2) | MIT |
| **libcurl** | `8.11.1` | [curl/curl](https://github.com/curl/curl) | curl License (MIT-like) |
| **Lexbor** | `2.4.0` | [lexbor/lexbor](https://github.com/lexbor/lexbor) | Apache-2.0 |
| **libpng** | `1.6.44` | [pnggroup/libpng](https://github.com/pnggroup/libpng) | libpng License |
| **libjpeg-turbo** | `3.0.4` | [libjpeg-turbo/libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) | IJG / BSD-3-Clause / zlib |
| **libwebp** | `1.4.0` | [webmproject/libwebp](https://github.com/webmproject/libwebp) | BSD-3-Clause |
| **FreeType** | `2.13.3` | [freetype.org](https://freetype.org/) | FTL / GPL-2.0-or-later |
| **QuickJS-NG** | `0.8.0` | [quickjs-ng/quickjs](https://github.com/quickjs-ng/quickjs) | MIT |
| **Wasm3** | `0.5.0` | [wasm3/wasm3](https://github.com/wasm3/wasm3) | MIT |
| **Lua** | `5.4.7` | [lua.org](https://www.lua.org/) | MIT |
| **NanoSVG** | — | [memononen/nanosvg](https://github.com/memononen/nanosvg) | zlib |

---

## 3. GNU Toolchain, POSIX Userland & System Libraries

Fetched and built by `posix_gnu/recipes/build_gnu_*.sh` and `build_ncurses_git.sh`:

| Package | Version | License |
|---|---|---|
| **GCC** (`gcc`, `g++`, `gfortran`, `libobjc`, `libstdc++`) | `13.3.0` | GPL-3.0-or-later WITH GCC-exception-3.1 |
| **glibc** | `2.39` | LGPL-2.1-or-later |
| **GNU Binutils** | `2.42` | GPL-3.0-or-later |
| **GDB** | `14.2` | GPL-3.0-or-later |
| **GNU Make / Bash / Coreutils / sed / grep / gawk / diffutils / patch / findutils / tar / gzip / m4 / bison / autoconf / automake / libtool / wget** | `4.4.1` / `5.2.21` / `9.5` / `4.9` / `3.11` / `5.3.0` / `3.10` / `2.7.6` / `4.9.0` / `1.35` / `1.13` / `1.4.19` / `3.8.2` / `2.72` / `1.16.5` / `2.4.7` / `1.25.0` | GPL-3.0-or-later (GPL-2.0+ where applicable) |
| **GMP / MPFR / MPC / ISL** | `6.3.0` / `4.2.1` / `1.3.1` / `0.24` | LGPL-3.0 / GPL-3.0 / MIT |
| **Perl / perl-cross** | `5.38.2` / `1.5.2` | Artistic-1.0 / GPL-1.0+ |
| **ncurses** | `6.5` | MIT-style (X11) |
| **Git** | `2.47.1` | GPL-2.0-only |
| **OpenSSL** | `3.0.15` | Apache-2.0 |
| **zlib / bzip2 / xz** | `1.3.1` / `1.0.8` / `5.6.2` | zlib / BSD-style / 0BSD & GPL-2.0+ |
| **flex / pkgconf** | `2.6.4` / `2.2.0` | BSD-style / ISC |
| **Mesa 3D** | `24.3` bridge | MIT / BSD / Apache-2.0 (see [mesa3d.org](https://mesa3d.org/)) |
| **CPython** (`python3`, `libpython3.12`) | `3.12.16` | PSF License Agreement v2 (`posix_gnu/recipes/build_python3.sh`) |
| **libffi / Expat / SQLite / GNU Readline** | `3.4.6` / `2.6.4` / `3.47.2` / `8.2` | MIT / MIT / Public Domain / GPL-3.0-or-later |
| **Pure-Python Wheelhouse** (`/usr/share/python-wheels`) | `pip`, `setuptools`, `wheel`, `requests`, `httpx`, `flask`, `jinja2`, `werkzeug`, `rich`, `pygments`, `click`, `beautifulsoup4`, `pyyaml`, `toml`, `pytest`, `sympy`, `mpmath`, `networkx`, `tabulate`, `tqdm`, `markdown`, `sqlparse`, `defusedxml`, `python-dateutil`, `attrs`, `pyparsing` (+ deps) | Respective upstream permissive licenses (MIT / BSD-3-Clause / Apache-2.0 / PSF / MPL-2.0) |

---

## 4. Fonts & Host-Staged Typography

- **Google Web Fonts Pack** (installed on build host via `scripts/install_web_fonts.sh` and staged into `SYS:Fonts/`):
  - **SIL Open Font License 1.1 / Apache-2.0 / Ubuntu Font License:** `Roboto`, `Roboto Condensed`, `Open Sans`, `Lato`, `Montserrat`, `Inter`, `Ubuntu`, `Ubuntu Mono`, `Fira Code`, `JetBrains Mono`, `Inconsolata`, `Noto Sans`, `Noto Serif`, `Noto Mono`, `Noto Sans Mono`, `EB Garamond`, `PT Sans`, `PT Serif`, `Poppins`, `Source Sans 3`, `Oswald`, `Raleway`, `Nunito`, `Work Sans`, `Lora`, `Playfair Display`, `Merriweather`, `Carlito` (Calibri-metric compatible), `Caladea` (Cambria-metric compatible).
- **Microsoft TrueType Core Fonts for the Web:**
  - **NOT committed to Git or redistributed in source repositories.** Installed locally on the build host by running `scripts/install_web_fonts.sh` (`ttf-mscorefonts-installer`) under Microsoft's End User License Agreement for Core Fonts for the Web (`Andale Mono`, `Arial`, `Arial Black`, `Comic Sans MS`, `Courier New`, `Georgia`, `Impact`, `Times New Roman`, `Trebuchet MS`, `Verdana`, `Webdings`).
- **Liberation & DejaVu Fonts:** SIL OFL 1.1 / Bitstream Vera / DejaVu License.

---

## 5. Specifications, Clean-Room Reimplementations & Bundled Tools

- **No proprietary Kickstart, Workbench, or AmigaOS ROM binaries** are contained in this repository or its generated images.
- **AmigaOS 3.1/3.2 / NDK 3.2R4, CyberGraphX, MUI, ClassAct/ReAction, Warp3D, AmiSSL, SANA-II Rev 3, Roadshow/AmiTCP/Miami, and Aminet Library APIs:** Clean-room reimplementations targeting documented public specifications and compatibility interfaces.
- **EA IFF 85 Standard (1987):** Electronic Arts *Interchange Format Files* specification.
- **Standards Referenced:** POSIX / IEEE Std 1003.1, IEEE 802.11i (WPA/WPA2), Bluetooth L2CAP/HIDP, UEFI 2.x, USB xHCI, Intel HD Audio, AHCI, NVMe, X11R7, Wayland.
- **Windows QEMU Test Package (`AmigaOS68k-Workbench32-Windows-QEMU.zip`):** Bundles upstream **QEMU** (`qemu-system-x86_64`) for Windows testing under GPL-2.0 and its bundled DLL licenses (see `qemu/COPYING` inside the archive).

## 6. Host-Staged Aminet Applications (`SYS:AminetApps/`)

The 12 full (non-demo) m68k Aminet applications below are **NOT committed to Git**. They are fetched on the build host via `scripts/fetch_aminet_apps.py` into `build/aminet_apps/` and staged by `image/mkusbimg.py` into individual folders under `SYS:AminetApps/<App>/` on the PFS3 hard drive partition (**22.09 MiB extracted, 0 B in Kickstart ROM**). All rights remain with their respective upstream authors and licenses as stated inside each app's bundled `.readme` / docs:

| Folder | Application | Version | Aminet Path | Author(s) |
|---|---|---|---|---|
| `AddBase` | AddressBase (contact database) | — | `biz/dbase/AddBase.lha` | `perrinerj@wofford.edu` |
| `AmigaBase` | AmigaBase (programmable GUI database) | 2.6 | `biz/dbase/AmigaBase26.lha` | Steffen Gutmann (`gutmann@ieee.org`) |
| `AnalytiCalc` | AnalytiCalc (spreadsheet) | 25.03B | `biz/spread/AnalytiCalc.lha` | Glenn Everhart |
| `FileX` | FileX (`FileX.68060` hex editor) | 2.7a | `disk/moni/FileX-68K.lha` | Klaas Hermans & Open Source Team |
| `JanoEditor` | JanoEditor (Intuition text editor) | 1.01d | `text/edit/JanoEditor.lha` | Cyrille Guillaume |
| `MCAmiga` | MyCommander Amiga X-Phile Edition | 1.1 | `util/dir/MCAmigaXPE.lha` | Philip Yaromenka, Marcus Sackrow |
| `Scout` | Scout (system monitor & inspector) | 3.6 | `util/moni/Scout_os3.lha` | Scout Open Source team, Thore Böckelmann |
| `AmigaMARK` | AmigaMARK (benchmark suite) | 1.1 | `util/moni/AmigaMARK-amigaos3.lha` | Rupert Hausberger |
| `MysticView` | MysticView (image viewer) | 1.07 | `gfx/show/MysticView.lha` | Timm S. Mueller |
| `AmiDraw` | AmiDraw (2D vector editor) | 0.04 beta | `gfx/edit/AmiDraw.lha` | `SKleinheinrich@t-online.de` |
| `HippoPlayer` | HippoPlayer (music/module player) | 2.45 | `mus/play/hippoplayer.lha` | K-P Koljonen |
| `AmiFire` | AmiFire (lightweight web browser) | 0.9.704 | `comm/www/AmiFire.lha` | Rafal "Terror" Fajfrowski |

*Note:* `TurboCalc5` (`biz/spread/TurboCalc5.lha`) was tested separately as a commercial demo on a scratch disk and is **not** bundled in `SYS:AminetApps/`.

---

## 7. Trademarks

All product names, logos, and brands — including *Amiga*, *Kickstart*, *Workbench*, *AmigaDOS*, *ARexx*, *Microsoft*, *Windows*, *Apple*, *Mac*, *Raspberry Pi*, and *Google* — are property of their respective owners. Their mention does not imply endorsement or affiliation.
