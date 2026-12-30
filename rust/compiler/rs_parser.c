#include "rs_common.h"
#include <ctype.h>

typedef struct rs_parser {
    const rs_tok_vec_t *toks;
    int pos;
    rs_ctx_t *ctx;
} rs_parser_t;

rs_node_t *rs_node_new(rs_node_kind_t k, int line, int col) {
    rs_node_t *n = (rs_node_t *)calloc(1, sizeof(rs_node_t));
    if (!n) { fprintf(stderr, "rustc: out of memory\n"); exit(1); }
    n->kind = k; n->line = line; n->col = col;
    return n;
}

void rs_node_add(rs_node_t *p, rs_node_t *c) {
    if (!p || !c) return;
    if (p->nkids >= p->kcap) {
        int nc = p->kcap ? p->kcap * 2 : 8;
        p->kids = (rs_node_t **)realloc(p->kids, (size_t)nc * sizeof(rs_node_t *));
        p->kcap = nc;
    }
    p->kids[p->nkids++] = c;
}

void rs_node_free(rs_node_t *n) {
    if (!n) return;
    for (int i = 0; i < n->nkids; i++) rs_node_free(n->kids[i]);
    free(n->kids);
    rs_node_free(n->a);
    rs_node_free(n->b);
    rs_node_free(n->c);
    free(n);
}

void rs_diag_emit(rs_ctx_t *ctx, int is_warn, const char *code,
                  int line, int col, const char *msg) {
    if (!ctx || ctx->diags.count >= RS_MAX_DIAGS) return;
    rs_diag_t *d = &ctx->diags.items[ctx->diags.count++];
    snprintf(d->code, sizeof(d->code), "%s", code ? code : "E0000");
    snprintf(d->msg, sizeof(d->msg), "%s", msg ? msg : "error");
    snprintf(d->file, sizeof(d->file), "%s", ctx->filename ? ctx->filename : "<input>");
    d->line = line; d->col = col; d->is_warn = is_warn;
    if (!is_warn) ctx->diags.errors++;
}

static void print_source_line(FILE *out, const char *src, int line, int col) {
    if (!src || line < 1) return;
    const char *p = src;
    int cur = 1;
    while (*p && cur < line) {
        if (*p == '\n') cur++;
        p++;
    }
    if (cur != line) return;
    const char *eol = strchr(p, '\n');
    int len = eol ? (int)(eol - p) : (int)strlen(p);
    fprintf(out, "   |\n%2d | %.*s\n   | ", line, len, p);
    for (int i = 1; i < col; i++) fputc(' ', out);
    fputs("^^^\n", out);
}

void rs_diags_print(const rs_ctx_t *ctx, FILE *out) {
    if (!ctx || !out) return;
    for (int i = 0; i < ctx->diags.count; i++) {
        const rs_diag_t *d = &ctx->diags.items[i];
        fprintf(out, "%s[%s]: %s\n  --> %s:%d:%d\n",
                d->is_warn ? "warning" : "error",
                d->code, d->msg, d->file, d->line, d->col);
        print_source_line(out, ctx->src, d->line, d->col);
    }
}

static const rs_tok_t *pk(const rs_parser_t *P, int off) {
    int idx = P->pos + off;
    if (idx < 0) idx = 0;
    if (idx >= P->toks->len) idx = P->toks->len - 1;
    return &P->toks->data[idx];
}

static const rs_tok_t *cur(const rs_parser_t *P) { return pk(P, 0); }
static const rs_tok_t *adv(rs_parser_t *P) {
    const rs_tok_t *t = cur(P);
    if (P->pos < P->toks->len - 1) P->pos++;
    return t;
}

static int eat(rs_parser_t *P, rs_tok_type_t ty) {
    if (cur(P)->type == ty) { adv(P); return 1; }
    return 0;
}

static int expect(rs_parser_t *P, rs_tok_type_t ty, const char *what) {
    if (cur(P)->type == ty) { adv(P); return 1; }
    char msg[128];
    snprintf(msg, sizeof(msg), "expected %s, found '%s'", what, cur(P)->text[0] ? cur(P)->text : "EOF");
    rs_diag_emit(P->ctx, 0, "E0001", cur(P)->line, cur(P)->col, msg);
    return 0;
}

rs_type_t rs_parse_type_name(const char *s) {
    rs_type_t t; memset(&t, 0, sizeof(t));
    if (!s || !*s || strcmp(s, "()") == 0) { t.kind = TY_UNIT; strcpy(t.name, "()"); return t; }
    while (*s == '&') s++;
    if (strncmp(s, "mut ", 4) == 0) s += 4;
    if (strncmp(s, "'", 1) == 0) { while (*s && *s != ' ') s++; while (*s == ' ') s++; }
    snprintf(t.name, sizeof(t.name), "%s", s);
    if (strcmp(s, "i8") == 0 || strcmp(s, "i16") == 0 || strcmp(s, "i32") == 0 ||
        strcmp(s, "i64") == 0 || strcmp(s, "i128") == 0 || strcmp(s, "isize") == 0) t.kind = TY_I64;
    else if (strcmp(s, "u8") == 0 || strcmp(s, "u16") == 0 || strcmp(s, "u32") == 0 ||
             strcmp(s, "u64") == 0 || strcmp(s, "u128") == 0 || strcmp(s, "usize") == 0) t.kind = TY_U64;
    else if (strcmp(s, "f32") == 0 || strcmp(s, "f64") == 0) t.kind = TY_F64;
    else if (strcmp(s, "bool") == 0) t.kind = TY_BOOL;
    else if (strcmp(s, "char") == 0) t.kind = TY_CHAR;
    else if (strcmp(s, "str") == 0 || strcmp(s, "&str") == 0) t.kind = TY_STR;
    else if (strcmp(s, "String") == 0) t.kind = TY_STRING;
    else if (strncmp(s, "Vec<", 4) == 0 || strcmp(s, "Vec") == 0) t.kind = TY_VEC;
    else if (strncmp(s, "HashMap<", 8) == 0 || strcmp(s, "HashMap") == 0) t.kind = TY_MAP;
    else if (strncmp(s, "Option<", 7) == 0 || strcmp(s, "Option") == 0) t.kind = TY_OPTION;
    else if (strncmp(s, "Result<", 7) == 0 || strcmp(s, "Result") == 0) t.kind = TY_RESULT;
    else if (strcmp(s, "Self") == 0) t.kind = TY_STRUCT;
    else t.kind = TY_STRUCT;
    return t;
}

