# AmigaWeb 1.5 Browser, AmigaWork Suite & Web DataTypes

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

> **Scope note:** `AmigaWeb` is a **native MC68060 Chromium-style tabbed Workbench web browser** built specifically for AmigaOS68k and powered by **real upstream C libraries cross-compiled from source** into `build/m68k-sysroot` (`/usr/lib`, `/usr/bin`). It is **not** a port of upstream Google Chrome / Chromium (upstream Chromium has no MC68060 / 32-bit big-endian target, requires ≥100 GB disk, Clang/`libc++`/Rust, Linux X11/GTK/seccomp, and >400 MiB RSS).

---

## 1. Architecture

All heavy third-party libraries live on the PFS3 system disk (`/usr/lib/*.a`, `/usr/bin/*`) rather than in Kickstart ROM, keeping `.extrom` (`742,774 B` / `900 KiB` target) and `.text` (`372,754 B` / `460 KiB` target) comfortably within ROM budgets.

| Layer | Component | Location |
|---|---|---|
| Browser UI & Tabs | `AmigaWeb 1.5` (dark-slate + sky-blue theme, **6 top dropdown menus** `File`/`Edit`/`View`/`Favourites`/`Tools`/`Help`, 8-tab strip, **modern vector icon toolbar** with 12 crisp icons, omnibox w/ protocol badge, colored search-engine pill, caret/placeholder & inline star, **floating Favourites list** persisted to `favourites.txt`, **floating Downloads list** + badge + shelf, **zero-retention Save Page**, **native Print Preview & Output** via `SYS_AMIGA_LVO` op 26, **4 default search engines** w/ omnibox keyword aliases, zoom `80–150%`, bottom status bar w/ live toasts, DevTools drawer + `[Trim]`, dynamic `LOW`/`STD`/`HIGH` RAM scaling, session cookies, `GET`/`POST` `<form>`, `<textarea>`/`<select>`/masked `password`, vertical scrollbar, UTF-8/ISO-8859-1, `<table>`/`<center>`, protocol-relative `//` URLs) | `/usr/bin/amigaweb` (launched by `SYS:Tools/AmigaWeb`, desktop icon, **`Internet`** menu, or `AmigaWeb` CLI) |
| Workbench Bridge | `SYS_AMIGA_LVO` ops `7..15` + ops `24` (`amiga_mem_query`), `25` (`amiga_dt_decode_text`), and **`26` (`amiga_wb_print_window` / `amiga_wb_print_file`)**; contiguous copies in ops `8`/`15`; Z-order-safe background window blit (`intuition_redraw_all()` when `ew->win != FirstWindow`); `ext_win_on_redraw()` uses fast `ClipRect`-span `wb_memcpy` **`gfx_blit_argb_opaque()`**; external surface `ew->buf` allocated in the 16 MiB shared ExecPool | `ndk/include_ext/amigaos68k/amiga_lvo.h`, `ndk/libamiga/amiga_elf_bridge.c`, `m68k_kernel/posix/posix_loaders.c`, `kickstart/libs/graphics_layers.c` |
| Fast Strict-TLS CA | Curated 22-root **`/etc/ssl/certs/ca-fast.crt`** (`30 KiB` vs `178 KiB` / 121 roots) generated at image build; full bundle remains intact for automatic one-shot strict-TLS fallback on `CURLE_PEER_FAILED_VERIFICATION` | `image/mkusbimg.py`, `browser/amigaweb/aw_net.c`, `tools/gdrived/gdrived.c`, `apps/amigawork/amiwork/amiwork.c` |
| AMPL Plugins | 4 staged manifests (`IFFMeta`, `HelloCmd`, **`WebAccel` v1.2**, `RexxMath`); `plugins.c` shrunk manifest temp buffer (`4096 → 1024 B`), exact `EXEC=` allocation, and fixed `code_buf` leaks | `plugins/manager/plugins.c`, `SYS:Plugins/web_accel.plugin` |
| TCP/IP Stack | `MAX_SOCKS=64`, 32 KiB RX / 16 KiB TX windows, out-of-order reassembly, 600 ms retransmit/`TIME_WAIT` timers, non-blocking `EINPROGRESS`, strict `POLLOUT`, connected UDP, `/etc/hosts`, CNAME DNS + 16-entry TTL cache, `/etc/resolv.conf`; `bsdsocket.library` **`WaitSelect()`** (timeout + Exec signal wake), persistent **`SetErrnoPtr()`**, **`SetSocketSignals()`**, and **`SocketBaseTagList()`** | `m68k_kernel/net/tcpip_stack.c` |
| Kickstart DataTypes v47.3 | `58` total registered DataTypes (Web IDs `40..52` + IDs `53..57`: `markdown`, `office`, `sqlite`, `csv`, `yaml`); 16.16 fixed-point scalers, bounded 2 KiB MIME/SVG probe, bulk `dw_sb_write()`, FLAC/MP2/MP3 peak heap reductions | `kickstart/libs/datatypes_lib.c`, `datatypes_web.c`, `dt_audio_codecs.c`, `SYS:Devs/DataTypes/`, `SYS:Classes/DataTypes/` |
| AmigaWork Suite | 8 MC68060 POSIX apps + `AmiRuntime` URL parser integrated from Google Drive `AmigaWork/` and clean-room companions (see Section 5) | `apps/amigawork/`, `/usr/bin/*`, `SYS:Tools/*` |
| Downloads Folder | Dedicated desktop `Downloads` drawer (default `SYS:Downloads`) + `SYS:Prefs/Downloads` (`DownloadsPrefs`, IFF `FORM PREF / DNLD`) with relocate & move-existing | `workbench/prefs/wb_prefs.c`, `workbench/desktop/workbench_desktop.c` |

