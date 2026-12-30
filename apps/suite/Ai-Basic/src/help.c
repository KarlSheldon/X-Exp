#include "help.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const char *const g_cat_names[HELP_CAT_COUNT] = {
    "All Topics",
    "Flow Control",
    "Variables & Arrays",
    "Math & Numeric",
    "Strings & Conv",
    "Console & File I/O",
    "Graphics & Windows",
    "Audio & Speech",
    "System & Debug",
    "Syntax & IDE"
};

static const char *const g_cat_short[HELP_CAT_COUNT] = {
    "All",
    "Flow",
    "Vars",
    "Math",
    "String",
    "I/O",
    "Gfx",
    "Audio",
    "System",
    "Syntax"
};

/* Sorted alphabetically by name (case-insensitive) for fast browsing. */
static const HelpEntry g_entries[] = {
    { "ABS", HELP_CAT_MATH, "Function",
      "ABS(x)",
      "Returns the absolute (non-negative) value of numeric expression x.",
      "Works on integer (%), single (!), and double (#) values.",
      "10 PRINT ABS(-42.5)" },

    { "ANIMATE", HELP_CAT_GFX, "Statement",
      "ANIMATE ...",
      "Sprite animation command (not implemented in Rev-A spec).",
      "Errata R-96: reports unimplemented notice cleanly instead of crashing.",
      "10 ANIMATE" },

    { "APPEND", HELP_CAT_IO, "Statement",
      "APPEND #filenum, filename$",
      "Opens an existing sequential file for appending at end of file.",
      "Equivalent to OPEN \"A\", #filenum, filename$.",
      "10 APPEND #1, \"log.txt\"" },

    { "AREA", HELP_CAT_GFX, "Statement",
      "AREA (x1,y1 TO x2,y2 TO ...)",
      "Draws and fills a polygon using the current PENA/pattern.",
      "Supports OUTLINE 0/1 border control and MAT AREA array form.",
      "10 AREA (10,10 TO 80,10 TO 45,70)" },

    { "ASC", HELP_CAT_STRING, "Function",
      "ASC(string$)",
      "Returns the ASCII code (0..255) of the first character in string$.",
      "Raises an error on an empty string.",
      "10 PRINT ASC(\"A\")" },

    { "ASK", HELP_CAT_GFX, "Statement",
      "ASK CURSOR|MOUSE|RGB|WINDOW ...",
      "Queries current graphics cursor, mouse state, RGB palette, or window info.",
      "Stores results into specified variables.",
      "10 ASK CURSOR X%, Y%" },

    { "ATN", HELP_CAT_MATH, "Function",
      "ATN(x)",
      "Returns the arctangent of x in radians (-PI/2 to PI/2).",
      "Errata R-85: IEEE 754 double evaluates ATN(.5774)*(180/PI) accurately (30.0021369781408).",
      "10 PRINT ATN(1) * 4" },

    { "AUDIO", HELP_CAT_AUDIO, "Statement",
      "AUDIO mask [, onoff]",
      "Enables or disables Amiga audio channel bitmask (bits 0..3).",
      "Pairs with WAVE, VOLUME, PERIOD, SOUND(), and INPLAY.",
      "10 AUDIO 15, 1" },

    { "AUTO", HELP_CAT_SYSTEM, "Command",
      "AUTO [start [, step]]",
      "Automatic line numbering mode reference.",
      "In the ABasiC IDE, pressing Enter inserts a numbered line automatically; GitHub Pull auto-numbers unnumbered lines.",
      "10 PRINT \"Auto\"" },

    { "BLOAD", HELP_CAT_IO, "Command",
      "BLOAD \"filename\" [, addr]",
      "Loads a binary file saved with BSAVE (12-byte header) into memory.",
      "Errata R-141: filename must be quoted.",
      "10 BLOAD \"data.bin\", VARPTR(Buf%(0))" },

    { "BOX", HELP_CAT_GFX, "Statement",
      "BOX [(x1,y1);] (x2,y2) [, fill]",
      "Draws a hollow (fill=0) or filled (fill=1) rectangle.",
      "Errata R-100: omitting the first corner uses the current graphics cursor position.",
      "10 LOCATE (10,10) : BOX (80,60), 1" },

    { "BREAK", HELP_CAT_SYSTEM, "Command",
      "BREAK lineno",
      "Sets a line breakpoint for interactive debugging.",
      "Clear with UNBREAK. In the IDE press F9 or click the gutter bullet.",
      "BREAK 120" },

    { "BSAVE", HELP_CAT_IO, "Command",
      "BSAVE \"filename\", addr, length",
      "Saves a memory region to disk with a 12-byte ABasiC binary header.",
      "Errata R-140: filename must be quoted.",
      "10 BSAVE \"data.bin\", VARPTR(Buf%(0)), 16" },

    { "CDBL", HELP_CAT_MATH, "Function",
      "CDBL(x)",
      "Converts a numeric value to 64-bit IEEE double precision (#).",
      "Provides ~15-17 decimal digits of precision.",
      "10 PRINT CDBL(1) / 3#" },

    { "CHAIN", HELP_CAT_IO, "Statement",
      "CHAIN [MERGE] filename$ [, line]",
      "Loads and runs another BASIC program, optionally preserving COMMON variables.",
      "CHAIN MERGE overlays lines into the current program.",
      "10 CHAIN \"part2.bas\"" },

    { "CHDIR", HELP_CAT_IO, "Command",
      "CHDIR path$",
      "Changes the active working directory used by file commands.",
      "Errata R-142: updates the interpreter's current directory immediately.",
      "10 CHDIR \"examples\"" },

    { "CHR$", HELP_CAT_STRING, "Function",
      "CHR$(code)",
      "Returns a 1-character string for ASCII code (0..255).",
      "Inverse of ASC().",
      "10 PRINT CHR$(34) + \"ABasiC\" + CHR$(34)" },

    { "CINT", HELP_CAT_MATH, "Function",
      "CINT(x)",
      "Rounds numeric expression x to a 32-bit signed integer (%).",
      "ABasiC integers are 32-bit signed (-2147483648..2147483647).",
      "10 N% = CINT(3.7)" },

    { "CIRCLE", HELP_CAT_GFX, "Statement",
      "CIRCLE (x,y), radius [, aspect [, start, end]]",
      "Draws a circle, ellipse, or arc centered at (x, y).",
      "Uses current PENA color and optional OUTLINE/fill state.",
      "10 CIRCLE (160, 100), 40, 1" },

    { "CLEAR", HELP_CAT_VARS, "Command",
      "CLEAR",
      "Alias for CLR: clears all variables and resets runtime state.",
      "Leaves the current program lines intact.",
      "CLEAR" },

    { "CLOSE", HELP_CAT_IO, "Statement",
      "CLOSE [[#]n [, [#]m ...]]",
      "Closes specified open file channel(s), or all channels if omitted.",
      "Flushes buffered writes to disk.",
      "10 CLOSE #1, #2" },

    { "CLR", HELP_CAT_VARS, "Command",
      "CLR",
      "Clears all variables, arrays, DEF FN functions, and closes open files.",
      "Program lines are preserved.",
      "CLR" },

    { "CMD", HELP_CAT_IO, "Statement",
      "CMD [#filenum]",
      "Redirects subsequent PRINT output to open file channel #filenum.",
      "Call CMD with no argument (or CMD #0) to restore console output.",
      "10 CMD #1 : PRINT \"Hello\" : CMD" },

    { "COMMON", HELP_CAT_VARS, "Statement",
      "COMMON var1 [, var2 ...]",
      "Declares variables preserved across CHAIN calls.",
      "Place before executing CHAIN.",
      "10 COMMON Score%, Name$" },

    { "CONT", HELP_CAT_FLOW, "Command",
      "CONT",
      "Resumes program execution after STOP or a breakpoint.",
      "Continues from the next line/statement.",
      "CONT" },

    { "COS", HELP_CAT_MATH, "Function",
      "COS(angle)",
      "Returns the cosine of angle (in radians).",
      "Uses IEEE 754 double precision.",
      "10 PRINT COS(0)" },

    { "CSNG", HELP_CAT_MATH, "Function",
      "CSNG(x)",
      "Converts a numeric expression to single precision (!).",
      "Single precision is the default type for untyped ABasiC variables.",
      "10 S! = CSNG(1.23456789#)" },

    { "CURSOR", HELP_CAT_IO, "Statement",
      "CURSOR onoff",
      "Turns the text cursor visibility on (1) or off (0).",
      "Also query cursor coords with ASK CURSOR X%, Y%.",
      "10 CURSOR 0" },

    { "CVD", HELP_CAT_STRING, "Function",
      "CVD(8-byte-str$)",
      "Decodes an 8-byte big-endian IEEE double string to DOUBLE (#).",
      "Inverse of MKD$(). Motorola 68k byte order.",
      "10 D# = CVD(Field$)" },

    { "CVI", HELP_CAT_STRING, "Function",
      "CVI(4-byte-str$)",
      "Decodes a big-endian integer string to ABasiC 32-bit INTEGER (%).",
      "Inverse of MKI$(). Supports 2- or 4-byte encoded fields.",
      "10 N% = CVI(Num$)" },

    { "CVS", HELP_CAT_STRING, "Function",
      "CVS(4-byte-str$)",
      "Decodes a 4-byte big-endian IEEE single string to SINGLE (!).",
      "Inverse of MKS$().",
      "10 S! = CVS(Sng$)" },

    { "DATA", HELP_CAT_VARS, "Statement",
      "DATA const1 [, const2 ...]",
      "Stores inline constants read sequentially by READ.",
      "Use quotes around strings containing commas or leading spaces.",
      "10 DATA 10, 20, \"ABasiC\"" },

    { "DEC", HELP_CAT_MATH, "Function",
      "DEC(hexstr$)",
      "Converts a hexadecimal string into its numeric integer value.",
      "Complements HEX$().",
      "10 PRINT DEC(\"FF\")  ' -> 255" },

    { "DEF FN", HELP_CAT_VARS, "Statement",
      "DEF FNname(param) = expression",
      "Defines a single-line user function invoked as FNname(arg).",
      "Parameter is local during evaluation.",
      "10 DEF FNSq(X) = X * X : PRINT FNSq(5)" },

    { "DELETE", HELP_CAT_SYSTEM, "Command",
      "DELETE start[-end]",
      "Deletes one line or a range of lines from the current program.",
      "Example: DELETE 100-190 removes lines 100 through 190.",
      "DELETE 50-100" },

    { "DIM", HELP_CAT_VARS, "Statement",
      "DIM name(dim1 [, dim2 ...])",
      "Declares and allocates scalar or multi-dimensional arrays.",
      "Lower bound follows OPTION BASE (0 by default).",
      "10 DIM A%(10, 10)" },

    { "DIR", HELP_CAT_IO, "Command",
      "DIR [path$]",
      "Lists files and folders in the current or specified directory.",
      "Alias: DIRECTORY.",
      "DIR \"examples\"" },

    { "DIRECTORY", HELP_CAT_IO, "Command",
      "DIRECTORY [path$]",
      "Lists files and folders in the current or specified directory.",
      "Alias for DIR.",
      "DIRECTORY" },

    { "DRAW", HELP_CAT_GFX, "Statement",
      "DRAW (x1,y1 TO x2,y2 [TO ...])",
      "Draws one or more connected line segments using PENA.",
      "Updates the graphics cursor to the final point. See also MAT DRAW.",
      "10 DRAW (10,10 TO 100,10 TO 55,80 TO 10,10)" },

    { "DRAWMODE", HELP_CAT_GFX, "Statement",
      "DRAWMODE mode",
      "Sets drawing raster mode (0=normal, 1=complement/PENB, 2=XOR).",
      "Errata R-104: DRAWMODE 1 uses PENB for secondary drawing.",
      "10 DRAWMODE 1 : PENB 3" },

    { "END", HELP_CAT_FLOW, "Statement",
      "END",
      "Terminates program execution cleanly and closes open files.",
      "Does not print a break message.",
      "999 END" },

    { "EOF", HELP_CAT_IO, "Function",
      "EOF(filenum)",
      "Returns -1 (true) when file #filenum is at end-of-file, else 0.",
      "Use in WHILE NOT EOF(1) read loops.",
      "20 WHILE NOT EOF(1) : LINE INPUT #1, L$ : WEND" },

    { "ERASE", HELP_CAT_VARS, "Statement",
      "ERASE arr1 [, arr2 ...]",
      "Removes one or more arrays and frees their memory.",
      "Allows re-dimensioning with DIM.",
      "10 ERASE Grid%" },

    { "ERL", HELP_CAT_SYSTEM, "Function",
      "ERL",
      "Returns the line number where the most recent error occurred.",
      "Used inside ON ERROR handlers and by bare HELP.",
      "900 PRINT \"Error at line\"; ERL" },

    { "ERR", HELP_CAT_SYSTEM, "Function",
      "ERR",
      "Returns the numeric error code of the last error.",
      "Combine with ERL and ERR$(ERR).",
      "900 PRINT ERR, ERR$(ERR)" },

    { "ERR$", HELP_CAT_SYSTEM, "Function",
      "ERR$(code)",
      "Returns the descriptive error message string for error code.",
      "Matches MetaComCo ABasiC error messages.",
      "900 PRINT ERR$(ERR)" },

    { "ERRATA", HELP_CAT_SYNTAX, "Syntax",
      "MetaComCo ABasiC Rev-A Errata (9/4/1985)",
      "Summary of Rev-A Errata behaviors enforced by this build.",
      "R-34 SWAP elems only; R-48 trailing minus; R-84/85 TAN & double PI; R-96 ANIMATE notice; R-100 BOX cursor; R-104 DRAWMODE 1 PENB; R-105 FONT clears; R-133 SOUND(); R-134 TRANSLATE$(); R-140/141 quoted BSAVE/BLOAD; R-142 CHDIR; R-148 VARPTR desc; R-167 RGET#/RPUT#; R-175 auto .bas.",
      "HELP SWAP" },

    { "ERROR", HELP_CAT_FLOW, "Statement",
      "ERROR code",
      "Triggers a runtime error with the specified code.",
      "Jumps to ON ERROR handler if installed.",
      "10 ERROR 5" },

    { "EXECBASE", HELP_CAT_SYSTEM, "Function",
      "EXECBASE",
      "Returns the AmigaOS ExecBase pointer (0 on host).",
      "Used with PEEK_L/LIBCALL on real AmigaOS.",
      "10 E% = EXECBASE" },

    { "EXP", HELP_CAT_MATH, "Function",
      "EXP(x)",
      "Returns e raised to the power x.",
      "IEEE 754 double precision.",
      "10 PRINT EXP(1)" },

    { "FIELD", HELP_CAT_IO, "Statement",
      "FIELD #n, width AS var$ [, ...]",
      "Maps fixed-width string variables into a random-access record buffer.",
      "Populate via LSET/RSET before RPUT #; read after RGET #.",
      "10 FIELD #1, 16 AS Name$, 8 AS Cpu$" },

    { "FIX", HELP_CAT_MATH, "Function",
      "FIX(x)",
      "Truncates x toward zero by dropping the fractional part.",
      "FIX(-3.7) = -3 whereas INT(-3.7) = -4.",
      "10 PRINT FIX(-3.7)" },

    { "FOLLOW", HELP_CAT_SYSTEM, "Command",
      "FOLLOW [lineno]",
      "Marks a line for detailed step/value tracing.",
      "Disable with UNFOLLOW.",
      "FOLLOW 100" },

    { "FONT", HELP_CAT_GFX, "Statement",
      "FONT id",
      "Selects active text font (0..2) and clears the screen/window.",
      "Errata R-105: switching FONT clears the current display area.",
      "10 FONT 1" },

    { "FOR", HELP_CAT_FLOW, "Statement",
      "FOR var = start TO end [STEP inc] ... NEXT [var]",
      "Repeats a loop while incrementing var from start to end.",
      "STEP defaults to 1 and may be negative.",
      "10 FOR I = 1 TO 10 : PRINT I : NEXT I" },

    { "FRE", HELP_CAT_SYSTEM, "Function",
      "FRE(x)",
      "Returns approximate available free memory in bytes.",
      "On AmigaOS queries Exec AvailMem(MEMF_ANY).",
      "10 PRINT FRE(0)" },

    { "GET", HELP_CAT_IO, "Statement",
      "GET var$  |  GET #n [, rec]",
      "Reads a keystroke without waiting (or a record from file #n).",
      "Use GETKEY to wait for a keystroke.",
      "10 GET K$" },

    { "GET #", HELP_CAT_IO, "Statement",
      "GET #filenum [, record]",
      "Reads from a file channel into FIELD buffer (see also RGET #).",
      "Errata R-167 recommends RGET # for random-access records.",
      "10 GET #1, 2" },

    { "GETKEY", HELP_CAT_IO, "Statement",
      "GETKEY var$",
      "Waits until a key is pressed and stores it in var$.",
      "Blocking counterpart to GET.",
      "10 GETKEY K$" },

    { "GITHUB", HELP_CAT_SYNTAX, "IDE",
      "Menu: GitHub  |  Ctrl+K Config  Ctrl+G Pull  Ctrl+P Push",
      "Built-in GitHub REST API v3 client inside the ABasiC IDE.",
      "Uses AmiSSL v5/v4 + bsdsocket.library v4+ lazily on Amiga (curl on host). Pull preserves line numbers or auto-numbers 10,20,...; Push writes '<lineno> <text>'.",
      "Ctrl+K -> set owner/repo, branch, PAT -> Ctrl+G browse/pull" },

    { "GOSUB", HELP_CAT_FLOW, "Statement",
      "GOSUB lineno",
      "Calls a subroutine starting at lineno; return with RETURN.",
      "Subroutines can be nested.",
      "10 GOSUB 500 : END" },

    { "GOTO", HELP_CAT_FLOW, "Statement",
      "GOTO lineno",
      "Transfers control unconditionally to lineno.",
      "Target line must exist in the program.",
      "10 GOTO 100" },

    { "GRAPHIC", HELP_CAT_IO, "Statement",
      "GRAPHIC mode",
      "Switches between text output mode (0) and graphics screen mode (1).",
      "Pairs with SCREEN and WINDOW.",
      "10 GRAPHIC 1" },

    { "GSHAPE", HELP_CAT_GFX, "Statement",
      "GSHAPE arr%, (x, y) [, mode]",
      "Draws a rectangular bitmap shape previously captured by SSHAPE.",
      "Errata R-121: validates shape array dimensions.",
      "10 GSHAPE Spr%, (50, 40)" },

    { "HELP", HELP_CAT_SYSTEM, "Command",
      "HELP  |  HELP topic | category | ALL",
      "Bare HELP lists last error line (ERL); HELP topic prints online docs.",
      "Preserves MetaComCo bare HELP behavior. In the IDE press F1 or the Amiga Help key for the searchable browser.",
      "HELP BOX" },

    { "HEX$", HELP_CAT_STRING, "Function",
      "HEX$(n)",
      "Converts an integer value to an uppercase hexadecimal string.",
      "Inverse of DEC().",
      "10 PRINT HEX$(255)  ' -> \"FF\"" },

    { "IDE KEYS", HELP_CAT_SYNTAX, "IDE",
      "F1/Help  F2/Tab  F5  F6  F8  F9  F10  Ctrl+F/S/G/P/K/Q  Esc",
      "Summary of ABasiC native IDE keyboard shortcuts.",
      "F1/Help: Online Help  F2/Tab: Editor/Console  F5: Run  F6: Vars  F8: Step  F9: Break  F10: Output  Ctrl+F: Find  Ctrl+S: Save  Ctrl+G/P/K: GitHub.",
      "Press F1 on any keyword in the editor for instant help" },

    { "IF", HELP_CAT_FLOW, "Statement",
      "IF cond THEN stmt|line [ELSE stmt|line]",
      "Conditionally executes statements based on a boolean expression.",
      "Supports multi-statement THEN/ELSE branches separated by ':'.",
      "10 IF X > 0 THEN PRINT \"Pos\" ELSE PRINT \"Zero/Neg\"" },

    { "INPLAY", HELP_CAT_AUDIO, "Function",
      "INPLAY",
      "Returns 1 if sound playback is active, else 0.",
      "Pairs with SOUND(), AUDIO, WAVE, VOLUME, PERIOD.",
      "10 PRINT INPLAY" },

    { "INPUT", HELP_CAT_IO, "Statement",
      "INPUT [\"prompt\";] var1 [, var2 ...]",
      "Reads comma-separated values from the console.",
      "Use LINE INPUT to accept commas and quotes verbatim.",
      "10 INPUT \"Age? \"; A%" },

    { "INPUT #", HELP_CAT_IO, "Statement",
      "INPUT #filenum, var1 [, var2 ...]",
      "Reads delimited values from a sequential file.",
      "Check EOF(#) before reading in a loop.",
      "10 INPUT #1, A$, B%" },

    { "INSTR", HELP_CAT_STRING, "Function",
      "INSTR([start,] haystack$, needle$)",
      "Returns 1-based position of needle$ inside haystack$, or 0.",
      "Optional start sets 1-based search offset.",
      "10 PRINT INSTR(\"ABasiC\", \"asi\")" },

    { "INT", HELP_CAT_MATH, "Function",
      "INT(x)",
      "Returns the largest integer less than or equal to x (floor).",
      "INT(-3.2) = -4. Compare FIX(-3.2) = -3.",
      "10 PRINT INT(3.9)" },

    { "LEFT$", HELP_CAT_STRING, "Function",
      "LEFT$(string$, count)",
      "Returns the leftmost count characters of string$.",
      "If count >= LEN(string$), returns the full string.",
      "10 PRINT LEFT$(\"Amiga\", 3)" },

    { "LEN", HELP_CAT_STRING, "Function",
      "LEN(string$)",
      "Returns the character/byte length of string$.",
      "Empty string returns 0.",
      "10 PRINT LEN(\"68060\")" },

    { "LET", HELP_CAT_VARS, "Statement",
      "[LET] variable = expression",
      "Assigns the value of expression to a variable or array element.",
      "LET is optional.",
      "10 LET A = 123" },

    { "LIBCALL", HELP_CAT_SYSTEM, "Statement",
      "LIBCALL base, lvo [, args...]",
      "Invokes an AmigaOS shared library vector offset (LVO) cleanly.",
      "Requires valid library base on real AmigaOS; stubbed safely on host.",
      "10 LIBCALL EXECBASE, -132" },

    { "LINE INPUT", HELP_CAT_IO, "Statement",
      "LINE INPUT [\"prompt\";] strvar$",
      "Reads an entire input line including commas and spaces.",
      "Does not split on commas.",
      "10 LINE INPUT \"Line: \"; L$" },

    { "LINE INPUT #", HELP_CAT_IO, "Statement",
      "LINE INPUT #filenum, strvar$",
      "Reads one full line (up to CR/LF) from a sequential file.",
      "Ideal for plain text files.",
      "20 LINE INPUT #1, S$" },

    { "LINEPAT", HELP_CAT_GFX, "Statement",
      "LINEPAT pattern%",
      "Sets the 16-bit dashed line bitmask used by DRAW and BOX.",
      "&HFFFF draws solid lines.",
      "10 LINEPAT &HAAAA" },

    { "LIST", HELP_CAT_SYSTEM, "Command",
      "LIST [start[-end]]",
      "Displays program lines in the console.",
      "Supports single line or start-end range.",
      "LIST 10-50" },

    { "LITERALS", HELP_CAT_SYNTAX, "Syntax",
      "Decimal  |  &Hhex  |  &Ooct  |  &Bbin  |  \"strings\"",
      "Supported numeric bases and string literals.",
      "String concatenation uses + (Errata R-87). Comments use REM or '. Print shorthand is ?.",
      "10 X% = &HFF : S$ = \"A\" + \"B\"" },

    { "LOAD", HELP_CAT_IO, "Command",
      "LOAD filename$",
      "Loads a BASIC program from disk (auto-appends .bas per Errata R-175).",
      "Replaces the program currently in memory.",
      "LOAD \"hello\"" },

    { "LOC", HELP_CAT_IO, "Function",
      "LOC(filenum)",
      "Returns the current position or record index of open file #filenum.",
      "Pairs with LOF() and EOF().",
      "10 PRINT LOC(1)" },

    { "LOCATE", HELP_CAT_GFX, "Statement",
      "LOCATE (x, y)",
      "Moves the graphics pixel cursor to (x, y).",
      "Used as the starting corner when BOX omits its first corner (Errata R-100).",
      "10 LOCATE (20, 20)" },

    { "LOF", HELP_CAT_IO, "Function",
      "LOF(filenum)",
      "Returns total byte length of open file #filenum.",
      "Useful for sizing random/binary reads.",
      "10 PRINT LOF(1)" },

    { "LOG", HELP_CAT_MATH, "Function",
      "LOG(x)",
      "Returns the natural logarithm (base e) of positive x.",
      "IEEE 754 double precision.",
      "10 PRINT LOG(EXP(2))" },

    { "LOG10", HELP_CAT_MATH, "Function",
      "LOG10(x)",
      "Returns the base-10 logarithm of positive x.",
      "IEEE 754 double precision.",
      "10 PRINT LOG10(1000)" },

    { "LSET", HELP_CAT_IO, "Statement",
      "LSET fieldvar$ = expr$",
      "Left-justifies expr$ into a fixed-width FIELD variable.",
      "Pads right with spaces to maintain record layout.",
      "10 LSET Name$ = \"ABasiC\"" },

    { "MAT AREA", HELP_CAT_GFX, "Statement",
      "MAT AREA array% [, count]",
      "Draws and fills a polygon from vertex pairs stored in an array.",
      "Array contains (x0,y0, x1,y1, ...).",
      "10 MAT AREA Pts%" },

    { "MAT DRAW", HELP_CAT_GFX, "Statement",
      "MAT DRAW array% [, count]",
      "Draws connected line segments from vertex pairs in an array.",
      "Array contains (x0,y0, x1,y1, ...).",
      "10 MAT DRAW Pts%" },

    { "MERGE", HELP_CAT_IO, "Command",
      "MERGE filename$",
      "Merges lines from filename$ into the current program.",
      "Matching line numbers overwrite existing ones.",
      "MERGE \"subs.bas\"" },

    { "MID$", HELP_CAT_STRING, "Function",
      "MID$(s$, start [, len])  |  MID$(var$, start [, len]) = r$",
      "Extracts a substring or replaces characters in-place.",
      "1-based start offset. See also REPLACE$().",
      "10 PRINT MID$(\"ABasiC\", 2, 4)" },

    { "MKD$", HELP_CAT_STRING, "Function",
      "MKD$(double#)",
      "Packs a double into an 8-byte big-endian string.",
      "Inverse of CVD().",
      "10 LSET D$ = MKD$(3.14159#)" },

    { "MKI$", HELP_CAT_STRING, "Function",
      "MKI$(int%)",
      "Packs an ABasiC integer into a big-endian string.",
      "Inverse of CVI().",
      "10 LSET N$ = MKI$(68060)" },

    { "MKS$", HELP_CAT_STRING, "Function",
      "MKS$(single!)",
      "Packs a single float into a 4-byte big-endian string.",
      "Inverse of CVS().",
      "10 LSET S$ = MKS$(1.5!)" },

    { "MOD", HELP_CAT_MATH, "Operator",
      "a MOD b",
      "Returns the integer remainder of a divided by b.",
      "Precedence sits below \\ and above + / -.",
      "10 PRINT 17 MOD 5" },

    { "NARRATE", HELP_CAT_AUDIO, "Statement",
      "NARRATE phonemes$",
      "Speaks a phoneme string (typically produced by TRANSLATE$).",
      "Uses clean software fallback on host/headless environments to avoid hangs.",
      "10 NARRATE TRANSLATE$(\"Hello Amiga\")" },

    { "NEW", HELP_CAT_SYSTEM, "Command",
      "NEW",
      "Erases the current program, clears variables, and closes files.",
      "In the IDE click New on the toolbar.",
      "NEW" },

    { "NEXT", HELP_CAT_FLOW, "Statement",
      "NEXT [var [, var2 ...]]",
      "Ends a FOR loop and increments the loop counter by STEP.",
      "Loops back until counter passes end.",
      "30 NEXT I" },

    { "OCT$", HELP_CAT_STRING, "Function",
      "OCT$(n)",
      "Converts an integer value to an octal string.",
      "Use &O prefix for octal literals.",
      "10 PRINT OCT$(64)" },

    { "ON ERROR", HELP_CAT_FLOW, "Statement",
      "ON ERROR GOTO|GOSUB lineno | 0",
      "Installs or disables a runtime error trap handler.",
      "GOTO 0 disables trapping. Use RESUME to exit the handler.",
      "10 ON ERROR GOTO 900" },

    { "ON GOSUB", HELP_CAT_FLOW, "Statement",
      "ON expr GOSUB l1, l2, ...",
      "Calls the Nth subroutine target based on expr (1-based).",
      "Falls through if expr is out of range.",
      "10 ON C% GOSUB 200, 300" },

    { "ON GOTO", HELP_CAT_FLOW, "Statement",
      "ON expr GOTO l1, l2, ...",
      "Jumps to the Nth line target based on expr (1-based).",
      "Falls through if expr is out of range.",
      "10 ON C% GOTO 200, 300" },

    { "OPEN", HELP_CAT_IO, "Statement",
      "OPEN \"I\"|\"O\"|\"A\"|\"R\", #n, filename$ [, reclen]",
      "Opens a sequential or random-access file on channel #n.",
      "Also supports APPEND #n, file$ for append mode.",
      "10 OPEN \"O\", #1, \"out.txt\"" },

    { "OPERATORS", HELP_CAT_SYNTAX, "Operator",
      "^/**  |  +/-  |  */  |  \\  |  MOD  |  +-  |  rel  |  NOT AND OR XOR EQV IMP",
      "Complete ABasiC operator precedence from highest to lowest.",
      "Comparisons (=, <>, <, >, <=, >=, ><, =<, =>) return -1 (true) or 0 (false). String concatenation uses + (Errata R-87).",
      "10 PRINT (2 ^ 3) + (7 \\ 2) + (7 MOD 2)" },

    { "OPTION BASE", HELP_CAT_VARS, "Statement",
      "OPTION BASE 0 | 1",
      "Sets default array lower bound (0 or 1).",
      "Execute before DIM.",
      "10 OPTION BASE 1 : DIM X(5)" },

    { "OUTLINE", HELP_CAT_GFX, "Statement",
      "OUTLINE 0 | 1",
      "Enables (1) or disables (0) outline border drawing on filled shapes.",
      "Uses PENO for the outline color.",
      "10 OUTLINE 1 : PENO 2" },

    { "PAINT", HELP_CAT_GFX, "Statement",
      "PAINT (x, y) [, fill [, border]]",
      "Flood-fills a closed region starting at (x, y).",
      "Defaults to PENA fill color.",
      "10 PAINT (100, 80)" },

    { "PATTERN", HELP_CAT_GFX, "Statement",
      "PATTERN pat%",
      "Sets fill pattern bitmask for filled shapes (BOX/AREA/PAINT).",
      "Restore solid fill with PATTERN &HFFFF.",
      "10 PATTERN &H55AA" },

    { "PEEK", HELP_CAT_SYSTEM, "Function",
      "PEEK(address)",
      "Reads an unsigned 8-bit byte from memory address.",
      "Use with caution on real hardware.",
      "10 PRINT PEEK(Addr%)" },

    { "PEEK_L", HELP_CAT_SYSTEM, "Function",
      "PEEK_L(address)",
      "Reads a 32-bit big-endian longword from memory address.",
      "Address must be valid and properly aligned on 68060.",
      "10 L% = PEEK_L(Addr%)" },

    { "PEEK_W", HELP_CAT_SYSTEM, "Function",
      "PEEK_W(address)",
      "Reads a 16-bit big-endian word from memory address.",
      "Address should be even-aligned.",
      "10 W% = PEEK_W(Addr%)" },

    { "PENA", HELP_CAT_GFX, "Statement",
      "PENA color",
      "Sets the primary foreground drawing pen index.",
      "Default ABasiC palette has 16 registers (0..15).",
      "10 PENA 5" },

    { "PENB", HELP_CAT_GFX, "Statement",
      "PENB color",
      "Sets the background/secondary drawing pen index.",
      "Errata R-104: used by DRAWMODE 1.",
      "10 PENB 0" },

    { "PENO", HELP_CAT_GFX, "Statement",
      "PENO color",
      "Sets the outline pen index used when OUTLINE 1 is active.",
      "Affects BOX, CIRCLE, and AREA borders.",
      "10 PENO 2" },

    { "PERIOD", HELP_CAT_AUDIO, "Statement",
      "PERIOD voice, value",
      "Sets audio channel period (pitch divider).",
      "Lower period produces higher pitch.",
      "10 PERIOD 0, 428" },

    { "PI", HELP_CAT_MATH, "Function",
      "PI",
      "Built-in double-precision constant pi (3.14159265358979...).",
      "Errata R-85: stored and evaluated in full IEEE 754 double precision.",
      "10 PRINT PI" },

    { "PIXEL", HELP_CAT_GFX, "Function",
      "PIXEL(x, y)",
      "Returns the pen color index at pixel (x, y).",
      "Returns -1 if outside the active drawing area.",
      "10 P% = PIXEL(160, 100)" },

    { "POKE", HELP_CAT_SYSTEM, "Statement",
      "POKE address, byte",
      "Writes an 8-bit value to memory address.",
      "Ensure address is safe/owned before writing.",
      "10 POKE Addr%, 65" },

    { "POKE_L", HELP_CAT_SYSTEM, "Statement",
      "POKE_L address, longval",
      "Writes a 32-bit big-endian longword to memory address.",
      "Verify alignment and ownership.",
      "10 POKE_L Addr%, &H12345678" },

    { "POKE_W", HELP_CAT_SYSTEM, "Statement",
      "POKE_W address, wordval",
      "Writes a 16-bit big-endian word to memory address.",
      "Address should be even-aligned.",
      "10 POKE_W Addr%, &H00FF" },

    { "POS", HELP_CAT_IO, "Function",
      "POS(n)",
      "Returns the current text cursor column position.",
      "Argument n is ignored (usually 0).",
      "10 PRINT POS(0)" },

    { "PRINT", HELP_CAT_IO, "Statement",
      "PRINT [expr [;|, expr ...]]   (shorthand: ?)",
      "Prints values to the console or redirected CMD # channel.",
      "';' prints without spacing; ',' moves to next tab zone; trailing ';' suppresses newline.",
      "10 PRINT \"A =\"; A" },

    { "PRINT #", HELP_CAT_IO, "Statement",
      "PRINT #filenum, [USING fmt$;] exprlist",
      "Writes text output to an open sequential file.",
      "Use WRITE # for comma-quoted records.",
      "10 PRINT #1, \"OK\"" },

    { "PRINT AT", HELP_CAT_IO, "Statement",
      "PRINT AT(x, y) exprlist",
      "Positions output cursor at (x, y) before printing.",
      "Convenient for forms and status displays.",
      "10 PRINT AT(10, 5) \"Score:\"; S%" },

    { "PRINT INVERSE", HELP_CAT_IO, "Statement",
      "PRINT INVERSE(0 | 1) exprlist",
      "Toggles reverse-video text printing.",
      "1 enables inverse mode; 0 restores normal.",
      "10 PRINT INVERSE(1) \"ALERT\"" },

    { "PRINT USING", HELP_CAT_IO, "Statement",
      "PRINT USING \"format\"; expr [, ...]",
      "Prints formatted numeric and string values.",
      "Errata R-48: supports trailing minus format (\"$#,##0.00-\").",
      "10 PRINT USING \"$#,##0.00-\"; -1234.5" },

    { "RANDOMIZE", HELP_CAT_VARS, "Statement",
      "RANDOMIZE [seed]",
      "Seeds the pseudo-random number generator used by RND.",
      "Pass a fixed seed for repeatable sequences.",
      "10 RANDOMIZE 1234" },

    { "READ", HELP_CAT_VARS, "Statement",
      "READ var1 [, var2 ...]",
      "Reads values from DATA statements into variables.",
      "Rewind using RESTORE.",
      "10 READ A%, B$" },

    { "REM", HELP_CAT_FLOW, "Statement",
      "REM comment   (shorthand: ' comment)",
      "Adds a non-executable remark/comment.",
      "Everything after REM or ' on the line is ignored.",
      "10 ' Main loop" },

    { "RENAME", HELP_CAT_IO, "Command",
      "RENAME old$ TO new$",
      "Renames a file on disk.",
      "Errata R-175: RENAME uses explicit filenames (does NOT auto-append .bas).",
      "10 RENAME \"old.bas\" TO \"new.bas\"" },

    { "RENUMBER", HELP_CAT_SYSTEM, "Command",
      "RENUMBER [newstart [, oldstart [, step]]]",
      "Renumbers program lines and updates GOTO/GOSUB/RESUME references.",
      "In the IDE choose Edit -> Renumber.",
      "RENUMBER 10, 0, 10" },

    { "REPLACE", HELP_CAT_IO, "Command",
      "REPLACE filename$",
      "Saves the current program, overwriting an existing file.",
      "Like SAVE with overwrite allowed.",
      "REPLACE \"demo.bas\"" },

    { "REPLACE$", HELP_CAT_STRING, "Function",
      "REPLACE$(s$, pos, len) = r$",
      "Replaces a slice of characters inside string variable s$.",
      "1-based position; preserves rest of string.",
      "10 A$=\"STAIR\" : REPLACE$(A$,1,5)=\"STEPS\"" },

    { "RESTORE", HELP_CAT_VARS, "Statement",
      "RESTORE [lineno]",
      "Resets the DATA pointer to the beginning or specified line.",
      "Allows re-reading DATA tables.",
      "10 RESTORE 100" },

    { "RESUME", HELP_CAT_FLOW, "Statement",
      "RESUME [0 | NEXT | lineno]",
      "Exits an ON ERROR handler and continues execution.",
      "0 retries failing line; NEXT skips it; lineno jumps there.",
      "920 RESUME NEXT" },

    { "RETURN", HELP_CAT_FLOW, "Statement",
      "RETURN",
      "Returns from a GOSUB subroutine to the statement following GOSUB.",
      "Pairs with GOSUB.",
      "510 RETURN" },

    { "RGB", HELP_CAT_GFX, "Statement",
      "RGB reg, r, g, b",
      "Sets color register reg using Amiga 4-bit RGB components (0..15).",
      "Updates AGA LoadRGB32 and RTG ARGB palette entries.",
      "10 RGB 5, 15, 11, 0" },

    { "RGET #", HELP_CAT_IO, "Statement",
      "RGET #filenum [, record]",
      "Reads a random-access record into FIELD string buffers.",
      "Errata R-167: dedicated random-access read statement.",
      "10 RGET #2, 1" },

    { "RIGHT$", HELP_CAT_STRING, "Function",
      "RIGHT$(string$, count)",
      "Returns the rightmost count characters of string$.",
      "Returns entire string if count >= LEN(string$).",
      "10 PRINT RIGHT$(\"hello.bas\", 4)" },

    { "RND", HELP_CAT_MATH, "Function",
      "RND[(x)]",
      "Returns a pseudo-random number in [0, 1).",
      "Seed with RANDOMIZE.",
      "10 D% = INT(RND(1) * 6) + 1" },

    { "RPUT #", HELP_CAT_IO, "Statement",
      "RPUT #filenum [, record]",
      "Writes FIELD string buffers to a random-access record.",
      "Errata R-167: dedicated random-access write statement.",
      "10 RPUT #2, 1" },

    { "RSET", HELP_CAT_IO, "Statement",
      "RSET fieldvar$ = expr$",
      "Right-justifies expr$ inside a fixed-width FIELD variable.",
      "Pads left with spaces.",
      "10 RSET Cpu$ = \"68060\"" },

    { "RUN", HELP_CAT_SYSTEM, "Command",
      "RUN [filename$ | lineno]",
      "Starts execution of the current program (or loads/runs filename$).",
      "Errata R-175: auto-appends .bas when loading by name. IDE hotkey: F5.",
      "RUN" },

    { "SAVE", HELP_CAT_IO, "Command",
      "SAVE filename$",
      "Saves the current program as ASCII BASIC text.",
      "Errata R-175: auto-appends .bas if missing.",
      "SAVE \"myprog\"" },

    { "SCNCLR", HELP_CAT_IO, "Statement",
      "SCNCLR",
      "Clears the screen/console and homes the cursor.",
      "Clears active graphics window if in graphics mode.",
      "10 SCNCLR" },

    { "SCRATCH", HELP_CAT_IO, "Command",
      "SCRATCH filename$",
      "Deletes a file from disk.",
      "Ensure the file is closed first.",
      "10 SCRATCH \"temp.txt\"" },

    { "SCREEN", HELP_CAT_GFX, "Statement",
      "SCREEN mode, depth [, top]",
      "Opens an RTG (CyberGraphX v40+) or AGA graphics display screen.",
      "AUTO mode prefers RTG and falls back cleanly to AGA. Override via --rtg / --aga.",
      "10 SCREEN 1, 4, 0" },

    { "SGN", HELP_CAT_MATH, "Function",
      "SGN(x)",
      "Returns -1 if x < 0, 0 if x = 0, or 1 if x > 0.",
      "Handy for direction checks.",
      "10 PRINT SGN(-5)" },

    { "SHELL", HELP_CAT_SYSTEM, "Command",
      "SHELL command$",
      "Executes an external AmigaDOS/host command string.",
      "Returns to ABasiC when the command finishes.",
      "10 SHELL \"DIR\"" },

    { "SIN", HELP_CAT_MATH, "Function",
      "SIN(angle)",
      "Returns the sine of angle (in radians).",
      "IEEE 754 double precision.",
      "10 PRINT SIN(PI / 2)" },

    { "SLEEP", HELP_CAT_FLOW, "Statement",
      "SLEEP [seconds]",
      "Pauses execution for the requested time.",
      "Fractional seconds accepted.",
      "10 SLEEP 0.5" },

    { "SOUND", HELP_CAT_AUDIO, "Function",
      "X% = SOUND(mask, override, cycles, vol, period)",
      "Triggers a sound channel playback and returns assigned channel.",
      "Errata R-133: function syntax returning channel number. Query active state with INPLAY.",
      "10 C% = SOUND(1, 1, 10, 64, 428)" },

    { "SPACE$", HELP_CAT_STRING, "Function",
      "SPACE$(count)",
      "Returns a string containing count spaces.",
      "Useful for padding and alignment.",
      "10 S$ = SPACE$(12)" },

    { "SPC", HELP_CAT_IO, "Function",
      "SPC(count)",
      "Outputs count spaces inside a PRINT statement.",
      "Relative to current cursor column.",
      "10 PRINT \"A\"; SPC(4); \"B\"" },

    { "SQR", HELP_CAT_MATH, "Function",
      "SQR(x)",
      "Returns the square root of non-negative x.",
      "IEEE 754 double precision.",
      "10 PRINT SQR(2)" },

    { "SSHAPE", HELP_CAT_GFX, "Statement",
      "SSHAPE arr%, (x1,y1; x2,y2)",
      "Captures a rectangular pixel region into integer array arr%.",
      "Errata R-121: validates shape array dimensions. Draw back with GSHAPE.",
      "10 SSHAPE Spr%, (0,0; 15,15)" },

    { "STATUS", HELP_CAT_SYSTEM, "Function",
      "STATUS(n)",
      "Returns interpreter/device/window status code for slot n.",
      "0 indicates ready/OK.",
      "10 PRINT STATUS(0)" },

    { "STOP", HELP_CAT_FLOW, "Statement",
      "STOP",
      "Halts execution cleanly so variables can be inspected or resumed with CONT.",
      "Leaves files open.",
      "100 STOP" },

    { "STR$", HELP_CAT_STRING, "Function",
      "STR$(number)",
      "Converts a numeric expression to a string.",
      "Positive numbers carry a leading space.",
      "10 S$ = STR$(42)" },

    { "STRING$", HELP_CAT_STRING, "Function",
      "STRING$(count, char$ | code)",
      "Returns a string of count repeated characters.",
      "Accepts either ASCII code or 1-char string.",
      "10 PRINT STRING$(20, \"-\")" },

    { "SWAP", HELP_CAT_VARS, "Statement",
      "SWAP var1, var2",
      "Exchanges values of two scalar variables or array elements.",
      "Errata R-34: swaps individual array elements and rejects swapping whole arrays.",
      "10 SWAP A%(1), A%(2)" },

    { "SYNTAX", HELP_CAT_SYNTAX, "Syntax",
      "<lineno> stmt [: stmt ...] [' comment]",
      "Line-numbered MetaComCo ABasiC program syntax.",
      "Every program line starts with a positive integer line number. Use ':' to chain statements, 'REM' or \"'\" for comments, '?' as shorthand for PRINT, and 'HELP ERRATA' for Rev-A rules.",
      "10 A% = 5 : ? \"A=\"; A%  ' print value" },

    { "SYSTEM", HELP_CAT_SYSTEM, "Command",
      "SYSTEM",
      "Closes files and exits ABasiC back to AmigaDOS/CLI.",
      "In the IDE press Ctrl+Q to quit.",
      "SYSTEM" },

    { "TAB", HELP_CAT_IO, "Function",
      "TAB(col)",
      "Advances PRINT output to column col.",
      "Works with PRINT and PRINT #.",
      "10 PRINT \"Name\"; TAB(20); \"Value\"" },

    { "TAN", HELP_CAT_MATH, "Function",
      "TAN(angle)",
      "Returns the tangent of angle (in radians).",
      "Errata R-84: computed consistently as SIN(angle) / COS(angle).",
      "10 PRINT TAN(PI / 4)" },

    { "TRACE", HELP_CAT_SYSTEM, "Command",
      "TRACE [lineno]",
      "Enables line tracing (globally or on a specific line).",
      "Disable with UNTRACE or TROFF.",
      "TRACE 100" },

    { "TRANSLATE$", HELP_CAT_AUDIO, "Function",
      "TRANSLATE$(\"text\")",
      "Converts English text into Amiga narrator phoneme notation.",
      "Errata R-134: parenthesized function syntax. Uses Appendix D phoneme rules.",
      "10 P$ = TRANSLATE$(\"Hello Amiga\")" },

    { "TROFF", HELP_CAT_SYSTEM, "Command",
      "TROFF",
      "Disables execution tracing.",
      "Pairs with TRON.",
      "TROFF" },

    { "TRON", HELP_CAT_SYSTEM, "Command",
      "TRON",
      "Enables line-number tracing during execution.",
      "Disable with TROFF.",
      "TRON" },

    { "TYPES", HELP_CAT_SYNTAX, "Syntax",
      "% INTEGER (32b)  |  ! SINGLE (default)  |  # DOUBLE  |  $ STRING",
      "ABasiC variable types and suffix characters.",
      "Untyped variables default to single precision (!). Strings use a descriptor (+0 len, +2 ptr) up to 32,767 bytes (Errata R-148).",
      "10 N% = 68060 : P# = PI : T$ = \"OK\"" },

    { "UNBREAK", HELP_CAT_SYSTEM, "Command",
      "UNBREAK lineno",
      "Clears a line breakpoint set by BREAK.",
      "In the IDE press F9 to toggle.",
      "UNBREAK 120" },

    { "UNFOLLOW", HELP_CAT_SYSTEM, "Command",
      "UNFOLLOW [lineno]",
      "Clears FOLLOW flag on a line or all lines.",
      "Pairs with FOLLOW.",
      "UNFOLLOW 100" },

    { "UNTRACE", HELP_CAT_SYSTEM, "Command",
      "UNTRACE [lineno]",
      "Disables TRACE flag on a line or globally.",
      "Pairs with TRACE.",
      "UNTRACE 100" },

    { "VAL", HELP_CAT_STRING, "Function",
      "VAL(string$)",
      "Parses a numeric value from the start of string$.",
      "Returns 0 if non-numeric. Accepts &H/&O/&B prefixes.",
      "10 PRINT VAL(\"42.75\")" },

    { "VARPTR", HELP_CAT_SYSTEM, "Function",
      "VARPTR(variable)",
      "Returns the memory address of a variable or string descriptor.",
      "Errata R-148: string descriptor holds 2-byte length at +0 and data pointer at +2.",
      "10 P% = VARPTR(S$)" },

    { "VOLUME", HELP_CAT_AUDIO, "Statement",
      "VOLUME voice, level",
      "Sets volume level (0..64) for an audio voice.",
      "Pairs with WAVE, PERIOD, SOUND(), AUDIO.",
      "10 VOLUME 0, 64" },

    { "WAVE", HELP_CAT_AUDIO, "Statement",
      "WAVE voice, array%",
      "Loads a custom waveform sample table for audio voice 0..3.",
      "Pairs with SOUND(), VOLUME, PERIOD, AUDIO.",
      "10 WAVE 0, SinTbl%" },

    { "WEND", HELP_CAT_FLOW, "Statement",
      "WEND",
      "Closes a WHILE loop block.",
      "Pairs with WHILE condition.",
      "30 WEND" },

    { "WHILE", HELP_CAT_FLOW, "Statement",
      "WHILE cond ... WEND",
      "Repeats enclosed statements while cond is non-zero (true).",
      "Tested before each iteration.",
      "10 WHILE I < 5 : I = I + 1 : WEND" },

    { "WIDTH", HELP_CAT_IO, "Statement",
      "WIDTH columns",
      "Sets output column width for console/PRINT formatting.",
      "Typical Amiga values are 40 or 80.",
      "10 WIDTH 80" },

    { "WINDOW", HELP_CAT_GFX, "Statement",
      "WINDOW #n, x, y, w, h, \"title\"",
      "Opens or selects a graphics/text window on the active screen.",
      "Supports multiple logical windows (#1..#15).",
      "10 WINDOW #1, 0, 0, 320, 200, \"Demo\"" },

    { "WRITE #", HELP_CAT_IO, "Statement",
      "WRITE #filenum, expr1 [, expr2 ...]",
      "Writes comma-separated quoted CSV values to a sequential file.",
      "Readable directly via INPUT #.",
      "10 WRITE #1, \"AMIGA\", 68060" }
};

