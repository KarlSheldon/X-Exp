# Manual 06: Internet, Web, AmigaWork, AmigaPDF 2.0 & AmI x64 Help Guide

> **AmI x64 v0.7 Documentation Suite** | **Manual 06 of 10** | **Apps:** `AmigaWeb 2.0`, `AminetSearch 1.0`, `AmiWork`, `AmigaFTP60`, `AmiTelnet`, `AmigaWebIRC`, `AmiJS`, `AmigaMarkdown`, `AmigaJSON`, `AmigaPDF 2.0`, `AmI x64 Help 1.0`, `GDRIVE:`

## 1. `AmigaWeb 2.0` — Modern Tabbed Web Browser

`AmigaWeb 2.0` (`/usr/bin/amigaweb`) is a native MC68060 Chromium-style tabbed browser powered by 13 real upstream C libraries (`mbedTLS 3.6.2`, `Brotli 1.1.0`, `nghttp2 1.64.0`, `libcurl 8.11.1`, `Lexbor 2.4.0`, `libpng`, `libjpeg-turbo`, `libwebp`, `FreeType 2`, `QuickJS-NG 0.8.0`, `Wasm3 0.5.0`, `Lua 5.4.7`, `NanoSVG`).

- **Default Homepage:** **`https://www.google.com/`** (HTTP/1.1 keep-alive default + TLS 1.3 strict verification; `--http2` opt-in).
- **CSS2.1/3 & Layout Engine:** `@media` (`prefers-color-scheme: light`, `min-width`, `max-width`, `print`), `@supports`/`@layer`, CSS custom properties (`var(--name, fallback)`) scoped strictly to standalone `:root`/`html`/`body` selectors, hash-bucketed specificity cascade (rejects `>2`-class and multi-`[attr]` selectors to avoid over-matching), true inline formatting context (IFC), Flexbox, CSS Grid (`repeat()` + `gap`), float/clear, `margin: auto` centering, 2-pass `<table>` layout, and O(1) Lexbor DOM construction.
- **Fast Rendering & Decoders:** Lazy on-demand 8-face FreeType loading + 256 KiB glyph cache, zero-syscall inline ASCII helpers (`aw_fast_ascii.h`, 22.4× faster DOM walk on Aminet), and in-memory GIF/BMP/ICO/`data:image/` (incl. inline SVG) decoders.
- **Modern Chrome:** 6 dropdown menus (`File`, `Edit`, `View`, `Favourites`, `Tools`, `Help`), 8-tab strip, 12-icon vector toolbar (`Back`, `Forward`, `Reload`, `Home`, `Omnibox`, `Search Pill`, `Star`, `Favourites`, `Save`, `Print`, `Downloads`, `DevTools`).
- **Network Pipelining:** `SOCK_RX_CAP=131072` (128 KiB), `TCP_TX_CAP=65536` (64 KiB), `TCP_OOO_SLOTS=32`, DNS TTL cache, **30 curated root CAs** in `ca-fast.crt` (auto-fallback to full bundle), `aw_net_fetch_sub()` warm keep-alive reuse, and cross-origin-only `CURLM` prefetch.
- **Dynamic Memory Profiles:** Auto-selects `LOW` / `STD` / `HIGH` from `amiga_mem_query()` (`--low-mem` / `--high-mem`). Includes `RAD:` binary cache (`AWC1`) and `[Trim]` button in DevTools Memory tab.
- **Built-in Schemes:** `https://`, `http://`, `ftp://`, `file://`, `SYS:`, `RAM:`, `RAD:`, `GDRIVE:`, `github://`, `irc://`, `telnet://`, plus `about:memory`, `about:plugins`, `about:apps`.
- **Keyboard Shortcuts:** `Ctrl+T` new tab, `Ctrl+W` close tab, `Ctrl+L` address bar, `Ctrl+D` favourite, `Ctrl+J` downloads, `Ctrl+S` save page, `Ctrl+P` print, `Ctrl+R` reload, `+`/`-`/`0` zoom, `Ctrl+Q` quit.
- **Scripting:** Full QuickJS-NG ES2023 + `fetch()` + Wasm3 + WebSocket + Lua 5.4 on local files and `10.0.2.2`/`127.0.0.1`/`localhost`; MIME allowlist skips non-JS `<script type="...">` tags and public remote scripts for fast page loads.

### Future Web Browser Roadmap

1. Expanded CSS Grid auto-placement & subgrid, `position: sticky/fixed`, `transform`
2. Full ES6+ JS DOM, async/await microtasks, ES module graphs on public remote sites
3. WebAssembly acceleration beyond portable Wasm3 interpreter
4. HTTP/3 (QUIC) & TLS session ticket resumption
5. Full duplex WebSockets & Server-Sent Events (SSE)
6. Canvas 2D & WebGL mapped to `PV_FB_GPU_*` acceleration
7. Service Workers & IndexedDB offline storage
8. Modern media codecs (AV1 / VP9 / AAC / Opus)

## 2. `AminetSearch 1.0` — GUI Package Browser

`/usr/bin/aminetsearch` uses `toolbar.library` window-attached menus and a 7-button icon strip (`Search`, `Name/All`, `Readme`, `Download`, `Unpack`, `->IDE`, `Clear`) across all 17 Aminet sections. Downloads unpack into `<Downloads>/Aminet/<pkg>` and export straight to `AmI x64 Dev` via ARexx (`AIXDEV`).

