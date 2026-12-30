# AmigaBasic Native IDE Guide

Launch the IDE by running `AmigaBasic` with no arguments from CLI, or by double-clicking `AmigaBasic.info` on Workbench.

## Layout
- **Toolbar**: `New`, `Open`, `Save`, `Run`, `Step`, `Stop`, `Find`, `Vars`, `Out`, `GitHub`, `Help`.
- **List Window (top)**: Line-number-free program editor with syntax highlighting (keywords, strings, numbers, comments, labels), red breakpoint gutter, error line highlighting, and Enter auto-indent.
- **Output / Immediate (`Ok`) Window (bottom)**: Program stdout/error output plus an interactive immediate-mode prompt (`>`).
- **Status Bar**: Active display mode (`RTG`/`AGA`), cursor line/column, line count, and active pane (`EDITOR`/`IMMEDIATE`).

## GadTools Pull-Down Menus (Right Mouse Button)
- **Project**: New, Open..., Save, Save As..., Quit
- **Edit**: Cut Line, Copy Line, Paste, Clear Line
- **Search**: Find..., Find Next
- **Run**: Start (`F5`), Step (`F8`), Continue, Stop, Toggle Break, Check Syntax
- **Windows**: Variables (`F6`), Output (`F10`), Online Help (`F1`), Help Index, About
- **Display**: Cycle Theme, RTG/AGA Info
- **GitHub**: Configure... (`Ctrl+K`), Browse/Pull... (`Ctrl+G`), Push/Commit... (`Ctrl+P`), Test Conn, Status

## Keyboard Shortcuts
| Key | Action |
|-----|--------|
| `F1` / `Help` | Context-sensitive Online Help (jumps to keyword under cursor) |
| `F5` | Run program |
| `F6` | Variables Watch |
| `F8` | Step program |
| `F10` | Toggle Graphics Output Screen |
| `Tab` | Switch focus between List & Immediate panes |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` | New / Open / Save |
| `Ctrl+X` / `Ctrl+C` / `Ctrl+V` | Cut / Copy / Paste current line |
| `Ctrl+F` | Find text |
| `Ctrl+B` | Toggle breakpoint on current line |
| `Ctrl+G` | GitHub Browse & Pull |
| `Ctrl+P` | GitHub Push & Commit |
| `Ctrl+K` | GitHub Configure |
| `Ctrl+T` | Cycle theme (Classic AmigaBASIC Blue, WB 3.1 Grey, Modern Dark) |
| `Ctrl+Q` | Quit IDE |

## GitHub Integration
- Requires **`bsdsocket.library` v4+** and **AmiSSL v5/v4** (`amisslmaster.library` v5+) on AmigaOS 3.1+ for live HTTPS requests to `api.github.com` (opened lazily when a GitHub action runs; offline launches and `vamos` work cleanly).
- On the Linux host build, HTTPS uses `curl` via pipes.
- Reads Personal Access Token (optional for public reads, required for pushes/private repos) from `GITHUB_TOKEN` or `GH_TOKEN` if set, or from the masked Token field in `GitHub -> Configure...`.
- Settings persist to `ENVARC:AmigaBasic_github.cfg` (with `S:` / current directory fallback on Amiga) or `.AmigaBasic_github.cfg` (mode `0600`) on host. Never commit this file.
- In **Browse/Pull**, use `Up`/`Down` to navigate, `Enter` to open a directory or pull a file, `C` to open Configure, and `Esc` to close.
- In **Push/Commit**, use `Tab`/`Up`/`Down` to switch between remote path and commit message, `Enter` to commit & push (auto-probing existing file SHA if needed), and `Esc` to cancel.

## Online Help Browser
- Press `F1` or the physical Amiga `Help` key anywhere in the editor or Immediate pane to jump directly to help for the keyword under the cursor (or open `Windows -> Help Index` for all topics).
- Covers all commands, statements, functions, operators, data types, syntax rules, and IDE/GitHub shortcuts.
- Inside the browser: `Up`/`Down`/`PgUp`/`PgDn`/`Home`/`End` navigate topics, `Tab`/`Left`/`Right` (or clicking the category pill) switch categories, typing filters live, `Backspace`/`Del`/`Ctrl+U` edit/clear search, `Enter` sends the entry to the `Ok` pane and closes, and `Esc` closes.
- From Immediate mode or CLI: `HELP` prints usage, `HELP <topic>` prints a full entry, `HELP <category>` (`FLOW`, `VARS`, `MATH`, `STRING`, `IO`, `GFX`, `AUDIO`, `SYSTEM`, `SYNTAX`) lists category topics, and `HELP ALL` lists everything.
