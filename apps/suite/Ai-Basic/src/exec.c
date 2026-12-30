#include "abasic.h"
#include "gfx.h"
#include "help.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

AbState *ab_create(void)
{
    AbState *st = (AbState *)calloc(1, sizeof(AbState));
    if (!st) return NULL;
    st->option_base = 0;
    st->rng_state = 0x12345678U;
    st->width = 80;
    st->cur_line_idx = -1;
    st->resume_line_idx = -1;
    st->active_err_code = -1;
    st->gfx_req_w = 0;
    st->gfx_req_h = 0;
    st->gfx_req_d = 0;
    ab_sys_getcwd(st->orig_dir, sizeof(st->orig_dir));
    snprintf(st->current_dir, sizeof(st->current_dir), "%s", st->orig_dir);
    /* Initialize default sine wave for audio channels */
    {
        int i, ch;
        for (i = 0; i < 64; ++i) {
            int16_t s = (int16_t)(sin((double)i * 2.0 * ABASIC_PI / 64.0) * 127.0);
            for (ch = 0; ch < 4; ++ch) st->wave_samples[ch][i] = s;
            st->wave_pending[i] = s;
        }
        for (ch = 0; ch < 4; ++ch) st->wave_len[ch] = 64;
        st->wave_pending_len = 64;
    }
    return st;
}

void ab_destroy(AbState *st)
{
    int i;
    if (!st) return;
    ab_files_close_all(st);
    ab_prog_clear(st);
    ab_vars_clear(st, 0);
    ab_fns_clear(st);
    for (i = 0; i < st->follow_count; ++i) free(st->follow_vars[i]);
    if (st->gfx) {
        if (st->gfx->open) gfx_plat_close(st->gfx);
        gfx_destroy_context(st->gfx);
        st->gfx = NULL;
    }
    free(st);
}

void ab_reset_runtime(AbState *st, int clear_vars)
{
    if (clear_vars) {
        ab_files_close_all(st);
        ab_vars_clear(st, 0);
        ab_fns_clear(st);
        st->option_base = 0;
    }
    st->for_sp = 0;
    st->while_sp = 0;
    st->gosub_sp = 0;
    st->data_line_idx = 0;
    st->data_off = 0;
    st->data_started = 0;
    st->on_error_line = 0;
    st->on_error_is_gosub = 0;
    st->in_error_handler = 0;
    st->resume_line_idx = -1;
    st->resume_stmt_off = 0;
    st->paused = 0;
    st->step_mode = 0;
    st->stop_stmt = 0;
    st->print_inverse = 0;
    st->graphic_mode = 0;
    st->cmd_file = 0;
    st->last_err = 0;
    st->last_erl = 0;
    st->last_err_msg[0] = '\0';
    st->err_trapped = 0;
    st->active_err_code = -1;
    st->eval_depth = 0;
    st->has_graphics_output = 0;
    if (st->gfx && !st->gfx->is_ide) {
        gfx_reset_state(st->gfx);
    }
}

int ab_ensure_gfx(AbState *st, int is_explicit_mode)
{
    int w, h, d;
    if (st->gfx && st->gfx->open) {
        if (!st->gfx->is_ide) return 0;
    }
    w = st->gfx_req_w > 0 ? st->gfx_req_w : (st->display_pref == GFX_DISPLAY_AGA ? 320 : 640);
    h = st->gfx_req_h > 0 ? st->gfx_req_h : (st->display_pref == GFX_DISPLAY_AGA ? 256 : 480);
    d = st->gfx_req_d > 0 ? st->gfx_req_d : (st->display_pref == GFX_DISPLAY_AGA ? 8 : 4);
    if (!is_explicit_mode && st->gfx_req_w == 0) {
        if (st->display_pref == GFX_DISPLAY_AGA) { w = 320; h = 256; d = 8; }
        else { w = 640; h = 256; d = 4; }
    }
    if (!st->gfx) {
        st->gfx = gfx_create_context(w, h, d);
        if (!st->gfx) {
            ab_raise_error(st, ERR_OUT_OF_MEMORY);
            return -1;
        }
    }
    if (!st->gfx->open) {
        if (gfx_plat_open(st->gfx, st->display_pref, w, h, d, 0,
                          "ABasiC Output", st->gfx_error, sizeof(st->gfx_error)) < 0) {
            char msg[320];
            snprintf(msg, sizeof(msg), "ABasiC: %s\n", st->gfx_error);
            ab_print_text(st, msg);
            ab_raise_error(st, ERR_SYSTEM_ERROR);
            return -1;
        }
        gfx_clear(st->gfx, 0);
        gfx_plat_sync_palette(st->gfx);
        st->gfx_auto_opened = 1;
    }
    st->has_graphics_output = 1;
    return 0;
}

static int parse_file_num_arg(AbState *st, const char **pp, int *out_fn)
{
    const char *p = ab_skip_ws(*pp);
    int32_t fn;
    if (*p == '#') p++;
    if (ab_eval_int(st, &p, &fn) < 0) return -1;
    if (fn < 1 || fn > ABASIC_MAX_FILES) {
        ab_raise_error(st, ERR_BAD_FILE_NUM);
        return -1;
    }
    *out_fn = (int)fn;
    *pp = p;
    return 0;
}

static int parse_coord_pair(AbState *st, const char **pp, int32_t *ox, int32_t *oy)
{
    const char *p = ab_skip_ws(*pp);
    if (ab_eval_int(st, &p, ox) < 0) return -1;
    p = ab_skip_ws(p);
    if (*p != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
    p++;
    if (ab_eval_int(st, &p, oy) < 0) return -1;
    *pp = p;
    return 0;
}

static int parse_lvalue(AbState *st, const char **pp, AbVar **out_var,
                        void **out_eptr, char *out_name, size_t ncap, int *is_whole_array)
{
    const char *p = ab_skip_ws(*pp);
    char name[128];
    AbType vtype = AB_TYPE_NONE;
    if (is_whole_array) *is_whole_array = 0;
    if (!ab_parse_ident(p, name, sizeof(name), &vtype, &p)) {
        ab_raise_error(st, ERR_VAR_REQUIRED);
        return -1;
    }
    if (out_name) snprintf(out_name, ncap, "%s", name);
    p = ab_skip_ws(p);
    if (*p == '(') {
        const char *q = ab_skip_ws(p + 1);
        if (*q == ')') {
            /* Whole array syntax: arr%() */
            char arr_key[132];
            AbVar *arr;
            snprintf(arr_key, sizeof(arr_key), "%s()", name);
            arr = ab_var_find(st, arr_key);
            if (is_whole_array) *is_whole_array = 1;
            *out_var = arr;
            *out_eptr = arr ? arr->arr_data : NULL;
            *pp = q + 1;
            return 0;
        }
        {
            int32_t idxs[ABASIC_MAX_DIMS];
            int nd = 0;
            char arr_key[132];
            AbVar *arr;
            void *eptr;
            p++;
            for (;;) {
                if (nd >= ABASIC_MAX_DIMS) { ab_raise_error(st, ERR_SUBSCRIPT); return -1; }
                if (ab_eval_int(st, &p, &idxs[nd]) < 0) return -1;
                nd++;
                p = ab_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == ')') { p++; break; }
                ab_raise_error(st, ERR_PAREN_REQ);
                return -1;
            }
            snprintf(arr_key, sizeof(arr_key), "%s()", name);
            arr = ab_var_find(st, arr_key);
            if (!arr) {
                int32_t defs[ABASIC_MAX_DIMS];
                int d;
                for (d = 0; d < nd; ++d) defs[d] = 10;
                if (ab_var_dim(st, name, vtype, nd, defs) < 0) return -1;
                arr = ab_var_find(st, arr_key);
            }
            eptr = ab_var_elem_ptr(st, arr, nd, idxs, 0);
            if (!eptr) return -1;
            *out_var = arr;
            *out_eptr = eptr;
            *pp = p;
            return 0;
        }
    }
    *out_var = ab_var_get_or_create(st, name, vtype);
    if (!*out_var) return -1;
    *out_eptr = &(*out_var)->scalar;
    *pp = p;
    return 0;
}

static void emit_out(AbState *st, int file_num, const char *s, size_t len)
{
    if (file_num > 0) {
        ab_file_write_str(st, file_num, s, len);
    } else if (st->gfx && st->gfx->open && !st->gfx->is_ide &&
               st->cmd_file == 0 && st->has_graphics_output) {
        st->gfx->inverse = st->print_inverse;
        st->gfx->graphic_text = st->graphic_mode;
        gfx_print_str(st->gfx, s, len);
    } else {
        ab_print_len(st, s, len);
    }
}

static void emit_str(AbState *st, int file_num, const char *s)
{
    emit_out(st, file_num, s, strlen(s));
}

/* DATA/READ scanner */
static int read_next_data_item(AbState *st, char *out, size_t cap, int *was_quoted)
{
    if (was_quoted) *was_quoted = 0;
    while ((size_t)st->data_line_idx < st->line_count) {
        const char *line = st->lines[st->data_line_idx].text;
        const char *p = line + st->data_off;
        if (!st->data_started) {
            /* Find DATA keyword on this line */
            const char *q = p;
            int found = 0;
            while (*q) {
                q = ab_skip_ws(q);
                if (ab_is_kw(q, "DATA", &q)) { found = 1; break; }
                q = ab_find_stmt_end(q);
                if (*q == ':') q++;
            }
            if (!found) {
                st->data_line_idx++;
                st->data_off = 0;
                continue;
            }
            st->data_started = 1;
            p = q;
        }
        p = ab_skip_ws(p);
        if (*p == '\0' || *p == ':' || *p == '\'') {
            st->data_started = 0;
            if (*p == ':') st->data_off = (size_t)(p + 1 - line);
            else { st->data_line_idx++; st->data_off = 0; }
            continue;
        }
        {
            size_t len = 0;
            if (*p == '"') {
                if (was_quoted) *was_quoted = 1;
                p++;
                while (*p && *p != '"') {
                    if (len + 1 < cap) out[len++] = *p;
                    p++;
                }
                if (*p == '"') p++;
                p = ab_skip_ws(p);
                if (*p == ',') p++;
            } else {
                while (*p && *p != ',' && *p != ':' && *p != '\'') {
                    if (len + 1 < cap) out[len++] = *p;
                    p++;
                }
                while (len > 0 && (out[len - 1] == ' ' || out[len - 1] == '\t')) len--;
                if (*p == ',') p++;
            }
            out[len] = '\0';
            st->data_off = (size_t)(p - line);
            if (*p == '\0') {
                st->data_started = 0;
                st->data_line_idx++;
                st->data_off = 0;
            }
            return 0;
        }
    }
    ab_raise_error(st, ERR_OUT_OF_DATA);
    return -1;
}

