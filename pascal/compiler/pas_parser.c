/* Clean-room Borland Pascal 7.0 + Free Pascal recursive-descent parser & semantic builder. */
#include "pas_common.h"

/* ==================== Token Stream Helpers ==================== */
static pas_tok_t g_eof_tok = { TOK_EOF, 1, 1, "<eof>", 0, 0.0, 0, "" };

static pas_tok_t *peek_n(pas_ctx_t *ctx, int off) {
    int32_t idx = ctx->toks->pos + off;
    if (idx < 0 || idx >= ctx->toks->count) return &g_eof_tok;
    return &ctx->toks->items[idx];
}

static pas_tok_t *cur(pas_ctx_t *ctx) { return peek_n(ctx, 0); }

static pas_tok_t *adv(pas_ctx_t *ctx) {
    pas_tok_t *t = cur(ctx);
    if (ctx->toks->pos < ctx->toks->count) ctx->toks->pos++;
    return t;
}

static bool match(pas_ctx_t *ctx, pas_tok_kind_t k) {
    if (cur(ctx)->kind == k) { adv(ctx); return true; }
    return false;
}

static bool expect(pas_ctx_t *ctx, pas_tok_kind_t k) {
    if (cur(ctx)->kind == k) { adv(ctx); return true; }
    pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file,
              "Expected '%s' but got '%s'", pas_tok_name(k),
              cur(ctx)->text[0] ? cur(ctx)->text : pas_tok_name(cur(ctx)->kind));
    return false;
}

static bool is_ident_ci(pas_ctx_t *ctx, const char *s) {
    return cur(ctx)->kind == TOK_IDENT && pas_stricmp(cur(ctx)->text, s) == 0;
}

static int32_t alloc_local(pas_scope_t *sc, uint32_t sz) {
    if (sz == 0) sz = 4;
    uint32_t a = (sz >= 4) ? 4 : (sz == 2 ? 2 : 1);
    uint32_t lb = (uint32_t)sc->local_bytes + sz;
    lb = (lb + (a - 1U)) & ~(a - 1U);
    sc->local_bytes = (int32_t)lb;
    return -(int32_t)lb;
}

static void add_str_copy(pas_node_t *n, const char *s, int32_t len) {
    n->sval = (char *)pas_zalloc((size_t)len + 1);
    if (s && len > 0) memcpy(n->sval, s, (size_t)len);
    n->sval[len] = '\0';
    n->slen = len;
}

static int lookup_intrinsic(const char *name) {
    static const struct { const char *n; int id; } tbl[] = {
        {"Inc", INTR_INC}, {"Dec", INTR_DEC}, {"Ord", INTR_ORD}, {"Chr", INTR_CHR},
        {"Pred", INTR_PRED}, {"Succ", INTR_SUCC}, {"Odd", INTR_ODD}, {"Abs", INTR_ABS},
        {"Sqr", INTR_SQR}, {"Sqrt", INTR_SQRT}, {"Sin", INTR_SIN}, {"Cos", INTR_COS},
        {"Exp", INTR_EXP}, {"Ln", INTR_LN}, {"Arctan", INTR_ARCTAN}, {"Trunc", INTR_TRUNC},
        {"Round", INTR_ROUND}, {"Random", INTR_RANDOM}, {"Randomize", INTR_RANDOMIZE},
        {"SizeOf", INTR_SIZEOF}, {"High", INTR_HIGH}, {"Low", INTR_LOW},
        {"Length", INTR_LENGTH}, {"SetLength", INTR_SETLENGTH}, {"Copy", INTR_COPY},
        {"Pos", INTR_POS}, {"Delete", INTR_DELETE}, {"Insert", INTR_INSERT},
        {"Str", INTR_STR}, {"Val", INTR_VAL}, {"UpCase", INTR_UPCASE},
        {"Include", INTR_INCLUDE}, {"Exclude", INTR_EXCLUDE}, {"FillChar", INTR_FILLCHAR},
        {"Move", INTR_MOVE}, {"Assigned", INTR_ASSIGNED}, {"Addr", INTR_ADDR},
        {"Halt", INTR_HALT}, {"ParamCount", INTR_PARAMCOUNT}, {"ParamStr", INTR_PARAMSTR},
        {"GetMem", INTR_GETMEM}, {"FreeMem", INTR_FREEMEM},
        {"Assign", INTR_ASSIGN}, {"AssignFile", INTR_ASSIGN},
        {"Reset", INTR_RESET}, {"Rewrite", INTR_REWRITE}, {"Append", INTR_APPEND},
        {"Close", INTR_CLOSE}, {"CloseFile", INTR_CLOSE},
        {"EOF", INTR_EOF}, {"EOLn", INTR_EOLN}, {"IOResult", INTR_IORESULT},
        {"BlockRead", INTR_BLOCKREAD}, {"BlockWrite", INTR_BLOCKWRITE},
        {"FileSize", INTR_FILESIZE}, {"FilePos", INTR_FILEPOS}, {"Seek", INTR_SEEK},
        {"Erase", INTR_ERASE}, {"Rename", INTR_RENAME},
        {"MkDir", INTR_MKDIR}, {"RmDir", INTR_RMDIR}, {"ChDir", INTR_CHDIR},
        {"GetDir", INTR_GETDIR},
        {"UpperCase", INTR_UPPERCASE}, {"LowerCase", INTR_LOWERCASE},
        {"Trim", INTR_TRIM}, {"IntToStr", INTR_INTTOSTR}, {"FloatToStr", INTR_FLOATTOSTR},
        {"StrToInt", INTR_STRTOINT}, {"FileExists", INTR_FILEEXISTS},
        {"DirectoryExists", INTR_DIREXISTS}, {"Ptr", INTR_PTR},
        {"Lo", INTR_LO}, {"Hi", INTR_HI}, {"Swap", INTR_SWAP}, {"TypeOf", INTR_TYPEOF},
        {NULL, 0}
    };
    for (int i = 0; tbl[i].n; i++) {
        if (pas_stricmp(tbl[i].n, name) == 0) return tbl[i].id;
    }
    return 0;
}

/* Forward declarations */
static pas_type_t *parse_type(pas_ctx_t *ctx, const char *type_name_hint);
static pas_node_t *parse_expr(pas_ctx_t *ctx);
static pas_node_t *parse_simple_expr(pas_ctx_t *ctx);
static pas_node_t *parse_term(pas_ctx_t *ctx);
static pas_node_t *parse_factor(pas_ctx_t *ctx);
static pas_node_t *parse_stmt(pas_ctx_t *ctx);
static pas_node_t *parse_compound(pas_ctx_t *ctx);
static void parse_decl_section(pas_ctx_t *ctx, bool is_iface);
static void parse_proc_decl(pas_ctx_t *ctx, bool is_iface, pas_type_t *owner_cls,
                            bool is_ctor, bool is_dtor, bool is_func);

/* ==================== Compile-Time Constant Folding ==================== */
static bool eval_const_expr(pas_ctx_t *ctx, pas_node_t *n, int64_t *oi, double *of,
                            bool *is_real, bool *is_str, char *os, int32_t *osl) {
    if (!n) return false;
    *is_real = false; *is_str = false;
    if (n->kind == ND_INT || n->kind == ND_CHAR || n->kind == ND_BOOL) {
        *oi = n->ival; return true;
    }
    if (n->kind == ND_REAL) { *of = n->fval; *is_real = true; return true; }
    if (n->kind == ND_STR) {
        *is_str = true;
        int32_t l = n->slen < PAS_MAX_STR - 1 ? n->slen : PAS_MAX_STR - 1;
        if (os) { memcpy(os, n->sval, (size_t)l); os[l] = '\0'; }
        if (osl) *osl = l;
        return true;
    }
    if (n->kind == ND_VAR && n->sym && n->sym->kind == SYM_CONST) {
        if (n->sym->is_const_real) { *of = n->sym->c_fval; *is_real = true; }
        else if (n->sym->is_const_str) {
            *is_str = true;
            if (os) { memcpy(os, n->sym->c_sval, (size_t)n->sym->c_slen); os[n->sym->c_slen] = '\0'; }
            if (osl) *osl = n->sym->c_slen;
        } else {
            *oi = n->sym->c_ival;
        }
        return true;
    }
    if (n->kind == ND_UNOP) {
        int64_t ai = 0; double af = 0.0; bool ar = false, as = false;
        if (!eval_const_expr(ctx, n->a, &ai, &af, &ar, &as, NULL, NULL) || as) return false;
        if (n->op == TOK_MINUS) {
            if (ar) { *of = -af; *is_real = true; } else *oi = -ai;
            return true;
        }
        if (n->op == TOK_PLUS) {
            if (ar) { *of = af; *is_real = true; } else *oi = ai;
            return true;
        }
        if (n->op == TOK_NOT && !ar) {
            *oi = (n->type == ctx->ty_bool) ? !ai : ~ai;
            return true;
        }
    }
    if (n->kind == ND_BINOP) {
        int64_t ai = 0, bi = 0; double af = 0.0, bf = 0.0;
        bool ar = false, br = false, as = false, bs = false;
        char sa[PAS_MAX_STR] = "", sb[PAS_MAX_STR] = "";
        int32_t sla = 0, slb = 0;
        if (!eval_const_expr(ctx, n->a, &ai, &af, &ar, &as, sa, &sla)) return false;
        if (!eval_const_expr(ctx, n->b, &bi, &bf, &br, &bs, sb, &slb)) return false;
        if (as && bs && n->op == TOK_PLUS) {
            *is_str = true;
            int32_t tot = sla + slb; if (tot >= PAS_MAX_STR) tot = PAS_MAX_STR - 1;
            if (os) {
                memcpy(os, sa, (size_t)sla);
                int32_t take = tot - sla;
                if (take > 0) memcpy(os + sla, sb, (size_t)take);
                os[tot] = '\0';
            }
            if (osl) *osl = tot;
            return true;
        }
        if (ar || br) {
            double x = ar ? af : (double)ai;
            double y = br ? bf : (double)bi;
            *is_real = true;
            switch (n->op) {
                case TOK_PLUS:  *of = x + y; return true;
                case TOK_MINUS: *of = x - y; return true;
                case TOK_STAR:  *of = x * y; return true;
                case TOK_SLASH: *of = (y != 0.0) ? (x / y) : 0.0; return true;
                default: return false;
            }
        }
        switch (n->op) {
            case TOK_PLUS:  *oi = ai + bi; return true;
            case TOK_MINUS: *oi = ai - bi; return true;
            case TOK_STAR:  *oi = ai * bi; return true;
            case TOK_DIV:   *oi = bi ? (ai / bi) : 0; return true;
            case TOK_MOD:   *oi = bi ? (ai % bi) : 0; return true;
            case TOK_SHL:   *oi = (int64_t)((uint64_t)ai << (bi & 31)); return true;
            case TOK_SHR:   *oi = (int64_t)((uint64_t)ai >> (bi & 31)); return true;
            case TOK_AND:   *oi = ai & bi; return true;
            case TOK_OR:    *oi = ai | bi; return true;
            case TOK_XOR:   *oi = ai ^ bi; return true;
            default: return false;
        }
    }
    if (n->kind == ND_INTRINSIC && n->op == INTR_ORD && n->list_cnt == 1) {
        int64_t ai = 0; double af = 0.0; bool ar = false, as = false;
        if (eval_const_expr(ctx, n->list[0], &ai, &af, &ar, &as, NULL, NULL) && !ar && !as) {
            *oi = ai; return true;
        }
    }
    return false;
}

static bool parse_const_int(pas_ctx_t *ctx, int64_t *out) {
    pas_node_t *e = parse_expr(ctx);
    double df = 0.0; bool ir = false, is = false;
    if (!eval_const_expr(ctx, e, out, &df, &ir, &is, NULL, NULL) || ir || is) {
        pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file, "Expected constant integer expression");
        *out = 0;
        return false;
    }
    return true;
}