static rs_type_t parse_type(rs_parser_t *P) {
    char buf[96]; buf[0] = '\0';
    int pos = 0;
    int is_ref = 0, is_mut = 0;
    while (cur(P)->type == RT_AMP) {
        adv(P); is_ref = 1;
        if (pos < 90) buf[pos++] = '&';
        if (cur(P)->type == RT_LIFETIME) adv(P);
        if (cur(P)->type == RT_MUT) { adv(P); is_mut = 1; }
    }
    if (cur(P)->type == RT_LPAREN) {
        adv(P);
        if (cur(P)->type == RT_RPAREN) {
            adv(P);
            rs_type_t t; memset(&t, 0, sizeof(t)); t.kind = TY_UNIT; strcpy(t.name, "()"); return t;
        }
        /* Tuple type: capture first element */
        rs_type_t first = parse_type(P);
        while (cur(P)->type != RT_RPAREN && cur(P)->type != RT_EOF) adv(P);
        eat(P, RT_RPAREN);
        return first;
    }
    if (cur(P)->type == RT_LBRACK) {
        adv(P);
        while (cur(P)->type != RT_RBRACK && cur(P)->type != RT_EOF) adv(P);
        eat(P, RT_RBRACK);
        rs_type_t t; memset(&t, 0, sizeof(t)); t.kind = TY_VEC; strcpy(t.name, "Vec<i64>"); return t;
    }
    if (cur(P)->type == RT_BANG) {
        adv(P);
        rs_type_t t; memset(&t, 0, sizeof(t)); t.kind = TY_UNIT; strcpy(t.name, "()"); return t;
    }
    if (cur(P)->type == RT_IDENT || cur(P)->type == RT_SELF_TYPE || cur(P)->type == RT_DYN) {
        if (cur(P)->type == RT_DYN) adv(P);
        const char *nm = adv(P)->text;
        pos = 0; buf[0] = '\0';
        size_t nl = strlen(nm);
        if (nl < sizeof(buf) - 1) { memcpy(buf, nm, nl + 1); pos = (int)nl; }
        while (eat(P, RT_DCOLON)) {
            if (cur(P)->type == RT_IDENT) {
                const char *sub = adv(P)->text;
                pos += snprintf(buf + pos, sizeof(buf) - (size_t)pos, "::%s", sub);
            }
        }
        if (cur(P)->type == RT_LT) {
            int depth = 1;
            adv(P);
            if (pos < 90) buf[pos++] = '<';
            while (cur(P)->type != RT_EOF && depth > 0) {
                if (cur(P)->type == RT_LT) { depth++; adv(P); if (pos < 90) buf[pos++] = '<'; }
                else if (cur(P)->type == RT_GT) { depth--; adv(P); if (pos < 90) buf[pos++] = '>'; }
                else if (cur(P)->type == RT_SHR) { depth -= 2; adv(P); if (pos < 89) { buf[pos++] = '>'; buf[pos++] = '>'; } }
                else {
                    const char *tx = adv(P)->text;
                    for (; *tx && pos < 90; tx++) buf[pos++] = *tx;
                }
            }
            buf[pos] = '\0';
        }
    }
    rs_type_t t = rs_parse_type_name(buf);
    if (is_ref && t.kind == TY_STR) t.kind = TY_STR;
    else if (is_ref) { t.elem_kind = (int)t.kind; if (is_mut) t.kind = TY_MUT_REF; }
    /* Preserve clean base struct/enum name */
    if (strcmp(buf, "&str") == 0) t.kind = TY_STR;
    return t;
}

static void skip_generics(rs_parser_t *P) {
    if (cur(P)->type != RT_LT) return;
    int depth = 1; adv(P);
    while (cur(P)->type != RT_EOF && depth > 0) {
        if (cur(P)->type == RT_LT) depth++;
        else if (cur(P)->type == RT_GT) depth--;
        else if (cur(P)->type == RT_SHR) depth -= 2;
        adv(P);
    }
}

static rs_node_t *parse_block(rs_parser_t *P);
static rs_node_t *parse_expr(rs_parser_t *P, int min_prec);

static int is_struct_lit_ahead(const rs_parser_t *P) {
    /* Look inside { ... } quickly: empty, or ident : expr, or ident } */
    if (pk(P, 0)->type != RT_LBRACE) return 0;
    if (pk(P, 1)->type == RT_RBRACE) return 1;
    if (pk(P, 1)->type == RT_IDENT && pk(P, 2)->type == RT_COLON) return 1;
    return 0;
}