static int exec_print(AbState *st, const char **pp, int file_num, int is_write)
{
    const char *p = ab_skip_ws(*pp);
    int suppress_nl = 0;
    int first_item = 1;
    char *using_fmt = NULL;
    size_t using_pos = 0;

    if (ab_is_kw(p, "USING", &p)) {
        uint16_t ulen = 0;
        if (ab_eval_str(st, &p, &using_fmt, &ulen) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ';') p++;
    }

    while (*p && *p != ':' && *p != '\'' && !ab_peek_kw(p, "ELSE")) {
        const char *after;
        if (*p == ';') { suppress_nl = 1; p++; p = ab_skip_ws(p); continue; }
        if (*p == ',') {
            suppress_nl = 1;
            if (is_write) emit_str(st, file_num, ",");
            else {
                int next_zone = ((st->col / 14) + 1) * 14;
                while (st->col < next_zone && file_num == 0) emit_str(st, 0, " ");
                if (file_num > 0) emit_str(st, file_num, ",");
            }
            p++;
            p = ab_skip_ws(p);
            continue;
        }
        suppress_nl = 0;
        if (ab_is_kw(p, "AT", &after) && *ab_skip_ws(after) == '(') {
            int32_t x, y;
            p = ab_skip_ws(after) + 1;
            if (parse_coord_pair(st, &p, &x, &y) < 0) { free(using_fmt); return -1; }
            p = ab_skip_ws(p);
            if (*p != ')') { free(using_fmt); ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
            if (file_num == 0) {
                if (st->gfx && st->gfx->open && !st->gfx->is_ide && st->has_graphics_output) {
                    st->gfx->graphic_text = st->graphic_mode;
                    gfx_print_at(st->gfx, x, y);
                } else {
                    char esc[32];
                    snprintf(esc, sizeof(esc), "\x1b[%ld;%ldH", (long)(y + 1), (long)(x + 1));
                    ab_print_text(st, esc);
                }
            }
            continue;
        }
        if (ab_is_kw(p, "INVERSE", &after) && *ab_skip_ws(after) == '(') {
            int32_t inv;
            p = ab_skip_ws(after) + 1;
            if (ab_eval_int(st, &p, &inv) < 0) { free(using_fmt); return -1; }
            p = ab_skip_ws(p);
            if (*p != ')') { free(using_fmt); ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
            st->print_inverse = inv ? 1 : 0;
            if (st->gfx) st->gfx->inverse = st->print_inverse;
            continue;
        }
        if (ab_is_kw(p, "TAB", &after) && *ab_skip_ws(after) == '(') {
            int32_t target;
            p = ab_skip_ws(after) + 1;
            if (ab_eval_int(st, &p, &target) < 0) { free(using_fmt); return -1; }
            p = ab_skip_ws(p);
            if (*p != ')') { free(using_fmt); ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
            target--;
            if (target < 0) target = 0;
            while (st->col < target) emit_str(st, file_num, " ");
            continue;
        }
        if (ab_is_kw(p, "SPC", &after) && *ab_skip_ws(after) == '(') {
            int32_t cnt, k;
            p = ab_skip_ws(after) + 1;
            if (ab_eval_int(st, &p, &cnt) < 0) { free(using_fmt); return -1; }
            p = ab_skip_ws(p);
            if (*p != ')') { free(using_fmt); ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
            for (k = 0; k < cnt; ++k) emit_str(st, file_num, " ");
            continue;
        }

        {
            AbValue v;
            if (ab_eval_expr(st, &p, &v) < 0) { free(using_fmt); return -1; }
            if (using_fmt) {
                char fbuf[512];
                size_t consumed = 0;
                if (using_fmt[using_pos] == '\0') using_pos = 0;
                ab_format_using(using_fmt + using_pos, &v, fbuf, sizeof(fbuf), &consumed);
                using_pos += consumed;
                emit_str(st, file_num, fbuf);
            } else if (is_write) {
                if (!first_item) emit_str(st, file_num, ",");
                if (v.type == AB_TYPE_STR) {
                    emit_str(st, file_num, "\"");
                    emit_out(st, file_num, v.v.s.data, v.v.s.len);
                    emit_str(st, file_num, "\"");
                } else {
                    char nbuf[64];
                    ab_format_number(ab_val_to_double(st, &v), v.type, nbuf, sizeof(nbuf));
                    emit_str(st, file_num, nbuf);
                }
            } else {
                if (v.type == AB_TYPE_STR) {
                    emit_out(st, file_num, v.v.s.data, v.v.s.len);
                } else {
                    char nbuf[64];
                    double dv = ab_val_to_double(st, &v);
                    ab_format_number(dv, v.type, nbuf, sizeof(nbuf));
                    if (dv >= 0.0) emit_str(st, file_num, " ");
                    emit_str(st, file_num, nbuf);
                    emit_str(st, file_num, " ");
                }
            }
            ab_val_free(&v);
            first_item = 0;
        }
        p = ab_skip_ws(p);
    }

    if (using_fmt && using_fmt[using_pos] != '\0') {
        /* Trailing literal text inside USING format */
        char tail[256];
        size_t op = 0;
        const char *q = using_fmt + using_pos;
        while (*q && op + 1 < sizeof(tail)) {
            if (*q == '_' && q[1]) q++;
            tail[op++] = *q++;
        }
        tail[op] = '\0';
        emit_str(st, file_num, tail);
    }
    free(using_fmt);

    if (!suppress_nl) {
        emit_str(st, file_num, "\n");
        st->print_inverse = 0;
        if (st->gfx) st->gfx->inverse = 0;
    }
    *pp = p;
    return 0;
}

static int exec_graphics_stmt(AbState *st, const char *kw, const char **pp)
{
    const char *p = ab_skip_ws(*pp);

    if (strcmp(kw, "SCREEN") == 0) {
        int32_t mode = 0, depth = 4, top = 0;
        int w = 320, h = 256;
        if (ab_eval_int(st, &p, &mode) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') { p++; if (ab_eval_int(st, &p, &depth) < 0) return -1; }
        p = ab_skip_ws(p);
        if (*p == ',') { p++; if (ab_eval_int(st, &p, &top) < 0) return -1; }
        if (depth < 1) depth = 1;
        if (depth > 8) depth = 8;
        switch (mode) {
        case 0: w = 320; h = (st->display_pref == GFX_DISPLAY_RTG) ? 200 : 256; break;
        case 1: w = 640; h = 256; break;
        case 2: w = 640; h = 512; break;
        case 3: w = 640; h = 480; break;
        case 4: w = 800; h = 600; break;
        default: ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1;
        }
        st->gfx_req_w = w;
        st->gfx_req_h = h;
        st->gfx_req_d = depth;
        if (st->gfx && st->gfx->open && !st->gfx->is_ide) {
            gfx_plat_close(st->gfx);
            gfx_resize_buffer(st->gfx, w, h, depth);
        }
        if (ab_ensure_gfx(st, 1) < 0) return -1;
        gfx_reset_state(st->gfx);
        st->gfx->screen_top = top;
        gfx_clear(st->gfx, 0);
        gfx_plat_sync_palette(st->gfx);
        gfx_plat_present(st->gfx);
        *pp = p;
        return 0;
    }

    if (strcmp(kw, "WINDOW") == 0) {
        int fn = 0;
        int32_t x, y, w, h;
        char *title = NULL;
        uint16_t tlen = 0;
        if (ab_ensure_gfx(st, 0) < 0) return -1;
        if (parse_file_num_arg(st, &p, &fn) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &x) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &y) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &w) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &h) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_str(st, &p, &title, &tlen) < 0) return -1;
        }
        gfx_open_window(st->gfx, fn < GFX_MAX_WINDOWS ? fn : (GFX_MAX_WINDOWS - 1),
                        x, y, w, h, title ? title : "");
        free(title);
        {
            AbFile *f = ab_file_get(st, fn);
            if (f) {
                if (f->mode != AB_FMODE_CLOSED) ab_file_close(st, fn);
                f->mode = AB_FMODE_WINDOW;
                f->win_id = fn < GFX_MAX_WINDOWS ? fn : (GFX_MAX_WINDOWS - 1);
            }
        }
        gfx_plat_present(st->gfx);
        *pp = p;
        return 0;
    }

    if (ab_ensure_gfx(st, 0) < 0) return -1;

    if (strcmp(kw, "PENA") == 0) {
        int32_t c;
        if (ab_eval_int(st, &p, &c) < 0) return -1;
        st->gfx->pen_a = c & 0xff;
    } else if (strcmp(kw, "PENB") == 0) {
        int32_t c;
        if (ab_eval_int(st, &p, &c) < 0) return -1;
        st->gfx->pen_b = c & 0xff;
    } else if (strcmp(kw, "PENO") == 0) {
        int32_t c;
        if (ab_eval_int(st, &p, &c) < 0) return -1;
        st->gfx->pen_o = c & 0xff;
    } else if (strcmp(kw, "RGB") == 0) {
        int32_t reg, r, g, b;
        if (ab_eval_int(st, &p, &reg) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &r) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &g) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &b) < 0) return -1;
        if (reg < 0 || reg > 255) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        gfx_set_rgb4(st->gfx, reg, r, g, b);
        gfx_plat_sync_palette(st->gfx);
    } else if (strcmp(kw, "DRAWMODE") == 0) {
        int32_t m;
        if (ab_eval_int(st, &p, &m) < 0) return -1;
        if (m < 0 || m > 2) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        st->gfx->draw_mode = m;
    } else if (strcmp(kw, "OUTLINE") == 0) {
        int32_t o;
        if (ab_eval_int(st, &p, &o) < 0) return -1;
        st->gfx->outline = o ? 1 : 0;
    } else if (strcmp(kw, "FONT") == 0) {
        int32_t f;
        if (ab_eval_int(st, &p, &f) < 0) return -1;
        if (f < 0 || f > 2) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        /* Errata R-105: FONT clears active screen/window */
        gfx_set_font(st->gfx, f);
        gfx_plat_present(st->gfx);
    } else if (strcmp(kw, "LINEPAT") == 0) {
        int32_t pat;
        if (ab_eval_int(st, &p, &pat) < 0) return -1;
        st->gfx->line_pat = (uint16_t)(pat & 0xffff);
    } else if (strcmp(kw, "PATTERN") == 0) {
        int32_t rows;
        AbVar *arr = NULL;
        void *eptr = NULL;
        int whole = 0, i;
        if (ab_eval_int(st, &p, &rows) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_lvalue(st, &p, &arr, &eptr, NULL, 0, &whole) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT) {
            ab_raise_error(st, ERR_TYPE_MISMATCH);
            return -1;
        }
        if (rows < 1) rows = 1;
        if (rows > 16) rows = 16;
        if ((size_t)rows > arr->total_elems) rows = (int32_t)arr->total_elems;
        st->gfx->fill_pat_rows = rows;
        for (i = 0; i < rows; ++i) {
            st->gfx->fill_pat[i] = (uint16_t)(((int32_t *)arr->arr_data)[i] & 0xffff);
        }
    } else if (strcmp(kw, "LOCATE") == 0) {
        int32_t x, y;
        int has_paren = (*p == '(');
        if (has_paren) p++;
        if (parse_coord_pair(st, &p, &x, &y) < 0) return -1;
        if (has_paren) {
            p = ab_skip_ws(p);
            if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
        }
        st->gfx->cur_px = x;
        st->gfx->cur_py = y;
    } else if (strcmp(kw, "DRAW") == 0) {
        int32_t x0 = st->gfx->cur_px, y0 = st->gfx->cur_py;
        int32_t x1, y1, color = st->gfx->pen_a;
        int has_paren = (*p == '(');
        int is_to = 0;
        if (has_paren) p++;
        p = ab_skip_ws(p);
        if (ab_is_kw(p, "TO", &p)) is_to = 1;
        if (parse_coord_pair(st, &p, &x1, &y1) < 0) return -1;
        if (!is_to) {
            x0 = x1; y0 = y1;
            gfx_plot(st->gfx, x0, y0, color);
            st->gfx->cur_px = x0; st->gfx->cur_py = y0;
        } else {
            gfx_line(st->gfx, x0, y0, x1, y1, color, 1);
            x0 = x1; y0 = y1;
        }
        while (ab_is_kw(p, "TO", &p)) {
            if (parse_coord_pair(st, &p, &x1, &y1) < 0) return -1;
            gfx_line(st->gfx, x0, y0, x1, y1, color, 1);
            x0 = x1; y0 = y1;
        }
        if (has_paren) {
            p = ab_skip_ws(p);
            if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
        }
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_int(st, &p, &color) < 0) return -1;
        }
        st->gfx->cur_px = x0;
        st->gfx->cur_py = y0;
        gfx_plat_present(st->gfx);
    } else if (strcmp(kw, "BOX") == 0) {
        int32_t x0 = st->gfx->cur_px, y0 = st->gfx->cur_py;
        int32_t x1, y1, fill = 0;
        if (*p != '(') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        if (parse_coord_pair(st, &p, &x1, &y1) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ';') {
            x0 = x1; y0 = y1;
            p++;
            if (parse_coord_pair(st, &p, &x1, &y1) < 0) return -1;
        }
        p = ab_skip_ws(p);
        if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_int(st, &p, &fill) < 0) return -1;
        }
        /* Errata R-100: omits first corner -> uses current pixel cursor */
        gfx_box(st->gfx, x0, y0, x1, y1, fill);
        st->gfx->cur_px = x1;
        st->gfx->cur_py = y1;
        gfx_plat_present(st->gfx);
    } else if (strcmp(kw, "CIRCLE") == 0) {
        int32_t cx = st->gfx->cur_px, cy = st->gfx->cur_py, r;
        double aspect = 1.0;
        if (*p == '(') {
            p++;
            if (parse_coord_pair(st, &p, &cx, &cy) < 0) return -1;
            p = ab_skip_ws(p);
            if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
            p = ab_skip_ws(p);
            if (*p == ',') p++;
        }
        if (ab_eval_int(st, &p, &r) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_num(st, &p, &aspect) < 0) return -1;
        }
        gfx_circle(st->gfx, cx, cy, r, aspect);
        gfx_plat_present(st->gfx);
    } else if (strcmp(kw, "AREA") == 0) {
        int xs[64], ys[64], count = 0;
        if (*p != '(') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        for (;;) {
            int32_t x, y;
            if (count >= 64) { ab_raise_error(st, ERR_TOO_MANY_ARGS); return -1; }
            if (parse_coord_pair(st, &p, &x, &y) < 0) return -1;
            xs[count] = x; ys[count] = y; count++;
            if (!ab_is_kw(p, "TO", &p)) break;
        }
        p = ab_skip_ws(p);
        if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        gfx_fill_polygon(st->gfx, xs, ys, count);
        gfx_plat_present(st->gfx);
    } else if (strcmp(kw, "MAT") == 0) {
        int is_area = 0;
        int32_t npts;
        AbVar *arr = NULL;
        void *eptr = NULL;
        int whole = 0;
        if (ab_is_kw(p, "AREA", &p)) is_area = 1;
        else if (ab_is_kw(p, "DRAW", &p)) is_area = 0;
        else { ab_raise_error(st, ERR_SYNTAX); return -1; }
        if (ab_eval_int(st, &p, &npts) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_lvalue(st, &p, &arr, &eptr, NULL, 0, &whole) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT || npts < 2 ||
            (size_t)(npts * 2) > arr->total_elems) {
            ab_raise_error(st, ERR_SUBSCRIPT);
            return -1;
        }
        {
            int32_t *pts = (int32_t *)arr->arr_data;
            int i;
            if (is_area) {
                int *xs = (int *)malloc((size_t)npts * sizeof(int));
                int *ys = (int *)malloc((size_t)npts * sizeof(int));
                for (i = 0; i < npts; ++i) { xs[i] = pts[i * 2]; ys[i] = pts[i * 2 + 1]; }
                gfx_fill_polygon(st->gfx, xs, ys, npts);
                free(xs); free(ys);
            } else {
                for (i = 0; i < npts - 1; ++i) {
                    gfx_line(st->gfx, pts[i * 2], pts[i * 2 + 1],
                             pts[(i + 1) * 2], pts[(i + 1) * 2 + 1],
                             st->gfx->pen_a, 1);
                }
                st->gfx->cur_px = pts[(npts - 1) * 2];
                st->gfx->cur_py = pts[(npts - 1) * 2 + 1];
            }
        }
        gfx_plat_present(st->gfx);
    } else if (strcmp(kw, "PAINT") == 0) {
        int32_t x, y, mode = 0;
        if (*p != '(') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        if (parse_coord_pair(st, &p, &x, &y) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_int(st, &p, &mode) < 0) return -1;
        }
        gfx_paint(st->gfx, x, y, mode);
        gfx_plat_present(st->gfx);
    } else if (strcmp(kw, "SSHAPE") == 0) {
        int32_t x0, y0, x1, y1;
        AbVar *arr = NULL;
        void *eptr = NULL;
        int whole = 0, err = 0;
        if (*p != '(') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        if (parse_coord_pair(st, &p, &x0, &y0) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p != ';' && *p != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p++;
        if (parse_coord_pair(st, &p, &x1, &y1) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_lvalue(st, &p, &arr, &eptr, NULL, 0, &whole) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT) {
            ab_raise_error(st, ERR_TYPE_MISMATCH);
            return -1;
        }
        gfx_sshape(st->gfx, x0, y0, x1, y1, (int32_t *)arr->arr_data,
                   arr->total_elems, &err);
        if (err) { ab_raise_error(st, ERR_SUBSCRIPT); return -1; }
    } else if (strcmp(kw, "GSHAPE") == 0) {
        int32_t x, y, mode = st->gfx->draw_mode;
        AbVar *arr = NULL;
        void *eptr = NULL;
        int whole = 0, err = 0;
        if (*p != '(') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        if (parse_coord_pair(st, &p, &x, &y) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_lvalue(st, &p, &arr, &eptr, NULL, 0, &whole) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT) {
            ab_raise_error(st, ERR_TYPE_MISMATCH);
            return -1;
        }
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_int(st, &p, &mode) < 0) return -1;
        }
        gfx_gshape(st->gfx, x, y, (const int32_t *)arr->arr_data,
                   arr->total_elems, mode, &err);
        if (err) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        gfx_plat_present(st->gfx);
    } else if (strcmp(kw, "ANIMATE") == 0) {
        /* Errata R-96: explicitly noted ANIMATE may not be implemented */
        ab_print_text(st, "ANIMATE is not implemented in this version (see Rev-A Errata R-96)\n");
        p = ab_find_stmt_end(p);
    } else if (strcmp(kw, "ASK") == 0) {
        if (ab_is_kw(p, "CURSOR", &p)) {
            AbVar *vx, *vy; void *ex, *ey;
            if (parse_lvalue(st, &p, &vx, &ex, NULL, 0, NULL) < 0) return -1;
            if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
            p = ab_skip_ws(p) + 1;
            if (parse_lvalue(st, &p, &vy, &ey, NULL, 0, NULL) < 0) return -1;
            AbValue a = ab_val_int(st->gfx->cur_px), b = ab_val_int(st->gfx->cur_py);
            ab_assign_value(st, vx, ex, &a);
            ab_assign_value(st, vy, ey, &b);
        } else if (ab_is_kw(p, "MOUSE", &p)) {
            AbVar *vx, *vy; void *ex, *ey;
            GfxEvent ev;
            while (gfx_plat_poll_event(st->gfx, &ev)) {
                if (ev.type == GFX_EVT_MOUSE_DOWN && ev.button == 0) {
                    st->gfx->mouse_clicked = 1;
                    st->gfx->mouse_click_x = ev.x;
                    st->gfx->mouse_click_y = ev.y;
                }
            }
            if (parse_lvalue(st, &p, &vx, &ex, NULL, 0, NULL) < 0) return -1;
            if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
            p = ab_skip_ws(p) + 1;
            if (parse_lvalue(st, &p, &vy, &ey, NULL, 0, NULL) < 0) return -1;
            AbValue a = ab_val_int(st->gfx->mouse_clicked ? st->gfx->mouse_click_x : st->gfx->mouse_x);
            AbValue b = ab_val_int(st->gfx->mouse_clicked ? st->gfx->mouse_click_y : st->gfx->mouse_y);
            st->gfx->mouse_clicked = 0;
            ab_assign_value(st, vx, ex, &a);
            ab_assign_value(st, vy, ey, &b);
        } else if (ab_is_kw(p, "RGB", &p)) {
            int32_t reg;
            int r, g, b;
            AbVar *vr, *vg, *vb; void *er, *eg, *eb;
            if (ab_eval_int(st, &p, &reg) < 0) return -1;
            if (reg < 0 || reg > 31) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
            if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
            p = ab_skip_ws(p) + 1;
            if (parse_lvalue(st, &p, &vr, &er, NULL, 0, NULL) < 0) return -1;
            if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
            p = ab_skip_ws(p) + 1;
            if (parse_lvalue(st, &p, &vg, &eg, NULL, 0, NULL) < 0) return -1;
            if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
            p = ab_skip_ws(p) + 1;
            if (parse_lvalue(st, &p, &vb, &eb, NULL, 0, NULL) < 0) return -1;
            gfx_get_rgb4(st->gfx, reg, &r, &g, &b);
            AbValue ar = ab_val_int(r), ag = ab_val_int(g), abv = ab_val_int(b);
            ab_assign_value(st, vr, er, &ar);
            ab_assign_value(st, vg, eg, &ag);
            ab_assign_value(st, vb, eb, &abv);
        } else if (ab_is_kw(p, "WINDOW", &p)) {
            AbVar *vw, *vh; void *ew, *eh;
            int w = st->gfx->width, h = st->gfx->height;
            if (st->gfx->active_win > 0 && st->gfx->windows[st->gfx->active_win].active) {
                w = st->gfx->windows[st->gfx->active_win].inner_w;
                h = st->gfx->windows[st->gfx->active_win].inner_h;
            }
            if (parse_lvalue(st, &p, &vw, &ew, NULL, 0, NULL) < 0) return -1;
            if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
            p = ab_skip_ws(p) + 1;
            if (parse_lvalue(st, &p, &vh, &eh, NULL, 0, NULL) < 0) return -1;
            AbValue aw = ab_val_int(w), ah = ab_val_int(h);
            ab_assign_value(st, vw, ew, &aw);
            ab_assign_value(st, vh, eh, &ah);
        } else {
            ab_raise_error(st, ERR_SYNTAX);
            return -1;
        }
    }

    *pp = p;
    return 0;
}

