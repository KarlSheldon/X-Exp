#include "amigabasic.h"
#include "audio.h"
#include "gfx.h"
#include "help.h"
#include "math68060.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

AbState *ab_create(void)
{
    AbState *st = (AbState *)calloc(1, sizeof(AbState));
    if (!st) return NULL;
    st->option_base = 0;
    st->rng_state = 0x2468ACE1U;
    st->width = 80;
    st->cur_line_idx = -1;
    st->resume_line_idx = -1;
    ab_sys_getcwd(st->current_dir, sizeof(st->current_dir));
    return st;
}

void ab_destroy(AbState *st)
{
    int i;
    if (!st) return;
    ab_files_close_all(st);
    ab_prog_clear(st);
    ab_vars_clear_all(st, 0);
    ab_fns_clear(st);
    for (i = 0; i < st->lib_count; ++i) {
        if (st->libs[i].handle) ab_sys_close_library(st->libs[i].handle);
    }
    if (st->gfx) {
        if (st->gfx->open) gfx_plat_close(st->gfx);
        gfx_destroy(st->gfx);
    }
    free(st);
}

void ab_reset_runtime(AbState *st, int clear_vars)
{
    if (clear_vars) {
        ab_files_close_all(st);
        ab_vars_clear_all(st, 0);
        ab_fns_clear(st);
        memset(st->def_types, 0, sizeof(st->def_types));
        st->option_base = 0;
    }
    while (st->call_sp > 0) {
        st->call_sp--;
        ab_vars_free_list(st->call_stack[st->call_sp].locals);
        ab_val_free(&st->call_stack[st->call_sp].func_ret);
    }
    while (st->select_sp > 0) {
        st->select_sp--;
        ab_val_free(&st->select_stack[st->select_sp].expr_val);
    }
    st->for_sp = st->while_sp = st->do_sp = st->gosub_sp = 0;
    st->data_line_idx = 0; st->data_off = 0; st->data_started = 0;
    st->on_error_target[0] = '\0';
    st->in_error_handler = 0;
    st->resume_line_idx = -1;
    st->paused = 0; st->step_mode = 0; st->stop_stmt = 0;
    st->last_err = 0; st->last_erl = 0; st->last_err_msg[0] = '\0';
    st->err_trapped = 0; st->return_code = 0; st->eval_depth = 0;
    st->has_graphics_output = 0;
    if (st->gfx && !st->gfx->is_ide) gfx_reset_state(st->gfx);
}

int ab_ensure_gfx(AbState *st, int explicit_screen)
{
    int w = st->gfx_req_w > 0 ? st->gfx_req_w : 640;
    int h = st->gfx_req_h > 0 ? st->gfx_req_h : (st->display_pref == GFX_DISPLAY_AGA ? 256 : 480);
    int d = st->gfx_req_d > 0 ? st->gfx_req_d : (st->display_pref == GFX_DISPLAY_AGA ? 8 : 4);
    (void)explicit_screen;
    if (st->gfx && st->gfx->open && !st->gfx->is_ide) {
        st->has_graphics_output = 1;
        return 0;
    }
    if (!st->gfx) {
        st->gfx = gfx_create(w, h, d);
        if (!st->gfx) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
    }
    if (!st->gfx->open) {
        if (gfx_plat_open(st->gfx, st->display_pref, w, h, d, 0, "AmigaBasic Output",
                          st->gfx_error, sizeof(st->gfx_error)) < 0) {
            char msg[320];
            snprintf(msg, sizeof(msg), "AmigaBasic: %s\n", st->gfx_error);
            ab_print_text(st, msg);
            ab_raise_error(st, AB_ERR_DISK_IO);
            return -1;
        }
        gfx_clear(st->gfx, 0);
        gfx_plat_sync_palette(st->gfx);
    }
    st->has_graphics_output = 1;
    return 0;
}

static int parse_fnum(AbState *st, const char **pp, int *out)
{
    const char *p = ab_skip_ws(*pp);
    int32_t v;
    if (*p == '#') p++;
    if (ab_eval_lng(st, &p, &v) < 0) return -1;
    if (v < 1 || v > AB_MAX_FILES) { ab_raise_error(st, AB_ERR_BAD_FILE_NUM); return -1; }
    *out = (int)v; *pp = p; return 0;
}

static int parse_pair(AbState *st, const char **pp, int32_t *ox, int32_t *oy, int is_step, int cx, int cy)
{
    const char *p = ab_skip_ws(*pp);
    if (*p != '(') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
    p++;
    if (ab_eval_lng(st, &p, ox) < 0) return -1;
    if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
    p = ab_skip_ws(p) + 1;
    if (ab_eval_lng(st, &p, oy) < 0) return -1;
    p = ab_skip_ws(p);
    if (*p != ')') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
    *pp = p + 1;
    if (is_step) { *ox += cx; *oy += cy; }
    return 0;
}