static int binop_prec(rs_tok_type_t ty) {
    switch (ty) {
        case RT_EQ: case RT_PLUSEQ: case RT_MINUSEQ: case RT_STAREQ:
        case RT_SLASHEQ: case RT_PERCENTEQ: case RT_AMPEQ: case RT_PIPEEQ: case RT_CARETEQ:
            return 1;
        case RT_DOTDOT: case RT_DOTDOTEQ: return 2;
        case RT_PIPEPIPE: return 3;
        case RT_AMPAMP: return 4;
        case RT_EQEQ: case RT_NEQ: case RT_LT: case RT_LE: case RT_GT: case RT_GE: return 5;
        case RT_PIPE: return 6;
        case RT_CARET: return 7;
        case RT_AMP: return 8;
        case RT_SHL: case RT_SHR: return 9;
        case RT_PLUS: case RT_MINUS: return 10;
        case RT_STAR: case RT_SLASH: case RT_PERCENT: return 11;
        case RT_AS: return 12;
        default: return 0;
    }
}

static rs_node_t *parse_macro_call(rs_parser_t *P, const char *name, int line, int col) {
    rs_node_t *m = rs_node_new(RN_MACRO, line, col);
    snprintf(m->name, sizeof(m->name), "%s", name);
    rs_tok_type_t close = RT_RPAREN;
    if (eat(P, RT_LPAREN)) close = RT_RPAREN;
    else if (eat(P, RT_LBRACK)) close = RT_RBRACK;
    else if (eat(P, RT_LBRACE)) close = RT_RBRACE;
    else return m;
    while (cur(P)->type != close && cur(P)->type != RT_EOF) {
        rs_node_add(m, parse_expr(P, 0));
        if (!eat(P, RT_COMMA)) break;
    }
    eat(P, close);
    return m;
}

static rs_node_t *parse_match(rs_parser_t *P, int line, int col) {
    rs_node_t *n = rs_node_new(RN_MATCH, line, col);
    n->a = parse_expr(P, 0);
    expect(P, RT_LBRACE, "'{'");
    while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) {
        rs_node_t *arm = rs_node_new(RN_MATCH_ARM, cur(P)->line, cur(P)->col);
        /* Parse pattern (supports OR patterns a | b, ranges a..=b, Enum::Var(x), Some(x), None, Ok(v), Err(e), _) */
        int first_pat = 1;
        while (1) {
            if (!first_pat && !eat(P, RT_PIPE)) break;
            first_pat = 0;
            if (cur(P)->type == RT_UNDERSCORE) {
                adv(P);
                rs_node_add(arm, rs_node_new(RN_IDENT, arm->line, arm->col));
                strcpy(arm->kids[arm->nkids - 1]->name, "_");
            } else if (cur(P)->type == RT_INT) {
                const rs_tok_t *tk = adv(P);
                rs_node_t *lit = rs_node_new(RN_INT, tk->line, tk->col);
                lit->ival = tk->ival;
                if (cur(P)->type == RT_DOTDOTEQ || cur(P)->type == RT_DOTDOT) {
                    int inc = (cur(P)->type == RT_DOTDOTEQ);
                    adv(P);
                    rs_node_t *rng = rs_node_new(RN_RANGE, tk->line, tk->col);
                    rng->flag_inclusive = inc;
                    rng->a = lit;
                    rng->b = parse_expr(P, 3);
                    rs_node_add(arm, rng);
                } else rs_node_add(arm, lit);
            } else if (cur(P)->type == RT_MINUS && pk(P, 1)->type == RT_INT) {
                adv(P);
                const rs_tok_t *tk = adv(P);
                rs_node_t *lit = rs_node_new(RN_INT, tk->line, tk->col);
                lit->ival = -tk->ival;
                rs_node_add(arm, lit);
            } else if (cur(P)->type == RT_STR) {
                const rs_tok_t *tk = adv(P);
                rs_node_t *lit = rs_node_new(RN_STR, tk->line, tk->col);
                snprintf(lit->name, sizeof(lit->name), "%s", tk->text);
                rs_node_add(arm, lit);
            } else if (cur(P)->type == RT_CHAR) {
                const rs_tok_t *tk = adv(P);
                rs_node_t *lit = rs_node_new(RN_CHAR, tk->line, tk->col);
                lit->ival = tk->ival;
                rs_node_add(arm, lit);
            } else if (cur(P)->type == RT_TRUE || cur(P)->type == RT_FALSE) {
                const rs_tok_t *tk = adv(P);
                rs_node_t *lit = rs_node_new(RN_BOOL, tk->line, tk->col);
                lit->ival = (tk->type == RT_TRUE);
                rs_node_add(arm, lit);
            } else if (cur(P)->type == RT_IDENT || cur(P)->type == RT_SELF_TYPE) {
                char pb[128];
                snprintf(pb, sizeof(pb), "%s", adv(P)->text);
                while (eat(P, RT_DCOLON)) {
                    if (cur(P)->type == RT_IDENT) {
                        size_t pl = strlen(pb);
                        snprintf(pb + pl, sizeof(pb) - pl, "::%s", adv(P)->text);
                    }
                }
                rs_node_t *pat = rs_node_new(RN_PATH, arm->line, arm->col);
                snprintf(pat->name, sizeof(pat->name), "%s", pb);
                if (eat(P, RT_LPAREN)) {
                    if (cur(P)->type != RT_RPAREN) {
                        snprintf(pat->params_raw, sizeof(pat->params_raw), "%s", cur(P)->text);
                        adv(P);
                    }
                    eat(P, RT_RPAREN);
                }
                rs_node_add(arm, pat);
            } else {
                break;
            }
            if (cur(P)->type != RT_PIPE) break;
        }
        /* Optional match guard: if cond */
        if (eat(P, RT_IF)) {
            arm->b = parse_expr(P, 0);
        }
        expect(P, RT_FATARROW, "'=>'");
        if (cur(P)->type == RT_LBRACE) arm->a = parse_block(P);
        else arm->a = parse_expr(P, 0);
        eat(P, RT_COMMA);
        rs_node_add(n, arm);
    }
    expect(P, RT_RBRACE, "'}'");
    return n;
}

