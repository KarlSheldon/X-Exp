#include "rs_common.h"

rs_struct_info_t *rs_find_struct(rs_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return NULL;
    for (int i = 0; i < ctx->nstructs; i++)
        if (strcmp(ctx->structs[i].name, name) == 0) return &ctx->structs[i];
    return NULL;
}

rs_enum_info_t *rs_find_enum(rs_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return NULL;
    for (int i = 0; i < ctx->nenums; i++)
        if (strcmp(ctx->enums[i].name, name) == 0) return &ctx->enums[i];
    return NULL;
}

rs_fn_sig_t *rs_find_func(rs_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return NULL;
    for (int i = 0; i < ctx->nfuncs; i++)
        if (strcmp(ctx->funcs[i].name, name) == 0) return &ctx->funcs[i];
    return NULL;
}

typedef struct chk_scope {
    rs_sym_meta_t syms[RS_MAX_SYMS];
    int nsyms;
    int depth;
    int loop_depth;
} chk_scope_t;

static rs_sym_meta_t *sym_find(chk_scope_t *S, const char *name) {
    for (int i = S->nsyms - 1; i >= 0; i--) {
        if (strcmp(S->syms[i].name, name) == 0) return &S->syms[i];
    }
    return NULL;
}

static void sym_add(chk_scope_t *S, const char *name, rs_type_t ty, int is_mut, int is_const) {
    if (!name || !*name || strcmp(name, "_") == 0 || S->nsyms >= RS_MAX_SYMS) return;
    rs_sym_meta_t *m = &S->syms[S->nsyms++];
    memset(m, 0, sizeof(*m));
    snprintf(m->name, sizeof(m->name), "%s", name);
    m->ty = ty; m->is_mut = is_mut; m->is_const = is_const; m->scope_depth = S->depth;
}

static void scope_pop(chk_scope_t *S) {
    while (S->nsyms > 0 && S->syms[S->nsyms - 1].scope_depth == S->depth) S->nsyms--;
    if (S->depth > 0) S->depth--;
}

static rs_type_t infer_expr(rs_node_t *n, chk_scope_t *S, rs_ctx_t *ctx, int is_move_ctx);

static void mark_moved(rs_sym_meta_t *sym, int line, rs_ctx_t *ctx) {
    (void)ctx;
    if (!sym || sym->is_const) return;
    if (rs_ty_is_move(sym->ty.kind)) {
        sym->moved = 1;
        sym->moved_line = line;
    }
}

