/* Clean-room native MC68060 GAS assembly emitter for Borland Pascal 7.0 & Free Pascal.
 * Stack-machine evaluator using caller-saved %d0/%d1/%a0/%a1/%fp0/%fp1.
 * Frame locals & expression temps live at negative %a6 offsets (size patched via .equ). */
#include "pas_common.h"
#include <stdarg.h>

static int32_t g_temp_cur = 0;
static int32_t g_temp_max = 0;
static int32_t g_base_locals = 0;
static int32_t g_fn_id = 0;

static void emit(pas_ctx_t *ctx, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(ctx->out, fmt, ap);
    va_end(ap);
    fputc('\n', ctx->out);
}

static int32_t new_lbl(pas_ctx_t *ctx) { return ++ctx->lbl_seq; }

static int32_t add_str_lit(pas_ctx_t *ctx, const char *s, int32_t len) {
    if (ctx->str_cnt >= ctx->str_cap) {
        int32_t nc = ctx->str_cap ? ctx->str_cap * 2 : 64;
        ctx->str_pool = (char **)realloc(ctx->str_pool, (size_t)nc * sizeof(char *));
        ctx->str_lens = (int32_t *)realloc(ctx->str_lens, (size_t)nc * sizeof(int32_t));
        ctx->str_cap = nc;
    }
    int32_t id = ctx->str_cnt++;
    char *cp = (char *)pas_zalloc((size_t)len + 1);
    if (s && len > 0) memcpy(cp, s, (size_t)len);
    cp[len] = '\0';
    ctx->str_pool[id] = cp;
    ctx->str_lens[id] = len;
    return id;
}

static int32_t alloc_temp(uint32_t sz) {
    sz = (sz + 3U) & ~3U;
    if (sz == 0) sz = 4;
    g_temp_cur += (int32_t)sz;
    if (g_temp_cur > g_temp_max) g_temp_max = g_temp_cur;
    return -(g_base_locals + g_temp_cur);
}

static bool is_agg_type(const pas_type_t *t) {
    if (!t) return false;
    return t->kind == TY_SHORTSTRING || t->kind == TY_SET || t->kind == TY_RECORD ||
           t->kind == TY_ARRAY || t->kind == TY_OBJECT || t->kind == TY_TEXT ||
           t->kind == TY_FILE_TYPED || t->kind == TY_FILE_UNTYPED;
}

static bool is_sret_type(const pas_type_t *t) {
    if (!t) return false;
    return t->kind == TY_SHORTSTRING || t->kind == TY_SET ||
           t->kind == TY_RECORD || t->kind == TY_OBJECT;
}

static bool is_ret_ptr_abi(const pas_type_t *t) {
    return t && (t->kind == TY_POINTER || t->kind == TY_PCHAR || t->kind == TY_PROC);
}

static void emit_expr(pas_ctx_t *ctx, pas_node_t *n);
static void emit_addr(pas_ctx_t *ctx, pas_node_t *n);
static void emit_stmt(pas_ctx_t *ctx, pas_node_t *n);

/* Emit static link walking from current %a6 down to target scope depth */
static void emit_static_link(pas_ctx_t *ctx, int32_t target_depth) {
    int32_t cur_d = ctx->cur_proc ? ctx->cur_proc->depth : 0;
    if (target_depth <= 0) {
        emit(ctx, "    moveq #0,%%d0");
        return;
    }
    emit(ctx, "    move.l %%a6,%%a0");
    pas_sym_t *p = ctx->cur_proc;
    while (p && cur_d > target_depth) {
        if (p->needs_slink) {
            int32_t soff = 8 + (p->ret_type && is_sret_type(p->ret_type) ? 4 : 0) + (p->is_method ? 4 : 0);
            emit(ctx, "    move.l %d(%%a0),%%a0", (int)soff);
        } else {
            break;
        }
        cur_d--;
        p = p->local_scope && p->local_scope->parent ? p->local_scope->parent->owner_proc : NULL;
    }
    emit(ctx, "    move.l %%a0,%%d0");
}

static int32_t self_offset(pas_sym_t *p) {
    return 8 + (p && p->ret_type && is_sret_type(p->ret_type) ? 4 : 0);
}

static void emit_load_scalar_from_a0(pas_ctx_t *ctx, const pas_type_t *t) {
    if (!t) { emit(ctx, "    move.l (%%a0),%%d0"); return; }
    switch (t->kind) {
        case TY_BOOL: case TY_CHAR: case TY_BYTE:
            emit(ctx, "    moveq #0,%%d0");
            emit(ctx, "    move.b (%%a0),%%d0");
            break;
        case TY_SHORTINT:
            emit(ctx, "    move.b (%%a0),%%d0");
            emit(ctx, "    extb.l %%d0");
            break;
        case TY_WORD:
            emit(ctx, "    moveq #0,%%d0");
            emit(ctx, "    move.w (%%a0),%%d0");
            break;
        case TY_SMALLINT:
            emit(ctx, "    move.w (%%a0),%%d0");
            emit(ctx, "    ext.l %%d0");
            break;
        case TY_SINGLE:
            emit(ctx, "    fmove.s (%%a0),%%fp0");
            emit(ctx, "    fdmove.x %%fp0,%%fp0");
            break;
        case TY_DOUBLE:
            emit(ctx, "    fdmove.d (%%a0),%%fp0");
            break;
        default:
            emit(ctx, "    move.l (%%a0),%%d0");
            break;
    }
}

static void emit_store_scalar_to_a0(pas_ctx_t *ctx, const pas_type_t *t) {
    if (!t) { emit(ctx, "    move.l %%d0,(%%a0)"); return; }
    switch (t->kind) {
        case TY_BOOL: case TY_CHAR: case TY_BYTE: case TY_SHORTINT:
            emit(ctx, "    move.b %%d0,(%%a0)");
            break;
        case TY_WORD: case TY_SMALLINT:
            emit(ctx, "    move.w %%d0,(%%a0)");
            break;
        case TY_SINGLE:
            emit(ctx, "    fmove.s %%fp0,(%%a0)");
            break;
        case TY_DOUBLE:
            emit(ctx, "    fmove.d %%fp0,(%%a0)");
            break;
        default:
            emit(ctx, "    move.l %%d0,(%%a0)");
            break;
    }
}

static void emit_to_double(pas_ctx_t *ctx, const pas_type_t *t) {
    if (pas_type_is_real(t)) return;
    emit(ctx, "    fdmove.l %%d0,%%fp0");
}

/* Compute address of an lvalue expression into %d0 */
static void emit_addr(pas_ctx_t *ctx, pas_node_t *n) {
    if (!n) { emit(ctx, "    moveq #0,%%d0"); return; }
    switch (n->kind) {
        case ND_VAR: {
            pas_sym_t *s = n->sym;
            if (!s) { emit(ctx, "    moveq #0,%%d0"); break; }
            if (s->is_global) {
                emit(ctx, "    lea %s,%%a0", s->asm_name);
                emit(ctx, "    move.l %%a0,%%d0");
            } else if (s->kind == SYM_PARAM &&
                       (s->pkind == PK_VAR || s->pkind == PK_OUT ||
                        (s->pkind == PK_CONST && is_agg_type(s->type)) ||
                        is_agg_type(s->type))) {
                if (ctx->cur_proc && s->depth < ctx->cur_proc->depth) {
                    emit_static_link(ctx, s->depth);
                    emit(ctx, "    move.l %%d0,%%a0");
                    emit(ctx, "    move.l %d(%%a0),%%d0", (int)s->offset);
                } else {
                    emit(ctx, "    move.l %d(%%a6),%%d0", (int)s->offset);
                }
            } else {
                if (ctx->cur_proc && s->depth > 0 && s->depth < ctx->cur_proc->depth) {
                    emit_static_link(ctx, s->depth);
                    emit(ctx, "    move.l %%d0,%%a0");
                    emit(ctx, "    lea %d(%%a0),%%a0", (int)s->offset);
                    emit(ctx, "    move.l %%a0,%%d0");
                } else {
                    emit(ctx, "    lea %d(%%a6),%%a0", (int)s->offset);
                    emit(ctx, "    move.l %%a0,%%d0");
                }
            }
            break;
        }
        case ND_SELF: {
            int32_t soff = self_offset(ctx->cur_proc);
            emit(ctx, "    move.l %d(%%a6),%%d0", (int)soff);
            break;
        }
        case ND_RESULT: {
            if (!ctx->cur_proc) { emit(ctx, "    moveq #0,%%d0"); break; }
            if (is_sret_type(ctx->cur_proc->ret_type)) {
                emit(ctx, "    move.l %d(%%a6),%%d0", (int)ctx->cur_proc->result_off);
            } else {
                emit(ctx, "    lea %d(%%a6),%%a0", (int)ctx->cur_proc->result_off);
                emit(ctx, "    move.l %%a0,%%d0");
            }
            break;
        }
        case ND_DEREF:
            emit_expr(ctx, n->a);
            break;
        case ND_FIELD: {
            if (n->a->type && n->a->type->kind == TY_CLASS) {
                emit_expr(ctx, n->a);
            } else {
                emit_addr(ctx, n->a);
            }
            if (n->op != 0) emit(ctx, "    add.l #%d,%%d0", (int)n->op);
            break;
        }
        case ND_INDEX: {
            pas_type_t *at = n->a->type;
            if (at && at->kind == TY_SHORTSTRING) {
                emit_addr(ctx, n->a);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, n->b);
                emit(ctx, "    add.l (%%sp)+,%%d0");
            } else if (at && at->kind == TY_ANSISTRING) {
                emit_expr(ctx, n->a);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_astr_cstr");
                emit(ctx, "    addq.l #4,%%sp");
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, n->b);
                emit(ctx, "    subq.l #1,%%d0");
                emit(ctx, "    add.l (%%sp)+,%%d0");
            } else if (at && (at->kind == TY_PCHAR || at->kind == TY_POINTER)) {
                emit_expr(ctx, n->a);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, n->b);
                uint32_t esz = (at->base && at->base->size) ? at->base->size : 1;
                if (esz > 1) emit(ctx, "    muls.l #%u,%%d0", (unsigned)esz);
                emit(ctx, "    add.l (%%sp)+,%%d0");
            } else if (at && at->kind == TY_ARRAY) {
                emit_addr(ctx, n->a);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, n->b);
                if (at->arr_lo != 0 && !at->is_open_array) {
                    emit(ctx, "    sub.l #%d,%%d0", (int)at->arr_lo);
                }
                uint32_t esz = (at->base && at->base->size) ? at->base->size : 4;
                if (esz > 1) emit(ctx, "    muls.l #%u,%%d0", (unsigned)esz);
                emit(ctx, "    add.l (%%sp)+,%%d0");
            } else {
                emit_addr(ctx, n->a);
            }
            break;
        }
        default:
            emit_expr(ctx, n);
            break;
    }
}

