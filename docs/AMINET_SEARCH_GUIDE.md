# AminetSearch 1.0 — GUI Package Browser & IDE Exporter

> **Branding & Compatibility:** Displayed as **AmI x64 v0.7** (desktop), **AmI x64 Rom v.07** (ROM/kernel), and **AmI x64 Shell** (CLI/Shell). Compatible with Workbench 3.1/3.2, Kickstart 3.1/3.2, and AmigaDOS; all system components and queried version numbers report as Workbench/Kickstart 3.1/3.2 for compatibility.

`AminetSearch` (`/usr/bin/aminetsearch`, `SYS:Tools/AminetSearch`) is a native MC68060 package browser built on the AmI x64 `toolbar.library` v47.1 icon strip and window-attached menu library (`amiga_wb_win_chrome()`).

## Window Layout & Controls

- **Window-Attached Menus:** `Project` (`Refresh Index`, `Download & Unpack`, `Export to IDE`, `Quit`), `Search` (`Name Search`, `All-Fields Search`, `Clear Filter`), `Section` (`All`, `dev`, `util`, `comm`, `gfx`, `game`, `text`), `IDE` (`Export & Compile in AmI x64 Dev`), `Help` (`About AminetSearch`).
- **Top Icon Toolbar:** `Search`, `Name/All`, `Readme`, `Download`, `Unpack`, `->IDE`, `Clear`.
- **Section Filter Pills (17):** `All`, `biz`, `comm`, `demo`, `dev`, `disk`, `docs`, `driver`, `game`, `gfx`, `hard`, `misc`, `mods`, `mus`, `pix`, `text`, `util`.
- **Search Modes:** Toggle **Name Only** or **All Fields** (searches package name, directory, short description, uploader, author, and `.readme` text). Uses live HTTPS lookup against `https://aminet.net/` via `libcurl` + `ca-fast.crt` backed by an instant built-in curated catalog.
- **Readme Preview Pane:** Displays `Short:`, `Uploader:`, `Author:`, `Type:`, architecture, and notes. Click **Readme** to fetch the live `.readme` file.
- **Downloads Integration:** Automatically reads the user's configured Downloads folder via `amiga_downloads_get_dir()` and downloads/unpacks packages into `<Downloads>/Aminet/<pkg>` (default `/sys/Downloads/Aminet/<pkg>`).

## Exporting Source Packages to `AmI x64 Dev` (ARexx Pipeline)

1. Select a `[SRC]` package (for example `HelloWB_src.lha`, `SASC_GadgetDemo.lha`, or `VBCC_MathBench.lha`).
2. Click **`->IDE`** (or choose `IDE -> Export & Compile in AmI x64 Dev`).
3. `AminetSearch` unpacks the source into `<Downloads>/Aminet/<pkg_name>`, then sends `IMPORT "<unpacked_dir>" "<out_dir>"` and `COMPILE` over ARexx to port `AIXDEV` (falling back to `/usr/bin/amigaconv` when `AmI x64 Dev` is not running).

## CLI Options

```text
AminetSearch [--query <text>] [--section <sec>] [--mode name|all]
             [--dest <dir>] [--export-demo] [--hold-ms <ms>]
```

Example:
```text
AminetSearch --query HelloWB --section dev --mode all --export-demo --hold-ms 2500
```

## ARexx Port (`AMINETSEARCH`)

| Command | Action |
|---|---|
| `SEARCH <query>` | Filter packages using `<query>` |
| `SECTION <sec>` | Switch active Aminet section filter |
| `SELECT <index>` | Highlight result row `<index>` |
| `README` | Fetch/refresh `.readme` preview for selected row |
| `EXPORT_IDE` | Download, unpack, export to `AIXDEV`, and trigger compile |
| `QUIT` | Close `AminetSearch` cleanly |