/* ==================== Type Parsing ==================== */
static void parse_field_list(pas_ctx_t *ctx, pas_type_t *rec, bool allow_variant) {
    while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF &&
           cur(ctx)->kind != TOK_PUBLIC && cur(ctx)->kind != TOK_PRIVATE &&
           cur(ctx)->kind != TOK_PROTECTED && cur(ctx)->kind != TOK_PUBLISHED &&
           cur(ctx)->kind != TOK_PROCEDURE && cur(ctx)->kind != TOK_FUNCTION &&
           cur(ctx)->kind != TOK_CONSTRUCTOR && cur(ctx)->kind != TOK_DESTRUCTOR &&
           cur(ctx)->kind != TOK_PROPERTY && cur(ctx)->kind != TOK_RPAREN) {
        if (match(ctx, TOK_SEMI)) continue;
        if (allow_variant && match(ctx, TOK_CASE)) {
            /* Variant record: case [tag:] Type of v1: (...); v2: (...); end */
            char tag_name[PAS_NAME_MAX] = "";
            if (cur(ctx)->kind == TOK_IDENT && peek_n(ctx, 1)->kind == TOK_COLON) {
                pas_strncpy(tag_name, adv(ctx)->text, sizeof(tag_name));
                adv(ctx); /* : */
            }
            pas_type_t *tag_ty = parse_type(ctx, NULL);
            if (tag_name[0]) pas_type_add_field(rec, tag_name, tag_ty);
            expect(ctx, TOK_OF);
            uint32_t base_off = rec->size;
            uint32_t max_off = base_off;
            while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
                /* Skip constant labels up to ':' */
                while (cur(ctx)->kind != TOK_COLON && cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
                    adv(ctx);
                }
                if (!match(ctx, TOK_COLON)) break;
                expect(ctx, TOK_LPAREN);
                rec->size = base_off;
                parse_field_list(ctx, rec, true);
                if (rec->size > max_off) max_off = rec->size;
                expect(ctx, TOK_RPAREN);
                match(ctx, TOK_SEMI);
            }
            rec->size = max_off;
            rec->instance_size = max_off;
            break;
        }
        char names[16][PAS_NAME_MAX];
        int ncnt = 0;
        if (cur(ctx)->kind != TOK_IDENT) break;
        while (cur(ctx)->kind == TOK_IDENT) {
            if (ncnt < 16) pas_strncpy(names[ncnt++], adv(ctx)->text, PAS_NAME_MAX);
            else adv(ctx);
            if (!match(ctx, TOK_COMMA)) break;
        }
        if (!expect(ctx, TOK_COLON)) break;
        pas_type_t *ft = parse_type(ctx, NULL);
        for (int i = 0; i < ncnt; i++) {
            pas_type_add_field(rec, names[i], ft);
        }
        match(ctx, TOK_SEMI);
    }
}

static void parse_property(pas_ctx_t *ctx, pas_type_t *cls) {
    if (cur(ctx)->kind != TOK_IDENT) { expect(ctx, TOK_IDENT); return; }
    char pname[PAS_NAME_MAX];
    pas_strncpy(pname, adv(ctx)->text, sizeof(pname));
    pas_type_t *pt = ctx->ty_longint;
    if (match(ctx, TOK_LBRACK)) {
        while (cur(ctx)->kind != TOK_RBRACK && cur(ctx)->kind != TOK_EOF) adv(ctx);
        match(ctx, TOK_RBRACK);
    }
    if (match(ctx, TOK_COLON)) pt = parse_type(ctx, NULL);

    if (cls->prop_cnt >= cls->prop_cap) {
        int32_t nc = cls->prop_cap ? cls->prop_cap * 2 : 8;
        cls->props = (pas_prop_t *)realloc(cls->props, (size_t)nc * sizeof(pas_prop_t));
        cls->prop_cap = nc;
    }
    pas_prop_t *pr = &cls->props[cls->prop_cnt++];
    memset(pr, 0, sizeof(*pr));
    pas_strncpy(pr->name, pname, sizeof(pr->name));
    pr->type = pt;

    while (is_ident_ci(ctx, "read") || is_ident_ci(ctx, "write") ||
           is_ident_ci(ctx, "default") || is_ident_ci(ctx, "index")) {
        if (is_ident_ci(ctx, "read")) {
            adv(ctx);
            if (cur(ctx)->kind == TOK_IDENT) {
                pas_strncpy(pr->getter, adv(ctx)->text, sizeof(pr->getter));
                pas_field_t *f = pas_type_find_field(cls, pr->getter);
                if (f) { pr->is_field_get = true; pr->get_off = f->offset; }
                else {
                    pas_method_t *m = pas_type_find_method(cls, pr->getter);
                    if (m) pr->get_sym = m->sym;
                }
            }
        } else if (is_ident_ci(ctx, "write")) {
            adv(ctx);
            if (cur(ctx)->kind == TOK_IDENT) {
                pas_strncpy(pr->setter, adv(ctx)->text, sizeof(pr->setter));
                pas_field_t *f = pas_type_find_field(cls, pr->setter);
                if (f) { pr->is_field_set = true; pr->set_off = f->offset; }
                else {
                    pas_method_t *m = pas_type_find_method(cls, pr->setter);
                    if (m) pr->set_sym = m->sym;
                }
            }
        } else {
            adv(ctx);
            if (cur(ctx)->kind == TOK_INT || cur(ctx)->kind == TOK_IDENT || cur(ctx)->kind == TOK_TRUE || cur(ctx)->kind == TOK_FALSE) adv(ctx);
        }
    }
    match(ctx, TOK_SEMI);
}

static pas_type_t *parse_object_or_class(pas_ctx_t *ctx, const char *name_hint, bool is_class) {
    pas_type_t *parent = is_class ? ctx->ty_tobject : NULL;
    /* Forward declaration: class; */
    if (cur(ctx)->kind == TOK_SEMI) {
        pas_type_t *fwd = pas_type_object(ctx, name_hint, parent, is_class);
        return fwd;
    }
    if (match(ctx, TOK_LPAREN)) {
        if (cur(ctx)->kind == TOK_IDENT) {
            char pnm[PAS_NAME_MAX];
            pas_strncpy(pnm, adv(ctx)->text, sizeof(pnm));
            pas_sym_t *ps = pas_sym_find(ctx, pnm);
            if (ps && ps->kind == SYM_TYPE && (ps->type->kind == TY_OBJECT || ps->type->kind == TY_CLASS)) {
                parent = ps->type;
            } else {
                pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file, "Unknown parent type '%s'", pnm);
            }
        }
        expect(ctx, TOK_RPAREN);
    }
    /* Reuse existing forward-declared class/object if matching name in current scope */
    pas_type_t *t = NULL;
    if (name_hint) {
        pas_sym_t *ex = pas_sym_find_in(ctx->cur_scope, name_hint);
        if (ex && ex->kind == SYM_TYPE && ex->type->kind == (is_class ? TY_CLASS : TY_OBJECT)) {
            t = ex->type;
        }
    }
    if (!t) t = pas_type_object(ctx, name_hint, parent, is_class);
    /* Pre-register type name so self-referential methods (e.g., TRect.Copy(R: TRect)) resolve */
    if (name_hint && name_hint[0] && !pas_sym_find_in(ctx->cur_scope, name_hint)) {
        pas_sym_add(ctx, ctx->cur_scope, SYM_TYPE, name_hint, t);
    }

    pas_type_t *prev_cls = ctx->cur_class;
    ctx->cur_class = t;
    while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
        int32_t before = ctx->toks->pos;
        if (match(ctx, TOK_SEMI)) continue;
        if (match(ctx, TOK_PUBLIC) || match(ctx, TOK_PRIVATE) ||
            match(ctx, TOK_PROTECTED) || match(ctx, TOK_PUBLISHED)) {
            continue;
        }
        if (match(ctx, TOK_PROCEDURE)) {
            parse_proc_decl(ctx, true, t, false, false, false);
        } else if (match(ctx, TOK_FUNCTION)) {
            parse_proc_decl(ctx, true, t, false, false, true);
        } else if (match(ctx, TOK_CONSTRUCTOR)) {
            parse_proc_decl(ctx, true, t, true, false, false);
        } else if (match(ctx, TOK_DESTRUCTOR)) {
            parse_proc_decl(ctx, true, t, false, true, false);
        } else if (match(ctx, TOK_PROPERTY)) {
            parse_property(ctx, t);
        } else {
            parse_field_list(ctx, t, false);
        }
        if (ctx->toks->pos == before && cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
            adv(ctx);
        }
    }
    expect(ctx, TOK_END);
    ctx->cur_class = prev_cls;
    /* Re-resolve any property getter/setter methods declared after property */
    for (int32_t i = 0; i < t->prop_cnt; i++) {
        pas_prop_t *pr = &t->props[i];
        if (!pr->is_field_get && !pr->get_sym && pr->getter[0]) {
            pas_method_t *m = pas_type_find_method(t, pr->getter);
            if (m) pr->get_sym = m->sym;
        }
        if (!pr->is_field_set && !pr->set_sym && pr->setter[0]) {
            pas_method_t *m = pas_type_find_method(t, pr->setter);
            if (m) pr->set_sym = m->sym;
        }
    }
    return t;
}

static pas_type_t *specialize_generic(pas_ctx_t *ctx, const char *gname, const char *arg_name, const char *alias_name) {
    pas_generic_def_t *gd = NULL;
    for (int i = 0; i < ctx->generic_cnt; i++) {
        if (pas_stricmp(ctx->generics[i].name, gname) == 0) { gd = &ctx->generics[i]; break; }
    }
    if (!gd) {
        pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file, "Unknown generic type '%s'", gname);
        return ctx->ty_longint;
    }
    /* Clone token slice substituting tparam -> arg_name */
    pas_tok_vec_t sv;
    memset(&sv, 0, sizeof(sv));
    for (int32_t i = 0; i < gd->tok_cnt; i++) {
        pas_tok_t tk = gd->toks[i];
        if (tk.kind == TOK_IDENT && pas_stricmp(tk.text, gd->tparam) == 0) {
            pas_strncpy(tk.text, arg_name, sizeof(tk.text));
        }
        pas_tok_vec_push(&sv, &tk);
    }
    pas_tok_vec_t *saved = ctx->toks;
    ctx->toks = &sv;
    char nm[PAS_NAME_MAX];
    if (alias_name && alias_name[0]) pas_strncpy(nm, alias_name, sizeof(nm));
    else snprintf(nm, sizeof(nm), "%s_%s", gname, arg_name);
    pas_type_t *res = parse_type(ctx, nm);
    ctx->toks = saved;
    pas_tok_vec_free(&sv);
    return res;
}