static rs_node_t *parse_if(rs_parser_t *P, int line, int col) {
    if (eat(P, RT_LET)) {
        rs_node_t *n = rs_node_new(RN_IF_LET, line, col);
        char pb[128]; snprintf(pb, sizeof(pb), "%s", cur(P)->text); adv(P);
        while (eat(P, RT_DCOLON)) {
            if (cur(P)->type == RT_IDENT) {
                size_t pl = strlen(pb);
                snprintf(pb + pl, sizeof(pb) - pl, "::%s", adv(P)->text);
            }
        }
        snprintf(n->name, sizeof(n->name), "%s", pb);
        if (eat(P, RT_LPAREN)) {
            if (cur(P)->type != RT_RPAREN) {
                snprintf(n->params_raw, sizeof(n->params_raw), "%s", cur(P)->text);
                adv(P);
            }
            eat(P, RT_RPAREN);
        }
        expect(P, RT_EQ, "'='");
        n->a = parse_expr(P, 0);
        n->b = parse_block(P);
        if (eat(P, RT_ELSE)) {
            if (cur(P)->type == RT_IF) { adv(P); n->c = parse_if(P, cur(P)->line, cur(P)->col); }
            else n->c = parse_block(P);
        }
        return n;
    }
    rs_node_t *n = rs_node_new(RN_IF, line, col);
    n->a = parse_expr(P, 0);
    n->b = parse_block(P);
    if (eat(P, RT_ELSE)) {
        if (cur(P)->type == RT_IF) { adv(P); n->c = parse_if(P, cur(P)->line, cur(P)->col); }
        else n->c = parse_block(P);
    }
    return n;
}

