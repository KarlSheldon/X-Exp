#include "pyide.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const g_py_keywords[] = {
    "False", "None", "True", "and", "as", "assert", "async", "await",
    "break", "class", "continue", "def", "del", "elif", "else", "except",
    "finally", "for", "from", "global", "if", "import", "in", "is",
    "lambda", "nonlocal", "not", "or", "pass", "raise", "return", "try",
    "while", "with", "yield", "match", "case", "type", NULL
};

static const char *const g_py_builtins[] = {
    "abs", "all", "any", "ascii", "bin", "bool", "breakpoint", "bytearray",
    "bytes", "callable", "chr", "classmethod", "compile", "complex", "delattr",
    "dict", "dir", "divmod", "enumerate", "eval", "exec", "filter", "float",
    "format", "frozenset", "getattr", "globals", "hasattr", "hash", "help",
    "hex", "id", "input", "int", "isinstance", "issubclass", "iter", "len",
    "list", "locals", "map", "max", "memoryview", "min", "next", "object",
    "oct", "open", "ord", "pow", "print", "property", "range", "repr",
    "reversed", "round", "set", "setattr", "slice", "sorted", "staticmethod",
    "str", "sum", "super", "tuple", "vars", "zip", "__import__",
    "Exception", "ValueError", "TypeError", "KeyError", "IndexError",
    "RuntimeError", "OSError", "FileNotFoundError", "ImportError", "NameError",
    "AttributeError", "ZeroDivisionError", "StopIteration", NULL
};

static int word_in_list(const char *w, int wlen, const char *const *list) {
    for (int i = 0; list[i] != NULL; i++) {
        if ((int)strlen(list[i]) == wlen && memcmp(w, list[i], (size_t)wlen) == 0)
            return 1;
    }
    return 0;
}

static int is_ident_start(unsigned char c) {
    return isalpha(c) || c == '_';
}

static int is_ident_part(unsigned char c) {
    return isalnum(c) || c == '_';
}

/* Highlights a single line into out_kinds[0..len-1].
 * in_triple_quote: 0 = none, 1 = inside '''...''', 2 = inside """..."""
 */