static int parse_lvalue(AbState *st, const char **pp, AbVar **ov, void **oe, int *whole_arr)
{
    const char *p = ab_skip_ws(*pp);
    char name[64]; AbType vt;
    if (whole_arr) *whole_arr = 0;
    if (!ab_parse_ident(p, name, sizeof(name), &vt, &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
    p = ab_skip_ws(p);
    if (*p == '(') {
        const char *q = ab_skip_ws(p + 1);
        if (*q == ')') {
            AbVar *arr = ab_var_find_scoped(st, name, 1);
            if (whole_arr) *whole_arr = 1;
            *ov = arr; *oe = arr ? arr->arr_data : NULL; *pp = q + 1; return 0;
        }
        int32_t idxs[AB_MAX_DIMS]; int nd = 0;
        p++;
        for (;;) {
            if (nd >= AB_MAX_DIMS) { ab_raise_error(st, AB_ERR_SUBSCRIPT); return -1; }
            if (ab_eval_lng(st, &p, &idxs[nd]) < 0) return -1;
            nd++;
            p = ab_skip_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p == ')') { p++; break; }
            ab_raise_error(st, AB_ERR_SYNTAX); return -1;
        }
        AbVar *arr = ab_var_find_scoped(st, name, 1);
        if (!arr) {
            int32_t lb[AB_MAX_DIMS], ub[AB_MAX_DIMS]; int d;
            for (d = 0; d < nd; ++d) { lb[d] = st->option_base; ub[d] = 10; }
            if (ab_var_dim(st, name, vt, nd, lb, ub, 0) < 0) return -1;
            arr = ab_var_find_scoped(st, name, 1);
        }
        *oe = ab_var_elem_ptr(st, arr, nd, idxs);
        if (!*oe) return -1;
        *ov = arr; *pp = p; return 0;
    }
    *ov = ab_var_get_or_create(st, name, vt);
    if (!*ov) return -1;
    *oe = &(*ov)->scalar;
    *pp = p;
    return 0;
}

static int parse_array_ref(AbState *st, const char **pp, AbVar **oarr)
{
    const char *p = ab_skip_ws(*pp);
    char name[64];
    AbType vt;
    if (!ab_parse_ident(p, name, sizeof(name), &vt, &p)) {
        ab_raise_error(st, AB_ERR_SYNTAX);
        return -1;
    }
    p = ab_skip_ws(p);
    if (*p == '(') {
        const char *q = ab_skip_ws(p + 1);
        if (*q == ')') p = q + 1;
    }
    *oarr = ab_var_find_scoped(st, name, 1);
    *pp = p;
    return 0;
}

static void emit_out(AbState *st, int fnum, const char *s, size_t len)
{
    if (fnum > 0) ab_file_write(st, fnum, s, len);
    else if (st->gfx && st->gfx->open && !st->gfx->is_ide && st->has_graphics_output) {
        gfx_print_str(st->gfx, s, len);
        gfx_mark_dirty(st->gfx, 0);
    } else ab_print_len(st, s, len);
}

static void emit_str(AbState *st, int fnum, const char *s) { emit_out(st, fnum, s, strlen(s)); }

static int read_data_item(AbState *st, char *out, size_t cap)
{
    while ((size_t)st->data_line_idx < st->line_count) {
        const char *line = st->lines[st->data_line_idx].text;
        const char *p = line + (st->data_started ? st->data_off : st->lines[st->data_line_idx].body_off);
        if (!st->data_started) {
            int found = 0;
            while (*p) {
                p = ab_skip_ws(p);
                if (ab_is_kw(p, "DATA", &p)) { found = 1; break; }
                p = ab_find_stmt_end(p);
                if (*p == ':') p++;
            }
            if (!found) { st->data_line_idx++; st->data_off = 0; continue; }
            st->data_started = 1;
        }
        p = ab_skip_ws(p);
        if (*p == '\0' || *p == ':' || *p == '\'') {
            st->data_started = 0;
            if (*p == ':') st->data_off = (size_t)(p + 1 - line);
            else { st->data_line_idx++; st->data_off = 0; }
            continue;
        }
        size_t len = 0;
        if (*p == '"') {
            p++;
            while (*p && *p != '"') { if (len + 1 < cap) out[len++] = *p; p++; }
            if (*p == '"') p++;
            p = ab_skip_ws(p); if (*p == ',') p++;
        } else {
            while (*p && *p != ',' && *p != ':' && *p != '\'') { if (len + 1 < cap) out[len++] = *p; p++; }
            while (len > 0 && (out[len-1]==' '||out[len-1]=='\t')) len--;
            if (*p == ',') p++;
        }
        out[len] = '\0';
        st->data_off = (size_t)(p - line);
        if (*p == '\0') { st->data_started = 0; st->data_line_idx++; st->data_off = 0; }
        return 0;
    }
    ab_raise_error(st, AB_ERR_OUT_OF_DATA);
    return -1;
}

static int exec_print(AbState *st, const char **pp, int fnum, int is_write)
{
    const char *p = ab_skip_ws(*pp);
    int suppress_nl = 0, first = 1;
    char *ufmt = NULL; size_t upos = 0;
    if (ab_is_kw(p, "USING", &p)) {
        uint16_t ul = 0;
        if (ab_eval_str(st, &p, &ufmt, &ul) < 0) return -1;
        if (*ab_skip_ws(p) == ';') p = ab_skip_ws(p) + 1;
    }
    while (*p && *p != ':' && *p != '\'' && !ab_peek_kw(p, "ELSE")) {
        const char *af;
        if (*p == ';') { suppress_nl = 1; p = ab_skip_ws(p + 1); continue; }
        if (*p == ',') {
            suppress_nl = 1;
            if (is_write || fnum > 0) emit_str(st, fnum, ",");
            else { int nz = ((st->col / 14) + 1) * 14; while (st->col < nz) emit_str(st, 0, " "); }
            p = ab_skip_ws(p + 1); continue;
        }
        suppress_nl = 0;
        if (ab_is_kw(p, "TAB", &af) && *ab_skip_ws(af) == '(') {
            int32_t t; p = ab_skip_ws(af) + 1;
            if (ab_eval_lng(st, &p, &t) < 0) { free(ufmt); return -1; }
            if (*ab_skip_ws(p) == ')') p = ab_skip_ws(p) + 1;
            while (st->col < t - 1) emit_str(st, fnum, " ");
            continue;
        }
        if (ab_is_kw(p, "SPC", &af) && *ab_skip_ws(af) == '(') {
            int32_t c, k; p = ab_skip_ws(af) + 1;
            if (ab_eval_lng(st, &p, &c) < 0) { free(ufmt); return -1; }
            if (*ab_skip_ws(p) == ')') p = ab_skip_ws(p) + 1;
            for (k = 0; k < c; ++k) emit_str(st, fnum, " ");
            continue;
        }
        {
            AbValue v;
            if (ab_eval_expr(st, &p, &v) < 0) { free(ufmt); return -1; }
            if (ufmt) {
                char fb[512]; size_t cons = 0;
                if (ufmt[upos] == '\0') upos = 0;
                ab_format_using(ufmt + upos, &v, fb, sizeof(fb), &cons);
                upos += cons;
                emit_str(st, fnum, fb);
            } else if (is_write) {
                if (!first) emit_str(st, fnum, ",");
                if (v.type == AB_TYPE_STR) { emit_str(st, fnum, "\""); emit_out(st, fnum, v.v.s.data, v.v.s.len); emit_str(st, fnum, "\""); }
                else { char nb[64]; ab_format_number(ab_val_to_double(st, &v), v.type, nb, sizeof(nb)); emit_str(st, fnum, nb); }
            } else if (v.type == AB_TYPE_STR) {
                emit_out(st, fnum, v.v.s.data, v.v.s.len);
            } else {
                char nb[64]; double dv = ab_val_to_double(st, &v);
                ab_format_number(dv, v.type, nb, sizeof(nb));
                if (dv >= 0.0) emit_str(st, fnum, " ");
                emit_str(st, fnum, nb);
                emit_str(st, fnum, " ");
            }
            ab_val_free(&v); first = 0;
        }
        p = ab_skip_ws(p);
    }
    if (ufmt && ufmt[upos]) { emit_str(st, fnum, ufmt + upos); }
    free(ufmt);
    if (!suppress_nl) emit_str(st, fnum, "\n");
    *pp = p;
    return 0;
}

static int run_loop(AbState *st, int stop_call_sp);

static int push_call(AbState *st, AbSubDef *sub, const char **pp, int is_expr)
{
    AbValue arg_vals[AB_MAX_PARAMS];
    AbVar *caller_var[AB_MAX_PARAMS];
    void  *caller_ptr[AB_MAX_PARAMS];
    int has_ref[AB_MAX_PARAMS];
    int na = 0, i;
    const char *p = ab_skip_ws(*pp);
    int has_paren = (*p == '(');
    if (has_paren) p++;

    memset(has_ref, 0, sizeof(has_ref));
    memset(caller_var, 0, sizeof(caller_var));
    memset(caller_ptr, 0, sizeof(caller_ptr));

    p = ab_skip_ws(p);
    if (*p && *p != ')' && *p != ':' && *p != '\'') {
        for (;;) {
            if (na >= AB_MAX_PARAMS) { ab_raise_error(st, AB_ERR_ARG_COUNT); return -1; }
            const char *save = p;
            char id[64]; AbType vt; const char *af;
            if (ab_parse_ident(p, id, sizeof(id), &vt, &af)) {
                const char *na_ch = ab_skip_ws(af);
                if (*na_ch == ',' || *na_ch == ')' || *na_ch == '\0' || *na_ch == ':' || *na_ch == '\'') {
                    AbVar *cv = ab_var_find_scoped(st, id, 0);
                    if (cv) {
                        caller_var[na] = cv;
                        caller_ptr[na] = &cv->scalar;
                        has_ref[na] = 1;
                    }
                }
            }
            p = save;
            if (ab_eval_expr(st, &p, &arg_vals[na]) < 0) {
                while (na > 0) ab_val_free(&arg_vals[--na]);
                return -1;
            }
            na++;
            p = ab_skip_ws(p);
            if (*p == ',') { p++; continue; }
            break;
        }
    }
    if (has_paren) {
        p = ab_skip_ws(p);
        if (*p == ')') p++;
    }
    *pp = p;

    if (na != sub->num_params) {
        while (na > 0) ab_val_free(&arg_vals[--na]);
        ab_raise_error(st, AB_ERR_ARG_COUNT);
        return -1;
    }
    if (st->call_sp >= AB_MAX_CALLS) {
        while (na > 0) ab_val_free(&arg_vals[--na]);
        ab_raise_error(st, AB_ERR_OUT_OF_MEMORY);
        return -1;
    }
    {
        AbCallFrame *fr = &st->call_stack[st->call_sp++];
        memset(fr, 0, sizeof(*fr));
        fr->sub = sub;
        fr->ret_line = st->cur_line_idx;
        fr->ret_off = st->next_stmt_off;
        fr->active_gosub_sp = st->gosub_sp;
        fr->active_for_sp = st->for_sp;
        fr->active_while_sp = st->while_sp;
        fr->active_do_sp = st->do_sp;
        fr->active_sel_sp = st->select_sp;
        fr->is_expr_call = is_expr;
        fr->func_ret = (sub->ret_type == AB_TYPE_STR) ? ab_val_str("", 0) : ab_val_dbl(0.0);

        for (i = 0; i < na; ++i) {
            AbVar *lv = ab_var_create_local(st, sub->params[i], sub->param_types[i]);
            ab_assign_value(st, lv, &lv->scalar, &arg_vals[i]);
            ab_val_free(&arg_vals[i]);
            if (has_ref[i]) {
                fr->ref_local[fr->num_refs] = lv;
                fr->ref_caller_var[fr->num_refs] = caller_var[i];
                fr->ref_caller_ptr[fr->num_refs] = caller_ptr[i];
                fr->num_refs++;
            }
        }
    }
    return 0;
}

static void pop_call(AbState *st, AbValue *out_func_ret)
{
    AbCallFrame *fr;
    int i;
    if (st->call_sp <= 0) return;
    fr = &st->call_stack[st->call_sp - 1];
    /* Write back pass-by-reference scalar parameters */
    for (i = 0; i < fr->num_refs; ++i) {
        AbValue val = ab_read_elem(fr->ref_local[i], &fr->ref_local[i]->scalar);
        ab_assign_value(st, fr->ref_caller_var[i], fr->ref_caller_ptr[i], &val);
        ab_val_free(&val);
    }
    if (out_func_ret) {
        *out_func_ret = fr->func_ret;
    } else {
        ab_val_free(&fr->func_ret);
    }
    st->gosub_sp = fr->active_gosub_sp;
    st->for_sp = fr->active_for_sp;
    st->while_sp = fr->active_while_sp;
    st->do_sp = fr->active_do_sp;
    st->select_sp = fr->active_sel_sp;
    ab_vars_free_list(fr->locals);
    fr->locals = NULL;
    st->next_line_idx = fr->ret_line;
    st->next_stmt_off = fr->ret_off;
    st->call_sp--;
}

int ab_invoke_function(AbState *st, AbSubDef *fn, const char **pp, AbValue *out)
{
    int saved_line = st->cur_line_idx;
    size_t saved_off = st->cur_stmt_off;
    int saved_next_line = st->next_line_idx;
    size_t saved_next_off = st->next_stmt_off;
    int saved_jump = st->jump_taken;
    int saved_running = st->running;
    int target_sp = st->call_sp;

    if (push_call(st, fn, pp, 1) < 0) return -1;
    st->cur_line_idx = fn->start_line + 1;
    st->cur_stmt_off = 0;
    st->jump_taken = 0;
    st->running = 1;
    run_loop(st, target_sp);
    if (st->call_sp > target_sp) {
        pop_call(st, out);
    } else {
        *out = ab_val_dbl(0.0);
    }
    st->cur_line_idx = saved_line;
    st->cur_stmt_off = saved_off;
    st->next_line_idx = saved_next_line;
    st->next_stmt_off = saved_next_off;
    st->jump_taken = saved_jump;
    st->running = saved_running;
    return st->err_trapped ? -1 : 0;
}

static int find_matching_block_if(const AbState *st, int start_li, int stop_at_else, int *out_type)
{
    int depth = 0;
    size_t i;
    for (i = (size_t)start_li + 1; i < st->line_count; ++i) {
        const char *p = ab_skip_ws(st->lines[i].text + st->lines[i].body_off);
        const char *af;
        if (ab_is_kw(p, "IF", &af)) {
            /* Only count multi-line block IF (ends with THEN) */
            const char *t = af;
            while (*t) {
                if (ab_is_kw(t, "THEN", &t)) {
                    const char *rem = ab_skip_ws(t);
                    if (*rem == '\0' || *rem == '\'') depth++;
                    break;
                }
                t++;
            }
        } else if (ab_is_kw(p, "END", &af) && ab_peek_kw(af, "IF")) {
            if (depth == 0) { if (out_type) *out_type = 0; return (int)i; }
            depth--;
        } else if (depth == 0 && stop_at_else) {
            if (ab_is_kw(p, "ELSEIF", &af)) { if (out_type) *out_type = 2; return (int)i; }
            if (ab_is_kw(p, "ELSE", &af)) { if (out_type) *out_type = 1; return (int)i; }
        }
    }
    return -1;
}

static int find_end_select(const AbState *st, int start_li)
{
    int depth = 0;
    size_t i;
    for (i = (size_t)start_li + 1; i < st->line_count; ++i) {
        const char *p = ab_skip_ws(st->lines[i].text + st->lines[i].body_off);
        const char *af;
        if (ab_is_kw(p, "SELECT", &af) && ab_peek_kw(af, "CASE")) depth++;
        else if (ab_is_kw(p, "END", &af) && ab_peek_kw(af, "SELECT")) {
            if (depth == 0) return (int)i;
            depth--;
        }
    }
    return -1;
}

static int find_next_case(const AbState *st, int start_li, int end_sel)
{
    int depth = 0, i;
    for (i = start_li + 1; i < end_sel; ++i) {
        const char *p = ab_skip_ws(st->lines[i].text + st->lines[i].body_off);
        const char *af;
        if (ab_is_kw(p, "SELECT", &af) && ab_peek_kw(af, "CASE")) depth++;
        else if (ab_is_kw(p, "END", &af) && ab_peek_kw(af, "SELECT")) depth--;
        else if (depth == 0 && ab_is_kw(p, "CASE", &af)) return i;
    }
    return end_sel;
}

static int case_matches(AbState *st, const AbValue *sel, const char *p)
{
    p = ab_skip_ws(p);
    if (ab_peek_kw(p, "ELSE")) return 1;
    while (*p && *p != ':' && *p != '\'') {
        if (ab_is_kw(p, "IS", &p)) {
            int op = 0;
            p = ab_skip_ws(p);
            if (p[0]=='<'&&p[1]=='=') { op=5; p+=2; }
            else if (p[0]=='>'&&p[1]=='=') { op=6; p+=2; }
            else if (p[0]=='<'&&p[1]=='>') { op=2; p+=2; }
            else if (*p=='=') { op=1; p++; }
            else if (*p=='<') { op=3; p++; }
            else if (*p=='>') { op=4; p++; }
            AbValue v;
            if (ab_eval_expr(st, &p, &v) < 0) return 0;
            int cmp = 0;
            if (sel->type == AB_TYPE_STR && v.type == AB_TYPE_STR) cmp = strcmp(sel->v.s.data, v.v.s.data);
            else { double a = ab_val_to_double(st, sel), b = ab_val_to_double(st, &v); cmp = a<b?-1:(a>b?1:0); }
            ab_val_free(&v);
            if ((op==1&&cmp==0)||(op==2&&cmp!=0)||(op==3&&cmp<0)||(op==4&&cmp>0)||(op==5&&cmp<=0)||(op==6&&cmp>=0)) return 1;
        } else {
            AbValue v1;
            if (ab_eval_expr(st, &p, &v1) < 0) return 0;
            if (ab_is_kw(p, "TO", &p)) {
                AbValue v2;
                if (ab_eval_expr(st, &p, &v2) < 0) { ab_val_free(&v1); return 0; }
                int ok = 0;
                if (sel->type == AB_TYPE_STR && v1.type == AB_TYPE_STR && v2.type == AB_TYPE_STR)
                    ok = (strcmp(sel->v.s.data, v1.v.s.data) >= 0 && strcmp(sel->v.s.data, v2.v.s.data) <= 0);
                else {
                    double s = ab_val_to_double(st, sel), a = ab_val_to_double(st, &v1), b = ab_val_to_double(st, &v2);
                    ok = (s >= a && s <= b);
                }
                ab_val_free(&v1); ab_val_free(&v2);
                if (ok) return 1;
            } else {
                int eq = 0;
                if (sel->type == AB_TYPE_STR && v1.type == AB_TYPE_STR) eq = strcmp(sel->v.s.data, v1.v.s.data) == 0;
                else eq = ab_fabs(ab_val_to_double(st, sel) - ab_val_to_double(st, &v1)) < 1e-12;
                ab_val_free(&v1);
                if (eq) return 1;
            }
        }
        p = ab_skip_ws(p);
        if (*p == ',') p++;
        else break;
    }
    return 0;
}

static int exec_gfx_stmt(AbState *st, const char *kw, const char **pp)
{
    const char *p = ab_skip_ws(*pp);

    if (strcmp(kw, "SCREEN") == 0) {
        int32_t id = 1, w = 320, h = 256, d = 4, mode = 0;
        if (ab_is_kw(p, "CLOSE", &p)) {
            if (st->gfx && st->gfx->open && !st->gfx->is_ide) gfx_plat_close(st->gfx);
            *pp = ab_find_stmt_end(p); return 0;
        }
        if (ab_eval_lng(st, &p, &id) < 0) return -1;
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (ab_eval_lng(st, &p, &w) < 0) return -1; }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (ab_eval_lng(st, &p, &h) < 0) return -1; }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (ab_eval_lng(st, &p, &d) < 0) return -1; }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (ab_eval_lng(st, &p, &mode) < 0) return -1; }
        (void)id; (void)mode;
        if (w < 320) w = 320;
        if (h < 200) h = 200;
        if (d < 1) d = 1;
        if (d > 8) d = 8;
        st->gfx_req_w = w; st->gfx_req_h = h; st->gfx_req_d = d;
        if (st->gfx && st->gfx->open && !st->gfx->is_ide) {
            gfx_plat_close(st->gfx);
            gfx_resize(st->gfx, w, h, d);
        }
        if (ab_ensure_gfx(st, 1) < 0) return -1;
        gfx_reset_state(st->gfx);
        gfx_clear(st->gfx, 0);
        gfx_plat_sync_palette(st->gfx);
        gfx_mark_dirty(st->gfx, 1);
        *pp = p; return 0;
    }

    if (ab_ensure_gfx(st, 0) < 0) return -1;

    if (strcmp(kw, "WINDOW") == 0) {
        if (ab_is_kw(p, "CLOSE", &p)) { int32_t id; if (ab_eval_lng(st, &p, &id) < 0) return -1; gfx_close_window(st->gfx, id); *pp = p; return 0; }
        if (ab_is_kw(p, "OUTPUT", &p)) { int32_t id; if (ab_eval_lng(st, &p, &id) < 0) return -1; st->gfx->active_win = (id > 0 && id < GFX_MAX_WINDOWS && st->gfx->windows[id].active) ? id : 0; *pp = p; return 0; }
        int32_t id = 1, x1 = 0, y1 = 0, x2 = st->gfx->width - 1, y2 = st->gfx->height - 1;
        char *title = NULL; uint16_t tl = 0;
        if (ab_eval_lng(st, &p, &id) < 0) return -1;
        if (*ab_skip_ws(p) == ',') {
            p = ab_skip_ws(p) + 1;
            if (*ab_skip_ws(p) != ',') { if (ab_eval_str(st, &p, &title, &tl) < 0) return -1; }
        }
        if (*ab_skip_ws(p) == ',') {
            p = ab_skip_ws(p) + 1;
            if (*ab_skip_ws(p) == '(') {
                parse_pair(st, &p, &x1, &y1, 0, 0, 0);
                if (*ab_skip_ws(p) == '-') { p = ab_skip_ws(p) + 1; parse_pair(st, &p, &x2, &y2, 0, 0, 0); }
            }
        }
        p = ab_find_stmt_end(p);
        gfx_open_window(st->gfx, id, x1, y1, x2, y2, title ? title : "");
        free(title);
        gfx_mark_dirty(st->gfx, 1);
    } else if (strcmp(kw, "PALETTE") == 0) {
        int32_t reg; double r, g, b;
        if (ab_eval_lng(st, &p, &reg) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1; if (ab_eval_num(st, &p, &r) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1; if (ab_eval_num(st, &p, &g) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1; if (ab_eval_num(st, &p, &b) < 0) return -1;
        gfx_set_palette_f(st->gfx, reg, r, g, b);
        gfx_plat_sync_palette(st->gfx);
    } else if (strcmp(kw, "COLOR") == 0) {
        if (*p && *p != ',' && *p != ':' && *p != '\'') { int32_t fg; if (ab_eval_lng(st, &p, &fg) < 0) return -1; st->gfx->fg_pen = fg & 0xff; }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; int32_t bg; if (ab_eval_lng(st, &p, &bg) < 0) return -1; st->gfx->bg_pen = bg & 0xff; }
    } else if (strcmp(kw, "PSET") == 0 || strcmp(kw, "PRESET") == 0) {
        int is_pre = (kw[1] == 'R');
        int is_step = ab_is_kw(p, "STEP", &p);
        int32_t x, y, c = is_pre ? st->gfx->bg_pen : st->gfx->fg_pen;
        if (parse_pair(st, &p, &x, &y, is_step, st->gfx->cur_x, st->gfx->cur_y) < 0) return -1;
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (ab_eval_lng(st, &p, &c) < 0) return -1; }
        gfx_pset(st->gfx, x, y, c);
        st->gfx->cur_x = x; st->gfx->cur_y = y;
        gfx_mark_dirty(st->gfx, 0);
    } else if (strcmp(kw, "LINE") == 0) {
        int32_t x1 = st->gfx->cur_x, y1 = st->gfx->cur_y, x2, y2, c = st->gfx->fg_pen;
        int style = 0;
        p = ab_skip_ws(p);
        if (*p != '-') {
            int st1 = ab_is_kw(p, "STEP", &p);
            if (parse_pair(st, &p, &x1, &y1, st1, st->gfx->cur_x, st->gfx->cur_y) < 0) return -1;
        }
        p = ab_skip_ws(p);
        if (*p != '-') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p + 1);
        {
            int st2 = ab_is_kw(p, "STEP", &p);
            if (parse_pair(st, &p, &x2, &y2, st2, x1, y1) < 0) return -1;
        }
        if (*ab_skip_ws(p) == ',') {
            p = ab_skip_ws(p) + 1;
            if (*ab_skip_ws(p) != ',' && *ab_skip_ws(p) != '\0' && *ab_skip_ws(p) != ':') {
                if (ab_eval_lng(st, &p, &c) < 0) return -1;
            }
        }
        if (*ab_skip_ws(p) == ',') {
            p = ab_skip_ws(p) + 1;
            if (ab_is_kw(p, "BF", &p)) style = 2;
            else if (ab_is_kw(p, "B", &p)) style = 1;
        }
        gfx_line(st->gfx, x1, y1, x2, y2, c, style);
        st->gfx->cur_x = x2; st->gfx->cur_y = y2;
        gfx_mark_dirty(st->gfx, style == 2 ? 1 : 0);
    } else if (strcmp(kw, "CIRCLE") == 0) {
        int is_step = ab_is_kw(p, "STEP", &p);
        int32_t cx, cy, r, c = st->gfx->fg_pen;
        double start = 0.0, end = AB_TWO_PI, asp = 1.0;
        if (parse_pair(st, &p, &cx, &cy, is_step, st->gfx->cur_x, st->gfx->cur_y) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1; if (ab_eval_lng(st, &p, &r) < 0) return -1;
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (*ab_skip_ws(p) != ',') ab_eval_lng(st, &p, &c); }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (*ab_skip_ws(p) != ',') ab_eval_num(st, &p, &start); }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (*ab_skip_ws(p) != ',') ab_eval_num(st, &p, &end); }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; ab_eval_num(st, &p, &asp); }
        gfx_circle(st->gfx, cx, cy, r, c, start, end, asp);
        st->gfx->cur_x = cx; st->gfx->cur_y = cy;
        gfx_mark_dirty(st->gfx, 1);
    } else if (strcmp(kw, "PAINT") == 0) {
        int is_step = ab_is_kw(p, "STEP", &p);
        int32_t x, y, fc = st->gfx->fg_pen, bc = -1;
        if (parse_pair(st, &p, &x, &y, is_step, st->gfx->cur_x, st->gfx->cur_y) < 0) return -1;
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; if (*ab_skip_ws(p) != ',') ab_eval_lng(st, &p, &fc); }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; ab_eval_lng(st, &p, &bc); }
        gfx_paint(st->gfx, x, y, fc, bc);
        gfx_mark_dirty(st->gfx, 1);
    } else if (strcmp(kw, "AREA") == 0) {
        int is_step = ab_is_kw(p, "STEP", &p);
        int32_t x, y;
        if (parse_pair(st, &p, &x, &y, is_step, st->gfx->cur_x, st->gfx->cur_y) < 0) return -1;
        gfx_area_add(st->gfx, x, y);
        st->gfx->cur_x = x; st->gfx->cur_y = y;
    } else if (strcmp(kw, "AREAFILL") == 0) {
        int32_t mode = 0;
        if (*p && *p != ':' && *p != '\'') ab_eval_lng(st, &p, &mode);
        gfx_area_fill(st->gfx, mode);
        gfx_mark_dirty(st->gfx, 1);
    } else if (strcmp(kw, "PATTERN") == 0) {
        if (*p && *p != ',' && *p != ':' && *p != '\'') {
            int32_t lp; if (ab_eval_lng(st, &p, &lp) < 0) return -1;
            st->gfx->line_pat = (uint16_t)(lp & 0xffff);
        }
        if (*ab_skip_ws(p) == ',') {
            AbVar *arr; void *e; int w = 0; size_t i;
            p = ab_skip_ws(p) + 1;
            if (parse_lvalue(st, &p, &arr, &e, &w) < 0) return -1;
            if (arr && arr->is_array && arr->type == AB_TYPE_INT) {
                int nr = arr->total_elems < 16 ? (int)arr->total_elems : 16;
                st->gfx->area_pat_rows = nr;
                for (i = 0; i < (size_t)nr; ++i) st->gfx->area_pat[i] = (uint16_t)((int16_t*)arr->arr_data)[i];
            }
        }
    } else if (strcmp(kw, "SCROLL") == 0) {
        int32_t x1, y1, x2, y2, dx, dy;
        if (parse_pair(st, &p, &x1, &y1, 0, 0, 0) < 0) return -1;
        if (*ab_skip_ws(p) != '-') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_pair(st, &p, &x2, &y2, 0, 0, 0) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1; if (ab_eval_lng(st, &p, &dx) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1; if (ab_eval_lng(st, &p, &dy) < 0) return -1;
        gfx_scroll(st->gfx, x1, y1, x2, y2, dx, dy);
        gfx_mark_dirty(st->gfx, 1);
    } else if (strcmp(kw, "CLS") == 0) {
        gfx_clear_win(st->gfx, st->gfx->bg_pen);
        gfx_mark_dirty(st->gfx, 1);
    } else if (strcmp(kw, "LOCATE") == 0) {
        if (*p && *p != ',' && *p != ':' && *p != '\'') { int32_t r; if (ab_eval_lng(st, &p, &r) < 0) return -1; st->gfx->text_row = r > 0 ? r - 1 : 0; }
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; int32_t c; if (ab_eval_lng(st, &p, &c) < 0) return -1; st->gfx->text_col = c > 0 ? c - 1 : 0; }
    } else if (strcmp(kw, "GET") == 0) {
        int32_t x1, y1, x2, y2; AbVar *arr; int err = 0;
        if (parse_pair(st, &p, &x1, &y1, 0, 0, 0) < 0) return -1;
        if (*ab_skip_ws(p) != '-') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_pair(st, &p, &x2, &y2, 0, 0, 0) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_array_ref(st, &p, &arr) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT) { ab_raise_error(st, AB_ERR_TYPE_MISMATCH); return -1; }
        gfx_get_bob(st->gfx, x1, y1, x2, y2, (int16_t *)arr->arr_data, arr->total_elems, &err);
        if (err) { ab_raise_error(st, AB_ERR_SUBSCRIPT); return -1; }
    } else if (strcmp(kw, "PUT") == 0) {
        int is_step = ab_is_kw(p, "STEP", &p);
        int32_t x, y; AbVar *arr; int mode = 4 /* XOR default */, err = 0;
        if (parse_pair(st, &p, &x, &y, is_step, st->gfx->cur_x, st->gfx->cur_y) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_array_ref(st, &p, &arr) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT) { ab_raise_error(st, AB_ERR_TYPE_MISMATCH); return -1; }
        if (*ab_skip_ws(p) == ',') {
            p = ab_skip_ws(p) + 1;
            if (ab_is_kw(p, "PSET", &p)) mode = 0;
            else if (ab_is_kw(p, "PRESET", &p)) mode = 1;
            else if (ab_is_kw(p, "AND", &p)) mode = 2;
            else if (ab_is_kw(p, "OR", &p)) mode = 3;
            else if (ab_is_kw(p, "XOR", &p)) mode = 4;
        }
        gfx_put_bob(st->gfx, x, y, (const int16_t *)arr->arr_data, arr->total_elems, mode, &err);
        if (err) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; }
        gfx_mark_dirty(st->gfx, 1);
    }

    *pp = p;
    return 0;
}