static const int g_entry_count = (int)(sizeof(g_entries) / sizeof(g_entries[0]));

int help_count(void)
{
    return g_entry_count;
}

const HelpEntry *help_get(int index)
{
    if (index < 0 || index >= g_entry_count) return NULL;
    return &g_entries[index];
}

const char *help_category_name(HelpCategory cat)
{
    if (cat < 0 || cat >= HELP_CAT_COUNT) return g_cat_names[0];
    return g_cat_names[cat];
}

const char *help_category_short(HelpCategory cat)
{
    if (cat < 0 || cat >= HELP_CAT_COUNT) return g_cat_short[0];
    return g_cat_short[cat];
}

static int ci_eq(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static int ci_prefix(const char *s, const char *pref)
{
    while (*pref) {
        if (!*s || toupper((unsigned char)*s) != toupper((unsigned char)*pref)) return 0;
        s++; pref++;
    }
    return 1;
}

static int ci_contains(const char *hay, const char *needle)
{
    size_t nlen;
    if (!hay || !needle) return 0;
    nlen = strlen(needle);
    if (nlen == 0) return 1;
    while (*hay) {
        size_t i = 0;
        while (i < nlen && hay[i] &&
               toupper((unsigned char)hay[i]) == toupper((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return 1;
        hay++;
    }
    return 0;
}

int help_category_from_name(const char *name)
{
    int i;
    if (!name || !*name) return -1;
    if (ci_eq(name, "ALL")) return HELP_CAT_ALL;
    for (i = 1; i < HELP_CAT_COUNT; ++i) {
        if (ci_eq(name, g_cat_short[i]) || ci_eq(name, g_cat_names[i])) return i;
    }
    if (ci_eq(name, "IO") || ci_eq(name, "FILE") || ci_eq(name, "FILES")) return HELP_CAT_IO;
    if (ci_eq(name, "GFX") || ci_eq(name, "GRAPHICS") || ci_eq(name, "WIN")) return HELP_CAT_GFX;
    if (ci_eq(name, "STR") || ci_eq(name, "STRINGS")) return HELP_CAT_STRING;
    if (ci_eq(name, "VAR") || ci_eq(name, "VARIABLES") || ci_eq(name, "ARRAYS")) return HELP_CAT_VARS;
    if (ci_eq(name, "SOUND") || ci_eq(name, "SPEECH")) return HELP_CAT_AUDIO;
    if (ci_eq(name, "DEBUG") || ci_eq(name, "SYS")) return HELP_CAT_SYSTEM;
    if (ci_eq(name, "IDE") || ci_eq(name, "OP") || ci_eq(name, "OPS")) return HELP_CAT_SYNTAX;
    return -1;
}

int help_filter(HelpCategory cat, const char *query, int *out_indices, int max_out)
{
    int i, n = 0;
    const char *q = query ? query : "";
    while (*q == ' ' || *q == '\t') q++;
    if (!out_indices || max_out <= 0) return 0;

    if (*q == '\0') {
        for (i = 0; i < g_entry_count && n < max_out; ++i) {
            if (cat == HELP_CAT_ALL || g_entries[i].cat == cat) {
                out_indices[n++] = i;
            }
        }
        return n;
    }

    /* Tier 1: exact name match */
    for (i = 0; i < g_entry_count && n < max_out; ++i) {
        if ((cat == HELP_CAT_ALL || g_entries[i].cat == cat) && ci_eq(g_entries[i].name, q)) {
            out_indices[n++] = i;
        }
    }
    /* Tier 2: name prefix match */
    for (i = 0; i < g_entry_count && n < max_out; ++i) {
        if ((cat == HELP_CAT_ALL || g_entries[i].cat == cat) &&
            !ci_eq(g_entries[i].name, q) && ci_prefix(g_entries[i].name, q)) {
            out_indices[n++] = i;
        }
    }
    /* Tier 3: substring match in name, syntax, summary, or kind */
    for (i = 0; i < g_entry_count && n < max_out; ++i) {
        if ((cat == HELP_CAT_ALL || g_entries[i].cat == cat) &&
            !ci_prefix(g_entries[i].name, q) &&
            (ci_contains(g_entries[i].name, q) ||
             ci_contains(g_entries[i].syntax, q) ||
             ci_contains(g_entries[i].summary, q) ||
             ci_contains(g_entries[i].kind, q))) {
            out_indices[n++] = i;
        }
    }
    return n;
}

int help_find_topic(const char *word)
{
    char tmp[64];
    size_t len;
    int i;
    if (!word) return -1;
    while (*word == ' ' || *word == '\t' || *word == '"') word++;
    len = strlen(word);
    while (len > 0 && (word[len - 1] == ' ' || word[len - 1] == '\t' ||
                       word[len - 1] == '"' || word[len - 1] == '\r' || word[len - 1] == '\n')) {
        len--;
    }
    if (len == 0) return -1;
    if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
    memcpy(tmp, word, len);
    tmp[len] = '\0';

    /* 1. Exact match */
    for (i = 0; i < g_entry_count; ++i) {
        if (ci_eq(g_entries[i].name, tmp)) return i;
    }
    /* 2. Match without trailing # (e.g. RGET# -> RGET #) */
    if (len > 1 && tmp[len - 1] == '#') {
        char spaced[68];
        tmp[len - 1] = '\0';
        snprintf(spaced, sizeof(spaced), "%s #", tmp);
        for (i = 0; i < g_entry_count; ++i) {
            if (ci_eq(g_entries[i].name, spaced)) return i;
        }
        for (i = 0; i < g_entry_count; ++i) {
            if (ci_eq(g_entries[i].name, tmp)) return i;
        }
        tmp[len - 1] = '#';
    }
    /* 3. Prefix match */
    for (i = 0; i < g_entry_count; ++i) {
        if (ci_prefix(g_entries[i].name, tmp)) return i;
    }
    return -1;
}

static int is_help_word_char(unsigned char ch)
{
    return isalnum(ch) || ch == '_' || ch == '$' || ch == '.' ||
           ch == '%' || ch == '&' || ch == '!' || ch == '#';
}

void help_extract_word_at(const char *line, int col, char *out, size_t cap)
{
    int len, pos, start, end;
    size_t n;
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!line || !*line) return;
    len = (int)strlen(line);
    if (col < 0) col = 0;
    if (col > len) col = len;

    pos = col;
    if (pos == len || !is_help_word_char((unsigned char)line[pos])) {
        if (pos > 0 && is_help_word_char((unsigned char)line[pos - 1])) {
            pos--;
        } else {
            return;
        }
    }
    start = pos;
    while (start > 0 && is_help_word_char((unsigned char)line[start - 1])) start--;
    end = pos + 1;
    while (end < len && is_help_word_char((unsigned char)line[end])) end++;
    while (end > start && line[end - 1] == '.') end--;

    n = (size_t)(end - start);
    if (n >= cap) n = cap - 1;
    memcpy(out, line + start, n);
    out[n] = '\0';
}

void help_format_entry(const HelpEntry *e, char *out, size_t cap)
{
    if (!e || !out || cap == 0) return;
    snprintf(out, cap,
             "%s [%s / %s]\n"
             "  Syntax:  %s\n"
             "  Summary: %s\n"
             "  Notes:   %s\n"
             "  Example: %s\n",
             e->name, e->kind, help_category_short(e->cat),
             e->syntax, e->summary, e->details, e->example);
}
