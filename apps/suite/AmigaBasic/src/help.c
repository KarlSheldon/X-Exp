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
    "Graphics & BOBs",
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
    { "$INCLUDE", HELP_CAT_SYNTAX, "Syntax",
      "REM $INCLUDE: \"filename\"",
      "Includes another BASIC source file at load/compile time.",
      "HiSoft extension. Supports nested includes up to depth 8. Relative paths resolve from the current program directory.",
      "REM $INCLUDE: \"lib/helpers.bas\"" },

    { "ABS", HELP_CAT_MATH, "Function",
      "ABS(number)",
      "Returns the absolute (non-negative) value of a numeric expression.",
      "Preserves numeric type sign magnitude for integer, long, single, and double expressions.",
      "PRINT ABS(-42.5)  ' -> 42.5" },

    { "AREA", HELP_CAT_GFX, "Statement",
      "AREA [STEP] (x, y)",
      "Adds a vertex to the polygon area buffer for AREAFILL.",
      "Supports up to 256 vertices. Use STEP for coordinates relative to the last point.",
      "AREA (100,50) : AREA (140,120) : AREA (60,120) : AREAFILL" },

    { "AREAFILL", HELP_CAT_GFX, "Statement",
      "AREAFILL [mode]",
      "Draws and fills the polygon defined by AREA statements.",
      "mode 0 fills with current foreground pen (or PATTERN); mode 1 uses XOR/invert fill. Clears the vertex buffer afterward.",
      "AREAFILL 0" },

    { "ASC", HELP_CAT_STRING, "Function",
      "ASC(string$)",
      "Returns the ASCII code (0..255) of the first character in string$.",
      "Raises an error if string$ is empty.",
      "PRINT ASC(\"A\")  ' -> 65" },

    { "ATN", HELP_CAT_MATH, "Function",
      "ATN(x)",
      "Returns the arctangent of x in radians (-PI/2 to PI/2).",
      "68060-safe IEEE 754 polynomial implementation in math68060.c (no trapping 68881 FATAN opcode).",
      "PI# = 4# * ATN(1#)" },

    { "BEEP", HELP_CAT_AUDIO, "Statement",
      "BEEP",
      "Plays a short 880 Hz alert chime (~120 ms) via AHI audio.",
      "Synthesizes 16-bit 22,050 Hz PCM redirected to ahi.device v4+ unit 0. Returns cleanly if AHI is absent.",
      "IF ErrFlag THEN BEEP" },

    { "BREAK", HELP_CAT_SYSTEM, "Statement",
      "BREAK ON | OFF | STOP",
      "Enables, disables, or suspends Ctrl+C / break trapping.",
      "In the IDE, use Ctrl+B or Run -> Toggle Break to set line breakpoints.",
      "BREAK ON" },

    { "CALL", HELP_CAT_FLOW, "Statement",
      "CALL subname[(arg1, arg2, ...)]",
      "Invokes a user-defined SUB procedure.",
      "The CALL keyword is optional; bare 'subname arg1, arg2' also works. Lvalue arguments pass by reference.",
      "CALL DrawBox(10, 10, 100, 60)" },

    { "CDBL", HELP_CAT_MATH, "Function",
      "CDBL(x)",
      "Converts a numeric expression to 64-bit IEEE double precision (#).",
      "Provides ~15-17 significant digits.",
      "PRINT CDBL(1) / 3#" },

    { "CHDIR", HELP_CAT_IO, "Command",
      "CHDIR path$",
      "Changes the current working directory for file operations.",
      "Accepts AmigaDOS paths (e.g., \"RAM:\", \"DH0:Basic\") or host paths.",
      "CHDIR \"examples\"" },

    { "CHR$", HELP_CAT_STRING, "Function",
      "CHR$(code)",
      "Returns a single-character string with ASCII code (0..255).",
      "Inverse of ASC(). Useful for control codes and quotes (CHR$(34)).",
      "PRINT CHR$(34) + \"Hi\" + CHR$(34)" },

    { "CINT", HELP_CAT_MATH, "Function",
      "CINT(x)",
      "Rounds a numeric expression to a 16-bit signed integer (%).",
      "Range is -32768 to 32767. Compare INT() (floor) and FIX() (truncate).",
      "N% = CINT(3.7)  ' -> 4" },

    { "CIRCLE", HELP_CAT_GFX, "Statement",
      "CIRCLE [STEP] (x, y), radius [, color [, start, end [, aspect]]]",
      "Draws a circle, arc, or ellipse on the active screen/window.",
      "Angles are in radians. aspect adjusts vertical-to-horizontal ratio (1.0 = round circle).",
      "CIRCLE (160, 100), 50, 3" },

    { "CLEAR", HELP_CAT_VARS, "Command",
      "CLEAR [, stack]",
      "Clears all variables, arrays, and closes open files.",
      "Resets program state without erasing the program text in memory.",
      "CLEAR" },

    { "CLNG", HELP_CAT_MATH, "Function",
      "CLNG(x)",
      "Rounds a numeric expression to a 32-bit signed long integer (&).",
      "Range is -2147483648 to 2147483647. HiSoft / AmigaBASIC extension.",
      "Big& = CLNG(123456.8)" },

    { "CLOSE", HELP_CAT_IO, "Statement",
      "CLOSE [[#]n [, [#]m ...]]",
      "Closes specified open file channel(s), or all files if omitted.",
      "Always close files after writing to flush buffered data.",
      "CLOSE #1, #2" },

    { "CLS", HELP_CAT_IO, "Statement",
      "CLS",
      "Clears the active text or graphics output window and homes cursor.",
      "Uses the current background color set by COLOR.",
      "COLOR 2, 1 : CLS" },

    { "COLOR", HELP_CAT_GFX, "Statement",
      "COLOR fg [, bg]",
      "Sets the foreground and optional background pen indices.",
      "Affects subsequent PRINT text and default drawing colors.",
      "COLOR 1, 0" },

    { "COMMAND$", HELP_CAT_STRING, "Function",
      "COMMAND$",
      "Returns the command-line arguments passed after the program name.",
      "HiSoft extension. Arguments are joined with single spaces.",
      "PRINT \"Args: \"; COMMAND$" },

    { "COMMON", HELP_CAT_VARS, "Statement",
      "COMMON varlist",
      "Declares variables shared across modules or global scope.",
      "Use SHARED inside a SUB/FUNCTION to access global variables directly.",
      "COMMON Score&, Level%" },

    { "CONST", HELP_CAT_VARS, "Statement",
      "CONST name = expr [, name2 = expr2 ...]",
      "Declares one or more named read-only constants.",
      "HiSoft extension. Constants cannot be reassigned after definition.",
      "CONST PI# = 3.14159265358979#" },

    { "CONT", HELP_CAT_FLOW, "Command",
      "CONT",
      "Resumes program execution after STOP, break, or breakpoint.",
      "Continues from the next statement after the pause point.",
      "CONT" },

    { "COS", HELP_CAT_MATH, "Function",
      "COS(angle)",
      "Returns the cosine of angle (in radians).",
      "68060-safe IEEE 754 polynomial implementation in math68060.c (zero trapping 68881 FCOS opcode).",
      "X = COS(0)  ' -> 1" },

    { "CSNG", HELP_CAT_MATH, "Function",
      "CSNG(x)",
      "Converts a numeric expression to 32-bit IEEE single precision (!).",
      "Provides ~7 significant digits. Single is the default untyped variable type.",
      "S! = CSNG(1.23456789#)" },

    { "CSRLIN", HELP_CAT_IO, "Function",
      "CSRLIN",
      "Returns the current 1-based text cursor row in the output window.",
      "Pairs with POS(0) for cursor column tracking.",
      "PRINT \"Row:\"; CSRLIN; \"Col:\"; POS(0)" },

    { "CVD", HELP_CAT_STRING, "Function",
      "CVD(8-byte-str$)",
      "Decodes an 8-byte big-endian IEEE double string to DOUBLE (#).",
      "Inverse of MKD$(). Uses Motorola 68k big-endian byte order for binary/random files.",
      "D# = CVD(FieldBuf$)" },

    { "CVI", HELP_CAT_STRING, "Function",
      "CVI(2-byte-str$)",
      "Decodes a 2-byte big-endian string to 16-bit INTEGER (%).",
      "Inverse of MKI$(). Used with FIELD/GET # random-access records.",
      "N% = CVI(NumField$)" },

    { "CVL", HELP_CAT_STRING, "Function",
      "CVL(4-byte-str$)",
      "Decodes a 4-byte big-endian string to 32-bit LONG (&).",
      "Inverse of MKL$(). HiSoft extension.",
      "L& = CVL(LongField$)" },

    { "CVS", HELP_CAT_STRING, "Function",
      "CVS(4-byte-str$)",
      "Decodes a 4-byte big-endian IEEE single string to SINGLE (!).",
      "Inverse of MKS$().",
      "S! = CVS(SngField$)" },

    { "DATA", HELP_CAT_VARS, "Statement",
      "DATA const1 [, const2, ...]",
      "Stores inline numeric or string constants to be read by READ.",
      "Strings without spaces/commas may be unquoted; use quotes for commas or leading spaces.",
      "DATA 10, 20, \"Amiga\", 68060" },

    { "DATE$", HELP_CAT_STRING, "Function",
      "DATE$",
      "Returns the current system date formatted as MM-DD-YYYY.",
      "Pairs with TIME$ and TIMER.",
      "PRINT \"Today: \"; DATE$" },

    { "DECLARE", HELP_CAT_FLOW, "Statement",
      "DECLARE SUB|FUNCTION name[(params)]",
      "Forward-declares a SUB or FUNCTION signature.",
      "Useful for documenting interfaces or declaring procedures before use.",
      "DECLARE FUNCTION Add&(A&, B&)" },

    { "DEF FN", HELP_CAT_VARS, "Statement",
      "DEF FNname[(param1, ...)] = expression",
      "Defines a single-line user function callable as FNname(args).",
      "Parameters are local to the expression evaluation.",
      "DEF FNSq(X) = X * X : PRINT FNSq(7)" },

    { "DEFDBL", HELP_CAT_VARS, "Statement",
      "DEFDBL letter[-letter] [, ...]",
      "Sets default type of untyped variables starting with letter(s) to DOUBLE (#).",
      "Explicit type suffixes (%, &, !, #, $) always override DEF* defaults.",
      "DEFDBL A-H, O-Z" },

    { "DEFINT", HELP_CAT_VARS, "Statement",
      "DEFINT letter[-letter] [, ...]",
      "Sets default type of untyped variables starting with letter(s) to INTEGER (%).",
      "Improves loop readability and keeps counters 16-bit signed.",
      "DEFINT I-N" },

    { "DEFLNG", HELP_CAT_VARS, "Statement",
      "DEFLNG letter[-letter] [, ...]",
      "Sets default type of untyped variables starting with letter(s) to LONG (&).",
      "HiSoft extension for 32-bit signed integer defaults.",
      "DEFLNG L-M" },

    { "DEFSNG", HELP_CAT_VARS, "Statement",
      "DEFSNG letter[-letter] [, ...]",
      "Sets default type of untyped variables starting with letter(s) to SINGLE (!).",
      "SINGLE is the built-in default for all letters A-Z.",
      "DEFSNG A-Z" },

    { "DEFSTR", HELP_CAT_VARS, "Statement",
      "DEFSTR letter[-letter] [, ...]",
      "Sets default type of untyped variables starting with letter(s) to STRING ($).",
      "Applies to any variable without an explicit suffix.",
      "DEFSTR S-T" },

    { "DIM", HELP_CAT_VARS, "Statement",
      "DIM name([lb TO] ub [, ...]) [AS type]",
      "Declares and allocates scalar or multi-dimensional arrays.",
      "Supports HiSoft 'lb TO ub' bounds and optional AS INTEGER|LONG|SINGLE|DOUBLE|STRING.",
      "DIM Grid%(1 TO 10, 1 TO 10)" },

    { "DO", HELP_CAT_FLOW, "Statement",
      "DO [WHILE|UNTIL cond] ... LOOP [WHILE|UNTIL cond]",
      "Starts a structured loop with optional top or bottom condition.",
      "HiSoft/modern BASIC loop. Use EXIT DO to break out early.",
      "I = 0 : DO : I = I + 1 : LOOP UNTIL I = 5" },

    { "END", HELP_CAT_FLOW, "Statement",
      "END [IF | SELECT | SUB | FUNCTION]",
      "Terminates program execution or closes a structured block.",
      "Bare END stops the program and closes open files cleanly.",
      "END" },

    { "EOF", HELP_CAT_IO, "Function",
      "EOF(filenum)",
      "Returns -1 (true) when at end of file #filenum, else 0.",
      "Always check EOF(n) before INPUT # or LINE INPUT # in a read loop.",
      "WHILE NOT EOF(1) : LINE INPUT #1, L$ : WEND" },

    { "ERASE", HELP_CAT_VARS, "Statement",
      "ERASE arr1 [, arr2, ...]",
      "Removes one or more arrays and frees their storage.",
      "Arrays may be re-dimensioned with DIM after ERASE.",
      "ERASE TempBuf%" },

    { "ERL", HELP_CAT_SYSTEM, "Function",
      "ERL",
      "Returns the line number/index where the most recent error occurred.",
      "Use inside an ON ERROR handler together with ERR.",
      "PRINT \"Error\"; ERR; \"at line\"; ERL" },

    { "ERR", HELP_CAT_SYSTEM, "Function",
      "ERR",
      "Returns the numeric error code of the most recent runtime error.",
      "Cleared to 0 after RESUME.",
      "IF ERR = 53 THEN PRINT \"File not found\"" },

    { "ERROR", HELP_CAT_FLOW, "Statement",
      "ERROR errcode",
      "Raises a runtime error with the given numeric code.",
      "Triggers the active ON ERROR handler if set, or halts with a diagnostic.",
      "ERROR 5" },

    { "EXIT", HELP_CAT_FLOW, "Statement",
      "EXIT SUB | FUNCTION | FOR | DO",
      "Exits immediately from the innermost enclosing procedure or loop.",
      "HiSoft extension for clean structured early returns.",
      "IF X < 0 THEN EXIT FUNCTION" },

    { "EXP", HELP_CAT_MATH, "Function",
      "EXP(x)",
      "Returns e raised to the power x (e^x).",
      "68060-safe IEEE 754 implementation in math68060.c (no trapping 68881 FETOX opcode).",
      "PRINT EXP(1#)  ' -> 2.71828182845905" },

    { "FIELD", HELP_CAT_IO, "Statement",
      "FIELD #n, width AS var$ [, width2 AS var2$ ...]",
      "Maps fixed-width string variables into a random-access file buffer.",
      "Populate fields with LSET/RSET before PUT #, read after GET #.",
      "FIELD #1, 16 AS Name$, 4 AS Score$" },

    { "FILES", HELP_CAT_IO, "Command",
      "FILES [path$]",
      "Lists files and directories in the current or specified directory.",
      "Equivalent to AmigaDOS DIR for quick inspection from Immediate mode.",
      "FILES \"examples\"" },

    { "FIX", HELP_CAT_MATH, "Function",
      "FIX(x)",
      "Truncates x toward zero by removing the fractional part.",
      "Differs from INT() for negative numbers: FIX(-3.7) = -3, INT(-3.7) = -4.",
      "PRINT FIX(-3.7)  ' -> -3" },

    { "FOR", HELP_CAT_FLOW, "Statement",
      "FOR var = start TO end [STEP inc] ... NEXT [var]",
      "Repeats a block while incrementing var from start to end.",
      "STEP defaults to 1 and may be negative or fractional.",
      "FOR I = 1 TO 10 STEP 2 : PRINT I : NEXT I" },

    { "FRE", HELP_CAT_SYSTEM, "Function",
      "FRE(x)",
      "Returns approximate available free memory in bytes.",
      "On AmigaOS queries Exec AvailMem(MEMF_ANY); on host returns a nominal pool size.",
      "PRINT \"Free:\"; FRE(0); \"bytes\"" },

    { "FUNCTION", HELP_CAT_FLOW, "Statement",
      "FUNCTION name[(params)] ... name = val ... END FUNCTION",
      "Defines a user function that returns a value via its own name.",
      "Use suffix on name for return type (e.g., Fact#). Supports recursion and EXIT FUNCTION.",
      "FUNCTION Add&(A&, B&) : Add& = A& + B& : END FUNCTION" },

    { "GET", HELP_CAT_GFX, "Statement",
      "GET (x1, y1)-(x2, y2), array%",
      "Captures a rectangular pixel region into an integer array (BOB/sprite).",
      "Used with PUT (x,y), array% or OBJECT.SHAPE.",
      "GET (0,0)-(15,15), Sprite%" },

    { "GET #", HELP_CAT_IO, "Statement",
      "GET #filenum [, record]",
      "Reads a fixed-length record from a RANDOM-access file into FIELD buffers.",
      "Records are 1-based. Omitting record reads the next sequential record.",
      "GET #1, 3" },

    { "GITHUB", HELP_CAT_SYNTAX, "IDE",
      "Menu: GitHub  |  Ctrl+K Config  Ctrl+G Pull  Ctrl+P Push",
      "Built-in GitHub REST API v3 client inside the IDE.",
      "Uses AmiSSL v5/v4 + bsdsocket.library v4+ lazily on Amiga (curl on host). Reads GITHUB_TOKEN/GH_TOKEN or ENVARC:AmigaBasic_github.cfg.",
      "Ctrl+K -> set owner/repo, branch, PAT -> Ctrl+G browse/pull" },

    { "GOSUB", HELP_CAT_FLOW, "Statement",
      "GOSUB target",
      "Calls a subroutine at a line number or label; return with RETURN.",
      "Prefer SUB/FUNCTION for new structured code with local variables.",
      "GOSUB InitScreen" },

    { "GOTO", HELP_CAT_FLOW, "Statement",
      "GOTO target",
      "Transfers control unconditionally to a label or line number.",
      "Labels are identifiers followed by a colon (e.g., LoopStart:).",
      "GOTO Done" },

    { "HELP", HELP_CAT_IO, "Command",
      "HELP [topic | category | ALL]",
      "Displays online help for commands, functions, operators, and syntax.",
      "In the IDE press F1 or the Amiga Help key for the searchable browser. In Immediate mode type HELP CIRCLE, HELP GFX, or HELP ALL.",
      "HELP SELECT CASE" },

    { "HEX$", HELP_CAT_STRING, "Function",
      "HEX$(n)",
      "Converts a numeric integer value to an uppercase hexadecimal string.",
      "Use &H prefix to write hexadecimal literals in source code.",
      "PRINT HEX$(255)  ' -> \"FF\"" },

    { "IDE KEYS", HELP_CAT_SYNTAX, "IDE",
      "F1/Help  F5  F6  F8  F10  Tab  Ctrl+N/O/S/F/B/G/P/K/T/X/C/V/Q",
      "Summary of AmigaBasic native IDE keyboard shortcuts.",
      "F1/Help: Online Help  F5: Run  F6: Vars  F8: Step  F10: Output  Tab: List/Ok  Ctrl+B: Break  Ctrl+F: Find  Ctrl+T: Theme  Ctrl+G/P/K: GitHub.",
      "Press F1 on any keyword in the editor for instant help" },

    { "IF", HELP_CAT_FLOW, "Statement",
      "IF cond THEN stmt [ELSE stmt]  |  IF cond THEN ... ELSEIF ... ELSE ... END IF",
      "Conditionally executes statements based on a boolean expression.",
      "Supports both single-line IF and multi-line block IF/ELSEIF/ELSE/END IF.",
      "IF X > 0 THEN PRINT \"Pos\" ELSE PRINT \"Non-pos\"" },

    { "INKEY$", HELP_CAT_IO, "Function",
      "INKEY$",
      "Reads a pending keystroke without blocking; returns \"\" if none.",
      "Useful in interactive loops and games.",
      "K$ = INKEY$" },

    { "INPUT", HELP_CAT_IO, "Statement",
      "INPUT [;][\"prompt\";] var1 [, var2 ...]",
      "Reads comma-separated values from the console into variables.",
      "Trailing ';' prints '?' prompt; ',' suppresses the '?'.",
      "INPUT \"Name? \", User$" },

    { "INPUT #", HELP_CAT_IO, "Statement",
      "INPUT #filenum, var1 [, var2 ...]",
      "Reads comma- or line-delimited values from a sequential file.",
      "Use LINE INPUT # to read a whole line including commas.",
      "INPUT #1, Item$, Qty%" },

    { "INPUT$", HELP_CAT_IO, "Function",
      "INPUT$(count [, [#]filenum])",
      "Reads exactly count raw characters from console or an open file.",
      "Preserves whitespace, commas, and line endings.",
      "Chunk$ = INPUT$(16, #1)" },

    { "INSTR", HELP_CAT_STRING, "Function",
      "INSTR([start,] haystack$, needle$)",
      "Returns the 1-based position of needle$ inside haystack$, or 0.",
      "Optional start sets the 1-based character offset to begin searching.",
      "PRINT INSTR(\"AmigaBasic\", \"Basic\")  ' -> 6" },

    { "INT", HELP_CAT_MATH, "Function",
      "INT(x)",
      "Returns the largest integer less than or equal to x (floor).",
      "INT(-3.2) = -4. Compare FIX(-3.2) = -3 and CINT(-3.2) = -3.",
      "PRINT INT(3.9)  ' -> 3" },

    { "KILL", HELP_CAT_IO, "Command",
      "KILL filename$",
      "Deletes a file from disk.",
      "Does not prompt for confirmation; ensure the file is closed first.",
      "KILL \"temp.dat\"" },

    { "LBOUND", HELP_CAT_VARS, "Function",
      "LBOUND(array [, dimension])",
      "Returns the lower bound of an array dimension (1-based dim).",
      "HiSoft extension; pairs with UBOUND().",
      "FOR I = LBOUND(A) TO UBOUND(A)" },

    { "LCASE$", HELP_CAT_STRING, "Function",
      "LCASE$(string$)",
      "Returns a copy of string$ with ASCII letters converted to lowercase.",
      "HiSoft extension; pairs with UCASE$().",
      "PRINT LCASE$(\"AMIGA\")  ' -> \"amiga\"" },

    { "LEFT$", HELP_CAT_STRING, "Function",
      "LEFT$(string$, count)",
      "Returns the leftmost count characters of string$.",
      "If count >= LEN(string$), returns the full string.",
      "PRINT LEFT$(\"AmigaOS\", 5)  ' -> \"Amiga\"" },

    { "LEN", HELP_CAT_STRING, "Function",
      "LEN(string$)",
      "Returns the length of string$ in characters/bytes.",
      "Empty string \"\" has length 0.",
      "PRINT LEN(\"68060\")  ' -> 5" },

    { "LET", HELP_CAT_VARS, "Statement",
      "[LET] variable = expression",
      "Assigns the value of an expression to a variable or array element.",
      "The LET keyword is optional in all assignments.",
      "LET X = 42" },

    { "LIBRARY", HELP_CAT_SYSTEM, "Statement",
      "LIBRARY name$ | LIBRARY CLOSE",
      "Opens or closes an AmigaOS shared library reference.",
      "Opens cleanly on AmigaOS; dynamic stub invocation is not executed in this build.",
      "LIBRARY \"version.library\"" },

    { "LINE", HELP_CAT_GFX, "Statement",
      "LINE [[STEP](x1,y1)]-[STEP](x2,y2) [, color [, B | BF]]",
      "Draws a line, hollow box (B), or filled box (BF).",
      "Omitting the first coordinate continues from the last graphics cursor.",
      "LINE (20,20)-(120,80), 4, BF" },

    { "LINE INPUT", HELP_CAT_IO, "Statement",
      "LINE INPUT [\"prompt\";] strvar$",
      "Reads an entire line of text including commas and quotes.",
      "Does not trim leading spaces or stop at commas.",
      "LINE INPUT \"Note: \", Note$" },

    { "LINE INPUT #", HELP_CAT_IO, "Statement",
      "LINE INPUT #filenum, strvar$",
      "Reads one full line (up to CR/LF) from a sequential file.",
      "Use inside a WHILE NOT EOF(n) loop.",
      "LINE INPUT #1, TextLine$" },

    { "LIST", HELP_CAT_IO, "Command",
      "LIST",
      "Displays the current program listing in the console/output.",
      "In the IDE, the full program is always visible in the List window.",
      "LIST" },

    { "LITERALS", HELP_CAT_SYNTAX, "Syntax",
      "Decimal  |  &Hhex  |  &Ooct  |  &Bbin  |  \"strings\"  |  1.2D+5",
      "Numeric and string literal formats supported by AmigaBasic.",
      "Suffixes %, &, !, #, $ force literal type. Use ' or REM for comments and : to separate statements on one line.",
      "Mask% = &HFF00 : Big# = 3.14159265358979#" },

    { "LOAD", HELP_CAT_IO, "Command",
      "LOAD filename$",
      "Clears the current program and loads filename$ from disk.",
      "Use MERGE to combine another file into the current program.",
      "LOAD \"examples/hello.bas\"" },

    { "LOC", HELP_CAT_IO, "Function",
      "LOC(filenum)",
      "Returns the current read/write position or record index of #filenum.",
      "For RANDOM files returns last record accessed; for sequential returns byte offset.",
      "PRINT LOC(1)" },

    { "LOCATE", HELP_CAT_IO, "Statement",
      "LOCATE row, col",
      "Moves the text cursor to 1-based row and column in the output window.",
      "Subsequent PRINT output begins at the new position.",
      "LOCATE 5, 10 : PRINT \"Ready\"" },

    { "LOF", HELP_CAT_IO, "Function",
      "LOF(filenum)",
      "Returns the total length in bytes of open file #filenum.",
      "Useful for sizing buffers or computing record counts (LOF(1) / RecLen).",
      "PRINT \"Bytes:\"; LOF(1)" },

    { "LOG", HELP_CAT_MATH, "Function",
      "LOG(x)",
      "Returns the natural logarithm (base e) of positive x.",
      "68060-safe IEEE 754 implementation in math68060.c (no trapping 68881 FLOGN opcode).",
      "PRINT LOG(EXP(2))  ' -> 2" },

    { "LOG10", HELP_CAT_MATH, "Function",
      "LOG10(x)",
      "Returns the base-10 logarithm of positive x.",
      "68060-safe IEEE 754 implementation in math68060.c (no trapping 68881 FLOG10 opcode).",
      "PRINT LOG10(1000)  ' -> 3" },

    { "LOOP", HELP_CAT_FLOW, "Statement",
      "LOOP [WHILE|UNTIL cond]",
      "Closes a DO loop block, optionally testing a bottom condition.",
      "Pairs with DO [WHILE|UNTIL cond].",
      "DO : X = X + 1 : LOOP WHILE X < 10" },

    { "LSET", HELP_CAT_IO, "Statement",
      "LSET fieldvar$ = expr$",
      "Left-justifies expr$ into a fixed-width FIELD string variable.",
      "Pads on the right with spaces or truncates to preserve buffer width.",
      "LSET Name$ = \"Amiga\"" },

    { "LTRIM$", HELP_CAT_STRING, "Function",
      "LTRIM$(string$)",
      "Removes leading space characters from string$.",
      "HiSoft extension; pairs with RTRIM$().",
      "PRINT LTRIM$(\"   Hi\")  ' -> \"Hi\"" },

    { "MENU", HELP_CAT_GFX, "Statement",
      "MENU menuid, itemid, state [, title$]",
      "Configures or queries Amiga Intuition pull-down menu state.",
      "MENU(0) / MENU(1) return the last selected menu and item ID.",
      "MENU 1, 1, 1, \"Start\"" },

    { "MERGE", HELP_CAT_IO, "Command",
      "MERGE filename$",
      "Appends lines from filename$ into the currently loaded program.",
      "Unlike LOAD, existing lines are preserved.",
      "MERGE \"helpers.bas\"" },

    { "MID$", HELP_CAT_STRING, "Function",
      "MID$(s$, start [, len])  |  MID$(var$, start [, len]) = r$",
      "Extracts a substring or replaces characters in-place.",
      "start is 1-based. Omitting len takes through the end of string$.",
      "A$ = \"Amiga\" : MID$(A$, 2, 1) = \"M\"" },

    { "MKD$", HELP_CAT_STRING, "Function",
      "MKD$(double#)",
      "Packs a 64-bit IEEE double into an 8-byte big-endian string.",
      "Inverse of CVD(). Motorola 68k byte order for RANDOM/binary files.",
      "LSET Rec$ = MKD$(3.14159#)" },

    { "MKI$", HELP_CAT_STRING, "Function",
      "MKI$(int%)",
      "Packs a 16-bit integer into a 2-byte big-endian string.",
      "Inverse of CVI().",
      "LSET Id$ = MKI$(100)" },

    { "MKL$", HELP_CAT_STRING, "Function",
      "MKL$(long&)",
      "Packs a 32-bit long integer into a 4-byte big-endian string.",
      "Inverse of CVL(). HiSoft extension.",
      "LSET Off$ = MKL$(65536)" },

    { "MKS$", HELP_CAT_STRING, "Function",
      "MKS$(single!)",
      "Packs a 32-bit IEEE single into a 4-byte big-endian string.",
      "Inverse of CVS().",
      "LSET Val$ = MKS$(1.5!)" },

    { "MOD", HELP_CAT_MATH, "Operator",
      "a MOD b",
      "Returns the integer remainder of a divided by b.",
      "Evaluates lower than * and / and higher than + and -.",
      "PRINT 17 MOD 5  ' -> 2" },

    { "MOUSE", HELP_CAT_GFX, "Function",
      "MOUSE(n)  |  MOUSE ON | OFF | STOP",
      "Reads mouse button/position status or controls mouse events.",
      "MOUSE(0): button state; MOUSE(1)/(2): current X/Y coordinates.",
      "MX = MOUSE(1) : MY = MOUSE(2)" },

    { "NAME", HELP_CAT_IO, "Command",
      "NAME oldpath$ AS newpath$",
      "Renames or moves a file on disk.",
      "Both arguments are string expressions. Ensure the file is closed.",
      "NAME \"old.bas\" AS \"new.bas\"" },

    { "NEW", HELP_CAT_IO, "Command",
      "NEW",
      "Clears the current program, all variables, and closes all files.",
      "In the IDE, equivalent to Project -> New (Ctrl+N).",
      "NEW" },

    { "NEXT", HELP_CAT_FLOW, "Statement",
      "NEXT [var [, var2 ...]]",
      "Ends a FOR loop and advances the loop counter by STEP.",
      "Naming the variable is recommended for clarity.",
      "FOR I = 1 TO 3 : NEXT I" },

    { "OBJECT.AX", HELP_CAT_GFX, "Statement",
      "OBJECT.AX id, accel",
      "Sets horizontal acceleration for BOB object id.",
      "Updated automatically while OBJECT.START is active.",
      "OBJECT.AX 1, 0.2" },

    { "OBJECT.AY", HELP_CAT_GFX, "Statement",
      "OBJECT.AY id, accel",
      "Sets vertical acceleration (e.g., gravity) for BOB object id.",
      "Updated automatically while OBJECT.START is active.",
      "OBJECT.AY 1, 0.5" },

    { "OBJECT.CLIP", HELP_CAT_GFX, "Statement",
      "OBJECT.CLIP (x1, y1)-(x2, y2)",
      "Sets the clipping rectangle for BOB objects.",
      "Accepted for AmigaBASIC compatibility.",
      "OBJECT.CLIP (0,0)-(319,199)" },

    { "OBJECT.CLOSE", HELP_CAT_GFX, "Statement",
      "OBJECT.CLOSE [id]",
      "Closes and releases BOB object id (or all objects if omitted).",
      "Restores background and frees sprite pixel buffers.",
      "OBJECT.CLOSE 1" },

    { "OBJECT.HIT", HELP_CAT_GFX, "Function",
      "OBJECT.HIT(id)",
      "Returns the ID of another BOB colliding with object id, or 0.",
      "Uses axis-aligned bounding-box intersection.",
      "H% = OBJECT.HIT(1)" },

    { "OBJECT.OFF", HELP_CAT_GFX, "Statement",
      "OBJECT.OFF [id]",
      "Hides BOB object id (or all objects) without deleting its shape.",
      "Use OBJECT.ON id to display it again.",
      "OBJECT.OFF 1" },

    { "OBJECT.ON", HELP_CAT_GFX, "Statement",
      "OBJECT.ON [id]",
      "Makes BOB object id visible and draws it at (OBJECT.X, OBJECT.Y).",
      "Requires OBJECT.SHAPE to be assigned first.",
      "OBJECT.ON 1" },

    { "OBJECT.PLANES", HELP_CAT_GFX, "Statement",
      "OBJECT.PLANES id, mask",
      "Sets bitplane mask metadata for BOB object id.",
      "Accepted for AmigaBASIC compatibility.",
      "OBJECT.PLANES 1, 15" },

    { "OBJECT.PRIORITY", HELP_CAT_GFX, "Statement",
      "OBJECT.PRIORITY id, prio",
      "Sets drawing priority order for BOB object id.",
      "Higher priority objects render in front of lower ones.",
      "OBJECT.PRIORITY 1, 10" },

    { "OBJECT.SHAPE", HELP_CAT_GFX, "Statement",
      "OBJECT.SHAPE id, array%",
      "Defines BOB object id's image from a sprite array captured by GET.",
      "id is 1..31. Call OBJECT.ON id to display.",
      "OBJECT.SHAPE 1, Ship%" },

    { "OBJECT.START", HELP_CAT_GFX, "Statement",
      "OBJECT.START",
      "Starts/advances BOB object motion using VX, VY, AX, AY.",
      "Updates visible moving objects and redraws them.",
      "OBJECT.START" },

    { "OBJECT.STOP", HELP_CAT_GFX, "Statement",
      "OBJECT.STOP",
      "Halts automatic motion updates for BOB objects.",
      "Objects remain visible until OBJECT.OFF or OBJECT.CLOSE.",
      "OBJECT.STOP" },

    { "OBJECT.VX", HELP_CAT_GFX, "Statement",
      "OBJECT.VX id, vel  |  v = OBJECT.VX(id)",
      "Sets or reads horizontal velocity of BOB object id.",
      "Dual statement/function syntax.",
      "OBJECT.VX 1, 2.5" },

    { "OBJECT.VY", HELP_CAT_GFX, "Statement",
      "OBJECT.VY id, vel  |  v = OBJECT.VY(id)",
      "Sets or reads vertical velocity of BOB object id.",
      "Dual statement/function syntax.",
      "OBJECT.VY 1, -1.0" },

    { "OBJECT.X", HELP_CAT_GFX, "Statement",
      "OBJECT.X id, xpos  |  x = OBJECT.X(id)",
      "Sets or reads horizontal pixel position of BOB object id.",
      "Dual statement/function syntax.",
      "OBJECT.X 1, 100" },

    { "OBJECT.Y", HELP_CAT_GFX, "Statement",
      "OBJECT.Y id, ypos  |  y = OBJECT.Y(id)",
      "Sets or reads vertical pixel position of BOB object id.",
      "Dual statement/function syntax.",
      "OBJECT.Y 1, 80" },

    { "OCT$", HELP_CAT_STRING, "Function",
      "OCT$(n)",
      "Converts a numeric integer value to an octal string.",
      "Use &O prefix to write octal literals in source code.",
      "PRINT OCT$(64)  ' -> \"100\"" },

    { "ON ERROR", HELP_CAT_FLOW, "Statement",
      "ON ERROR GOTO target | 0",
      "Installs or clears a runtime error trap handler.",
      "GOTO 0 disables trapping. Use RESUME to continue after handling.",
      "ON ERROR GOTO HandleErr" },

    { "ON EVENT", HELP_CAT_FLOW, "Statement",
      "ON MOUSE|MENU|TIMER GOSUB target",
      "Registers an event subroutine handler.",
      "Use BREAK/MOUSE ON/OFF/STOP to control event trapping.",
      "ON MENU GOSUB HandleMenu" },

    { "ON GOSUB", HELP_CAT_FLOW, "Statement",
      "ON expr GOSUB t1, t2, ...",
      "Calls the Nth subroutine target based on rounded expr (1-based).",
      "If expr < 1 or > count, execution falls through to the next statement.",
      "ON Choice% GOSUB DoNew, DoOpen, DoSave" },

    { "ON GOTO", HELP_CAT_FLOW, "Statement",
      "ON expr GOTO t1, t2, ...",
      "Jumps to the Nth target based on rounded expr (1-based).",
      "If expr < 1 or > count, falls through cleanly.",
      "ON State% GOTO Idle, Running, Done" },

    { "OPEN", HELP_CAT_IO, "Statement",
      "OPEN file$ FOR INPUT|OUTPUT|APPEND|RANDOM AS #n [LEN=r]",
      "Opens a sequential or random-access file on channel #n.",
      "Also supports legacy syntax: OPEN \"I\"|\"O\"|\"A\"|\"R\", #n, file$ [, r].",
      "OPEN \"data.txt\" FOR OUTPUT AS #1" },

    { "OPERATORS", HELP_CAT_SYNTAX, "Operator",
      "^  |  unary +/-  |  */  |  \\  |  MOD  |  +-  |  = <> < > <= >=  |  NOT AND OR XOR EQV IMP",
      "Complete operator precedence from highest to lowest.",
      "Comparisons return -1 (true) and 0 (false). Bitwise/logical ops work on integers. String concatenation uses +.",
      "IF (A > 0) AND (B <= 10) THEN PRINT \"OK\"" },

    { "OPTION BASE", HELP_CAT_VARS, "Statement",
      "OPTION BASE 0 | 1",
      "Sets the default lower bound for DIM arrays without explicit 'lb TO ub'.",
      "Default is 0. Execute before dimensioning arrays.",
      "OPTION BASE 1 : DIM Days(7)" },

    { "PAINT", HELP_CAT_GFX, "Statement",
      "PAINT [STEP] (x, y), fillcolor [, bordercolor]",
      "Flood-fills a closed region starting at (x, y).",
      "Stops at bordercolor (or fillcolor if border is omitted).",
      "PAINT (160, 100), 5, 3" },

    { "PALETTE", HELP_CAT_GFX, "Statement",
      "PALETTE reg, r, g, b",
      "Sets color register reg using RGB floats in range 0.0 to 1.0.",
      "AGA uses LoadRGB32 (24-bit); RTG updates the ARGB lookup table.",
      "PALETTE 1, 1.0, 0.5, 0.0" },

    { "PATTERN", HELP_CAT_GFX, "Statement",
      "PATTERN [linepat%] [, areapat%]",
      "Sets dashed line pattern and/or area fill pattern.",
      "Call with no arguments to restore solid line and fill patterns.",
      "PATTERN &HAAAA" },

    { "PEEK", HELP_CAT_SYSTEM, "Function",
      "PEEK(address)",
      "Reads an unsigned 8-bit byte from memory address.",
      "Use with caution on real AmigaOS hardware.",
      "B% = PEEK(Addr&)" },

    { "PEEKL", HELP_CAT_SYSTEM, "Function",
      "PEEKL(address)",
      "Reads a 32-bit big-endian longword from memory address.",
      "Address must be valid and properly aligned on 68060.",
      "L& = PEEKL(Addr&)" },

    { "PEEKW", HELP_CAT_SYSTEM, "Function",
      "PEEKW(address)",
      "Reads a 16-bit big-endian word from memory address.",
      "Address should be even-aligned on 68k CPUs.",
      "W& = PEEKW(Addr&)" },

    { "POINT", HELP_CAT_GFX, "Function",
      "POINT(x, y)",
      "Returns the pen color index at pixel (x, y), or -1 if out of bounds.",
      "Reads from the active graphics framebuffer.",
      "C% = POINT(100, 80)" },

    { "POKE", HELP_CAT_SYSTEM, "Statement",
      "POKE address, byte",
      "Writes an 8-bit value (0..255) to memory address.",
      "Unsafe addresses can crash AmigaOS; prefer BASIC APIs.",
      "POKE Addr&, 65" },

    { "POKEL", HELP_CAT_SYSTEM, "Statement",
      "POKEL address, longval",
      "Writes a 32-bit big-endian longword to memory address.",
      "Verify memory ownership before writing.",
      "POKEL Addr&, &H12345678" },

    { "POKEW", HELP_CAT_SYSTEM, "Statement",
      "POKEW address, wordval",
      "Writes a 16-bit big-endian word to memory address.",
      "Address should be even-aligned.",
      "POKEW Addr&, &H0F0F" },

    { "POS", HELP_CAT_IO, "Function",
      "POS(n)",
      "Returns the current 1-based text cursor column.",
      "Dummy argument n is ignored (conventionally 0). Pairs with CSRLIN.",
      "PRINT TAB(20); \"Col=\"; POS(0)" },

    { "PRESET", HELP_CAT_GFX, "Statement",
      "PRESET [STEP] (x, y) [, color]",
      "Plots a pixel using background pen (or optional explicit color).",
      "Updates the graphics cursor position.",
      "PRESET (100, 80)" },

    { "PRINT", HELP_CAT_IO, "Statement",
      "PRINT [expr [;|, expr ...]]   (shorthand: ?)",
      "Outputs expressions to the console/output window.",
      "';' prints tightly; ',' advances to next tab zone; trailing ';' omits newline.",
      "PRINT \"Sum =\"; A + B" },

    { "PRINT #", HELP_CAT_IO, "Statement",
      "PRINT #filenum, [USING fmt$;] exprlist",
      "Writes formatted or plain text to an open sequential file.",
      "Use WRITE # for comma-quoted CSV-style records readable by INPUT #.",
      "PRINT #1, \"Score:\"; Score&" },

    { "PRINT USING", HELP_CAT_IO, "Statement",
      "PRINT USING fmt$; expr1 [, expr2 ...]",
      "Formats numbers and strings using a picture template.",
      "Tokens: # digit, . decimal, , grouping, + / - sign, ** / $$ fill, ! first char, & full string.",
      "PRINT USING \"$$###,##0.00\"; 1234.5" },

    { "PSET", HELP_CAT_GFX, "Statement",
      "PSET [STEP] (x, y) [, color]",
      "Plots a pixel using foreground pen (or optional explicit color).",
      "Updates the graphics cursor position. Drawing is batched for fast RTG/AGA display.",
      "PSET (160, 100), 2" },

    { "PUT", HELP_CAT_GFX, "Statement",
      "PUT (x, y), array% [, PSET | PRESET | AND | OR | XOR]",
      "Blits a sprite array captured by GET onto the screen.",
      "Default mode is XOR (draws and erases cleanly when drawn twice).",
      "PUT (X, Y), Sprite%, XOR" },

    { "PUT #", HELP_CAT_IO, "Statement",
      "PUT #filenum [, record]",
      "Writes FIELD buffers to a 1-based record in a RANDOM-access file.",
      "Omitting record writes at the current file position.",
      "PUT #1, 3" },

    { "RANDOMIZE", HELP_CAT_VARS, "Statement",
      "RANDOMIZE [seed]",
      "Seeds the pseudo-random number generator used by RND.",
      "Omitting seed seeds from the system timer.",
      "RANDOMIZE TIMER" },

    { "READ", HELP_CAT_VARS, "Statement",
      "READ var1 [, var2, ...]",
      "Reads sequential values from DATA statements into variables.",
      "Raises Out of Data error if past the last DATA item; use RESTORE to rewind.",
      "READ X%, Name$" },

    { "REM", HELP_CAT_FLOW, "Statement",
      "REM comment text   (shorthand: ' comment)",
      "Adds a non-executable remark/comment to the program.",
      "Also carries directives such as REM $INCLUDE: \"file.bas\".",
      "' Compute Fibonacci numbers" },

    { "RESTORE", HELP_CAT_VARS, "Statement",
      "RESTORE [label | line]",
      "Resets the DATA read pointer to the start or a specified label/line.",
      "Allows re-reading lookup tables multiple times.",
      "RESTORE PaletteData" },

    { "RESUME", HELP_CAT_FLOW, "Statement",
      "RESUME [0 | NEXT | target]",
      "Exits an ON ERROR handler and resumes program execution.",
      "0/bare retries the failing statement; NEXT skips it; target jumps to a label/line.",
      "RESUME NEXT" },

    { "RETURN", HELP_CAT_FLOW, "Statement",
      "RETURN [target]",
      "Returns from a GOSUB subroutine to the statement after GOSUB.",
      "Optional target jumps to a specific label/line instead.",
      "RETURN" },

    { "RIGHT$", HELP_CAT_STRING, "Function",
      "RIGHT$(string$, count)",
      "Returns the rightmost count characters of string$.",
      "If count >= LEN(string$), returns the entire string.",
      "PRINT RIGHT$(\"hello.bas\", 4)  ' -> \".bas\"" },

    { "RND", HELP_CAT_MATH, "Function",
      "RND[(x)]",
      "Returns a pseudo-random single-precision number in [0, 1).",
      "Seed with RANDOMIZE TIMER for different sequences each run.",
      "Die% = INT(RND * 6) + 1" },

    { "RSET", HELP_CAT_IO, "Statement",
      "RSET fieldvar$ = expr$",
      "Right-justifies expr$ into a fixed-width FIELD string variable.",
      "Pads on the left with spaces to preserve the field width.",
      "RSET Code$ = \"42\"" },

    { "RTRIM$", HELP_CAT_STRING, "Function",
      "RTRIM$(string$)",
      "Removes trailing space characters from string$.",
      "HiSoft extension; pairs with LTRIM$().",
      "PRINT RTRIM$(\"Hi   \")  ' -> \"Hi\"" },

    { "RUN", HELP_CAT_IO, "Command",
      "RUN [filename$]",
      "Runs the current program (or loads and runs filename$).",
      "In the IDE press F5 or click Run on the toolbar.",
      "RUN" },

    { "SADD", HELP_CAT_SYSTEM, "Function",
      "SADD(stringvar$)",
      "Returns the memory address of a string variable's character data.",
      "Pairs with VARPTR() for low-level AmigaOS inspection.",
      "P& = SADD(Msg$)" },

    { "SAVE", HELP_CAT_IO, "Command",
      "SAVE filename$",
      "Saves the current program to disk as ASCII source.",
      "In the IDE press Ctrl+S or Project -> Save.",
      "SAVE \"myprog.bas\"" },

    { "SAY", HELP_CAT_AUDIO, "Statement",
      "SAY phonemes$ [, mode%]",
      "Speaks phoneme string via AmigaOS narrator.device.",
      "Optional 9-elem mode% array: (pitch, mode, rate, sex, sampfreq, vol, chan, async, mouths). Returns cleanly if narrator.device is absent.",
      "SAY TRANSLATE$(\"Hello Amiga\")" },

    { "SCREEN", HELP_CAT_GFX, "Statement",
      "SCREEN id, width, height, depth, mode",
      "Opens a graphics display screen (prefers RTG under AUTO, else AGA).",
      "CLI flags --rtg / --aga override backend preference.",
      "SCREEN 1, 320, 200, 5, 1" },

    { "SCROLL", HELP_CAT_GFX, "Statement",
      "SCROLL (x1, y1)-(x2, y2), dx, dy",
      "Scrolls a rectangular pixel region by (dx, dy) pixels.",
      "Exposed edge pixels are cleared to the background color.",
      "SCROLL (0,0)-(319,199), -4, 0" },

    { "SELECT CASE", HELP_CAT_FLOW, "Statement",
      "SELECT CASE expr ... CASE v1, a TO b, IS >= c ... [CASE ELSE] ... END SELECT",
      "Multi-way structured branch comparing expr against case clauses.",
      "HiSoft extension. Only the first matching CASE block executes.",
      "SELECT CASE N% : CASE 1 : PRINT \"One\" : CASE ELSE : PRINT \"Other\" : END SELECT" },

    { "SGN", HELP_CAT_MATH, "Function",
      "SGN(x)",
      "Returns -1 if x < 0, 0 if x = 0, or 1 if x > 0.",
      "Useful for direction signs and step calculations.",
      "PRINT SGN(-9)  ' -> -1" },

    { "SHARED", HELP_CAT_VARS, "Statement",
      "SHARED var1 [, var2, ...]",
      "Grants a SUB or FUNCTION direct read/write access to global variables.",
      "Place at the start of the procedure body.",
      "SUB AddPts(P%) : SHARED Score& : Score& = Score& + P% : END SUB" },

    { "SIN", HELP_CAT_MATH, "Function",
      "SIN(angle)",
      "Returns the sine of angle (in radians).",
      "68060-safe IEEE 754 polynomial implementation in math68060.c (no trapping 68881 FSIN opcode).",
      "Y = SIN(3.14159265 / 6)  ' -> 0.5" },

    { "SLEEP", HELP_CAT_FLOW, "Statement",
      "SLEEP [seconds]",
      "Pauses execution for the given duration (or briefly if omitted).",
      "Fractional seconds are supported.",
      "SLEEP 0.5" },

    { "SOUND", HELP_CAT_AUDIO, "Statement",
      "SOUND freq, dur [, vol [, voice]]  |  SOUND WAIT | SOUND RESUME",
      "Plays a synthesized tone via ahi.device v4+ (22,050 Hz 16-bit mono).",
      "dur is in 18.2 ticks/sec (clamped to 5s), vol 0..255, voice 0..3. WAIT/RESUME queues and mixes up to 16 notes.",
      "SOUND WAIT : SOUND 261.63, 6, 180, 0 : SOUND 329.63, 6, 180, 1 : SOUND RESUME" },

    { "SPACE$", HELP_CAT_STRING, "Function",
      "SPACE$(count)",
      "Returns a string containing count ASCII space characters.",
      "Useful for aligning text or padding buffers.",
      "Pad$ = SPACE$(10)" },

    { "SPC", HELP_CAT_IO, "Function",
      "SPC(count)",
      "Emits count spaces inside a PRINT statement.",
      "Advances relative to the current cursor column.",
      "PRINT \"A\"; SPC(5); \"B\"" },

    { "SQR", HELP_CAT_MATH, "Function",
      "SQR(x)",
      "Returns the square root of non-negative x.",
      "68060-safe IEEE 754 Newton-Raphson implementation in math68060.c.",
      "PRINT SQR(2#)  ' -> 1.41421356237309" },

    { "STATIC", HELP_CAT_VARS, "Statement",
      "STATIC var1 [, var2, ...]",
      "Marks variables inside a SUB/FUNCTION to retain values between calls.",
      "Accepted for AmigaBASIC compatibility.",
      "STATIC CallCount%" },

    { "STICK", HELP_CAT_GFX, "Function",
      "STICK(port)",
      "Reads joystick direction for port (0 or 1).",
      "Returns 0 when centered.",
      "D% = STICK(1)" },

    { "STOP", HELP_CAT_FLOW, "Statement",
      "STOP",
      "Pauses execution so variables can be inspected or CONT can resume.",
      "Does not close open files.",
      "IF Debug% THEN STOP" },

    { "STR$", HELP_CAT_STRING, "Function",
      "STR$(number)",
      "Converts a numeric value to its string representation.",
      "Includes a leading space for positive numbers; use LTRIM$() to trim.",
      "S$ = LTRIM$(STR$(42))" },

    { "STRIG", HELP_CAT_GFX, "Function",
      "STRIG(port)",
      "Reads joystick fire button state for port.",
      "Returns -1 when pressed, 0 otherwise.",
      "IF STRIG(1) THEN PRINT \"Fire!\"" },

    { "STRING$", HELP_CAT_STRING, "Function",
      "STRING$(count, char$ | code)",
      "Returns a string of count copies of a character or ASCII code.",
      "Accepts either a 1-char string expression or numeric ASCII code.",
      "PRINT STRING$(20, \"-\")" },

    { "SUB", HELP_CAT_FLOW, "Statement",
      "SUB name[(params)] ... END SUB",
      "Defines a structured procedure with local variables and parameters.",
      "Lvalue parameters pass by reference. Use SHARED for globals and EXIT SUB for early return.",
      "SUB Greet(Name$) : PRINT \"Hi \"; Name$ : END SUB" },

    { "SWAP", HELP_CAT_VARS, "Statement",
      "SWAP var1, var2",
      "Exchanges the values of two variables or array elements of the same type.",
      "Works on scalars and individual array elements.",
      "SWAP A%, B%" },

    { "SYNTAX", HELP_CAT_SYNTAX, "Syntax",
      "[label:] stmt [: stmt ...] [' comment]",
      "Line-number-free AmigaBasic program structure and rules.",
      "Keywords are case-insensitive. Lines may have optional numbers or 'Label:'. Multiple statements separate with ':'. Comments use REM or '. Use REM $INCLUDE: to include files.",
      "Start: X% = 1 : PRINT X%  ' hello" },

    { "SYSTEM", HELP_CAT_SYSTEM, "Command",
      "SYSTEM",
      "Closes files and exits the interpreter/IDE back to AmigaDOS/CLI.",
      "In the IDE you can also press Ctrl+Q or close the window.",
      "SYSTEM" },

    { "TAB", HELP_CAT_IO, "Function",
      "TAB(col)",
      "Moves output to 1-based column col within a PRINT statement.",
      "Pairs with PRINT USING and SPC().",
      "PRINT \"Item\"; TAB(20); \"Price\"" },

    { "TAN", HELP_CAT_MATH, "Function",
      "TAN(angle)",
      "Returns the tangent of angle (in radians).",
      "68060-safe IEEE 754 implementation in math68060.c (no trapping 68881 FTAN opcode).",
      "PRINT TAN(3.14159265358979# / 4#)  ' -> 1" },

    { "TIME$", HELP_CAT_STRING, "Function",
      "TIME$",
      "Returns the current system time formatted as HH:MM:SS (24-hour).",
      "Pairs with DATE$ and TIMER.",
      "PRINT TIME$" },

    { "TIMER", HELP_CAT_STRING, "Function",
      "TIMER",
      "Returns seconds elapsed since midnight (floating point).",
      "Useful for simple benchmarks and seeding RANDOMIZE TIMER.",
      "T0# = TIMER : ... : PRINT TIMER - T0#" },

    { "TRANSLATE$", HELP_CAT_AUDIO, "Function",
      "TRANSLATE$(text$)",
      "Converts English text into Amiga narrator phoneme notation.",
      "Calls translator.library LVO -30 when installed; falls back to built-in phoneme rules when absent.",
      "PH$ = TRANSLATE$(\"Hello Amiga 68060\")" },

    { "TROFF", HELP_CAT_SYSTEM, "Command",
      "TROFF",
      "Turns off statement execution tracing enabled by TRON.",
      "Pairs with TRON.",
      "TROFF" },

    { "TRON", HELP_CAT_SYSTEM, "Command",
      "TRON",
      "Enables line/statement execution tracing.",
      "Disable with TROFF.",
      "TRON" },

    { "TYPES", HELP_CAT_SYNTAX, "Syntax",
      "% INTEGER (16b)  |  & LONG (32b)  |  ! SINGLE  |  # DOUBLE  |  $ STRING",
      "Data types and variable suffix rules.",
      "Default untyped type is SINGLE (!). Override letter defaults with DEFINT, DEFLNG, DEFSNG, DEFDBL, DEFSTR. Strings hold up to 32,767 chars.",
      "Count% = 10 : Big& = 100000 : Pi# = 3.14159265#" },

    { "UBOUND", HELP_CAT_VARS, "Function",
      "UBOUND(array [, dimension])",
      "Returns the upper bound of an array dimension (1-based dim).",
      "HiSoft extension; pairs with LBOUND().",
      "FOR I = LBOUND(A) TO UBOUND(A)" },

    { "UCASE$", HELP_CAT_STRING, "Function",
      "UCASE$(string$)",
      "Returns a copy of string$ with ASCII letters converted to uppercase.",
      "HiSoft extension; pairs with LCASE$().",
      "PRINT UCASE$(\"amiga\")  ' -> \"AMIGA\"" },

    { "VAL", HELP_CAT_STRING, "Function",
      "VAL(string$)",
      "Parses a numeric value from the start of string$.",
      "Returns 0 if string$ does not begin with a number. Supports &H/&O/&B prefixes.",
      "PRINT VAL(\"123.45\")  ' -> 123.45" },

    { "VARPTR", HELP_CAT_SYSTEM, "Function",
      "VARPTR(variable)",
      "Returns the memory address of a variable's internal storage.",
      "Use SADD() for a string's character buffer address.",
      "Addr& = VARPTR(X%)" },

    { "WAVE", HELP_CAT_AUDIO, "Statement",
      "WAVE voice, SIN | array%",
      "Selects sine wave or a custom waveform table for AHI voice 0..3.",
      "array% holds up to 256 samples scaled roughly -128..127. Affects subsequent SOUND statements.",
      "WAVE 0, SIN" },

    { "WEND", HELP_CAT_FLOW, "Statement",
      "WEND",
      "Closes a WHILE loop block.",
      "Pairs with WHILE condition.",
      "WHILE X < 5 : X = X + 1 : WEND" },

    { "WHILE", HELP_CAT_FLOW, "Statement",
      "WHILE cond ... WEND",
      "Repeats a block as long as cond evaluates to non-zero (true).",
      "Condition is tested before each iteration.",
      "WHILE NOT EOF(1) : LINE INPUT #1, S$ : WEND" },

    { "WIDTH", HELP_CAT_IO, "Statement",
      "WIDTH columns",
      "Sets the console output line width in characters (minimum 10).",
      "Controls comma tab wrapping and line width tracking.",
      "WIDTH 80" },

    { "WINDOW", HELP_CAT_GFX, "Statement",
      "WINDOW id, title$, (x1,y1)-(x2,y2), flags, screen_id",
      "Opens a graphics/text output window on the specified screen.",
      "WINDOW CLOSE id closes a window; WINDOW OUTPUT id selects it.",
      "WINDOW 1, \"Demo\", (0,0)-(319,199), 0, 1" },

    { "WRITE #", HELP_CAT_IO, "Statement",
      "WRITE #filenum, expr1 [, expr2 ...]",
      "Writes comma-separated values to a sequential file with quotes around strings.",
      "Produces records directly readable by INPUT #.",
      "WRITE #1, \"Amiga\", 68060" }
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
    if (ci_eq(name, "GFX") || ci_eq(name, "GRAPHICS") || ci_eq(name, "BOB") || ci_eq(name, "BOBS")) return HELP_CAT_GFX;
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
    /* 2. Match without trailing # (e.g. PRINT# -> PRINT # or PRINT) */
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