static pas_type_t *parse_type(pas_ctx_t *ctx, const char *type_name_hint) {
    match(ctx, TOK_PACKED);

    if (match(ctx, TOK_SPECIALIZE)) {
        char gname[PAS_NAME_MAX] = "", aname[PAS_NAME_MAX] = "";
        if (cur(ctx)->kind == TOK_IDENT) pas_strncpy(gname, adv(ctx)->text, sizeof(gname));
        expect(ctx, TOK_LT);
        if (cur(ctx)->kind == TOK_IDENT || cur(ctx)->kind == TOK_STRING) {
            pas_strncpy(aname, adv(ctx)->text, sizeof(aname));
        }
        expect(ctx, TOK_GT);
        return specialize_generic(ctx, gname, aname, type_name_hint);
    }

    if (match(ctx, TOK_STRING)) {
        if (match(ctx, TOK_LBRACK)) {
            int64_t mx = 255;
            parse_const_int(ctx, &mx);
            expect(ctx, TOK_RBRACK);
            return pas_type_shortstr(ctx, (uint32_t)(mx > 0 ? mx : 255));
        }
        return ctx->long_strings ? ctx->ty_ansistr : ctx->ty_shortstr;
    }
    if (match(ctx, TOK_TEXT_KW)) return ctx->ty_text;

    if (match(ctx, TOK_CARET)) {
        if (cur(ctx)->kind == TOK_IDENT) {
            char bnm[PAS_NAME_MAX];
            pas_strncpy(bnm, adv(ctx)->text, sizeof(bnm));
            pas_sym_t *bs = pas_sym_find(ctx, bnm);
            if (bs && bs->kind == SYM_TYPE) return pas_type_ptr(ctx, bs->type);
            /* Forward pointer type ^TSomeRec -> create placeholder and patch later */
            pas_type_t *ph = pas_type_new(ctx, TY_RECORD, bnm, 0);
            pas_sym_add(ctx, ctx->cur_scope, SYM_TYPE, bnm, ph);
            return pas_type_ptr(ctx, ph);
        }
        return pas_type_ptr(ctx, parse_type(ctx, NULL));
    }

    if (match(ctx, TOK_ARRAY)) {
        if (match(ctx, TOK_LBRACK)) {
            int32_t los[4], his[4], dims = 0;
            do {
                int64_t lo = 0, hi = 0;
                parse_const_int(ctx, &lo);
                expect(ctx, TOK_DOTDOT);
                parse_const_int(ctx, &hi);
                if (dims < 4) { los[dims] = (int32_t)lo; his[dims] = (int32_t)hi; dims++; }
            } while (match(ctx, TOK_COMMA));
            expect(ctx, TOK_RBRACK);
            expect(ctx, TOK_OF);
            pas_type_t *el = parse_type(ctx, NULL);
            for (int i = dims - 1; i >= 0; i--) el = pas_type_array(ctx, los[i], his[i], el);
            return el;
        }
        expect(ctx, TOK_OF);
        pas_type_t *el = parse_type(ctx, NULL);
        pas_type_t *oa = pas_type_array(ctx, 0, 0, el);
        oa->is_open_array = true;
        return oa;
    }

    if (match(ctx, TOK_SET)) {
        expect(ctx, TOK_OF);
        pas_type_t *el = parse_type(ctx, NULL);
        return pas_type_set(ctx, el);
    }

    if (match(ctx, TOK_FILE)) {
        if (match(ctx, TOK_OF)) return pas_type_file(ctx, parse_type(ctx, NULL));
        return ctx->ty_file;
    }

    if (match(ctx, TOK_RECORD)) {
        pas_type_t *rec = pas_type_new(ctx, TY_RECORD, type_name_hint ? type_name_hint : "record", 0);
        parse_field_list(ctx, rec, true);
        expect(ctx, TOK_END);
        return rec;
    }

    if (match(ctx, TOK_OBJECT)) {
        return parse_object_or_class(ctx, type_name_hint, false);
    }

    if (match(ctx, TOK_CLASS)) {
        return parse_object_or_class(ctx, type_name_hint, true);
    }

    /* Procedural type: procedure(...)[; of object] / function(...): T */
    if (cur(ctx)->kind == TOK_PROCEDURE || cur(ctx)->kind == TOK_FUNCTION) {
        bool is_fn = (adv(ctx)->kind == TOK_FUNCTION);
        pas_type_t *pt = pas_type_new(ctx, TY_PROC, "proc", 4);
        pt->ret_type = ctx->ty_void;
        if (match(ctx, TOK_LPAREN)) {
            while (cur(ctx)->kind != TOK_RPAREN && cur(ctx)->kind != TOK_EOF) {
                int pk = PK_VAL;
                if (match(ctx, TOK_VAR)) pk = PK_VAR;
                else if (match(ctx, TOK_CONST)) pk = PK_CONST;
                else if (match(ctx, TOK_OUT)) pk = PK_OUT;
                int cnt = 0;
                while (cur(ctx)->kind == TOK_IDENT) {
                    cnt++; adv(ctx);
                    if (!match(ctx, TOK_COMMA)) break;
                }
                pas_type_t *aty = ctx->ty_pointer;
                if (match(ctx, TOK_COLON)) aty = parse_type(ctx, NULL);
                for (int i = 0; i < cnt && pt->param_cnt < PAS_MAX_PARAMS; i++) {
                    pt->param_types[pt->param_cnt] = aty;
                    pt->param_kinds[pt->param_cnt] = pk;
                    pt->param_cnt++;
                }
                match(ctx, TOK_SEMI);
            }
            expect(ctx, TOK_RPAREN);
        }
        if (is_fn && match(ctx, TOK_COLON)) pt->ret_type = parse_type(ctx, NULL);
        if (match(ctx, TOK_OF)) { match(ctx, TOK_OBJECT); pt->is_method_ptr = true; }
        if (match(ctx, TOK_CDECL) || match(ctx, TOK_STDCALL) || match(ctx, TOK_PASCAL_KW)) {}
        return pt;
    }

    /* Enum: (a, b, c) */
    if (match(ctx, TOK_LPAREN)) {
        pas_type_t *en = pas_type_new(ctx, TY_ENUM, type_name_hint ? type_name_hint : "enum", 4);
        en->is_signed = true;
        int64_t val = 0;
        while (cur(ctx)->kind == TOK_IDENT) {
            char enm[PAS_NAME_MAX];
            pas_strncpy(enm, adv(ctx)->text, sizeof(enm));
            if (match(ctx, TOK_EQ)) parse_const_int(ctx, &val);
            pas_sym_t *es = pas_sym_add(ctx, ctx->cur_scope, SYM_CONST, enm, en);
            es->c_ival = val++;
            if (!match(ctx, TOK_COMMA)) break;
        }
        expect(ctx, TOK_RPAREN);
        return en;
    }

    /* Named type or subrange */
    if (cur(ctx)->kind == TOK_IDENT) {
        if (peek_n(ctx, 1)->kind == TOK_DOTDOT) {
            int64_t lo = 0, hi = 0;
            parse_const_int(ctx, &lo);
            expect(ctx, TOK_DOTDOT);
            parse_const_int(ctx, &hi);
            pas_type_t *sr = pas_type_new(ctx, TY_SUBRANGE, "subrange", 4);
            sr->is_signed = true; sr->arr_lo = (int32_t)lo; sr->arr_hi = (int32_t)hi;
            sr->base = ctx->ty_longint;
            return sr;
        }
        char nm[PAS_NAME_MAX];
        pas_strncpy(nm, cur(ctx)->text, sizeof(nm));
        pas_sym_t *s = pas_sym_find(ctx, nm);
        if (s && s->kind == SYM_TYPE) {
            adv(ctx);
            return s->type;
        }
        /* Handle unit-qualified type: UnitName.TypeName */
        if (s && s->kind == SYM_UNIT && peek_n(ctx, 1)->kind == TOK_DOT) {
            adv(ctx); adv(ctx);
            if (cur(ctx)->kind == TOK_IDENT) {
                pas_sym_t *ts = pas_sym_find(ctx, adv(ctx)->text);
                if (ts && ts->kind == SYM_TYPE) return ts->type;
            }
        }
        if (s && s->kind == SYM_CONST) {
            int64_t lo = 0, hi = 0;
            parse_const_int(ctx, &lo);
            expect(ctx, TOK_DOTDOT);
            parse_const_int(ctx, &hi);
            pas_type_t *sr = pas_type_new(ctx, TY_SUBRANGE, "subrange", 4);
            sr->is_signed = true; sr->arr_lo = (int32_t)lo; sr->arr_hi = (int32_t)hi;
            sr->base = ctx->ty_longint;
            return sr;
        }
        pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file, "Unknown type '%s'", nm);
        adv(ctx);
        return ctx->ty_longint;
    }

    /* Numeric/char subrange: 0..100, -5..5, 'a'..'z' */
    if (cur(ctx)->kind == TOK_INT || cur(ctx)->kind == TOK_CHAR || cur(ctx)->kind == TOK_MINUS) {
        int64_t lo = 0, hi = 0;
        bool is_ch = (cur(ctx)->kind == TOK_CHAR);
        parse_const_int(ctx, &lo);
        expect(ctx, TOK_DOTDOT);
        parse_const_int(ctx, &hi);
        pas_type_t *sr = pas_type_new(ctx, TY_SUBRANGE, "subrange", is_ch ? 1 : 4);
        sr->is_signed = !is_ch; sr->arr_lo = (int32_t)lo; sr->arr_hi = (int32_t)hi;
        sr->base = is_ch ? ctx->ty_char : ctx->ty_longint;
        return sr;
    }

    pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file, "Expected type specification");
    adv(ctx);
    return ctx->ty_longint;
}

/* ==================== Expression Parser ==================== */
static void parse_call_args(pas_ctx_t *ctx, pas_node_t *call) {
    if (!match(ctx, TOK_LPAREN)) return;
    if (match(ctx, TOK_RPAREN)) return;
    do {
        pas_node_push(call, parse_expr(ctx));
    } while (match(ctx, TOK_COMMA));
    expect(ctx, TOK_RPAREN);
}

static pas_node_t *make_method_call(pas_ctx_t *ctx, pas_node_t *self_expr, pas_type_t *cls,
                                    pas_method_t *m, int32_t line, bool is_inherited) {
    pas_node_t *call = pas_node_new(is_inherited ? ND_INHERITED_CALL : ND_CALL, line);
    call->sym = m->sym;
    call->method = m;
    call->a = self_expr;
    call->type = (m->sym && m->sym->ret_type) ? m->sym->ret_type : ctx->ty_void;
    if (m->is_ctor && cls && cls->kind == TY_CLASS) call->type = cls;
    parse_call_args(ctx, call);
    return call;
}

static pas_node_t *parse_postfix(pas_ctx_t *ctx, pas_node_t *e) {
    for (;;) {
        if (match(ctx, TOK_CARET)) {
            pas_node_t *d = pas_node_new(ND_DEREF, e->line);
            d->a = e;
            d->type = (e->type && e->type->base) ? e->type->base : ctx->ty_void;
            e = d;
        } else if (match(ctx, TOK_LBRACK)) {
            do {
                pas_node_t *idx = parse_expr(ctx);
                pas_node_t *ix = pas_node_new(ND_INDEX, e->line);
                ix->a = e;
                ix->b = idx;
                if (e->type && e->type->kind == TY_ARRAY) {
                    ix->type = e->type->base;
                } else if (e->type && (e->type->kind == TY_SHORTSTRING || e->type->kind == TY_ANSISTRING || e->type->kind == TY_PCHAR)) {
                    ix->type = ctx->ty_char;
                } else if (e->type && e->type->kind == TY_POINTER && e->type->base) {
                    ix->type = e->type->base;
                } else {
                    ix->type = ctx->ty_byte;
                }
                e = ix;
            } while (match(ctx, TOK_COMMA));
            expect(ctx, TOK_RBRACK);
        } else if (match(ctx, TOK_DOT)) {
            if (cur(ctx)->kind != TOK_IDENT) { expect(ctx, TOK_IDENT); break; }
            int32_t ln = cur(ctx)->line;
            char nm[PAS_NAME_MAX];
            pas_strncpy(nm, adv(ctx)->text, sizeof(nm));

            /* FPC TObject.ClassName intrinsic */
            if (e->type && (e->type->kind == TY_CLASS || e->type->kind == TY_OBJECT) &&
                pas_stricmp(nm, "ClassName") == 0) {
                pas_node_t *fn = pas_node_new(ND_INTRINSIC, ln);
                fn->op = INTR_TYPEOF;
                fn->a = e;
                fn->type = ctx->ty_shortstr;
                if (match(ctx, TOK_LPAREN)) expect(ctx, TOK_RPAREN);
                e = fn;
                continue;
            }

            /* Field / method / property lookup */
            pas_type_t *ot = e->type;
            if (ot && (ot->kind == TY_RECORD || ot->kind == TY_OBJECT || ot->kind == TY_CLASS)) {
                pas_field_t *f = pas_type_find_field(ot, nm);
                if (f) {
                    pas_node_t *fn = pas_node_new(ND_FIELD, ln);
                    fn->a = e; fn->field = f; fn->op = (int32_t)f->offset; fn->type = f->type;
                    e = fn;
                    continue;
                }
                pas_prop_t *pr = pas_type_find_prop(ot, nm);
                if (pr) {
                    pas_node_t *pn = pas_node_new(ND_PROP_GET, ln);
                    pn->a = e; pn->prop = pr; pn->type = pr->type;
                    e = pn;
                    continue;
                }
                pas_method_t *m = pas_type_find_method(ot, nm);
                if (m) {
                    e = make_method_call(ctx, e, ot, m, ln, false);
                    continue;
                }
                /* Built-in TObject.Free on classes */
                if (ot->kind == TY_CLASS && pas_stricmp(nm, "Free") == 0) {
                    pas_method_t *dm = pas_type_find_method(ot, "Destroy");
                    pas_node_t *disp = pas_node_new(ND_DISPOSE, ln);
                    disp->a = e;
                    disp->method = dm;
                    disp->flag1 = true; /* free-if-non-nil */
                    disp->type = ctx->ty_void;
                    if (match(ctx, TOK_LPAREN)) expect(ctx, TOK_RPAREN);
                    e = disp;
                    continue;
                }
            }
            pas_error(ctx, ln, cur(ctx)->col, cur(ctx)->file, "Unknown member '%s'", nm);
        } else if (cur(ctx)->kind == TOK_LPAREN && e->kind == ND_VAR && e->sym &&
                   e->sym->type && e->sym->type->kind == TY_PROC) {
            pas_node_t *call = pas_node_new(ND_CALL, e->line);
            call->a = e;
            call->flag1 = true; /* indirect proc pointer call */
            call->type = e->sym->type->ret_type ? e->sym->type->ret_type : ctx->ty_void;
            parse_call_args(ctx, call);
            e = call;
        } else {
            break;
        }
    }
    return e;
}

