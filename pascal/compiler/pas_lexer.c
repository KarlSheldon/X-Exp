/* Clean-room Borland Pascal 7.0 + Free Pascal lexer (with directives & {$I}). */
#include "pas_common.h"
#include <stdarg.h>

int pas_stricmp(const char *a, const char *b) {
    if (!a) return b ? -1 : 0;
    if (!b) return 1;
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++; b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

void pas_strncpy(char *d, const char *s, size_t n) {
    if (!d || n == 0) return;
    size_t i = 0;
    if (s) {
        while (s[i] && i + 1 < n) { d[i] = s[i]; i++; }
    }
    d[i] = '\0';
}

void *pas_zalloc(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) { fprintf(stderr, "bpc: out of memory\n"); exit(2); }
    return p;
}

void pas_error(pas_ctx_t *ctx, int32_t line, int32_t col, const char *file, const char *fmt, ...) {
    char msg[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    if (ctx->err_cnt < PAS_MAX_DIAG) {
        fprintf(stderr, "%s(%d,%d) Error: %s\n", file ? file : "<input>", (int)line, (int)col, msg);
    }
    pas_strncpy(ctx->last_err, msg, sizeof(ctx->last_err));
    ctx->err_cnt++;
}

void pas_define(pas_ctx_t *ctx, const char *sym) {
    if (!sym || !sym[0] || pas_is_defined(ctx, sym)) return;
    if (ctx->def_cnt < PAS_MAX_DEFS) {
        pas_strncpy(ctx->defines[ctx->def_cnt++], sym, PAS_NAME_MAX);
    }
}

void pas_undef(pas_ctx_t *ctx, const char *sym) {
    for (int i = 0; i < ctx->def_cnt; i++) {
        if (pas_stricmp(ctx->defines[i], sym) == 0) {
            for (int j = i; j + 1 < ctx->def_cnt; j++) {
                memcpy(ctx->defines[j], ctx->defines[j + 1], PAS_NAME_MAX);
            }
            ctx->def_cnt--;
            return;
        }
    }
}

bool pas_is_defined(pas_ctx_t *ctx, const char *sym) {
    for (int i = 0; i < ctx->def_cnt; i++) {
        if (pas_stricmp(ctx->defines[i], sym) == 0) return true;
    }
    return false;
}

void pas_tok_vec_push(pas_tok_vec_t *v, const pas_tok_t *t) {
    if (v->count >= v->cap) {
        int32_t nc = v->cap ? v->cap * 2 : 256;
        pas_tok_t *ni = (pas_tok_t *)realloc(v->items, (size_t)nc * sizeof(pas_tok_t));
        if (!ni) { fprintf(stderr, "bpc: out of memory\n"); exit(2); }
        v->items = ni;
        v->cap = nc;
    }
    v->items[v->count++] = *t;
}

void pas_tok_vec_free(pas_tok_vec_t *v) {
    if (v->items) free(v->items);
    v->items = NULL;
    v->count = v->cap = v->pos = 0;
}

typedef struct { const char *kw; pas_tok_kind_t k; } kw_ent_t;
static const kw_ent_t g_kws[] = {
    {"program", TOK_PROGRAM}, {"unit", TOK_UNIT}, {"interface", TOK_INTERFACE},
    {"implementation", TOK_IMPLEMENTATION}, {"initialization", TOK_INITIALIZATION},
    {"finalization", TOK_FINALIZATION}, {"uses", TOK_USES}, {"const", TOK_CONST},
    {"type", TOK_TYPE}, {"var", TOK_VAR}, {"label", TOK_LABEL}, {"out", TOK_OUT},
    {"procedure", TOK_PROCEDURE}, {"function", TOK_FUNCTION},
    {"constructor", TOK_CONSTRUCTOR}, {"destructor", TOK_DESTRUCTOR},
    {"property", TOK_PROPERTY},
    {"begin", TOK_BEGIN}, {"end", TOK_END}, {"if", TOK_IF}, {"then", TOK_THEN},
    {"else", TOK_ELSE}, {"case", TOK_CASE}, {"of", TOK_OF}, {"for", TOK_FOR},
    {"to", TOK_TO}, {"downto", TOK_DOWNTO}, {"do", TOK_DO}, {"while", TOK_WHILE},
    {"repeat", TOK_REPEAT}, {"until", TOK_UNTIL}, {"with", TOK_WITH},
    {"goto", TOK_GOTO}, {"break", TOK_BREAK}, {"continue", TOK_CONTINUE},
    {"exit", TOK_EXIT}, {"and", TOK_AND}, {"or", TOK_OR}, {"xor", TOK_XOR},
    {"not", TOK_NOT}, {"shl", TOK_SHL}, {"shr", TOK_SHR}, {"div", TOK_DIV},
    {"mod", TOK_MOD}, {"in", TOK_IN}, {"is", TOK_IS}, {"as", TOK_AS},
    {"nil", TOK_NIL}, {"true", TOK_TRUE}, {"false", TOK_FALSE},
    {"array", TOK_ARRAY}, {"record", TOK_RECORD}, {"set", TOK_SET},
    {"file", TOK_FILE}, {"packed", TOK_PACKED}, {"object", TOK_OBJECT},
    {"class", TOK_CLASS}, {"virtual", TOK_VIRTUAL}, {"override", TOK_OVERRIDE},
    {"abstract", TOK_ABSTRACT}, {"inherited", TOK_INHERITED},
    {"forward", TOK_FORWARD}, {"external", TOK_EXTERNAL},
    {"inline", TOK_INLINE}, {"asm", TOK_ASM}, {"public", TOK_PUBLIC},
    {"private", TOK_PRIVATE}, {"protected", TOK_PROTECTED},
    {"published", TOK_PUBLISHED}, {"string", TOK_STRING}, {"try", TOK_TRY},
    {"except", TOK_EXCEPT}, {"finally", TOK_FINALLY}, {"raise", TOK_RAISE},
    {"on", TOK_ON}, {"generic", TOK_GENERIC}, {"specialize", TOK_SPECIALIZE},
    {"reintroduce", TOK_REINTRODUCE}, {"overload", TOK_OVERLOAD},
    {"static", TOK_STATIC}, {"cdecl", TOK_CDECL}, {"stdcall", TOK_STDCALL},
    {"pascal", TOK_PASCAL_KW}, {"absolute", TOK_ABSOLUTE}, {"far", TOK_FAR},
    {"near", TOK_NEAR}, {"export", TOK_EXPORT}, {"operator", TOK_OPERATOR},
    {"threadvar", TOK_THREADVAR}, {NULL, TOK_EOF}
};

static pas_tok_kind_t kw_lookup(const char *s) {
    for (int i = 0; g_kws[i].kw; i++) {
        if (pas_stricmp(g_kws[i].kw, s) == 0) return g_kws[i].k;
    }
    return TOK_IDENT;
}

const char *pas_tok_name(pas_tok_kind_t k) {
    for (int i = 0; g_kws[i].kw; i++) {
        if (g_kws[i].k == k) return g_kws[i].kw;
    }
    switch (k) {
        case TOK_EOF: return "EOF";
        case TOK_IDENT: return "identifier";
        case TOK_INT: return "integer";
        case TOK_REAL: return "real";
        case TOK_STR: return "string";
        case TOK_CHAR: return "char";
        case TOK_ASSIGN: return ":=";
        case TOK_SEMI: return ";";
        case TOK_COLON: return ":";
        case TOK_COMMA: return ",";
        case TOK_DOT: return ".";
        case TOK_DOTDOT: return "..";
        case TOK_LPAREN: return "(";
        case TOK_RPAREN: return ")";
        case TOK_LBRACK: return "[";
        case TOK_RBRACK: return "]";
        case TOK_CARET: return "^";
        case TOK_AT: return "@";
        default: return "token";
    }
}

static char *read_whole_file(const char *path, size_t *out_sz) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    fseek(fp, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t got = (sz > 0) ? fread(buf, 1, (size_t)sz, fp) : 0;
    buf[got] = '\0';
    fclose(fp);
    if (out_sz) *out_sz = got;
    return buf;
}

static void handle_directive(pas_ctx_t *ctx, const char *raw, const char *file,
                             int32_t line, int32_t col, pas_tok_vec_t *out,
                             int depth, bool *cond_stk, bool *parent_stk, int *cond_sp) {
    const char *p = raw;
    while (*p == ' ' || *p == '\t') p++;
    char cmd[64];
    int ci = 0;
    while (*p && (isalnum((unsigned char)*p) || *p == '_') && ci + 1 < (int)sizeof(cmd)) {
        cmd[ci++] = *p++;
    }
    cmd[ci] = '\0';
    while (*p == ' ' || *p == '\t') p++;
    char arg[256];
    int ai = 0;
    while (*p && ai + 1 < (int)sizeof(arg)) {
        arg[ai++] = *p++;
    }
    while (ai > 0 && (arg[ai - 1] == ' ' || arg[ai - 1] == '\t' || arg[ai - 1] == '\r' || arg[ai - 1] == '\n')) ai--;
    arg[ai] = '\0';

    bool active = (*cond_sp == 0) || cond_stk[*cond_sp - 1];

    if (pas_stricmp(cmd, "IFDEF") == 0) {
        if (*cond_sp < 31) {
            parent_stk[*cond_sp] = active;
            cond_stk[*cond_sp] = active && pas_is_defined(ctx, arg);
            (*cond_sp)++;
        }
        return;
    }
    if (pas_stricmp(cmd, "IFNDEF") == 0) {
        if (*cond_sp < 31) {
            parent_stk[*cond_sp] = active;
            cond_stk[*cond_sp] = active && !pas_is_defined(ctx, arg);
            (*cond_sp)++;
        }
        return;
    }
    if (pas_stricmp(cmd, "ELSE") == 0) {
        if (*cond_sp > 0) {
            int top = *cond_sp - 1;
            cond_stk[top] = parent_stk[top] && !cond_stk[top];
        }
        return;
    }
    if (pas_stricmp(cmd, "ENDIF") == 0) {
        if (*cond_sp > 0) (*cond_sp)--;
        return;
    }
    if (!active) return;

    if (pas_stricmp(cmd, "DEFINE") == 0) {
        pas_define(ctx, arg);
    } else if (pas_stricmp(cmd, "UNDEF") == 0) {
        pas_undef(ctx, arg);
    } else if (pas_stricmp(cmd, "MODE") == 0) {
        if (pas_stricmp(arg, "TP") == 0 || pas_stricmp(arg, "BP") == 0) {
            ctx->mode = MODE_TP;
            ctx->long_strings = false;
        } else if (pas_stricmp(arg, "OBJFPC") == 0 || pas_stricmp(arg, "FPC") == 0) {
            ctx->mode = MODE_OBJFPC;
            pas_define(ctx, "FPC");
            pas_define(ctx, "OBJFPC");
        } else if (pas_stricmp(arg, "DELPHI") == 0) {
            ctx->mode = MODE_DELPHI;
            ctx->long_strings = true;
            pas_define(ctx, "DELPHI");
        }
    } else if (pas_stricmp(cmd, "H") == 0) {
        if (arg[0] == '+') ctx->long_strings = true;
        else if (arg[0] == '-') ctx->long_strings = false;
    } else if (pas_stricmp(cmd, "I") == 0 || pas_stricmp(cmd, "INCLUDE") == 0) {
        if (arg[0] == '+') ctx->io_checks = true;
        else if (arg[0] == '-') ctx->io_checks = false;
        else if (arg[0]) {
            char incp[PAS_MAX_STR];
            if (pas_find_file(ctx, arg, ".inc", file, incp, sizeof(incp))) {
                (void)pas_lex_file(ctx, incp, out, depth + 1);
            } else {
                pas_error(ctx, line, col, file, "Cannot open include file '%s'", arg);
            }
        }
    } else if (pas_stricmp(cmd, "R") == 0) {
        if (arg[0] == '+') ctx->range_checks = true;
        else if (arg[0] == '-') ctx->range_checks = false;
    }
    /* Other switches ($Q, $B, $M, $APPTYPE, etc.) accepted silently */
}

bool pas_lex_file(pas_ctx_t *ctx, const char *path, pas_tok_vec_t *out, int depth) {
    if (depth > 16) {
        pas_error(ctx, 1, 1, path, "Include nesting too deep");
        return false;
    }
    size_t sz = 0;
    char *src = read_whole_file(path, &sz);
    if (!src) {
        pas_error(ctx, 1, 1, path, "Cannot open source file '%s'", path);
        return false;
    }
    /* Keep filename copy alive for diagnostics */
    char *fname = (char *)pas_zalloc(strlen(path) + 1);
    strcpy(fname, path);

    bool cond_stk[32];
    bool parent_stk[32];
    int cond_sp = 0;
    int32_t line = 1, col = 1;
    size_t i = 0;

    while (i < sz) {
        unsigned char ch = (unsigned char)src[i];
        bool active = (cond_sp == 0) || cond_stk[cond_sp - 1];

        /* Whitespace */
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\f' || ch == '\v') {
            i++; col++; continue;
        }
        if (ch == '\n') { i++; line++; col = 1; continue; }

        /* Line comment // */
        if (ch == '/' && i + 1 < sz && src[i + 1] == '/') {
            i += 2;
            while (i < sz && src[i] != '\n') i++;
            continue;
        }

        /* Brace comment / directive { ... } */
        if (ch == '{') {
            int32_t sl = line, sc = col;
            i++; col++;
            if (i < sz && src[i] == '$') {
                i++; col++;
                char dbuf[320];
                int di = 0;
                while (i < sz && src[i] != '}') {
                    if (src[i] == '\n') { line++; col = 1; } else col++;
                    if (di + 1 < (int)sizeof(dbuf)) dbuf[di++] = src[i];
                    i++;
                }
                dbuf[di] = '\0';
                if (i < sz) { i++; col++; }
                handle_directive(ctx, dbuf, fname, sl, sc, out, depth, cond_stk, parent_stk, &cond_sp);
            } else {
                while (i < sz && src[i] != '}') {
                    if (src[i] == '\n') { line++; col = 1; } else col++;
                    i++;
                }
                if (i < sz) { i++; col++; }
            }
            continue;
        }

        /* (* ... *) comment / directive */
        if (ch == '(' && i + 1 < sz && src[i + 1] == '*') {
            int32_t sl = line, sc = col;
            i += 2; col += 2;
            if (i < sz && src[i] == '$') {
                i++; col++;
                char dbuf[320];
                int di = 0;
                while (i < sz && !(src[i] == '*' && i + 1 < sz && src[i + 1] == ')')) {
                    if (src[i] == '\n') { line++; col = 1; } else col++;
                    if (di + 1 < (int)sizeof(dbuf)) dbuf[di++] = src[i];
                    i++;
                }
                dbuf[di] = '\0';
                if (i + 1 < sz) { i += 2; col += 2; }
                handle_directive(ctx, dbuf, fname, sl, sc, out, depth, cond_stk, parent_stk, &cond_sp);
            } else {
                while (i < sz && !(src[i] == '*' && i + 1 < sz && src[i + 1] == ')')) {
                    if (src[i] == '\n') { line++; col = 1; } else col++;
                    i++;
                }
                if (i + 1 < sz) { i += 2; col += 2; }
            }
            continue;
        }

        if (!active) { i++; col++; continue; }

        pas_tok_t tok;
        memset(&tok, 0, sizeof(tok));
        tok.line = line;
        tok.col = col;
        tok.file = fname;

        /* Identifiers & keywords */
        if (isalpha(ch) || ch == '_') {
            int n = 0;
            while (i < sz && (isalnum((unsigned char)src[i]) || src[i] == '_')) {
                if (n + 1 < PAS_NAME_MAX) tok.text[n++] = src[i];
                i++; col++;
            }
            tok.text[n] = '\0';
            tok.kind = kw_lookup(tok.text);
            pas_tok_vec_push(out, &tok);
            /* Special case: asm ... end -> capture raw assembly text inside TOK_ASM! */
            if (tok.kind == TOK_ASM) {
                while (i < sz && (src[i] == ' ' || src[i] == '\t' || src[i] == '\r' || src[i] == '\n')) {
                    if (src[i] == '\n') { line++; col = 1; } else col++;
                    i++;
                }
                int ab = 0;
                char abuf[PAS_MAX_STR];
                while (i < sz) {
                    /* Stop on standalone 'end' keyword (case-insensitive) */
                    if ((src[i] == 'e' || src[i] == 'E') && i + 3 <= sz &&
                        (src[i+1] == 'n' || src[i+1] == 'N') &&
                        (src[i+2] == 'd' || src[i+2] == 'D') &&
                        (i == 0 || !isalnum((unsigned char)src[i-1])) &&
                        (i + 3 >= sz || !isalnum((unsigned char)src[i+3]))) {
                        break;
                    }
                    if (src[i] == '\n') { line++; col = 1; } else col++;
                    if (ab + 1 < (int)sizeof(abuf)) abuf[ab++] = src[i];
                    i++;
                }
                abuf[ab] = '\0';
                /* Replace ASM token text with body */
                pas_strncpy(out->items[out->count - 1].text, abuf, PAS_MAX_STR);
            }
            continue;
        }

        /* Hex $..., Octal &..., Binary %... */
        if (ch == '$') {
            i++; col++;
            uint64_t v = 0;
            while (i < sz && isxdigit((unsigned char)src[i])) {
                char c = src[i];
                uint64_t d = (c >= '0' && c <= '9') ? (uint64_t)(c - '0') :
                             (c >= 'a' && c <= 'f') ? (uint64_t)(c - 'a' + 10) : (uint64_t)(c - 'A' + 10);
                v = (v << 4) | d;
                i++; col++;
            }
            tok.kind = TOK_INT; tok.ival = (int64_t)v;
            pas_tok_vec_push(out, &tok);
            continue;
        }
        if (ch == '%' && i + 1 < sz && (src[i+1] == '0' || src[i+1] == '1')) {
            i++; col++;
            uint64_t v = 0;
            while (i < sz && (src[i] == '0' || src[i] == '1')) {
                v = (v << 1) | (uint64_t)(src[i] - '0');
                i++; col++;
            }
            tok.kind = TOK_INT; tok.ival = (int64_t)v;
            pas_tok_vec_push(out, &tok);
            continue;
        }
        if (ch == '&' && i + 1 < sz && src[i+1] >= '0' && src[i+1] <= '7') {
            i++; col++;
            uint64_t v = 0;
            while (i < sz && src[i] >= '0' && src[i] <= '7') {
                v = (v << 3) | (uint64_t)(src[i] - '0');
                i++; col++;
            }
            tok.kind = TOK_INT; tok.ival = (int64_t)v;
            pas_tok_vec_push(out, &tok);
            continue;
        }

        /* Decimal integer or real */
        if (isdigit(ch)) {
            char nbuf[64];
            int n = 0;
            bool is_real = false;
            while (i < sz && isdigit((unsigned char)src[i])) {
                if (n + 1 < 63) nbuf[n++] = src[i];
                i++; col++;
            }
            if (i + 1 < sz && src[i] == '.' && src[i + 1] != '.' && isdigit((unsigned char)src[i + 1])) {
                is_real = true;
                if (n + 1 < 63) nbuf[n++] = src[i++];
                col++;
                while (i < sz && isdigit((unsigned char)src[i])) {
                    if (n + 1 < 63) nbuf[n++] = src[i];
                    i++; col++;
                }
            }
            if (i < sz && (src[i] == 'e' || src[i] == 'E')) {
                is_real = true;
                if (n + 1 < 63) nbuf[n++] = src[i++];
                col++;
                if (i < sz && (src[i] == '+' || src[i] == '-')) {
                    if (n + 1 < 63) nbuf[n++] = src[i++];
                    col++;
                }
                while (i < sz && isdigit((unsigned char)src[i])) {
                    if (n + 1 < 63) nbuf[n++] = src[i];
                    i++; col++;
                }
            }
            nbuf[n] = '\0';
            if (is_real) {
                tok.kind = TOK_REAL;
                tok.fval = strtod(nbuf, NULL);
            } else {
                tok.kind = TOK_INT;
                tok.ival = (int64_t)strtoull(nbuf, NULL, 10);
            }
            pas_tok_vec_push(out, &tok);
            continue;
        }

        /* String & char literals: '...', #NN, concatenated sequences like 'Hi'#13#10 */
        if (ch == '\'' || ch == '#') {
            int n = 0;
            bool single_hash = false;
            while (i < sz && (src[i] == '\'' || src[i] == '#')) {
                if (src[i] == '\'') {
                    i++; col++;
                    while (i < sz) {
                        if (src[i] == '\'' && i + 1 < sz && src[i + 1] == '\'') {
                            if (n + 1 < PAS_MAX_STR) tok.text[n++] = '\'';
                            i += 2; col += 2;
                        } else if (src[i] == '\'') {
                            i++; col++; break;
                        } else {
                            if (n + 1 < PAS_MAX_STR) tok.text[n++] = src[i];
                            i++; col++;
                        }
                    }
                } else {
                    i++; col++;
                    int code = 0;
                    if (i < sz && src[i] == '$') {
                        i++; col++;
                        while (i < sz && isxdigit((unsigned char)src[i])) {
                            char c = src[i++]; col++;
                            int d = (c >= '0' && c <= '9') ? (c - '0') :
                                    (c >= 'a' && c <= 'f') ? (c - 'a' + 10) : (c - 'A' + 10);
                            code = (code << 4) | d;
                        }
                    } else {
                        while (i < sz && isdigit((unsigned char)src[i])) {
                            code = code * 10 + (src[i++] - '0');
                            col++;
                        }
                    }
                    if (n + 1 < PAS_MAX_STR) tok.text[n++] = (char)(code & 0xFF);
                    if (n == 1) single_hash = true;
                }
            }
            tok.text[n] = '\0';
            tok.slen = n;
            if (n == 1 && single_hash) {
                tok.kind = TOK_CHAR;
                tok.ival = (unsigned char)tok.text[0];
            } else if (n == 1 && !single_hash) {
                tok.kind = TOK_CHAR;
                tok.ival = (unsigned char)tok.text[0];
            } else {
                tok.kind = TOK_STR;
            }
            pas_tok_vec_push(out, &tok);
            continue;
        }

        /* Two-char operators */
        char nxt = (i + 1 < sz) ? src[i + 1] : 0;
        if (ch == ':' && nxt == '=') { tok.kind = TOK_ASSIGN; i += 2; col += 2; }
        else if (ch == '.' && nxt == '.') { tok.kind = TOK_DOTDOT; i += 2; col += 2; }
        else if (ch == '<' && nxt == '>') { tok.kind = TOK_NE; i += 2; col += 2; }
        else if (ch == '<' && nxt == '=') { tok.kind = TOK_LE; i += 2; col += 2; }
        else if (ch == '>' && nxt == '=') { tok.kind = TOK_GE; i += 2; col += 2; }
        else if (ch == '+' && nxt == '=') { tok.kind = TOK_PLUSEQ; i += 2; col += 2; }
        else if (ch == '-' && nxt == '=') { tok.kind = TOK_MINUSEQ; i += 2; col += 2; }
        else if (ch == '*' && nxt == '=') { tok.kind = TOK_STAREQ; i += 2; col += 2; }
        else if (ch == '/' && nxt == '=') { tok.kind = TOK_SLASHEQ; i += 2; col += 2; }
        else if (ch == '(' && nxt == '.') { tok.kind = TOK_LBRACK; i += 2; col += 2; }
        else if (ch == '.' && nxt == ')') { tok.kind = TOK_RBRACK; i += 2; col += 2; }
        else {
            i++; col++;
            switch (ch) {
                case '+': tok.kind = TOK_PLUS; break;
                case '-': tok.kind = TOK_MINUS; break;
                case '*': tok.kind = TOK_STAR; break;
                case '/': tok.kind = TOK_SLASH; break;
                case '=': tok.kind = TOK_EQ; break;
                case '<': tok.kind = TOK_LT; break;
                case '>': tok.kind = TOK_GT; break;
                case '(': tok.kind = TOK_LPAREN; break;
                case ')': tok.kind = TOK_RPAREN; break;
                case '[': tok.kind = TOK_LBRACK; break;
                case ']': tok.kind = TOK_RBRACK; break;
                case ';': tok.kind = TOK_SEMI; break;
                case ':': tok.kind = TOK_COLON; break;
                case ',': tok.kind = TOK_COMMA; break;
                case '.': tok.kind = TOK_DOT; break;
                case '^': tok.kind = TOK_CARET; break;
                case '@': tok.kind = TOK_AT; break;
                default:
                    pas_error(ctx, line, col, fname, "Unexpected character '%c'", (char)ch);
                    continue;
            }
        }
        pas_tok_vec_push(out, &tok);
    }

    free(src);
    return ctx->err_cnt == 0;
}