static int exec_object_stmt(AbState *st, const char *kw, const char **pp)
{
    const char *p = ab_skip_ws(*pp);
    int32_t id = 1;
    if (ab_ensure_gfx(st, 0) < 0) return -1;
    if (strcmp(kw, "OBJECT.START") == 0 || strcmp(kw, "OBJECT.STOP") == 0) {
        int go = (kw[9] == 'A');
        int i;
        for (i = 1; i < GFX_MAX_OBJECTS; ++i) st->gfx->objects[i].moving = go;
        gfx_objects_step(st->gfx, 1.0);
        gfx_mark_dirty(st->gfx, 1);
        *pp = p; return 0;
    }
    if (ab_eval_lng(st, &p, &id) < 0) return -1;
    if (id < 1 || id >= GFX_MAX_OBJECTS) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; }
    GfxObject *o = &st->gfx->objects[id];

    if (strcmp(kw, "OBJECT.SHAPE") == 0) {
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        AbVar *arr;
        if (parse_array_ref(st, &p, &arr) < 0) return -1;
        if (arr && arr->is_array && arr->type == AB_TYPE_INT && arr->total_elems >= 4) {
            int16_t *d = (int16_t *)arr->arr_data;
            int bw = d[0], bh = d[1], i;
            if (bw > 0 && bh > 0 && arr->total_elems >= (size_t)(4 + bw * bh)) {
                free(o->pixels);
                o->pixels = (uint8_t *)malloc((size_t)bw * (size_t)bh);
                for (i = 0; i < bw * bh; ++i) o->pixels[i] = (uint8_t)(d[4 + i] & 0xff);
                o->w = bw; o->h = bh; o->active = 1;
            }
        }
    } else if (strcmp(kw, "OBJECT.X") == 0) { if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p)+1; ab_eval_num(st, &p, &o->x); }
    else if (strcmp(kw, "OBJECT.Y") == 0)   { if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p)+1; ab_eval_num(st, &p, &o->y); }
    else if (strcmp(kw, "OBJECT.VX") == 0)  { if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p)+1; ab_eval_num(st, &p, &o->vx); }
    else if (strcmp(kw, "OBJECT.VY") == 0)  { if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p)+1; ab_eval_num(st, &p, &o->vy); }
    else if (strcmp(kw, "OBJECT.AX") == 0)  { if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p)+1; ab_eval_num(st, &p, &o->ax); }
    else if (strcmp(kw, "OBJECT.AY") == 0)  { if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p)+1; ab_eval_num(st, &p, &o->ay); }
    else if (strcmp(kw, "OBJECT.ON") == 0)  { o->visible = 1; gfx_objects_step(st->gfx, 0.0); gfx_mark_dirty(st->gfx, 1); }
    else if (strcmp(kw, "OBJECT.OFF") == 0) { o->visible = 0; gfx_objects_step(st->gfx, 0.0); gfx_mark_dirty(st->gfx, 1); }
    else if (strcmp(kw, "OBJECT.CLOSE") == 0) { free(o->pixels); free(o->bg_save); memset(o, 0, sizeof(*o)); }
    else p = ab_find_stmt_end(p);

    *pp = p;
    return 0;
}