static rs_type_t infer_expr(rs_node_t *n, chk_scope_t *S, rs_ctx_t *ctx, int is_move_ctx) {
    rs_type_t unk; memset(&unk, 0, sizeof(unk));
    if (!n) return unk;
    switch (n->kind) {
        case RN_INT:   n->ty.kind = TY_I64; return n->ty;
        case RN_FLOAT: n->ty.kind = TY_F64; return n->ty;
        case RN_STR:   n->ty.kind = TY_STR; return n->ty;
        case RN_CHAR:  n->ty.kind = TY_CHAR; return n->ty;
        case RN_BOOL:  n->ty.kind = TY_BOOL; return n->ty;
        case RN_UNIT:  n->ty.kind = TY_UNIT; return n->ty;
        case RN_IDENT: {
            if (strcmp(n->name, "_") == 0) return unk;
            rs_sym_meta_t *s = sym_find(S, n->name);
            if (!s) {
                /* Known builtins/variants/functions */
                if (strcmp(n->name, "None") == 0) { n->ty.kind = TY_OPTION; return n->ty; }
                if (rs_find_func(ctx, n->name) || rs_find_struct(ctx, n->name) || rs_find_enum(ctx, n->name))
                    return unk;
                /* Allow module names or self */
                if (strcmp(n->name, "self") == 0 || strcmp(n->name, "String") == 0 ||
                    strcmp(n->name, "Vec") == 0 || strcmp(n->name, "HashMap") == 0 ||
                    strcmp(n->name, "std") == 0 || strcmp(n->name, "arexx") == 0 ||
                    strcmp(n->name, "amiga") == 0 || strcmp(n->name, "amiga_sys") == 0 ||
                    strcmp(n->name, "amiga_gfx") == 0 || strcmp(n->name, "amiga_sound") == 0 ||
                    strcmp(n->name, "serde_json") == 0 ||
                    strcmp(n->name, "rand") == 0 || strcmp(n->name, "sha2") == 0 ||
                    strcmp(n->name, "crc32") == 0 || strcmp(n->name, "regex") == 0 ||
                    strcmp(n->name, "chrono") == 0 || strcmp(n->name, "flate2") == 0 ||
                    strcmp(n->name, "clap") == 0) return unk;
                char msg[160];
                snprintf(msg, sizeof(msg), "cannot find value `%s` in this scope", n->name);
                rs_diag_emit(ctx, 0, "E0425", n->line, n->col, msg);
                return unk;
            }
            if (s->moved) {
                char msg[192];
                snprintf(msg, sizeof(msg), "borrow/use of moved value: `%s` (value moved on line %d)",
                         n->name, s->moved_line);
                rs_diag_emit(ctx, 0, "E0382", n->line, n->col, msg);
            } else if (is_move_ctx && rs_ty_is_move(s->ty.kind)) {
                mark_moved(s, n->line, ctx);
            }
            n->ty = s->ty;
            return s->ty;
        }
        case RN_PATH:
            if (strncmp(n->name, "Some", 4) == 0 || strncmp(n->name, "None", 4) == 0) n->ty.kind = TY_OPTION;
            else if (strncmp(n->name, "Ok", 2) == 0 || strncmp(n->name, "Err", 3) == 0) n->ty.kind = TY_RESULT;
            return n->ty;
        case RN_UNOP: {
            if (strcmp(n->op, "&") == 0 || strcmp(n->op, "&mut") == 0) {
                /* Borrowing does NOT move the owner */
                rs_type_t inner = infer_expr(n->a, S, ctx, 0);
                if (strcmp(n->op, "&mut") == 0 && n->a && n->a->kind == RN_IDENT) {
                    rs_sym_meta_t *s = sym_find(S, n->a->name);
                    if (s && !s->is_mut) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "cannot borrow `%s` as mutable, as it is not declared as mutable", n->a->name);
                        rs_diag_emit(ctx, 0, "E0596", n->line, n->col, msg);
                    }
                }
                return inner;
            }
            return infer_expr(n->a, S, ctx, 0);
        }
        case RN_BINOP: {
            rs_type_t lt = infer_expr(n->a, S, ctx, 0);
            rs_type_t rt = infer_expr(n->b, S, ctx, 0);
            if (strcmp(n->op, "==") == 0 || strcmp(n->op, "!=") == 0 ||
                strcmp(n->op, "<") == 0 || strcmp(n->op, "<=") == 0 ||
                strcmp(n->op, ">") == 0 || strcmp(n->op, ">=") == 0 ||
                strcmp(n->op, "&&") == 0 || strcmp(n->op, "||") == 0) {
                n->ty.kind = TY_BOOL; return n->ty;
            }
            if ((lt.kind == TY_I64 && rt.kind == TY_STR) || (lt.kind == TY_STR && rt.kind == TY_I64)) {
                rs_diag_emit(ctx, 0, "E0308", n->line, n->col, "mismatched types in binary operation");
            }
            n->ty = (lt.kind != TY_UNKNOWN) ? lt : rt;
            return n->ty;
        }
        case RN_ASSIGN: {
            if (n->a && n->a->kind == RN_IDENT) {
                rs_sym_meta_t *s = sym_find(S, n->a->name);
                if (s) {
                    if (!s->is_mut) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "cannot assign twice to immutable variable `%s` (use `let mut`)", n->a->name);
                        rs_diag_emit(ctx, 0, "E0384", n->line, n->col, msg);
                    }
                    s->moved = 0; /* re-initialized */
                } else {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "cannot find value `%s` in this scope", n->a->name);
                    rs_diag_emit(ctx, 0, "E0425", n->line, n->col, msg);
                }
            } else {
                (void)infer_expr(n->a, S, ctx, 0);
            }
            (void)infer_expr(n->b, S, ctx, 1);
            n->ty.kind = TY_UNIT; return n->ty;
        }
        case RN_CAST:
            (void)infer_expr(n->a, S, ctx, 0);
            return n->ty;
        case RN_TRY:
            return infer_expr(n->a, S, ctx, 0);
        case RN_CALL: {
            /* Check if callee takes String/Vec by value -> moves arguments */
            int moves_args = 0;
            rs_fn_sig_t *fs = NULL;
            if (n->a && (n->a->kind == RN_IDENT || n->a->kind == RN_PATH)) {
                fs = rs_find_func(ctx, n->a->name);
                if (fs) moves_args = 1;
            }
            for (int i = 0; i < n->nkids; i++) {
                int mv = 0;
                if (moves_args && fs && i < fs->nparams && rs_ty_is_move(fs->params[i].kind)) mv = 1;
                (void)infer_expr(n->kids[i], S, ctx, mv);
            }
            if (n->a && n->a->kind == RN_PATH) {
                if (strcmp(n->a->name, "String::from") == 0 || strcmp(n->a->name, "String::new") == 0)
                    n->ty.kind = TY_STRING;
                else if (strcmp(n->a->name, "Vec::new") == 0) n->ty.kind = TY_VEC;
                else if (strcmp(n->a->name, "HashMap::new") == 0) n->ty.kind = TY_MAP;
                else if (strcmp(n->a->name, "Some") == 0) n->ty.kind = TY_OPTION;
                else if (strcmp(n->a->name, "Ok") == 0 || strcmp(n->a->name, "Err") == 0) n->ty.kind = TY_RESULT;
                else if (fs) n->ty = fs->ret_ty;
            } else if (fs) n->ty = fs->ret_ty;
            return n->ty;
        }
        case RN_METHOD: {
            rs_type_t recv = infer_expr(n->a, S, ctx, 0);
            for (int i = 0; i < n->nkids; i++) (void)infer_expr(n->kids[i], S, ctx, 0);
            if (strcmp(n->name, "len") == 0) n->ty.kind = TY_U64;
            else if (strcmp(n->name, "is_empty") == 0 || strcmp(n->name, "contains") == 0 ||
                     strcmp(n->name, "starts_with") == 0 || strcmp(n->name, "ends_with") == 0 ||
                     strcmp(n->name, "is_some") == 0 || strcmp(n->name, "is_none") == 0 ||
                     strcmp(n->name, "is_ok") == 0 || strcmp(n->name, "is_err") == 0) n->ty.kind = TY_BOOL;
            else if (strcmp(n->name, "to_string") == 0 || strcmp(n->name, "to_uppercase") == 0 ||
                     strcmp(n->name, "to_lowercase") == 0 || strcmp(n->name, "trim") == 0 ||
                     strcmp(n->name, "replace") == 0 || strcmp(n->name, "join") == 0) n->ty.kind = TY_STRING;
            else if (strcmp(n->name, "clone") == 0) n->ty = recv;
            return n->ty;
        }
        case RN_FIELD:
            (void)infer_expr(n->a, S, ctx, 0);
            return unk;
        case RN_INDEX:
            (void)infer_expr(n->a, S, ctx, 0);
            (void)infer_expr(n->b, S, ctx, 0);
            return unk;
        case RN_MACRO:
            for (int i = 0; i < n->nkids; i++) (void)infer_expr(n->kids[i], S, ctx, 0);
            if (strcmp(n->name, "format") == 0) n->ty.kind = TY_STRING;
            else if (strcmp(n->name, "vec") == 0) n->ty.kind = TY_VEC;
            else if (strcmp(n->name, "matches") == 0) n->ty.kind = TY_BOOL;
            return n->ty;
        case RN_STRUCT_LIT:
            for (int i = 0; i < n->nkids; i++) (void)infer_expr(n->kids[i]->a, S, ctx, 0);
            n->ty = rs_parse_type_name(n->name);
            return n->ty;
        case RN_ARRAY_LIT:
            for (int i = 0; i < n->nkids; i++) (void)infer_expr(n->kids[i], S, ctx, 0);
            (void)infer_expr(n->a, S, ctx, 0);
            (void)infer_expr(n->b, S, ctx, 0);
            n->ty.kind = TY_VEC; return n->ty;
        case RN_RANGE:
            (void)infer_expr(n->a, S, ctx, 0);
            (void)infer_expr(n->b, S, ctx, 0);
            return unk;
        case RN_BLOCK: {
            S->depth++;
            rs_type_t last = unk;
            for (int i = 0; i < n->nkids; i++) {
                rs_node_t *st = n->kids[i];
                if (st->kind == RN_LET) {
                    rs_type_t rt = infer_expr(st->a, S, ctx, 1);
                    if (st->ty.kind == TY_UNKNOWN) st->ty = rt;
                    sym_add(S, st->name, st->ty, st->flag_mut, 0);
                } else if (st->kind == RN_EXPR_STMT) {
                    last = infer_expr(st->a, S, ctx, 0);
                } else {
                    last = infer_expr(st, S, ctx, 0);
                }
            }
            scope_pop(S);
            n->ty = n->ret_tail ? last : unk;
            return n->ty;
        }
        case RN_IF:
            (void)infer_expr(n->a, S, ctx, 0);
            (void)infer_expr(n->b, S, ctx, 0);
            (void)infer_expr(n->c, S, ctx, 0);
            return unk;
        case RN_IF_LET:
            (void)infer_expr(n->a, S, ctx, 0);
            S->depth++;
            if (n->params_raw[0]) sym_add(S, n->params_raw, unk, 0, 0);
            (void)infer_expr(n->b, S, ctx, 0);
            scope_pop(S);
            (void)infer_expr(n->c, S, ctx, 0);
            return unk;
        case RN_WHILE:
            (void)infer_expr(n->a, S, ctx, 0);
            S->loop_depth++;
            (void)infer_expr(n->b, S, ctx, 0);
            S->loop_depth--;
            return unk;
        case RN_LOOP:
            S->loop_depth++;
            (void)infer_expr(n->a, S, ctx, 0);
            S->loop_depth--;
            return unk;
        case RN_FOR:
            (void)infer_expr(n->a, S, ctx, 0);
            S->depth++;
            S->loop_depth++;
            sym_add(S, n->name, rs_parse_type_name("i64"), 0, 0);
            (void)infer_expr(n->b, S, ctx, 0);
            S->loop_depth--;
            scope_pop(S);
            return unk;
        case RN_MATCH:
            (void)infer_expr(n->a, S, ctx, 0);
            for (int i = 0; i < n->nkids; i++) {
                rs_node_t *arm = n->kids[i];
                S->depth++;
                for (int k = 0; k < arm->nkids; k++) {
                    if (arm->kids[k]->kind == RN_PATH && arm->kids[k]->params_raw[0])
                        sym_add(S, arm->kids[k]->params_raw, unk, 0, 0);
                }
                (void)infer_expr(arm->b, S, ctx, 0);
                (void)infer_expr(arm->a, S, ctx, 0);
                scope_pop(S);
            }
            return unk;
        case RN_RETURN:
            (void)infer_expr(n->a, S, ctx, 1);
            return unk;
        case RN_BREAK:
        case RN_CONTINUE:
            if (S->loop_depth <= 0) {
                rs_diag_emit(ctx, 0, "E0268", n->line, n->col,
                             n->kind == RN_BREAK ? "`break` outside of a loop" : "`continue` outside of a loop");
            }
            return unk;
        case RN_CLOSURE:
            S->depth++;
            for (int i = 0; i < n->nkids; i++) sym_add(S, n->kids[i]->name, n->kids[i]->ty, 0, 0);
            (void)infer_expr(n->a, S, ctx, 0);
            scope_pop(S);
            return unk;
        default:
            return unk;
    }
}