static pas_node_t *parse_factor(pas_ctx_t *ctx) {
    pas_tok_t *t = cur(ctx);
    int32_t ln = t->line;

    if (match(ctx, TOK_INT)) {
        pas_node_t *n = pas_node_new(ND_INT, ln);
        n->ival = t->ival;
        n->type = (t->ival > 2147483647LL || t->ival < -2147483648LL) ? ctx->ty_cardinal : ctx->ty_longint;
        return n;
    }
    if (match(ctx, TOK_REAL)) {
        pas_node_t *n = pas_node_new(ND_REAL, ln);
        n->fval = t->fval; n->type = ctx->ty_double;
        return n;
    }
    if (match(ctx, TOK_CHAR)) {
        pas_node_t *n = pas_node_new(ND_CHAR, ln);
        n->ival = t->ival; n->type = ctx->ty_char;
        return n;
    }
    if (match(ctx, TOK_STR)) {
        pas_node_t *n = pas_node_new(ND_STR, ln);
        add_str_copy(n, t->text, t->slen);
        n->type = ctx->long_strings ? ctx->ty_ansistr : ctx->ty_shortstr;
        return n;
    }
    if (match(ctx, TOK_TRUE)) {
        pas_node_t *n = pas_node_new(ND_BOOL, ln); n->ival = 1; n->type = ctx->ty_bool; return n;
    }
    if (match(ctx, TOK_FALSE)) {
        pas_node_t *n = pas_node_new(ND_BOOL, ln); n->ival = 0; n->type = ctx->ty_bool; return n;
    }
    if (match(ctx, TOK_NIL)) {
        pas_node_t *n = pas_node_new(ND_NIL, ln); n->type = ctx->ty_pointer; return n;
    }
    if (match(ctx, TOK_PLUS)) return parse_factor(ctx);
    if (match(ctx, TOK_MINUS)) {
        pas_node_t *a = parse_factor(ctx);
        pas_node_t *n = pas_node_new(ND_UNOP, ln); n->op = TOK_MINUS; n->a = a;
        n->type = pas_type_is_real(a->type) ? ctx->ty_double : ctx->ty_longint;
        return n;
    }
    if (match(ctx, TOK_NOT)) {
        pas_node_t *a = parse_factor(ctx);
        pas_node_t *n = pas_node_new(ND_UNOP, ln); n->op = TOK_NOT; n->a = a;
        n->type = (a->type == ctx->ty_bool) ? ctx->ty_bool : ctx->ty_longint;
        return n;
    }
    if (match(ctx, TOK_AT)) {
        pas_node_t *a = parse_factor(ctx);
        pas_node_t *n = pas_node_new(ND_ADDR, ln); n->a = a;
        n->type = pas_type_ptr(ctx, a->type);
        return n;
    }
    if (match(ctx, TOK_LPAREN)) {
        pas_node_t *e = parse_expr(ctx);
        expect(ctx, TOK_RPAREN);
        return parse_postfix(ctx, e);
    }
    if (match(ctx, TOK_LBRACK)) {
        pas_node_t *s = pas_node_new(ND_SET_LIT, ln);
        s->type = ctx->ty_charset;
        int cap = 16, cnt = 0;
        s->selems = (pas_set_elem_t *)pas_zalloc((size_t)cap * sizeof(pas_set_elem_t));
        if (cur(ctx)->kind != TOK_RBRACK) {
            do {
                pas_node_t *lo = parse_expr(ctx);
                pas_node_t *hi = NULL;
                if (match(ctx, TOK_DOTDOT)) hi = parse_expr(ctx);
                if (cnt >= cap) {
                    cap *= 2;
                    s->selems = (pas_set_elem_t *)realloc(s->selems, (size_t)cap * sizeof(pas_set_elem_t));
                }
                s->selems[cnt].lo = lo;
                s->selems[cnt].hi = hi;
                cnt++;
            } while (match(ctx, TOK_COMMA));
        }
        s->selem_cnt = cnt;
        expect(ctx, TOK_RBRACK);
        return s;
    }

    /* Inherited method call in expression */
    if (match(ctx, TOK_INHERITED)) {
        if (!ctx->cur_class || !ctx->cur_class->parent) {
            pas_error(ctx, ln, t->col, t->file, "inherited outside derived method");
            return pas_node_new(ND_INT, ln);
        }
        char mnm[PAS_NAME_MAX] = "";
        if (cur(ctx)->kind == TOK_IDENT) pas_strncpy(mnm, adv(ctx)->text, sizeof(mnm));
        else if (ctx->cur_proc) pas_strncpy(mnm, ctx->cur_proc->name, sizeof(mnm));
        pas_method_t *pm = pas_type_find_method(ctx->cur_class->parent, mnm);
        if (!pm) {
            pas_error(ctx, ln, t->col, t->file, "Parent method '%s' not found", mnm);
            return pas_node_new(ND_INT, ln);
        }
        pas_node_t *se = pas_node_new(ND_SELF, ln); se->type = ctx->cur_class;
        return make_method_call(ctx, se, ctx->cur_class->parent, pm, ln, true);
    }

    /* String(...) cast */
    if (cur(ctx)->kind == TOK_STRING && peek_n(ctx, 1)->kind == TOK_LPAREN) {
        adv(ctx); adv(ctx);
        pas_node_t *a = parse_expr(ctx);
        expect(ctx, TOK_RPAREN);
        pas_node_t *c = pas_node_new(ND_CAST, ln); c->a = a;
        c->type = ctx->long_strings ? ctx->ty_ansistr : ctx->ty_shortstr;
        return c;
    }

    /* Identifiers: keywords-as-idents (Result, Self), intrinsics, vars, calls, typecasts, class.Create */
    if (cur(ctx)->kind == TOK_IDENT) {
        char nm[PAS_NAME_MAX];
        pas_strncpy(nm, adv(ctx)->text, sizeof(nm));

        if (pas_stricmp(nm, "Self") == 0 && ctx->cur_class) {
            pas_node_t *sn = pas_node_new(ND_SELF, ln); sn->type = ctx->cur_class;
            return parse_postfix(ctx, sn);
        }
        if (ctx->cur_proc && ctx->cur_proc->ret_type && ctx->cur_proc->ret_type != ctx->ty_void &&
            (pas_stricmp(nm, "Result") == 0 ||
             (pas_stricmp(nm, ctx->cur_proc->name) == 0 && cur(ctx)->kind != TOK_LPAREN))) {
            pas_node_t *rn = pas_node_new(ND_RESULT, ln); rn->type = ctx->cur_proc->ret_type;
            return parse_postfix(ctx, rn);
        }

        /* New(PType, Init(...)) expression form (BP7!) */
        if (pas_stricmp(nm, "New") == 0 && match(ctx, TOK_LPAREN)) {
            char tnm[PAS_NAME_MAX];
            pas_strncpy(tnm, cur(ctx)->text, sizeof(tnm));
            pas_sym_t *ts = pas_sym_find(ctx, tnm);
            if (ts && ts->kind == SYM_TYPE && ts->type->kind == TY_POINTER &&
                ts->type->base && ts->type->base->kind == TY_OBJECT) {
                adv(ctx);
                pas_node_t *nn = pas_node_new(ND_NEW, ln);
                nn->type = ts->type;
                nn->flag1 = true; /* expression returning pointer */
                if (match(ctx, TOK_COMMA)) {
                    char cnm[PAS_NAME_MAX];
                    pas_strncpy(cnm, adv(ctx)->text, sizeof(cnm));
                    pas_method_t *cm = pas_type_find_method(ts->type->base, cnm);
                    if (cm) {
                        nn->method = cm;
                        nn->sym = cm->sym;
                        parse_call_args(ctx, nn);
                    }
                }
                expect(ctx, TOK_RPAREN);
                return parse_postfix(ctx, nn);
            }
            /* Not expression-New; fall back error */
            pas_error(ctx, ln, t->col, t->file, "Expected pointer-to-object type in New()");
            while (cur(ctx)->kind != TOK_RPAREN && cur(ctx)->kind != TOK_EOF) adv(ctx);
            match(ctx, TOK_RPAREN);
            return pas_node_new(ND_NIL, ln);
        }

        /* Check inside active WITH blocks first */
        for (int wi = ctx->with_cnt - 1; wi >= 0; wi--) {
            pas_type_t *wt = ctx->with_types[wi];
            if (!wt) continue;
            pas_field_t *wf = pas_type_find_field(wt, nm);
            if (wf) {
                pas_node_t *fn = pas_node_new(ND_FIELD, ln);
                fn->a = ctx->with_exprs[wi]; fn->field = wf; fn->op = (int32_t)wf->offset; fn->type = wf->type;
                return parse_postfix(ctx, fn);
            }
            pas_method_t *wm = pas_type_find_method(wt, nm);
            if (wm) {
                return parse_postfix(ctx, make_method_call(ctx, ctx->with_exprs[wi], wt, wm, ln, false));
            }
        }

        /* Check implicit Self fields/props/methods inside a class/object method */
        if (ctx->cur_class) {
            pas_field_t *cf = pas_type_find_field(ctx->cur_class, nm);
            if (cf) {
                pas_node_t *se = pas_node_new(ND_SELF, ln); se->type = ctx->cur_class;
                pas_node_t *fn = pas_node_new(ND_FIELD, ln);
                fn->a = se; fn->field = cf; fn->op = (int32_t)cf->offset; fn->type = cf->type;
                return parse_postfix(ctx, fn);
            }
            pas_prop_t *cp = pas_type_find_prop(ctx->cur_class, nm);
            if (cp) {
                pas_node_t *se = pas_node_new(ND_SELF, ln); se->type = ctx->cur_class;
                pas_node_t *pn = pas_node_new(ND_PROP_GET, ln);
                pn->a = se; pn->prop = cp; pn->type = cp->type;
                return parse_postfix(ctx, pn);
            }
            pas_method_t *cm = pas_type_find_method(ctx->cur_class, nm);
            if (cm && (!ctx->cur_proc || pas_stricmp(ctx->cur_proc->name, nm) != 0 || cur(ctx)->kind == TOK_LPAREN)) {
                pas_node_t *se = pas_node_new(ND_SELF, ln); se->type = ctx->cur_class;
                return parse_postfix(ctx, make_method_call(ctx, se, ctx->cur_class, cm, ln, false));
            }
        }

        /* Check symbol table */
        pas_sym_t *s = pas_sym_find(ctx, nm);
        if (s) {
            if (s->kind == SYM_UNIT && match(ctx, TOK_DOT) && cur(ctx)->kind == TOK_IDENT) {
                pas_strncpy(nm, adv(ctx)->text, sizeof(nm));
                s = pas_sym_find(ctx, nm);
            }
        }

        /* Intrinsics (only if no user symbol shadows them) */
        int iid = (!s || s->kind == SYM_CONST) ? 0 : 0;
        if (!s) iid = lookup_intrinsic(nm);
        if (iid == 0 && s && s->kind == SYM_PROC && s->is_external && lookup_intrinsic(nm) != 0) {
            /* Keep user/unit symbol */
        }
        if (iid != 0) {
            pas_node_t *in = pas_node_new(ND_INTRINSIC, ln);
            in->op = iid;
            in->type = ctx->ty_longint;
            if (iid == INTR_SIZEOF && match(ctx, TOK_LPAREN)) {
                /* SizeOf(TypeName) or SizeOf(expr) */
                if (cur(ctx)->kind == TOK_IDENT) {
                    pas_sym_t *ts = pas_sym_find(ctx, cur(ctx)->text);
                    if (ts && ts->kind == SYM_TYPE) {
                        adv(ctx); expect(ctx, TOK_RPAREN);
                        pas_node_t *cn = pas_node_new(ND_INT, ln);
                        cn->ival = (int64_t)(ts->type->kind == TY_CLASS ? ts->type->instance_size : ts->type->size);
                        cn->type = ctx->ty_longint;
                        return cn;
                    }
                }
                if (cur(ctx)->kind == TOK_STRING) {
                    pas_type_t *st = parse_type(ctx, NULL);
                    expect(ctx, TOK_RPAREN);
                    pas_node_t *cn = pas_node_new(ND_INT, ln);
                    cn->ival = (int64_t)st->size; cn->type = ctx->ty_longint;
                    return cn;
                }
                pas_node_t *e = parse_expr(ctx);
                expect(ctx, TOK_RPAREN);
                pas_node_t *cn = pas_node_new(ND_INT, ln);
                cn->ival = (int64_t)(e->type ? e->type->size : 4);
                cn->type = ctx->ty_longint;
                return cn;
            }
            if (iid == INTR_TYPEOF && match(ctx, TOK_LPAREN)) {
                pas_node_push(in, parse_expr(ctx));
                expect(ctx, TOK_RPAREN);
                in->type = ctx->ty_shortstr;
                return in;
            }
            parse_call_args(ctx, in);
            switch (iid) {
                case INTR_CHR: case INTR_UPCASE: in->type = ctx->ty_char; break;
                case INTR_ODD: case INTR_EOF: case INTR_EOLN:
                case INTR_ASSIGNED: case INTR_FILEEXISTS: case INTR_DIREXISTS: in->type = ctx->ty_bool; break;
                case INTR_SQRT: case INTR_SIN: case INTR_COS: case INTR_EXP:
                case INTR_LN: case INTR_ARCTAN: in->type = ctx->ty_double; break;
                case INTR_RANDOM: in->type = (in->list_cnt == 0) ? ctx->ty_double : ctx->ty_longint; break;
                case INTR_COPY: case INTR_PARAMSTR: case INTR_UPPERCASE:
                case INTR_LOWERCASE: case INTR_TRIM: case INTR_INTTOSTR:
                case INTR_FLOATTOSTR:
                    in->type = (in->list_cnt > 0 && in->list[0]->type && in->list[0]->type->kind == TY_ANSISTRING)
                               ? ctx->ty_ansistr : (ctx->long_strings && iid >= INTR_UPPERCASE ? ctx->ty_ansistr : ctx->ty_shortstr);
                    break;
                case INTR_ADDR: case INTR_PTR: in->type = ctx->ty_pointer; break;
                case INTR_ABS: case INTR_SQR: case INTR_PRED: case INTR_SUCC:
                    in->type = (in->list_cnt > 0 && in->list[0]->type) ? in->list[0]->type : ctx->ty_longint;
                    break;
                case INTR_HIGH: case INTR_LOW:
                    if (in->list_cnt > 0 && in->list[0]->type && in->list[0]->type->kind == TY_ARRAY) {
                        pas_node_t *cn = pas_node_new(ND_INT, ln);
                        cn->ival = (iid == INTR_HIGH) ? in->list[0]->type->arr_hi : in->list[0]->type->arr_lo;
                        cn->type = ctx->ty_longint;
                        return cn;
                    }
                    break;
                default: in->type = ctx->ty_longint; break;
            }
            return parse_postfix(ctx, in);
        }

        if (!s) {
            pas_error(ctx, ln, t->col, t->file, "Unknown identifier '%s'", nm);
            return pas_node_new(ND_INT, ln);
        }

        if (s->kind == SYM_CONST) {
            pas_node_t *cn;
            if (s->is_const_real) {
                cn = pas_node_new(ND_REAL, ln); cn->fval = s->c_fval; cn->type = ctx->ty_double;
            } else if (s->is_const_str) {
                cn = pas_node_new(ND_STR, ln); add_str_copy(cn, s->c_sval, s->c_slen);
                cn->type = ctx->long_strings ? ctx->ty_ansistr : ctx->ty_shortstr;
            } else {
                cn = pas_node_new(ND_INT, ln); cn->ival = s->c_ival; cn->type = s->type ? s->type : ctx->ty_longint;
            }
            return cn;
        }
        if (s->kind == SYM_TYPE) {
            /* Class constructor call: TMyClass.Create(...) */
            if (s->type && s->type->kind == TY_CLASS && match(ctx, TOK_DOT) && cur(ctx)->kind == TOK_IDENT) {
                char mnm[PAS_NAME_MAX];
                pas_strncpy(mnm, adv(ctx)->text, sizeof(mnm));
                pas_method_t *m = pas_type_find_method(s->type, mnm);
                if (m && m->is_ctor) {
                    pas_node_t *nn = pas_node_new(ND_NEW, ln);
                    nn->type = s->type;
                    nn->method = m;
                    nn->sym = m->sym;
                    nn->flag2 = true; /* class Create */
                    parse_call_args(ctx, nn);
                    return parse_postfix(ctx, nn);
                }
                if (!m && pas_stricmp(mnm, "Create") == 0) {
                    pas_node_t *nn = pas_node_new(ND_NEW, ln);
                    nn->type = s->type;
                    nn->flag2 = true;
                    parse_call_args(ctx, nn);
                    return parse_postfix(ctx, nn);
                }
                if (m) return parse_postfix(ctx, make_method_call(ctx, NULL, s->type, m, ln, false));
                pas_error(ctx, ln, t->col, t->file, "Constructor/method '%s' not found on class '%s'", mnm, s->type->name);
                return pas_node_new(ND_NIL, ln);
            }
            /* Value typecast: LongInt(x), Pointer(x), PChar(s), TMyClass(obj) */
            if (match(ctx, TOK_LPAREN)) {
                pas_node_t *a = parse_expr(ctx);
                expect(ctx, TOK_RPAREN);
                pas_node_t *cn = pas_node_new(ND_CAST, ln);
                cn->a = a; cn->type = s->type;
                return parse_postfix(ctx, cn);
            }
            pas_error(ctx, ln, t->col, t->file, "Unexpected type name '%s' in expression", nm);
            return pas_node_new(ND_INT, ln);
        }
        if (s->kind == SYM_PROC) {
            /* Inside function body, bare FuncName without '(' is return value slot (TP style) */
            if (ctx->cur_proc == s && s->ret_type && s->ret_type != ctx->ty_void && cur(ctx)->kind != TOK_LPAREN) {
                pas_node_t *rn = pas_node_new(ND_RESULT, ln); rn->type = s->ret_type;
                return parse_postfix(ctx, rn);
            }
            pas_node_t *call = pas_node_new(ND_CALL, ln);
            call->sym = s;
            call->type = s->ret_type ? s->ret_type : ctx->ty_void;
            parse_call_args(ctx, call);
            return parse_postfix(ctx, call);
        }
        pas_node_t *vn = pas_node_new(ND_VAR, ln);
        vn->sym = s; vn->type = s->type;
        return parse_postfix(ctx, vn);
    }

    pas_error(ctx, ln, t->col, t->file, "Unexpected token '%s' in expression",
              t->text[0] ? t->text : pas_tok_name(t->kind));
    adv(ctx);
    return pas_node_new(ND_INT, ln);
}