/* Convert expr value into a ShortString address in %d0 */
static void emit_as_sstr_ptr(pas_ctx_t *ctx, pas_node_t *n) {
    if (n->type && n->type->kind == TY_SHORTSTRING) {
        emit_expr(ctx, n);
        return;
    }
    int32_t tmp = alloc_temp(260);
    if (n->type && n->type->kind == TY_ANSISTRING) {
        emit_expr(ctx, n);
        emit(ctx, "    pea 255");
        emit(ctx, "    pea %d(%%a6)", (int)tmp);
        emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    jsr bp7_astr_to_sstr");
        emit(ctx, "    lea 12(%%sp),%%sp");
    } else if (n->type && n->type->kind == TY_CHAR) {
        emit_expr(ctx, n);
        emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    pea 255");
        emit(ctx, "    pea %d(%%a6)", (int)tmp);
        emit(ctx, "    jsr bp7_sstr_from_char");
        emit(ctx, "    lea 12(%%sp),%%sp");
    } else if (n->type && n->type->kind == TY_PCHAR) {
        emit_expr(ctx, n);
        emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    pea 255");
        emit(ctx, "    pea %d(%%a6)", (int)tmp);
        emit(ctx, "    jsr bp7_pchar_to_sstr");
        emit(ctx, "    lea 12(%%sp),%%sp");
    } else {
        emit(ctx, "    clr.b %d(%%a6)", (int)tmp);
    }
    emit(ctx, "    lea %d(%%a6),%%a0", (int)tmp);
    emit(ctx, "    move.l %%a0,%%d0");
}

/* Convert expr value into an AnsiString handle in %d0 */
static void emit_as_astr(pas_ctx_t *ctx, pas_node_t *n) {
    if (n->type && n->type->kind == TY_ANSISTRING) {
        emit_expr(ctx, n);
        return;
    }
    if (n->type && n->type->kind == TY_SHORTSTRING) {
        emit_expr(ctx, n);
        emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    jsr bp7_astr_from_sstr");
        emit(ctx, "    addq.l #4,%%sp");
    } else if (n->type && n->type->kind == TY_CHAR) {
        emit_expr(ctx, n);
        emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    jsr bp7_astr_from_char");
        emit(ctx, "    addq.l #4,%%sp");
    } else if (n->type && n->type->kind == TY_PCHAR) {
        emit_expr(ctx, n);
        emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    jsr bp7_astr_from_cstr");
        emit(ctx, "    addq.l #4,%%sp");
    } else {
        emit(ctx, "    moveq #0,%%d0");
    }
}

/* Emit a call (procedure, function, method, constructor, inherited, external, proc-ptr) */
static void emit_call(pas_ctx_t *ctx, pas_node_t *n) {
    pas_sym_t *sym = n->sym;
    if (sym && sym->is_inline) {
        for (int32_t i = 0; i < sym->inline_len; i++) {
            emit(ctx, "    .byte 0x%02x", (unsigned)sym->inline_bytes[i]);
        }
        return;
    }

    int32_t stack_bytes = 0;
    bool has_sret = (!n->flag1 && sym && !sym->is_external && is_sret_type(sym->ret_type));
    int32_t sret_tmp = 0;
    if (has_sret) {
        sret_tmp = alloc_temp(sym->ret_type->size);
    }

    /* Evaluate & push explicit arguments right-to-left */
    pas_type_t *proc_ty = (n->flag1 && n->a && n->a->type) ? n->a->type : NULL;
    for (int32_t i = n->list_cnt - 1; i >= 0; i--) {
        pas_node_t *arg = n->list[i];
        pas_type_t *pt = NULL;
        pas_param_kind_t pk = PK_VAL;
        if (sym && i < sym->param_cnt) {
            pt = sym->params[i]->type;
            pk = sym->params[i]->pkind;
        } else if (proc_ty && i < proc_ty->param_cnt) {
            pt = proc_ty->param_types[i];
            pk = (pas_param_kind_t)proc_ty->param_kinds[i];
        }

        if (pk == PK_VAR || pk == PK_OUT ||
            (pk == PK_CONST && is_agg_type(pt) && pt->kind != TY_SHORTSTRING)) {
            if (arg->type && arg->type->kind == TY_CLASS && !is_agg_type(pt)) {
                emit_addr(ctx, arg);
            } else {
                emit_addr(ctx, arg);
            }
            emit(ctx, "    move.l %%d0,-(%%sp)");
            stack_bytes += 4;
        } else if (pt && pt->kind == TY_SHORTSTRING) {
            emit_as_sstr_ptr(ctx, arg);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            stack_bytes += 4;
        } else if (pt && pt->kind == TY_ANSISTRING) {
            emit_as_astr(ctx, arg);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            stack_bytes += 4;
        } else if (pt && pt->kind == TY_PCHAR && arg->type && arg->type->kind == TY_ANSISTRING) {
            emit_expr(ctx, arg);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_astr_cstr");
            emit(ctx, "    addq.l #4,%%sp");
            emit(ctx, "    move.l %%d0,-(%%sp)");
            stack_bytes += 4;
        } else if (pt && pt->kind == TY_DOUBLE) {
            emit_expr(ctx, arg);
            emit_to_double(ctx, arg->type);
            emit(ctx, "    fmove.d %%fp0,-(%%sp)");
            stack_bytes += 8;
        } else if (pt && is_agg_type(pt)) {
            emit_expr(ctx, arg);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            stack_bytes += 4;
        } else if (arg->type && arg->type->kind == TY_DOUBLE && (!pt || !pas_type_is_real(pt))) {
            emit_expr(ctx, arg);
            emit(ctx, "    fmove.d %%fp0,-(%%sp)");
            stack_bytes += 8;
        } else {
            emit_expr(ctx, arg);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            stack_bytes += 4;
        }
    }

    /* Hidden static link for nested proc */
    if (!n->flag1 && sym && sym->needs_slink) {
        emit_static_link(ctx, sym->depth - 1);
        emit(ctx, "    move.l %%d0,-(%%sp)");
        stack_bytes += 4;
    }

    /* Hidden Self for methods */
    if (!n->flag1 && sym && sym->is_method && n->a) {
        if (n->a->type && n->a->type->kind == TY_CLASS) {
            emit_expr(ctx, n->a);
        } else if (n->a->type && n->a->type->kind == TY_POINTER) {
            emit_expr(ctx, n->a);
        } else {
            emit_addr(ctx, n->a);
        }
        /* For BP7 object constructor call (NOT inherited), initialize VMT pointer at (%a0) */
        if (n->kind != ND_INHERITED_CALL && sym->is_ctor && sym->owner_type &&
            sym->owner_type->has_vmt && sym->owner_type->kind == TY_OBJECT) {
            emit(ctx, "    move.l %%d0,%%a0");
            emit(ctx, "    move.l #%s,(%%a0)", sym->owner_type->c_label);
        }
        emit(ctx, "    move.l %%d0,-(%%sp)");
        stack_bytes += 4;
    }

    /* Hidden sret buffer */
    if (has_sret) {
        emit(ctx, "    pea %d(%%a6)", (int)sret_tmp);
        stack_bytes += 4;
    }

    /* Dispatch */
    if (n->flag1) {
        emit_expr(ctx, n->a);
        emit(ctx, "    move.l %%d0,%%a0");
        emit(ctx, "    jsr (%%a0)");
    } else if (n->kind == ND_INHERITED_CALL || !sym->is_virtual || sym->is_external || !n->method || n->method->vmt_slot < 0) {
        emit(ctx, "    jsr %s", sym->asm_name);
    } else {
        /* Virtual dispatch via VMT at (%a0) */
        int32_t self_sp_off = has_sret ? 4 : 0;
        int32_t vmt_byte_off = 12 + n->method->vmt_slot * 4;
        emit(ctx, "    move.l %d(%%sp),%%a0", (int)self_sp_off);
        emit(ctx, "    move.l (%%a0),%%a1");
        emit(ctx, "    move.l %d(%%a1),%%a1", (int)vmt_byte_off);
        emit(ctx, "    jsr (%%a1)");
    }

    if (stack_bytes > 0) {
        if (stack_bytes <= 8) emit(ctx, "    addq.l #%d,%%sp", (int)stack_bytes);
        else emit(ctx, "    lea %d(%%sp),%%sp", (int)stack_bytes);
    }
    if (sym && sym->is_external && is_ret_ptr_abi(sym->ret_type)) {
        emit(ctx, "    move.l %%a0,%%d0");
    }
    if (has_sret) {
        emit(ctx, "    lea %d(%%a6),%%a0", (int)sret_tmp);
        emit(ctx, "    move.l %%a0,%%d0");
    }
}