static void register_fn(rs_ctx_t *ctx, const rs_node_t *fn, const char *owner) {
    if (ctx->nfuncs >= RS_MAX_FUNCS) return;
    rs_fn_sig_t *fs = &ctx->funcs[ctx->nfuncs++];
    memset(fs, 0, sizeof(*fs));
    if (owner && *owner) {
        snprintf(fs->name, sizeof(fs->name), "%s::%s", owner, fn->name);
        snprintf(fs->owner, sizeof(fs->owner), "%s", owner);
    } else {
        snprintf(fs->name, sizeof(fs->name), "%s", fn->name);
    }
    fs->ret_ty = fn->ty;
    fs->is_test = fn->flag_test;
    for (int i = 0; i < fn->nkids && i < 16; i++) {
        rs_node_t *pr = fn->kids[i];
        fs->params[i] = pr->ty;
        snprintf(fs->param_names[i], 64, "%s", pr->name);
        fs->param_mut[i] = pr->flag_mut;
        if (strcmp(pr->name, "self") == 0) { fs->is_method = 1; fs->self_mut = pr->flag_mut; }
        fs->nparams++;
    }
}

int rs_check_program(rs_node_t *prog, rs_ctx_t *ctx) {
    /* Pass 1: register structs, enums, functions */
    for (int i = 0; i < prog->nkids; i++) {
        rs_node_t *it = prog->kids[i];
        if (it->kind == RN_STRUCT && ctx->nstructs < RS_MAX_STRUCTS) {
            rs_struct_info_t *si = &ctx->structs[ctx->nstructs++];
            memset(si, 0, sizeof(*si));
            snprintf(si->name, sizeof(si->name), "%s", it->name);
            for (int f = 0; f < it->nkids && f < 24; f++) {
                snprintf(si->fields[f].name, 64, "%s", it->kids[f]->name);
                si->fields[f].ty = it->kids[f]->ty;
                si->nfields++;
            }
        } else if (it->kind == RN_ENUM && ctx->nenums < RS_MAX_ENUMS) {
            rs_enum_info_t *ei = &ctx->enums[ctx->nenums++];
            memset(ei, 0, sizeof(*ei));
            snprintf(ei->name, sizeof(ei->name), "%s", it->name);
            for (int v = 0; v < it->nkids && v < 24; v++) {
                snprintf(ei->vars[v].name, 64, "%s", it->kids[v]->name);
                ei->vars[v].has_payload = it->kids[v]->flag_ref;
                ei->vars[v].payload_ty = it->kids[v]->ty;
                ei->nvars++;
            }
        } else if (it->kind == RN_FN) {
            register_fn(ctx, it, NULL);
        } else if (it->kind == RN_IMPL) {
            for (int m = 0; m < it->nkids; m++) {
                if (it->kids[m]->kind == RN_FN) register_fn(ctx, it->kids[m], it->self_type);
            }
        }
    }

    /* Pass 2: check bodies (ownership, mutability, moves, loops, undefined names) */
    for (int i = 0; i < prog->nkids; i++) {
        rs_node_t *it = prog->kids[i];
        if (it->kind == RN_FN && it->a) {
            chk_scope_t S; memset(&S, 0, sizeof(S));
            for (int p = 0; p < it->nkids; p++) {
                sym_add(&S, it->kids[p]->name, it->kids[p]->ty, it->kids[p]->flag_mut, 0);
            }
            (void)infer_expr(it->a, &S, ctx, 0);
        } else if (it->kind == RN_IMPL) {
            for (int m = 0; m < it->nkids; m++) {
                rs_node_t *fn = it->kids[m];
                if (fn->kind == RN_FN && fn->a) {
                    chk_scope_t S; memset(&S, 0, sizeof(S));
                    for (int p = 0; p < fn->nkids; p++) {
                        sym_add(&S, fn->kids[p]->name, fn->kids[p]->ty, fn->kids[p]->flag_mut, 0);
                    }
                    (void)infer_expr(fn->a, &S, ctx, 0);
                }
            }
        }
    }
    return ctx->diags.errors > 0 ? -1 : 0;
}