static pas_type_t *bin_result_type(pas_ctx_t *ctx, pas_tok_kind_t op, pas_type_t *lt, pas_type_t *rt) {
    if (op == TOK_EQ || op == TOK_NE || op == TOK_LT || op == TOK_LE ||
        op == TOK_GT || op == TOK_GE || op == TOK_IN || op == TOK_IS) {
        return ctx->ty_bool;
    }
    if (op == TOK_SLASH) return ctx->ty_double;
    if (op == TOK_PLUS && (pas_type_is_str(lt) || pas_type_is_str(rt) || (lt == ctx->ty_char && pas_type_is_str(rt)) || (rt == ctx->ty_char && pas_type_is_str(lt)))) {
        if ((lt && lt->kind == TY_ANSISTRING) || (rt && rt->kind == TY_ANSISTRING)) return ctx->ty_ansistr;
        return ctx->ty_shortstr;
    }
    if (lt && lt->kind == TY_SET) return lt;
    if (pas_type_is_real(lt) || pas_type_is_real(rt)) return ctx->ty_double;
    if (lt == ctx->ty_bool && rt == ctx->ty_bool && (op == TOK_AND || op == TOK_OR || op == TOK_XOR)) return ctx->ty_bool;
    return ctx->ty_longint;
}

static pas_node_t *parse_term(pas_ctx_t *ctx) {
    pas_node_t *l = parse_factor(ctx);
    while (cur(ctx)->kind == TOK_STAR || cur(ctx)->kind == TOK_SLASH ||
           cur(ctx)->kind == TOK_DIV || cur(ctx)->kind == TOK_MOD ||
           cur(ctx)->kind == TOK_AND || cur(ctx)->kind == TOK_SHL ||
           cur(ctx)->kind == TOK_SHR || cur(ctx)->kind == TOK_AS) {
        pas_tok_kind_t op = adv(ctx)->kind;
        if (op == TOK_AS) {
            if (cur(ctx)->kind != TOK_IDENT) { expect(ctx, TOK_IDENT); continue; }
            pas_sym_t *ts = pas_sym_find(ctx, adv(ctx)->text);
            pas_node_t *an = pas_node_new(ND_AS, l->line);
            an->a = l; an->type = (ts && ts->kind == SYM_TYPE) ? ts->type : ctx->ty_tobject;
            l = an;
            continue;
        }
        pas_node_t *r = parse_factor(ctx);
        pas_node_t *b = pas_node_new(ND_BINOP, l->line);
        b->op = (int32_t)op; b->a = l; b->b = r;
        b->type = bin_result_type(ctx, op, l->type, r->type);
        l = b;
    }
    return l;
}

static pas_node_t *parse_simple_expr(pas_ctx_t *ctx) {
    pas_node_t *l = parse_term(ctx);
    while (cur(ctx)->kind == TOK_PLUS || cur(ctx)->kind == TOK_MINUS ||
           cur(ctx)->kind == TOK_OR || cur(ctx)->kind == TOK_XOR) {
        pas_tok_kind_t op = adv(ctx)->kind;
        pas_node_t *r = parse_term(ctx);
        pas_node_t *b = pas_node_new(ND_BINOP, l->line);
        b->op = (int32_t)op; b->a = l; b->b = r;
        b->type = bin_result_type(ctx, op, l->type, r->type);
        l = b;
    }
    return l;
}

static pas_node_t *parse_expr(pas_ctx_t *ctx) {
    pas_node_t *l = parse_simple_expr(ctx);
    if (cur(ctx)->kind == TOK_EQ || cur(ctx)->kind == TOK_NE ||
        cur(ctx)->kind == TOK_LT || cur(ctx)->kind == TOK_LE ||
        cur(ctx)->kind == TOK_GT || cur(ctx)->kind == TOK_GE ||
        cur(ctx)->kind == TOK_IN || cur(ctx)->kind == TOK_IS) {
        pas_tok_kind_t op = adv(ctx)->kind;
        if (op == TOK_IS) {
            pas_sym_t *ts = (cur(ctx)->kind == TOK_IDENT) ? pas_sym_find(ctx, adv(ctx)->text) : NULL;
            pas_node_t *in = pas_node_new(ND_IS, l->line);
            in->a = l; in->b = NULL;
            in->type = ctx->ty_bool;
            in->sym = ts;
            return in;
        }
        pas_node_t *r = parse_simple_expr(ctx);
        pas_node_t *b = pas_node_new(ND_BINOP, l->line);
        b->op = (int32_t)op; b->a = l; b->b = r; b->type = ctx->ty_bool;
        return b;
    }
    return l;
}

/* ==================== Statement Parser ==================== */
static pas_node_t *parse_write_stmt(pas_ctx_t *ctx, bool is_ln) {
    pas_node_t *n = pas_node_new(ND_WRITELN, cur(ctx)->line);
    n->flag1 = is_ln;
    n->type = ctx->ty_void;
    if (!match(ctx, TOK_LPAREN)) return n;
    if (match(ctx, TOK_RPAREN)) return n;
    int cap = 8, cnt = 0;
    n->wargs = (pas_write_arg_t *)pas_zalloc((size_t)cap * sizeof(pas_write_arg_t));
    do {
        pas_node_t *e = parse_expr(ctx);
        pas_node_t *w = NULL, *p = NULL;
        if (match(ctx, TOK_COLON)) {
            w = parse_expr(ctx);
            if (match(ctx, TOK_COLON)) p = parse_expr(ctx);
        }
        if (cnt == 0 && !w && !p && e->type && e->type->kind == TY_TEXT) {
            n->a = e; /* optional file variable */
        } else {
            if (cnt >= cap) {
                cap *= 2;
                n->wargs = (pas_write_arg_t *)realloc(n->wargs, (size_t)cap * sizeof(pas_write_arg_t));
            }
            n->wargs[cnt].expr = e;
            n->wargs[cnt].width = w;
            n->wargs[cnt].prec = p;
            cnt++;
        }
    } while (match(ctx, TOK_COMMA));
    n->warg_cnt = cnt;
    expect(ctx, TOK_RPAREN);
    return n;
}

static pas_node_t *parse_read_stmt(pas_ctx_t *ctx, bool is_ln) {
    pas_node_t *n = pas_node_new(ND_READLN, cur(ctx)->line);
    n->flag1 = is_ln;
    n->type = ctx->ty_void;
    if (!match(ctx, TOK_LPAREN)) return n;
    if (match(ctx, TOK_RPAREN)) return n;
    int first = 1;
    do {
        pas_node_t *e = parse_expr(ctx);
        if (first && e->type && e->type->kind == TY_TEXT) { n->a = e; first = 0; continue; }
        first = 0;
        pas_node_push(n, e);
    } while (match(ctx, TOK_COMMA));
    expect(ctx, TOK_RPAREN);
    return n;
}