static rs_node_t *parse_primary(rs_parser_t *P) {
    const rs_tok_t *t = cur(P);
    if (t->type == RT_INT) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_INT, t->line, t->col);
        n->ival = t->ival;
        n->ty.kind = (t->suffix[0] == 'u') ? TY_U64 : TY_I64;
        return n;
    }
    if (t->type == RT_FLOAT) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_FLOAT, t->line, t->col);
        n->fval = t->fval; n->ty.kind = TY_F64;
        return n;
    }
    if (t->type == RT_STR) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_STR, t->line, t->col);
        snprintf(n->name, sizeof(n->name), "%s", t->text);
        n->ty.kind = TY_STR;
        return n;
    }
    if (t->type == RT_CHAR) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_CHAR, t->line, t->col);
        n->ival = t->ival; n->ty.kind = TY_CHAR;
        return n;
    }
    if (t->type == RT_TRUE || t->type == RT_FALSE) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_BOOL, t->line, t->col);
        n->ival = (t->type == RT_TRUE); n->ty.kind = TY_BOOL;
        return n;
    }
    if (t->type == RT_LPAREN) {
        adv(P);
        if (eat(P, RT_RPAREN)) return rs_node_new(RN_UNIT, t->line, t->col);
        rs_node_t *e = parse_expr(P, 0);
        if (eat(P, RT_COMMA)) {
            rs_node_t *tup = rs_node_new(RN_TUPLE, t->line, t->col);
            rs_node_add(tup, e);
            while (cur(P)->type != RT_RPAREN && cur(P)->type != RT_EOF) {
                rs_node_add(tup, parse_expr(P, 0));
                if (!eat(P, RT_COMMA)) break;
            }
            expect(P, RT_RPAREN, "')'");
            return tup;
        }
        expect(P, RT_RPAREN, "')'");
        return e;
    }
    if (t->type == RT_LBRACK) {
        adv(P);
        rs_node_t *arr = rs_node_new(RN_ARRAY_LIT, t->line, t->col);
        arr->ty.kind = TY_VEC;
        if (cur(P)->type != RT_RBRACK) {
            rs_node_t *first = parse_expr(P, 0);
            if (eat(P, RT_SEMI)) {
                rs_node_t *cnt = parse_expr(P, 0);
                arr->a = first; arr->b = cnt;
            } else {
                rs_node_add(arr, first);
                while (eat(P, RT_COMMA)) {
                    if (cur(P)->type == RT_RBRACK) break;
                    rs_node_add(arr, parse_expr(P, 0));
                }
            }
        }
        expect(P, RT_RBRACK, "']'");
        return arr;
    }
    if (t->type == RT_LBRACE) return parse_block(P);
    if (t->type == RT_IF) { adv(P); return parse_if(P, t->line, t->col); }
    if (t->type == RT_MATCH) { adv(P); return parse_match(P, t->line, t->col); }
    if (t->type == RT_WHILE) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_WHILE, t->line, t->col);
        n->a = parse_expr(P, 0);
        n->b = parse_block(P);
        return n;
    }
    if (t->type == RT_LOOP) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_LOOP, t->line, t->col);
        n->a = parse_block(P);
        return n;
    }
    if (t->type == RT_FOR) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_FOR, t->line, t->col);
        if (cur(P)->type == RT_IDENT || cur(P)->type == RT_UNDERSCORE) {
            snprintf(n->name, sizeof(n->name), "%s", adv(P)->text);
        }
        expect(P, RT_IN, "'in'");
        n->a = parse_expr(P, 0);
        n->b = parse_block(P);
        return n;
    }
    if (t->type == RT_RETURN) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_RETURN, t->line, t->col);
        if (cur(P)->type != RT_SEMI && cur(P)->type != RT_RBRACE && cur(P)->type != RT_COMMA)
            n->a = parse_expr(P, 0);
        return n;
    }
    if (t->type == RT_BREAK) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_BREAK, t->line, t->col);
        if (cur(P)->type != RT_SEMI && cur(P)->type != RT_RBRACE && cur(P)->type != RT_COMMA)
            n->a = parse_expr(P, 0);
        return n;
    }
    if (t->type == RT_CONTINUE) { adv(P); return rs_node_new(RN_CONTINUE, t->line, t->col); }
    /* Closure: |a, b| expr  or  move |a| expr */
    if (t->type == RT_MOVE || t->type == RT_PIPE || t->type == RT_PIPEPIPE) {
        if (t->type == RT_MOVE) adv(P);
        rs_node_t *cl = rs_node_new(RN_CLOSURE, t->line, t->col);
        if (eat(P, RT_PIPEPIPE)) {
            /* 0 args */
        } else if (eat(P, RT_PIPE)) {
            while (cur(P)->type != RT_PIPE && cur(P)->type != RT_EOF) {
                rs_node_t *pr = rs_node_new(RN_PARAM, cur(P)->line, cur(P)->col);
                snprintf(pr->name, sizeof(pr->name), "%s", adv(P)->text);
                if (eat(P, RT_COLON)) pr->ty = parse_type(P);
                rs_node_add(cl, pr);
                if (!eat(P, RT_COMMA)) break;
            }
            expect(P, RT_PIPE, "'|'");
        }
        if (cur(P)->type == RT_LBRACE) cl->a = parse_block(P);
        else cl->a = parse_expr(P, 0);
        return cl;
    }
    /* Prefix unary ops */
    if (t->type == RT_MINUS || t->type == RT_BANG || t->type == RT_STAR || t->type == RT_AMP) {
        adv(P);
        rs_node_t *u = rs_node_new(RN_UNOP, t->line, t->col);
        if (t->type == RT_AMP && eat(P, RT_MUT)) { strcpy(u->op, "&mut"); u->flag_borrow_mut = 1; }
        else snprintf(u->op, sizeof(u->op), "%s", t->text);
        u->a = parse_expr(P, 13);
        return u;
    }
    if (t->type == RT_DOTDOT) {
        adv(P);
        rs_node_t *rng = rs_node_new(RN_RANGE, t->line, t->col);
        rng->a = rs_node_new(RN_INT, t->line, t->col);
        rng->b = parse_expr(P, 3);
        return rng;
    }
    /* Identifier / path / macro / struct literal */
    if (t->type == RT_IDENT || t->type == RT_SELF || t->type == RT_SELF_TYPE || t->type == RT_UNDERSCORE) {
        char path[128];
        snprintf(path, sizeof(path), "%s", adv(P)->text);
        int is_path = 0;
        while (eat(P, RT_DCOLON)) {
            is_path = 1;
            if (cur(P)->type == RT_LT) { skip_generics(P); continue; }
            if (cur(P)->type == RT_IDENT || cur(P)->type == RT_SELF_TYPE || cur(P)->type == RT_STAR) {
                size_t pl = strlen(path);
                snprintf(path + pl, sizeof(path) - pl, "::%s", adv(P)->text);
            }
        }
        if (eat(P, RT_BANG)) {
            return parse_macro_call(P, path, t->line, t->col);
        }
        if (isupper((unsigned char)path[0]) && is_struct_lit_ahead(P)) {
            adv(P); /* '{' */
            rs_node_t *sl = rs_node_new(RN_STRUCT_LIT, t->line, t->col);
            snprintf(sl->name, sizeof(sl->name), "%s", path);
            sl->ty = rs_parse_type_name(path);
            while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) {
                rs_node_t *fi = rs_node_new(RN_FIELD_INIT, cur(P)->line, cur(P)->col);
                snprintf(fi->name, sizeof(fi->name), "%s", adv(P)->text);
                if (eat(P, RT_COLON)) fi->a = parse_expr(P, 0);
                else {
                    rs_node_t *id = rs_node_new(RN_IDENT, fi->line, fi->col);
                    snprintf(id->name, sizeof(id->name), "%s", fi->name);
                    fi->a = id;
                }
                rs_node_add(sl, fi);
                if (!eat(P, RT_COMMA)) break;
            }
            expect(P, RT_RBRACE, "'}'");
            return sl;
        }
        rs_node_t *n = rs_node_new(is_path ? RN_PATH : RN_IDENT, t->line, t->col);
        snprintf(n->name, sizeof(n->name), "%s", path);
        return n;
    }

    char m[96];
    snprintf(m, sizeof(m), "unexpected token '%s' in expression", t->text[0] ? t->text : "EOF");
    rs_diag_emit(P->ctx, 0, "E0002", t->line, t->col, m);
    adv(P);
    return rs_node_new(RN_UNIT, t->line, t->col);
}