---

## 2. AmigaWeb 1.5 Modern UI, Dynamic Memory Profiles & Optimization

`AmigaWeb 1.5` upgrades the browser chrome (`AW_MENUBAR_H=24`, `AW_TABBAR_H=30`, `AW_NAVBAR_H=40`, `AW_CHROME_TOP=94`, `AW_STATUS_H=22`) with a dark-slate & sky-blue palette, 12 vector icons, 6 dropdown menus, floating Favourites and Downloads panels, zero-retention Save Page, default search engines with omnibox query routing, and native Print Preview & Output via `SYS_AMIGA_LVO` op 26, while keeping the dynamic **`LOW`/`STD`/`HIGH`** memory profiles and compact footprint (`aw_app_t = 46,696 B` / `aw_tab_t = 892 B` on MC68060; `49,816 B` / `944 B` on x86_64 host):

- **Icon Toolbar & Omnibox:** Back, Forward, Reload, Home; Omnibox with protocol lock/globe badge (`TLS`/`FTP`/`WEB`/`SYS`/`FILE`), clickable colored search-engine pill (`G`/`DDG`/`AMN`/`W`), URL/search entry with placeholder & caret, and inline Favourite star (filled gold when saved); right action buttons for **Favourites**, **Save Page**, **Print**, **Downloads** (with live green count badge), and **DevTools**.
- **Top Menu Bar (6 Dropdown Menus):** `File` (`New Tab`, `Close Tab`, `Save Page As...`, `Print Page...`, `Open Downloads Folder`, `Downloads List`, `Quit`), `Edit` (`Focus Address Bar`, `Search with <Engine>`, `Clear HTTP & Image Cache`), `View` (`Reload`, `Zoom In/Out/100%`, `DevTools Drawer`, `Memory Profiler`), `Favourites` (`Add Current Page`, `Manage Favourites...`, live list), `Tools` (default search engine radio selector, `about:plugins`/`apps`/`memory`, launch `AmiTelnet`/`AmigaFTP60`), and `Help` (`Welcome Page`, `GDRIVE:`, `About AmigaWeb 1.5`).
- **Persistent Favourites & Prefs:** Saved under `/sys/Prefs/Env-Archive/AmigaWeb/favourites.txt` (`title\turl`, up to `16` items; seeded with `Welcome`, `Google`, `Aminet`, `DuckDuckGo`, `SVG Demo`, `Markdown`, `SQLite`, `GDRIVE:`, `Plugins`, `Apps`, `Memory`) and `prefs.ini` (`SEARCH_ENGINE=<name>`, `ZOOM=<80..150>`).
- **Save Page (Zero Extra RAM Retention):** Writes exact bytes from the bounded `http_cache[]` if present, otherwise copies the local file via `aw_map_local_path()`, otherwise serializes the live DOM to standalone UTF-8 HTML5 into `<downloads_dir_posix>/<Title>.html`, appending a `"Saved"` entry to the Downloads list and shelf (`[AMIGAWEB-SAVE]`).
- **Search Engine Default & Omnibox Routing:** Supports `Google` (`g `), `DuckDuckGo` (`ddg `), `Aminet` (`aminet `), and `Wikipedia` (`wiki `), plus forced `?query` prefix, whitespace queries, and dot-less single-word queries (non-`localhost`). Logs `[AMIGAWEB-SEARCH]`.
- **Native Print Preview & Output (`SYS_AMIGA_LVO` op 26):** `amiga_wb_print_window(win, title, y_off, crop_h)` closes transient overlays, crops the clean page viewport (`y_off = AW_CHROME_TOP`, `crop_h = vh`), and opens the modeless Workbench `wb_app_print_requester()` (A4 preview + driver/paper/colour/DPI/PDF controls) directly in front of `AmigaWeb`.
- **Keyboard Shortcuts & CLI Flags:** `Ctrl+T` new tab, `Ctrl+W` close tab, `Ctrl+S` save page, `Ctrl+P` print, `Ctrl+D` toggle favourite, `Ctrl+J` toggle Downloads list (guarded on `ev.qual & 0x08` so Enter is unaffected), `Ctrl+L` focus address bar, `Ctrl+R` reload, `Ctrl+Q` quit, `+`/`-`/`0` zoom (`80–150%`), `Esc` dismiss menus/panels/focus, plus `j`/`k`/`Space`/`g`/`G`/`/`/`b`/`r` and rawkey arrows/`PgUp`/`PgDn`/`Home`/`End`. New CLI flags: `--search-engine <name>`, `--search <query>`, `--open-menu <0..5>`, `--open-favourites`, `--open-downloads`, `--save-page`, `--print-page`.