static pas_node_t *parse_stmt(pas_ctx_t *ctx) {
    int32_t ln = cur(ctx)->line;
    if (cur(ctx)->kind == TOK_SEMI || cur(ctx)->kind == TOK_END ||
        cur(ctx)->kind == TOK_ELSE || cur(ctx)->kind == TOK_UNTIL ||
        cur(ctx)->kind == TOK_EXCEPT || cur(ctx)->kind == TOK_FINALLY) {
        return pas_node_new(ND_NOP, ln);
    }
    if (cur(ctx)->kind == TOK_BEGIN) return parse_compound(ctx);

    if (match(ctx, TOK_ASM)) {
        pas_node_t *n = pas_node_new(ND_ASM, ln);
        add_str_copy(n, peek_n(ctx, -1)->text, (int32_t)strlen(peek_n(ctx, -1)->text));
        expect(ctx, TOK_END);
        return n;
    }
    if (match(ctx, TOK_INLINE)) {
        pas_node_t *n = pas_node_new(ND_INLINE, ln);
        expect(ctx, TOK_LPAREN);
        char bytes[128]; int bl = 0;
        while (cur(ctx)->kind != TOK_RPAREN && cur(ctx)->kind != TOK_EOF) {
            if (cur(ctx)->kind == TOK_INT) {
                int64_t b = adv(ctx)->ival;
                if (bl < 120) bytes[bl++] = (char)(b & 0xFF);
            } else {
                pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file, "Expected integer byte in inline()");
                adv(ctx);
            }
            if (!match(ctx, TOK_SLASH)) break;
        }
        expect(ctx, TOK_RPAREN);
        add_str_copy(n, bytes, bl);
        return n;
    }
    if (match(ctx, TOK_IF)) {
        pas_node_t *n = pas_node_new(ND_IF, ln);
        n->a = parse_expr(ctx);
        expect(ctx, TOK_THEN);
        n->b = parse_stmt(ctx);
        if (match(ctx, TOK_ELSE)) n->c = parse_stmt(ctx);
        return n;
    }
    if (match(ctx, TOK_WHILE)) {
        pas_node_t *n = pas_node_new(ND_WHILE, ln);
        n->a = parse_expr(ctx);
        expect(ctx, TOK_DO);
        n->b = parse_stmt(ctx);
        return n;
    }
    if (match(ctx, TOK_REPEAT)) {
        pas_node_t *n = pas_node_new(ND_REPEAT, ln);
        pas_node_t *blk = pas_node_new(ND_BLOCK, ln);
        while (cur(ctx)->kind != TOK_UNTIL && cur(ctx)->kind != TOK_EOF) {
            pas_node_push(blk, parse_stmt(ctx));
            match(ctx, TOK_SEMI);
        }
        expect(ctx, TOK_UNTIL);
        n->a = parse_expr(ctx);
        n->b = blk;
        return n;
    }
    if (match(ctx, TOK_FOR)) {
        pas_node_t *n = pas_node_new(ND_FOR, ln);
        char vnm[PAS_NAME_MAX];
        pas_strncpy(vnm, cur(ctx)->text, sizeof(vnm));
        expect(ctx, TOK_IDENT);
        n->sym = pas_sym_find(ctx, vnm);
        if (!n->sym) pas_error(ctx, ln, cur(ctx)->col, cur(ctx)->file, "Unknown loop var '%s'", vnm);
        expect(ctx, TOK_ASSIGN);
        n->a = parse_expr(ctx);
        if (match(ctx, TOK_TO)) n->flag1 = false;
        else if (match(ctx, TOK_DOWNTO)) n->flag1 = true;
        else expect(ctx, TOK_TO);
        n->b = parse_expr(ctx);
        expect(ctx, TOK_DO);
        n->c = parse_stmt(ctx);
        return n;
    }
    if (match(ctx, TOK_CASE)) {
        pas_node_t *n = pas_node_new(ND_CASE, ln);
        n->a = parse_expr(ctx);
        expect(ctx, TOK_OF);
        int cap = 16, cnt = 0;
        n->arms = (pas_case_arm_t *)pas_zalloc((size_t)cap * sizeof(pas_case_arm_t));
        while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_ELSE && cur(ctx)->kind != TOK_EOF) {
            /* Collect comma-separated ranges sharing one arm statement */
            int start_idx = cnt;
            do {
                pas_node_t *lo = parse_expr(ctx);
                pas_node_t *hi = NULL;
                if (match(ctx, TOK_DOTDOT)) hi = parse_expr(ctx);
                if (cnt >= cap) {
                    cap *= 2;
                    n->arms = (pas_case_arm_t *)realloc(n->arms, (size_t)cap * sizeof(pas_case_arm_t));
                }
                n->arms[cnt].lo = lo; n->arms[cnt].hi = hi; n->arms[cnt].stmt = NULL;
                cnt++;
            } while (match(ctx, TOK_COMMA));
            expect(ctx, TOK_COLON);
            pas_node_t *st = parse_stmt(ctx);
            for (int i = start_idx; i < cnt; i++) n->arms[i].stmt = st;
            match(ctx, TOK_SEMI);
        }
        n->arm_cnt = cnt;
        if (match(ctx, TOK_ELSE)) {
            pas_node_t *eb = pas_node_new(ND_BLOCK, cur(ctx)->line);
            while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
                pas_node_push(eb, parse_stmt(ctx));
                match(ctx, TOK_SEMI);
            }
            n->b = eb;
        }
        expect(ctx, TOK_END);
        return n;
    }
    if (match(ctx, TOK_WITH)) {
        pas_node_t *e = parse_expr(ctx);
        int saved_wc = ctx->with_cnt;
        if (ctx->with_cnt < 8) {
            ctx->with_exprs[ctx->with_cnt] = e;
            ctx->with_types[ctx->with_cnt] = e->type;
            ctx->with_cnt++;
        }
        expect(ctx, TOK_DO);
        pas_node_t *body = parse_stmt(ctx);
        ctx->with_cnt = saved_wc;
        return body;
    }
    if (match(ctx, TOK_BREAK)) return pas_node_new(ND_BREAK, ln);
    if (match(ctx, TOK_CONTINUE)) return pas_node_new(ND_CONTINUE, ln);
    if (match(ctx, TOK_EXIT)) {
        pas_node_t *n = pas_node_new(ND_EXIT, ln);
        if (match(ctx, TOK_LPAREN)) { n->a = parse_expr(ctx); expect(ctx, TOK_RPAREN); }
        return n;
    }
    if (match(ctx, TOK_RAISE)) {
        pas_node_t *n = pas_node_new(ND_RAISE, ln);
        if (cur(ctx)->kind != TOK_SEMI && cur(ctx)->kind != TOK_END &&
            cur(ctx)->kind != TOK_ELSE && cur(ctx)->kind != TOK_EXCEPT &&
            cur(ctx)->kind != TOK_FINALLY) {
            n->a = parse_expr(ctx);
        }
        return n;
    }
    if (match(ctx, TOK_TRY)) {
        pas_node_t *tb = pas_node_new(ND_BLOCK, ln);
        while (cur(ctx)->kind != TOK_EXCEPT && cur(ctx)->kind != TOK_FINALLY && cur(ctx)->kind != TOK_EOF) {
            pas_node_push(tb, parse_stmt(ctx));
            match(ctx, TOK_SEMI);
        }
        if (match(ctx, TOK_FINALLY)) {
            pas_node_t *fb = pas_node_new(ND_BLOCK, cur(ctx)->line);
            while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
                pas_node_push(fb, parse_stmt(ctx));
                match(ctx, TOK_SEMI);
            }
            expect(ctx, TOK_END);
            pas_node_t *n = pas_node_new(ND_TRY_FINALLY, ln);
            n->a = tb; n->b = fb;
            return n;
        }
        expect(ctx, TOK_EXCEPT);
        pas_node_t *n = pas_node_new(ND_TRY_EXCEPT, ln);
        n->a = tb;
        int cap = 8, cnt = 0;
        n->earms = (pas_except_arm_t *)pas_zalloc((size_t)cap * sizeof(pas_except_arm_t));
        if (cur(ctx)->kind == TOK_ON) {
            while (match(ctx, TOK_ON)) {
                char vnm[PAS_NAME_MAX] = "", tnm[PAS_NAME_MAX] = "";
                if (cur(ctx)->kind == TOK_IDENT && peek_n(ctx, 1)->kind == TOK_COLON) {
                    pas_strncpy(vnm, adv(ctx)->text, sizeof(vnm));
                    adv(ctx);
                }
                if (cur(ctx)->kind == TOK_IDENT) pas_strncpy(tnm, adv(ctx)->text, sizeof(tnm));
                expect(ctx, TOK_DO);
                pas_sym_t *ts = pas_sym_find(ctx, tnm);
                pas_type_t *et = (ts && ts->kind == SYM_TYPE) ? ts->type : ctx->ty_exception;
                pas_sym_t *ev = NULL;
                if (vnm[0]) {
                    ev = pas_sym_add(ctx, ctx->cur_scope, SYM_VAR, vnm, et);
                    ev->offset = alloc_local(ctx->cur_scope, 4);
                }
                pas_node_t *st = parse_stmt(ctx);
                match(ctx, TOK_SEMI);
                if (cnt >= cap) {
                    cap *= 2;
                    n->earms = (pas_except_arm_t *)realloc(n->earms, (size_t)cap * sizeof(pas_except_arm_t));
                }
                n->earms[cnt].exc_type = et;
                n->earms[cnt].exc_var = ev;
                n->earms[cnt].stmt = st;
                cnt++;
            }
            n->earm_cnt = cnt;
            if (match(ctx, TOK_ELSE)) {
                pas_node_t *eb = pas_node_new(ND_BLOCK, cur(ctx)->line);
                while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
                    pas_node_push(eb, parse_stmt(ctx));
                    match(ctx, TOK_SEMI);
                }
                n->b = eb;
            }
        } else {
            pas_node_t *eb = pas_node_new(ND_BLOCK, cur(ctx)->line);
            while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
                pas_node_push(eb, parse_stmt(ctx));
                match(ctx, TOK_SEMI);
            }
            n->b = eb;
        }
        expect(ctx, TOK_END);
        return n;
    }

    /* Special I/O and New/Dispose statements */
    if (cur(ctx)->kind == TOK_WRITE || is_ident_ci(ctx, "Write")) { adv(ctx); return parse_write_stmt(ctx, false); }
    if (is_ident_ci(ctx, "WriteLn")) { adv(ctx); return parse_write_stmt(ctx, true); }
    if (cur(ctx)->kind == TOK_READ || is_ident_ci(ctx, "Read")) { adv(ctx); return parse_read_stmt(ctx, false); }
    if (is_ident_ci(ctx, "ReadLn")) { adv(ctx); return parse_read_stmt(ctx, true); }
    if (is_ident_ci(ctx, "New")) {
        adv(ctx); expect(ctx, TOK_LPAREN);
        pas_node_t *nn = pas_node_new(ND_NEW, ln);
        nn->a = parse_expr(ctx);
        nn->type = ctx->ty_void;
        if (match(ctx, TOK_COMMA)) {
            char cnm[PAS_NAME_MAX];
            pas_strncpy(cnm, adv(ctx)->text, sizeof(cnm));
            if (nn->a->type && nn->a->type->base) {
                pas_method_t *cm = pas_type_find_method(nn->a->type->base, cnm);
                if (cm) { nn->method = cm; nn->sym = cm->sym; parse_call_args(ctx, nn); }
            }
        }
        expect(ctx, TOK_RPAREN);
        return nn;
    }
    if (is_ident_ci(ctx, "Dispose")) {
        adv(ctx); expect(ctx, TOK_LPAREN);
        pas_node_t *dn = pas_node_new(ND_DISPOSE, ln);
        dn->a = parse_expr(ctx);
        if (match(ctx, TOK_COMMA)) {
            char dnm[PAS_NAME_MAX];
            pas_strncpy(dnm, adv(ctx)->text, sizeof(dnm));
            if (dn->a->type && dn->a->type->base) {
                pas_method_t *dm = pas_type_find_method(dn->a->type->base, dnm);
                if (dm) { dn->method = dm; dn->sym = dm->sym; parse_call_args(ctx, dn); }
            }
        }
        expect(ctx, TOK_RPAREN);
        return dn;
    }

    /* Expression, assignment, or compound assignment */
    pas_node_t *lhs = parse_expr(ctx);
    if (cur(ctx)->kind == TOK_ASSIGN || cur(ctx)->kind == TOK_PLUSEQ || cur(ctx)->kind == TOK_MINUSEQ ||
        cur(ctx)->kind == TOK_STAREQ || cur(ctx)->kind == TOK_SLASHEQ) {
        pas_tok_kind_t aop = adv(ctx)->kind;
        pas_node_t *rhs = parse_expr(ctx);
        if (aop != TOK_ASSIGN) {
            pas_tok_kind_t bop = (aop == TOK_PLUSEQ) ? TOK_PLUS :
                                 (aop == TOK_MINUSEQ) ? TOK_MINUS :
                                 (aop == TOK_STAREQ) ? TOK_STAR : TOK_SLASH;
            pas_node_t *bin = pas_node_new(ND_BINOP, ln);
            bin->op = (int32_t)bop; bin->a = lhs; bin->b = rhs;
            bin->type = bin_result_type(ctx, bop, lhs->type, rhs->type);
            rhs = bin;
        }
        if (lhs->kind == ND_PROP_GET) {
            pas_node_t *ps = pas_node_new(ND_PROP_SET, ln);
            ps->a = lhs->a; ps->b = rhs; ps->prop = lhs->prop;
            return ps;
        }
        pas_node_t *as = pas_node_new(ND_ASSIGN, ln);
        as->a = lhs; as->b = rhs;
        return as;
    }
    return lhs;
}

static pas_node_t *parse_compound(pas_ctx_t *ctx) {
    int32_t ln = cur(ctx)->line;
    expect(ctx, TOK_BEGIN);
    pas_node_t *blk = pas_node_new(ND_BLOCK, ln);
    while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
        pas_node_t *st = parse_stmt(ctx);
        if (st && st->kind != ND_NOP) pas_node_push(blk, st);
        if (!match(ctx, TOK_SEMI)) break;
    }
    expect(ctx, TOK_END);
    return blk;
}

