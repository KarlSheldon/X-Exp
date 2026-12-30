# ABasiC 1.0 Language Reference Manual

This implementation targets the **MetaComCo Amiga ABasiC** language specification (Commodore-Amiga, 1985) including the **Rev-A Errata (9/4/1985)**.

## Data Types & Literals

| Suffix | Type | Description |
|---|---|---|
| `%` | Integer | 32-bit signed integer (`-2147483648` to `2147483647`) |
| `!` | Single | IEEE 754 single-precision float (default untyped variable) |
| `#` | Double | IEEE 754 double-precision float |
| `$` | String | Dynamic string up to 32767 bytes (descriptor `+0` len, `+2` ptr) |

Numeric bases: decimal, `&H` hexadecimal, `&O` octal, `&B` binary.
Comments: `REM` or `'`. Multi-statement separator: `:`. Print shorthand: `?`.

## Operator Precedence

1. Parentheses, literals, variables, arrays, `FN` calls, functions, `PI` (double)
2. `^`, `**` (exponentiation)
3. Unary `+`, `-`
4. `*`, `/`
5. `\` (integer division)
6. `MOD`
7. `+`, `-` (and string `+` concatenation)
8. `=`, `<>`, `<`, `>`, `<=`, `>=`, `><`, `=<`, `=>` (returns `-1` true, `0` false)
9. `NOT`
10. `AND`
11. `OR`
12. `XOR`
13. `EQV`
14. `IMP`

## Key Command Groups

- **Flow Control**: `FOR`/`TO`/`STEP`/`NEXT`, `WHILE`/`WEND`, `IF`/`THEN`/`ELSE`, `GOTO`, `GOSUB`/`RETURN`, `ON expr GOTO/GOSUB`, `ON ERROR GOTO/GOSUB`, `RESUME [0|NEXT|line]`, `ERROR`, `END`, `STOP`, `CONT`, `SLEEP`.
- **Variables & Functions**: `LET`, `DIM`, `ERASE`, `CLR`/`CLEAR`, `OPTION BASE 0|1`, `COMMON`, `DEF FN`, `SWAP`, `DATA`/`READ`/`RESTORE`, `RANDOMIZE`.
- **I/O**: `PRINT`, `PRINT AT(x,y)`, `PRINT INVERSE(0|1)`, `PRINT USING "fmt"`, `TAB`, `SPC`, `WIDTH`, `SCNCLR`, `GRAPHIC(0|1)`, `INPUT`, `LINE INPUT`, `GET`, `GETKEY`, `REPLACE$(s$,pos,len)=r$`.
- **Graphics (RTG & AGA)**: `SCREEN mode,depth,top`, `WINDOW #n,x,y,w,h,"title"`, `PENA`, `PENB`, `PENO`, `RGB reg,r,g,b`, `DRAWMODE 0..2`, `OUTLINE 0|1`, `FONT 0..2`, `LINEPAT`, `PATTERN`, `LOCATE`, `DRAW`, `MAT DRAW`, `BOX`, `CIRCLE`, `AREA`, `MAT AREA`, `PAINT`, `SSHAPE`, `GSHAPE`, `PIXEL(x,y)`, `ASK CURSOR/MOUSE/RGB/WINDOW`.
- **Files & DOS**: `OPEN "I"|"O"|"A"|"R",#n,"path"[,reclen]`, `APPEND #n,"path"`, `CLOSE`, `CMD #n`, `PRINT#`, `WRITE#`, `INPUT#`, `LINE INPUT#`, `GET#`, `FIELD`, `LSET`, `RSET`, `RGET#`, `RPUT#`, `EOF`, `LOC`, `LOF`, `BLOAD`, `BSAVE`, `CHDIR`, `DIR`/`DIRECTORY`, `SCRATCH`, `RENAME`, `LOAD`, `SAVE`, `REPLACE`, `MERGE`, `CHAIN`, `CHAIN MERGE`.
- **Sound & Speech**: `WAVE`, `VOLUME`, `PERIOD`, `X% = SOUND(mask,ovr,cycles,vol,period)`, `AUDIO`, `INPLAY`, `TRANSLATE$("text")`, `NARRATE`.
- **System & Memory**: `PEEK`, `PEEK_W`, `PEEK_L`, `POKE`, `POKE_W`, `POKE_L`, `VARPTR`, `EXECBASE`, `LIBCALL`, `SHELL`, `SYSTEM`, `FRE`.
- **Debugging & Program Tools**: `LIST`, `NEW`, `DELETE`, `RUN`, `RENUMBER`, `TRON`/`TROFF`, `TRACE`/`UNTRACE`, `BREAK`/`UNBREAK`, `FOLLOW`/`UNFOLLOW`, `HELP`, `ERR`, `ERL`, `ERR$`, `STATUS`.

## Default Color Registers (p. R-122)

0: dark blue (6,9,15), 1: black (0,0,0), 2: white (15,15,15), 3: cherry red (15,9,10),
4: fire red (14,3,0), 5: orange (15,11,0), 6: yellow (15,15,2), 7: lime (11,15,0),
8: green (5,13,0), 9: aqua (0,14,13), 10: sky blue (7,13,15), 11: purple (12,0,14),
12: violet (15,2,14), 13: tan (15,13,11), 14: brown (12,9,8), 15: gray (11,11,11).