`AmigaWeb 1.5` retains auto-selected **`LOW`**, **`STD`**, or **`HIGH`** memory profiles at startup via `amiga_mem_query()` (overridable with `--low-mem` / `--high-mem`), session cookies, `GET`/`POST` `<form>`, `<textarea>`/`<select>`/masked `<input type="password">`, a proportional 6 px vertical scrollbar, UTF-8 + `ISO-8859-1` decoding, protocol-relative `//` URLs, HTML presentational attributes, multi-line `<table>` layout, spacer-GIF filtering, and `www.aminet.com` → `https://aminet.net/` guidance.

| Resource / Cap | `LOW` (`--low-mem`) | `STD` (default) | `HIGH` (`--high-mem` / `PV_HMEM >= 1 GiB`) |
|---|---:|---:|---:|
| DOM nodes / layout boxes (`AW_MAX_NODES_*` / `AW_MAX_BOXES_*`) | `1,024` / `1,024` | `4,096` / `4,096` | `8,192` / `8,192` |
| CSS rules (`AW_MAX_RULES_*`) | `512` | `1,024` | `2,048` |
| Shared image cache (`48` slots max) | `1 MiB` | `6 MiB` | `16 MiB` |
| HTTP/`RAD:` LRU cache (`32` slots) | `512 KiB` | `3 MiB` | `8 MiB` |
| Per-item HTTP/`RAD:` cache cap | `128 KiB` | `512 KiB` | `1 MiB` |
| QuickJS runtime heap limit | `4 MiB` | `16 MiB` | `32 MiB` |

Core architecture & optimization metrics carried from `1.2` → `1.3` → `1.4`:

| Metric / Component | Before (`1.0` / `1.2`) | After (`AmigaWeb 1.4`, MC68060) | Notes |
|---|---:|---:|---|
| `sizeof(aw_app_t)` | `8,353,032 B` (1.0) / `44,384 B` (1.2) | **`46,548 B`** *(MC68060)* / `49,664 B` *(host)* | `179.5×` smaller than 1.0; adds dynamic profile fields, `32`-slot HTTP/`RAD:` LRU, `48`-slot image cache |
| `sizeof(aw_tab_t)` | `1,039,704 B` (1.0) | **`944 B`** *(x86_64 host)* | Dynamic node/box/string slab arenas (`AW_MAX_TABS=8`) + `aw_form_field_t` table |
| `raw_html` retention | Kept per tab | **`0 B`** | Parsed into compact DOM slab; raw response buffer freed immediately |
| FreeType glyph cache | 256-slot direct `64 KiB` + hinting (1.2) | **2-way 512-slot, `96 KiB` slab, `FT_LOAD_NO_HINTING`** | Unicode BMP cache key (UTF-8 multi-byte decoding), zero per-glyph `malloc`, SWAR blend |
| Workbench window blit | Per-pixel `Layer_PointVisible` alpha (1.2) | **`gfx_blit_argb_opaque()` `ClipRect`-span `wb_memcpy`** | Optimized `gfx_blit_argb_alpha()` too (`a==255` fast path); **`blit_ms = 190–280ms`** on `900×600` surface |
| Image cache & scaling | Per-tab / float scaling | Shared bounded LRU: `1 / 6 / 16 MiB`, `48` slots | In-place RGBA→ARGB, libjpeg DCT downscale, 16.16 fixed-point scaler, spacer `pix.gif`/`blank.gif` filter |
| HTTP/HTTPS & `RAD:` cache | RAM-only / write-only spill (1.2) | Bounded LRU (`32` slots, `512K / 3M / 8M`) + **binary `AWC1` `.awc` `RAD:` read-back** | Cross-process `RAD-CACHE` (`0ms` hit, `req_count=1` across separate processes); `RAD:`/`RAD0:`..`RAD3:` browsable |
| Strict-TLS CA bundle | `121` roots / `178 KiB` (1.2) | **22-root `ca-fast.crt` (`30 KiB`, `5.9×` smaller)** | Auto-upgrades to full `ca-certificates.crt` on `CURLE_PEER_FAILED_VERIFICATION`; also wired into `gdrived` & `amiwork` |
| HTTP protocol default | `CURL_HTTP_VERSION_2TLS` (1.2) | **`CURL_HTTP_VERSION_1_1` (`--http2` opt-in)** | Eliminates Cloudflare/edge HTTP/2 framing retries; keeps `br, gzip, deflate` |
| DOM/CSS matching | Linear `strcasecmp` + $O(L^2)$ `strncat` | FNV-1a `aw_hash_cs`/`aw_hash_ci` + `512 B` stack buffer + $O(L)$ `aw_dom_get_text_rec()` | Skips `<script>`/`<style>`/`<meta>`/`<noscript>` text bloat; inserts sibling element spaces |
| JavaScript runtime | QuickJS always allocated | `--js-engine qjs\|mujs\|off` + dynamic limit (`4/16/32 MiB`) | `mujs`: invokes `/usr/bin/amijs` with **zero QuickJS heap**; skips oversized remote inline `<script>` (>16 KiB) |
| DataTypes v47.3 codecs | `512 KiB` FLAC / `2.3 MB` MP2-MP3 `pcm` | FLAC `max_bs` (**`32 KiB`, `16×` smaller**), pre-scanned exact MP2/MP3 `pcm` (**`~45×` smaller**) | 16.16 fixed-point scalers, `2 KiB` MIME/SVG probe, bulk `dw_sb_write()` |
| `amigaweb` / `gdrived` / `amigawebirc` | `4,436 KiB` / `1,534,816 B` / `bss=56,668 B` | **`4,461 KiB`** / **`1,531,961 B`** / **`bss=42,204 B`** | `bp` `49 KiB` (10 BP7 menus + dirty-cell blit), `bpc` `114 KiB` (`--use-gcc`) |

Measured live QEMU **Before (`1.2`) vs. After (`1.3` / `1.4`)** speed & heap readings (0 MMU faults):

| Benchmark (QEMU TCG) | `AmigaWeb 1.2` | `AmigaWeb 1.3` / `1.4` | Speedup / Savings |
|---|---:|---:|---|
| `SYS:Samples/Web/sample.md` `render_ms` | `5,980 ms` | **`2,760 ms`** (`blit_ms=240ms`, glyph `77.9%` hit) | **`2.17×` faster** |
| `--low-mem about:memory` `render_ms` | `6,480 ms` | **`3,190 ms`** (`blit_ms=570ms`, glyph `83.8%` hit) | **`2.03×` faster** |
| `--js-engine mujs` mock HTTP `render_ms` / `heap_used` | `4,210 ms` / `411,336 B` | **`1,990 ms` / `228,960 B`** (`blit_ms=300ms`) | **`2.12×` faster**, **`-44.3%` heap** |
| `ftp://` listing `render_ms` / `heap_used` | `4,460 ms` / `415,496 B` | **`1,750 ms` / `232,744 B`** (`blit_ms=190ms`) | **`2.55×` faster**, **`-44.0%` heap** |
| `https://example.com` wall time (strict TLS) | `88.0 s` | **`64.6 s`** *(incl. 1 transient `rc=52` retry)* | **`-23.4 s` (`-26.6%`)** |
| `GET https://example.com` primary / `/s.js` | `43,070 ms` / `2,920 ms` | **`30,830 ms` / `1,270 ms`** (`ca-fast.crt`, 0 fallback) | **`1.40×` / `2.30×` faster** |
| Live `https://www.google.com/` (`1.4`, `-m 2G`) | *(n/a)* | **`200 HTTP/1.1 tls=1`**, `render_ms=2020`, `blit_ms=250`, `heap_used=639,104 B`, `img_cache=101,120 B` | Color logo, search box, submit buttons, `profile=high` |
| Live `https://aminet.net/` (`1.4`, `-m 2G`) | *(n/a)* | **`200 HTTP/1.1 tls=1`**, `render_ms=2280`, `blit_ms=260`, `nodes=8192`, `boxes=2094`, `http_cache=286,248 B` | Search box, `86,253` packages, multi-column table |
| HighMem `RAD:` cross-process reload (`-m 8G`) | *(cold re-fetch)* | **`http=RAD-CACHE` (`0 ms`, `rad_hits=1`, `req_count=1`)** | **Zero network I/O** |