/* ==================== Declarations (const/type/var/proc/unit) ==================== */
static void parse_const_section(pas_ctx_t *ctx) {
    while (cur(ctx)->kind == TOK_IDENT) {
        char nm[PAS_NAME_MAX];
        pas_strncpy(nm, adv(ctx)->text, sizeof(nm));
        pas_type_t *explicit_ty = NULL;
        if (match(ctx, TOK_COLON)) explicit_ty = parse_type(ctx, NULL);
        expect(ctx, TOK_EQ);
        /* Typed array/record const initializer (x, y, ...) */
        if (explicit_ty && match(ctx, TOK_LPAREN)) {
            int depth = 1;
            while (depth > 0 && cur(ctx)->kind != TOK_EOF) {
                if (cur(ctx)->kind == TOK_LPAREN) depth++;
                else if (cur(ctx)->kind == TOK_RPAREN) depth--;
                adv(ctx);
            }
            pas_sym_t *s = pas_sym_add(ctx, ctx->cur_scope, SYM_VAR, nm, explicit_ty);
            s->is_global = true;
            snprintf(s->asm_name, sizeof(s->asm_name), "_bp7_g_%s_%d", nm, (int)++ctx->sym_seq);
            pas_track_global(ctx, s);
            expect(ctx, TOK_SEMI);
            continue;
        }
        pas_node_t *e = parse_expr(ctx);
        int64_t iv = 0; double fv = 0.0; bool ir = false, is = false;
        char sv[PAS_MAX_STR] = ""; int32_t sl = 0;
        if (!eval_const_expr(ctx, e, &iv, &fv, &ir, &is, sv, &sl)) {
            pas_error(ctx, e->line, 1, cur(ctx)->file, "Non-constant expression for '%s'", nm);
        }
        if (explicit_ty) {
            /* Typed const behaves as initialized variable */
            pas_sym_t *s = pas_sym_add(ctx, ctx->cur_scope, SYM_VAR, nm, explicit_ty);
            if (ctx->cur_scope->depth == 0) {
                s->is_global = true;
                snprintf(s->asm_name, sizeof(s->asm_name), "_bp7_g_%s_%d", nm, (int)++ctx->sym_seq);
                s->c_ival = iv; s->c_fval = fv; s->is_const_real = ir; s->is_const_str = is;
                memcpy(s->c_sval, sv, (size_t)sl); s->c_slen = sl;
                pas_track_global(ctx, s);
            } else {
                s->offset = alloc_local(ctx->cur_scope, explicit_ty->size);
            }
        } else {
            pas_type_t *ct = ir ? ctx->ty_double : (is ? ctx->ty_shortstr : (e->type ? e->type : ctx->ty_longint));
            pas_sym_t *s = pas_sym_add(ctx, ctx->cur_scope, SYM_CONST, nm, ct);
            s->is_const_real = ir; s->is_const_str = is;
            s->c_ival = iv; s->c_fval = fv;
            memcpy(s->c_sval, sv, (size_t)sl); s->c_slen = sl;
        }
        expect(ctx, TOK_SEMI);
    }
}

static void parse_type_section(pas_ctx_t *ctx) {
    while (cur(ctx)->kind == TOK_IDENT || cur(ctx)->kind == TOK_GENERIC) {
        if (match(ctx, TOK_GENERIC)) {
            char gname[PAS_NAME_MAX] = "", tparam[PAS_NAME_MAX] = "T";
            if (cur(ctx)->kind == TOK_IDENT) pas_strncpy(gname, adv(ctx)->text, sizeof(gname));
            expect(ctx, TOK_LT);
            if (cur(ctx)->kind == TOK_IDENT) pas_strncpy(tparam, adv(ctx)->text, sizeof(tparam));
            expect(ctx, TOK_GT);
            expect(ctx, TOK_EQ);
            /* Record token slice until matching END; */
            int32_t start = ctx->toks->pos;
            int32_t depth = 0;
            bool is_cls = (cur(ctx)->kind == TOK_CLASS);
            while (cur(ctx)->kind != TOK_EOF) {
                pas_tok_kind_t k = cur(ctx)->kind;
                if (k == TOK_CLASS || k == TOK_OBJECT || k == TOK_RECORD || k == TOK_CASE || k == TOK_BEGIN) depth++;
                else if (k == TOK_END) {
                    depth--;
                    adv(ctx);
                    if (depth <= 0) break;
                    continue;
                }
                adv(ctx);
            }
            int32_t end = ctx->toks->pos;
            if (ctx->generic_cnt < PAS_MAX_GENERICS) {
                pas_generic_def_t *gd = &ctx->generics[ctx->generic_cnt++];
                pas_strncpy(gd->name, gname, sizeof(gd->name));
                pas_strncpy(gd->tparam, tparam, sizeof(gd->tparam));
                gd->tok_cnt = end - start;
                gd->toks = (pas_tok_t *)pas_zalloc((size_t)gd->tok_cnt * sizeof(pas_tok_t));
                memcpy(gd->toks, &ctx->toks->items[start], (size_t)gd->tok_cnt * sizeof(pas_tok_t));
                gd->is_class = is_cls;
            }
            match(ctx, TOK_SEMI);
            continue;
        }
        char nm[PAS_NAME_MAX];
        pas_strncpy(nm, adv(ctx)->text, sizeof(nm));
        expect(ctx, TOK_EQ);
        pas_type_t *t = parse_type(ctx, nm);
        pas_sym_t *ex = pas_sym_find_in(ctx->cur_scope, nm);
        if (ex && ex->kind == SYM_TYPE && ex->type->kind == TY_RECORD && ex->type->size == 0) {
            /* Patch forward pointer base record while keeping all_types linked list intact */
            pas_type_t *saved_next = ex->type->next;
            *(ex->type) = *t;
            ex->type->next = saved_next;
            for (int32_t mi = 0; mi < ex->type->method_cnt; mi++) {
                if (ex->type->methods[mi].owner == t) ex->type->methods[mi].owner = ex->type;
            }
            t->vmt_emitted = true;
        } else if (ex && ex->kind == SYM_TYPE) {
            ex->type = t;
        } else {
            pas_sym_add(ctx, ctx->cur_scope, SYM_TYPE, nm, t);
        }
        expect(ctx, TOK_SEMI);
    }
}

static void parse_var_section(pas_ctx_t *ctx) {
    while (cur(ctx)->kind == TOK_IDENT) {
        char names[16][PAS_NAME_MAX];
        int ncnt = 0;
        while (cur(ctx)->kind == TOK_IDENT) {
            if (ncnt < 16) pas_strncpy(names[ncnt++], adv(ctx)->text, PAS_NAME_MAX);
            else adv(ctx);
            if (!match(ctx, TOK_COMMA)) break;
        }
        expect(ctx, TOK_COLON);
        pas_type_t *vt = parse_type(ctx, NULL);
        if (match(ctx, TOK_ABSOLUTE)) {
            /* Skip absolute specifier */
            while (cur(ctx)->kind != TOK_SEMI && cur(ctx)->kind != TOK_EOF) adv(ctx);
        }
        for (int i = 0; i < ncnt; i++) {
            pas_sym_t *s = pas_sym_add(ctx, ctx->cur_scope, SYM_VAR, names[i], vt);
            if (ctx->cur_scope->depth == 0) {
                s->is_global = true;
                snprintf(s->asm_name, sizeof(s->asm_name), "_bp7_g_%.40s_%d", names[i], (int)++ctx->sym_seq);
                pas_track_global(ctx, s);
            } else {
                s->offset = alloc_local(ctx->cur_scope, vt->size);
            }
        }
        /* Skip optional variable initializer = expr; */
        if (match(ctx, TOK_EQ)) {
            (void)parse_expr(ctx);
        }
        expect(ctx, TOK_SEMI);
    }
}

static void parse_param_list(pas_ctx_t *ctx, pas_sym_t *proc) {
    if (!match(ctx, TOK_LPAREN)) return;
    if (match(ctx, TOK_RPAREN)) return;
    while (cur(ctx)->kind != TOK_RPAREN && cur(ctx)->kind != TOK_EOF) {
        pas_param_kind_t pk = PK_VAL;
        if (match(ctx, TOK_VAR)) pk = PK_VAR;
        else if (match(ctx, TOK_CONST)) pk = PK_CONST;
        else if (match(ctx, TOK_OUT)) pk = PK_OUT;
        char names[16][PAS_NAME_MAX];
        int ncnt = 0;
        while (cur(ctx)->kind == TOK_IDENT) {
            if (ncnt < 16) pas_strncpy(names[ncnt++], adv(ctx)->text, PAS_NAME_MAX);
            else adv(ctx);
            if (!match(ctx, TOK_COMMA)) break;
        }
        pas_type_t *pt = ctx->ty_pointer;
        if (match(ctx, TOK_COLON)) {
            if (match(ctx, TOK_ARRAY) && match(ctx, TOK_OF)) {
                pas_type_t *el = parse_type(ctx, NULL);
                pt = pas_type_array(ctx, 0, 0, el);
                pt->is_open_array = true;
            } else {
                pt = parse_type(ctx, NULL);
            }
        }
        for (int i = 0; i < ncnt && proc->param_cnt < PAS_MAX_PARAMS; i++) {
            pas_sym_t *ps = (pas_sym_t *)pas_zalloc(sizeof(pas_sym_t));
            ps->kind = SYM_PARAM;
            pas_strncpy(ps->name, names[i], sizeof(ps->name));
            ps->type = pt;
            ps->pkind = pk;
            proc->params[proc->param_cnt++] = ps;
        }
        if (!match(ctx, TOK_SEMI)) break;
    }
    expect(ctx, TOK_RPAREN);
}

static void assign_param_offsets(pas_sym_t *proc) {
    int32_t off = 8; /* %a6 + 8 is first arg on stack */
    /* Hidden sret buffer for large return values */
    if (proc->ret_type && (proc->ret_type->kind == TY_SHORTSTRING ||
                           proc->ret_type->kind == TY_SET ||
                           proc->ret_type->kind == TY_RECORD ||
                           proc->ret_type->kind == TY_OBJECT)) {
        proc->result_off = off;
        off += 4;
    }
    if (proc->is_method) off += 4;      /* hidden Self */
    if (proc->needs_slink) off += 4;    /* hidden static link */
    for (int32_t i = 0; i < proc->param_cnt; i++) {
        pas_sym_t *ps = proc->params[i];
        ps->offset = off;
        if (ps->pkind == PK_VAL && ps->type && ps->type->kind == TY_DOUBLE) off += 8;
        else off += 4;
    }
}