static void emit_intrinsic(pas_ctx_t *ctx, pas_node_t *n) {
    int id = n->op;
    switch (id) {
        case INTR_ORD:
            emit_expr(ctx, n->list[0]);
            break;
        case INTR_CHR:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    and.l #0xFF,%%d0");
            break;
        case INTR_PRED:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    subq.l #1,%%d0");
            break;
        case INTR_SUCC:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    addq.l #1,%%d0");
            break;
        case INTR_ODD:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    and.l #1,%%d0");
            break;
        case INTR_LO:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    and.l #0xFF,%%d0");
            break;
        case INTR_HI:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    lsr.l #8,%%d0");
            emit(ctx, "    and.l #0xFF,%%d0");
            break;
        case INTR_SWAP:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    swap %%d0");
            break;
        case INTR_ASSIGNED:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    tst.l %%d0");
            emit(ctx, "    sne %%d0");
            emit(ctx, "    and.l #1,%%d0");
            break;
        case INTR_ADDR:
            emit_addr(ctx, n->list[0]);
            break;
        case INTR_PTR:
            emit_expr(ctx, n->list[n->list_cnt - 1]);
            break;
        case INTR_ABS:
            if (n->list_cnt > 0 && pas_type_is_real(n->list[0]->type)) {
                emit_expr(ctx, n->list[0]);
                emit(ctx, "    fabs.x %%fp0,%%fp0");
            } else {
                int l = new_lbl(ctx);
                emit_expr(ctx, n->list[0]);
                emit(ctx, "    tst.l %%d0");
                emit(ctx, "    bge.s .L%d", l);
                emit(ctx, "    neg.l %%d0");
                emit(ctx, ".L%d:", l);
            }
            break;
        case INTR_SQR:
            if (n->list_cnt > 0 && pas_type_is_real(n->list[0]->type)) {
                emit_expr(ctx, n->list[0]);
                emit(ctx, "    fdmul.x %%fp0,%%fp0");
            } else {
                emit_expr(ctx, n->list[0]);
                emit(ctx, "    muls.l %%d0,%%d0");
            }
            break;
        case INTR_SQRT: case INTR_SIN: case INTR_COS: case INTR_EXP: case INTR_LN: case INTR_ARCTAN: {
            const char *fn = (id == INTR_SQRT) ? "bp7_sqrt" : (id == INTR_SIN) ? "bp7_sin" :
                             (id == INTR_COS) ? "bp7_cos" : (id == INTR_EXP) ? "bp7_exp" :
                             (id == INTR_LN) ? "bp7_ln" : "bp7_arctan";
            emit_expr(ctx, n->list[0]);
            emit_to_double(ctx, n->list[0]->type);
            emit(ctx, "    fmove.d %%fp0,-(%%sp)");
            emit(ctx, "    jsr %s", fn);
            emit(ctx, "    addq.l #8,%%sp");
            break;
        }
        case INTR_ROUND: case INTR_TRUNC:
            emit_expr(ctx, n->list[0]);
            emit_to_double(ctx, n->list[0]->type);
            emit(ctx, "    fmove.d %%fp0,-(%%sp)");
            emit(ctx, "    jsr %s", (id == INTR_ROUND) ? "bp7_round" : "bp7_trunc");
            emit(ctx, "    addq.l #8,%%sp");
            break;
        case INTR_RANDOM:
            if (n->list_cnt == 0) {
                emit(ctx, "    jsr bp7_random_real");
            } else {
                emit_expr(ctx, n->list[0]);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_random_int");
                emit(ctx, "    addq.l #4,%%sp");
            }
            break;
        case INTR_RANDOMIZE: emit(ctx, "    jsr bp7_randomize"); break;
        case INTR_INC:
        case INTR_DEC: {
            int32_t delta = 1;
            if (n->list_cnt >= 2) {
                emit_expr(ctx, n->list[1]);
                emit(ctx, "    move.l %%d0,-(%%sp)");
            } else {
                emit(ctx, "    move.l #%d,-(%%sp)", delta);
            }
            emit_addr(ctx, n->list[0]);
            emit(ctx, "    move.l %%d0,%%a0");
            emit(ctx, "    move.l (%%sp)+,%%d1");
            if (n->list[0]->type && n->list[0]->type->size == 1) {
                emit(ctx, "    %s.b %%d1,(%%a0)", (id == INTR_INC) ? "add" : "sub");
            } else if (n->list[0]->type && n->list[0]->type->size == 2) {
                emit(ctx, "    %s.w %%d1,(%%a0)", (id == INTR_INC) ? "add" : "sub");
            } else {
                emit(ctx, "    %s.l %%d1,(%%a0)", (id == INTR_INC) ? "add" : "sub");
            }
            break;
        }
        case INTR_LENGTH: {
            pas_node_t *a0 = n->list[0];
            if (a0->type && a0->type->kind == TY_ANSISTRING) {
                emit_expr(ctx, a0);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_astr_len");
                emit(ctx, "    addq.l #4,%%sp");
            } else if (a0->type && a0->type->kind == TY_SHORTSTRING) {
                emit_expr(ctx, a0);
                emit(ctx, "    move.l %%d0,%%a0");
                emit(ctx, "    moveq #0,%%d0");
                emit(ctx, "    move.b (%%a0),%%d0");
            } else if (a0->type && a0->type->kind == TY_ARRAY) {
                emit(ctx, "    move.l #%d,%%d0", (int)(a0->type->arr_hi - a0->type->arr_lo + 1));
            } else {
                emit_expr(ctx, a0);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_pchar_len");
                emit(ctx, "    addq.l #4,%%sp");
            }
            break;
        }
        case INTR_SETLENGTH: {
            pas_node_t *s = n->list[0];
            pas_node_t *nl = n->list[1];
            if (s->type && s->type->kind == TY_ANSISTRING) {
                emit_expr(ctx, nl);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, s);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_astr_setlength");
                emit(ctx, "    addq.l #8,%%sp");
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_addr(ctx, s);
                emit(ctx, "    move.l %%d0,%%a0");
                emit(ctx, "    move.l (%%sp)+,(%%a0)");
            } else if (s->type && s->type->kind == TY_SHORTSTRING) {
                emit_expr(ctx, nl);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_addr(ctx, s);
                emit(ctx, "    move.l %%d0,%%a0");
                emit(ctx, "    move.l (%%sp)+,%%d0");
                emit(ctx, "    move.b %%d0,(%%a0)");
            }
            break;
        }
        case INTR_COPY: {
            pas_node_t *s = n->list[0];
            if (s->type && s->type->kind == TY_ANSISTRING) {
                emit_expr(ctx, n->list[2]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, s); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_astr_sub");
                emit(ctx, "    lea 12(%%sp),%%sp");
            } else {
                int32_t tmp = alloc_temp(260);
                emit_expr(ctx, n->list[2]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_as_sstr_ptr(ctx, s); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    pea 255");
                emit(ctx, "    pea %d(%%a6)", (int)tmp);
                emit(ctx, "    jsr bp7_sstr_sub");
                emit(ctx, "    lea 20(%%sp),%%sp");
                emit(ctx, "    lea %d(%%a6),%%a0", (int)tmp);
                emit(ctx, "    move.l %%a0,%%d0");
            }
            break;
        }
        case INTR_POS: {
            if (n->list[1]->type && n->list[1]->type->kind == TY_ANSISTRING) {
                emit_as_astr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_as_astr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_astr_pos");
                emit(ctx, "    addq.l #8,%%sp");
            } else {
                emit_as_sstr_ptr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_as_sstr_ptr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_sstr_pos");
                emit(ctx, "    addq.l #8,%%sp");
            }
            break;
        }
        case INTR_DELETE: {
            emit_expr(ctx, n->list[2]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_expr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_sstr_delete");
            emit(ctx, "    lea 12(%%sp),%%sp");
            break;
        }
        case INTR_INSERT: {
            uint32_t mx = (n->list[1]->type && n->list[1]->type->str_max) ? n->list[1]->type->str_max : 255;
            emit_expr(ctx, n->list[2]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    move.l #%u,-(%%sp)", (unsigned)mx);
            emit_addr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_as_sstr_ptr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_sstr_insert");
            emit(ctx, "    lea 16(%%sp),%%sp");
            break;
        }
        case INTR_STR: {
            pas_node_t *v = n->list[0];
            pas_node_t *dst = n->list[1];
            uint32_t mx = (dst->type && dst->type->str_max) ? dst->type->str_max : 255;
            emit(ctx, "    move.l #%u,-(%%sp)", (unsigned)mx);
            emit_addr(ctx, dst); emit(ctx, "    move.l %%d0,-(%%sp)");
            if (pas_type_is_real(v->type)) {
                emit(ctx, "    move.l #4,-(%%sp)");
                emit(ctx, "    move.l #0,-(%%sp)");
                emit_expr(ctx, v);
                emit(ctx, "    fmove.d %%fp0,-(%%sp)");
                emit(ctx, "    jsr bp7_str_real");
                emit(ctx, "    lea 24(%%sp),%%sp");
            } else {
                emit(ctx, "    move.l #0,-(%%sp)");
                emit_expr(ctx, v);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_str_int");
                emit(ctx, "    lea 16(%%sp),%%sp");
            }
            break;
        }
        case INTR_VAL: {
            emit_addr(ctx, n->list[2]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_as_sstr_ptr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr %s", pas_type_is_real(n->list[1]->type) ? "bp7_val_real" : "bp7_val_int");
            emit(ctx, "    lea 12(%%sp),%%sp");
            break;
        }
        case INTR_UPCASE:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_upcase");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_UPPERCASE:
        case INTR_LOWERCASE:
        case INTR_TRIM: {
            bool is_a = (n->type && n->type->kind == TY_ANSISTRING);
            if (is_a) {
                emit_as_astr(ctx, n->list[0]);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr %s", id == INTR_UPPERCASE ? "bp7_astr_upper" : id == INTR_LOWERCASE ? "bp7_astr_lower" : "bp7_astr_trim");
                emit(ctx, "    addq.l #4,%%sp");
            } else {
                int32_t tmp = alloc_temp(260);
                emit_as_sstr_ptr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    pea 255");
                emit(ctx, "    pea %d(%%a6)", (int)tmp);
                emit(ctx, "    jsr %s", id == INTR_UPPERCASE ? "bp7_sstr_upper" : id == INTR_LOWERCASE ? "bp7_sstr_lower" : "bp7_sstr_trim");
                emit(ctx, "    lea 12(%%sp),%%sp");
                emit(ctx, "    lea %d(%%a6),%%a0", (int)tmp);
                emit(ctx, "    move.l %%a0,%%d0");
            }
            break;
        }
        case INTR_INTTOSTR:
            emit_expr(ctx, n->list[0]);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_astr_from_int");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_FLOATTOSTR:
            emit_expr(ctx, n->list[0]);
            emit_to_double(ctx, n->list[0]->type);
            emit(ctx, "    fmove.d %%fp0,-(%%sp)");
            emit(ctx, "    jsr bp7_astr_from_real");
            emit(ctx, "    addq.l #8,%%sp");
            break;
        case INTR_STRTOINT: {
            int32_t tv = alloc_temp(4), tc = alloc_temp(4);
            emit(ctx, "    pea %d(%%a6)", (int)tc);
            emit(ctx, "    pea %d(%%a6)", (int)tv);
            emit_as_sstr_ptr(ctx, n->list[0]);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_val_int");
            emit(ctx, "    lea 12(%%sp),%%sp");
            emit(ctx, "    move.l %d(%%a6),%%d0", (int)tv);
            break;
        }
        case INTR_INCLUDE:
        case INTR_EXCLUDE:
            emit_expr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr %s", id == INTR_INCLUDE ? "bp7_set_incl" : "bp7_set_excl");
            emit(ctx, "    addq.l #8,%%sp");
            break;
        case INTR_FILLCHAR:
            emit_expr(ctx, n->list[2]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_expr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_fillchar");
            emit(ctx, "    lea 12(%%sp),%%sp");
            break;
        case INTR_MOVE:
            emit_expr(ctx, n->list[2]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_memcpy");
            emit(ctx, "    lea 12(%%sp),%%sp");
            break;
        case INTR_GETMEM:
            emit_expr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_alloc_zero");
            emit(ctx, "    addq.l #4,%%sp");
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]);
            emit(ctx, "    move.l %%d0,%%a0");
            emit(ctx, "    move.l (%%sp)+,(%%a0)");
            break;
        case INTR_FREEMEM:
            emit_expr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_free");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_HALT:
            if (n->list_cnt > 0) emit_expr(ctx, n->list[0]);
            else emit(ctx, "    moveq #0,%%d0");
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_halt");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_PARAMCOUNT:
            emit(ctx, "    jsr bp7_param_count");
            break;
        case INTR_PARAMSTR: {
            int32_t tmp = alloc_temp(260);
            emit(ctx, "    pea 255");
            emit(ctx, "    pea %d(%%a6)", (int)tmp);
            emit_expr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_param_str");
            emit(ctx, "    lea 12(%%sp),%%sp");
            emit(ctx, "    lea %d(%%a6),%%a0", (int)tmp);
            emit(ctx, "    move.l %%a0,%%d0");
            break;
        }
        case INTR_ASSIGN:
            emit_as_sstr_ptr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_assign");
            emit(ctx, "    addq.l #8,%%sp");
            break;
        case INTR_RESET:
        case INTR_REWRITE: {
            if (n->list_cnt >= 2) emit_expr(ctx, n->list[1]);
            else emit(ctx, "    move.l #%u,%%d0",
                      (unsigned)(n->list[0]->type && n->list[0]->type->base ? n->list[0]->type->base->size : 1));
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr %s", id == INTR_RESET ? "bp7_reset" : "bp7_rewrite");
            emit(ctx, "    addq.l #8,%%sp");
            break;
        }
        case INTR_APPEND:
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_append");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_CLOSE:
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_close");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_EOF:
            if (n->list_cnt > 0) emit_addr(ctx, n->list[0]); else emit(ctx, "    moveq #0,%%d0");
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_eof");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_EOLN:
            if (n->list_cnt > 0) emit_addr(ctx, n->list[0]); else emit(ctx, "    moveq #0,%%d0");
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_eoln");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_IORESULT:
            emit(ctx, "    jsr bp7_ioresult");
            break;
        case INTR_BLOCKREAD:
        case INTR_BLOCKWRITE:
            if (n->list_cnt >= 4) emit_addr(ctx, n->list[3]); else emit(ctx, "    moveq #0,%%d0");
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_expr(ctx, n->list[2]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr %s", id == INTR_BLOCKREAD ? "bp7_blockread" : "bp7_blockwrite");
            emit(ctx, "    lea 16(%%sp),%%sp");
            break;
        case INTR_FILESIZE:
        case INTR_FILEPOS:
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr %s", id == INTR_FILESIZE ? "bp7_filesize" : "bp7_filepos");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_SEEK:
            emit_expr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_seek");
            emit(ctx, "    addq.l #8,%%sp");
            break;
        case INTR_ERASE:
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_erase");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_RENAME:
            emit_as_sstr_ptr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_addr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_rename");
            emit(ctx, "    addq.l #8,%%sp");
            break;
        case INTR_MKDIR: case INTR_RMDIR: case INTR_CHDIR:
            emit_as_sstr_ptr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr %s", id == INTR_MKDIR ? "bp7_mkdir" : id == INTR_RMDIR ? "bp7_rmdir" : "bp7_chdir");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_GETDIR:
            emit(ctx, "    pea 255");
            emit_addr(ctx, n->list[1]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_expr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_getdir");
            emit(ctx, "    lea 12(%%sp),%%sp");
            break;
        case INTR_FILEEXISTS:
        case INTR_DIREXISTS:
            emit_as_sstr_ptr(ctx, n->list[0]); emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr %s", id == INTR_FILEEXISTS ? "bp7_file_exists" : "bp7_dir_exists");
            emit(ctx, "    addq.l #4,%%sp");
            break;
        case INTR_TYPEOF: {
            int32_t tmp = alloc_temp(68);
            pas_node_t *obj = n->a ? n->a : n->list[0];
            emit(ctx, "    pea 63");
            emit(ctx, "    pea %d(%%a6)", (int)tmp);
            if (obj->type && obj->type->kind == TY_CLASS) emit_expr(ctx, obj);
            else emit_addr(ctx, obj);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr bp7_class_name");
            emit(ctx, "    lea 12(%%sp),%%sp");
            emit(ctx, "    lea %d(%%a6),%%a0", (int)tmp);
            emit(ctx, "    move.l %%a0,%%d0");
            break;
        }
        default:
            emit(ctx, "    moveq #0,%%d0");
            break;
    }
}

static void emit_new(pas_ctx_t *ctx, pas_node_t *n) {
    pas_type_t *cls = NULL;
    if (n->flag2) {
        /* FPC Class.Create(...) */
        cls = n->type;
        emit(ctx, "    move.l #%u,-(%%sp)", (unsigned)(cls->instance_size ? cls->instance_size : 4));
        emit(ctx, "    jsr bp7_alloc_zero");
        emit(ctx, "    addq.l #4,%%sp");
        emit(ctx, "    move.l %%d0,%%a0");
        emit(ctx, "    move.l #%s,(%%a0)", cls->c_label);
        if (n->sym) {
            emit(ctx, "    move.l %%d0,-(%%sp)"); /* save obj */
            int32_t sb = 0;
            for (int32_t i = n->list_cnt - 1; i >= 0; i--) {
                pas_node_t *arg = n->list[i];
                pas_type_t *pt = (i < n->sym->param_cnt) ? n->sym->params[i]->type : NULL;
                if (pt && pt->kind == TY_SHORTSTRING) { emit_as_sstr_ptr(ctx, arg); emit(ctx, "    move.l %%d0,-(%%sp)"); sb += 4; }
                else if (pt && pt->kind == TY_ANSISTRING) { emit_as_astr(ctx, arg); emit(ctx, "    move.l %%d0,-(%%sp)"); sb += 4; }
                else if (pt && pt->kind == TY_DOUBLE) { emit_expr(ctx, arg); emit_to_double(ctx, arg->type); emit(ctx, "    fmove.d %%fp0,-(%%sp)"); sb += 8; }
                else { emit_expr(ctx, arg); emit(ctx, "    move.l %%d0,-(%%sp)"); sb += 4; }
            }
            emit(ctx, "    move.l %d(%%sp),%%d0", (int)sb); /* reload obj as Self */
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit(ctx, "    jsr %s", n->sym->asm_name);
            emit(ctx, "    lea %d(%%sp),%%sp", (int)(sb + 4));
            emit(ctx, "    move.l (%%sp)+,%%d0"); /* return obj */
        }
        return;
    }

    /* BP7 New(p[, Init(...)]) or expression New(PType, Init(...)) */
    pas_type_t *ptr_ty = n->flag1 ? n->type : (n->a ? n->a->type : NULL);
    pas_type_t *base = (ptr_ty && ptr_ty->base) ? ptr_ty->base : NULL;
    uint32_t sz = base ? (base->kind == TY_CLASS ? base->instance_size : base->size) : 4;
    if (sz == 0) sz = 4;

    emit(ctx, "    move.l #%u,-(%%sp)", (unsigned)sz);
    emit(ctx, "    jsr bp7_alloc_zero");
    emit(ctx, "    addq.l #4,%%sp");
    if (base && base->has_vmt) {
        emit(ctx, "    move.l %%d0,%%a0");
        emit(ctx, "    move.l #%s,(%%a0)", base->c_label);
    }
    emit(ctx, "    move.l %%d0,-(%%sp)"); /* save obj */
    if (n->sym) {
        int32_t sb = 0;
        for (int32_t i = n->list_cnt - 1; i >= 0; i--) {
            pas_node_t *arg = n->list[i];
            pas_type_t *pt = (i < n->sym->param_cnt) ? n->sym->params[i]->type : NULL;
            if (pt && pt->kind == TY_SHORTSTRING) { emit_as_sstr_ptr(ctx, arg); emit(ctx, "    move.l %%d0,-(%%sp)"); sb += 4; }
            else if (pt && pt->kind == TY_ANSISTRING) { emit_as_astr(ctx, arg); emit(ctx, "    move.l %%d0,-(%%sp)"); sb += 4; }
            else if (pt && pt->kind == TY_DOUBLE) { emit_expr(ctx, arg); emit_to_double(ctx, arg->type); emit(ctx, "    fmove.d %%fp0,-(%%sp)"); sb += 8; }
            else { emit_expr(ctx, arg); emit(ctx, "    move.l %%d0,-(%%sp)"); sb += 4; }
        }
        emit(ctx, "    move.l %d(%%sp),%%d0", (int)sb);
        emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    jsr %s", n->sym->asm_name);
        emit(ctx, "    lea %d(%%sp),%%sp", (int)(sb + 4));
    }
    if (n->flag1) {
        emit(ctx, "    move.l (%%sp)+,%%d0");
    } else {
        emit_addr(ctx, n->a);
        emit(ctx, "    move.l %%d0,%%a0");
        emit(ctx, "    move.l (%%sp)+,(%%a0)");
    }
}

static void emit_dispose(pas_ctx_t *ctx, pas_node_t *n) {
    int l_skip = new_lbl(ctx);
    emit_expr(ctx, n->a);
    emit(ctx, "    tst.l %%d0");
    emit(ctx, "    beq .L%d", l_skip);
    emit(ctx, "    move.l %%d0,-(%%sp)"); /* save obj */
    if (n->method && n->method->sym) {
        /* Call destructor (virtual if slot >= 0) */
        emit(ctx, "    move.l %%d0,-(%%sp)");
        if (n->method->is_virtual && n->method->vmt_slot >= 0) {
            emit(ctx, "    move.l %%d0,%%a0");
            emit(ctx, "    move.l (%%a0),%%a1");
            emit(ctx, "    move.l %d(%%a1),%%a1", (int)(12 + n->method->vmt_slot * 4));
            emit(ctx, "    jsr (%%a1)");
        } else {
            emit(ctx, "    jsr %s", n->method->sym->asm_name);
        }
        emit(ctx, "    addq.l #4,%%sp");
    }
    emit(ctx, "    jsr bp7_free");
    emit(ctx, "    addq.l #4,%%sp");
    emit(ctx, ".L%d:", l_skip);
}

static void emit_expr(pas_ctx_t *ctx, pas_node_t *n) {
    if (!n) { emit(ctx, "    moveq #0,%%d0"); return; }
    switch (n->kind) {
        case ND_INT: case ND_CHAR: case ND_BOOL:
            emit(ctx, "    move.l #%d,%%d0", (int)(int32_t)n->ival);
            break;
        case ND_NIL:
            emit(ctx, "    moveq #0,%%d0");
            break;
        case ND_REAL: {
            union { double d; uint32_t u[2]; } cv;
            cv.d = n->fval;
            /* Use literal pool word pair via label for exact IEEE-754 big-endian encoding */
            int l = new_lbl(ctx);
            int l2 = new_lbl(ctx);
            emit(ctx, "    bra.s .L%d", l2);
            emit(ctx, "    .align 2");
            emit(ctx, ".L%d:", l);
            emit(ctx, "    .double %.17g", cv.d);
            emit(ctx, ".L%d:", l2);
            emit(ctx, "    fdmove.d .L%d(%%pc),%%fp0", l);
            break;
        }
        case ND_STR: {
            int32_t sid = add_str_lit(ctx, n->sval, n->slen);
            if (n->type && n->type->kind == TY_ANSISTRING) {
                emit(ctx, "    pea _bp7_cstr_%d", (int)sid);
                emit(ctx, "    jsr bp7_astr_from_cstr");
                emit(ctx, "    addq.l #4,%%sp");
            } else {
                emit(ctx, "    lea _bp7_sstr_%d,%%a0", (int)sid);
                emit(ctx, "    move.l %%a0,%%d0");
            }
            break;
        }
        case ND_VAR: case ND_FIELD: case ND_INDEX: case ND_DEREF: case ND_RESULT:
            if (is_agg_type(n->type)) {
                emit_addr(ctx, n);
            } else {
                emit_addr(ctx, n);
                emit(ctx, "    move.l %%d0,%%a0");
                emit_load_scalar_from_a0(ctx, n->type);
            }
            break;
        case ND_SELF: {
            int32_t soff = self_offset(ctx->cur_proc);
            emit(ctx, "    move.l %d(%%a6),%%d0", (int)soff);
            break;
        }
        case ND_ADDR:
            emit_addr(ctx, n->a);
            break;
        case ND_CALL:
        case ND_INHERITED_CALL:
            emit_call(ctx, n);
            break;
        case ND_INTRINSIC:
            emit_intrinsic(ctx, n);
            break;
        case ND_NEW:
            emit_new(ctx, n);
            break;
        case ND_PROP_GET: {
            pas_prop_t *pr = n->prop;
            if (!pr) { emit(ctx, "    moveq #0,%%d0"); break; }
            if (pr->is_field_get) {
                emit_expr(ctx, n->a);
                if (pr->get_off) emit(ctx, "    add.l #%u,%%d0", (unsigned)pr->get_off);
                if (!is_agg_type(pr->type)) {
                    emit(ctx, "    move.l %%d0,%%a0");
                    emit_load_scalar_from_a0(ctx, pr->type);
                }
            } else if (pr->get_sym) {
                pas_node_t tmp = *n;
                tmp.kind = ND_CALL; tmp.sym = pr->get_sym; tmp.list = NULL; tmp.list_cnt = 0;
                emit_call(ctx, &tmp);
            }
            break;
        }
        case ND_IS:
            if (n->sym && n->sym->type && n->sym->type->has_vmt) {
                emit(ctx, "    move.l #%s,-(%%sp)", n->sym->type->c_label);
                emit_expr(ctx, n->a);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_is_instance");
                emit(ctx, "    addq.l #8,%%sp");
            } else {
                emit(ctx, "    moveq #0,%%d0");
            }
            break;
        case ND_AS:
            if (n->type && n->type->has_vmt) {
                emit(ctx, "    move.l #%s,-(%%sp)", n->type->c_label);
                emit_expr(ctx, n->a);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_as_instance");
                emit(ctx, "    addq.l #8,%%sp");
            } else {
                emit_expr(ctx, n->a);
            }
            break;
        case ND_CAST:
            if (n->type && n->type->kind == TY_PCHAR && n->a->type && n->a->type->kind == TY_ANSISTRING) {
                emit_expr(ctx, n->a);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_astr_cstr");
                emit(ctx, "    addq.l #4,%%sp");
            } else if (n->type && n->type->kind == TY_SHORTSTRING) {
                emit_as_sstr_ptr(ctx, n->a);
            } else if (n->type && n->type->kind == TY_ANSISTRING) {
                emit_as_astr(ctx, n->a);
            } else if (pas_type_is_real(n->type) && !pas_type_is_real(n->a->type)) {
                emit_expr(ctx, n->a);
                emit(ctx, "    fdmove.l %%d0,%%fp0");
            } else if (!pas_type_is_real(n->type) && pas_type_is_real(n->a->type)) {
                emit_expr(ctx, n->a);
                emit(ctx, "    fintrz.x %%fp0,%%fp0");
                emit(ctx, "    fmove.l %%fp0,%%d0");
            } else {
                emit_expr(ctx, n->a);
            }
            break;
        case ND_SET_LIT: {
            int32_t tmp = alloc_temp(32);
            emit(ctx, "    pea %d(%%a6)", (int)tmp);
            emit(ctx, "    jsr bp7_set_zero");
            emit(ctx, "    addq.l #4,%%sp");
            for (int32_t i = 0; i < n->selem_cnt; i++) {
                if (n->selems[i].hi) {
                    emit_expr(ctx, n->selems[i].hi); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_expr(ctx, n->selems[i].lo); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit(ctx, "    pea %d(%%a6)", (int)tmp);
                    emit(ctx, "    jsr bp7_set_range");
                    emit(ctx, "    lea 12(%%sp),%%sp");
                } else {
                    emit_expr(ctx, n->selems[i].lo); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit(ctx, "    pea %d(%%a6)", (int)tmp);
                    emit(ctx, "    jsr bp7_set_add");
                    emit(ctx, "    addq.l #8,%%sp");
                }
            }
            emit(ctx, "    lea %d(%%a6),%%a0", (int)tmp);
            emit(ctx, "    move.l %%a0,%%d0");
            break;
        }
        case ND_UNOP:
            emit_expr(ctx, n->a);
            if (n->op == TOK_MINUS) {
                if (pas_type_is_real(n->a->type)) emit(ctx, "    fneg.x %%fp0,%%fp0");
                else emit(ctx, "    neg.l %%d0");
            } else if (n->op == TOK_NOT) {
                if (n->type == ctx->ty_bool) {
                    emit(ctx, "    tst.l %%d0");
                    emit(ctx, "    seq %%d0");
                    emit(ctx, "    and.l #1,%%d0");
                } else {
                    emit(ctx, "    not.l %%d0");
                }
            }
            break;
        case ND_BINOP: {
            pas_tok_kind_t op = (pas_tok_kind_t)n->op;
            pas_type_t *lt = n->a->type, *rt = n->b->type;

            /* String concatenation & comparison */
            if (op == TOK_PLUS && (pas_type_is_str(lt) || pas_type_is_str(rt))) {
                if ((lt && lt->kind == TY_ANSISTRING) || (rt && rt->kind == TY_ANSISTRING)) {
                    emit_as_astr(ctx, n->a); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_as_astr(ctx, n->b); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit(ctx, "    move.l (%%sp)+,%%d1");
                    emit(ctx, "    move.l (%%sp)+,%%d0");
                    emit(ctx, "    move.l %%d1,-(%%sp)");
                    emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit(ctx, "    jsr bp7_astr_concat");
                    emit(ctx, "    addq.l #8,%%sp");
                } else {
                    int32_t tmp = alloc_temp(260);
                    emit_as_sstr_ptr(ctx, n->b); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_as_sstr_ptr(ctx, n->a); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit(ctx, "    pea 255");
                    emit(ctx, "    pea %d(%%a6)", (int)tmp);
                    emit(ctx, "    jsr bp7_sstr_concat");
                    emit(ctx, "    lea 16(%%sp),%%sp");
                    emit(ctx, "    lea %d(%%a6),%%a0", (int)tmp);
                    emit(ctx, "    move.l %%a0,%%d0");
                }
                break;
            }
            if ((op == TOK_EQ || op == TOK_NE || op == TOK_LT || op == TOK_LE || op == TOK_GT || op == TOK_GE) &&
                (pas_type_is_str(lt) || pas_type_is_str(rt))) {
                if ((lt && lt->kind == TY_ANSISTRING) || (rt && rt->kind == TY_ANSISTRING)) {
                    emit_as_astr(ctx, n->b); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_as_astr(ctx, n->a); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit(ctx, "    jsr bp7_astr_cmp");
                    emit(ctx, "    addq.l #8,%%sp");
                } else {
                    emit_as_sstr_ptr(ctx, n->b); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_as_sstr_ptr(ctx, n->a); emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit(ctx, "    jsr bp7_sstr_cmp");
                    emit(ctx, "    addq.l #8,%%sp");
                }
                emit(ctx, "    tst.l %%d0");
                const char *cc = (op == TOK_EQ) ? "seq" : (op == TOK_NE) ? "sne" :
                                 (op == TOK_LT) ? "slt" : (op == TOK_LE) ? "sle" :
                                 (op == TOK_GT) ? "sgt" : "sge";
                emit(ctx, "    %s %%d0", cc);
                emit(ctx, "    and.l #1,%%d0");
                break;
            }

            /* Set operations */
            if (op == TOK_IN) {
                emit_expr(ctx, n->b); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, n->a); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_set_in");
                emit(ctx, "    addq.l #8,%%sp");
                break;
            }
            if (lt && lt->kind == TY_SET) {
                int32_t tmp = alloc_temp(32);
                emit_expr(ctx, n->b); emit(ctx, "    move.l %%d0,-(%%sp)");
                emit_expr(ctx, n->a); emit(ctx, "    move.l %%d0,-(%%sp)");
                if (op == TOK_EQ || op == TOK_NE || op == TOK_LE) {
                    emit(ctx, "    jsr %s", op == TOK_LE ? "bp7_set_le" : "bp7_set_eq");
                    emit(ctx, "    addq.l #8,%%sp");
                    if (op == TOK_NE) emit(ctx, "    eor.l #1,%%d0");
                } else {
                    emit(ctx, "    pea %d(%%a6)", (int)tmp);
                    emit(ctx, "    jsr %s", op == TOK_PLUS ? "bp7_set_union" : op == TOK_MINUS ? "bp7_set_diff" : "bp7_set_inter");
                    emit(ctx, "    lea 12(%%sp),%%sp");
                    emit(ctx, "    lea %d(%%a6),%%a0", (int)tmp);
                    emit(ctx, "    move.l %%a0,%%d0");
                }
                break;
            }

            /* Floating-point binary ops */
            if (pas_type_is_real(lt) || pas_type_is_real(rt) || op == TOK_SLASH) {
                emit_expr(ctx, n->a); emit_to_double(ctx, lt);
                emit(ctx, "    fmove.d %%fp0,-(%%sp)");
                emit_expr(ctx, n->b); emit_to_double(ctx, rt);
                emit(ctx, "    fdmove.d (%%sp)+,%%fp1");
                if (op == TOK_PLUS) emit(ctx, "    fdadd.x %%fp0,%%fp1\n    fdmove.x %%fp1,%%fp0");
                else if (op == TOK_MINUS) emit(ctx, "    fdsub.x %%fp0,%%fp1\n    fdmove.x %%fp1,%%fp0");
                else if (op == TOK_STAR) emit(ctx, "    fdmul.x %%fp0,%%fp1\n    fdmove.x %%fp1,%%fp0");
                else if (op == TOK_SLASH) emit(ctx, "    fddiv.x %%fp0,%%fp1\n    fdmove.x %%fp1,%%fp0");
                else {
                    int lt1 = new_lbl(ctx), ld = new_lbl(ctx);
                    const char *fcc = (op == TOK_EQ) ? "fjeq" : (op == TOK_NE) ? "fjne" :
                                      (op == TOK_LT) ? "fjlt" : (op == TOK_LE) ? "fjle" :
                                      (op == TOK_GT) ? "fjgt" : "fjge";
                    emit(ctx, "    fcmp.x %%fp0,%%fp1");
                    emit(ctx, "    %s .L%d", fcc, lt1);
                    emit(ctx, "    moveq #0,%%d0");
                    emit(ctx, "    bra.s .L%d", ld);
                    emit(ctx, ".L%d:", lt1);
                    emit(ctx, "    moveq #1,%%d0");
                    emit(ctx, ".L%d:", ld);
                }
                break;
            }

            /* Integer / Boolean / Pointer ops */
            emit_expr(ctx, n->a);
            emit(ctx, "    move.l %%d0,-(%%sp)");
            emit_expr(ctx, n->b);
            emit(ctx, "    move.l %%d0,%%d1");
            emit(ctx, "    move.l (%%sp)+,%%d0");
            switch (op) {
                case TOK_PLUS:  emit(ctx, "    add.l %%d1,%%d0"); break;
                case TOK_MINUS: emit(ctx, "    sub.l %%d1,%%d0"); break;
                case TOK_STAR:  emit(ctx, "    muls.l %%d1,%%d0"); break;
                case TOK_DIV:   emit(ctx, "    divs.l %%d1,%%d0"); break;
                case TOK_MOD:
                    emit(ctx, "    move.l %%d1,-(%%sp)");
                    emit(ctx, "    move.l %%d0,%%d1");
                    emit(ctx, "    divsl.l (%%sp)+,%%d0:%%d1"); /* remainder in d0 */
                    break;
                case TOK_AND:   emit(ctx, "    and.l %%d1,%%d0"); break;
                case TOK_OR:    emit(ctx, "    or.l %%d1,%%d0"); break;
                case TOK_XOR:   emit(ctx, "    eor.l %%d1,%%d0"); break;
                case TOK_SHL:   emit(ctx, "    lsl.l %%d1,%%d0"); break;
                case TOK_SHR:   emit(ctx, "    lsr.l %%d1,%%d0"); break;
                case TOK_EQ: case TOK_NE: case TOK_LT: case TOK_LE: case TOK_GT: case TOK_GE: {
                    bool uns = (lt && lt->kind == TY_CARDINAL) || (rt && rt->kind == TY_CARDINAL);
                    const char *cc = (op == TOK_EQ) ? "seq" : (op == TOK_NE) ? "sne" :
                                     (op == TOK_LT) ? (uns ? "scs" : "slt") :
                                     (op == TOK_LE) ? (uns ? "sls" : "sle") :
                                     (op == TOK_GT) ? (uns ? "shi" : "sgt") : (uns ? "scc" : "sge");
                    emit(ctx, "    cmp.l %%d1,%%d0");
                    emit(ctx, "    %s %%d0", cc);
                    emit(ctx, "    and.l #1,%%d0");
                    break;
                }
                default: break;
            }
            break;
        }
        default:
            emit(ctx, "    moveq #0,%%d0");
            break;
    }
}

static void emit_assign(pas_ctx_t *ctx, pas_node_t *lhs, pas_node_t *rhs) {
    pas_type_t *lt = lhs->type;
    if (lt && lt->kind == TY_SHORTSTRING) {
        emit_as_sstr_ptr(ctx, rhs); emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    move.l #%u,-(%%sp)", (unsigned)(lt->str_max ? lt->str_max : 255));
        emit_addr(ctx, lhs); emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    jsr bp7_sstr_copy");
        emit(ctx, "    lea 12(%%sp),%%sp");
    } else if (lt && lt->kind == TY_ANSISTRING) {
        emit_as_astr(ctx, rhs); emit(ctx, "    move.l %%d0,-(%%sp)");
        emit_addr(ctx, lhs); emit(ctx, "    move.l %%d0,%%a0");
        emit(ctx, "    move.l (%%sp)+,(%%a0)");
    } else if (is_agg_type(lt)) {
        emit(ctx, "    move.l #%u,-(%%sp)", (unsigned)lt->size);
        emit_expr(ctx, rhs); emit(ctx, "    move.l %%d0,-(%%sp)");
        emit_addr(ctx, lhs); emit(ctx, "    move.l %%d0,-(%%sp)");
        emit(ctx, "    jsr bp7_memcpy");
        emit(ctx, "    lea 12(%%sp),%%sp");
    } else if (pas_type_is_real(lt)) {
        emit_expr(ctx, rhs); emit_to_double(ctx, rhs->type);
        emit(ctx, "    fmove.d %%fp0,-(%%sp)");
        emit_addr(ctx, lhs); emit(ctx, "    move.l %%d0,%%a0");
        emit(ctx, "    fdmove.d (%%sp)+,%%fp0");
        emit_store_scalar_to_a0(ctx, lt);
    } else {
        emit_expr(ctx, rhs); emit(ctx, "    move.l %%d0,-(%%sp)");
        emit_addr(ctx, lhs); emit(ctx, "    move.l %%d0,%%a0");
        emit(ctx, "    move.l (%%sp)+,%%d0");
        emit_store_scalar_to_a0(ctx, lt);
    }
}

static void emit_asm_body(pas_ctx_t *ctx, const char *raw) {
    if (!raw) return;
    const char *p = raw;
    emit(ctx, "    /* inline asm */");
    while (*p) {
        fputc(' ', ctx->out);
        while (*p && *p != '\n') {
            if (*p == '$') { fputs("0x", ctx->out); p++; }
            else { fputc(*p++, ctx->out); }
        }
        fputc('\n', ctx->out);
        if (*p == '\n') p++;
    }
}

static void emit_stmt(pas_ctx_t *ctx, pas_node_t *n) {
    if (!n || n->kind == ND_NOP) return;
    int32_t saved_tmp = g_temp_cur;

    switch (n->kind) {
        case ND_BLOCK:
            for (int32_t i = 0; i < n->list_cnt; i++) emit_stmt(ctx, n->list[i]);
            break;
        case ND_ASSIGN:
            emit_assign(ctx, n->a, n->b);
            break;
        case ND_PROP_SET: {
            pas_prop_t *pr = n->prop;
            if (!pr) break;
            if (pr->is_field_set) {
                pas_node_t fn; memset(&fn, 0, sizeof(fn));
                fn.kind = ND_FIELD; fn.a = n->a; fn.op = (int32_t)pr->set_off; fn.type = pr->type;
                emit_assign(ctx, &fn, n->b);
            } else if (pr->set_sym) {
                pas_node_t *args[1] = { n->b };
                pas_node_t call; memset(&call, 0, sizeof(call));
                call.kind = ND_CALL; call.sym = pr->set_sym; call.a = n->a;
                call.list = args; call.list_cnt = 1;
                emit_call(ctx, &call);
            }
            break;
        }
        case ND_CALL:
        case ND_INHERITED_CALL:
            emit_call(ctx, n);
            break;
        case ND_INTRINSIC:
            emit_intrinsic(ctx, n);
            break;
        case ND_NEW:
            emit_new(ctx, n);
            break;
        case ND_DISPOSE:
            emit_dispose(ctx, n);
            break;
        case ND_ASM:
            emit_asm_body(ctx, n->sval);
            break;
        case ND_INLINE:
            for (int32_t i = 0; i < n->slen; i++) emit(ctx, "    .byte 0x%02x", (unsigned)(uint8_t)n->sval[i]);
            break;
        case ND_IF: {
            int l_else = new_lbl(ctx), l_end = new_lbl(ctx);
            emit_expr(ctx, n->a);
            emit(ctx, "    tst.l %%d0");
            emit(ctx, "    beq .L%d", n->c ? l_else : l_end);
            emit_stmt(ctx, n->b);
            if (n->c) {
                emit(ctx, "    bra .L%d", l_end);
                emit(ctx, ".L%d:", l_else);
                emit_stmt(ctx, n->c);
            }
            emit(ctx, ".L%d:", l_end);
            break;
        }
        case ND_WHILE: {
            int l_top = new_lbl(ctx), l_end = new_lbl(ctx);
            ctx->break_lbl[ctx->loop_depth] = l_end;
            ctx->cont_lbl[ctx->loop_depth] = l_top;
            ctx->loop_depth++;
            emit(ctx, ".L%d:", l_top);
            emit_expr(ctx, n->a);
            emit(ctx, "    tst.l %%d0");
            emit(ctx, "    beq .L%d", l_end);
            emit_stmt(ctx, n->b);
            emit(ctx, "    bra .L%d", l_top);
            emit(ctx, ".L%d:", l_end);
            ctx->loop_depth--;
            break;
        }
        case ND_REPEAT: {
            int l_top = new_lbl(ctx), l_chk = new_lbl(ctx), l_end = new_lbl(ctx);
            ctx->break_lbl[ctx->loop_depth] = l_end;
            ctx->cont_lbl[ctx->loop_depth] = l_chk;
            ctx->loop_depth++;
            emit(ctx, ".L%d:", l_top);
            emit_stmt(ctx, n->b);
            emit(ctx, ".L%d:", l_chk);
            emit_expr(ctx, n->a);
            emit(ctx, "    tst.l %%d0");
            emit(ctx, "    beq .L%d", l_top);
            emit(ctx, ".L%d:", l_end);
            ctx->loop_depth--;
            break;
        }
        case ND_FOR: {
            int32_t lim_tmp = alloc_temp(4);
            int l_top = new_lbl(ctx), l_step = new_lbl(ctx), l_end = new_lbl(ctx);
            pas_node_t vn; memset(&vn, 0, sizeof(vn));
            vn.kind = ND_VAR; vn.sym = n->sym; vn.type = n->sym ? n->sym->type : ctx->ty_longint;
            emit_assign(ctx, &vn, n->a);
            emit_expr(ctx, n->b);
            emit(ctx, "    move.l %%d0,%d(%%a6)", (int)lim_tmp);
            ctx->break_lbl[ctx->loop_depth] = l_end;
            ctx->cont_lbl[ctx->loop_depth] = l_step;
            ctx->loop_depth++;
            emit(ctx, ".L%d:", l_top);
            emit_expr(ctx, &vn);
            emit(ctx, "    cmp.l %d(%%a6),%%d0", (int)lim_tmp);
            emit(ctx, "    %s .L%d", n->flag1 ? "blt" : "bgt", l_end);
            emit_stmt(ctx, n->c);
            emit(ctx, ".L%d:", l_step);
            emit_addr(ctx, &vn);
            emit(ctx, "    move.l %%d0,%%a0");
            if (vn.type && vn.type->size == 1) emit(ctx, "    %s.b #1,(%%a0)", n->flag1 ? "subq" : "addq");
            else if (vn.type && vn.type->size == 2) emit(ctx, "    %s.w #1,(%%a0)", n->flag1 ? "subq" : "addq");
            else emit(ctx, "    %s.l #1,(%%a0)", n->flag1 ? "subq" : "addq");
            emit(ctx, "    bra .L%d", l_top);
            emit(ctx, ".L%d:", l_end);
            ctx->loop_depth--;
            break;
        }
        case ND_CASE: {
            int32_t cv = alloc_temp(4);
            int l_end = new_lbl(ctx), l_else = new_lbl(ctx);
            emit_expr(ctx, n->a);
            emit(ctx, "    move.l %%d0,%d(%%a6)", (int)cv);
            for (int32_t i = 0; i < n->arm_cnt; i++) {
                int l_next = new_lbl(ctx), l_hit = new_lbl(ctx);
                if (n->arms[i].hi) {
                    emit_expr(ctx, n->arms[i].lo);
                    emit(ctx, "    cmp.l %d(%%a6),%%d0", (int)cv);
                    emit(ctx, "    bgt .L%d", l_next);
                    emit_expr(ctx, n->arms[i].hi);
                    emit(ctx, "    cmp.l %d(%%a6),%%d0", (int)cv);
                    emit(ctx, "    blt .L%d", l_next);
                    emit(ctx, "    bra .L%d", l_hit);
                } else {
                    emit_expr(ctx, n->arms[i].lo);
                    emit(ctx, "    cmp.l %d(%%a6),%%d0", (int)cv);
                    emit(ctx, "    bne .L%d", l_next);
                }
                emit(ctx, ".L%d:", l_hit);
                emit_stmt(ctx, n->arms[i].stmt);
                emit(ctx, "    bra .L%d", l_end);
                emit(ctx, ".L%d:", l_next);
            }
            emit(ctx, ".L%d:", l_else);
            if (n->b) emit_stmt(ctx, n->b);
            emit(ctx, ".L%d:", l_end);
            break;
        }
        case ND_BREAK:
            if (ctx->loop_depth > 0) emit(ctx, "    bra .L%d", ctx->break_lbl[ctx->loop_depth - 1]);
            break;
        case ND_CONTINUE:
            if (ctx->loop_depth > 0) emit(ctx, "    bra .L%d", ctx->cont_lbl[ctx->loop_depth - 1]);
            break;
        case ND_EXIT:
            if (n->a && ctx->cur_proc && ctx->cur_proc->ret_type != ctx->ty_void) {
                pas_node_t rn; memset(&rn, 0, sizeof(rn));
                rn.kind = ND_RESULT; rn.type = ctx->cur_proc->ret_type;
                emit_assign(ctx, &rn, n->a);
            }
            if (ctx->cur_exit_lbl > 0) emit(ctx, "    bra .L%d", ctx->cur_exit_lbl);
            break;
        case ND_WRITELN: {
            int32_t f_tmp = 0;
            if (n->a) {
                f_tmp = alloc_temp(4);
                emit_addr(ctx, n->a);
                emit(ctx, "    move.l %%d0,%d(%%a6)", (int)f_tmp);
            }
            for (int32_t i = 0; i < n->warg_cnt; i++) {
                pas_write_arg_t *wa = &n->wargs[i];
                pas_type_t *et = wa->expr->type;
                if (et && et->kind == TY_DOUBLE) {
                    if (wa->prec) emit_expr(ctx, wa->prec); else emit(ctx, "    moveq #4,%%d0");
                    emit(ctx, "    move.l %%d0,-(%%sp)");
                    if (wa->width) emit_expr(ctx, wa->width); else emit(ctx, "    moveq #0,%%d0");
                    emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_expr(ctx, wa->expr);
                    emit(ctx, "    fmove.d %%fp0,-(%%sp)");
                    if (n->a) emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)f_tmp); else emit(ctx, "    clr.l -(%%sp)");
                    emit(ctx, "    jsr bp7_write_real");
                    emit(ctx, "    lea 20(%%sp),%%sp");
                } else {
                    if (wa->width) emit_expr(ctx, wa->width); else emit(ctx, "    moveq #0,%%d0");
                    emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_expr(ctx, wa->expr);
                    emit(ctx, "    move.l %%d0,-(%%sp)");
                    if (n->a) emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)f_tmp); else emit(ctx, "    clr.l -(%%sp)");
                    const char *fn = "bp7_write_int";
                    if (et && et->kind == TY_SHORTSTRING) fn = "bp7_write_sstr";
                    else if (et && et->kind == TY_ANSISTRING) fn = "bp7_write_astr";
                    else if (et && et->kind == TY_PCHAR) fn = "bp7_write_cstr";
                    else if (et && et->kind == TY_CHAR) fn = "bp7_write_char";
                    else if (et && et->kind == TY_BOOL) fn = "bp7_write_bool";
                    else if (et && et->kind == TY_CARDINAL) fn = "bp7_write_uint";
                    emit(ctx, "    jsr %s", fn);
                    emit(ctx, "    lea 12(%%sp),%%sp");
                }
            }
            if (n->flag1) {
                if (n->a) emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)f_tmp); else emit(ctx, "    clr.l -(%%sp)");
                emit(ctx, "    jsr bp7_write_ln");
                emit(ctx, "    addq.l #4,%%sp");
            }
            break;
        }
        case ND_READLN: {
            int32_t f_tmp = 0;
            if (n->a) {
                f_tmp = alloc_temp(4);
                emit_addr(ctx, n->a);
                emit(ctx, "    move.l %%d0,%d(%%a6)", (int)f_tmp);
            }
            for (int32_t i = 0; i < n->list_cnt; i++) {
                pas_node_t *v = n->list[i];
                pas_type_t *vt = v->type;
                if (vt && vt->kind == TY_SHORTSTRING) {
                    emit(ctx, "    move.l #%u,-(%%sp)", (unsigned)(vt->str_max ? vt->str_max : 255));
                    emit_addr(ctx, v); emit(ctx, "    move.l %%d0,-(%%sp)");
                    if (n->a) emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)f_tmp); else emit(ctx, "    clr.l -(%%sp)");
                    emit(ctx, "    jsr bp7_read_sstr");
                    emit(ctx, "    lea 12(%%sp),%%sp");
                } else if (vt && vt->kind == TY_ANSISTRING) {
                    if (n->a) emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)f_tmp); else emit(ctx, "    clr.l -(%%sp)");
                    emit(ctx, "    jsr bp7_read_astr");
                    emit(ctx, "    addq.l #4,%%sp");
                    emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_addr(ctx, v); emit(ctx, "    move.l %%d0,%%a0");
                    emit(ctx, "    move.l (%%sp)+,(%%a0)");
                } else if (vt && pas_type_is_real(vt)) {
                    if (n->a) emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)f_tmp); else emit(ctx, "    clr.l -(%%sp)");
                    emit(ctx, "    jsr bp7_read_real");
                    emit(ctx, "    addq.l #4,%%sp");
                    emit(ctx, "    fmove.d %%fp0,-(%%sp)");
                    emit_addr(ctx, v); emit(ctx, "    move.l %%d0,%%a0");
                    emit(ctx, "    fdmove.d (%%sp)+,%%fp0");
                    emit_store_scalar_to_a0(ctx, vt);
                } else {
                    const char *fn = (vt && vt->kind == TY_CHAR) ? "bp7_read_char" : "bp7_read_int";
                    if (n->a) emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)f_tmp); else emit(ctx, "    clr.l -(%%sp)");
                    emit(ctx, "    jsr %s", fn);
                    emit(ctx, "    addq.l #4,%%sp");
                    emit(ctx, "    move.l %%d0,-(%%sp)");
                    emit_addr(ctx, v); emit(ctx, "    move.l %%d0,%%a0");
                    emit(ctx, "    move.l (%%sp)+,%%d0");
                    emit_store_scalar_to_a0(ctx, vt);
                }
            }
            if (n->flag1 && !(n->list_cnt > 0 && n->list[n->list_cnt - 1]->type &&
                              (n->list[n->list_cnt - 1]->type->kind == TY_SHORTSTRING ||
                               n->list[n->list_cnt - 1]->type->kind == TY_ANSISTRING))) {
                if (n->a) emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)f_tmp); else emit(ctx, "    clr.l -(%%sp)");
                emit(ctx, "    jsr bp7_read_ln");
                emit(ctx, "    addq.l #4,%%sp");
            }
            break;
        }
        case ND_RAISE:
            if (n->a) {
                emit_expr(ctx, n->a);
                emit(ctx, "    move.l %%d0,-(%%sp)");
                emit(ctx, "    jsr bp7_exc_raise");
                emit(ctx, "    addq.l #4,%%sp");
            } else {
                emit(ctx, "    jsr bp7_exc_reraise");
            }
            break;
        case ND_TRY_EXCEPT: {
            int32_t fr = alloc_temp(64);
            int l_exc = new_lbl(ctx), l_end = new_lbl(ctx);
            emit(ctx, "    pea %d(%%a6)", (int)fr);
            emit(ctx, "    jsr bp7_exc_push");
            emit(ctx, "    addq.l #4,%%sp");
            emit(ctx, "    pea %d(%%a6)", (int)(fr + 4));
            emit(ctx, "    jsr bp7_setjmp");
            emit(ctx, "    addq.l #4,%%sp");
            emit(ctx, "    tst.l %%d0");
            emit(ctx, "    bne .L%d", l_exc);
            emit_stmt(ctx, n->a);
            emit(ctx, "    jsr bp7_exc_pop");
            emit(ctx, "    bra .L%d", l_end);
            emit(ctx, ".L%d:", l_exc);
            if (n->earm_cnt > 0) {
                for (int32_t i = 0; i < n->earm_cnt; i++) {
                    int l_next = new_lbl(ctx);
                    pas_except_arm_t *ea = &n->earms[i];
                    emit(ctx, "    move.l #%s,-(%%sp)", ea->exc_type->c_label);
                    emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)(fr + 56));
                    emit(ctx, "    jsr bp7_is_instance");
                    emit(ctx, "    addq.l #8,%%sp");
                    emit(ctx, "    tst.l %%d0");
                    emit(ctx, "    beq .L%d", l_next);
                    if (ea->exc_var) {
                        emit(ctx, "    move.l %d(%%a6),%d(%%a6)", (int)(fr + 56), (int)ea->exc_var->offset);
                    }
                    emit_stmt(ctx, ea->stmt);
                    emit(ctx, "    bra .L%d", l_end);
                    emit(ctx, ".L%d:", l_next);
                }
                if (n->b) emit_stmt(ctx, n->b);
                else {
                    emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)(fr + 56));
                    emit(ctx, "    jsr bp7_exc_raise");
                    emit(ctx, "    addq.l #4,%%sp");
                }
            } else if (n->b) {
                emit_stmt(ctx, n->b);
            }
            emit(ctx, ".L%d:", l_end);
            break;
        }
        case ND_TRY_FINALLY: {
            int32_t fr = alloc_temp(64);
            int l_exc = new_lbl(ctx), l_fin = new_lbl(ctx), l_done = new_lbl(ctx);
            emit(ctx, "    pea %d(%%a6)", (int)fr);
            emit(ctx, "    jsr bp7_exc_push");
            emit(ctx, "    addq.l #4,%%sp");
            emit(ctx, "    pea %d(%%a6)", (int)(fr + 4));
            emit(ctx, "    jsr bp7_setjmp");
            emit(ctx, "    addq.l #4,%%sp");
            emit(ctx, "    tst.l %%d0");
            emit(ctx, "    bne .L%d", l_exc);
            emit_stmt(ctx, n->a);
            emit(ctx, "    jsr bp7_exc_pop");
            emit(ctx, "    clr.l %d(%%a6)", (int)(fr + 60));
            emit(ctx, "    bra .L%d", l_fin);
            emit(ctx, ".L%d:", l_exc);
            emit(ctx, "    move.l #1,%d(%%a6)", (int)(fr + 60));
            emit(ctx, ".L%d:", l_fin);
            emit_stmt(ctx, n->b);
            emit(ctx, "    tst.l %d(%%a6)", (int)(fr + 60));
            emit(ctx, "    beq .L%d", l_done);
            emit(ctx, "    move.l %d(%%a6),-(%%sp)", (int)(fr + 56));
            emit(ctx, "    jsr bp7_exc_raise");
            emit(ctx, "    addq.l #4,%%sp");
            emit(ctx, ".L%d:", l_done);
            break;
        }
        default:
            break;
    }

    g_temp_cur = saved_tmp;
}

