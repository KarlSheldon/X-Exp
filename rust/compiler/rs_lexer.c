#include "rs_common.h"
#include <ctype.h>

static void tv_push(rs_tok_vec_t *v, const rs_tok_t *t) {
    if (v->len >= v->cap) {
        int nc = v->cap ? v->cap * 2 : 256;
        v->data = (rs_tok_t *)realloc(v->data, (size_t)nc * sizeof(rs_tok_t));
        v->cap = nc;
    }
    v->data[v->len++] = *t;
}

void rs_tok_vec_free(rs_tok_vec_t *v) {
    free(v->data);
    v->data = NULL;
    v->len = 0;
    v->cap = 0;
}

static rs_tok_type_t lookup_kw(const char *s) {
    if (strcmp(s, "fn") == 0) return RT_FN;
    if (strcmp(s, "let") == 0) return RT_LET;
    if (strcmp(s, "mut") == 0) return RT_MUT;
    if (strcmp(s, "const") == 0) return RT_CONST;
    if (strcmp(s, "static") == 0) return RT_STATIC;
    if (strcmp(s, "struct") == 0) return RT_STRUCT;
    if (strcmp(s, "enum") == 0) return RT_ENUM;
    if (strcmp(s, "impl") == 0) return RT_IMPL;
    if (strcmp(s, "trait") == 0) return RT_TRAIT;
    if (strcmp(s, "for") == 0) return RT_FOR;
    if (strcmp(s, "in") == 0) return RT_IN;
    if (strcmp(s, "while") == 0) return RT_WHILE;
    if (strcmp(s, "loop") == 0) return RT_LOOP;
    if (strcmp(s, "if") == 0) return RT_IF;
    if (strcmp(s, "else") == 0) return RT_ELSE;
    if (strcmp(s, "match") == 0) return RT_MATCH;
    if (strcmp(s, "return") == 0) return RT_RETURN;
    if (strcmp(s, "break") == 0) return RT_BREAK;
    if (strcmp(s, "continue") == 0) return RT_CONTINUE;
    if (strcmp(s, "pub") == 0) return RT_PUB;
    if (strcmp(s, "use") == 0) return RT_USE;
    if (strcmp(s, "mod") == 0) return RT_MOD;
    if (strcmp(s, "as") == 0) return RT_AS;
    if (strcmp(s, "true") == 0) return RT_TRUE;
    if (strcmp(s, "false") == 0) return RT_FALSE;
    if (strcmp(s, "type") == 0) return RT_TYPE;
    if (strcmp(s, "where") == 0) return RT_WHERE;
    if (strcmp(s, "move") == 0) return RT_MOVE;
    if (strcmp(s, "ref") == 0) return RT_REF;
    if (strcmp(s, "self") == 0) return RT_SELF;
    if (strcmp(s, "Self") == 0) return RT_SELF_TYPE;
    if (strcmp(s, "extern") == 0) return RT_EXTERN;
    if (strcmp(s, "unsafe") == 0) return RT_UNSAFE;
    if (strcmp(s, "async") == 0) return RT_ASYNC;
    if (strcmp(s, "await") == 0) return RT_AWAIT;
    if (strcmp(s, "dyn") == 0) return RT_DYN;
    if (strcmp(s, "_") == 0) return RT_UNDERSCORE;
    return RT_IDENT;
}

static int is_id_start(unsigned char c) { return isalpha(c) || c == '_'; }
static int is_id_cont(unsigned char c)  { return isalnum(c) || c == '_'; }

