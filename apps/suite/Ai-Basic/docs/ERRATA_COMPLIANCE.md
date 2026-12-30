# ABasiC Errata Rev-A (9/4/1985) Compliance Matrix

Source: `ABasiC_Errata_Rev-A_9-4-1985.pdf` (Commodore-Amiga, Inc.)

| Page | Errata Requirement | Implementation Status |
|---|---|---|
| R-34 | `SWAP` works on array elements, not whole arrays | Enforced in `src/exec.c` (`ERR_ILLEGAL_FUNC` on `arr%()`) |
| R-48 | `PRINT USING` trailing minus `"##.##-"` | Implemented in `ab_format_using()` (`src/eval.c`) |
| R-55 | `POS` returns current column after `;` print | Implemented (`st->col + 1` / `gfx->text_cx + 1`) |
| R-84 | `TAN(x)` defined as `SIN(x) / COS(x)` | Implemented in `src/eval.c` |
| R-85 | `PI` is double precision; `(ATN(.5774))*(180/PI)` | Implemented (`ABASIC_PI` double precision; IEEE 754 yields `30.0021369781408`, manual printed `30.0021386840363` from 1985 transcendental rounding) |
| R-87 | `CHR$`/`SPACE$` string concatenation with `+` | Implemented in `eval_add()` (`src/eval.c`) |
| R-96 | `ANIMATE` noted as not currently implemented | Clean informational message printed (`src/exec.c`) |
| R-100 | `BOX` uses current pixel cursor when first corner omitted | Implemented in `exec_graphics_stmt()` (`src/exec.c`) |
| R-104 | `DRAWMODE 1` replaces 0-bits with `PENB` at drawing point | Implemented in `gfx_plot_pat()` (`src/gfx_draw.c`) |
| R-105 | `FONT` clears active screen or window | Implemented in `gfx_set_font()` (`src/gfx_draw.c`) |
| R-121 | `SSHAPE` array sizing & layout | Implemented in `gfx_sshape()` / `gfx_gshape()` (`src/gfx_draw.c`) |
| R-133 | `SOUND` used as function `X% = SOUND(mask, ovr, cyc, vol, period)` | Implemented in `eval_builtin()` (`src/eval.c`) |
| R-134 | `TRANSLATE$("string")` parenthesized syntax | Implemented in `eval_builtin()` (`src/eval.c`) |
| R-140/141 | Quoted filenames for `BLOAD` / `BSAVE`; 12-byte header | Implemented in `ab_file_bload()` / `ab_file_bsave()` (`src/fileio.c`) |
| R-142 | `CHDIR "path"` changes active directory; `DIR`/`SHELL` stay on root/orig | Implemented in `ab_file_chdir()` / `ab_file_dir()` (`src/fileio.c`) |
| R-148 | `VARPTR(S$)` layout: 2-byte length at +0, data pointer at +2 | Packed `AbStrHdr` at offset 0 of `AbString` (`src/abasic.h`) |
| R-167 | `RGET#` / `RPUT#` for random-access files | Implemented in `src/fileio.c` & `src/exec.c` |
| R-175 | `.bas` auto-appended on `SAVE`/`LOAD`/`RUN`, required explicitly on `RENAME` | Implemented via `auto_ext` flag in `src/program.c` & `src/fileio.c` |
| App. D | Narrator phoneme table & punctuation | Built-in rule fallback in `ab_translate_english()` (`src/eval.c`) |
