# Ai-Basic (Amiga 68060 ABasiC IDE & Interpreter)

Clean-room **MetaComCo Amiga ABasiC** (1985 + Rev-A Errata 9/4/1985) **IDE and Interpreter** targeting **AmigaOS 3.1+ on Motorola 68060 + hardware FPU**, cross-compiled with GCC (`m68k-amigaos-gcc -m68060 -m68881 -O2 -noixemul`), supporting both **RTG (CyberGraphX v40+ / Picasso96)** and **AGA** screens.

## Features

- **Unified Binary**:
  - `ABasiC` (no arguments, or double-click from Workbench) opens the native **Amiga ABasiC IDE** on an RTG or AGA screen.
  - `ABasiC <program[.bas]>` executes the program directly from the AmigaDOS CLI (text programs stream directly to CLI stdout/stdin; graphics/screen/window commands automatically open an RTG or AGA display).
- **MetaComCo ABasiC Compatibility + Rev-A Errata (9/4/1985)**:
  - Full expression evaluator with double-precision `PI`, `&H`/`&O`/`&B` literals, `MOD`, `\`, `**`/`^`, `EQV`, `IMP`, `DEF FN`, typed variables (`%`, `!`, `#`, `$`), multi-dimensional arrays, `OPTION BASE`, `SWAP`.
  - Complete graphics command set (`SCREEN`, `WINDOW`, `PENA`, `PENB`, `PENO`, `RGB`, `DRAWMODE`, `OUTLINE`, `FONT`, `LINEPAT`, `PATTERN`, `LOCATE`, `DRAW`, `MAT DRAW`, `BOX`, `CIRCLE`, `AREA`, `MAT AREA`, `PAINT`, `SSHAPE`, `GSHAPE`, `PIXEL`, `ASK CURSOR/MOUSE/RGB/WINDOW`).
  - Sequential & random-access file I/O (`OPEN`, `APPEND`, `CLOSE`, `CMD`, `PRINT#`, `WRITE#`, `INPUT#`, `LINE INPUT#`, `GET#`, `FIELD`, `LSET`, `RSET`, `RGET#`, `RPUT#`, `BSAVE`/`BLOAD`, `CHDIR`, `DIR`, `SCRATCH`, `RENAME`, big-endian `MKI$`/`MKS$`/`MKD$`/`CVI`/`CVS`/`CVD`).
  - Sound, speech, memory & system integration (`WAVE`, `VOLUME`, `PERIOD`, `SOUND(...)`, `AUDIO`, `INPLAY`, `TRANSLATE$(...)`, `NARRATE`, `PEEK`/`PEEK_W`/`PEEK_L`, `POKE`/`POKE_W`/`POKE_L`, `VARPTR`, `EXECBASE`, `LIBCALL`, `SHELL`, `SLEEP`, `SYSTEM`).
  - Interactive debugging (`TRON`/`TROFF`, `TRACE`/`UNTRACE`, `BREAK`/`UNBREAK`, `FOLLOW`/`UNFOLLOW`, `STOP`/`CONT`, `ON ERROR GOTO/GOSUB`, `RESUME`, `HELP`, `ERR`/`ERL`/`ERR$`).
- **Native Amiga RTG & AGA Display**:
  - **RTG**: Phase5 `cybergraphics.library` v40+ (`BestCModeIDTagList`, `GetCyberIDAttr`, `WritePixelArray` `RECTFMT_ARGB`) with 32/24/16-bit mode probing and automatic 2× integer scaling for low-res 320×200 BASIC screens.
  - **AGA**: Native chipset `LORES_KEY` (320×256/200), `HIRES_KEY` (640×256), and `HIRESLACE_KEY` (640×512), 24-bit palette via `LoadRGB32`, and chunky presentation via `WriteChunkyPixels`.
  - **AUTO** (default): prefers RTG when `cybergraphics.library` v40+ is available, otherwise falls back cleanly to AGA.
- **Self-Contained IDE**:
  - No MUI/ReAction dependencies. Features clickable toolbar (including `GitHub`), line-numbered syntax-highlighted code editor, breakpoint bullets, immediate/console pane, Open/Save As file browser, Find, Renumber, Variable Watch (`F6`), Graphics Output toggle (`F10`), Quick Reference (`F1`), and 3 themes (Classic ABasiC Blue, Workbench 3.1 Grey, Modern Dark).
- **Built-in GitHub Support (IDE)**:
  - Native REST API v3 client using **AmiSSL v5/v4 + `bsdsocket.library` v4+** on AmigaOS 3.1+ (lazy-opened so offline/emulator launches never fail) and `curl` on Linux host. Browse & pull programs (`Ctrl+G`, auto-numbering unnumbered lines), push/commit line-numbered programs (`Ctrl+P`), and configure repo/branch/path/PAT (`Ctrl+K`, reads `GITHUB_TOKEN`/`GH_TOKEN` or `ENVARC:ABasiC_github.cfg` / `S:ABasiC_github.cfg`).
- **Interactive Online Help (IDE & CLI)**:
  - Two-pane searchable, categorized reference browser (`F1` or Amiga `Help` key jumps directly to the keyword under cursor; `Help -> Help Index` lists all topics) covering every MetaComCo ABasiC command, function, operator, Rev-A errata note, and syntax rule — press `Enter` to copy the entry to the console. Bare `HELP` preserves MetaComCo error-line listing, while `HELP <topic | category | ALL>` prints full documentation.

## Building

```sh
# Run host regression test suite
make host-test

# Build Amiga 68060 executable + Workbench icon (uses Docker amigadev/crosstools:m68k-amigaos if needed)
./build-amiga.sh
```

## CLI Usage

```text
ABasiC                           Launch native RTG/AGA IDE
ABasiC hello.bas                 Run program directly from CLI
ABasiC --aga graphics_demo.bas   Force AGA screen output
ABasiC --rtg mandelbrot.bas      Force CyberGraphX/RTG screen output
ABasiC --ide graphics_demo.bas   Open program inside the IDE
ABasiC --repl                    Start CLI interactive immediate mode
ABasiC --check myprog.bas        Syntax check without running
ABasiC --dump out.ppm demo.bas   Save final graphics framebuffer as PPM
ABasiC --version                 Show version and target info
ABasiC --help                    Show CLI help
```

## Workbench ToolTypes (`ABasiC.info`)

- `DISPLAY=AUTO|RTG|AGA`
- `WIDTH=640`
- `HEIGHT=480`
- `DEPTH=8`
- `AUTORUN=YES|NO`
- `STACK=262144`

## Documentation

- [Language Manual](docs/MANUAL.md)
- [IDE Guide](docs/IDE_GUIDE.md)
- [Errata Rev-A Compliance](docs/ERRATA_COMPLIANCE.md)
- [Build & Verification Report](docs/VERIFICATION.txt)
- [AmigaGuide Manual](docs/ABasiC.guide)

## License

MIT License — see [LICENSE](LICENSE).