static int exec_stmt(AbState *st, const char *text, size_t off, size_t *out_next, int *out_done)
{
    const char *p = ab_skip_ws(text + off);
    const char *af = NULL;
    if (out_done) *out_done = 0;
    if (*p == '\0' || *p == '\'') {
        if (out_done) *out_done = 1;
        if (out_next) *out_next = strlen(text);
        return 0;
    }
    if (*p == ':') { if (out_next) *out_next = (size_t)(p + 1 - text); return 0; }

    st->cur_stmt_off = (size_t)(p - text);
    {
        const char *se = ab_find_stmt_end(p);
        st->next_stmt_off = (*se == ':') ? (size_t)(se + 1 - text) : (size_t)(se - text);
        if (out_next) *out_next = st->next_stmt_off;
    }

    if (ab_is_kw(p, "REM", &af)) { if (out_done) *out_done = 1; if (out_next) *out_next = strlen(text); return 0; }

    /* SUB / FUNCTION declarations skipped during top-level flow */
    if (ab_is_kw(p, "SUB", &af) || ab_is_kw(p, "FUNCTION", &af)) {
        char sname[64]; AbType stype;
        if (ab_parse_ident(af, sname, sizeof(sname), &stype, &af)) {
            AbSubDef *def = ab_sub_find(st, sname);
            if (def && def->start_line == st->cur_line_idx) {
                st->next_line_idx = def->end_line + 1;
                st->next_stmt_off = 0;
                st->jump_taken = 1;
                return 0;
            }
        }
        if (out_done) *out_done = 1;
        return 0;
    }
    if (ab_is_kw(p, "DECLARE", &af)) { if (out_done) *out_done = 1; return 0; }

    if (ab_is_kw(p, "END", &af)) {
        af = ab_skip_ws(af);
        if (ab_is_kw(af, "SUB", &af) || ab_is_kw(af, "FUNCTION", &af)) {
            if (st->call_sp > 0) {
                if (st->call_stack[st->call_sp - 1].is_expr_call) {
                    st->running = 0;
                    return 0;
                }
                pop_call(st, NULL);
                st->jump_taken = 1;
                return 0;
            }
            if (out_done) *out_done = 1;
            return 0;
        }
        if (ab_is_kw(af, "IF", &af)) { p = af; goto stmt_done; }
        if (ab_is_kw(af, "SELECT", &af)) {
            if (st->select_sp > 0) { st->select_sp--; ab_val_free(&st->select_stack[st->select_sp].expr_val); }
            p = af; goto stmt_done;
        }
        st->running = 0; st->paused = 0; ab_files_close_all(st);
        if (out_done) *out_done = 1;
        return 0;
    }

    if (ab_is_kw(p, "EXIT", &af)) {
        if (ab_is_kw(af, "SUB", &af) || ab_is_kw(af, "FUNCTION", &af)) {
            if (st->call_sp > 0) {
                if (st->call_stack[st->call_sp - 1].is_expr_call) {
                    st->running = 0;
                    return 0;
                }
                pop_call(st, NULL);
                st->jump_taken = 1;
                return 0;
            }
        } else if (ab_is_kw(af, "FOR", &af) && st->for_sp > 0) {
            int depth = 1, li = st->cur_line_idx; size_t so = st->next_stmt_off;
            st->for_sp--;
            while ((size_t)li < st->line_count) {
                const char *q = st->lines[li].text + so;
                while (*q) {
                    const char *qa; q = ab_skip_ws(q);
                    if (ab_is_kw(q, "FOR", &qa)) depth++;
                    else if (ab_is_kw(q, "NEXT", &qa)) { depth--; if (depth == 0) { const char *se = ab_find_stmt_end(qa); st->next_line_idx = li; st->next_stmt_off = (*se==':')?(size_t)(se+1-st->lines[li].text):(size_t)(se-st->lines[li].text); st->jump_taken = 1; return 0; } }
                    q = ab_find_stmt_end(q); if (*q == ':') q++;
                }
                li++; so = 0;
            }
        } else if (ab_is_kw(af, "DO", &af) && st->do_sp > 0) {
            int depth = 1, li = st->cur_line_idx; size_t so = st->next_stmt_off;
            st->do_sp--;
            while ((size_t)li < st->line_count) {
                const char *q = st->lines[li].text + so;
                while (*q) {
                    const char *qa; q = ab_skip_ws(q);
                    if (ab_is_kw(q, "DO", &qa)) depth++;
                    else if (ab_is_kw(q, "LOOP", &qa)) { depth--; if (depth == 0) { const char *se = ab_find_stmt_end(qa); st->next_line_idx = li; st->next_stmt_off = (*se==':')?(size_t)(se+1-st->lines[li].text):(size_t)(se-st->lines[li].text); st->jump_taken = 1; return 0; } }
                    q = ab_find_stmt_end(q); if (*q == ':') q++;
                }
                li++; so = 0;
            }
        } else if (ab_is_kw(af, "WHILE", &af) && st->while_sp > 0) {
            int depth = 1, li = st->cur_line_idx; size_t so = st->next_stmt_off;
            st->while_sp--;
            while ((size_t)li < st->line_count) {
                const char *q = st->lines[li].text + so;
                while (*q) {
                    const char *qa; q = ab_skip_ws(q);
                    if (ab_is_kw(q, "WHILE", &qa)) depth++;
                    else if (ab_is_kw(q, "WEND", &qa)) { depth--; if (depth == 0) { const char *se = ab_find_stmt_end(qa); st->next_line_idx = li; st->next_stmt_off = (*se==':')?(size_t)(se+1-st->lines[li].text):(size_t)(se-st->lines[li].text); st->jump_taken = 1; return 0; } }
                    q = ab_find_stmt_end(q); if (*q == ':') q++;
                }
                li++; so = 0;
            }
        }
        return 0;
    }

    if (ab_is_kw(p, "CALL", &af)) {
        char sname[64]; AbType stype;
        if (!ab_parse_ident(af, sname, sizeof(sname), &stype, &af)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        AbSubDef *sub = ab_sub_find(st, sname);
        if (!sub) { ab_raise_error(st, AB_ERR_UNDEF_SUB); return -1; }
        if (push_call(st, sub, &af, 0) < 0) return -1;
        st->call_stack[st->call_sp - 1].ret_off = (size_t)(ab_find_stmt_end(af) - text);
        if (*ab_find_stmt_end(af) == ':') st->call_stack[st->call_sp - 1].ret_off++;
        st->next_line_idx = sub->start_line + 1;
        st->next_stmt_off = 0;
        st->jump_taken = 1;
        return 0;
    }

    if (ab_is_kw(p, "SELECT", &af) && ab_is_kw(af, "CASE", &af)) {
        AbValue v;
        if (ab_eval_expr(st, &af, &v) < 0) return -1;
        int end_sel = find_end_select(st, st->cur_line_idx);
        if (end_sel < 0) { ab_val_free(&v); ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        if (st->select_sp >= AB_MAX_SELECT) { ab_val_free(&v); ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
        st->select_stack[st->select_sp].expr_val = v;
        st->select_stack[st->select_sp].matched = 0;
        st->select_stack[st->select_sp].end_line = end_sel;
        st->select_sp++;
        st->next_line_idx = find_next_case(st, st->cur_line_idx, end_sel);
        st->next_stmt_off = 0;
        st->jump_taken = 1;
        return 0;
    }
    if (ab_is_kw(p, "CASE", &af)) {
        if (st->select_sp <= 0) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        AbSelectFrame *sf = &st->select_stack[st->select_sp - 1];
        if (sf->matched) {
            st->next_line_idx = sf->end_line;
            st->next_stmt_off = 0;
            st->jump_taken = 1;
            return 0;
        }
        if (case_matches(st, &sf->expr_val, af)) {
            sf->matched = 1;
            if (out_done) *out_done = 1;
            return 0;
        }
        st->next_line_idx = find_next_case(st, st->cur_line_idx, sf->end_line);
        st->next_stmt_off = 0;
        st->jump_taken = 1;
        return 0;
    }

    if (ab_is_kw(p, "IF", &af)) {
        double cond; p = af;
        if (ab_eval_num(st, &p, &cond) < 0) return -1;
        if (!ab_is_kw(p, "THEN", &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p);
        /* Multi-line block IF */
        if (*p == '\0' || *p == '\'') {
            if (cond != 0.0) { if (out_done) *out_done = 1; return 0; }
            int btype = 0, tgt = find_matching_block_if(st, st->cur_line_idx, 1, &btype);
            if (tgt < 0) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
            st->next_line_idx = tgt + (btype == 2 ? 0 : 1);
            if (btype == 2) {
                /* Evaluate ELSEIF at tgt directly by jumping to line with special flag?
                 * Simpler: strip ELSEIF and treat line body as IF condition! */
                const char *el = ab_skip_ws(st->lines[tgt].text + st->lines[tgt].body_off);
                if (ab_is_kw(el, "ELSEIF", &el)) {
                    double c2;
                    if (ab_eval_num(st, &el, &c2) < 0) return -1;
                    if (c2 != 0.0) { st->next_line_idx = tgt + 1; }
                    else {
                        while (c2 == 0.0) {
                            int bt2 = 0, t2 = find_matching_block_if(st, tgt, 1, &bt2);
                            if (t2 < 0) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
                            tgt = t2;
                            if (bt2 == 2) {
                                el = ab_skip_ws(st->lines[tgt].text + st->lines[tgt].body_off);
                                ab_is_kw(el, "ELSEIF", &el);
                                if (ab_eval_num(st, &el, &c2) < 0) return -1;
                                if (c2 != 0.0) { st->next_line_idx = tgt + 1; break; }
                            } else {
                                st->next_line_idx = tgt + 1;
                                break;
                            }
                        }
                    }
                }
            }
            st->next_stmt_off = 0;
            st->jump_taken = 1;
            return 0;
        }
        /* Single-line IF */
        if (cond != 0.0) {
            char tgt[64]; const char *la;
            if (ab_parse_target(p, tgt, sizeof(tgt), &la) &&
                (*ab_skip_ws(la) == '\0' || *ab_skip_ws(la) == ':' || ab_peek_kw(la, "ELSE"))) {
                int idx = ab_prog_find_target(st, tgt);
                if (idx >= 0) { st->next_line_idx = idx; st->next_stmt_off = 0; st->jump_taken = 1; return 0; }
            }
            while (*p && *p != '\'' && !ab_peek_kw(p, "ELSE")) {
                int ld = 0; size_t nx = 0;
                if (exec_stmt(st, text, (size_t)(p - text), &nx, &ld) < 0) return -1;
                if (st->jump_taken || !st->running || ld) return 0;
                p = ab_skip_ws(text + nx);
            }
            if (out_done) *out_done = 1;
            return 0;
        } else {
            int in_q = 0, dep = 0;
            const char *q = p;
            while (*q) {
                if (in_q) { if (*q == '"') in_q = 0; q++; continue; }
                if (*q == '"') { in_q = 1; q++; continue; }
                if (ab_is_kw(q, "IF", &af)) { dep++; q = af; continue; }
                if (ab_is_kw(q, "ELSE", &af)) {
                    if (dep == 0) {
                        q = ab_skip_ws(af);
                        char tgt[64]; const char *la;
                        if (ab_parse_target(q, tgt, sizeof(tgt), &la) && (*ab_skip_ws(la) == '\0' || *ab_skip_ws(la) == ':')) {
                            int idx = ab_prog_find_target(st, tgt);
                            if (idx >= 0) { st->next_line_idx = idx; st->next_stmt_off = 0; st->jump_taken = 1; return 0; }
                        }
                        if (out_next) *out_next = (size_t)(q - text);
                        return 0;
                    }
                    dep--; q = af; continue;
                }
                q++;
            }
            if (out_done) *out_done = 1;
            return 0;
        }
    }

    if (ab_is_kw(p, "ELSE", &af) || ab_is_kw(p, "ELSEIF", &af)) {
        const char *rem = ab_skip_ws(af);
        if (*rem == '\0' || *rem == '\'' || ab_peek_kw(p, "ELSEIF")) {
            /* Block ELSE / ELSEIF reached after THEN executed -> skip to END IF */
            int tgt = find_matching_block_if(st, st->cur_line_idx, 0, NULL);
            if (tgt >= 0) { st->next_line_idx = tgt + 1; st->next_stmt_off = 0; st->jump_taken = 1; return 0; }
        }
        if (out_done) *out_done = 1;
        return 0;
    }

    if (ab_is_kw(p, "DO", &af)) {
        int skip = 0;
        size_t do_off = st->cur_stmt_off;
        p = ab_skip_ws(af);
        if (ab_is_kw(p, "WHILE", &p)) { double c; if (ab_eval_num(st, &p, &c) < 0) return -1; if (c == 0.0) skip = 1; }
        else if (ab_is_kw(p, "UNTIL", &p)) { double c; if (ab_eval_num(st, &p, &c) < 0) return -1; if (c != 0.0) skip = 1; }
        if (skip) {
            int depth = 1, li = st->cur_line_idx; size_t so = st->next_stmt_off;
            while ((size_t)li < st->line_count) {
                const char *q = st->lines[li].text + so;
                while (*q) {
                    const char *qa; q = ab_skip_ws(q);
                    if (ab_is_kw(q, "DO", &qa)) depth++;
                    else if (ab_is_kw(q, "LOOP", &qa)) { depth--; if (depth == 0) { const char *se = ab_find_stmt_end(qa); st->next_line_idx = li; st->next_stmt_off = (*se==':')?(size_t)(se+1-st->lines[li].text):(size_t)(se-st->lines[li].text); st->jump_taken = 1; return 0; } }
                    q = ab_find_stmt_end(q); if (*q == ':') q++;
                }
                li++; so = 0;
            }
            ab_raise_error(st, AB_ERR_SYNTAX); return -1;
        }
        if (st->do_sp == 0 || st->do_stack[st->do_sp - 1].line_idx != st->cur_line_idx || st->do_stack[st->do_sp - 1].stmt_off != do_off) {
            if (st->do_sp >= AB_MAX_DO) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
            st->do_stack[st->do_sp].line_idx = st->cur_line_idx;
            st->do_stack[st->do_sp].stmt_off = do_off;
            st->do_sp++;
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "LOOP", &af)) {
        int repeat = 1;
        p = ab_skip_ws(af);
        if (st->do_sp <= 0) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        if (ab_is_kw(p, "WHILE", &p)) { double c; if (ab_eval_num(st, &p, &c) < 0) return -1; repeat = (c != 0.0); }
        else if (ab_is_kw(p, "UNTIL", &p)) { double c; if (ab_eval_num(st, &p, &c) < 0) return -1; repeat = (c == 0.0); }
        if (repeat) {
            st->next_line_idx = st->do_stack[st->do_sp - 1].line_idx;
            st->next_stmt_off = st->do_stack[st->do_sp - 1].stmt_off;
            st->jump_taken = 1; return 0;
        }
        st->do_sp--;
        goto stmt_done;
    }

    if (ab_is_kw(p, "FOR", &af)) {
        AbVar *v; void *e; double s, lim, step = 1.0; AbValue sv; int fi;
        p = af;
        if (parse_lvalue(st, &p, &v, &e, NULL) < 0) return -1;
        if (*ab_skip_ws(p) != '=') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_num(st, &p, &s) < 0) return -1;
        if (!ab_is_kw(p, "TO", &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        if (ab_eval_num(st, &p, &lim) < 0) return -1;
        if (ab_is_kw(p, "STEP", &p)) if (ab_eval_num(st, &p, &step) < 0) return -1;
        sv = ab_val_dbl(s); ab_assign_value(st, v, e, &sv);
        for (fi = st->for_sp - 1; fi >= 0; --fi) if (st->for_stack[fi].var == v) { st->for_sp = fi; break; }
        if (st->for_sp >= AB_MAX_FOR) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
        {
            const char *se = ab_find_stmt_end(p);
            st->for_stack[st->for_sp].var = v;
            st->for_stack[st->for_sp].limit = lim;
            st->for_stack[st->for_sp].step = step;
            st->for_stack[st->for_sp].line_idx = st->cur_line_idx;
            st->for_stack[st->for_sp].stmt_off = (*se==':') ? (size_t)(se+1-text) : (size_t)(se-text);
            st->for_sp++;
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "NEXT", &af)) {
        p = ab_skip_ws(af);
        for (;;) {
            if (st->for_sp <= 0) { ab_raise_error(st, AB_ERR_NEXT_NO_FOR); return -1; }
            AbForFrame *fr = &st->for_stack[st->for_sp - 1];
            if (*p && *p != ':' && *p != '\'' && *p != ',') {
                char vn[64]; AbType vt; const char *va;
                if (ab_parse_ident(p, vn, sizeof(vn), &vt, &va)) {
                    while (st->for_sp > 0 && ab_str_icmp(st->for_stack[st->for_sp - 1].var->name, vn) != 0) st->for_sp--;
                    if (st->for_sp <= 0) { ab_raise_error(st, AB_ERR_NEXT_NO_FOR); return -1; }
                    fr = &st->for_stack[st->for_sp - 1]; p = va;
                }
            }
            AbValue cv = ab_read_elem(fr->var, &fr->var->scalar);
            double d = ab_val_to_double(st, &cv) + fr->step;
            AbValue nv = ab_val_dbl(d); ab_assign_value(st, fr->var, &fr->var->scalar, &nv);
            int done = (fr->step >= 0.0) ? (d > fr->limit + 1e-12) : (d < fr->limit - 1e-12);
            if (!done) { st->next_line_idx = fr->line_idx; st->next_stmt_off = fr->stmt_off; st->jump_taken = 1; return 0; }
            st->for_sp--;
            if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; continue; }
            break;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "WHILE", &af)) {
        double c; size_t woff = st->cur_stmt_off; p = af;
        if (ab_eval_num(st, &p, &c) < 0) return -1;
        if (c != 0.0) {
            if (st->while_sp == 0 || st->while_stack[st->while_sp-1].line_idx != st->cur_line_idx || st->while_stack[st->while_sp-1].stmt_off != woff) {
                if (st->while_sp >= AB_MAX_WHILE) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
                st->while_stack[st->while_sp].line_idx = st->cur_line_idx;
                st->while_stack[st->while_sp].stmt_off = woff;
                st->while_sp++;
            }
            goto stmt_done;
        }
        int depth = 1, li = st->cur_line_idx; size_t so = st->next_stmt_off;
        while ((size_t)li < st->line_count) {
            const char *q = st->lines[li].text + so;
            while (*q) {
                const char *qa; q = ab_skip_ws(q);
                if (ab_is_kw(q, "WHILE", &qa)) depth++;
                else if (ab_is_kw(q, "WEND", &qa)) { depth--; if (depth == 0) { const char *se = ab_find_stmt_end(qa); st->next_line_idx = li; st->next_stmt_off = (*se==':')?(size_t)(se+1-st->lines[li].text):(size_t)(se-st->lines[li].text); st->jump_taken = 1; return 0; } }
                q = ab_find_stmt_end(q); if (*q == ':') q++;
            }
            li++; so = 0;
        }
        ab_raise_error(st, AB_ERR_WHILE_NO_WEND); return -1;
    }
    if (ab_is_kw(p, "WEND", &af)) {
        if (st->while_sp <= 0) { ab_raise_error(st, AB_ERR_WEND_NO_WHILE); return -1; }
        st->next_line_idx = st->while_stack[st->while_sp-1].line_idx;
        st->next_stmt_off = st->while_stack[st->while_sp-1].stmt_off;
        st->jump_taken = 1; return 0;
    }

    if (ab_is_kw(p, "GOTO", &af)) {
        char tgt[64];
        if (!ab_parse_target(af, tgt, sizeof(tgt), &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        int idx = ab_prog_find_target(st, tgt);
        if (idx < 0) { ab_raise_error(st, AB_ERR_UNDEF_LABEL); return -1; }
        st->next_line_idx = idx; st->next_stmt_off = 0; st->jump_taken = 1; return 0;
    }
    if (ab_is_kw(p, "GOSUB", &af)) {
        char tgt[64];
        if (!ab_parse_target(af, tgt, sizeof(tgt), &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        int idx = ab_prog_find_target(st, tgt);
        if (idx < 0) { ab_raise_error(st, AB_ERR_UNDEF_LABEL); return -1; }
        if (st->gosub_sp >= AB_MAX_GOSUB) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
        const char *se = ab_find_stmt_end(p);
        st->gosub_stack[st->gosub_sp].line_idx = st->cur_line_idx;
        st->gosub_stack[st->gosub_sp].stmt_off = (*se==':') ? (size_t)(se+1-text) : (size_t)(se-text);
        st->gosub_sp++;
        st->next_line_idx = idx; st->next_stmt_off = 0; st->jump_taken = 1; return 0;
    }
    if (ab_is_kw(p, "RETURN", &af)) {
        if (st->gosub_sp <= 0) { ab_raise_error(st, AB_ERR_RETURN_NO_GOSUB); return -1; }
        st->gosub_sp--;
        char tgt[64];
        if (ab_parse_target(af, tgt, sizeof(tgt), &p)) {
            int idx = ab_prog_find_target(st, tgt);
            if (idx < 0) { ab_raise_error(st, AB_ERR_UNDEF_LABEL); return -1; }
            st->next_line_idx = idx; st->next_stmt_off = 0;
        } else {
            st->next_line_idx = st->gosub_stack[st->gosub_sp].line_idx;
            st->next_stmt_off = st->gosub_stack[st->gosub_sp].stmt_off;
        }
        st->jump_taken = 1; return 0;
    }

    if (ab_is_kw(p, "ON", &af)) {
        p = ab_skip_ws(af);
        if (ab_is_kw(p, "ERROR", &p) && ab_is_kw(p, "GOTO", &p)) {
            char tgt[64];
            if (ab_parse_target(p, tgt, sizeof(tgt), &p)) {
                if (strcmp(tgt, "0") == 0) st->on_error_target[0] = '\0';
                else snprintf(st->on_error_target, sizeof(st->on_error_target), "%s", tgt);
            }
            goto stmt_done;
        }
        if (ab_is_kw(p, "MENU", &p) && ab_is_kw(p, "GOSUB", &p)) { ab_parse_target(p, st->trap_menu.target, 64, &p); goto stmt_done; }
        if (ab_is_kw(p, "MOUSE", &p) && ab_is_kw(p, "GOSUB", &p)) { ab_parse_target(p, st->trap_mouse.target, 64, &p); goto stmt_done; }
        if (ab_is_kw(p, "TIMER", &p)) {
            if (*ab_skip_ws(p) == '(') { p = ab_skip_ws(p)+1; ab_eval_num(st, &p, &st->trap_timer.interval); if (*ab_skip_ws(p)==')') p = ab_skip_ws(p)+1; }
            if (ab_is_kw(p, "GOSUB", &p)) ab_parse_target(p, st->trap_timer.target, 64, &p);
            goto stmt_done;
        }
        if (ab_is_kw(p, "BREAK", &p) && ab_is_kw(p, "GOSUB", &p)) { ab_parse_target(p, st->trap_break.target, 64, &p); goto stmt_done; }
        /* ON expr GOTO/GOSUB */
        {
            int32_t sel, cur = 1; int is_g = 0; char chosen[64] = "";
            if (ab_eval_lng(st, &p, &sel) < 0) return -1;
            if (ab_is_kw(p, "GOSUB", &p)) is_g = 1;
            else if (!ab_is_kw(p, "GOTO", &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
            for (;;) {
                char t[64];
                if (!ab_parse_target(p, t, sizeof(t), &p)) break;
                if (cur == sel) snprintf(chosen, sizeof(chosen), "%s", t);
                cur++;
                if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; continue; }
                break;
            }
            if (chosen[0]) {
                int idx = ab_prog_find_target(st, chosen);
                if (idx < 0) { ab_raise_error(st, AB_ERR_UNDEF_LABEL); return -1; }
                if (is_g && st->gosub_sp < AB_MAX_GOSUB) {
                    const char *se = ab_find_stmt_end(p);
                    st->gosub_stack[st->gosub_sp].line_idx = st->cur_line_idx;
                    st->gosub_stack[st->gosub_sp].stmt_off = (*se==':')?(size_t)(se+1-text):(size_t)(se-text);
                    st->gosub_sp++;
                }
                st->next_line_idx = idx; st->next_stmt_off = 0; st->jump_taken = 1; return 0;
            }
            goto stmt_done;
        }
    }

    if (ab_is_kw(p, "RESUME", &af)) {
        if (!st->in_error_handler && st->resume_line_idx < 0) { ab_raise_error(st, AB_ERR_RESUME_NO_ERR); return -1; }
        st->in_error_handler = 0;
        p = ab_skip_ws(af);
        if (ab_is_kw(p, "NEXT", &p)) { st->next_line_idx = st->resume_line_idx + 1; st->next_stmt_off = 0; }
        else { char t[64]; if (ab_parse_target(p, t, sizeof(t), &p) && strcmp(t, "0") != 0) { st->next_line_idx = ab_prog_find_target(st, t); st->next_stmt_off = 0; } else { st->next_line_idx = st->resume_line_idx; st->next_stmt_off = st->resume_stmt_off; } }
        st->jump_taken = 1; return 0;
    }
    if (ab_is_kw(p, "ERROR", &af)) { int32_t c; p = af; if (ab_eval_lng(st, &p, &c) < 0) return -1; ab_raise_error(st, c); return -1; }
    if (ab_is_kw(p, "STOP", &af)) { st->stop_stmt = 1; ab_raise_error(st, AB_ERR_BREAK); return 0; }
    if (ab_is_kw(p, "SYSTEM", &af)) { st->exit_requested = 1; st->running = 0; ab_files_close_all(st); if (out_done) *out_done = 1; return 0; }
    if (ab_is_kw(p, "SLEEP", &af)) { double s = 1.0; p = ab_skip_ws(af); if (*p && *p!=':'&&*p!='\'') ab_eval_num(st, &p, &s); ab_sys_sleep_ms((uint32_t)(s * 1000.0)); goto stmt_done; }
    if (ab_is_kw(p, "BEEP", &af)) { ab_sys_beep(); p = af; goto stmt_done; }
    if (ab_is_kw(p, "TRON", &af)) { st->tron = 1; p = af; goto stmt_done; }
    if (ab_is_kw(p, "TROFF", &af)) { st->tron = 0; p = af; goto stmt_done; }

    /* Declarations */
    if (ab_is_kw(p, "DEFINT", &af) || ab_is_kw(p, "DEFLNG", &af) || ab_is_kw(p, "DEFSNG", &af) ||
        ab_is_kw(p, "DEFDBL", &af) || ab_is_kw(p, "DEFSTR", &af)) {
        AbType dt = ab_peek_kw(p,"DEFINT")?AB_TYPE_INT:(ab_peek_kw(p,"DEFLNG")?AB_TYPE_LNG:(ab_peek_kw(p,"DEFSNG")?AB_TYPE_SNG:(ab_peek_kw(p,"DEFDBL")?AB_TYPE_DBL:AB_TYPE_STR)));
        p = af;
        while (*ab_skip_ws(p) && isalpha((unsigned char)*ab_skip_ws(p))) {
            p = ab_skip_ws(p);
            int c1 = toupper((unsigned char)*p++) - 'A', c2 = c1;
            if (*ab_skip_ws(p) == '-') { p = ab_skip_ws(p)+1; if (isalpha((unsigned char)*p)) c2 = toupper((unsigned char)*p++) - 'A'; }
            int i; for (i = c1; i <= c2 && i < 26; ++i) if (i >= 0) st->def_types[i] = dt;
            if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p) + 1; else break;
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "CONST", &af)) {
        p = af;
        for (;;) {
            char vn[64]; AbType vt; AbValue val; AbVar *v;
            if (!ab_parse_ident(p, vn, sizeof(vn), &vt, &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
            if (*ab_skip_ws(p) != '=') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
            p = ab_skip_ws(p) + 1;
            if (ab_eval_expr(st, &p, &val) < 0) return -1;
            v = ab_var_get_or_create(st, vn, vt == AB_TYPE_NONE ? val.type : vt);
            v->is_const = 1; ab_assign_value(st, v, &v->scalar, &val); ab_val_free(&val);
            if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; continue; }
            break;
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "SHARED", &af)) {
        p = af;
        for (;;) {
            char vn[64]; AbType vt;
            if (!ab_parse_ident(p, vn, sizeof(vn), &vt, &p)) break;
            if (*ab_skip_ws(p) == '(' && *ab_skip_ws(ab_skip_ws(p)+1) == ')') {
                p = ab_skip_ws(ab_skip_ws(p)+1)+1;
                AbVar *gv = ab_var_find_scoped(st, vn, 1); if (gv) gv->is_shared = 1;
            } else {
                AbVar *gv = NULL;
                for (gv = st->globals; gv; gv = gv->next) if (ab_str_icmp(gv->name, vn) == 0) break;
                if (!gv) {
                    int sp = st->call_sp; st->call_sp = 0;
                    gv = ab_var_create_local(st, vn, vt);
                    st->call_sp = sp;
                }
                if (gv) gv->is_shared = 1;
            }
            if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; continue; }
            break;
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "STATIC", &af) || ab_is_kw(p, "COMMON", &af)) {
        p = ab_find_stmt_end(af); goto stmt_done;
    }
    if (ab_is_kw(p, "DIM", &af)) {
        p = af;
        int is_sh = ab_is_kw(p, "SHARED", &p);
        for (;;) {
            char vn[64]; AbType vt; int32_t lb[AB_MAX_DIMS], ub[AB_MAX_DIMS]; int nd = 0;
            if (!ab_parse_ident(p, vn, sizeof(vn), &vt, &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
            if (*ab_skip_ws(p) == '(') {
                p = ab_skip_ws(p) + 1;
                for (;;) {
                    int32_t a;
                    if (nd >= AB_MAX_DIMS) { ab_raise_error(st, AB_ERR_SUBSCRIPT); return -1; }
                    if (ab_eval_lng(st, &p, &a) < 0) return -1;
                    if (ab_is_kw(p, "TO", &p)) {
                        lb[nd] = a; if (ab_eval_lng(st, &p, &ub[nd]) < 0) return -1;
                    } else {
                        lb[nd] = st->option_base; ub[nd] = a;
                    }
                    nd++; p = ab_skip_ws(p);
                    if (*p == ',') { p++; continue; }
                    if (*p == ')') { p++; break; }
                    ab_raise_error(st, AB_ERR_SYNTAX); return -1;
                }
                if (ab_is_kw(p, "AS", &p)) {
                    if (ab_is_kw(p, "INTEGER", &p)) vt = AB_TYPE_INT;
                    else if (ab_is_kw(p, "LONG", &p)) vt = AB_TYPE_LNG;
                    else if (ab_is_kw(p, "SINGLE", &p)) vt = AB_TYPE_SNG;
                    else if (ab_is_kw(p, "DOUBLE", &p)) vt = AB_TYPE_DBL;
                    else if (ab_is_kw(p, "STRING", &p)) vt = AB_TYPE_STR;
                }
                if (ab_var_dim(st, vn, vt, nd, lb, ub, is_sh) < 0) return -1;
            } else {
                if (ab_is_kw(p, "AS", &p)) {
                    if (ab_is_kw(p, "INTEGER", &p)) vt = AB_TYPE_INT;
                    else if (ab_is_kw(p, "LONG", &p)) vt = AB_TYPE_LNG;
                    else if (ab_is_kw(p, "SINGLE", &p)) vt = AB_TYPE_SNG;
                    else if (ab_is_kw(p, "DOUBLE", &p)) vt = AB_TYPE_DBL;
                    else if (ab_is_kw(p, "STRING", &p)) vt = AB_TYPE_STR;
                }
                AbVar *nv = ab_var_get_or_create(st, vn, vt);
                if (is_sh && nv) nv->is_shared = 1;
            }
            if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; continue; }
            break;
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "ERASE", &af)) { p = af; char vn[64]; AbType vt; while (ab_parse_ident(p, vn, sizeof(vn), &vt, &p)) { ab_var_erase(st, vn); if (*ab_skip_ws(p)==',') p=ab_skip_ws(p)+1; else break; } goto stmt_done; }
    if (ab_is_kw(p, "CLEAR", &af)) { ab_vars_clear_all(st, 0); ab_fns_clear(st); p = af; goto stmt_done; }
    if (ab_is_kw(p, "OPTION", &af) && ab_is_kw(af, "BASE", &af)) { int32_t b; if (ab_eval_lng(st, &af, &b) < 0 || (b != 0 && b != 1)) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } st->option_base = b; p = af; goto stmt_done; }
    if (ab_is_kw(p, "RANDOMIZE", &af)) { double s = ab_sys_timer(); p = ab_skip_ws(af); if (*p && *p!=':'&&*p!='\'') ab_eval_num(st, &p, &s); st->rng_state = (uint32_t)(s * 65537.0) ^ 0xA5A5A5A5U; goto stmt_done; }
    if (ab_is_kw(p, "SWAP", &af)) { AbVar *v1, *v2; void *e1, *e2; int w1, w2; p = af; if (parse_lvalue(st,&p,&v1,&e1,&w1)<0) return -1; if (*ab_skip_ws(p)!=',') return -1; p=ab_skip_ws(p)+1; if (parse_lvalue(st,&p,&v2,&e2,&w2)<0) return -1; if (w1||w2) { ab_raise_error(st,AB_ERR_ILLEGAL_FUNC); return -1; } AbValue a=ab_read_elem(v1,e1), b=ab_read_elem(v2,e2); ab_assign_value(st,v1,e1,&b); ab_assign_value(st,v2,e2,&a); ab_val_free(&a); ab_val_free(&b); goto stmt_done; }

    if (ab_is_kw(p, "DEF", &af)) {
        char fn[64]; AbType ft; char *ar[AB_MAX_PARAMS]; AbType at[AB_MAX_PARAMS]; int na = 0;
        p = af; if (!ab_parse_ident(p, fn, sizeof(fn), &ft, &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        if (*ab_skip_ws(p) == '(') {
            p = ab_skip_ws(p)+1;
            while (*ab_skip_ws(p) != ')' && na < AB_MAX_PARAMS) {
                char an[64]; AbType tty;
                if (!ab_parse_ident(p, an, sizeof(an), &tty, &p)) break;
                ar[na] = ab_strdup(an); at[na] = tty; na++;
                if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p)+1; else break;
            }
            if (*ab_skip_ws(p) == ')') p = ab_skip_ws(p)+1;
        }
        if (*ab_skip_ws(p) != '=') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p)+1;
        const char *se = ab_find_stmt_end(p);
        char *ex = ab_strndup(p, (size_t)(se - p));
        ab_fn_define(st, fn, ft, na, ar, at, ex);
        free(ex); while (na > 0) free(ar[--na]); p = se; goto stmt_done;
    }

    if (ab_is_kw(p, "DATA", &af)) { p = ab_find_stmt_end(af); goto stmt_done; }
    if (ab_is_kw(p, "READ", &af)) {
        p = af;
        for (;;) {
            AbVar *v; void *e; char it[512];
            if (parse_lvalue(st, &p, &v, &e, NULL) < 0) return -1;
            if (read_data_item(st, it, sizeof(it)) < 0) return -1;
            if (v->type == AB_TYPE_STR) { AbValue sv = ab_val_str(it, (uint16_t)strlen(it)); ab_assign_value(st, v, e, &sv); ab_val_free(&sv); }
            else { AbValue nv = ab_val_dbl(strtod(it, NULL)); ab_assign_value(st, v, e, &nv); }
            if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p) + 1; continue; }
            break;
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "RESTORE", &af)) {
        char t[64];
        if (ab_parse_target(af, t, sizeof(t), &p)) { int idx = ab_prog_find_target(st, t); st->data_line_idx = idx >= 0 ? idx : 0; }
        else st->data_line_idx = 0;
        st->data_off = 0; st->data_started = 0; goto stmt_done;
    }

    /* I/O */
    if (*p == '?' || ab_is_kw(p, "PRINT", &af)) {
        const char *q = (*p == '?') ? (p + 1) : af; int fnum = 0;
        q = ab_skip_ws(q);
        if (*q == '#') { if (parse_fnum(st, &q, &fnum) < 0) return -1; if (*ab_skip_ws(q) == ',') q = ab_skip_ws(q) + 1; }
        if (exec_print(st, &q, fnum, 0) < 0) return -1;
        p = q; goto stmt_done;
    }
    if (ab_is_kw(p, "WRITE", &af)) {
        int fnum = 0; p = ab_skip_ws(af);
        if (*p == '#') { if (parse_fnum(st, &p, &fnum) < 0) return -1; if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p) + 1; }
        if (exec_print(st, &p, fnum, 1) < 0) return -1;
        goto stmt_done;
    }
    if (ab_is_kw(p, "INPUT", &af) || ab_is_kw(p, "LINE", &af)) {
        /* Distinguish graphics LINE vs LINE INPUT */
        if (ab_peek_kw(p, "LINE")) {
            const char *q = ab_skip_ws(af);
            if (!ab_is_kw(q, "INPUT", &q)) {
                p = af; if (exec_gfx_stmt(st, "LINE", &p) < 0) return -1; goto stmt_done;
            }
            /* LINE INPUT */
            int fnum = 0; char *pr = NULL; uint16_t pl = 0;
            q = ab_skip_ws(q);
            if (*q == '#') { if (parse_fnum(st, &q, &fnum) < 0) return -1; if (*ab_skip_ws(q)==',') q=ab_skip_ws(q)+1; }
            else if (*q == '"') { ab_parse_string_lit(q, &pr, &pl, &q); if (*ab_skip_ws(q)==';'||*ab_skip_ws(q)==',') q=ab_skip_ws(q)+1; }
            AbVar *v; void *e; char buf[AB_MAX_LINE_LEN];
            if (parse_lvalue(st, &q, &v, &e, NULL) < 0) { free(pr); return -1; }
            if (fnum > 0) { if (ab_file_read_line(st, fnum, buf, sizeof(buf)) < 0) { free(pr); return -1; } }
            else if (st->in_fn) { if (st->in_fn(st->io_ctx, pr?pr:"", buf, sizeof(buf)) < 0) { free(pr); ab_raise_error(st, AB_ERR_BREAK); return -1; } }
            else { if (pr) emit_str(st, 0, pr); if (!fgets(buf, sizeof(buf), stdin)) buf[0] = 0; size_t bl = strlen(buf); while (bl>0&&(buf[bl-1]=='\n'||buf[bl-1]=='\r')) buf[--bl]=0; }
            AbValue sv = ab_val_str(buf, (uint16_t)strlen(buf)); ab_assign_value(st, v, e, &sv); ab_val_free(&sv); free(pr); p = q; goto stmt_done;
        }
        int fnum = 0; char *pr = NULL; uint16_t pl = 0; p = ab_skip_ws(af);
        if (*p == '#') { if (parse_fnum(st, &p, &fnum) < 0) return -1; if (*ab_skip_ws(p)==',') p=ab_skip_ws(p)+1; }
        else if (*p == '"') { ab_parse_string_lit(p, &pr, &pl, &p); if (*ab_skip_ws(p)==';'||*ab_skip_ws(p)==',') p=ab_skip_ws(p)+1; }
        if (fnum > 0) {
            for (;;) { AbVar *v; void *e; char tok[512]; if (parse_lvalue(st,&p,&v,&e,NULL)<0) { free(pr); return -1; } if (ab_file_read_token(st,fnum,tok,sizeof(tok))<0) { free(pr); return -1; } if (v->type==AB_TYPE_STR) { AbValue s=ab_val_str(tok,(uint16_t)strlen(tok)); ab_assign_value(st,v,e,&s); ab_val_free(&s); } else { AbValue n=ab_val_dbl(strtod(tok,NULL)); ab_assign_value(st,v,e,&n); } if (*ab_skip_ws(p)==',') { p=ab_skip_ws(p)+1; continue; } break; }
        } else {
            char lb[AB_MAX_LINE_LEN], pb[256]; snprintf(pb, sizeof(pb), "%s? ", pr?pr:"");
            if (st->in_fn) { if (st->in_fn(st->io_ctx, pb, lb, sizeof(lb)) < 0) { free(pr); ab_raise_error(st, AB_ERR_BREAK); return -1; } }
            else { emit_str(st, 0, pb); if (!fgets(lb, sizeof(lb), stdin)) lb[0] = 0; size_t bl = strlen(lb); while (bl>0&&(lb[bl-1]=='\n'||lb[bl-1]=='\r')) lb[--bl]=0; }
            const char *lp = lb;
            for (;;) { AbVar *v; void *e; char it[512]; size_t il=0; if (parse_lvalue(st,&p,&v,&e,NULL)<0) { free(pr); return -1; } lp=ab_skip_ws(lp); if (*lp=='"') { lp++; while (*lp&&*lp!='"'&&il+1<sizeof(it)) it[il++]=*lp++; if (*lp=='"') lp++; } else { while (*lp&&*lp!=','&&il+1<sizeof(it)) it[il++]=*lp++; } it[il]=0; if (*ab_skip_ws(lp)==',') lp=ab_skip_ws(lp)+1; if (v->type==AB_TYPE_STR) { AbValue s=ab_val_str(it,(uint16_t)strlen(it)); ab_assign_value(st,v,e,&s); ab_val_free(&s); } else { AbValue n=ab_val_dbl(strtod(it,NULL)); ab_assign_value(st,v,e,&n); } if (*ab_skip_ws(p)==',') { p=ab_skip_ws(p)+1; continue; } break; }
        }
        free(pr); goto stmt_done;
    }

    if (ab_is_kw(p, "MID$", &af)) {
        AbVar *v; void *e; int32_t pos = 1, len = -1; char *rep = NULL; uint16_t rl = 0;
        if (*ab_skip_ws(af) != '(') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(af) + 1;
        if (parse_lvalue(st, &p, &v, &e, NULL) < 0) return -1;
        if (*ab_skip_ws(p) != ',') return -1;
        p = ab_skip_ws(p)+1;
        if (ab_eval_lng(st, &p, &pos) < 0) return -1;
        if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p)+1; if (ab_eval_lng(st, &p, &len) < 0) return -1; }
        if (*ab_skip_ws(p) != ')') return -1;
        p = ab_skip_ws(p)+1;
        if (*ab_skip_ws(p) != '=') return -1;
        p = ab_skip_ws(p)+1;
        if (ab_eval_str(st, &p, &rep, &rl) < 0) return -1;
        AbString *s = (AbString *)e;
        if (pos >= 1 && pos <= s->len) {
            int32_t av = s->len - (pos - 1), n = (len >= 0 && len < rl) ? len : rl;
            if (n > av) n = av;
            if (n > 0) memcpy(s->data + pos - 1, rep, (size_t)n);
        }
        free(rep); goto stmt_done;
    }

    /* Files */
    if (ab_is_kw(p, "OPEN", &af)) {
        char *first = NULL, *mode = NULL, *path = NULL; uint16_t fl = 0, pl = 0;
        int fnum = 0; int32_t reclen = 128;
        p = ab_skip_ws(af);
        if (ab_eval_str(st, &p, &first, &fl) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') {
            mode = first; p++;
            if (parse_fnum(st, &p, &fnum) < 0) { free(mode); return -1; }
            if (*ab_skip_ws(p) != ',') { free(mode); ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
            p = ab_skip_ws(p) + 1;
            if (ab_eval_str(st, &p, &path, &pl) < 0) { free(mode); return -1; }
            if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p)+1; ab_eval_lng(st, &p, &reclen); }
        } else if (ab_is_kw(p, "FOR", &p)) {
            path = first;
            if (ab_is_kw(p, "INPUT", &p)) mode = ab_strdup("I");
            else if (ab_is_kw(p, "OUTPUT", &p)) mode = ab_strdup("O");
            else if (ab_is_kw(p, "APPEND", &p)) mode = ab_strdup("A");
            else if (ab_is_kw(p, "RANDOM", &p)) mode = ab_strdup("R");
            else { free(path); ab_raise_error(st, AB_ERR_BAD_FILE_MODE); return -1; }
            if (!ab_is_kw(p, "AS", &p)) { free(mode); free(path); ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
            if (parse_fnum(st, &p, &fnum) < 0) { free(mode); free(path); return -1; }
            if (ab_is_kw(p, "LEN", &p)) { if (*ab_skip_ws(p)=='=') p=ab_skip_ws(p)+1; ab_eval_lng(st, &p, &reclen); }
        } else { free(first); ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        ab_file_open(st, fnum, mode, path, reclen);
        free(mode); free(path);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }
    if (ab_is_kw(p, "CLOSE", &af)) {
        p = ab_skip_ws(af);
        if (*p == '\0' || *p == ':' || *p == '\'') ab_files_close_all(st);
        else { for (;;) { int fn; if (parse_fnum(st, &p, &fn) < 0) return -1; ab_file_close(st, fn); if (*ab_skip_ws(p)==',') { p=ab_skip_ws(p)+1; continue; } break; } }
        goto stmt_done;
    }
    if (ab_is_kw(p, "FIELD", &af)) {
        int fn; AbFile *f; int32_t off2 = 0; p = af;
        if (parse_fnum(st, &p, &fn) < 0) return -1;
        f = ab_file_get(st, fn); if (!f || f->mode != AB_FMODE_RANDOM) { ab_raise_error(st, AB_ERR_BAD_FILE_MODE); return -1; }
        while (*ab_skip_ws(p) == ',') {
            int32_t fw; AbVar *v; void *e; p = ab_skip_ws(p)+1;
            if (ab_eval_lng(st, &p, &fw) < 0) return -1;
            if (!ab_is_kw(p, "AS", &p)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
            if (parse_lvalue(st, &p, &v, &e, NULL) < 0) return -1;
            if (v->type != AB_TYPE_STR || off2 + fw > f->reclen) { ab_raise_error(st, AB_ERR_FIELD_OVERFLOW); return -1; }
            AbString *s = (AbString *)e;
            if (!s->is_field && s->data) free(s->data);
            s->is_field = 1; s->field_file = (uint8_t)fn; s->field_off = (uint16_t)off2; s->field_len = (uint16_t)fw;
            s->data = (char *)(f->field_buf + off2); s->len = (uint16_t)fw; s->cap = (uint16_t)fw;
            off2 += fw;
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "LSET", &af) || ab_is_kw(p, "RSET", &af)) {
        int rj = ab_peek_kw(p, "RSET"); AbVar *v; void *e; char *s = NULL; uint16_t sl = 0; p = af;
        if (parse_lvalue(st, &p, &v, &e, NULL) < 0) return -1;
        if (*ab_skip_ws(p) != '=') return -1;
        p = ab_skip_ws(p)+1;
        if (ab_eval_str(st, &p, &s, &sl) < 0) return -1;
        ab_str_assign_field(st, (AbString *)e, s, sl, rj); free(s); goto stmt_done;
    }
    if (ab_is_kw(p, "GET", &af) || ab_is_kw(p, "PUT", &af)) {
        int is_put = ab_peek_kw(p, "PUT"); p = ab_skip_ws(af);
        if (*p == '#') {
            int fn; int32_t rec = 0;
            if (parse_fnum(st, &p, &fn) < 0) return -1;
            if (*ab_skip_ws(p) == ',') { p = ab_skip_ws(p)+1; if (ab_eval_lng(st, &p, &rec) < 0) return -1; }
            if (is_put) ab_file_put_rec(st, fn, rec); else ab_file_get_rec(st, fn, rec);
            goto stmt_done;
        }
        if (exec_gfx_stmt(st, is_put ? "PUT" : "GET", &p) < 0) return -1;
        goto stmt_done;
    }
    if (ab_is_kw(p, "FILES", &af)) { char *sp = NULL; uint16_t sl = 0; p = ab_skip_ws(af); if (*p=='"') ab_eval_str(st,&p,&sp,&sl); ab_file_files(st, sp); free(sp); goto stmt_done; }
    if (ab_is_kw(p, "CHDIR", &af)) { char *d = NULL; uint16_t dl = 0; p = af; if (ab_eval_str(st,&p,&d,&dl)<0) return -1; ab_file_chdir(st, d); free(d); goto stmt_done; }
    if (ab_is_kw(p, "KILL", &af))  { char *f = NULL; uint16_t fl = 0; p = af; if (ab_eval_str(st,&p,&f,&fl)<0) return -1; ab_file_kill(st, f); free(f); goto stmt_done; }
    if (ab_is_kw(p, "NAME", &af))  { char *o = NULL, *nw = NULL; uint16_t ol = 0, nl = 0; p = af; if (ab_eval_str(st,&p,&o,&ol)<0) return -1; if (!ab_is_kw(p,"AS",&p)) { free(o); return -1; } if (ab_eval_str(st,&p,&nw,&nl)<0) { free(o); return -1; } ab_file_name(st, o, nw); free(o); free(nw); goto stmt_done; }

    /* Program commands */
    if (ab_is_kw(p, "NEW", &af))   { ab_files_close_all(st); ab_prog_clear(st); ab_vars_clear_all(st,0); ab_fns_clear(st); p=af; goto stmt_done; }
    if (ab_is_kw(p, "LOAD", &af) || ab_is_kw(p, "MERGE", &af)) { int m=ab_peek_kw(p,"MERGE"); char *s=NULL; uint16_t sl=0; p=af; if (ab_eval_str(st,&p,&s,&sl)<0) return -1; ab_prog_load(st,s,m); free(s); goto stmt_done; }
    if (ab_is_kw(p, "SAVE", &af))  { char *s=NULL; uint16_t sl=0; p=ab_skip_ws(af); if (*p=='"') ab_eval_str(st,&p,&s,&sl); ab_prog_save(st,s); free(s); goto stmt_done; }
    if (ab_is_kw(p, "LIST", &af))  { ab_prog_list(st, NULL, NULL); p = ab_find_stmt_end(af); goto stmt_done; }
    if (ab_is_kw(p, "HELP", &af)) {
        char topic[64];
        size_t ti = 0;
        p = ab_skip_ws(af);
        if (*p == '\0' || *p == ':' || *p == '\'' || ab_peek_kw(p, "ELSE")) {
            char msg[320];
            snprintf(msg, sizeof(msg),
                     "AmigaBasic Online Help (%d topics)\n"
                     "  Usage: HELP <topic> | HELP <category> | HELP ALL\n"
                     "  Categories: FLOW, VARS, MATH, STRING, IO, GFX, AUDIO, SYSTEM, SYNTAX\n"
                     "  Examples: HELP CIRCLE  |  HELP SELECT CASE  |  HELP OPERATORS\n",
                     help_count());
            ab_print_text(st, msg);
            goto stmt_done;
        }
        if (*p == '"') {
            p++;
            while (*p && *p != '"' && ti + 1 < sizeof(topic)) topic[ti++] = *p++;
            if (*p == '"') p++;
        } else {
            while (*p && *p != ':' && *p != '\'' && ti + 1 < sizeof(topic)) topic[ti++] = *p++;
        }
        while (ti > 0 && (topic[ti - 1] == ' ' || topic[ti - 1] == '\t')) ti--;
        topic[ti] = '\0';
        {
            int cat = help_category_from_name(topic);
            int idx = (cat == HELP_CAT_ALL) ? -1 : help_find_topic(topic);
            if (cat >= 0 && (cat == HELP_CAT_ALL || idx < 0)) {
                int idxs[HELP_MAX_RESULTS], n, k, col = 0;
                char hdr[96];
                n = help_filter((HelpCategory)cat, "", idxs, HELP_MAX_RESULTS);
                snprintf(hdr, sizeof(hdr), "Help topics [%s] (%d):\n",
                         help_category_name((HelpCategory)cat), n);
                ab_print_text(st, hdr);
                for (k = 0; k < n; ++k) {
                    const HelpEntry *e = help_get(idxs[k]);
                    char cell[32];
                    if (!e) continue;
                    snprintf(cell, sizeof(cell), "%-15s ", e->name);
                    ab_print_text(st, cell);
                    col++;
                    if (col == 4) { ab_print_text(st, "\n"); col = 0; }
                }
                if (col != 0) ab_print_text(st, "\n");
            } else if (idx >= 0) {
                char buf[768];
                help_format_entry(help_get(idx), buf, sizeof(buf));
                ab_print_text(st, buf);
            } else {
                int idxs[HELP_MAX_RESULTS], n, k;
                n = help_filter(HELP_CAT_ALL, topic, idxs, HELP_MAX_RESULTS);
                if (n > 0) {
                    char hdr[128];
                    snprintf(hdr, sizeof(hdr), "Matches for '%s' (%d):\n", topic, n);
                    ab_print_text(st, hdr);
                    for (k = 0; k < n && k < 24; ++k) {
                        const HelpEntry *e = help_get(idxs[k]);
                        char line[200];
                        if (!e) continue;
                        snprintf(line, sizeof(line), "  %-14s - %s\n", e->name, e->summary);
                        ab_print_text(st, line);
                    }
                } else {
                    char msg[128];
                    snprintf(msg, sizeof(msg), "No help topic matching '%s'\n", topic);
                    ab_print_text(st, msg);
                }
            }
        }
        p = ab_find_stmt_end(p);
        goto stmt_done;
    }
    if (ab_is_kw(p, "RUN", &af))   { char *s=NULL; uint16_t sl=0; p=ab_skip_ws(af); if (*p=='"') { if (ab_eval_str(st,&p,&s,&sl)<0) return -1; if (ab_prog_load(st,s,0)<0) { free(s); return -1; } free(s); } ab_run_program(st, NULL, 1); return 0; }
    if (ab_is_kw(p, "CONT", &af))  { ab_cont_program(st); return 0; }
    if (ab_is_kw(p, "WIDTH", &af)) { int32_t w; p = af; if (ab_eval_lng(st, &p, &w) == 0 && w >= 10) st->width = w; goto stmt_done; }

    /* Audio/Speech/Memory/Library */
    if (ab_is_kw(p, "SOUND", &af)) {
        p = ab_skip_ws(af);
        if (ab_is_kw(p, "WAIT", &p)) {
            st->sound_wait = 1;
            st->sound_q_len = 0;
            goto stmt_done;
        }
        if (ab_is_kw(p, "RESUME", &p)) {
            if (st->sound_q_len > 0) {
                size_t max_n = 0;
                int qi, max_vol = 127;
                for (qi = 0; qi < st->sound_q_len; ++qi) {
                    size_t ns = ab_audio_calc_samples(st->sound_q[qi].dur);
                    if (ns > max_n) max_n = ns;
                    if (st->sound_q[qi].vol > max_vol) max_vol = st->sound_q[qi].vol;
                }
                if (max_n > 0) {
                    int16_t *mix = (int16_t *)calloc(max_n, sizeof(int16_t));
                    if (mix) {
                        for (qi = 0; qi < st->sound_q_len; ++qi) {
                            int v = st->sound_q[qi].voice;
                            size_t ns = ab_audio_calc_samples(st->sound_q[qi].dur);
                            if (v < 0 || v > 3) v = 0;
                            if (ns > 0) {
                                ab_audio_synth_tone(mix, ns, st->sound_q[qi].freq,
                                                    st->wave_len[v] > 0 ? st->wave_buf[v] : NULL,
                                                    st->wave_len[v], 1);
                            }
                        }
                        ab_sys_sound_pcm(mix, max_n, max_vol, 0x8000);
                        free(mix);
                    }
                }
            }
            st->sound_wait = 0;
            st->sound_q_len = 0;
            goto stmt_done;
        }
        {
            double fr = 440.0, dur = 18.0;
            int32_t vol = 127, voice = 0;
            if (ab_eval_num(st, &p, &fr) < 0) return -1;
            if (*ab_skip_ws(p) == ',') {
                p = ab_skip_ws(p) + 1;
                if (ab_eval_num(st, &p, &dur) < 0) return -1;
            }
            if (*ab_skip_ws(p) == ',') {
                p = ab_skip_ws(p) + 1;
                if (ab_eval_lng(st, &p, &vol) < 0) return -1;
            }
            if (*ab_skip_ws(p) == ',') {
                p = ab_skip_ws(p) + 1;
                if (ab_eval_lng(st, &p, &voice) < 0) return -1;
            }
            if (vol < 0) vol = 0;
            if (vol > 255) vol = 255;
            if (voice < 0) voice = 0;
            if (voice > 3) voice = 3;
            st->last_tone_freq = (int16_t)fr;
            st->last_tone_dur = (int)dur;
            if (st->sound_wait) {
                if (st->sound_q_len < 16) {
                    st->sound_q[st->sound_q_len].freq = fr;
                    st->sound_q[st->sound_q_len].dur = dur;
                    st->sound_q[st->sound_q_len].vol = (int)vol;
                    st->sound_q[st->sound_q_len].voice = (int)voice;
                    st->sound_q_len++;
                }
            } else {
                ab_sys_sound(fr, dur, (int)vol, (int)voice,
                             st->wave_len[voice] > 0 ? st->wave_buf[voice] : NULL,
                             st->wave_len[voice]);
            }
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "WAVE", &af)) {
        int32_t voice = 0;
        p = ab_skip_ws(af);
        if (ab_eval_lng(st, &p, &voice) < 0) return -1;
        if (voice < 0 || voice > 3) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; }
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_is_kw(p, "SIN", &p)) {
            st->wave_len[voice] = 0;
        } else {
            AbVar *arr = NULL;
            if (parse_array_ref(st, &p, &arr) < 0) return -1;
            if (!arr || !arr->is_array || arr->type != AB_TYPE_INT || arr->total_elems == 0) {
                ab_raise_error(st, AB_ERR_TYPE_MISMATCH);
                return -1;
            }
            {
                const int16_t *src = (const int16_t *)arr->arr_data;
                int count = arr->total_elems > 256 ? 256 : (int)arr->total_elems;
                int wi;
                for (wi = 0; wi < count; ++wi) {
                    int16_t s = src[wi];
                    if (s > 127) s = 127;
                    if (s < -128) s = -128;
                    st->wave_buf[voice][wi] = s;
                }
                st->wave_len[voice] = count;
            }
        }
        goto stmt_done;
    }
    if (ab_is_kw(p, "SAY", &af)) {
        char *ph = NULL; uint16_t pl = 0;
        AbVar *marr = NULL;
        p = ab_skip_ws(af);
        if (ab_eval_str(st, &p, &ph, &pl) < 0) return -1;
        if (*ab_skip_ws(p) == ',') {
            p = ab_skip_ws(p) + 1;
            if (parse_array_ref(st, &p, &marr) < 0) { free(ph); return -1; }
            if (!marr || !marr->is_array || marr->type != AB_TYPE_INT) {
                free(ph);
                ab_raise_error(st, AB_ERR_TYPE_MISMATCH);
                return -1;
            }
        }
        ab_sys_say(ph,
                   marr ? (const int16_t *)marr->arr_data : NULL,
                   marr ? (int)marr->total_elems : 0);
        free(ph);
        goto stmt_done;
    }
    if (ab_is_kw(p, "POKEL", &af) || ab_is_kw(p, "POKEW", &af) || ab_is_kw(p, "POKE", &af)) {
        int sz = ab_peek_kw(p,"POKEL")?4:(ab_peek_kw(p,"POKEW")?2:1); int32_t ad, v; p = af;
        if (ab_eval_lng(st, &p, &ad) < 0 || *ab_skip_ws(p) != ',') return -1;
        p = ab_skip_ws(p)+1;
        if (ab_eval_lng(st, &p, &v) < 0) return -1;
        if (sz == 1) ab_sys_poke8((uintptr_t)(uint32_t)ad, (uint8_t)v);
        else if (sz == 2) ab_sys_poke16((uintptr_t)(uint32_t)ad, (uint16_t)v);
        else ab_sys_poke32((uintptr_t)(uint32_t)ad, (uint32_t)v);
        goto stmt_done;
    }
    if (ab_is_kw(p, "LIBRARY", &af)) {
        if (ab_is_kw(af, "CLOSE", &p)) {
            int i; for (i = 0; i < st->lib_count; ++i) ab_sys_close_library(st->libs[i].handle);
            st->lib_count = 0; goto stmt_done;
        }
        char *ln = NULL; uint16_t ll = 0; p = af;
        if (ab_eval_str(st, &p, &ln, &ll) < 0) return -1;
        if (st->lib_count < AB_MAX_LIBS) {
            snprintf(st->libs[st->lib_count].name, 128, "%s", ln);
            st->libs[st->lib_count].handle = ab_sys_open_library(ln);
            st->lib_count++;
        }
        free(ln); goto stmt_done;
    }
    if (ab_is_kw(p, "MENU", &af)) { p = ab_find_stmt_end(af); goto stmt_done; }

    /* Graphics & OBJECT.* statements */
    {
        static const char *const gkws[] = {
            "SCREEN","WINDOW","PALETTE","COLOR","PSET","PRESET","CIRCLE",
            "PAINT","AREA","AREAFILL","PATTERN","SCROLL","CLS","LOCATE",NULL
        };
        int k;
        for (k = 0; gkws[k]; ++k) {
            if (ab_is_kw(p, gkws[k], &af)) { p = af; if (exec_gfx_stmt(st, gkws[k], &p) < 0) return -1; goto stmt_done; }
        }
    }
    {
        static const char *const okws[] = {
            "OBJECT.SHAPE","OBJECT.X","OBJECT.Y","OBJECT.VX","OBJECT.VY",
            "OBJECT.AX","OBJECT.AY","OBJECT.ON","OBJECT.OFF","OBJECT.START",
            "OBJECT.STOP","OBJECT.PRIORITY","OBJECT.PLANES","OBJECT.CLIP",
            "OBJECT.CLOSE",NULL
        };
        int k;
        for (k = 0; okws[k]; ++k) {
            if (ab_is_kw(p, okws[k], &af)) { p = af; if (exec_object_stmt(st, okws[k], &p) < 0) return -1; goto stmt_done; }
        }
    }

    if (ab_is_kw(p, "LET", &af)) p = ab_skip_ws(af);

    /* Bare subprogram call (HiSoft / AmigaBASIC: MySub arg1, arg2) OR assignment */
    {
        char id[64]; AbType vt; const char *q = p;
        if (ab_parse_ident(q, id, sizeof(id), &vt, &q)) {
            AbSubDef *sub = ab_sub_find(st, id);
            if (sub && !sub->is_func) {
                if (push_call(st, sub, &q, 0) < 0) return -1;
                st->call_stack[st->call_sp - 1].ret_off = (size_t)(ab_find_stmt_end(q) - text);
                if (*ab_find_stmt_end(q) == ':') st->call_stack[st->call_sp - 1].ret_off++;
                st->next_line_idx = sub->start_line + 1;
                st->next_stmt_off = 0;
                st->jump_taken = 1;
                return 0;
            }
            /* Function return assignment inside FUNCTION body: FuncName = expr */
            if (sub && sub->is_func && st->call_sp > 0 && st->call_stack[st->call_sp - 1].sub == sub &&
                *ab_skip_ws(q) == '=') {
                AbValue rv;
                q = ab_skip_ws(q) + 1;
                if (ab_eval_expr(st, &q, &rv) < 0) return -1;
                ab_val_free(&st->call_stack[st->call_sp - 1].func_ret);
                st->call_stack[st->call_sp - 1].func_ret = rv;
                p = q; goto stmt_done;
            }
        }
    }
    {
        AbVar *v; void *e; AbValue val;
        if (parse_lvalue(st, &p, &v, &e, NULL) < 0) return -1;
        if (*ab_skip_ws(p) != '=') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_expr(st, &p, &val) < 0) return -1;
        ab_assign_value(st, v, e, &val);
        ab_val_free(&val);
        if (st->err_trapped) return -1;
    }

stmt_done:
    p = ab_skip_ws(p);
    if (*p == ':') { if (out_next) *out_next = (size_t)(p + 1 - text); }
    else if (*p == '\0' || *p == '\'') { if (out_done) *out_done = 1; if (out_next) *out_next = strlen(text); }
    else { if (out_next) *out_next = (size_t)(p - text); }
    return 0;
}

static int run_loop(AbState *st, int stop_call_sp)
{
    st->running = 1;
    while (st->running && !st->exit_requested) {
        if (st->call_sp < stop_call_sp) break;
        if (st->cur_line_idx < 0 || (size_t)st->cur_line_idx >= st->line_count) { st->running = 0; break; }
        AbSrcLine *ln = &st->lines[st->cur_line_idx];
        if (st->cur_stmt_off < ln->body_off) st->cur_stmt_off = ln->body_off;

        if (st->cur_stmt_off == ln->body_off && ln->breakpoint && !st->stop_stmt) {
            st->paused = 1; st->running = 0;
            st->resume_line_idx = st->cur_line_idx; st->resume_stmt_off = ln->body_off;
            char b[64]; snprintf(b, sizeof(b), "\nBreak at line %d\n", st->cur_line_idx + 1);
            ab_print_text(st, b); return 0;
        }
        if (st->tron && st->cur_stmt_off == ln->body_off) {
            char b[32]; snprintf(b, sizeof(b), "[%d] ", st->cur_line_idx + 1);
            ab_print_text(st, b);
        }
        st->stop_stmt = 0;

        if ((++st->stmt_counter & 127U) == 0) {
            if (ab_sys_check_ctrl_c() || (st->break_fn && st->break_fn(st->io_ctx))) {
                ab_raise_error(st, AB_ERR_BREAK); break;
            }
            if (st->gfx && st->gfx->open && !st->gfx->is_ide) {
                GfxEvent ev;
                while (gfx_plat_poll_event(st->gfx, &ev)) {
                    if (ev.type == GFX_EVT_CLOSE || (ev.type == GFX_EVT_KEY && (ev.key == 3 || ev.key == 27))) {
                        ab_raise_error(st, AB_ERR_BREAK); break;
                    }
                    if (ev.type == GFX_EVT_MOUSE_DOWN) { st->gfx->mouse_btn = 1; st->gfx->mouse_down_x = ev.x; st->gfx->mouse_down_y = ev.y; }
                    else if (ev.type == GFX_EVT_MOUSE_UP) st->gfx->mouse_btn = 0;
                    else if (ev.type == GFX_EVT_MOUSE_MOVE) { st->gfx->mouse_x = ev.x; st->gfx->mouse_y = ev.y; }
                }
                if (!st->running) break;
            }
        }

        int done = 0; size_t nx = 0;
        st->err_trapped = 0; st->jump_taken = 0;
        exec_stmt(st, ln->text, st->cur_stmt_off, &nx, &done);
        if (st->jump_taken) {
            st->cur_line_idx = st->next_line_idx;
            st->cur_stmt_off = st->next_stmt_off;
            st->jump_taken = 0;
            continue;
        }
        if (!st->running) break;
        if (done || nx >= strlen(ln->text)) {
            st->cur_line_idx++;
            st->cur_stmt_off = 0;
            if (st->step_mode) {
                st->paused = 1; st->running = 0; st->step_mode = 0;
                st->resume_line_idx = st->cur_line_idx; st->resume_stmt_off = 0;
                return 0;
            }
        } else {
            st->cur_stmt_off = nx;
        }
    }
    if (st->gfx && st->gfx->open && !st->gfx->is_ide && st->gfx->dirty) {
        gfx_mark_dirty(st->gfx, 1);
    }
    return st->return_code ? -1 : 0;
}

int ab_exec_immediate(AbState *st, const char *line)
{
    const char *p = ab_skip_ws(line);
    if (!*p) return 0;
    if (isdigit((unsigned char)*p)) {
        uint32_t ln = 0; const char *q = p;
        while (isdigit((unsigned char)*q)) { ln = ln * 10U + (uint32_t)(*q - '0'); q++; }
        if (*q == ' ' || *q == '\t' || *q == '\0') {
            int r = ab_prog_set_numbered_line(st, ln, q);
            ab_prog_scan_structure(st);
            return r;
        }
    }
    ab_clear_error(st);
    st->direct_mode = 1;
    size_t off = 0, nx = 0; int done = 0;
    while (!done && p[off] && !st->exit_requested) {
        if (exec_stmt(st, p, off, &nx, &done) < 0 || st->err_trapped) { st->direct_mode = 0; return -1; }
        if (st->jump_taken) { st->jump_taken = 0; break; }
        if (nx <= off && !done) break;
        off = nx;
    }
    st->direct_mode = 0;
    if (st->gfx && st->gfx->open && !st->gfx->is_ide && st->gfx->dirty) gfx_mark_dirty(st->gfx, 1);
    return 0;
}

int ab_run_program(AbState *st, const char *start_target, int clear_vars)
{
    int idx = 0;
    if (st->line_count == 0) return 0;
    ab_prog_scan_structure(st);
    if (start_target && *start_target) {
        idx = ab_prog_find_target(st, start_target);
        if (idx < 0) { ab_raise_error(st, AB_ERR_UNDEF_LABEL); return -1; }
    }
    ab_reset_runtime(st, clear_vars);
    st->direct_mode = 0;
    st->cur_line_idx = idx;
    st->cur_stmt_off = 0;
    return run_loop(st, 0);
}

int ab_cont_program(AbState *st)
{
    if (!st->paused || st->resume_line_idx < 0) { ab_raise_error(st, AB_ERR_CANT_CONT); return -1; }
    st->cur_line_idx = st->resume_line_idx; st->cur_stmt_off = st->resume_stmt_off;
    st->stop_stmt = 1; st->direct_mode = 0;
    return run_loop(st, 0);
}

int ab_step_program(AbState *st)
{
    if (st->line_count == 0) return 0;
    if (!st->paused) { ab_reset_runtime(st, 1); st->resume_line_idx = 0; st->resume_stmt_off = 0; }
    st->step_mode = 1; st->stop_stmt = 1; st->direct_mode = 0;
    st->cur_line_idx = st->resume_line_idx; st->cur_stmt_off = st->resume_stmt_off;
    return run_loop(st, 0);
}

int ab_check_program(AbState *st)
{
    size_t i; int errs = 0, fd = 0, wd = 0, dd = 0, sd = 0;
    ab_prog_scan_structure(st);
    for (i = 0; i < st->line_count; ++i) {
        const char *p = st->lines[i].text + st->lines[i].body_off;
        while (*p) {
            const char *af; p = ab_skip_ws(p);
            if (*p == '\0' || *p == '\'' || ab_peek_kw(p, "REM")) break;
            if (ab_is_kw(p, "FOR", &af)) fd++;
            else if (ab_is_kw(p, "NEXT", &af)) { if (--fd < 0) { ab_print_error(st, AB_ERR_NEXT_NO_FOR, (int)i); errs++; fd = 0; } }
            else if (ab_is_kw(p, "WHILE", &af)) wd++;
            else if (ab_is_kw(p, "WEND", &af)) { if (--wd < 0) { ab_print_error(st, AB_ERR_WEND_NO_WHILE, (int)i); errs++; wd = 0; } }
            else if (ab_is_kw(p, "DO", &af)) dd++;
            else if (ab_is_kw(p, "LOOP", &af)) { if (--dd < 0) { ab_print_error(st, AB_ERR_SYNTAX, (int)i); errs++; dd = 0; } }
            else if (ab_is_kw(p, "SUB", &af) || ab_is_kw(p, "FUNCTION", &af)) sd++;
            else if (ab_is_kw(p, "END", &af) && (ab_peek_kw(af,"SUB") || ab_peek_kw(af,"FUNCTION"))) sd--;
            p = ab_find_stmt_end(p); if (*p == ':') p++;
        }
    }
    if (fd) { ab_print_error(st, AB_ERR_FOR_NO_NEXT, -1); errs++; }
    if (wd) { ab_print_error(st, AB_ERR_WHILE_NO_WEND, -1); errs++; }
    if (dd || sd) { ab_print_error(st, AB_ERR_SYNTAX, -1); errs++; }
    return errs;
}