static rs_node_t *parse_postfix(rs_parser_t *P) {
    rs_node_t *e = parse_primary(P);
    while (1) {
        if (cur(P)->type == RT_LPAREN) {
            int ln = cur(P)->line, cl = cur(P)->col;
            adv(P);
            rs_node_t *call = rs_node_new(RN_CALL, ln, cl);
            call->a = e;
            while (cur(P)->type != RT_RPAREN && cur(P)->type != RT_EOF) {
                rs_node_add(call, parse_expr(P, 0));
                if (!eat(P, RT_COMMA)) break;
            }
            expect(P, RT_RPAREN, "')'");
            e = call;
        } else if (cur(P)->type == RT_DOT) {
            int ln = cur(P)->line, cl = cur(P)->col;
            adv(P);
            if (cur(P)->type == RT_AWAIT) { adv(P); continue; }
            char mem[64];
            if (cur(P)->type == RT_IDENT || cur(P)->type == RT_INT) {
                snprintf(mem, sizeof(mem), "%s", adv(P)->text);
            } else {
                strcpy(mem, "");
            }
            /* Optional turbofish ::<T> */
            if (cur(P)->type == RT_DCOLON && pk(P, 1)->type == RT_LT) { adv(P); skip_generics(P); }
            if (eat(P, RT_LPAREN)) {
                rs_node_t *mc = rs_node_new(RN_METHOD, ln, cl);
                mc->a = e;
                snprintf(mc->name, sizeof(mc->name), "%s", mem);
                while (cur(P)->type != RT_RPAREN && cur(P)->type != RT_EOF) {
                    rs_node_add(mc, parse_expr(P, 0));
                    if (!eat(P, RT_COMMA)) break;
                }
                expect(P, RT_RPAREN, "')'");
                e = mc;
            } else {
                rs_node_t *fl = rs_node_new(RN_FIELD, ln, cl);
                fl->a = e;
                snprintf(fl->name, sizeof(fl->name), "%s", mem);
                e = fl;
            }
        } else if (cur(P)->type == RT_LBRACK) {
            int ln = cur(P)->line, cl = cur(P)->col;
            adv(P);
            rs_node_t *ix = rs_node_new(RN_INDEX, ln, cl);
            ix->a = e;
            ix->b = parse_expr(P, 0);
            expect(P, RT_RBRACK, "']'");
            e = ix;
        } else if (cur(P)->type == RT_QUEST) {
            int ln = cur(P)->line, cl = cur(P)->col;
            adv(P);
            rs_node_t *tr = rs_node_new(RN_TRY, ln, cl);
            tr->a = e;
            e = tr;
        } else {
            break;
        }
    }
    return e;
}

static rs_node_t *parse_expr(rs_parser_t *P, int min_prec) {
    rs_node_t *lhs = parse_postfix(P);
    while (1) {
        rs_tok_type_t op = cur(P)->type;
        int prec = binop_prec(op);
        if (prec == 0 || prec < min_prec) break;
        const rs_tok_t *optok = adv(P);
        if (op == RT_AS) {
            rs_node_t *cs = rs_node_new(RN_CAST, optok->line, optok->col);
            cs->a = lhs;
            cs->ty = parse_type(P);
            lhs = cs;
            continue;
        }
        if (op == RT_DOTDOT || op == RT_DOTDOTEQ) {
            rs_node_t *rng = rs_node_new(RN_RANGE, optok->line, optok->col);
            rng->flag_inclusive = (op == RT_DOTDOTEQ);
            rng->a = lhs;
            rng->b = parse_expr(P, prec + 1);
            lhs = rng;
            continue;
        }
        int next_prec = (prec == 1) ? prec : prec + 1; /* assignment is right-assoc */
        rs_node_t *rhs = parse_expr(P, next_prec);
        rs_node_t *bn = rs_node_new((prec == 1) ? RN_ASSIGN : RN_BINOP, optok->line, optok->col);
        snprintf(bn->op, sizeof(bn->op), "%s", optok->text);
        bn->a = lhs;
        bn->b = rhs;
        lhs = bn;
    }
    return lhs;
}

static rs_node_t *parse_stmt(rs_parser_t *P, int *is_tail) {
    *is_tail = 0;
    const rs_tok_t *t = cur(P);
    if (t->type == RT_LET) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_LET, t->line, t->col);
        if (eat(P, RT_MUT)) n->flag_mut = 1;
        if (cur(P)->type == RT_IDENT || cur(P)->type == RT_UNDERSCORE) {
            snprintf(n->name, sizeof(n->name), "%s", adv(P)->text);
        } else {
            /* Destructuring tuple pattern fallback */
            if (eat(P, RT_LPAREN)) {
                while (cur(P)->type != RT_RPAREN && cur(P)->type != RT_EOF) adv(P);
                eat(P, RT_RPAREN);
            }
            strcpy(n->name, "_pat");
        }
        if (eat(P, RT_COLON)) n->ty = parse_type(P);
        if (eat(P, RT_EQ)) n->a = parse_expr(P, 0);
        eat(P, RT_SEMI);
        return n;
    }
    if (t->type == RT_CONST || t->type == RT_STATIC) {
        adv(P);
        rs_node_t *n = rs_node_new(RN_CONST, t->line, t->col);
        snprintf(n->name, sizeof(n->name), "%s", adv(P)->text);
        if (eat(P, RT_COLON)) n->ty = parse_type(P);
        if (eat(P, RT_EQ)) n->a = parse_expr(P, 0);
        eat(P, RT_SEMI);
        return n;
    }
    if (t->type == RT_USE) {
        adv(P);
        while (cur(P)->type != RT_SEMI && cur(P)->type != RT_EOF) adv(P);
        eat(P, RT_SEMI);
        return rs_node_new(RN_USE, t->line, t->col);
    }
    rs_node_t *e = parse_expr(P, 0);
    if (eat(P, RT_SEMI)) {
        rs_node_t *es = rs_node_new(RN_EXPR_STMT, t->line, t->col);
        es->a = e;
        return es;
    }
    if (cur(P)->type == RT_RBRACE) {
        *is_tail = 1;
        return e;
    }
    rs_node_t *es = rs_node_new(RN_EXPR_STMT, t->line, t->col);
    es->a = e;
    return es;
}

static rs_node_t *parse_block(rs_parser_t *P) {
    int ln = cur(P)->line, cl = cur(P)->col;
    expect(P, RT_LBRACE, "'{'");
    rs_node_t *blk = rs_node_new(RN_BLOCK, ln, cl);
    while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) {
        if (cur(P)->type == RT_DOC_COMMENT) { adv(P); continue; }
        if (eat(P, RT_SEMI)) continue;
        int tail = 0;
        rs_node_t *st = parse_stmt(P, &tail);
        rs_node_add(blk, st);
        if (tail) blk->ret_tail = 1;
    }
    expect(P, RT_RBRACE, "'}'");
    return blk;
}

