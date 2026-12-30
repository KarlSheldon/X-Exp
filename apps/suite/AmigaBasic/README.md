# AmigaBasic — Amiga 68060 IDE & Interpreter (RTG/AGA)

Clean-room C99 implementation of **Microsoft AmigaBASIC (1985)** with **HiSoft BASIC Professional** structured extensions, targeting **AmigaOS 3.1+** on **MC68060 + hardware FPU** with native **RTG (`cybergraphics.library` v40+)** and **AGA** screen output.

## Highlights
- **Zero `ixemul` / MUI / ReAction dependencies**: pure `-noixemul` C99 using `graphics.library`, `intuition.library`, `gadtools.library`, `ahi.device` v4+, `narrator.device`, `translator.library`, and optional `cybergraphics.library` v40+, `bsdsocket.library` v4+, and **AmiSSL v5/v4**.
- **Built-in GitHub Client (IDE)**: Configure repo/branch/path/PAT (`Ctrl+K`), browse & pull `.bas` files (`Ctrl+G`), commit & push directly to GitHub (`Ctrl+P`), and test connection via the REST API v3 over AmiSSL + `bsdsocket.library` (lazy-opened so offline/emulator runs never fail). Uses `GITHUB_TOKEN`/`GH_TOKEN` or saved config (`ENVARC:AmigaBasic_github.cfg` / `S:AmigaBasic_github.cfg`).
- **Interactive Online Help (IDE & CLI)**: Searchable, categorized two-pane browser (`F1` or Amiga `Help` key jumps to the keyword under cursor; `Windows -> Help Index` opens all topics) covering all commands, statements, functions, operators, data types, and syntax — press `Enter` to send the topic to the `Ok` pane. Also available directly via `HELP [topic | category | ALL]`.
- **AHI Audio & Narrator Speech**: `BEEP`, `SOUND` (including `SOUND WAIT`/`SOUND RESUME` multi-voice mixing), and `WAVE` (`SIN` / custom waveform arrays) synthesize 16-bit 22,050 Hz PCM redirected to **`ahi.device` v4+**. `SAY` (with optional 9-element mode array) drives **`narrator.device`**, and `TRANSLATE$` uses **`translator.library`** with built-in phoneme fallback.
- **68060-safe IEEE 754 Double Math (`math68060.c`)**: `SIN`, `COS`, `TAN`, `ATN`, `EXP`, `LOG`, `LOG10`, `SQR`, `^` implemented strictly with basic hardware FPU operations (`+`, `-`, `*`, `/`, compare) — zero trapping 68881 transcendental instructions (`FSIN`, `FCOS`, `FATAN`, etc.).
- **Line-Number-Free Native IDE**: launched by running `AmigaBasic` with no arguments (or double-clicking `AmigaBasic.info` on Workbench). Features List Window + Immediate `Ok` Window, syntax highlighting, red breakpoint gutter, error highlight, auto-indent, GadTools pull-down menus, Variable Watch (`F6`), Quick Ref (`F1`), Output Screen toggle (`F10`), and 3 themes.
- **Direct CLI Execution**: `AmigaBasic examples/hello.bas arg1 arg2` executes directly and passes trailing args through `COMMAND$`.
- **Full AmigaBASIC & HiSoft Features**: 5 types (`%`, `&`, `!`, `#`, `$`), `DEFINT..DEFSTR`, `CONST`, `SUB`/`FUNCTION` (by-ref & `SHARED`), `SELECT CASE`, `DO`/`LOOP`, block `IF`/`ELSEIF`/`ELSE`/`END IF`, `DIM lb TO ub`, `LBOUND`/`UBOUND`, `REM $INCLUDE:`, sequential & random-access `FIELD`/`LSET`/`RSET`/`GET#`/`PUT#`, big-endian `CV*`/`MK*`, `SCREEN`, `WINDOW`, `PALETTE`, `LINE B/BF`, `CIRCLE`, `PAINT`, `AREA`/`AREAFILL`, `GET`/`PUT`, `OBJECT.*` BOBs, `TRANSLATE$`, `SAY`, `SOUND`, `WAVE`.

## Quick Usage
```text
AmigaBasic                                 ; Launch native RTG/AGA IDE
AmigaBasic examples/hello.bas world 68060  ; Run directly from CLI
AmigaBasic --aga examples/graphics_demo.bas
AmigaBasic --rtg examples/mandelbrot.bas
AmigaBasic --aga --dump out.ppm examples/mandelbrot.bas
AmigaBasic --check examples/structured_demo.bas
AmigaBasic --repl
```

## Build
- **Host build & test**: `make host host-test`
- **Amiga 68060 cross-compile**: `./build-amiga.sh` (uses `m68k-amigaos-gcc` or `amigadev/crosstools:m68k-amigaos` Docker image)

## Documentation
- [docs/MANUAL.md](docs/MANUAL.md) — Language & CLI reference
- [docs/HISOFT_EXTENSIONS.md](docs/HISOFT_EXTENSIONS.md) — HiSoft BASIC Professional compatibility notes
- [docs/IDE_GUIDE.md](docs/IDE_GUIDE.md) — IDE keyboard shortcuts, menus, and themes
- [docs/AmigaBasic.guide](docs/AmigaBasic.guide) — Native AmigaGuide help
- [docs/VERIFICATION.txt](docs/VERIFICATION.txt) — Build, static opcode/LVO, and emulator verification results

## License
MIT License — Copyright (c) 2026 Karl Sheldon.