void py_highlight_line(const char *line, int len, int *in_triple_quote, uint8_t *out_kinds) {
    if (!line || !out_kinds || len <= 0) return;
    int tq = in_triple_quote ? *in_triple_quote : 0;
    int i = 0;
    int expect_defname = 0;
    int first_non_ws = 1;

    while (i < len) {
        if (tq != 0) {
            char q = (tq == 1) ? '\'' : '"';
            if (line[i] == '\\' && i + 1 < len) {
                out_kinds[i++] = PY_TOK_STRING;
                out_kinds[i++] = PY_TOK_STRING;
                continue;
            }
            if (i + 2 < len && line[i] == q && line[i + 1] == q && line[i + 2] == q) {
                out_kinds[i++] = PY_TOK_STRING;
                out_kinds[i++] = PY_TOK_STRING;
                out_kinds[i++] = PY_TOK_STRING;
                tq = 0;
                continue;
            }
            out_kinds[i++] = PY_TOK_STRING;
            continue;
        }

        unsigned char c = (unsigned char)line[i];
        if (c == ' ' || c == '\t' || c == '\r') {
            out_kinds[i++] = PY_TOK_PLAIN;
            continue;
        }

        /* Comment */
        if (c == '#') {
            while (i < len) out_kinds[i++] = PY_TOK_COMMENT;
            break;
        }

        /* Decorator */
        if (c == '@' && first_non_ws) {
            out_kinds[i++] = PY_TOK_DECORATOR;
            while (i < len && (is_ident_part((unsigned char)line[i]) || line[i] == '.'))
                out_kinds[i++] = PY_TOK_DECORATOR;
            first_non_ws = 0;
            continue;
        }
        first_non_ws = 0;

        /* String prefix (r/b/f/u + optional combo) followed by quote */
        int str_pref = 0;
        if (strchr("rRbBfFuU", c)) {
            int p = i;
            while (p < len && p < i + 2 && strchr("rRbBfFuU", line[p])) p++;
            if (p < len && (line[p] == '\'' || line[p] == '"')) {
                str_pref = p - i;
            }
        }
        if (c == '\'' || c == '"' || str_pref > 0) {
            int qs = i + str_pref;
            char q = line[qs];
            for (int k = i; k < qs; k++) out_kinds[k] = PY_TOK_STRING;
            i = qs;
            if (i + 2 < len && line[i + 1] == q && line[i + 2] == q) {
                out_kinds[i++] = PY_TOK_STRING;
                out_kinds[i++] = PY_TOK_STRING;
                out_kinds[i++] = PY_TOK_STRING;
                tq = (q == '\'') ? 1 : 2;
                continue;
            }
            out_kinds[i++] = PY_TOK_STRING;
            while (i < len) {
                if (line[i] == '\\' && i + 1 < len) {
                    out_kinds[i++] = PY_TOK_STRING;
                    out_kinds[i++] = PY_TOK_STRING;
                    continue;
                }
                char ch = line[i];
                out_kinds[i++] = PY_TOK_STRING;
                if (ch == q) break;
            }
            continue;
        }

        /* Numeric literal */
        if (isdigit(c) || (c == '.' && i + 1 < len && isdigit((unsigned char)line[i + 1]))) {
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '.' || line[i] == '_')) {
                out_kinds[i++] = PY_TOK_NUMBER;
            }
            continue;
        }

        /* Identifier / Keyword / Builtin / def|class name */
        if (is_ident_start(c)) {
            int start = i;
            while (i < len && is_ident_part((unsigned char)line[i])) i++;
            int wlen = i - start;
            uint8_t kind = PY_TOK_PLAIN;
            if (expect_defname) {
                kind = PY_TOK_DEFNAME;
                expect_defname = 0;
            } else if ((wlen == 3 && memcmp(line + start, "def", 3) == 0) ||
                       (wlen == 5 && memcmp(line + start, "class", 5) == 0)) {
                kind = PY_TOK_KEYWORD;
                expect_defname = 1;
            } else if ((wlen == 4 && memcmp(line + start, "self", 4) == 0) ||
                       (wlen == 3 && memcmp(line + start, "cls", 3) == 0)) {
                kind = PY_TOK_SELF;
            } else if (word_in_list(line + start, wlen, g_py_keywords)) {
                kind = PY_TOK_KEYWORD;
            } else if (word_in_list(line + start, wlen, g_py_builtins)) {
                kind = PY_TOK_BUILTIN;
            }
            for (int k = start; k < i; k++) out_kinds[k] = kind;
            continue;
        }

        if (strchr("+-*/%=<>!&|^~:", c)) {
            out_kinds[i++] = PY_TOK_OPERATOR;
        } else if (strchr("()[]{},.;", c)) {
            out_kinds[i++] = PY_TOK_PUNCT;
        } else {
            out_kinds[i++] = PY_TOK_PLAIN;
        }
    }

    if (in_triple_quote) *in_triple_quote = tq;
}

uint32_t py_tok_color(const py_color_theme_t *th, uint8_t kind) {
    switch ((py_tok_kind_t)kind) {
        case PY_TOK_KEYWORD:   return th->tok_kw;
        case PY_TOK_BUILTIN:   return th->tok_builtin;
        case PY_TOK_STRING:    return th->tok_str;
        case PY_TOK_COMMENT:   return th->tok_comment;
        case PY_TOK_NUMBER:    return th->tok_num;
        case PY_TOK_DECORATOR: return th->tok_dec;
        case PY_TOK_DEFNAME:   return th->tok_def;
        case PY_TOK_OPERATOR:  return th->tok_op;
        case PY_TOK_SELF:      return th->tok_self;
        case PY_TOK_PUNCT:     return th->fg_dim;
        default:               return th->fg;
    }
}

/* Parses Python traceback output like: File "foo.py", line 12, in <module>
 * Returns the LAST line number found (>0), or 0 if none.
 */
int py_parse_traceback_line(const char *output, char *out_file, size_t file_cap) {
    if (!output) return 0;
    const char *p = output;
    int last_line = 0;
    while ((p = strstr(p, "line ")) != NULL) {
        const char *num = p + 5;
        if (isdigit((unsigned char)*num)) {
            int ln = atoi(num);
            if (ln > 0) {
                last_line = ln;
                if (out_file && file_cap > 0) {
                    const char *q = p;
                    while (q > output && *q != '\n') q--;
                    const char *f = strstr(q, "File \"");
                    if (f && f < p) {
                        f += 6;
                        const char *fe = strchr(f, '"');
                        if (fe && fe > f) {
                            size_t n = (size_t)(fe - f);
                            if (n >= file_cap) n = file_cap - 1;
                            memcpy(out_file, f, n);
                            out_file[n] = '\0';
                        }
                    }
                }
            }
        }
        p += 5;
    }
    return last_line;
}