static void emit_proc_fn(pas_ctx_t *ctx, pas_sym_t *p) {
    if (!p->has_body || !p->body) return;
    int fid = ++g_fn_id;
    int l_exit = new_lbl(ctx);

    pas_sym_t *prev_p = ctx->cur_proc;
    int prev_exit = ctx->cur_exit_lbl;
    ctx->cur_proc = p;
    ctx->cur_exit_lbl = l_exit;
    g_base_locals = (p->local_bytes + 3) & ~3;
    g_temp_cur = 0;
    g_temp_max = 0;

    emit(ctx, "\n    .align 2");
    emit(ctx, "    .globl %s", p->asm_name);
    emit(ctx, "    .type %s, @function", p->asm_name);
    emit(ctx, "%s:", p->asm_name);
    emit(ctx, "    link.l %%a6,#-.Lbp7fr_%d", fid);

    emit_stmt(ctx, p->body);

    emit(ctx, ".L%d:", l_exit);
    if (p->ret_type && p->ret_type != ctx->ty_void) {
        if (is_sret_type(p->ret_type)) {
            emit(ctx, "    move.l %d(%%a6),%%d0", (int)p->result_off);
        } else {
            emit(ctx, "    lea %d(%%a6),%%a0", (int)p->result_off);
            emit_load_scalar_from_a0(ctx, p->ret_type);
            if (is_ret_ptr_abi(p->ret_type) || p->ret_type->kind == TY_CLASS) {
                emit(ctx, "    move.l %%d0,%%a0");
            }
        }
    }
    emit(ctx, "    unlk %%a6");
    emit(ctx, "    rts");
    int32_t tot_fr = (g_base_locals + g_temp_max + 7) & ~3;
    emit(ctx, "    .equ .Lbp7fr_%d, %d", fid, (int)tot_fr);
    emit(ctx, "    .size %s, .-%s", p->asm_name, p->asm_name);

    ctx->cur_proc = prev_p;
    ctx->cur_exit_lbl = prev_exit;
}