static void parse_proc_decl(pas_ctx_t *ctx, bool is_iface, pas_type_t *owner_cls,
                            bool is_ctor, bool is_dtor, bool is_func) {
    char nm[PAS_NAME_MAX];
    char cls_nm[PAS_NAME_MAX] = "";
    if (cur(ctx)->kind != TOK_IDENT) { expect(ctx, TOK_IDENT); return; }
    pas_strncpy(nm, adv(ctx)->text, sizeof(nm));

    pas_type_t *impl_cls = owner_cls;
    /* Method implementation: procedure TMyObj.DoIt(...) */
    if (!owner_cls && match(ctx, TOK_DOT) && cur(ctx)->kind == TOK_IDENT) {
        pas_strncpy(cls_nm, nm, sizeof(cls_nm));
        pas_strncpy(nm, adv(ctx)->text, sizeof(nm));
        pas_sym_t *cs = pas_sym_find(ctx, cls_nm);
        if (cs && cs->kind == SYM_TYPE && (cs->type->kind == TY_OBJECT || cs->type->kind == TY_CLASS)) {
            impl_cls = cs->type;
        } else {
            pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file, "Unknown class/object '%s'", cls_nm);
        }
    }

    pas_sym_t *proc = (pas_sym_t *)pas_zalloc(sizeof(pas_sym_t));
    proc->kind = SYM_PROC;
    pas_strncpy(proc->name, nm, sizeof(proc->name));
    proc->owner_type = impl_cls;
    proc->is_method = (impl_cls != NULL);
    proc->is_ctor = is_ctor;
    proc->is_dtor = is_dtor;
    proc->ret_type = ctx->ty_void;
    proc->vmt_slot = -1;
    proc->depth = ctx->cur_scope->depth + 1;
    proc->needs_slink = (!proc->is_method && ctx->cur_scope->depth >= 1);

    parse_param_list(ctx, proc);
    if (is_func && match(ctx, TOK_COLON)) proc->ret_type = parse_type(ctx, NULL);
    if (is_ctor && impl_cls && impl_cls->kind == TY_CLASS) proc->ret_type = impl_cls;

    /* Directives */
    bool is_virt = false, is_ovr = false, is_ext = false, is_fwd = false, is_inl = false;
    char ext_name[128] = "";
    uint8_t inl_bytes[64]; int32_t inl_len = 0;

    for (;;) {
        if (match(ctx, TOK_SEMI)) continue;
        if (match(ctx, TOK_VIRTUAL)) { is_virt = true; continue; }
        if (match(ctx, TOK_OVERRIDE)) { is_ovr = true; is_virt = true; continue; }
        if (match(ctx, TOK_ABSTRACT)) { is_virt = true; continue; }
        if (match(ctx, TOK_REINTRODUCE) || match(ctx, TOK_OVERLOAD) ||
            match(ctx, TOK_CDECL) || match(ctx, TOK_STDCALL) || match(ctx, TOK_PASCAL_KW) ||
            match(ctx, TOK_FAR) || match(ctx, TOK_NEAR) || match(ctx, TOK_EXPORT) ||
            match(ctx, TOK_STATIC)) continue;
        if (match(ctx, TOK_FORWARD)) { is_fwd = true; continue; }
        if (match(ctx, TOK_EXTERNAL)) {
            is_ext = true;
            if (cur(ctx)->kind == TOK_STR || cur(ctx)->kind == TOK_CHAR) adv(ctx); /* lib name optional */
            if (is_ident_ci(ctx, "name")) {
                adv(ctx);
                if (cur(ctx)->kind == TOK_STR) pas_strncpy(ext_name, adv(ctx)->text, sizeof(ext_name));
            }
            continue;
        }
        if (match(ctx, TOK_INLINE)) {
            if (match(ctx, TOK_LPAREN)) {
                is_inl = true;
                while (cur(ctx)->kind != TOK_RPAREN && cur(ctx)->kind != TOK_EOF) {
                    if (cur(ctx)->kind == TOK_INT) {
                        int64_t b = adv(ctx)->ival;
                        if (inl_len < 60) inl_bytes[inl_len++] = (uint8_t)(b & 0xFF);
                    } else {
                        pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur(ctx)->file, "Expected integer byte in inline()");
                        adv(ctx);
                    }
                    if (!match(ctx, TOK_SLASH)) break;
                }
                expect(ctx, TOK_RPAREN);
            }
            continue;
        }
        break;
    }

    proc->is_virtual = is_virt;
    proc->is_override = is_ovr;
    proc->is_external = is_ext;
    proc->is_forward = is_fwd;
    proc->is_inline = is_inl;
    if (is_inl) { memcpy(proc->inline_bytes, inl_bytes, (size_t)inl_len); proc->inline_len = inl_len; }

    /* Reuse forward/interface declaration if present */
    pas_sym_t *existing = NULL;
    if (impl_cls) {
        pas_method_t *em = pas_type_find_method_in(impl_cls, nm);
        if (em && em->sym) existing = em->sym;
    } else {
        pas_sym_t *es = pas_sym_find_in(ctx->cur_scope, nm);
        if (es && es->kind == SYM_PROC) existing = es;
    }

    if (existing && !owner_cls) {
        /* Copy param names/types from implementation if matching */
        if (proc->param_cnt > 0) {
            existing->param_cnt = proc->param_cnt;
            for (int i = 0; i < proc->param_cnt; i++) existing->params[i] = proc->params[i];
        }
        if (proc->ret_type && proc->ret_type != ctx->ty_void) existing->ret_type = proc->ret_type;
        if (is_ext) {
            existing->is_external = true;
            pas_strncpy(existing->asm_name, ext_name[0] ? ext_name : nm, sizeof(existing->asm_name));
        }
        if (is_inl) {
            existing->is_inline = true;
            memcpy(existing->inline_bytes, inl_bytes, (size_t)inl_len);
            existing->inline_len = inl_len;
        }
        proc = existing;
    } else {
        if (is_ext) {
            pas_strncpy(proc->asm_name, ext_name[0] ? ext_name : nm, sizeof(proc->asm_name));
        } else if (impl_cls) {
            snprintf(proc->asm_name, sizeof(proc->asm_name), "_bp7_m_%.40s_%.40s_%d", impl_cls->name, nm, (int)++ctx->sym_seq);
        } else {
            snprintf(proc->asm_name, sizeof(proc->asm_name), "_bp7_p_%s_%d", nm, (int)++ctx->sym_seq);
        }
        if (impl_cls) {
            pas_method_t *mm = pas_type_add_method(impl_cls, nm, proc, is_virt, is_ctor, is_dtor, is_ovr);
            proc->vmt_slot = mm->vmt_slot;
            proc->is_virtual = mm->is_virtual;
        } else {
            proc->next = ctx->cur_scope->syms;
            ctx->cur_scope->syms = proc;
        }
        if (!is_ext && !is_inl) pas_track_proc(ctx, proc);
    }

    if (is_iface || is_ext || is_fwd || is_inl || owner_cls) return;

    /* Parse procedure body */
    assign_param_offsets(proc);
    pas_scope_t *lsc = pas_scope_push(ctx, proc);
    proc->local_scope = lsc;
    for (int32_t i = 0; i < proc->param_cnt; i++) {
        pas_sym_t *ps = proc->params[i];
        ps->depth = lsc->depth;
        ps->next = lsc->syms;
        lsc->syms = ps;
    }
    if (proc->ret_type && proc->ret_type != ctx->ty_void &&
        proc->ret_type->kind != TY_SHORTSTRING && proc->ret_type->kind != TY_SET &&
        proc->ret_type->kind != TY_RECORD && proc->ret_type->kind != TY_OBJECT) {
        proc->result_off = alloc_local(lsc, proc->ret_type->size);
    }
    pas_sym_t *prev_proc = ctx->cur_proc;
    pas_type_t *prev_cls = ctx->cur_class;
    ctx->cur_proc = proc;
    if (impl_cls) ctx->cur_class = impl_cls;

    parse_decl_section(ctx, false);
    if (cur(ctx)->kind == TOK_BEGIN) {
        proc->body = parse_compound(ctx);
        proc->has_body = true;
    } else if (match(ctx, TOK_ASM)) {
        pas_node_t *an = pas_node_new(ND_ASM, cur(ctx)->line);
        add_str_copy(an, peek_n(ctx, -1)->text, (int32_t)strlen(peek_n(ctx, -1)->text));
        expect(ctx, TOK_END);
        proc->body = an;
        proc->has_body = true;
    } else {
        expect(ctx, TOK_BEGIN);
    }
    proc->local_bytes = lsc->local_bytes;
    ctx->cur_proc = prev_proc;
    ctx->cur_class = prev_cls;
    pas_scope_pop(ctx);
    expect(ctx, TOK_SEMI);
}

static void parse_decl_section(pas_ctx_t *ctx, bool is_iface) {
    for (;;) {
        if (match(ctx, TOK_CONST)) parse_const_section(ctx);
        else if (match(ctx, TOK_TYPE)) parse_type_section(ctx);
        else if (match(ctx, TOK_VAR) || match(ctx, TOK_THREADVAR)) parse_var_section(ctx);
        else if (match(ctx, TOK_LABEL)) {
            while (cur(ctx)->kind != TOK_SEMI && cur(ctx)->kind != TOK_EOF) adv(ctx);
            match(ctx, TOK_SEMI);
        } else if (match(ctx, TOK_PROCEDURE)) {
            parse_proc_decl(ctx, is_iface, NULL, false, false, false);
        } else if (match(ctx, TOK_FUNCTION)) {
            parse_proc_decl(ctx, is_iface, NULL, false, false, true);
        } else if (match(ctx, TOK_CONSTRUCTOR)) {
            parse_proc_decl(ctx, is_iface, NULL, true, false, false);
        } else if (match(ctx, TOK_DESTRUCTOR)) {
            parse_proc_decl(ctx, is_iface, NULL, false, true, false);
        } else {
            break;
        }
    }
}

static void parse_uses_clause(pas_ctx_t *ctx, const char *cur_file) {
    if (!match(ctx, TOK_USES)) return;
    char names[32][PAS_NAME_MAX];
    int ncnt = 0;
    do {
        if (cur(ctx)->kind != TOK_IDENT) break;
        if (ncnt < 32) pas_strncpy(names[ncnt++], adv(ctx)->text, PAS_NAME_MAX);
        else adv(ctx);
        if (match(ctx, TOK_IN) && cur(ctx)->kind == TOK_STR) adv(ctx);
    } while (match(ctx, TOK_COMMA));
    expect(ctx, TOK_SEMI);
    for (int i = 0; i < ncnt; i++) {
        (void)pas_parse_unit(ctx, names[i], cur_file);
    }
}

bool pas_parse_unit(pas_ctx_t *ctx, const char *unit_name, const char *cur_file) {
    if (pas_stricmp(unit_name, "System") == 0) return true; /* built-in */
    for (int i = 0; i < ctx->unit_cnt; i++) {
        if (pas_stricmp(ctx->units[i].name, unit_name) == 0) return true;
    }
    char path[PAS_MAX_STR];
    if (!pas_find_file(ctx, unit_name, ".pas", cur_file, path, sizeof(path))) {
        pas_error(ctx, cur(ctx)->line, cur(ctx)->col, cur_file, "Cannot find unit '%s'", unit_name);
        return false;
    }
    if (ctx->unit_cnt >= PAS_MAX_UNITS) {
        pas_error(ctx, 1, 1, path, "Too many units");
        return false;
    }
    pas_unit_info_t *ui = &ctx->units[ctx->unit_cnt++];
    memset(ui, 0, sizeof(*ui));
    pas_strncpy(ui->name, unit_name, sizeof(ui->name));
    pas_strncpy(ui->path, path, sizeof(ui->path));
    ui->loaded = true;
    pas_sym_add(ctx, ctx->global_scope, SYM_UNIT, unit_name, ctx->ty_void);

    pas_tok_vec_t uv;
    memset(&uv, 0, sizeof(uv));
    bool saved_ls = ctx->long_strings;
    pas_mode_t saved_mode = ctx->mode;
    pas_tok_vec_t *saved_toks = ctx->toks;
    pas_scope_t *saved_scope = ctx->cur_scope;
    pas_unit_info_t *saved_unit = ctx->cur_unit;

    if (!pas_lex_file(ctx, path, &uv, 0)) {
        pas_tok_vec_free(&uv);
        return false;
    }
    ctx->toks = &uv;
    ctx->cur_scope = ctx->global_scope;
    ctx->cur_unit = ui;

    expect(ctx, TOK_UNIT);
    if (cur(ctx)->kind == TOK_IDENT) pas_strncpy(ui->name, adv(ctx)->text, sizeof(ui->name));
    expect(ctx, TOK_SEMI);
    expect(ctx, TOK_INTERFACE);
    ctx->in_interface = true;
    parse_uses_clause(ctx, path);
    parse_decl_section(ctx, true);

    expect(ctx, TOK_IMPLEMENTATION);
    ctx->in_interface = false;
    parse_uses_clause(ctx, path);
    parse_decl_section(ctx, false);

    if (match(ctx, TOK_INITIALIZATION)) {
        pas_node_t *ib = pas_node_new(ND_BLOCK, cur(ctx)->line);
        while (cur(ctx)->kind != TOK_FINALIZATION && cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
            pas_node_push(ib, parse_stmt(ctx));
            match(ctx, TOK_SEMI);
        }
        ui->init_body = ib;
        if (match(ctx, TOK_FINALIZATION)) {
            pas_node_t *fb = pas_node_new(ND_BLOCK, cur(ctx)->line);
            while (cur(ctx)->kind != TOK_END && cur(ctx)->kind != TOK_EOF) {
                pas_node_push(fb, parse_stmt(ctx));
                match(ctx, TOK_SEMI);
            }
            ui->fini_body = fb;
        }
        expect(ctx, TOK_END);
    } else if (cur(ctx)->kind == TOK_BEGIN) {
        ui->init_body = parse_compound(ctx);
    } else {
        expect(ctx, TOK_END);
    }
    expect(ctx, TOK_DOT);

    if (ctx->init_order_cnt < PAS_MAX_UNITS) {
        ctx->init_order[ctx->init_order_cnt++] = ui;
    }

    ctx->toks = saved_toks;
    ctx->cur_scope = saved_scope;
    ctx->cur_unit = saved_unit;
    ctx->long_strings = saved_ls;
    ctx->mode = saved_mode;
    pas_tok_vec_free(&uv);
    return ctx->err_cnt == 0;
}

bool pas_parse_program(pas_ctx_t *ctx, const char *path) {
    pas_tok_vec_t pv;
    memset(&pv, 0, sizeof(pv));
    if (!pas_lex_file(ctx, path, &pv, 0)) {
        pas_tok_vec_free(&pv);
        return false;
    }
    ctx->toks = &pv;
    if (match(ctx, TOK_PROGRAM)) {
        if (cur(ctx)->kind == TOK_IDENT) pas_strncpy(ctx->prog_name, adv(ctx)->text, sizeof(ctx->prog_name));
        if (match(ctx, TOK_LPAREN)) {
            while (cur(ctx)->kind != TOK_RPAREN && cur(ctx)->kind != TOK_EOF) adv(ctx);
            expect(ctx, TOK_RPAREN);
        }
        expect(ctx, TOK_SEMI);
    } else {
        pas_strncpy(ctx->prog_name, "PascalProg", sizeof(ctx->prog_name));
    }
    parse_uses_clause(ctx, path);
    parse_decl_section(ctx, false);
    if (cur(ctx)->kind == TOK_BEGIN) {
        ctx->prog_body = parse_compound(ctx);
    } else {
        expect(ctx, TOK_BEGIN);
    }
    expect(ctx, TOK_DOT);
    pas_tok_vec_free(&pv);
    ctx->toks = NULL;
    return ctx->err_cnt == 0;
}