## 3. `AmigaWork` Productivity & Communications Suite

| Application | Binary | Features & ARexx Port |
|---|---|---|
| **AmiWork Hub** | `/usr/bin/amiwork` | Suite launcher GUI, live memory telemetry, GitHub helpers (`AMIWORK.1`) |
| **AmigaFTP60** | `/usr/bin/amigaftp60` | Dual-pane `768x512` GUI FTP client (`SYS:`/`RAM:`/`GDRIVE:`/`DL:`, PASV, BIN/ASC, `AMIGAFTP.1`) |
| **AmiTelnet** | `/usr/bin/amitelnet` | Native `720x480` GUI + CLI Telnet terminal (`AMITELNET.1`) |
| **AmigaWebIRC** | `/usr/bin/amigawebirc` | TLS-capable IRC client GUI (`AMIGAWEBIRC.1`) |
| **AmiJS** | `/usr/bin/amijs` | MuJS 1.3.12 JavaScript CLI + Workbench GUI mode (`AmiJS --gui`) |
| **AmigaMarkdown** | `/usr/bin/amigamarkdown` | Markdown viewer & `--to-html` converter (`AMIGAMD.1`) |
| **AmigaJSON** | `/usr/bin/amigajson` | Syntax-colored JSON viewer & CLI validator/formatter (`AMIGAJSON.1`) |

## 4. `AmigaPDF 2.0` — Modern GUI & CLI PDF Viewer

`/usr/bin/amigapdf` is a complete **modern PDF 1.4 viewer** built with **`toolbar.library` v47.1** window-attached menus, a docked 12-icon toolbar, and zlib `/FlateDecode` decompression:

- **Window-Attached Menus:** `File` (`Open`, `Recent`, `Export Text`, `Print`, `Properties`, `Quit`), `Edit` (`Find`, `Find Next/Prev`, `Copy Page Text`, `Toggle Bookmark`), `View` (`Zoom In/Out/100%/FitW/FitP`, `1-Up/2-Up Spread`, `Rotate 90 CW/CCW`, `Light/Sepia/Night`, `Sidebar`, `Page/Text/Raster`), `Navigate` (`First/Prev/Next/Last/Go to Page/Back/Forward`), `Help` (`AmI x64 Help`, `Shortcuts`, `About`).
- **Top Icon Toolbar:** `Open`, `Prev`, `Next`, `Zoom-`, `Zoom+`, `FitW`, `Rot90`, `2-Up`, `Side`, `Find`, `Night`, `Print`.
- **4-Tab Collapsible Sidebar:** **Outline/TOC**, **Page Thumbnails**, **User Bookmarks** (`ENVARC:Sys/AmigaPDF.bmk`), and **Search Hits**.
- **Reading Comfort:** Internal clickable `/Link` annotations with history stack, Light/Sepia/Night modes, automatic raster fallback for scanned PDFs, built-in File Picker, and Print Preview Requester (`amiga_wb_print_window()`).
- **CLI Mode:** `--version`, `--info`, `--text`, `--page <n>`, `--toc`, `--search <query>`, `--export-txt <out>`, `--find <query>`, `--zoom <pct>`, `--two-up`, `--night`, `--rotate <deg>`, `--sidebar <tab>`, `--gui`, `--hold-ms <ms>`.
- **ARexx Port (`AMIGAPDF.1`):** `OPEN`, `INFO`, `FILE`, `PAGES`, `PAGE`, `NEXT`, `PREV`, `FIRST`, `LAST`, `BACK`, `FORWARD`, `TOC`, `FIND`, `SEARCH`, `ZOOM`, `ROTATE`, `TWOPAGE`, `NIGHT`, `SIDEBAR`, `BOOKMARK`, `MODE`, `COPY`, `PRINT`, `SCROLL`, `VERSION`, `QUIT`, `HELP`.

## 5. `AmI x64 Help 1.0` — PDF Documentation Center & Cross-Manual Search

`/usr/bin/aixhelp` (`SYS:Tools/AiXHelp`, `Help` menu on Workbench bar) is the unified help browser indexing all **10 PDF manuals** in `SYS:Documentation/PDF/`:

- **3-Tab Sidebar:** **Manuals Shelf** (grouped by category with page counts), **Outline** (active PDF bookmarks), and **Search Hits** (ranked cross-manual hits jumping straight to PDF + page with yellow highlights).
- **CLI & ARexx (`AIXHELP.1`):** `AiXHelp --list`, `AiXHelp --cli-search <query>`, `AiXHelp --manual <slug> --page <n>`, `AiXHelp --search <query>`. ARexx verbs: `LIST`, `OPEN`, `PAGE`, `SEARCH`, `FIND`, `PRINT`, `QUIT`.
- **One-Click Handoff:** Click **AmigaPDF** on the toolbar to open the active manual at the exact page in `AmigaPDF 2.0`.

## 6. Google Drive System Disk Connector (`GDRIVE:`)

Mount Google Drive as a native volume (`GDRIVE:`, `GD0:`, `/mnt/gdrive`, `FS_TYPE_GDRIVE=17`) using `/usr/sbin/gdrived`, `SYS:Prefs/GDrive` (`GDrivePrefs`), and `MountGDrive`. Configuration persists in `ENVARC:GDrive/config.ini`.