bool pas_codegen(pas_ctx_t *ctx, const char *asm_path) {
    ctx->out = fopen(asm_path, "w");
    if (!ctx->out) {
        pas_error(ctx, 1, 1, asm_path, "Cannot create assembly output '%s'", asm_path);
        return false;
    }

    emit(ctx, "/* Generated by AmigaOS68k clean-room Borland Pascal 7 / Free Pascal (MC68060) */");
    emit(ctx, "    .text");

    /* Emit all user & unit procedures/methods */
    for (pas_sym_t *p = ctx->all_procs; p; p = p->all_proc_next) {
        emit_proc_fn(ctx, p);
    }

    /* Emit unit initialization & finalization functions */
    for (int32_t i = 0; i < ctx->init_order_cnt; i++) {
        pas_unit_info_t *u = ctx->init_order[i];
        if (u->init_body) {
            int fid = ++g_fn_id;
            g_base_locals = 0; g_temp_cur = 0; g_temp_max = 0;
            ctx->cur_proc = NULL; ctx->cur_exit_lbl = new_lbl(ctx);
            emit(ctx, "\n    .align 2\n_bp7_uinit_%d:\n    link.l %%a6,#-.Lbp7fr_%d", (int)i, fid);
            emit_stmt(ctx, u->init_body);
            emit(ctx, ".L%d:\n    unlk %%a6\n    rts\n    .equ .Lbp7fr_%d, %d",
                 ctx->cur_exit_lbl, fid, (int)((g_temp_max + 7) & ~3));
        }
        if (u->fini_body) {
            int fid = ++g_fn_id;
            g_base_locals = 0; g_temp_cur = 0; g_temp_max = 0;
            ctx->cur_proc = NULL; ctx->cur_exit_lbl = new_lbl(ctx);
            emit(ctx, "\n    .align 2\n_bp7_ufini_%d:\n    link.l %%a6,#-.Lbp7fr_%d", (int)i, fid);
            emit_stmt(ctx, u->fini_body);
            emit(ctx, ".L%d:\n    unlk %%a6\n    rts\n    .equ .Lbp7fr_%d, %d",
                 ctx->cur_exit_lbl, fid, (int)((g_temp_max + 7) & ~3));
        }
    }

    /* Emit main(argc, argv) */
    int main_fid = ++g_fn_id;
    int l_halt = new_lbl(ctx);
    ctx->cur_proc = NULL;
    ctx->cur_exit_lbl = l_halt;
    g_base_locals = 0; g_temp_cur = 0; g_temp_max = 0;

    emit(ctx, "\n    .align 2");
    emit(ctx, "    .globl main");
    emit(ctx, "    .type main, @function");
    emit(ctx, "main:");
    emit(ctx, "    link.l %%a6,#-.Lbp7fr_%d", main_fid);
    emit(ctx, "    move.l 12(%%a6),-(%%sp)");
    emit(ctx, "    move.l 8(%%a6),-(%%sp)");
    emit(ctx, "    jsr bp7_rtl_init");
    emit(ctx, "    addq.l #8,%%sp");
    /* Register default Exception VMT */
    if (ctx->ty_exception && ctx->ty_exception->c_label[0]) {
        emit(ctx, "    pea %s", ctx->ty_exception->c_label);
        emit(ctx, "    jsr bp7_exc_set_default_vmt");
        emit(ctx, "    addq.l #4,%%sp");
    }
    /* Arm top-level Halt() unwind buffer */
    emit(ctx, "    pea bp7_halt_jb");
    emit(ctx, "    jsr bp7_setjmp");
    emit(ctx, "    addq.l #4,%%sp");
    emit(ctx, "    tst.l %%d0");
    emit(ctx, "    bne .L%d", l_halt);
    emit(ctx, "    move.l #1,bp7_halt_armed");

    for (int32_t i = 0; i < ctx->init_order_cnt; i++) {
        if (ctx->init_order[i]->init_body) emit(ctx, "    jsr _bp7_uinit_%d", (int)i);
    }
    if (ctx->prog_body) emit_stmt(ctx, ctx->prog_body);
    for (int32_t i = ctx->init_order_cnt - 1; i >= 0; i--) {
        if (ctx->init_order[i]->fini_body) emit(ctx, "    jsr _bp7_ufini_%d", (int)i);
    }

    emit(ctx, ".L%d:", l_halt);
    emit(ctx, "    clr.l bp7_halt_armed");
    emit(ctx, "    jsr bp7_rtl_done");
    emit(ctx, "    move.l bp7_exit_code,%%d0");
    emit(ctx, "    unlk %%a6");
    emit(ctx, "    rts");
    emit(ctx, "    .equ .Lbp7fr_%d, %d", main_fid, (int)((g_temp_max + 7) & ~3));
    emit(ctx, "    .size main, .-main");

    /* Emit string literal pool in .rodata */
    if (ctx->str_cnt > 0) {
        emit(ctx, "\n    .section .rodata");
        for (int32_t i = 0; i < ctx->str_cnt; i++) {
            int32_t len = ctx->str_lens[i];
            if (len > 255) len = 255;
            emit(ctx, "    .align 2");
            emit(ctx, "_bp7_sstr_%d:", (int)i);
            emit(ctx, "    .byte %d", (int)len);
            for (int32_t j = 0; j < len; j++) {
                emit(ctx, "    .byte 0x%02x", (unsigned)(uint8_t)ctx->str_pool[i][j]);
            }
            emit(ctx, "    .byte 0");
            emit(ctx, "_bp7_cstr_%d:", (int)i);
            for (int32_t j = 0; j < ctx->str_lens[i]; j++) {
                emit(ctx, "    .byte 0x%02x", (unsigned)(uint8_t)ctx->str_pool[i][j]);
            }
            emit(ctx, "    .byte 0");
        }
    }

    /* Emit VMTs for all objects/classes with has_vmt */
    emit(ctx, "\n    .data");
    for (pas_type_t *t = ctx->all_types; t; t = t->next) {
        if ((t->kind != TY_OBJECT && t->kind != TY_CLASS) || !t->has_vmt || t->vmt_emitted) continue;
        t->vmt_emitted = true;
        emit(ctx, "    .align 2");
        emit(ctx, "_bp7_tname_%s:", t->c_label);
        emit(ctx, "    .asciz \"%s\"", t->name[0] ? t->name : "Object");
        emit(ctx, "    .align 2");
        emit(ctx, "    .globl %s", t->c_label);
        emit(ctx, "%s:", t->c_label);
        emit(ctx, "    .long %u", (unsigned)(t->instance_size ? t->instance_size : 4));
        if (t->parent && t->parent->has_vmt) emit(ctx, "    .long %s", t->parent->c_label);
        else emit(ctx, "    .long 0");
        emit(ctx, "    .long _bp7_tname_%s", t->c_label);
        for (int32_t sl = 0; sl < t->vmt_slot_count; sl++) {
            const char *fn = "0";
            for (int32_t mi = t->method_cnt - 1; mi >= 0; mi--) {
                if (t->methods[mi].vmt_slot == sl && t->methods[mi].sym && t->methods[mi].sym->asm_name[0]) {
                    fn = t->methods[mi].sym->asm_name;
                    break;
                }
            }
            emit(ctx, "    .long %s", fn);
        }
    }

    /* Emit global variables */
    emit(ctx, "\n    .bss");
    for (int32_t i = 0; i < ctx->glob_cnt; i++) {
        pas_sym_t *g = ctx->glob_list[i];
        uint32_t sz = (g->type && g->type->size) ? g->type->size : 4;
        sz = (sz + 3U) & ~3U;
        if (g->c_ival != 0 || g->is_const_real || g->is_const_str) {
            emit(ctx, "    .data\n    .align 2\n%s:", g->asm_name);
            if (g->is_const_real) emit(ctx, "    .double %.17g", g->c_fval);
            else if (g->is_const_str) {
                emit(ctx, "    .byte %d", (int)g->c_slen);
                for (int32_t k = 0; k < g->c_slen; k++) emit(ctx, "    .byte 0x%02x", (unsigned)(uint8_t)g->c_sval[k]);
                if (sz > (uint32_t)g->c_slen + 1U) emit(ctx, "    .space %u", (unsigned)(sz - (uint32_t)g->c_slen - 1U));
            } else if (sz == 1) emit(ctx, "    .byte %d", (int)(g->c_ival & 0xFF));
            else if (sz == 2) emit(ctx, "    .word %d", (int)(g->c_ival & 0xFFFF));
            else {
                emit(ctx, "    .long %d", (int)(int32_t)g->c_ival);
                if (sz > 4) emit(ctx, "    .space %u", (unsigned)(sz - 4));
            }
            emit(ctx, "    .bss");
        } else {
            emit(ctx, "    .align 2");
            emit(ctx, "    .lcomm %s, %u", g->asm_name, (unsigned)sz);
        }
    }

    emit(ctx, "\n    .section .note.GNU-stack,\"\",@progbits");
    fclose(ctx->out);
    ctx->out = NULL;
    return true;
}
