# AmigaBasic 1.0 Language & CLI Reference

## Data Types
| Suffix | Type | Size | Default Range |
|--------|------|------|---------------|
| `%` | Integer (`INTEGER`) | 16-bit signed | `-32768..32767` |
| `&` | Long (`LONG`) | 32-bit signed | `-2147483648..2147483647` |
| `!` | Single (`SINGLE`, default) | 32-bit IEEE | ~7 digits |
| `#` | Double (`DOUBLE`) | 64-bit IEEE | ~15-17 digits |
| `$` | String (`STRING`) | Dynamic | up to 32767 chars |

Change implicit variable letter defaults with `DEFINT`, `DEFLNG`, `DEFSNG`, `DEFDBL`, `DEFSTR`.

## Structured Control Flow
- `SUB name(params...) ... END SUB` and `FUNCTION name(params...) ... END FUNCTION`
- Call with `CALL name(args)` or bare `name args`; arguments are passed by reference when given an lvalue.
- `SHARED varlist` inside `SUB`/`FUNCTION` accesses globals; `CONST name = expr` declares constants.
- Block `IF cond THEN ... ELSEIF cond THEN ... ELSE ... END IF`
- `SELECT CASE expr` / `CASE v1, v2 TO v3, IS >= n` / `CASE ELSE` / `END SELECT`
- `DO [WHILE|UNTIL cond] ... LOOP [WHILE|UNTIL cond]`, `WHILE ... WEND`, `FOR ... NEXT`
- `EXIT SUB`, `EXIT FUNCTION`, `EXIT FOR`, `EXIT DO`
- Optional line numbers or alphanumeric labels (`Start:`).

## Files & Big-Endian Binary Conversion
- Both `OPEN "file" FOR INPUT|OUTPUT|APPEND|RANDOM AS #n [LEN = r]` and `OPEN "mode", #n, "file" [, r]` are supported.
- Random records: `FIELD #n, len AS v$`, `LSET`, `RSET`, `GET #n, rec`, `PUT #n, rec`.
- Big-endian Motorola 68k encoding: `MKI$`/`CVI` (2 bytes), `MKL$`/`CVL` (4 bytes), `MKS$`/`CVS` (4 bytes), `MKD$`/`CVD` (8 bytes).
- File management: `FILES`, `CHDIR`, `KILL`, `NAME old$ AS new$`.

## Graphics, Windows & BOBs (RTG / AGA)
- `SCREEN id, width, height, depth, mode` (prefers CyberGraphX RTG under `AUTO`, falls back to AGA).
- `WINDOW id, title$, (x1,y1)-(x2,y2), flags, screen_id`
- `PALETTE reg, r, g, b` (0.0–1.0 RGB floats)
- `COLOR fg, bg`, `CLS`, `LOCATE row, col`
- `PSET`, `PRESET`, `POINT(x,y)`, `LINE (x1,y1)-(x2,y2), c [, B|BF]`
- `CIRCLE (x,y), r, c [, start, end, aspect]`, `PAINT (x,y), fill [, border]`
- `AREA (x,y)`, `AREAFILL [mode]`, `PATTERN`, `SCROLL`
- `GET (x1,y1)-(x2,y2), arr%`, `PUT (x,y), arr% [, PSET|PRESET|AND|OR|XOR]`
- `OBJECT.SHAPE`, `OBJECT.X/Y/VX/VY/AX/AY`, `OBJECT.ON/OFF`, `OBJECT.START/STOP`, `OBJECT.CLOSE`, `OBJECT.HIT(id)`

## Audio & Speech (AHI / Narrator)
- `BEEP` — 880 Hz chime (~120 ms) redirected to `ahi.device` v4+ (unit 0).
- `WAVE voice, SIN` / `WAVE voice, array%` — Set voice `0..3` waveform table (up to 256 samples, `-128..127`).
- `SOUND freq, dur [, vol [, voice]]` — Synthesize 16-bit 22,050 Hz PCM (`dur` in `18.2` ticks/sec, `vol` `0..255`, `voice` `0..3`) and play via `ahi.device`.
- `SOUND WAIT` / `SOUND RESUME` — Queue and mix up to 16 notes simultaneously into one PCM buffer sent to AHI.
- `TRANSLATE$(text$)` — Convert English to phonemes via `translator.library` (with built-in fallback rules when unavailable).
- `SAY phonemes$ [, mode%]` — Speak phonemes through `narrator.device` with optional 9-element mode array `(pitch, mode, rate, sex, sampfreq, volume, channel, async, mouths)`.

## CLI Options
- `AmigaBasic` — Launch native RTG/AGA IDE
- `AmigaBasic [opts] prog[.bas] [args...]` — Execute directly (`COMMAND$` receives joined args)
- `--rtg` / `--aga` / `--auto` — Display backend preference
- `--width W --height H --depth D` — Requested screen geometry
- `--check file` — Syntax check only
- `--dump file.ppm` — Save final framebuffer to P6 PPM
- `--repl` — Interactive CLI mode
- `--version` / `--help` / `?` — Info & help