static rs_node_t *parse_fn(rs_parser_t *P, int is_pub, int is_test, const char *doc, const char *owner) {
    int ln = cur(P)->line, cl = cur(P)->col;
    adv(P); /* 'fn' */
    rs_node_t *fn = rs_node_new(RN_FN, ln, cl);
    fn->flag_pub = is_pub; fn->flag_test = is_test;
    if (doc) snprintf(fn->doc, sizeof(fn->doc), "%s", doc);
    if (owner) snprintf(fn->self_type, sizeof(fn->self_type), "%s", owner);
    snprintf(fn->name, sizeof(fn->name), "%s", adv(P)->text);
    skip_generics(P);
    expect(P, RT_LPAREN, "'('");
    while (cur(P)->type != RT_RPAREN && cur(P)->type != RT_EOF) {
        rs_node_t *pr = rs_node_new(RN_PARAM, cur(P)->line, cur(P)->col);
        if (cur(P)->type == RT_AMP) {
            adv(P);
            pr->flag_ref = 1;
            if (eat(P, RT_MUT)) pr->flag_mut = 1;
            if (eat(P, RT_SELF)) {
                strcpy(pr->name, "self");
                if (owner) pr->ty = rs_parse_type_name(owner);
                rs_node_add(fn, pr);
                eat(P, RT_COMMA);
                continue;
            }
        }
        if (eat(P, RT_MUT)) pr->flag_mut = 1;
        if (cur(P)->type == RT_SELF) {
            adv(P);
            strcpy(pr->name, "self");
            if (owner) pr->ty = rs_parse_type_name(owner);
        } else {
            snprintf(pr->name, sizeof(pr->name), "%s", adv(P)->text);
            expect(P, RT_COLON, "':'");
            pr->ty = parse_type(P);
        }
        rs_node_add(fn, pr);
        if (!eat(P, RT_COMMA)) break;
    }
    expect(P, RT_RPAREN, "')'");
    if (eat(P, RT_ARROW)) fn->ty = parse_type(P);
    else { fn->ty.kind = TY_UNIT; strcpy(fn->ty.name, "()"); }
    if (cur(P)->type == RT_WHERE) {
        while (cur(P)->type != RT_LBRACE && cur(P)->type != RT_SEMI && cur(P)->type != RT_EOF) adv(P);
    }
    if (eat(P, RT_SEMI)) fn->a = NULL;
    else fn->a = parse_block(P);
    return fn;
}