int rs_lex(const char *src, rs_tok_vec_t *out, rs_ctx_t *ctx) {
    memset(out, 0, sizeof(*out));
    const char *p = src;
    int line = 1, col = 1;

    while (*p) {
        /* Whitespace */
        if (*p == ' ' || *p == '\t' || *p == '\r') { p++; col++; continue; }
        if (*p == '\n') { p++; line++; col = 1; continue; }

        /* Line comments & doc comments */
        if (p[0] == '/' && p[1] == '/') {
            int is_doc = (p[2] == '/' || p[2] == '!');
            const char *start = p;
            int sl = line, sc = col;
            p += 2; col += 2;
            if (is_doc) { p++; col++; }
            while (*p == ' ') { p++; col++; }
            const char *ds = p;
            while (*p && *p != '\n') { p++; col++; }
            if (is_doc) {
                rs_tok_t t; memset(&t, 0, sizeof(t));
                t.type = RT_DOC_COMMENT; t.start = start; t.len = (int)(p - start);
                t.line = sl; t.col = sc;
                int dl = (int)(p - ds);
                if (dl >= (int)sizeof(t.text)) dl = (int)sizeof(t.text) - 1;
                memcpy(t.text, ds, (size_t)dl);
                t.text[dl] = '\0';
                tv_push(out, &t);
            }
            continue;
        }

        /* Nested block comments */
        if (p[0] == '/' && p[1] == '*') {
            int depth = 1;
            p += 2; col += 2;
            while (*p && depth > 0) {
                if (p[0] == '/' && p[1] == '*') { depth++; p += 2; col += 2; }
                else if (p[0] == '*' && p[1] == '/') { depth--; p += 2; col += 2; }
                else if (*p == '\n') { p++; line++; col = 1; }
                else { p++; col++; }
            }
            if (depth > 0 && ctx) {
                rs_diag_emit(ctx, 0, "E0758", line, col, "unterminated block comment");
            }
            continue;
        }

        rs_tok_t t;
        memset(&t, 0, sizeof(t));
        t.start = p; t.line = line; t.col = col;

        /* Raw string r"..." / r#"..."# */
        if ((p[0] == 'r' && (p[1] == '"' || p[1] == '#')) ||
            (p[0] == 'b' && p[1] == 'r' && (p[2] == '"' || p[2] == '#'))) {
            if (p[0] == 'b') { p++; col++; }
            p++; col++;
            int hashes = 0;
            while (*p == '#') { hashes++; p++; col++; }
            if (*p == '"') {
                p++; col++;
                int ti = 0;
                while (*p) {
                    if (*p == '"') {
                        int ok = 1;
                        for (int h = 0; h < hashes; h++) {
                            if (p[1 + h] != '#') { ok = 0; break; }
                        }
                        if (ok) { p += 1 + hashes; col += 1 + hashes; break; }
                    }
                    if (*p == '\n') { line++; col = 1; } else col++;
                    if (ti < (int)sizeof(t.text) - 1) t.text[ti++] = *p;
                    p++;
                }
                t.text[ti] = '\0';
                t.type = RT_STR;
                t.len = (int)(p - t.start);
                tv_push(out, &t);
                continue;
            }
        }

        /* Normal string or byte string */
        if (*p == '"' || (p[0] == 'b' && p[1] == '"')) {
            if (*p == 'b') { p++; col++; }
            p++; col++;
            int ti = 0;
            while (*p && *p != '"') {
                char c = *p++; col++;
                if (c == '\\' && *p) {
                    char e = *p++; col++;
                    if (e == 'n') c = '\n';
                    else if (e == 'r') c = '\r';
                    else if (e == 't') c = '\t';
                    else if (e == '0') c = '\0';
                    else c = e;
                } else if (c == '\n') { line++; col = 1; }
                if (ti < (int)sizeof(t.text) - 1) t.text[ti++] = c;
            }
            if (*p == '"') { p++; col++; }
            else if (ctx) rs_diag_emit(ctx, 0, "E0765", line, col, "unterminated double quote string");
            t.text[ti] = '\0';
            t.type = RT_STR;
            t.len = (int)(p - t.start);
            tv_push(out, &t);
            continue;
        }

        /* Char literal or lifetime */
        if (*p == '\'') {
            if (is_id_start((unsigned char)p[1]) && p[2] != '\'') {
                /* Lifetime 'a or 'static */
                p++; col++;
                int ti = 0;
                t.text[ti++] = '\'';
                while (is_id_cont((unsigned char)*p)) {
                    if (ti < (int)sizeof(t.text) - 1) t.text[ti++] = *p;
                    p++; col++;
                }
                t.text[ti] = '\0';
                t.type = RT_LIFETIME;
                t.len = (int)(p - t.start);
                tv_push(out, &t);
                continue;
            }
            p++; col++;
            char c = 0;
            if (*p == '\\' && p[1]) {
                p++; col++;
                if (*p == 'n') c = '\n';
                else if (*p == 'r') c = '\r';
                else if (*p == 't') c = '\t';
                else if (*p == '0') c = '\0';
                else c = *p;
                p++; col++;
            } else if (*p) { c = *p++; col++; }
            if (*p == '\'') { p++; col++; }
            t.type = RT_CHAR;
            t.ival = (unsigned char)c;
            t.text[0] = c; t.text[1] = '\0';
            t.len = (int)(p - t.start);
            tv_push(out, &t);
            continue;
        }

        /* Numeric literal */
        if (isdigit((unsigned char)*p)) {
            char nb[128]; int ni = 0;
            int base = 10, is_flt = 0;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
                base = 16; p += 2; col += 2;
                while (isxdigit((unsigned char)*p) || *p == '_') {
                    if (*p != '_' && ni < 120) nb[ni++] = *p;
                    p++; col++;
                }
            } else if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) {
                base = 2; p += 2; col += 2;
                while (*p == '0' || *p == '1' || *p == '_') {
                    if (*p != '_' && ni < 120) nb[ni++] = *p;
                    p++; col++;
                }
            } else if (p[0] == '0' && (p[1] == 'o' || p[1] == 'O')) {
                base = 8; p += 2; col += 2;
                while ((*p >= '0' && *p <= '7') || *p == '_') {
                    if (*p != '_' && ni < 120) nb[ni++] = *p;
                    p++; col++;
                }
            } else {
                while (isdigit((unsigned char)*p) || *p == '_') {
                    if (*p != '_' && ni < 120) nb[ni++] = *p;
                    p++; col++;
                }
                if (p[0] == '.' && isdigit((unsigned char)p[1])) {
                    is_flt = 1;
                    nb[ni++] = *p++; col++;
                    while (isdigit((unsigned char)*p) || *p == '_') {
                        if (*p != '_' && ni < 120) nb[ni++] = *p;
                        p++; col++;
                    }
                }
                if (*p == 'e' || *p == 'E') {
                    is_flt = 1;
                    nb[ni++] = *p++; col++;
                    if (*p == '+' || *p == '-') { nb[ni++] = *p++; col++; }
                    while (isdigit((unsigned char)*p)) { if (ni < 120) nb[ni++] = *p; p++; col++; }
                }
            }
            nb[ni] = '\0';
            int si = 0;
            while (isalnum((unsigned char)*p)) {
                if (si < 15) t.suffix[si++] = *p;
                p++; col++;
            }
            t.suffix[si] = '\0';
            if (strcmp(t.suffix, "f32") == 0 || strcmp(t.suffix, "f64") == 0) is_flt = 1;
            t.is_float_lit = is_flt;
            snprintf(t.text, sizeof(t.text), "%s", nb);
            if (is_flt) { t.type = RT_FLOAT; t.fval = strtod(nb, NULL); }
            else { t.type = RT_INT; t.ival = (int64_t)strtoull(nb, NULL, base); }
            t.len = (int)(p - t.start);
            tv_push(out, &t);
            continue;
        }

        /* Identifier or keyword */
        if (is_id_start((unsigned char)*p)) {
            int ti = 0;
            while (is_id_cont((unsigned char)*p)) {
                if (ti < (int)sizeof(t.text) - 1) t.text[ti++] = *p;
                p++; col++;
            }
            t.text[ti] = '\0';
            t.type = lookup_kw(t.text);
            t.len = (int)(p - t.start);
            tv_push(out, &t);
            continue;
        }

        /* 3-char ops */
        if (p[0] == '.' && p[1] == '.' && p[2] == '=') {
            t.type = RT_DOTDOTEQ; strcpy(t.text, "..="); t.len = 3; p += 3; col += 3; tv_push(out, &t); continue;
        }
        /* 2-char ops */
        struct { const char *s; rs_tok_type_t ty; } ops2[] = {
            { "::", RT_DCOLON }, { "->", RT_ARROW }, { "=>", RT_FATARROW },
            { "..", RT_DOTDOT }, { "==", RT_EQEQ }, { "!=", RT_NEQ },
            { "<=", RT_LE }, { ">=", RT_GE }, { "&&", RT_AMPAMP }, { "||", RT_PIPEPIPE },
            { "<<", RT_SHL }, { ">>", RT_SHR }, { "+=", RT_PLUSEQ }, { "-=", RT_MINUSEQ },
            { "*=", RT_STAREQ }, { "/=", RT_SLASHEQ }, { "%=", RT_PERCENTEQ },
            { "&=", RT_AMPEQ }, { "|=", RT_PIPEEQ }, { "^=", RT_CARETEQ },
            { NULL, RT_EOF }
        };
        int matched = 0;
        for (int i = 0; ops2[i].s; i++) {
            if (p[0] == ops2[i].s[0] && p[1] == ops2[i].s[1]) {
                t.type = ops2[i].ty; strcpy(t.text, ops2[i].s); t.len = 2;
                p += 2; col += 2; tv_push(out, &t); matched = 1; break;
            }
        }
        if (matched) continue;

        /* 1-char punctuation */
        char c = *p++; col++;
        t.text[0] = c; t.text[1] = '\0'; t.len = 1;
        switch (c) {
            case '(': t.type = RT_LPAREN; break;
            case ')': t.type = RT_RPAREN; break;
            case '{': t.type = RT_LBRACE; break;
            case '}': t.type = RT_RBRACE; break;
            case '[': t.type = RT_LBRACK; break;
            case ']': t.type = RT_RBRACK; break;
            case ';': t.type = RT_SEMI; break;
            case ':': t.type = RT_COLON; break;
            case ',': t.type = RT_COMMA; break;
            case '.': t.type = RT_DOT; break;
            case '#': t.type = RT_HASH; break;
            case '!': t.type = RT_BANG; break;
            case '?': t.type = RT_QUEST; break;
            case '@': t.type = RT_AT; break;
            case '=': t.type = RT_EQ; break;
            case '<': t.type = RT_LT; break;
            case '>': t.type = RT_GT; break;
            case '+': t.type = RT_PLUS; break;
            case '-': t.type = RT_MINUS; break;
            case '*': t.type = RT_STAR; break;
            case '/': t.type = RT_SLASH; break;
            case '%': t.type = RT_PERCENT; break;
            case '&': t.type = RT_AMP; break;
            case '|': t.type = RT_PIPE; break;
            case '^': t.type = RT_CARET; break;
            default:
                if (ctx) {
                    char m[64]; snprintf(m, sizeof(m), "unexpected character '%c'", c);
                    rs_diag_emit(ctx, 0, "E0762", line, col - 1, m);
                }
                continue;
        }
        tv_push(out, &t);
    }

    rs_tok_t eof; memset(&eof, 0, sizeof(eof));
    eof.type = RT_EOF; eof.line = line; eof.col = col;
    tv_push(out, &eof);
    return (ctx && ctx->diags.errors > 0) ? -1 : 0;
}