> **Real-world site note (`aminet.net` vs `www.aminet.com`):** The official Amiga software archive is **`https://aminet.net/`** (verified live over TLS, `286 KiB`, `86,253` packages, rendered as a multi-column table in `AmigaWeb 1.4`). `www.aminet.com` is an unrelated domain (TLS reset on HTTPS; `403 openresty` / `AM Private Enterprises, Inc.` on HTTP). `AmigaWeb 1.4` automatically offers a clickable `https://aminet.net/` link whenever `aminet.com` returns an HTTP error.

*(Note: `[AMIGAWEB-MEM]` prints immediately before the first frame draw, so `glyph_cache` reads `0` there while `[AMIGAWEB-PERF]` and the DevTools `Memory` tab show live slab bytes/hits/misses and real elapsed `Frame:`/`Blit:` milliseconds.)*

DevTools includes a **`Memory`** tab displaying `AmigaWeb 1.4`, active dynamic profile (`low`/`std`/`high`), `aw_app_t` size, live `Frame:` & `Blit:` ms, node/box/JS caps, image/HTTP/`RAD:`/glyph (`96 KiB` 2-way) cache stats, Exec/HighMem/RAD telemetry, active JS engine & TLS CA profile (`fast`/`full`), and a green **`[Trim]`** button that flushes all caches, sheds inactive-tab layout boxes, and calls `malloc_trim(0)`.

---

## 3. Extended Protocols, Internal Pages & Built-In Viewers

Handled in `browser/amigaweb/aw_url.c`, `aw_net.c`, `aw_doc_formats.c`, and `aw_main.c`:

- **Schemes:** `https://` (strict TLS via mbedTLS 3.6.2 + `ca-fast.crt` with automatic fallback to `ca-certificates.crt`), `http://`, `ftp://` (PASV + `CURLOPT_FORBID_REUSE`, clickable HTML directory cards), `file://`, `SYS:`, `RAM:` (`/ram`), `RAD:`/`RAD0:`..`RAD3:` (`/mnt/rad0`..`/mnt/rad3`, recognized in both `aw_url.c` and `aw_main.c` so `RAD:.aw_cache` browses locally), `DH0:` (`/sys`), `GDRIVE:` / `gdrive://` (`/mnt/gdrive`), `github://owner/repo` (validated → `https://api.github.com/repos/...`), `irc://` / `ircs://` (spawns `/usr/bin/amigawebirc` unless `--no-spawn`), `telnet://` (spawns `/usr/bin/amitelnet` unless `--no-spawn`).
- **Internal pages:** `about:memory` (live memory, HTTP/`RAD:`/image/glyph caches, TLS CA bundle, HighMem/RAD inspector), `about:plugins` (AMPL OS plugins from `SYS:Plugins/` incl. `WebAccel` v1.2, Kickstart DataTypes v47.3 summary, HighMem/RAD/CA/GDrive mounts), `about:apps` (integrated AmigaWork apps & sample files).
- **Built-in HTML viewers:** Markdown (`.md`), JSON (`.json`), CSV/TSV (`.csv`/`.tsv`), PDF (`.pdf` metadata & text preview), FTP listings, local directory listings, SVG/SVGZ, raster images (`PNG`, `JPEG`, `WebP`, `GIF`), plus **native Kickstart DataTypes v47.3 text decoding via `SYS_AMIGA_LVO` op 25 (`amiga_dt_decode_text`)** for `.docx`, `.xlsx`, `.pptx`, `.rtf`, `.sqlite`, `.yaml`, `.woff`, `.woff2`, `.mht`, and archives (`ZIP`, `LHA`, `7z`, `TAR`, `GZ`, `BZ2`, `XZ`, `RAR`).

