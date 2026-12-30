# HiSoft BASIC Professional Extensions

AmigaBasic 1.0 incorporates key structured language features documented alongside **HiSoft BASIC Professional** while retaining Microsoft AmigaBASIC (1985) compatibility:

- **Include directives**: `REM $INCLUDE: "path"` (nested include depth up to 8).
- **Constants**: `CONST Name = Expression`.
- **Array bounds**: `DIM arr(lb TO ub) AS TYPE`, `OPTION BASE 0|1`, `LBOUND(arr)`, `UBOUND(arr)`.
- **Structured loops & branching**: `DO`/`LOOP` (`WHILE`/`UNTIL` top or bottom), `SELECT CASE` with ranges and `IS` comparisons, `EXIT SUB`/`FUNCTION`/`FOR`/`DO`.
- **32-bit integers & strings**: `&` (`LONG`, 4-byte `MKL$`/`CVL`), `UCASE$`, `LCASE$`, `LTRIM$`, `RTRIM$`, `COMMAND$`.
- **68060 FPU compatibility**: All transcendental math uses `math68060.c` IEEE 754 polynomial/Newton implementations using only basic hardware FPU instructions (`+`, `-`, `*`, `/`, compare), avoiding 68881 unimplemented opcode traps on real 68060 accelerators and emulators.
- **Native Amiga screens**: Direct CyberGraphX v40+ RTG (`WritePixelArray`) and AGA (`LoadRGB32`/`WriteChunkyPixels`) support with batched screen presentation (`gfx_mark_dirty`).

## Current Limits
- `LIBRARY` opens/closes Amiga shared libraries cleanly, while arbitrary dynamic stub calls are not executed.
- Audio (`BEEP`/`SOUND`/`WAVE`) uses `ahi.device` v4+ (16-bit 22,050 Hz mono PCM) and speech (`SAY`/`TRANSLATE$`) uses `narrator.device` and `translator.library`; all gracefully return without hanging when those devices/libraries are not installed (such as headless `vamos`).
