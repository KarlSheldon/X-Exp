# AiProText syntax definitions (`.syn`)

AiProText highlights source code and auto-indents using small text files, one per language.
The six built-in languages (C, C++, Pascal, Amiga BASIC, ARexx, AmigaDOS script) are embedded
copies of `support/Syntax/*.syn` and are parsed by exactly the same code as user files.

## Installing a language

Drop a `.syn` file into `SYS:Apps/AiProText/support/Syntax/`. All `*.syn` files there are loaded at
startup (after the built-ins, in file-name order). A user file whose `id` matches a built-in (or an
earlier file) **replaces** it, keeping its place in the menu. Bad files are skipped; they never stop
startup. Extensions of later-loaded languages win over earlier ones.

## Format

Plain text, one directive per line: `directive value ...`. Values are separated by white space.
A line whose first non-blank character is `#` is a comment. Directive names are case-insensitive;
`-` and `_` are interchangeable. Lines are at most 4096 characters, a word at most 64.

| Directive | Meaning |
|---|---|
| `id <id>` | **Required.** Unique id (letters, digits, `_ - +`), stored lowercase. |
| `name <text>` | Display name (rest of the line). Defaults to the id. |
| `ext <e> ...` | File extensions, without dot, case-insensitive. |
| `file <name> ...` | Complete file names (no path), e.g. `startup-sequence`. |
| `case sensitive` / `case insensitive` | Applies to all word lists and rules. Default sensitive. |
| `comment <marker>` | Line comment marker (repeatable): `//`, `;`, `'` ... |
| `comment_word <w> ...` | Word that starts a comment to end of line (e.g. `REM`). |
| `block <start> <end>` | Block comment, may span lines (repeatable). Also use it for multi-line strings. |
| `string <chars>` | String/char delimiters, e.g. `string " '`. A string ends at its delimiter or end of line. |
| `escape <char>` / `escape none` | Escape character inside strings (`\`, or `*` for AmigaDOS). |
| `number c\|pascal\|basic\|simple` | Number syntax: `c` (0x.., 0b.., floats, `uUlLfF` suffix), `pascal` (`$FF`), `basic` (`&HFF`, `1E3`, `% & ! #` suffix), `simple` (digits, letters and dots). |
| `preproc <prefix>` | A line whose first token starts with the prefix is a preprocessor line (`#`). |
| `label colon` | `name:` as the first token on a line is a label. |
| `label lineno` | A leading line number is a label (BASIC). |
| `label_after <w> ...` | The identifier after this keyword is a label (`LAB name`). |
| `variable <char>` | `$name` / `${name}` variables (shown as *function* colour). |
| `operators <chars>` | Characters shown as operators. |
| `ident_suffix <chars>` | Characters that may end an identifier (`$%&!#`); `LEFT$` is looked up with the suffix. |
| `keywords <w> ...` | Keyword list (repeatable, any number of lines). |
| `types <w> ...` | Type names. |
| `functions <w> ...` | Built-in functions / commands. |
| `indent_chars <chars>` | New line is indented one level after a line whose last code character is one of these. |
| `indent_last <w> ...` | ...after a line whose last word is one of these (`then`, `do`, `begin`). |
| `indent_first <w> ...` | ...after a line whose first word is one of these (`for`, `if`). A leading line number is skipped. |
| `indent_colon <w> ...` | ...after a line that starts with one of these words and ends with `:` (`case`, `default`). |
| `dedent <w> ...` | A line starting with one of these (`}`, `end`, `else`) is shifted one level left when typed. |

Trailing comments and white space are ignored when looking at the end of a line. Words are matched
as whole identifiers (`end` does not match `endpoint`). Unknown directives, a missing `id`,
wrong argument counts, NUL bytes and oversized files make the definition invalid (reported, not loaded).

Token colours: keyword, type, function (also `$variables`), string, number, comment, preprocessor,
operator, label.

Multi-line state: the highlighter carries the number of the open `block` pair (1-based, in order of
the `block` lines) from line to line.

## Worked example: adding Lua

Create `SYS:Apps/AiProText/support/Syntax/lua.syn`:

```
# Lua
id lua
name Lua
ext lua
case sensitive
comment --
block --[[ ]]
string " '
escape \
number c
operators +-*/%^#=<>~.,;:(){}[]
keywords and break do else elseif end for function goto if in local nil not or repeat
keywords return then until while true false
functions print pairs ipairs require tostring tonumber type select error pcall setmetatable
indent_last then do else repeat
indent_first function
dedent end else elseif until
```

Restart AiProText: *Lua* appears in the language menu and `*.lua` files are recognised.
`--[[ ... ]]` comments span lines because of the `block` directive; `then`/`do` at the end of a line
and lines starting with `function` indent the next line, `end`/`else`/`until` dedent.

## Python (indent after `:`)

```
id python
name Python
ext py
comment #
block """ """
block ''' '''
string " '
escape \
number c
keywords and as assert break class continue def del elif else except finally for from
keywords global if import in is lambda not or pass raise return try while with yield None True False
functions print len range open str int float list dict set tuple
indent_chars :
dedent else elif except finally
```

Block openers are tried before line comments and strings, so `"""` is a block, not an empty string.

## Notes for tool authors

`SyntaxManager::loadText()` parses one definition from memory (e.g. from an ARexx command);
`SyntaxManager::formatHelp()` returns a short version of this page for the in-app help.