static rs_node_t *parse_item(rs_parser_t *P) {
    char doc[512]; doc[0] = '\0';
    int is_test = 0, has_derive = 0;
    while (cur(P)->type == RT_DOC_COMMENT || cur(P)->type == RT_HASH) {
        if (cur(P)->type == RT_DOC_COMMENT) {
            const char *tx = adv(P)->text;
            size_t dl = strlen(doc);
            if (dl + strlen(tx) + 2 < sizeof(doc)) {
                if (dl > 0) doc[dl++] = '\n';
                strcpy(doc + dl, tx);
            }
        } else {
            adv(P); /* '#' */
            eat(P, RT_BANG);
            if (eat(P, RT_LBRACK)) {
                int depth = 1;
                while (cur(P)->type != RT_EOF && depth > 0) {
                    if (strcmp(cur(P)->text, "test") == 0) is_test = 1;
                    if (strcmp(cur(P)->text, "derive") == 0) has_derive = 1;
                    if (cur(P)->type == RT_LBRACK) depth++;
                    else if (cur(P)->type == RT_RBRACK) depth--;
                    adv(P);
                }
            }
        }
    }
    (void)has_derive;
    int is_pub = eat(P, RT_PUB);
    if (cur(P)->type == RT_FN) return parse_fn(P, is_pub, is_test, doc, NULL);
    if (cur(P)->type == RT_STRUCT) {
        int ln = cur(P)->line, cl = cur(P)->col;
        adv(P);
        rs_node_t *st = rs_node_new(RN_STRUCT, ln, cl);
        st->flag_pub = is_pub;
        snprintf(st->doc, sizeof(st->doc), "%s", doc);
        snprintf(st->name, sizeof(st->name), "%s", adv(P)->text);
        skip_generics(P);
        if (eat(P, RT_SEMI)) return st;
        if (eat(P, RT_LBRACE)) {
            while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) {
                while (cur(P)->type == RT_DOC_COMMENT) adv(P);
                int fpub = eat(P, RT_PUB);
                if (cur(P)->type == RT_RBRACE) break;
                rs_node_t *fl = rs_node_new(RN_FIELD, cur(P)->line, cur(P)->col);
                fl->flag_pub = fpub;
                snprintf(fl->name, sizeof(fl->name), "%s", adv(P)->text);
                expect(P, RT_COLON, "':'");
                fl->ty = parse_type(P);
                rs_node_add(st, fl);
                if (!eat(P, RT_COMMA)) break;
            }
            expect(P, RT_RBRACE, "'}'");
        }
        return st;
    }
    if (cur(P)->type == RT_ENUM) {
        int ln = cur(P)->line, cl = cur(P)->col;
        adv(P);
        rs_node_t *en = rs_node_new(RN_ENUM, ln, cl);
        en->flag_pub = is_pub;
        snprintf(en->doc, sizeof(en->doc), "%s", doc);
        snprintf(en->name, sizeof(en->name), "%s", adv(P)->text);
        skip_generics(P);
        expect(P, RT_LBRACE, "'{'");
        while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) {
            if (cur(P)->type == RT_DOC_COMMENT) { adv(P); continue; }
            rs_node_t *v = rs_node_new(RN_ENUM_VAR, cur(P)->line, cur(P)->col);
            snprintf(v->name, sizeof(v->name), "%s", adv(P)->text);
            if (eat(P, RT_LPAREN)) {
                v->ty = parse_type(P);
                v->flag_ref = 1; /* has payload */
                while (cur(P)->type != RT_RPAREN && cur(P)->type != RT_EOF) adv(P);
                eat(P, RT_RPAREN);
            }
            rs_node_add(en, v);
            if (!eat(P, RT_COMMA)) break;
        }
        expect(P, RT_RBRACE, "'}'");
        return en;
    }
    if (cur(P)->type == RT_IMPL) {
        int ln = cur(P)->line, cl = cur(P)->col;
        adv(P);
        skip_generics(P);
        rs_node_t *im = rs_node_new(RN_IMPL, ln, cl);
        char first[64]; snprintf(first, sizeof(first), "%s", adv(P)->text);
        skip_generics(P);
        if (eat(P, RT_FOR)) {
            snprintf(im->trait_name, sizeof(im->trait_name), "%s", first);
            snprintf(im->self_type, sizeof(im->self_type), "%s", adv(P)->text);
            skip_generics(P);
        } else {
            snprintf(im->self_type, sizeof(im->self_type), "%s", first);
        }
        expect(P, RT_LBRACE, "'{'");
        while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) {
            char mdoc[512]; mdoc[0] = '\0';
            while (cur(P)->type == RT_DOC_COMMENT) {
                snprintf(mdoc, sizeof(mdoc), "%s", adv(P)->text);
            }
            int mpub = eat(P, RT_PUB);
            if (cur(P)->type == RT_FN) {
                rs_node_add(im, parse_fn(P, mpub, 0, mdoc, im->self_type));
            } else {
                adv(P);
            }
        }
        expect(P, RT_RBRACE, "'}'");
        return im;
    }
    if (cur(P)->type == RT_TRAIT) {
        int ln = cur(P)->line, cl = cur(P)->col;
        adv(P);
        rs_node_t *tr = rs_node_new(RN_TRAIT, ln, cl);
        tr->flag_pub = is_pub;
        snprintf(tr->doc, sizeof(tr->doc), "%s", doc);
        snprintf(tr->name, sizeof(tr->name), "%s", adv(P)->text);
        skip_generics(P);
        expect(P, RT_LBRACE, "'{'");
        while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) {
            while (cur(P)->type == RT_DOC_COMMENT) adv(P);
            if (cur(P)->type == RT_FN) rs_node_add(tr, parse_fn(P, 0, 0, "", tr->name));
            else adv(P);
        }
        expect(P, RT_RBRACE, "'}'");
        return tr;
    }
    if (cur(P)->type == RT_CONST || cur(P)->type == RT_STATIC) {
        int ln = cur(P)->line, cl = cur(P)->col;
        adv(P);
        rs_node_t *c = rs_node_new(RN_CONST, ln, cl);
        c->flag_pub = is_pub;
        snprintf(c->doc, sizeof(c->doc), "%s", doc);
        snprintf(c->name, sizeof(c->name), "%s", adv(P)->text);
        if (eat(P, RT_COLON)) c->ty = parse_type(P);
        if (eat(P, RT_EQ)) c->a = parse_expr(P, 0);
        eat(P, RT_SEMI);
        return c;
    }
    if (cur(P)->type == RT_USE) {
        int ln = cur(P)->line, cl = cur(P)->col;
        adv(P);
        rs_node_t *u = rs_node_new(RN_USE, ln, cl);
        while (cur(P)->type != RT_SEMI && cur(P)->type != RT_EOF) {
            size_t nl = strlen(u->name);
            if (nl + strlen(cur(P)->text) + 1 < sizeof(u->name)) strcat(u->name, cur(P)->text);
            adv(P);
        }
        eat(P, RT_SEMI);
        return u;
    }
    if (cur(P)->type == RT_MOD) {
        int ln = cur(P)->line, cl = cur(P)->col;
        adv(P);
        rs_node_t *m = rs_node_new(RN_MOD, ln, cl);
        snprintf(m->name, sizeof(m->name), "%s", adv(P)->text);
        if (eat(P, RT_LBRACE)) {
            while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) rs_node_add(m, parse_item(P));
            eat(P, RT_RBRACE);
        } else eat(P, RT_SEMI);
        return m;
    }
    if (cur(P)->type == RT_TYPE) {
        int ln = cur(P)->line, cl = cur(P)->col;
        adv(P);
        rs_node_t *ta = rs_node_new(RN_TYPE_ALIAS, ln, cl);
        snprintf(ta->name, sizeof(ta->name), "%s", adv(P)->text);
        if (eat(P, RT_EQ)) ta->ty = parse_type(P);
        eat(P, RT_SEMI);
        return ta;
    }
    if (cur(P)->type == RT_EXTERN) {
        adv(P);
        if (cur(P)->type == RT_STR) adv(P);
        if (eat(P, RT_LBRACE)) {
            while (cur(P)->type != RT_RBRACE && cur(P)->type != RT_EOF) adv(P);
            eat(P, RT_RBRACE);
        }
        return rs_node_new(RN_USE, cur(P)->line, cur(P)->col);
    }
    adv(P);
    return NULL;
}

rs_node_t *rs_parse(const rs_tok_vec_t *toks, rs_ctx_t *ctx) {
    rs_parser_t P = { toks, 0, ctx };
    rs_node_t *prog = rs_node_new(RN_PROGRAM, 1, 1);
    while (cur(&P)->type != RT_EOF) {
        rs_node_t *it = parse_item(&P);
        if (it) rs_node_add(prog, it);
    }
    return prog;
}