---

## 4. Upstream C Libraries Ported into `build/m68k-sysroot`

Built reproducibly via `bash posix_gnu/recipes/build_web_sysroot.sh` (static `.a` libs, CLI binaries dynamically linked against `glibc 2.39` so `getaddrinfo()` loads `libnss_files.so.2` / `libnss_dns.so.2` cleanly; `libcurl` includes pre-TCP `Curl_ssl_prewarm_ca()` caching into `g_mbed_ca_cache`):

| Library | Version | Role | Installed Artifacts |
|---|---|---|---|
| **mbedTLS** | `3.6.2` | TLS 1.2 + TLS 1.3, ALPN, SNI, PSA Crypto | `libmbedtls.a`, `libmbedx509.a`, `libmbedcrypto.a`, `/etc/ssl/certs/ca-certificates.crt`, `/etc/ssl/certs/ca-fast.crt` (image build) |
| **Brotli** | `1.1.0` | RFC 7932 HTTP & WOFF2 decompression (`amigaweb` & `gdrived` link dec+common only) | `libbrotlicommon.a`, `libbrotlidec.a`, `libbrotlienc.a`, `/usr/bin/brotli` |
| **nghttp2** | `1.64.0` | HTTP/2 framing & HPACK | `libnghttp2.a` |
| **libcurl** | `8.11.1` | HTTP/1.1, HTTP/2, HTTPS, FTP, Brotli/gzip, redirects, WebSockets (`ws://`/`wss://`) | `libcurl.a`, `/usr/bin/curl` |
| **Lexbor** | `2.4.0` | HTML5 & CSS3 parser | `liblexbor_static.a` |
| **libpng** | `1.6.44` | PNG decoder | `libpng16.a` |
| **libjpeg-turbo** | `3.0.4` | JPEG decoder (portable C, DCT downscale) | `libjpeg.a` |
| **libwebp** | `1.4.0` | WebP decoder (`amigaweb` links `-lwebpdecoder` only) | `libwebp.a`, `libwebpdecoder.a`, `libsharpyuv.a` |
| **FreeType** | `2.13.3` | TTF, OTF, WOFF, WOFF2 text rasterization (zlib + png + brotli) | `libfreetype.a` |
| **QuickJS-NG** | `0.8.0` | ES2023/ES2024 JavaScript engine (`DOM`, `fetch`, `WebSocket`, `WebAssembly`) | `libqjs.a`, `/usr/bin/qjs` |
| **Wasm3** | `0.5.0` | WebAssembly `.wasm` interpreter (big-endian MC68060) | `libm3.a`, `/usr/bin/wasm3` |
| **Lua** | `5.4.7` | `<script type="text/lua">` + CLI scripting | `liblua.a`, `/usr/bin/lua`, `/usr/bin/luac` |
| **NanoSVG** | `master` | Vector `<svg>` rasterizer headers | `/usr/include/nanosvg/{nanosvg,nanosvgrast}.h` |

---

## 5. Incorporated `AmigaWork` MC68060 Applications

Staged to `/usr/bin/`, `SYS:Tools/` icons, Workbench launchers, and AmigaDOS CLI commands. Licensing notices are retained in `apps/amigawork/THIRD-PARTY-NOTICES.txt`.