int ab_exec_statement_str(AbState *st, const char *text, size_t start_off,
                          size_t *out_next_off, int *out_line_done)
{
    const char *p = ab_skip_ws(text + start_off);
    const char *after = NULL;
    if (out_line_done) *out_line_done = 0;

    if (*p == '\0' || *p == '\'') {
        if (out_line_done) *out_line_done = 1;
        if (out_next_off) *out_next_off = strlen(text);
        return 0;
    }
    if (*p == ':') {
        if (out_next_off) *out_next_off = (size_t)(p + 1 - text);
        return 0;
    }

    /* Record statement boundaries */
    st->cur_stmt_off = (size_t)(p - text);
    {
        const char *se = ab_find_stmt_end(p);
        st->next_stmt_off = (*se == ':') ? (size_t)(se + 1 - text) : (size_t)(se - text);
        if (out_next_off) *out_next_off = st->next_stmt_off;
    }

    if (ab_is_kw(p, "REM", &after)) {
        if (out_line_done) *out_line_done = 1;
        if (out_next_off) *out_next_off = strlen(text);
        return 0;
    }

    /* PRINT / ? */
    if (*p == '?' || ab_is_kw(p, "PRINT", &after)) {
        const char *q = (*p == '?') ? (p + 1) : after;
        int fnum = 0;
        q = ab_skip_ws(q);
        if (*q == '#') {
            if (parse_file_num_arg(st, &q, &fnum) < 0) return -1;
            q = ab_skip_ws(q);
            if (*q == ',') q++;
        }
        if (exec_print(st, &q, fnum, 0) < 0) return -1;
        p = q;
        goto stmt_done;
    }

    if (ab_is_kw(p, "WRITE", &after)) {
        int fnum = 0;
        p = ab_skip_ws(after);
        if (*p == '#') {
            if (parse_file_num_arg(st, &p, &fnum) < 0) return -1;
            if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p) + 1;
        }
        if (exec_print(st, &p, fnum, 1) < 0) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "LET", &after)) {
        p = ab_skip_ws(after);
        goto do_assign;
    }

    if (ab_is_kw(p, "END", &after)) {
        st->running = 0;
        st->paused = 0;
        ab_files_close_all(st);
        if (out_line_done) *out_line_done = 1;
        return 0;
    }

    if (ab_is_kw(p, "STOP", &after)) {
        st->stop_stmt = 1;
        ab_raise_error(st, ERR_STOP);
        return 0;
    }

    if (ab_is_kw(p, "SYSTEM", &after)) {
        st->exit_requested = 1;
        st->running = 0;
        ab_files_close_all(st);
        if (out_line_done) *out_line_done = 1;
        return 0;
    }

    if (ab_is_kw(p, "GOTO", &after)) {
        uint32_t ln;
        int idx;
        if (!ab_parse_line_number(after, &ln, &p)) {
            int32_t v;
            p = after;
            if (ab_eval_int(st, &p, &v) < 0) return -1;
            ln = (uint32_t)v;
        }
        idx = ab_prog_find_line(st, ln);
        if (idx < 0) { ab_raise_error(st, ERR_UNDEF_LINE); return -1; }
        st->next_line_idx = idx;
        st->next_stmt_off = 0;
        st->jump_taken = 1;
        return 0;
    }

    if (ab_is_kw(p, "GOSUB", &after)) {
        uint32_t ln;
        int idx;
        if (!ab_parse_line_number(after, &ln, &p)) { ab_raise_error(st, ERR_LINE_NUM_REQ); return -1; }
        idx = ab_prog_find_line(st, ln);
        if (idx < 0) { ab_raise_error(st, ERR_UNDEF_LINE); return -1; }
        if (st->gosub_sp >= ABASIC_MAX_GOSUB) { ab_raise_error(st, ERR_GOSUB_DEEP); return -1; }
        const char *se = ab_find_stmt_end(p);
        st->gosub_stack[st->gosub_sp].line_idx = st->cur_line_idx;
        st->gosub_stack[st->gosub_sp].stmt_off = (*se == ':') ? (size_t)(se + 1 - text) : (size_t)(se - text);
        st->gosub_stack[st->gosub_sp].is_error_handler = 0;
        st->gosub_sp++;
        st->next_line_idx = idx;
        st->next_stmt_off = 0;
        st->jump_taken = 1;
        return 0;
    }

    if (ab_is_kw(p, "RETURN", &after)) {
        if (st->gosub_sp <= 0) { ab_raise_error(st, ERR_RETURN_NO_GOSUB); return -1; }
        st->gosub_sp--;
        if (st->gosub_stack[st->gosub_sp].is_error_handler) st->in_error_handler = 0;
        st->next_line_idx = st->gosub_stack[st->gosub_sp].line_idx;
        st->next_stmt_off = st->gosub_stack[st->gosub_sp].stmt_off;
        st->jump_taken = 1;
        return 0;
    }

    if (ab_is_kw(p, "IF", &after)) {
        double cond;
        p = after;
        if (ab_eval_num(st, &p, &cond) < 0) return -1;
        p = ab_skip_ws(p);
        if (!ab_is_kw(p, "THEN", &p) && !ab_peek_kw(p, "GOTO")) {
            ab_raise_error(st, ERR_SYNTAX);
            return -1;
        }
        p = ab_skip_ws(p);
        if (cond != 0.0) {
            uint32_t ln;
            const char *la;
            if (ab_parse_line_number(p, &ln, &la) && (*ab_skip_ws(la) == '\0' || *ab_skip_ws(la) == ':' || ab_peek_kw(la, "ELSE"))) {
                int idx = ab_prog_find_line(st, ln);
                if (idx < 0) { ab_raise_error(st, ERR_UNDEF_LINE); return -1; }
                st->next_line_idx = idx;
                st->next_stmt_off = 0;
                st->jump_taken = 1;
                return 0;
            }
            /* Execute THEN clause until ELSE or end of line */
            {
                const char *q = p;
                while (*q) {
                    int ld = 0;
                    size_t nxt = 0;
                    q = ab_skip_ws(q);
                    if (ab_peek_kw(q, "ELSE") || *q == '\0' || *q == '\'') break;
                    if (ab_exec_statement_str(st, text, (size_t)(q - text), &nxt, &ld) < 0) return -1;
                    if (st->jump_taken || !st->running || ld) return 0;
                    q = text + nxt;
                }
            }
            if (out_line_done) *out_line_done = 1;
            if (out_next_off) *out_next_off = strlen(text);
            return 0;
        } else {
            /* Scan forward to matching ELSE outside quotes */
            int in_q = 0, depth = 0;
            const char *q = p;
            while (*q) {
                if (in_q) { if (*q == '"') in_q = 0; q++; continue; }
                if (*q == '"') { in_q = 1; q++; continue; }
                if (ab_is_kw(q, "IF", &after)) { depth++; q = after; continue; }
                if (ab_is_kw(q, "ELSE", &after)) {
                    if (depth == 0) {
                        uint32_t ln;
                        const char *la;
                        q = ab_skip_ws(after);
                        if (ab_parse_line_number(q, &ln, &la) && (*ab_skip_ws(la) == '\0' || *ab_skip_ws(la) == ':')) {
                            int idx = ab_prog_find_line(st, ln);
                            if (idx < 0) { ab_raise_error(st, ERR_UNDEF_LINE); return -1; }
                            st->next_line_idx = idx;
                            st->next_stmt_off = 0;
                            st->jump_taken = 1;
                            return 0;
                        }
                        if (out_next_off) *out_next_off = (size_t)(q - text);
                        return 0;
                    }
                    depth--;
                    q = after;
                    continue;
                }
                q++;
            }
            if (out_line_done) *out_line_done = 1;
            if (out_next_off) *out_next_off = strlen(text);
            return 0;
        }
    }

    if (ab_is_kw(p, "ELSE", &after)) {
        /* Reached ELSE after executing THEN branch -> skip rest of line */
        if (out_line_done) *out_line_done = 1;
        if (out_next_off) *out_next_off = strlen(text);
        return 0;
    }

    if (ab_is_kw(p, "FOR", &after)) {
        AbVar *var = NULL;
        void *eptr = NULL;
        double start_v, limit_v, step_v = 1.0;
        AbValue sv;
        int fidx;
        p = after;
        if (parse_lvalue(st, &p, &var, &eptr, NULL, 0, NULL) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p != '=') { ab_raise_error(st, ERR_SYNTAX); return -1; }
        p++;
        if (ab_eval_num(st, &p, &start_v) < 0) return -1;
        if (!ab_is_kw(p, "TO", &p)) { ab_raise_error(st, ERR_SYNTAX); return -1; }
        if (ab_eval_num(st, &p, &limit_v) < 0) return -1;
        if (ab_is_kw(p, "STEP", &p)) {
            if (ab_eval_num(st, &p, &step_v) < 0) return -1;
        }
        sv = ab_val_dbl(start_v);
        ab_assign_value(st, var, eptr, &sv);

        /* Replace existing FOR frame for same variable if present */
        for (fidx = st->for_sp - 1; fidx >= 0; --fidx) {
            if (st->for_stack[fidx].var == var) { st->for_sp = fidx; break; }
        }
        if (st->for_sp >= ABASIC_MAX_FOR) { ab_raise_error(st, ERR_TOO_MANY_FOR); return -1; }
        {
            const char *se = ab_find_stmt_end(p);
            st->for_stack[st->for_sp].var = var;
            st->for_stack[st->for_sp].limit = limit_v;
            st->for_stack[st->for_sp].step = step_v;
            st->for_stack[st->for_sp].line_idx = st->cur_line_idx;
            st->for_stack[st->for_sp].stmt_off = (*se == ':') ? (size_t)(se + 1 - text) : (size_t)(se - text);
            st->for_sp++;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "NEXT", &after)) {
        p = ab_skip_ws(after);
        for (;;) {
            AbForFrame *fr;
            AbValue cur_val, nv;
            double d;
            int done = 0;
            if (st->for_sp <= 0) { ab_raise_error(st, ERR_NEXT_NO_FOR); return -1; }
            fr = &st->for_stack[st->for_sp - 1];
            if (*p && *p != ':' && *p != '\'' && *p != ',' && !ab_peek_kw(p, "ELSE")) {
                char vname[128];
                AbType vt;
                const char *va;
                if (ab_parse_ident(p, vname, sizeof(vname), &vt, &va)) {
                    while (st->for_sp > 0 && ab_str_icmp(st->for_stack[st->for_sp - 1].var->name, vname) != 0) {
                        st->for_sp--;
                    }
                    if (st->for_sp <= 0) { ab_raise_error(st, ERR_NEXT_NO_FOR); return -1; }
                    fr = &st->for_stack[st->for_sp - 1];
                    p = va;
                }
            }
            cur_val = ab_read_elem(fr->var, &fr->var->scalar);
            d = ab_val_to_double(st, &cur_val) + fr->step;
            nv = ab_val_dbl(d);
            ab_assign_value(st, fr->var, &fr->var->scalar, &nv);
            if (fr->step >= 0.0) done = (d > fr->limit + 1e-12);
            else done = (d < fr->limit - 1e-12);
            if (!done) {
                st->next_line_idx = fr->line_idx;
                st->next_stmt_off = fr->stmt_off;
                st->jump_taken = 1;
                return 0;
            }
            st->for_sp--;
            p = ab_skip_ws(p);
            if (*p == ',') { p++; continue; }
            break;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "WHILE", &after)) {
        double cond;
        size_t woff = st->cur_stmt_off;
        p = after;
        if (ab_eval_num(st, &p, &cond) < 0) return -1;
        if (cond != 0.0) {
            if (st->while_sp == 0 || st->while_stack[st->while_sp - 1].line_idx != st->cur_line_idx ||
                st->while_stack[st->while_sp - 1].stmt_off != woff) {
                if (st->while_sp >= ABASIC_MAX_WHILE) { ab_raise_error(st, ERR_TOO_MANY_FOR); return -1; }
                st->while_stack[st->while_sp].line_idx = st->cur_line_idx;
                st->while_stack[st->while_sp].stmt_off = woff;
                st->while_sp++;
            }
            goto stmt_done;
        } else {
            /* Skip forward to matching WEND */
            int depth = 1;
            int li = st->cur_line_idx;
            size_t off = st->next_stmt_off;
            while ((size_t)li < st->line_count) {
                const char *q = st->lines[li].text + off;
                while (*q) {
                    const char *qa;
                    q = ab_skip_ws(q);
                    if (ab_is_kw(q, "WHILE", &qa)) depth++;
                    else if (ab_is_kw(q, "WEND", &qa)) {
                        depth--;
                        if (depth == 0) {
                            const char *se = ab_find_stmt_end(qa);
                            st->next_line_idx = li;
                            st->next_stmt_off = (*se == ':') ? (size_t)(se + 1 - st->lines[li].text)
                                                             : (size_t)(se - st->lines[li].text);
                            st->jump_taken = 1;
                            return 0;
                        }
                    }
                    q = ab_find_stmt_end(q);
                    if (*q == ':') q++;
                }
                li++;
                off = 0;
            }
            ab_raise_error(st, ERR_FOR_NO_NEXT);
            return -1;
        }
    }

    if (ab_is_kw(p, "WEND", &after)) {
        if (st->while_sp <= 0) { ab_raise_error(st, ERR_NEXT_NO_FOR); return -1; }
        st->next_line_idx = st->while_stack[st->while_sp - 1].line_idx;
        st->next_stmt_off = st->while_stack[st->while_sp - 1].stmt_off;
        st->jump_taken = 1;
        return 0;
    }

    if (ab_is_kw(p, "ON", &after)) {
        p = ab_skip_ws(after);
        if (ab_is_kw(p, "ERROR", &p)) {
            int is_gosub = 0;
            uint32_t ln = 0;
            if (ab_is_kw(p, "GOSUB", &p)) is_gosub = 1;
            else if (ab_is_kw(p, "GOTO", &p)) is_gosub = 0;
            else { ab_raise_error(st, ERR_SYNTAX); return -1; }
            if (!ab_parse_line_number(p, &ln, &p)) { ab_raise_error(st, ERR_LINE_NUM_REQ); return -1; }
            st->on_error_line = ln;
            st->on_error_is_gosub = is_gosub;
            goto stmt_done;
        } else {
            int32_t sel, cur = 1;
            int is_gosub = 0;
            uint32_t target = 0;
            if (ab_eval_int(st, &p, &sel) < 0) return -1;
            if (ab_is_kw(p, "GOSUB", &p)) is_gosub = 1;
            else if (ab_is_kw(p, "GOTO", &p)) is_gosub = 0;
            else { ab_raise_error(st, ERR_SYNTAX); return -1; }
            for (;;) {
                uint32_t ln;
                if (!ab_parse_line_number(p, &ln, &p)) { ab_raise_error(st, ERR_LINE_NUM_REQ); return -1; }
                if (cur == sel) target = ln;
                cur++;
                p = ab_skip_ws(p);
                if (*p == ',') { p++; continue; }
                break;
            }
            if (target > 0) {
                int idx = ab_prog_find_line(st, target);
                if (idx < 0) { ab_raise_error(st, ERR_UNDEF_LINE); return -1; }
                if (is_gosub) {
                    const char *se = ab_find_stmt_end(p);
                    if (st->gosub_sp >= ABASIC_MAX_GOSUB) { ab_raise_error(st, ERR_GOSUB_DEEP); return -1; }
                    st->gosub_stack[st->gosub_sp].line_idx = st->cur_line_idx;
                    st->gosub_stack[st->gosub_sp].stmt_off = (*se == ':') ? (size_t)(se + 1 - text) : (size_t)(se - text);
                    st->gosub_stack[st->gosub_sp].is_error_handler = 0;
                    st->gosub_sp++;
                }
                st->next_line_idx = idx;
                st->next_stmt_off = 0;
                st->jump_taken = 1;
                return 0;
            }
            goto stmt_done;
        }
    }

    if (ab_is_kw(p, "RESUME", &after)) {
        if (!st->in_error_handler && st->resume_line_idx < 0) {
            ab_raise_error(st, ERR_RESUME_NO_TRAP);
            return -1;
        }
        st->in_error_handler = 0;
        p = ab_skip_ws(after);
        if (ab_is_kw(p, "NEXT", &p)) {
            st->next_line_idx = st->resume_line_idx;
            st->next_stmt_off = strlen(st->lines[st->resume_line_idx].text);
            st->jump_taken = 1;
            return 0;
        }
        {
            uint32_t ln = 0;
            if (ab_parse_line_number(p, &ln, &p) && ln > 0) {
                int idx = ab_prog_find_line(st, ln);
                if (idx < 0) { ab_raise_error(st, ERR_UNDEF_LINE); return -1; }
                st->next_line_idx = idx;
                st->next_stmt_off = 0;
                st->jump_taken = 1;
                return 0;
            }
        }
        st->next_line_idx = st->resume_line_idx;
        st->next_stmt_off = st->resume_stmt_off;
        st->jump_taken = 1;
        return 0;
    }

    if (ab_is_kw(p, "ERROR", &after)) {
        int32_t code;
        p = after;
        if (ab_eval_int(st, &p, &code) < 0) return -1;
        ab_raise_error(st, code);
        return -1;
    }

    if (ab_is_kw(p, "DIM", &after)) {
        p = after;
        for (;;) {
            char name[128];
            AbType vt;
            int32_t ubs[ABASIC_MAX_DIMS];
            int nd = 0;
            if (!ab_parse_ident(p, name, sizeof(name), &vt, &p)) { ab_raise_error(st, ERR_VAR_REQUIRED); return -1; }
            p = ab_skip_ws(p);
            if (*p != '(') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
            for (;;) {
                if (nd >= ABASIC_MAX_DIMS) { ab_raise_error(st, ERR_SUBSCRIPT); return -1; }
                if (ab_eval_int(st, &p, &ubs[nd]) < 0) return -1;
                nd++;
                p = ab_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == ')') { p++; break; }
                ab_raise_error(st, ERR_PAREN_REQ); return -1;
            }
            if (ab_var_dim(st, name, vt, nd, ubs) < 0) return -1;
            p = ab_skip_ws(p);
            if (*p == ',') { p++; continue; }
            break;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "ERASE", &after)) {
        p = after;
        for (;;) {
            char name[128];
            AbType vt;
            if (!ab_parse_ident(p, name, sizeof(name), &vt, &p)) { ab_raise_error(st, ERR_VAR_REQUIRED); return -1; }
            if (ab_var_erase(st, name) < 0) return -1;
            p = ab_skip_ws(p);
            if (*p == ',') { p++; continue; }
            break;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "CLR", &after) || ab_is_kw(p, "CLEAR", &after)) {
        ab_vars_clear(st, 0);
        ab_fns_clear(st);
        st->for_sp = 0; st->while_sp = 0; st->gosub_sp = 0;
        p = after;
        goto stmt_done;
    }

    if (ab_is_kw(p, "COMMON", &after)) {
        p = after;
        for (;;) {
            char name[128];
            AbType vt;
            AbVar *v;
            if (!ab_parse_ident(p, name, sizeof(name), &vt, &p)) { ab_raise_error(st, ERR_VAR_REQUIRED); return -1; }
            p = ab_skip_ws(p);
            if (*p == '(' && *ab_skip_ws(p + 1) == ')') {
                char key[132];
                p = ab_skip_ws(p + 1) + 1;
                snprintf(key, sizeof(key), "%s()", name);
                v = ab_var_find(st, key);
                if (v) v->is_common = 1;
            } else {
                v = ab_var_get_or_create(st, name, vt);
                if (v) v->is_common = 1;
            }
            p = ab_skip_ws(p);
            if (*p == ',') { p++; continue; }
            break;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "OPTION", &after)) {
        p = ab_skip_ws(after);
        if (ab_is_kw(p, "BASE", &p)) {
            int32_t b;
            if (ab_eval_int(st, &p, &b) < 0) return -1;
            if (b != 0 && b != 1) { ab_raise_error(st, ERR_BAD_OPT_BASE); return -1; }
            st->option_base = b;
            goto stmt_done;
        }
        ab_raise_error(st, ERR_SYNTAX);
        return -1;
    }

    if (ab_is_kw(p, "RANDOMIZE", &after)) {
        p = ab_skip_ws(after);
        if (*p && *p != ':' && *p != '\'') {
            double seed;
            if (ab_eval_num(st, &p, &seed) < 0) return -1;
            st->rng_state = (uint32_t)(seed * 65537.0) ^ 0xA5A5A5A5U;
        } else {
            st->rng_state ^= 0x9E3779B9U;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "SWAP", &after)) {
        AbVar *v1, *v2; void *e1, *e2;
        int w1 = 0, w2 = 0;
        AbValue t1, t2;
        p = after;
        if (parse_lvalue(st, &p, &v1, &e1, NULL, 0, &w1) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_lvalue(st, &p, &v2, &e2, NULL, 0, &w2) < 0) return -1;
        /* Errata R-34: You can SWAP array values, but not the arrays themselves */
        if (w1 || w2) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        if (v1->type != v2->type) { ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        t1 = ab_read_elem(v1, e1);
        t2 = ab_read_elem(v2, e2);
        ab_assign_value(st, v1, e1, &t2);
        ab_assign_value(st, v2, e2, &t1);
        ab_val_free(&t1); ab_val_free(&t2);
        goto stmt_done;
    }

    if (ab_is_kw(p, "DEF", &after)) {
        char fname[128];
        AbType ftype;
        char *args[ABASIC_MAX_FN_ARGS];
        AbType argtypes[ABASIC_MAX_FN_ARGS];
        int na = 0;
        const char *se;
        char *expr;
        p = ab_skip_ws(after);
        if (!ab_parse_ident(p, fname, sizeof(fname), &ftype, &p)) { ab_raise_error(st, ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p);
        if (*p == '(') {
            p++;
            p = ab_skip_ws(p);
            if (*p != ')') {
                for (;;) {
                    char an[128];
                    AbType at;
                    if (na >= ABASIC_MAX_FN_ARGS) { ab_raise_error(st, ERR_TOO_MANY_ARGS); return -1; }
                    if (!ab_parse_ident(p, an, sizeof(an), &at, &p)) { ab_raise_error(st, ERR_VAR_REQUIRED); return -1; }
                    args[na] = ab_strdup(an);
                    argtypes[na] = at;
                    na++;
                    p = ab_skip_ws(p);
                    if (*p == ',') { p++; continue; }
                    if (*p == ')') { p++; break; }
                    ab_raise_error(st, ERR_PAREN_REQ); return -1;
                }
            } else {
                p++;
            }
        }
        p = ab_skip_ws(p);
        if (*p != '=') { ab_raise_error(st, ERR_SYNTAX); return -1; }
        p++;
        se = ab_find_stmt_end(p);
        expr = ab_strndup(p, (size_t)(se - p));
        ab_fn_define(st, fname, ftype, na, args, argtypes, expr);
        free(expr);
        while (na > 0) free(args[--na]);
        p = se;
        goto stmt_done;
    }

    if (ab_is_kw(p, "READ", &after)) {
        p = after;
        for (;;) {
            AbVar *v; void *e;
            char item[512];
            int quoted = 0;
            if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) return -1;
            if (read_next_data_item(st, item, sizeof(item), &quoted) < 0) return -1;
            if (v->type == AB_TYPE_STR) {
                AbValue sv = ab_val_str_copy(item, (uint16_t)strlen(item));
                ab_assign_value(st, v, e, &sv);
                ab_val_free(&sv);
            } else {
                AbValue nv = ab_val_dbl(strtod(item, NULL));
                ab_assign_value(st, v, e, &nv);
            }
            p = ab_skip_ws(p);
            if (*p == ',') { p++; continue; }
            break;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "DATA", &after)) {
        /* Skip DATA at runtime */
        p = ab_find_stmt_end(after);
        goto stmt_done;
    }

    if (ab_is_kw(p, "RESTORE", &after)) {
        uint32_t ln = 0;
        p = ab_skip_ws(after);
        if (ab_parse_line_number(p, &ln, &p) && ln > 0) {
            int idx = ab_prog_find_line(st, ln);
            if (idx < 0) { ab_raise_error(st, ERR_UNDEF_LINE); return -1; }
            st->data_line_idx = idx;
        } else {
            st->data_line_idx = 0;
        }
        st->data_off = 0;
        st->data_started = 0;
        goto stmt_done;
    }

    if (ab_is_kw(p, "INPUT", &after) || ab_is_kw(p, "LINE", &after)) {
        int is_line_input = 0;
        int fnum = 0;
        char *prompt = NULL;
        uint16_t plen = 0;
        if (ab_peek_kw(p, "LINE")) {
            is_line_input = 1;
            p = ab_skip_ws(after);
            if (!ab_is_kw(p, "INPUT", &p)) { ab_raise_error(st, ERR_SYNTAX); return -1; }
        } else {
            p = after;
        }
        p = ab_skip_ws(p);
        if (*p == '#') {
            if (parse_file_num_arg(st, &p, &fnum) < 0) return -1;
            if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p) + 1;
        } else if (*p == ';') {
            p++;
        }
        p = ab_skip_ws(p);
        if (fnum == 0 && *p == '"') {
            ab_parse_string_lit(p, &prompt, &plen, &p);
            p = ab_skip_ws(p);
            if (*p == ';' || *p == ',') p++;
        }
        if (is_line_input) {
            AbVar *v; void *e;
            char buf[ABASIC_MAX_LINE_LEN];
            if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) { free(prompt); return -1; }
            if (v->type != AB_TYPE_STR) { free(prompt); ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
            if (fnum > 0) {
                if (ab_file_read_line(st, fnum, buf, sizeof(buf)) < 0) { free(prompt); return -1; }
            } else {
                const char *pr = prompt ? prompt : "";
                if (st->in_fn) {
                    if (st->in_fn(st->io_ctx, pr, buf, sizeof(buf)) < 0) { free(prompt); ab_raise_error(st, ERR_BREAK); return -1; }
                } else {
                    if (*pr) emit_str(st, 0, pr);
                    if (!fgets(buf, sizeof(buf), stdin)) buf[0] = '\0';
                    size_t bl = strlen(buf);
                    while (bl > 0 && (buf[bl-1]=='\n'||buf[bl-1]=='\r')) buf[--bl] = '\0';
                }
            }
            AbValue sv = ab_val_str_copy(buf, (uint16_t)strlen(buf));
            ab_assign_value(st, v, e, &sv);
            ab_val_free(&sv);
            free(prompt);
            goto stmt_done;
        }
        if (fnum > 0) {
            for (;;) {
                AbVar *v; void *e;
                char tok[512];
                if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) { free(prompt); return -1; }
                if (ab_file_read_token(st, fnum, tok, sizeof(tok)) < 0) { free(prompt); return -1; }
                if (v->type == AB_TYPE_STR) {
                    AbValue sv = ab_val_str_copy(tok, (uint16_t)strlen(tok));
                    ab_assign_value(st, v, e, &sv);
                    ab_val_free(&sv);
                } else {
                    AbValue nv = ab_val_dbl(strtod(tok, NULL));
                    ab_assign_value(st, v, e, &nv);
                }
                p = ab_skip_ws(p);
                if (*p == ',') { p++; continue; }
                break;
            }
        } else {
            char linebuf[ABASIC_MAX_LINE_LEN];
            char prbuf[256];
            snprintf(prbuf, sizeof(prbuf), "%s? ", prompt ? prompt : "");
            if (st->in_fn) {
                if (st->in_fn(st->io_ctx, prbuf, linebuf, sizeof(linebuf)) < 0) { free(prompt); ab_raise_error(st, ERR_BREAK); return -1; }
            } else {
                emit_str(st, 0, prbuf);
                if (!fgets(linebuf, sizeof(linebuf), stdin)) linebuf[0] = '\0';
                size_t bl = strlen(linebuf);
                while (bl > 0 && (linebuf[bl-1]=='\n'||linebuf[bl-1]=='\r')) linebuf[--bl] = '\0';
            }
            {
                const char *lp = linebuf;
                for (;;) {
                    AbVar *v; void *e;
                    char item[512];
                    size_t il = 0;
                    if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) { free(prompt); return -1; }
                    lp = ab_skip_ws(lp);
                    if (*lp == '"') {
                        lp++;
                        while (*lp && *lp != '"' && il + 1 < sizeof(item)) item[il++] = *lp++;
                        if (*lp == '"') lp++;
                    } else {
                        while (*lp && *lp != ',' && il + 1 < sizeof(item)) item[il++] = *lp++;
                        while (il > 0 && (item[il-1]==' '||item[il-1]=='\t')) il--;
                    }
                    item[il] = '\0';
                    if (*ab_skip_ws(lp) == ',') lp = ab_skip_ws(lp) + 1;
                    if (v->type == AB_TYPE_STR) {
                        AbValue sv = ab_val_str_copy(item, (uint16_t)strlen(item));
                        ab_assign_value(st, v, e, &sv);
                        ab_val_free(&sv);
                    } else {
                        AbValue nv = ab_val_dbl(strtod(item, NULL));
                        ab_assign_value(st, v, e, &nv);
                    }
                    p = ab_skip_ws(p);
                    if (*p == ',') { p++; continue; }
                    break;
                }
            }
        }
        free(prompt);
        goto stmt_done;
    }

    if (ab_is_kw(p, "GETKEY", &after) || ab_is_kw(p, "GET", &after)) {
        int wait_key = ab_peek_kw(p, "GETKEY");
        p = ab_skip_ws(after);
        if (*p == '#') {
            int fnum = 0;
            if (parse_file_num_arg(st, &p, &fnum) < 0) return -1;
            p = ab_skip_ws(p);
            if (*p == ',') {
                AbVar *v; void *e;
                p++;
                if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) return -1;
                if (v->type == AB_TYPE_STR) {
                    AbFile *f = ab_file_get(st, fnum);
                    if (!f || f->mode != AB_FMODE_INPUT) { ab_raise_error(st, ERR_BAD_FILE_MODE); return -1; }
                    int ch = fgetc(f->fp);
                    if (ch == EOF) { ab_raise_error(st, ERR_EOF); return -1; }
                    f->seq_pos++;
                    char c = (char)ch;
                    AbValue sv = ab_val_str_copy(&c, 1);
                    ab_assign_value(st, v, e, &sv);
                    ab_val_free(&sv);
                } else {
                    int32_t rec = 0;
                    ab_file_rget(st, fnum, rec);
                }
            } else {
                ab_file_rget(st, fnum, 0);
            }
        } else {
            AbVar *v; void *e;
            int k = 0;
            if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) return -1;
            if (st->getkey_fn) k = st->getkey_fn(st->io_ctx, wait_key);
            else if (wait_key) { ab_sys_enable_raw_cli(1); k = fgetc(stdin); ab_sys_enable_raw_cli(0); }
            if (k < 0) k = 0;
            if (v->type == AB_TYPE_STR) {
                char c = (char)(k & 0xff);
                AbValue sv = ab_val_str_copy(k > 0 ? &c : "", k > 0 ? 1 : 0);
                ab_assign_value(st, v, e, &sv);
                ab_val_free(&sv);
            } else {
                AbValue nv = ab_val_int(k);
                ab_assign_value(st, v, e, &nv);
            }
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "SCNCLR", &after)) {
        if (st->gfx && st->gfx->open && !st->gfx->is_ide && st->has_graphics_output) {
            gfx_clear_window(st->gfx, st->gfx->active_win, st->gfx->pen_b);
            gfx_plat_present(st->gfx);
        } else {
            ab_print_text(st, "\x1b[2J\x1b[H");
            st->col = 0;
        }
        p = after;
        goto stmt_done;
    }

    if (ab_is_kw(p, "GRAPHIC", &after)) {
        int32_t gm;
        p = ab_skip_ws(after);
        if (*p == '(') {
            p++;
            if (ab_eval_int(st, &p, &gm) < 0) return -1;
            p = ab_skip_ws(p);
            if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
            p++;
        } else {
            if (ab_eval_int(st, &p, &gm) < 0) return -1;
        }
        st->graphic_mode = gm ? 1 : 0;
        if (st->gfx) st->gfx->graphic_text = st->graphic_mode;
        goto stmt_done;
    }

    if (ab_is_kw(p, "WIDTH", &after)) {
        int32_t w;
        p = after;
        if (ab_eval_int(st, &p, &w) < 0) return -1;
        if (w < 10 || w > 255) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        st->width = w;
        goto stmt_done;
    }

    if (ab_is_kw(p, "REPLACE$", &after) || ab_is_kw(p, "MID$", &after)) {
        AbVar *v; void *e;
        int32_t pos = 1, len = -1;
        char *rep = NULL;
        uint16_t rlen = 0;
        p = ab_skip_ws(after);
        if (*p != '(') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) return -1;
        if (v->type != AB_TYPE_STR) { ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &pos) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_int(st, &p, &len) < 0) return -1;
        }
        p = ab_skip_ws(p);
        if (*p != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        p++;
        p = ab_skip_ws(p);
        if (*p != '=') { ab_raise_error(st, ERR_SYNTAX); return -1; }
        p++;
        if (ab_eval_str(st, &p, &rep, &rlen) < 0) return -1;
        {
            AbString *s = (AbString *)e;
            if (pos >= 1 && pos <= s->hdr.len) {
                int32_t avail = s->hdr.len - (pos - 1);
                int32_t n = (len >= 0 && len < rlen) ? len : rlen;
                if (n > avail) n = avail;
                if (n > 0) memcpy(s->hdr.data + (pos - 1), rep, (size_t)n);
            }
        }
        free(rep);
        goto stmt_done;
    }

    /* File commands */
    if (ab_is_kw(p, "OPEN", &after)) {
        char *first = NULL, *mode = NULL, *path = NULL;
        uint16_t flen = 0, plen = 0;
        int fnum = 0;
        int32_t reclen = 128;
        p = ab_skip_ws(after);
        if (ab_eval_str(st, &p, &first, &flen) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') {
            /* ABasiC form: OPEN "mode", #n, "file" [, reclen] */
            mode = first;
            p++;
            if (parse_file_num_arg(st, &p, &fnum) < 0) { free(mode); return -1; }
            if (*ab_skip_ws(p) != ',') { free(mode); ab_raise_error(st, ERR_COMMA_REQ); return -1; }
            p = ab_skip_ws(p) + 1;
            if (ab_eval_str(st, &p, &path, &plen) < 0) { free(mode); return -1; }
            p = ab_skip_ws(p);
            if (*p == ',') {
                p++;
                if (ab_eval_int(st, &p, &reclen) < 0) { free(mode); free(path); return -1; }
            }
        } else if (ab_is_kw(p, "FOR", &p)) {
            /* Extended compatibility: OPEN "file" FOR INPUT|OUTPUT|APPEND|RANDOM AS #n [LEN = r] */
            path = first;
            if (ab_is_kw(p, "INPUT", &p)) mode = ab_strdup("I");
            else if (ab_is_kw(p, "OUTPUT", &p)) mode = ab_strdup("O");
            else if (ab_is_kw(p, "APPEND", &p)) mode = ab_strdup("A");
            else if (ab_is_kw(p, "RANDOM", &p)) mode = ab_strdup("R");
            else { free(path); ab_raise_error(st, ERR_BAD_FILE_MODE); return -1; }
            if (!ab_is_kw(p, "AS", &p)) { free(mode); free(path); ab_raise_error(st, ERR_SYNTAX); return -1; }
            if (parse_file_num_arg(st, &p, &fnum) < 0) { free(mode); free(path); return -1; }
            if (ab_is_kw(p, "LEN", &p)) {
                if (*ab_skip_ws(p) == '=') p = ab_skip_ws(p) + 1;
                if (ab_eval_int(st, &p, &reclen) < 0) { free(mode); free(path); return -1; }
            }
        } else {
            free(first);
            ab_raise_error(st, ERR_SYNTAX);
            return -1;
        }
        ab_file_open(st, fnum, mode, path, reclen);
        free(mode);
        free(path);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "APPEND", &after)) {
        int fnum;
        char *path = NULL;
        uint16_t plen = 0;
        p = after;
        if (parse_file_num_arg(st, &p, &fnum) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_str(st, &p, &path, &plen) < 0) return -1;
        ab_file_open(st, fnum, "A", path, 0);
        free(path);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "CLOSE", &after)) {
        p = ab_skip_ws(after);
        if (*p == '\0' || *p == ':' || *p == '\'' || ab_peek_kw(p, "ELSE")) {
            ab_files_close_all(st);
        } else {
            for (;;) {
                int fnum;
                if (parse_file_num_arg(st, &p, &fnum) < 0) return -1;
                ab_file_close(st, fnum);
                p = ab_skip_ws(p);
                if (*p == ',') { p++; continue; }
                break;
            }
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "CMD", &after)) {
        int32_t fn;
        p = after;
        if (*ab_skip_ws(p) == '#') p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &fn) < 0) return -1;
        if (fn < 0 || fn > ABASIC_MAX_FILES) { ab_raise_error(st, ERR_BAD_FILE_NUM); return -1; }
        st->cmd_file = fn;
        goto stmt_done;
    }

    if (ab_is_kw(p, "FIELD", &after)) {
        int fnum;
        AbFile *f;
        int32_t off = 0;
        p = after;
        if (parse_file_num_arg(st, &p, &fnum) < 0) return -1;
        f = ab_file_get(st, fnum);
        if (!f || f->mode != AB_FMODE_RANDOM || !f->field_buf) {
            ab_raise_error(st, ERR_BAD_FILE_MODE);
            return -1;
        }
        while (*ab_skip_ws(p) == ',') {
            int32_t fw;
            AbVar *v; void *e;
            AbString *s;
            p = ab_skip_ws(p) + 1;
            if (ab_eval_int(st, &p, &fw) < 0) return -1;
            if (!ab_is_kw(p, "AS", &p)) { ab_raise_error(st, ERR_SYNTAX); return -1; }
            if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) return -1;
            if (v->type != AB_TYPE_STR) { ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
            if (fw < 0 || off + fw > f->reclen) { ab_raise_error(st, ERR_FIELD_OVERFLOW); return -1; }
            s = (AbString *)e;
            if (!s->is_field && s->hdr.data) free(s->hdr.data);
            s->is_field = 1;
            s->field_file = (uint8_t)fnum;
            s->field_off = (uint16_t)off;
            s->field_len = (uint16_t)fw;
            s->hdr.data = (char *)(f->field_buf + off);
            s->hdr.len = (uint16_t)fw;
            s->cap = (uint16_t)fw;
            off += fw;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "LSET", &after) || ab_is_kw(p, "RSET", &after)) {
        int rj = ab_peek_kw(p, "RSET");
        AbVar *v; void *e;
        char *val = NULL;
        uint16_t vlen = 0;
        p = after;
        if (parse_lvalue(st, &p, &v, &e, NULL, 0, NULL) < 0) return -1;
        if (v->type != AB_TYPE_STR) { ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        if (*ab_skip_ws(p) != '=') { ab_raise_error(st, ERR_SYNTAX); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_str(st, &p, &val, &vlen) < 0) return -1;
        ab_str_assign_field_mode(st, (AbString *)e, val, vlen, rj);
        free(val);
        goto stmt_done;
    }

    if (ab_is_kw(p, "RGET", &after) || ab_is_kw(p, "RPUT", &after) || ab_is_kw(p, "PUT", &after)) {
        int is_put = ab_peek_kw(p, "RPUT") || ab_peek_kw(p, "PUT");
        int fnum;
        int32_t rec = 0;
        p = after;
        if (parse_file_num_arg(st, &p, &fnum) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_int(st, &p, &rec) < 0) return -1;
        }
        if (is_put) ab_file_rput(st, fnum, rec);
        else ab_file_rget(st, fnum, rec);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "BLOAD", &after)) {
        char *path = NULL; uint16_t plen = 0;
        int32_t addr = 0;
        p = after;
        if (ab_eval_str(st, &p, &path, &plen) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_eval_int(st, &p, &addr) < 0) { free(path); return -1; }
        }
        ab_file_bload(st, path, (uintptr_t)(uint32_t)addr);
        free(path);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "BSAVE", &after)) {
        char *path = NULL; uint16_t plen = 0;
        int32_t addr = 0, len = 0;
        p = after;
        if (ab_eval_str(st, &p, &path, &plen) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { free(path); ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &addr) < 0) { free(path); return -1; }
        if (*ab_skip_ws(p) != ',') { free(path); ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &len) < 0) { free(path); return -1; }
        ab_file_bsave(st, path, (uintptr_t)(uint32_t)addr, (uint32_t)len);
        free(path);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "CHDIR", &after)) {
        char *dir = NULL; uint16_t dlen = 0;
        p = after;
        if (ab_eval_str(st, &p, &dir, &dlen) < 0) return -1;
        ab_file_chdir(st, dir);
        free(dir);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "DIR", &after) || ab_is_kw(p, "DIRECTORY", &after)) {
        char *spec = NULL; uint16_t slen = 0;
        p = ab_skip_ws(after);
        if (*p == '"') {
            if (ab_eval_str(st, &p, &spec, &slen) < 0) return -1;
        }
        ab_file_dir(st, spec);
        free(spec);
        goto stmt_done;
    }

    if (ab_is_kw(p, "SCRATCH", &after)) {
        char *path = NULL; uint16_t plen = 0;
        p = after;
        if (ab_eval_str(st, &p, &path, &plen) < 0) return -1;
        ab_file_scratch(st, path);
        free(path);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "RENAME", &after)) {
        char *oldn = NULL, *newn = NULL;
        uint16_t ol = 0, nl = 0;
        p = after;
        if (ab_eval_str(st, &p, &oldn, &ol) < 0) return -1;
        p = ab_skip_ws(p);
        if (ab_is_kw(p, "TO", &p) || *p == ',') {
            if (*p == ',') p++;
        } else {
            free(oldn); ab_raise_error(st, ERR_SYNTAX); return -1;
        }
        if (ab_eval_str(st, &p, &newn, &nl) < 0) { free(oldn); return -1; }
        ab_file_rename(st, oldn, newn);
        free(oldn); free(newn);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    /* Program management / system commands */
    if (ab_is_kw(p, "NEW", &after)) {
        ab_files_close_all(st);
        ab_prog_clear(st);
        ab_vars_clear(st, 0);
        ab_fns_clear(st);
        p = after;
        goto stmt_done;
    }

    if (ab_is_kw(p, "LOAD", &after) || ab_is_kw(p, "MERGE", &after)) {
        int merge = ab_peek_kw(p, "MERGE");
        char fname[512];
        p = ab_skip_ws(after);
        if (*p == '"') {
            char *s = NULL; uint16_t sl = 0;
            if (ab_eval_str(st, &p, &s, &sl) < 0) return -1;
            snprintf(fname, sizeof(fname), "%s", s);
            free(s);
        } else {
            const char *se = ab_find_stmt_end(p);
            size_t fl = (size_t)(se - p);
            while (fl > 0 && isspace((unsigned char)p[fl-1])) fl--;
            if (fl >= sizeof(fname)) fl = sizeof(fname) - 1;
            memcpy(fname, p, fl); fname[fl] = '\0';
            p = se;
        }
        ab_prog_load(st, fname, merge, 1);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "SAVE", &after) || ab_is_kw(p, "REPLACE", &after)) {
        int allow_ovr = ab_peek_kw(p, "REPLACE");
        char fname[512];
        p = ab_skip_ws(after);
        if (*p == '"') {
            char *s = NULL; uint16_t sl = 0;
            if (ab_eval_str(st, &p, &s, &sl) < 0) return -1;
            snprintf(fname, sizeof(fname), "%s", s);
            free(s);
        } else if (*p && *p != ':') {
            const char *se = ab_find_stmt_end(p);
            size_t fl = (size_t)(se - p);
            while (fl > 0 && isspace((unsigned char)p[fl-1])) fl--;
            if (fl >= sizeof(fname)) fl = sizeof(fname) - 1;
            memcpy(fname, p, fl); fname[fl] = '\0';
            p = se;
        } else {
            fname[0] = '\0';
        }
        ab_prog_save(st, fname, allow_ovr, 1);
        if (st->err_trapped) return -1;
        goto stmt_done;
    }

    if (ab_is_kw(p, "CHAIN", &after)) {
        int merge = 0, keep_all = 0;
        char *path = NULL; uint16_t plen = 0;
        uint32_t start_ln = 0;
        p = ab_skip_ws(after);
        if (ab_is_kw(p, "MERGE", &p)) merge = 1;
        if (ab_eval_str(st, &p, &path, &plen) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            if (ab_parse_line_number(p, &start_ln, &p)) {
                p = ab_skip_ws(p);
            }
            if (*p == ',') p++;
            if (ab_is_kw(p, "ALL", &p)) keep_all = 1;
        }
        if (ab_prog_load(st, path, merge, 1) < 0) { free(path); return -1; }
        free(path);
        if (!keep_all) ab_vars_clear(st, 1);
        if (start_ln > 0) {
            int idx = ab_prog_find_line(st, start_ln);
            if (idx < 0) { ab_raise_error(st, ERR_UNDEF_LINE); return -1; }
            st->next_line_idx = idx;
        } else {
            st->next_line_idx = 0;
        }
        st->next_stmt_off = 0;
        st->jump_taken = 1;
        return 0;
    }

    if (ab_is_kw(p, "RUN", &after)) {
        uint32_t start_ln = 0;
        p = ab_skip_ws(after);
        if (*p == '"') {
            char *s = NULL; uint16_t sl = 0;
            if (ab_eval_str(st, &p, &s, &sl) < 0) return -1;
            if (ab_prog_load(st, s, 0, 1) < 0) { free(s); return -1; }
            free(s);
        } else if (isalpha((unsigned char)*p)) {
            char fname[512];
            const char *se = ab_find_stmt_end(p);
            size_t fl = (size_t)(se - p);
            while (fl > 0 && isspace((unsigned char)p[fl-1])) fl--;
            if (fl >= sizeof(fname)) fl = sizeof(fname) - 1;
            memcpy(fname, p, fl); fname[fl] = '\0';
            if (ab_prog_load(st, fname, 0, 1) < 0) return -1;
            p = se;
        } else if (ab_parse_line_number(p, &start_ln, &p)) {
            /* start at line */
        }
        ab_run_program(st, start_ln, 1);
        return 0;
    }

    if (ab_is_kw(p, "LIST", &after)) {
        uint32_t s = 0, e = 65535;
        int fnum = 0;
        p = ab_skip_ws(after);
        if (*p == '#') {
            if (parse_file_num_arg(st, &p, &fnum) < 0) return -1;
            if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p) + 1;
        }
        if (*p == '.') {
            s = e = st->last_erl;
            p++;
        } else if (*p && *p != ':' && *p != '\'') {
            if (ab_parse_line_number(p, &s, &p)) {
                p = ab_skip_ws(p);
                if (*p == '-') {
                    p++;
                    if (!ab_parse_line_number(p, &e, &p)) e = 65535;
                } else {
                    e = s;
                }
            } else if (*p == '-') {
                p++;
                ab_parse_line_number(p, &e, &p);
            }
        }
        ab_prog_list(st, s, e, fnum);
        goto stmt_done;
    }

    if (ab_is_kw(p, "DELETE", &after)) {
        uint32_t s = 0, e = 65535;
        p = ab_skip_ws(after);
        if (ab_parse_line_number(p, &s, &p)) {
            p = ab_skip_ws(p);
            if (*p == '-') {
                p++;
                if (!ab_parse_line_number(p, &e, &p)) e = 65535;
            } else {
                e = s;
            }
            ab_prog_delete_range(st, s, e);
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "RENUMBER", &after)) {
        int32_t ns = 10, os = 0, step = 10;
        p = ab_skip_ws(after);
        if (*p && *p != ':' && *p != '\'') {
            if (ab_eval_int(st, &p, &ns) < 0) return -1;
            p = ab_skip_ws(p);
            if (*p == ',') {
                p++;
                if (ab_eval_int(st, &p, &os) < 0) return -1;
                p = ab_skip_ws(p);
                if (*p == ',') {
                    p++;
                    if (ab_eval_int(st, &p, &step) < 0) return -1;
                }
            }
        }
        ab_prog_renumber(st, (uint32_t)ns, (uint32_t)os, (uint32_t)step);
        goto stmt_done;
    }

    if (ab_is_kw(p, "CONT", &after)) {
        ab_cont_program(st);
        return 0;
    }

    if (ab_is_kw(p, "HELP", &after)) {
        char topic[64];
        size_t ti = 0;
        p = ab_skip_ws(after);
        if (*p == '\0' || *p == ':' || *p == '\'' || ab_peek_kw(p, "ELSE")) {
            /* Preserve MetaComCo ABasiC bare HELP behavior */
            if (st->last_erl == 0) ab_print_text(st, "No error line set\n");
            else ab_prog_list(st, st->last_erl, st->last_erl, 0);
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

    if (ab_is_kw(p, "TRON", &after))  { st->tron = 1; p = after; goto stmt_done; }
    if (ab_is_kw(p, "TROFF", &after)) { st->tron = 0; p = after; goto stmt_done; }

    if (ab_is_kw(p, "TRACE", &after) || ab_is_kw(p, "UNTRACE", &after)) {
        int on = ab_peek_kw(p, "TRACE");
        uint32_t ln;
        p = ab_skip_ws(after);
        if (ab_parse_line_number(p, &ln, &p)) {
            int idx = ab_prog_find_line(st, ln);
            if (idx >= 0) st->lines[idx].trace_flag = (uint8_t)on;
        } else {
            st->tron = on;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "BREAK", &after) || ab_is_kw(p, "UNBREAK", &after)) {
        int on = ab_peek_kw(p, "BREAK");
        uint32_t ln;
        p = ab_skip_ws(after);
        if (ab_parse_line_number(p, &ln, &p)) {
            int idx = ab_prog_find_line(st, ln);
            if (idx >= 0) st->lines[idx].breakpoint = (uint8_t)on;
        } else if (!on) {
            size_t i;
            for (i = 0; i < st->line_count; ++i) st->lines[i].breakpoint = 0;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "FOLLOW", &after)) {
        p = after;
        while (*ab_skip_ws(p) && *ab_skip_ws(p) != ':') {
            char name[128]; AbType vt;
            if (!ab_parse_ident(p, name, sizeof(name), &vt, &p)) break;
            if (st->follow_count < ABASIC_MAX_FOLLOW) {
                st->follow_vars[st->follow_count++] = ab_strdup(name);
            }
            if (*ab_skip_ws(p) == ',') p = ab_skip_ws(p) + 1;
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "UNFOLLOW", &after)) {
        int i;
        for (i = 0; i < st->follow_count; ++i) free(st->follow_vars[i]);
        st->follow_count = 0;
        p = after;
        goto stmt_done;
    }

    if (ab_is_kw(p, "SLEEP", &after)) {
        double secs;
        p = after;
        if (ab_eval_num(st, &p, &secs) < 0) return -1;
        if (secs > 0.0) ab_sys_sleep_ms((uint32_t)(secs * 1000.0));
        goto stmt_done;
    }

    if (ab_is_kw(p, "SHELL", &after)) {
        char *cmd = NULL; uint16_t clen = 0;
        p = after;
        if (ab_eval_str(st, &p, &cmd, &clen) < 0) return -1;
        st->last_status = ab_sys_shell(cmd);
        free(cmd);
        goto stmt_done;
    }

    /* Sound / Speech */
    if (ab_is_kw(p, "WAVE", &after)) {
        int32_t nsamples;
        AbVar *arr = NULL; void *eptr = NULL; int whole = 0, i;
        p = after;
        if (ab_eval_int(st, &p, &nsamples) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_lvalue(st, &p, &arr, &eptr, NULL, 0, &whole) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT) { ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        if (nsamples < 1) nsamples = 1;
        if (nsamples > 256) nsamples = 256;
        if ((size_t)nsamples > arr->total_elems) nsamples = (int32_t)arr->total_elems;
        for (i = 0; i < nsamples; ++i) st->wave_pending[i] = (int16_t)((int32_t *)arr->arr_data)[i];
        st->wave_pending_len = nsamples;
        goto stmt_done;
    }

    if (ab_is_kw(p, "VOLUME", &after) || ab_is_kw(p, "PERIOD", &after)) {
        int is_vol = ab_peek_kw(p, "VOLUME");
        int32_t npairs;
        AbVar *arr = NULL; void *eptr = NULL; int whole = 0, i;
        p = after;
        if (ab_eval_int(st, &p, &npairs) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_lvalue(st, &p, &arr, &eptr, NULL, 0, &whole) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT) { ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        if (npairs > 8) npairs = 8;
        if (is_vol) {
            st->volume_env_pairs = npairs;
            for (i = 0; i < npairs * 2 && (size_t)i < arr->total_elems; ++i)
                st->volume_env[i] = ((int32_t *)arr->arr_data)[i];
        } else {
            st->period_env_pairs = npairs;
            for (i = 0; i < npairs * 2 && (size_t)i < arr->total_elems; ++i)
                st->period_env[i] = ((int32_t *)arr->arr_data)[i];
        }
        goto stmt_done;
    }

    if (ab_is_kw(p, "AUDIO", &after)) {
        int32_t mask, act;
        p = after;
        if (ab_eval_int(st, &p, &mask) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &act) < 0) return -1;
        ab_sys_sound_audio(mask, act);
        if (act < 0) st->sound_ch_active &= ~mask;
        else if (act > 0) st->sound_ch_active |= (mask & 15);
        goto stmt_done;
    }

    if (ab_is_kw(p, "NARRATE", &after)) {
        AbValue ph;
        int status = 0;
        p = ab_skip_ws(after);
        if (*p == '(') {
            p++;
            if (ab_eval_expr(st, &p, &ph) < 0) return -1;
            p = ab_skip_ws(p);
            if (*p == ',') {
                /* Skip optional parameter array */
                while (*p && *p != ')') p++;
            }
            if (*p == ')') p++;
        } else {
            if (ab_eval_expr(st, &p, &ph) < 0) return -1;
        }
        if (ph.type == AB_TYPE_STR) {
            ab_sys_narrate(ph.v.s.data, NULL, 0, &status);
            st->last_status = status;
        }
        ab_val_free(&ph);
        goto stmt_done;
    }

    /* Memory / Library */
    if (ab_is_kw(p, "POKE_L", &after) || ab_is_kw(p, "POKE_W", &after) || ab_is_kw(p, "POKE", &after)) {
        int sz = ab_peek_kw(p, "POKE_L") ? 4 : (ab_peek_kw(p, "POKE_W") ? 2 : 1);
        int32_t addr, val;
        p = after;
        if (ab_eval_int(st, &p, &addr) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &val) < 0) return -1;
        if (sz == 1) ab_sys_poke8((uintptr_t)(uint32_t)addr, (uint8_t)val);
        else if (sz == 2) ab_sys_poke16((uintptr_t)(uint32_t)addr, (uint16_t)val);
        else ab_sys_poke32((uintptr_t)(uint32_t)addr, (uint32_t)val);
        goto stmt_done;
    }

    if (ab_is_kw(p, "LIBCALL", &after)) {
        int32_t base, offset;
        AbVar *arr = NULL; void *eptr = NULL; int whole = 0;
        p = after;
        if (ab_eval_int(st, &p, &base) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (ab_eval_int(st, &p, &offset) < 0) return -1;
        if (*ab_skip_ws(p) != ',') { ab_raise_error(st, ERR_COMMA_REQ); return -1; }
        p = ab_skip_ws(p) + 1;
        if (parse_lvalue(st, &p, &arr, &eptr, NULL, 0, &whole) < 0) return -1;
        if (!arr || !arr->is_array || arr->type != AB_TYPE_INT || arr->total_elems < 14) {
            ab_raise_error(st, ERR_SUBSCRIPT);
            return -1;
        }
        {
            int32_t regs[16] = {0};
            size_t n = arr->total_elems < 16 ? arr->total_elems : 16;
            memcpy(regs, arr->arr_data, n * sizeof(int32_t));
            ab_sys_libcall((uintptr_t)(uint32_t)base, offset, regs);
            memcpy(arr->arr_data, regs, n * sizeof(int32_t));
        }
        goto stmt_done;
    }

    /* Graphics commands */
    {
        static const char *const gfx_kws[] = {
            "SCREEN", "WINDOW", "PENA", "PENB", "PENO", "RGB", "DRAWMODE",
            "OUTLINE", "FONT", "LINEPAT", "PATTERN", "LOCATE", "DRAW", "BOX",
            "CIRCLE", "AREA", "MAT", "PAINT", "SSHAPE", "GSHAPE", "ANIMATE",
            "ASK", NULL
        };
        int k;
        for (k = 0; gfx_kws[k]; ++k) {
            if (ab_is_kw(p, gfx_kws[k], &after)) {
                p = after;
                if (exec_graphics_stmt(st, gfx_kws[k], &p) < 0) return -1;
                goto stmt_done;
            }
        }
    }

    /* Check for TRANSLATE$ statement form: TRANSLATE$ dst$ = TRANSLATE$("eng") */
do_assign:
    {
        AbVar *var = NULL;
        void *eptr = NULL;
        AbValue val;
        if (parse_lvalue(st, &p, &var, &eptr, NULL, 0, NULL) < 0) return -1;
        p = ab_skip_ws(p);
        if (*p != '=') { ab_raise_error(st, ERR_SYNTAX); return -1; }
        p++;
        if (ab_eval_expr(st, &p, &val) < 0) return -1;
        ab_assign_value(st, var, eptr, &val);
        ab_val_free(&val);
        if (st->err_trapped) return -1;
    }

stmt_done:
    p = ab_skip_ws(p);
    if (*p == ':') {
        if (out_next_off) *out_next_off = (size_t)(p + 1 - text);
    } else if (*p == '\0' || *p == '\'') {
        if (out_line_done) *out_line_done = 1;
        if (out_next_off) *out_next_off = strlen(text);
    } else {
        if (out_next_off) *out_next_off = (size_t)(p - text);
    }
    return 0;
}

int ab_exec_immediate(AbState *st, const char *line)
{
    uint32_t ln;
    const char *p, *after;
    size_t off = 0, nxt = 0;
    int done = 0;
    if (!line) return 0;
    p = ab_skip_ws(line);
    if (*p == '\0') return 0;

    if (ab_parse_line_number(p, &ln, &after)) {
        if (*after == ' ' || *after == '\t') after++;
        return ab_prog_set_line(st, ln, after);
    }

    ab_clear_error(st);
    st->direct_mode = 1;
    while (!done && p[off] != '\0' && !st->exit_requested) {
        if (ab_exec_statement_str(st, p, off, &nxt, &done) < 0) {
            st->direct_mode = 0;
            return -1;
        }
        if (st->err_trapped) {
            st->direct_mode = 0;
            return -1;
        }
        if (st->jump_taken) {
            /* RUN / CONT / CHAIN already ran */
            st->jump_taken = 0;
            break;
        }
        if (nxt <= off && !done) break;
        off = nxt;
    }
    st->direct_mode = 0;
    return 0;
}

static int run_loop(AbState *st)
{
    st->running = 1;
    st->paused = 0;
    while (st->running && !st->exit_requested) {
        AbLine *ln;
        int line_done = 0;
        size_t next_off = 0;

        if (st->cur_line_idx < 0 || (size_t)st->cur_line_idx >= st->line_count) {
            st->running = 0;
            break;
        }
        ln = &st->lines[st->cur_line_idx];

        if (st->cur_stmt_off == 0) {
            if (ln->breakpoint && !st->stop_stmt) {
                st->paused = 1;
                st->running = 0;
                st->resume_line_idx = st->cur_line_idx;
                st->resume_stmt_off = 0;
                st->last_erl = ln->lineno;
                {
                    char bmsg[64];
                    snprintf(bmsg, sizeof(bmsg), "\nBreak at %lu\n", (unsigned long)ln->lineno);
                    ab_print_text(st, bmsg);
                }
                return 0;
            }
            if (st->tron || ln->trace_flag) {
                char tmsg[32];
                snprintf(tmsg, sizeof(tmsg), "[%lu] ", (unsigned long)ln->lineno);
                ab_print_text(st, tmsg);
            }
            if (st->step_fn) st->step_fn(st->io_ctx, st, st->cur_line_idx, ln->lineno);
        }
        st->stop_stmt = 0;

        if ((++st->stmt_counter & 63U) == 0) {
            if (ab_sys_check_ctrl_c() || (st->break_fn && st->break_fn(st->io_ctx))) {
                ab_raise_error(st, ERR_BREAK);
                break;
            }
            if (st->gfx && st->gfx->open && !st->gfx->is_ide) {
                GfxEvent ev;
                while (gfx_plat_poll_event(st->gfx, &ev)) {
                    if (ev.type == GFX_EVT_CLOSE ||
                        (ev.type == GFX_EVT_KEY && (ev.key == 3 || ev.key == 27))) {
                        ab_raise_error(st, ERR_BREAK);
                        break;
                    }
                    if (ev.type == GFX_EVT_MOUSE_DOWN && ev.button == 0) {
                        st->gfx->mouse_clicked = 1;
                        st->gfx->mouse_click_x = ev.x;
                        st->gfx->mouse_click_y = ev.y;
                    } else if (ev.type == GFX_EVT_MOUSE_MOVE) {
                        st->gfx->mouse_x = ev.x;
                        st->gfx->mouse_y = ev.y;
                    }
                }
                if (!st->running) break;
            }
        }

        st->err_trapped = 0;
        st->jump_taken = 0;
        (void)ab_exec_statement_str(st, ln->text, st->cur_stmt_off, &next_off, &line_done);

        if (st->follow_count > 0) ab_vars_follow_print(st, NULL);

        if (st->jump_taken) {
            st->cur_line_idx = st->next_line_idx;
            st->cur_stmt_off = st->next_stmt_off;
            st->jump_taken = 0;
            continue;
        }
        if (!st->running) break;

        if (line_done || next_off >= strlen(ln->text)) {
            st->cur_line_idx++;
            st->cur_stmt_off = 0;
            if (st->step_mode) {
                st->paused = 1;
                st->running = 0;
                st->step_mode = 0;
                st->resume_line_idx = st->cur_line_idx;
                st->resume_stmt_off = 0;
                return 0;
            }
        } else {
            st->cur_stmt_off = next_off;
        }
    }
    return st->return_code ? -1 : 0;
}

int ab_run_program(AbState *st, uint32_t start_line, int clear_vars)
{
    int start_idx = 0;
    if (st->line_count == 0) return 0;
    if (start_line > 0) {
        start_idx = ab_prog_find_line(st, start_line);
        if (start_idx < 0) {
            ab_raise_error(st, ERR_UNDEF_LINE);
            return -1;
        }
    }
    ab_reset_runtime(st, clear_vars);
    st->direct_mode = 0;
    st->cur_line_idx = start_idx;
    st->cur_stmt_off = 0;
    return run_loop(st);
}

int ab_cont_program(AbState *st)
{
    if (!st->paused || st->resume_line_idx < 0 ||
        (size_t)st->resume_line_idx >= st->line_count) {
        ab_raise_error(st, ERR_CONT_ONLY_BREAK);
        return -1;
    }
    st->direct_mode = 0;
    st->cur_line_idx = st->resume_line_idx;
    st->cur_stmt_off = st->resume_stmt_off;
    st->stop_stmt = 1;
    return run_loop(st);
}

int ab_step_program(AbState *st)
{
    if (st->line_count == 0) return 0;
    if (!st->paused) {
        ab_reset_runtime(st, 1);
        st->resume_line_idx = 0;
        st->resume_stmt_off = 0;
    }
    st->step_mode = 1;
    st->cur_line_idx = st->resume_line_idx;
    st->cur_stmt_off = st->resume_stmt_off;
    st->direct_mode = 0;
    st->stop_stmt = 1;
    return run_loop(st);
}

int ab_check_syntax_program(AbState *st)
{
    size_t i;
    int errs = 0;
    int for_depth = 0, while_depth = 0;
    for (i = 0; i < st->line_count; ++i) {
        const char *p = st->lines[i].text;
        while (*p) {
            const char *after;
            p = ab_skip_ws(p);
            if (*p == '\0' || *p == '\'' || ab_peek_kw(p, "REM")) break;
            if (ab_is_kw(p, "FOR", &after)) for_depth++;
            else if (ab_is_kw(p, "NEXT", &after)) {
                for_depth--;
                if (for_depth < 0) {
                    ab_print_error(st, ERR_NEXT_NO_FOR, st->lines[i].lineno);
                    errs++;
                    for_depth = 0;
                }
            } else if (ab_is_kw(p, "WHILE", &after)) while_depth++;
            else if (ab_is_kw(p, "WEND", &after)) {
                while_depth--;
                if (while_depth < 0) {
                    ab_print_error(st, ERR_NEXT_NO_FOR, st->lines[i].lineno);
                    errs++;
                    while_depth = 0;
                }
            }
            p = ab_find_stmt_end(p);
            if (*p == ':') p++;
        }
    }
    if (for_depth != 0 || while_depth != 0) {
        ab_print_error(st, ERR_FOR_NO_NEXT, 0);
        errs++;
    }
    return errs;
}