| Binary | Source Provenance | Size (stripped) | Notes & Adaptations |
|---|---|---:|---|
| `amigawebirc` | **Drive port** (`AmigaWork/AmigaWebIRC`, MIT) | `578 KiB` | Ported to POSIX sockets + mbedTLS 3.6.2 + WB surface GUI; trimmed static BSS (`-14.5 KiB`) and pre-clipped row-pointer `draw_str()` |
| `amitelnet` | **Drive port** (`AmigaWork/AmiTelnet`, MIT) | `17 KiB` | `AmiTelnet 1.1`: `telnet.c`/`telnet.h` retained verbatim; **native `720×480` ARGB Workbench terminal GUI** (`Host`/`Port`/`Connect`/`Disconnect`/`Echo`, `86×21` canvas + caret, command bar, `--gui`/`--cli`/`--hold-ms`) |
| `amigaftp60` | **Drive port** (`AmigaWork/AmigaFTP60`, MIT) | `98 KiB` | `AmigaFTP60 1.1`: C++17 (dynamic `libstdc++.so.6`); **native `768×512` dual-pane Workbench FTP GUI** (`SYS:`/`RAM:`/`GDRIVE:`/`DL:`, Local vs Remote panes, `Get`/`Put`/`PASV`/`BIN/ASC`, live log, `--gui`/`gui`/`ftp://`/`--hold-ms`) |
| `amijs` | **Drive port** (MuJS 1.3.12, ISC) | `161 KiB` | Lightweight JS CLI & `--js-engine mujs` backend (`COPYING` preserved in `apps/amigawork/amijs/`) |
| `amiwork` | **Drive port** (`AmigaWork/AmiWork`, MIT) | `1,491 KiB` | `AmiWork 1.1`: `github.c` & `archive_safe_name()` retained; `ca-fast.crt` + auto fallback, `malloc_trim(0)`, **native `680×400` Workbench Suite Hub GUI** (live `amiga_mem_query()` readout + 8 clickable app launchers, `--gui`/`--hold-ms`) |
| `amiruntime` | **Drive port** (`AmigaWork/AmiRuntime/url.c`, MIT) | *(library)* | Sources retained in `apps/amigawork/amiruntime/`; extended in `browser/amigaweb/aw_url.c` for Amiga volumes & extra schemes |
| `amigamarkdown` | **Clean-room companion** | `9 KiB` | `--to-html` Markdown converter matching `AmigaWork` suite scope |
| `amigajson` | **Clean-room companion** | `17 KiB` | `AmigaJSON 1.1`: `--validate`/`--stats`/`--pretty`/`--minify`/`--query` + **syntax-colored scrollable Workbench GUI** (`j`/`k`/arrows/`q`/`Esc`) |
| `amigapdf` | **Clean-room companion** | `17 KiB` | `AmigaPDF 1.1`: `--info`/`--text` + **Workbench GUI** (defaults to `sample.pdf`, scrollable text view, `'t'` text/raster toggle, `j`/`k`/arrows/`q`/`Esc`) |

---

## 6. Kickstart `datatypes.library` v47.3 (`58` Types)

- Web DataTypes (`40..52`): `HTML`, `CSS`, `JavaScript`, `JSON`, `XML`/RSS/Atom, `SVG`/`SVGZ`, `WOFF`, `WOFF2`, `Ogg`, `WebM`, `Brotli`, `WASM`, `MHTML`.
- Document/Data DataTypes (`53..57`): `markdown`, `office` (DOCX/XLSX/PPTX/RTF), `sqlite`, `csv`, `yaml`.
- 1.2/1.3 optimizations: 16.16 fixed-point x-stepping in `dt_scale_argb_fit()` and `dt_ycbcr_to_argb_fit()`, bounded `2 KiB` MIME/SVG scan in `dt_open_memory()`, bulk `dw_sb_write()` in `datatypes_web.c`, FLAC `sub_buf` sized to STREAMINFO `max_blocksize` (`32 KiB` vs `512 KiB`), and MP2/MP3 `pcm` pre-scanned & exact-sized (vs fixed `2,304,000 B`).

---

## 7. CLI Usage

```text
AmigaWeb [--url <url>] [--insecure] [--full-ca] [--http2] [--low-mem|--high-mem]
         [--no-cache] [--js-engine qjs|mujs|off] [--mem-stats] [--perf-stats]
         [--no-spawn] [--open-devtools] [--devtools-network] [--devtools-memory]
         [--download <url>] [--dump-dom] [--ready-marker <str>]
         [--hold-ms <ms>] [--version]
AmigaWeb --url about:plugins
AmigaWeb --url about:memory --low-mem --mem-stats --perf-stats
AmigaWeb --js-engine mujs --url http://example.com/
AmigaWeb --url https://www.google.com/
AmigaWeb --url https://aminet.net/
AmigaWeb --url RAD:.aw_cache
AmigaWeb --url SYS:Samples/Web/sample.sqlite
AmigaWebIRC [--no-tls] [irc://host[:port]/#channel]
AmiTelnet [--gui | --cli] [--hold-ms <ms>] [-p <port>] <host> | telnet://host[:port]
AmigaFTP60 [--gui | gui | ftp://host[:port]/path | <cmds...>] [--hold-ms <ms>]
AmiJS -e "print(21*2)"
AmiWork [--gui [--hold-ms <ms>] | <subcommand>]
AmigaMarkdown --to-html <file.md>
AmigaJSON --validate <file.json>
AmigaPDF --info <file.pdf>
DTInfo SYS:Samples/Web/sample.sqlite
DownloadsPrefs [SHOW | SET <dir> [MOVE] | RESET]
Downloads
curl https://example.com/
brotli -d < file.br
qjs -e "console.log(6*7)"
wasm3 SYS:Samples/Web/sample.wasm --func add 20 22
lua -e "print(2^10)"
```

---

## 8. Downloads Relocation & NDK Integration

- Default folder: `SYS:Downloads` (POSIX `/sys/Downloads`).
- `DownloadsPrefs` persists `wb_downloads_prefs_t` to `ENV:Sys/downloads.prefs` and `ENVARC:Sys/downloads.prefs` using IFF `FORM PREF / DNLD`.
- Moving via `DownloadsPrefs SET RAM:MyDownloads MOVE` creates the target directory, moves existing user files (preserving `README.txt`), updates the desktop `Downloads` icon target, and updates `amiga_downloads_get_dir()` immediately for `AmigaWeb` and NDK apps.
- See `SYS:NDK/Docs/WebBrowser.guide` and `SYS:NDK/Examples/AmigaOS68k/10_wb_surface_demo.c` for a minimal POSIX-hybrid example using `amiga_wb_win_open/blit/poll_event/close`, `amiga_mem_query`, `amiga_dt_decode_text`, and `amiga_downloads_get_dir`.

---

## 9. Wave 4 Network Pipelining, Default Homepage & Companion Updates

- **Default Homepage:** `AmigaWeb 1.5` defaults to **`https://www.google.com/`** on startup (verified live HTTP `200`, `HTTP/1.1`, TLS `1.3`).
- **TCP/IP Stack Pipelining (`m68k_kernel/net/tcpip_stack.c`):** Raised `SOCK_RX_CAP=131072` (128 KiB), `TCP_TX_CAP=65536` (64 KiB), and `TCP_OOO_SLOTS=32` with expanded DNS TTL caching for smoother TLS/HTTP throughput across modern sites.
- **Expanded Fast CA Bundle:** Curated **`ca-fast.crt`** expanded to **30 root CAs** (auto-upgrading to full `ca-certificates.crt` on `CURLE_PEER_FAILED_VERIFICATION`).
- **`AmiJS` Workbench GUI Mode:** Running `AmiJS --gui` opens a native Workbench JavaScript REPL/output window alongside its CLI mode.
- **`AmigaPDF 2.0` & `AmI x64 Help 1.0`:** Replaced `AmigaPDF 1.1` with the full `toolbar.library`-powered **`AmigaPDF 2.0`** (FlateDecode, outlines, thumbnails, 2-up spread, zoom/rotation, Light/Sepia/Night themes, search, bookmarks, print) and added **`AmI x64 Help 1.0`** to browse and search all 10 PDF manuals in `SYS:Documentation/PDF/`.

---

## 10. Future Web Browser Roadmap

Planned engineering milestones for future releases beyond **AmI x64 v0.7**:

1. **Full CSS Grid & Flexbox Layout Engine:** Multi-axis grid tracks, intrinsic sizing, `gap`, `align-items`, and `justify-content` beyond current block/inline/table/basic-flex layout.
2. **ES6+ JavaScript DOM & Async Runtime:** Deeper DOM mutation observers, `fetch()` streaming, Promises/async-await microtask scheduling, and ES module graph loading in QuickJS-NG.
3. **WebAssembly Acceleration:** Upgraded MC68060 JIT/AOT lowering beyond the portable Wasm3 interpreter.
4. **HTTP/3 (QUIC) & TLS Session Resumption:** UDP-based 0-RTT/1-RTT QUIC transport and persistent TLS session tickets.
5. **WebSockets & Server-Sent Events (SSE):** Full duplex event loops exposed cleanly to QuickJS DOM scripts.
6. **Canvas 2D & WebGL:** Hardware-accelerated 2D/3D backing surfaces mapped to the new GPU `.kmod` / `PV_FB_GPU_*` pipeline.
7. **Service Workers & IndexedDB:** Offline caching and structured client-side storage on PFS3 / `RAD:`.
8. **Modern Media Codecs:** AV1 / VP9 / AAC / Opus software/accelerated playback integrated into `datatypes.library` and `<video>`/`<audio>` tags.

