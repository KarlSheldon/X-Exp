#include "arexx_int.h"

/* Clean-room Built-In ARexx / REXX 1.15 Interpreter */

static rx_ctx_t *g_rx_active_ctx = NULL;
static int       g_ext_fn_depth = 0;

extern uint64_t idt_IEEEDPPow(uint32_t eh, uint32_t el, uint32_t bh, uint32_t bl);

static double rx_pow(double b, double e) {
    uint64_t bb = 0, be = 0;
    k68_memcpy(&bb, &b, 8);
    k68_memcpy(&be, &e, 8);
    uint64_t br = idt_IEEEDPPow((uint32_t)(be >> 32), (uint32_t)(be & 0xFFFFFFFFU),
                                (uint32_t)(bb >> 32), (uint32_t)(bb & 0xFFFFFFFFU));
    double r = 0.0; k68_memcpy(&r, &br, 8);
    return r;
}

static char rx_up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }
static int  rx_is_ws(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static int  rx_is_dig(char c) { return c >= '0' && c <= '9'; }
static int  rx_is_alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           c == '_' || c == '!' || c == '?' || c == '$' || c == '@' || c == '#';
}
static int  rx_is_symch(char c) { return rx_is_alpha(c) || rx_is_dig(c) || c == '.'; }
int rx_is_alpha_pub(char c) { return rx_is_alpha(c); }
int rx_is_symch_pub(char c) { return rx_is_symch(c); }
static int  rx_hex_d(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

const char *rx_cond_name(int cond) {
    static const char *const names[RX_COND_COUNT] = {
        "ERROR", "FAILURE", "HALT", "IOERR", "NOVALUE", "SYNTAX",
        "BREAK_C", "BREAK_D", "BREAK_E", "BREAK_F"
    };
    return (cond >= 0 && cond < RX_COND_COUNT) ? names[cond] : "";
}

static int rx_cond_index(const char *name) {
    for (int i = 0; i < RX_COND_COUNT; i++) {
        if (k68_stricmp(name, rx_cond_name(i)) == 0) return i;
    }
    return -1;
}

void rx_raise_cond(rx_ctx_t *ctx, int cond, int err_code, const char *desc) {
    if (!ctx || cond < 0 || cond >= RX_COND_COUNT) return;
    if (ctx->cond_pc[cond] < 0) return;
    if (ctx->pending_cond >= 0) return;
    ctx->pending_cond = cond;
    ctx->pending_err = err_code;
    if (desc && desc[0]) {
        k68_strncpy(ctx->pending_desc, desc, sizeof(ctx->pending_desc));
    } else if (cond == RX_COND_SYNTAX && err_code > 0) {
        k68_strncpy(ctx->pending_desc, rx_errortext_lookup(err_code), sizeof(ctx->pending_desc));
    } else {
        ctx->pending_desc[0] = '\0';
    }
}

void rx_str_upper(char *s) {
    for (; *s; s++) *s = rx_up(*s);
}

void rx_trim(char *s) {
    size_t l = k68_strlen(s), st = 0;
    while (st < l && rx_is_ws(s[st])) st++;
    if (st > 0) {
        for (size_t i = 0; i <= l - st; i++) s[i] = s[st + i];
        l -= st;
    }
    while (l > 0 && rx_is_ws(s[l - 1])) s[--l] = '\0';
}

int rx_is_num(const char *s, double *out) {
    if (!s) return 0;
    while (*s && rx_is_ws(*s)) s++;
    if (!*s) return 0;
    int neg = 0;
    if (*s == '+' || *s == '-') { neg = (*s == '-'); s++; }
    while (*s && rx_is_ws(*s)) s++;
    int has_dig = 0;
    double val = 0.0;
    while (rx_is_dig(*s)) { has_dig = 1; val = val * 10.0 + (double)(*s - '0'); s++; }
    if (*s == '.') {
        s++;
        double frac = 0.1;
        while (rx_is_dig(*s)) { has_dig = 1; val += (double)(*s - '0') * frac; frac *= 0.1; s++; }
    }
    if (!has_dig) return 0;
    if (*s == 'e' || *s == 'E') {
        s++;
        int eneg = 0, exp = 0;
        if (*s == '+' || *s == '-') { eneg = (*s == '-'); s++; }
        if (!rx_is_dig(*s)) return 0;
        while (rx_is_dig(*s)) { if (exp < 300) exp = exp * 10 + (*s - '0'); s++; }
        double p10 = 1.0;
        for (int i = 0; i < exp; i++) p10 *= 10.0;
        val = eneg ? (val / p10) : (val * p10);
    }
    while (*s && rx_is_ws(*s)) s++;
    if (*s != '\0') return 0;
    if (out) *out = neg ? -val : val;
    return 1;
}

void rx_fmt_num_ex(double v, int digits, int form_eng, char *out, size_t osz) {
    if (!osz) return;
    if (digits < 1) digits = 1;
    if (digits > 14) digits = 14;
    if (v != v) { k68_strncpy(out, "NaN", osz); return; }
    if (v == 0.0) { k68_strncpy(out, "0", osz); return; }
    int neg = 0;
    if (v < 0.0) { neg = 1; v = -v; }
    if (v > 1e300) { k68_strncpy(out, neg ? "-Inf" : "Inf", osz); return; }

    int exp10 = 0;
    double scaled = v;
    while (scaled >= 10.0 && exp10 < 305) { scaled /= 10.0; exp10++; }
    while (scaled < 1.0 && exp10 > -305)  { scaled *= 10.0; exp10--; }

    double round_scale = 1.0;
    for (int i = 1; i < digits; i++) round_scale *= 10.0;
    double m = scaled * round_scale + 0.5;
    uint64_t mant = (uint64_t)m;
    uint64_t lim = (uint64_t)(round_scale * 10.0 + 0.5);
    if (mant >= lim) { mant /= 10; exp10++; }

    char digbuf[24];
    int nd = 0;
    uint64_t t = mant;
    char rev[24]; int nr = 0;
    while (t > 0 && nr < 22) { rev[nr++] = (char)('0' + (t % 10)); t /= 10; }
    while (nr > 0) digbuf[nd++] = rev[--nr];
    while (nd < digits) digbuf[nd++] = '0';
    digbuf[nd] = '\0';

    while (nd > 1 && digbuf[nd - 1] == '0') digbuf[--nd] = '\0';

    size_t oi = 0;
    if (neg && oi + 1 < osz) out[oi++] = '-';
    if (exp10 >= -6 && exp10 < (form_eng ? digits : digits + 3) && exp10 <= 12) {
        int int_digs = exp10 + 1;
        if (int_digs <= 0) {
            if (oi + 2 < osz) { out[oi++] = '0'; out[oi++] = '.'; }
            for (int i = 0; i < -int_digs && oi + 1 < osz; i++) out[oi++] = '0';
            for (int i = 0; i < nd && oi + 1 < osz; i++) out[oi++] = digbuf[i];
        } else if (int_digs >= nd) {
            for (int i = 0; i < nd && oi + 1 < osz; i++) out[oi++] = digbuf[i];
            for (int i = nd; i < int_digs && oi + 1 < osz; i++) out[oi++] = '0';
        } else {
            for (int i = 0; i < int_digs && oi + 1 < osz; i++) out[oi++] = digbuf[i];
            if (oi + 1 < osz) out[oi++] = '.';
            for (int i = int_digs; i < nd && oi + 1 < osz; i++) out[oi++] = digbuf[i];
        }
        out[oi] = '\0';
    } else {
        int lead = 1;
        if (form_eng) {
            int rem = exp10 % 3;
            if (rem < 0) rem += 3;
            lead = 1 + rem;
            exp10 -= rem;
        }
        for (int i = 0; i < lead && oi + 1 < osz; i++) {
            out[oi++] = (i < nd) ? digbuf[i] : '0';
        }
        if (nd > lead) {
            if (oi + 1 < osz) out[oi++] = '.';
            for (int i = lead; i < nd && oi + 1 < osz; i++) out[oi++] = digbuf[i];
        }
        out[oi] = '\0';
        char eb[16]; k68_snprintf(eb, sizeof(eb), "E%s%d", exp10 >= 0 ? "+" : "", exp10);
        if (k68_strlen(out) + k68_strlen(eb) < osz) k68_strcat(out, eb);
    }
}

void rx_fmt_num(double v, int digits, char *out, size_t osz) {
    rx_fmt_num_ex(v, digits, 0, out, osz);
}

int rx_truth(const char *s) {
    char t[32]; k68_strncpy(t, s ? s : "", sizeof(t)); rx_trim(t);
    if (k68_strcmp(t, "1") == 0) return 1;
    if (k68_strcmp(t, "0") == 0) return 0;
    double d = 0.0;
    if (rx_is_num(t, &d)) return (d != 0.0) ? 1 : 0;
    return 0;
}

static int kw_match(const char *s, const char *kw) {
    size_t n = k68_strlen(kw);
    if (k68_strnicmp(s, kw, n) != 0) return 0;
    char nxt = s[n];
    return (nxt == '\0' || rx_is_ws(nxt) || nxt == ';' || nxt == '(');
}

/* ==================== Variable Frames & Compound Stems ==================== */

static int list_exposes_name(const char *expose_list, const char *name) {
    if (!expose_list || !expose_list[0]) return 0;
    char stem[48];
    const char *dot = k68_strchr(name, '.');
    size_t sl = dot ? (size_t)(dot - name + 1) : 0;
    if (sl > 0 && sl < sizeof(stem)) { k68_memcpy(stem, name, sl); stem[sl] = '\0'; }
    else stem[0] = '\0';

    const char *p = expose_list;
    while (*p) {
        while (*p && rx_is_ws(*p)) p++;
        if (!*p) break;
        char tok[48]; size_t ti = 0;
        while (*p && !rx_is_ws(*p) && ti + 1 < sizeof(tok)) tok[ti++] = rx_up(*p++);
        tok[ti] = '\0';
        if (k68_strcmp(tok, name) == 0) return 1;
        if (stem[0] && k68_strcmp(tok, stem) == 0) return 1;
    }
    return 0;
}

static rx_frame_t *active_var_frame(rx_ctx_t *ctx, int fidx, const char *resolved) {
    while (fidx >= 0 && fidx < RX_MAX_FRAMES && ctx->frames[fidx]) {
        rx_frame_t *f = ctx->frames[fidx];
        if (!f->is_proc && f->parent_frame >= 0) { fidx = f->parent_frame; continue; }
        if (f->is_proc && f->parent_frame >= 0 && list_exposes_name(f->expose_list, resolved)) {
            fidx = f->parent_frame; continue;
        }
        return f;
    }
    return ctx->frames[0];
}

static rx_var_t *find_slot(rx_frame_t *f, const char *name) {
    for (int i = 0; i < f->nvars; i++) {
        if (k68_strcmp(f->vars[i].name, name) == 0) return &f->vars[i];
    }
    return NULL;
}

static void resolve_var_name(rx_ctx_t *ctx, const char *raw, char *out, size_t osz, int *is_stem_out) {
    char tmp[64]; k68_strncpy(tmp, raw, sizeof(tmp)); rx_trim(tmp);
    const char *dot = k68_strchr(tmp, '.');
    if (!dot) {
        k68_strncpy(out, tmp, osz); rx_str_upper(out);
        if (is_stem_out) *is_stem_out = 0;
        return;
    }
    if (dot[1] == '\0') {
        k68_strncpy(out, tmp, osz); rx_str_upper(out);
        if (is_stem_out) *is_stem_out = 1;
        return;
    }
    if (is_stem_out) *is_stem_out = 0;
    size_t sl = (size_t)(dot - tmp + 1);
    if (sl >= osz) sl = osz - 1;
    for (size_t i = 0; i < sl; i++) out[i] = rx_up(tmp[i]);
    out[sl] = '\0';

    const char *p = dot + 1;
    while (*p) {
        char part[48]; size_t pi = 0;
        while (*p && *p != '.' && pi + 1 < sizeof(part)) part[pi++] = *p++;
        part[pi] = '\0';
        char val[RX_VAL_SZ];
        if (part[0] && rx_is_alpha(part[0])) {
            rx_str_upper(part);
            rx_frame_t *f = active_var_frame(ctx, ctx->fp, part);
            rx_var_t *v = f ? find_slot(f, part) : NULL;
            k68_strncpy(val, v ? v->val : part, sizeof(val));
        } else {
            k68_strncpy(val, part, sizeof(val));
        }
        size_t cur = k68_strlen(out);
        if (cur + k68_strlen(val) + 1 < osz) k68_strcat(out, val);
        if (*p == '.') {
            p++;
            cur = k68_strlen(out);
            if (cur + 2 < osz) { out[cur] = '.'; out[cur + 1] = '\0'; }
        }
    }
}

int rx_var_exists(rx_ctx_t *ctx, const char *raw_name) {
    char res[64]; int is_stem = 0;
    resolve_var_name(ctx, raw_name, res, sizeof(res), &is_stem);
    rx_frame_t *f = active_var_frame(ctx, ctx->fp, res);
    if (!f) return 0;
    if (find_slot(f, res)) return 1;
    const char *dot = k68_strchr(res, '.');
    if (dot && dot[1] != '\0') {
        char stem[48]; size_t sl = (size_t)(dot - res + 1);
        if (sl < sizeof(stem)) {
            k68_memcpy(stem, res, sl); stem[sl] = '\0';
            if (find_slot(f, stem)) return 1;
        }
    }
    return 0;
}

const char *rx_get_var(rx_ctx_t *ctx, const char *raw_name, char *tmp, size_t tsz) {
    char res[64]; int is_stem = 0;
    resolve_var_name(ctx, raw_name, res, sizeof(res), &is_stem);
    rx_frame_t *f = active_var_frame(ctx, ctx->fp, res);
    if (f) {
        rx_var_t *v = find_slot(f, res);
        if (v) { k68_strncpy(tmp, v->val, tsz); return tmp; }
        const char *dot = k68_strchr(res, '.');
        if (dot && dot[1] != '\0') {
            char stem[48]; size_t sl = (size_t)(dot - res + 1);
            if (sl < sizeof(stem)) {
                k68_memcpy(stem, res, sl); stem[sl] = '\0';
                rx_var_t *sv = find_slot(f, stem);
                if (sv) { k68_strncpy(tmp, sv->val, tsz); return tmp; }
            }
        }
    }
    k68_strncpy(tmp, res, tsz);
    if (ctx && !ctx->no_novalue_trap && ctx->cond_pc[RX_COND_NOVALUE] >= 0) {
        rx_raise_cond(ctx, RX_COND_NOVALUE, 0, res);
    }
    return tmp;
}

void rx_set_var(rx_ctx_t *ctx, const char *raw_name, const char *val) {
    char res[64]; int is_stem = 0;
    resolve_var_name(ctx, raw_name, res, sizeof(res), &is_stem);
    rx_frame_t *f = active_var_frame(ctx, ctx->fp, res);
    if (!f) return;
    if (is_stem) {
        /* Setting stem default A. = 'x' clears existing A.* entries */
        int w = 0;
        size_t sl = k68_strlen(res);
        for (int i = 0; i < f->nvars; i++) {
            if (k68_strncmp(f->vars[i].name, res, sl) == 0) continue;
            if (w != i) f->vars[w] = f->vars[i];
            w++;
        }
        f->nvars = w;
    }
    rx_var_t *v = find_slot(f, res);
    if (v) {
        k68_strncpy(v->val, val, RX_VAL_SZ);
        v->is_stem_def = is_stem;
        return;
    }
    if (f->nvars < RX_MAX_VARS) {
        v = &f->vars[f->nvars++];
        k68_strncpy(v->name, res, sizeof(v->name));
        k68_strncpy(v->val, val, RX_VAL_SZ);
        v->is_stem_def = is_stem;
    }
}

void rx_drop_var(rx_ctx_t *ctx, const char *raw_name) {
    char res[64]; int is_stem = 0;
    resolve_var_name(ctx, raw_name, res, sizeof(res), &is_stem);
    rx_frame_t *f = active_var_frame(ctx, ctx->fp, res);
    if (!f) return;
    size_t sl = k68_strlen(res);
    int w = 0;
    for (int i = 0; i < f->nvars; i++) {
        int match = is_stem ? (k68_strncmp(f->vars[i].name, res, sl) == 0)
                            : (k68_strcmp(f->vars[i].name, res) == 0);
        if (match) continue;
        if (w != i) f->vars[w] = f->vars[i];
        w++;
    }
    f->nvars = w;
}

/* ==================== Recursive-Descent Expression Evaluator ==================== */

typedef struct {
    rx_ctx_t   *ctx;
    const char *p;
    int         err;
} rx_psr_t;

static void psr_ws(rx_psr_t *ps) {
    while (*ps->p && (*ps->p == ' ' || *ps->p == '\t')) ps->p++;
}

static void psr_or(rx_psr_t *ps, char *out, size_t osz);

static int hex_str_to_bytes(const char *s, char *out, size_t osz) {
    char c[256]; int cl = 0;
    for (int i = 0; s[i] && cl < 255; i++) if (!rx_is_ws(s[i])) c[cl++] = s[i];
    int oi = 0, i = 0;
    if (cl & 1) { int v = rx_hex_d(c[0]); if (v >= 0 && oi + 1 < (int)osz) out[oi++] = (char)v; i = 1; }
    while (i + 1 < cl && oi + 1 < (int)osz) {
        int hi = rx_hex_d(c[i]), lo = rx_hex_d(c[i + 1]);
        if (hi < 0 || lo < 0) break;
        out[oi++] = (char)((hi << 4) | lo); i += 2;
    }
    out[oi] = '\0'; return oi;
}
static int bin_str_to_bytes(const char *s, char *out, size_t osz) {
    char c[512]; int cl = 0;
    for (int i = 0; s[i] && cl < 511; i++) if (!rx_is_ws(s[i])) c[cl++] = s[i];
    int pad = (8 - (cl % 8)) % 8, oi = 0, bit = 0, acc = 0;
    for (int i = 0; i < pad; i++) { acc <<= 1; bit++; }
    for (int i = 0; i < cl; i++) {
        if (c[i] != '0' && c[i] != '1') break;
        acc = (acc << 1) | (c[i] - '0'); bit++;
        if (bit == 8) { if (oi + 1 < (int)osz) out[oi++] = (char)acc; acc = 0; bit = 0; }
    }
    out[oi] = '\0'; return oi;
}

static void psr_quoted(rx_psr_t *ps, char *out, size_t osz) {
    char q = *ps->p++;
    char raw[RX_VAL_SZ]; size_t ri = 0;
    while (*ps->p) {
        if (*ps->p == q) {
            if (ps->p[1] == q) { if (ri + 1 < sizeof(raw)) raw[ri++] = q; ps->p += 2; continue; }
            ps->p++; break;
        }
        if (ri + 1 < sizeof(raw)) raw[ri++] = *ps->p;
        ps->p++;
    }
    raw[ri] = '\0';
    if ((*ps->p == 'x' || *ps->p == 'X') && !rx_is_symch(ps->p[1])) {
        ps->p++; hex_str_to_bytes(raw, out, osz);
    } else if ((*ps->p == 'b' || *ps->p == 'B') && !rx_is_symch(ps->p[1])) {
        ps->p++; bin_str_to_bytes(raw, out, osz);
    } else {
        k68_strncpy(out, raw, osz);
    }
}

static void psr_call(rx_psr_t *ps, const char *fn_up, int quoted, char *out, size_t osz) {
    ps->p++; /* consume '(' */
    char *abuf = (char *)k68_zalloc(RX_MAX_ARGS * RX_VAL_SZ);
    if (!abuf) { out[0] = '\0'; return; }
    char *argv[RX_MAX_ARGS];
    uint8_t present[RX_MAX_ARGS];
    for (int i = 0; i < RX_MAX_ARGS; i++) {
        argv[i] = abuf + i * RX_VAL_SZ;
        present[i] = 0;
    }
    int argc = 0;
    psr_ws(ps);
    if (*ps->p == ')') {
        ps->p++;
    } else {
        while (argc < RX_MAX_ARGS) {
            psr_ws(ps);
            if (*ps->p == ',') { present[argc++] = 0; ps->p++; continue; }
            if (*ps->p == ')') { ps->p++; break; }
            psr_or(ps, argv[argc], RX_VAL_SZ);
            present[argc] = 1;
            argc++;
            psr_ws(ps);
            if (*ps->p == ',') { ps->p++; continue; }
            if (*ps->p == ')') { ps->p++; break; }
            break;
        }
    }
    /* In ARexx, unquoted calls check internal labels first; quoted calls bypass labels! */
    int handled = 0;
    if (!quoted && rx_call_user_func(ps->ctx, fn_up, argc, argv, present, out, osz)) handled = 1;
    else if (rx_call_bif(ps->ctx, fn_up, argc, argv, present, out, osz)) handled = 1;
    else if (rx_call_external_rexx(ps->ctx, fn_up, argc, argv, out, osz)) handled = 1;
    k68_free(abuf);
    if (!handled) {
        out[0] = '\0';
        rx_raise_cond(ps->ctx, RX_COND_SYNTAX, 15, fn_up);
    }
}

static void psr_primary(rx_psr_t *ps, char *out, size_t osz) {
    out[0] = '\0';
    psr_ws(ps);
    if (!*ps->p) return;
    if (*ps->p == '\'' || *ps->p == '"') {
        /* Quoted function call like 'UPPER'('a') bypasses internal labels */
        psr_quoted(ps, out, osz);
        if (*ps->p == '(') {
            char fn[48]; k68_strncpy(fn, out, sizeof(fn)); rx_str_upper(fn);
            psr_call(ps, fn, 1, out, osz);
        }
        return;
    }
    if (*ps->p == '(') {
        ps->p++;
        psr_or(ps, out, osz);
        psr_ws(ps);
        if (*ps->p == ')') ps->p++;
        return;
    }
    /* Number literal */
    if (rx_is_dig(*ps->p) || (*ps->p == '.' && rx_is_dig(ps->p[1]))) {
        size_t i = 0;
        while (*ps->p && (rx_is_dig(*ps->p) || *ps->p == '.') && i + 1 < osz) out[i++] = *ps->p++;
        if (*ps->p == 'e' || *ps->p == 'E') {
            if ((ps->p[1] == '+' || ps->p[1] == '-' || rx_is_dig(ps->p[1])) && i + 2 < osz) {
                out[i++] = *ps->p++;
                if (*ps->p == '+' || *ps->p == '-') out[i++] = *ps->p++;
                while (rx_is_dig(*ps->p) && i + 1 < osz) out[i++] = *ps->p++;
            }
        }
        out[i] = '\0';
        return;
    }
    /* Identifier / Function / Stem */
    if (rx_is_alpha(*ps->p) || *ps->p == '.') {
        char sym[64]; size_t i = 0;
        while (*ps->p && rx_is_symch(*ps->p) && i + 1 < sizeof(sym)) sym[i++] = *ps->p++;
        sym[i] = '\0';
        if (*ps->p == '(') {
            rx_str_upper(sym);
            psr_call(ps, sym, 0, out, osz);
            return;
        }
        char tmp[RX_VAL_SZ];
        k68_strncpy(out, rx_get_var(ps->ctx, sym, tmp, sizeof(tmp)), osz);
        return;
    }
}

static void psr_unary(rx_psr_t *ps, char *out, size_t osz) {
    psr_ws(ps);
    if (*ps->p == '+') {
        ps->p++; char r[RX_VAL_SZ]; psr_unary(ps, r, sizeof(r));
        double d = 0.0;
        if (rx_is_num(r, &d)) rx_fmt_num_ex(d, ps->ctx->digits, ps->ctx->form_eng, out, osz);
        else { rx_raise_cond(ps->ctx, RX_COND_SYNTAX, 47, r); k68_strncpy(out, r, osz); }
        return;
    }
    if (*ps->p == '-') {
        ps->p++; char r[RX_VAL_SZ]; psr_unary(ps, r, sizeof(r));
        double d = 0.0;
        if (rx_is_num(r, &d)) rx_fmt_num_ex(-d, ps->ctx->digits, ps->ctx->form_eng, out, osz);
        else { rx_raise_cond(ps->ctx, RX_COND_SYNTAX, 47, r); k68_strcpy(out, "0"); }
        return;
    }
    if (*ps->p == '\\' || *ps->p == '~' || (*ps->p == '!' && ps->p[1] != '=')) {
        ps->p++; char r[RX_VAL_SZ]; psr_unary(ps, r, sizeof(r));
        k68_strcpy(out, rx_truth(r) ? "0" : "1");
        return;
    }
    psr_primary(ps, out, osz);
}

static void psr_pow(rx_psr_t *ps, char *out, size_t osz) {
    psr_unary(ps, out, osz);
    const char *sp = ps->p;
    psr_ws(ps);
    if (ps->p[0] == '*' && ps->p[1] == '*') {
        ps->p += 2;
        char r[RX_VAL_SZ];
        psr_pow(ps, r, sizeof(r)); /* right-associative */
        double a = 0.0, b = 0.0;
        if (rx_is_num(out, &a) && rx_is_num(r, &b))
            rx_fmt_num_ex(rx_pow(a, b), ps->ctx->digits, ps->ctx->form_eng, out, osz);
        else { rx_raise_cond(ps->ctx, RX_COND_SYNTAX, 47, "bad power operand"); k68_strcpy(out, "0"); }
    } else {
        ps->p = sp;
    }
}

static void psr_mul(rx_psr_t *ps, char *out, size_t osz) {
    psr_pow(ps, out, osz);
    for (;;) {
        const char *sp = ps->p;
        psr_ws(ps);
        int op = 0;
        if (ps->p[0] == '*' && ps->p[1] != '*') { op = 1; ps->p += 1; }
        else if (ps->p[0] == '/' && ps->p[1] == '/') { op = 4; ps->p += 2; }
        else if (ps->p[0] == '/' && ps->p[1] != '=' && ps->p[1] != '*') { op = 2; ps->p += 1; }
        else if (ps->p[0] == '%') { op = 3; ps->p += 1; }
        else { ps->p = sp; break; }
        char r[RX_VAL_SZ]; psr_pow(ps, r, sizeof(r));
        double a = 0.0, b = 0.0;
        if (!rx_is_num(out, &a) || !rx_is_num(r, &b)) {
            rx_raise_cond(ps->ctx, RX_COND_SYNTAX, 47, "bad arithmetic operand");
            k68_strcpy(out, "0");
            continue;
        }
        if (op == 1) {
            rx_fmt_num_ex(a * b, ps->ctx->digits, ps->ctx->form_eng, out, osz);
        } else if (b == 0.0) {
            rx_raise_cond(ps->ctx, RX_COND_SYNTAX, 48, "division by zero");
            k68_strcpy(out, "0");
        } else if (op == 2) {
            rx_fmt_num_ex(a / b, ps->ctx->digits, ps->ctx->form_eng, out, osz);
        } else if (op == 3) {
            int64_t q = (int64_t)(a / b);
            rx_fmt_num_ex((double)q, ps->ctx->digits, ps->ctx->form_eng, out, osz);
        } else {
            int64_t q = (int64_t)(a / b);
            rx_fmt_num_ex(a - (double)q * b, ps->ctx->digits, ps->ctx->form_eng, out, osz);
        }
    }
}

static void psr_add(rx_psr_t *ps, char *out, size_t osz) {
    psr_mul(ps, out, osz);
    for (;;) {
        const char *sp = ps->p;
        psr_ws(ps);
        char op = 0;
        if (ps->p[0] == '+') op = '+';
        else if (ps->p[0] == '-') op = '-';
        else { ps->p = sp; break; }
        ps->p++;
        char r[RX_VAL_SZ]; psr_mul(ps, r, sizeof(r));
        double a = 0.0, b = 0.0;
        if (rx_is_num(out, &a) && rx_is_num(r, &b)) {
            rx_fmt_num_ex(op == '+' ? a + b : a - b, ps->ctx->digits, ps->ctx->form_eng, out, osz);
        } else {
            rx_raise_cond(ps->ctx, RX_COND_SYNTAX, 47, "bad arithmetic operand");
            k68_strcpy(out, "0");
        }
    }
}

static int can_start_primary(const char *p) {
    return (*p == '\'' || *p == '"' || *p == '(' || rx_is_dig(*p) || rx_is_alpha(*p) ||
            (*p == '.' && rx_is_dig(p[1])));
}

static void psr_concat(rx_psr_t *ps, char *out, size_t osz) {
    psr_add(ps, out, osz);
    for (;;) {
        const char *before_ws = ps->p;
        int had_space = 0;
        while (*ps->p == ' ' || *ps->p == '\t') { had_space = 1; ps->p++; }
        if (ps->p[0] == '|' && ps->p[1] == '|') {
            ps->p += 2;
            char r[RX_VAL_SZ]; psr_add(ps, r, sizeof(r));
            size_t cur = k68_strlen(out);
            if (cur + 1 < osz) k68_strncpy(out + cur, r, osz - cur);
        } else if (can_start_primary(ps->p) &&
                   !kw_match(ps->p, "THEN") && !kw_match(ps->p, "ELSE") &&
                   !kw_match(ps->p, "TO") && !kw_match(ps->p, "BY") &&
                   !kw_match(ps->p, "FOR") && !kw_match(ps->p, "WHILE") &&
                   !kw_match(ps->p, "UNTIL") && !kw_match(ps->p, "WITH") &&
                   !kw_match(ps->p, "END") && !kw_match(ps->p, "WHEN") &&
                   !kw_match(ps->p, "OTHERWISE")) {
            char r[RX_VAL_SZ]; psr_add(ps, r, sizeof(r));
            size_t cur = k68_strlen(out);
            if (had_space && cur + 1 < osz) { out[cur++] = ' '; out[cur] = '\0'; }
            if (cur + 1 < osz) k68_strncpy(out + cur, r, osz - cur);
        } else {
            ps->p = before_ws;
            break;
        }
    }
}

static int cmp_vals(rx_ctx_t *ctx, const char *a, const char *b, int strict) {
    if (strict) return k68_strcmp(a, b);
    double da = 0.0, db = 0.0;
    if (rx_is_num(a, &da) && rx_is_num(b, &db)) {
        if (ctx && ctx->fuzz > 0 && ctx->digits > ctx->fuzz) {
            double aa = da < 0 ? -da : da;
            double ab = db < 0 ? -db : db;
            double mx = aa > ab ? aa : ab;
            double diff = da - db;
            if (diff < 0) diff = -diff;
            if (mx > 0.0) {
                int eff = ctx->digits - ctx->fuzz;
                double eps = 0.5;
                for (int i = 1; i < eff; i++) eps *= 0.1;
                if (diff <= mx * eps) return 0;
            }
        }
        if (da < db) return -1;
        if (da > db) return 1;
        return 0;
    }
    char ta[RX_VAL_SZ], tb[RX_VAL_SZ];
    k68_strncpy(ta, a, sizeof(ta)); rx_trim(ta);
    k68_strncpy(tb, b, sizeof(tb)); rx_trim(tb);
    return k68_strcmp(ta, tb);
}

static void psr_cmp(rx_psr_t *ps, char *out, size_t osz) {
    psr_concat(ps, out, osz);
    for (;;) {
        psr_ws(ps);
        const char *p = ps->p;
        int op = 0, strict = 0, len = 0;
        int is_neg = (p[0] == '\\' || p[0] == '/' || p[0] == '!' || p[0] == '~');
        if      (k68_strncmp(p, "==", 2) == 0)  { op = 1; strict = 1; len = 2; }
        else if (is_neg && k68_strncmp(p + 1, "==", 2) == 0) { op = 2; strict = 1; len = 3; }
        else if (is_neg && k68_strncmp(p + 1, ">>", 2) == 0) { op = 5; strict = 1; len = 3; }
        else if (is_neg && k68_strncmp(p + 1, "<<", 2) == 0) { op = 6; strict = 1; len = 3; }
        else if (k68_strncmp(p, ">>=", 3) == 0) { op = 6; strict = 1; len = 3; }
        else if (k68_strncmp(p, "<<=", 3) == 0) { op = 5; strict = 1; len = 3; }
        else if (k68_strncmp(p, ">>", 2) == 0)  { op = 4; strict = 1; len = 2; }
        else if (k68_strncmp(p, "<<", 2) == 0)  { op = 3; strict = 1; len = 2; }
        else if ((is_neg && p[1] == '=') || k68_strncmp(p, "<>", 2) == 0 || k68_strncmp(p, "><", 2) == 0) { op = 2; len = 2; }
        else if (is_neg && p[1] == '>')         { op = 5; len = 2; }
        else if (is_neg && p[1] == '<')         { op = 6; len = 2; }
        else if (k68_strncmp(p, ">=", 2) == 0)  { op = 6; len = 2; }
        else if (k68_strncmp(p, "<=", 2) == 0)  { op = 5; len = 2; }
        else if (p[0] == '=')                   { op = 1; len = 1; }
        else if (p[0] == '>')                   { op = 4; len = 1; }
        else if (p[0] == '<')                   { op = 3; len = 1; }
        else break;
        ps->p += len;
        char r[RX_VAL_SZ]; psr_concat(ps, r, sizeof(r));
        int c = cmp_vals(ps->ctx, out, r, strict);
        int res = (op == 1) ? (c == 0) : (op == 2) ? (c != 0) : (op == 3) ? (c < 0) :
                  (op == 4) ? (c > 0) : (op == 5) ? (c <= 0) : (c >= 0);
        k68_strcpy(out, res ? "1" : "0");
    }
}

static void psr_and(rx_psr_t *ps, char *out, size_t osz) {
    psr_cmp(ps, out, osz);
    for (;;) {
        psr_ws(ps);
        if (ps->p[0] == '&' && ps->p[1] != '&') {
            ps->p++;
            char r[RX_VAL_SZ]; psr_cmp(ps, r, sizeof(r));
            k68_strcpy(out, (rx_truth(out) && rx_truth(r)) ? "1" : "0");
        } else break;
    }
}

static void psr_or(rx_psr_t *ps, char *out, size_t osz) {
    psr_and(ps, out, osz);
    for (;;) {
        psr_ws(ps);
        if (ps->p[0] == '|' && ps->p[1] != '|') {
            ps->p++;
            char r[RX_VAL_SZ]; psr_and(ps, r, sizeof(r));
            k68_strcpy(out, (rx_truth(out) || rx_truth(r)) ? "1" : "0");
        } else if (ps->p[0] == '&' && ps->p[1] == '&') {
            ps->p += 2;
            char r[RX_VAL_SZ]; psr_and(ps, r, sizeof(r));
            k68_strcpy(out, (rx_truth(out) != rx_truth(r)) ? "1" : "0");
        } else break;
    }
}

void rx_eval_expr(rx_ctx_t *ctx, const char *expr, char *out, size_t osz) {
    if (!osz) return;
    out[0] = '\0';
    if (!expr || !expr[0]) return;
    rx_psr_t ps;
    ps.ctx = ctx;
    ps.p = expr;
    ps.err = 0;
    psr_or(&ps, out, osz);
}

int rx_eval_math_standalone(const char *expr, char *out, size_t osz) {
    if (!expr || !osz) return -1;
    rx_ctx_t *ctx = (rx_ctx_t *)k68_zalloc(sizeof(rx_ctx_t));
    rx_frame_t *fr = (rx_frame_t *)k68_zalloc(sizeof(rx_frame_t));
    if (!ctx || !fr) { if (ctx) k68_free(ctx); if (fr) k68_free(fr); return -1; }
    ctx->frames[0] = fr;
    ctx->fp = 0;
    fr->parent_frame = -1;
    fr->is_proc = 1;
    ctx->digits = 9;
    rx_eval_expr(ctx, expr, out, osz);
    k68_free(fr);
    k68_free(ctx);
    return 0;
}

/* ==================== Preprocessor (Nested Comments, Continuations, Clauses, Labels) ==================== */

static void emit_clause(rx_ctx_t *ctx, const char *raw, int lineno) {
    if (ctx->nclauses >= RX_MAX_CLAUSES) return;
    char buf[256]; k68_strncpy(buf, raw, sizeof(buf)); rx_trim(buf);
    if (!buf[0]) return;

    /* Check leading label: IDENT [ws] : [rest] (allows dots/$/@/#, rejects :=) */
    if (rx_is_alpha(buf[0])) {
        size_t i = 0;
        while (buf[i] && rx_is_symch(buf[i])) i++;
        size_t j = i;
        while (buf[j] && (buf[j] == ' ' || buf[j] == '\t')) j++;
        if (i > 0 && buf[j] == ':' && buf[j + 1] != '=') {
            if (ctx->nlabels < RX_MAX_LABELS) {
                char lname[32];
                size_t ll = (i > 31) ? 31 : i;
                k68_memcpy(lname, buf, ll); lname[ll] = '\0'; rx_str_upper(lname);
                k68_strncpy(ctx->labels[ctx->nlabels].name, lname, 32);
                ctx->labels[ctx->nlabels].pc = ctx->nclauses;
                ctx->nlabels++;
            }
            emit_clause(ctx, buf + j + 1, lineno);
            return;
        }
    }

    /* Split IF cond THEN rest  /  WHEN cond THEN rest */
    if (kw_match(buf, "IF") || kw_match(buf, "WHEN")) {
        char q = 0; int pd = 0;
        for (size_t i = 0; buf[i]; i++) {
            char c = buf[i];
            if (q) {
                if (c == q) {
                    if (buf[i + 1] == q) { i++; continue; }
                    q = 0;
                }
                continue;
            }
            if (c == '\'' || c == '"') { q = c; continue; }
            if (c == '(') pd++;
            else if (c == ')' && pd > 0) pd--;
            else if (pd == 0 && i > 2 && rx_is_ws(buf[i - 1]) && kw_match(buf + i, "THEN")) {
                char head[256];
                size_t hl = i + 4; if (hl >= sizeof(head)) hl = sizeof(head) - 1;
                k68_memcpy(head, buf, hl); head[hl] = '\0';
                rx_trim(head);
                if (ctx->nclauses < RX_MAX_CLAUSES) {
                    k68_strncpy(ctx->clauses[ctx->nclauses].text, head, 255);
                    ctx->clauses[ctx->nclauses].lineno = lineno;
                    ctx->nclauses++;
                }
                const char *after = buf + i + 4;
                while (*after && rx_is_ws(*after)) after++;
                if (*after) emit_clause(ctx, after, lineno);
                return;
            }
        }
    }

    /* Split ELSE rest / OTHERWISE rest */
    if (kw_match(buf, "ELSE") && buf[4] != '\0') {
        if (ctx->nclauses < RX_MAX_CLAUSES) {
            k68_strcpy(ctx->clauses[ctx->nclauses].text, "ELSE");
            ctx->clauses[ctx->nclauses].lineno = lineno;
            ctx->nclauses++;
        }
        emit_clause(ctx, buf + 4, lineno);
        return;
    }
    if (kw_match(buf, "OTHERWISE") && buf[9] != '\0') {
        if (ctx->nclauses < RX_MAX_CLAUSES) {
            k68_strcpy(ctx->clauses[ctx->nclauses].text, "OTHERWISE");
            ctx->clauses[ctx->nclauses].lineno = lineno;
            ctx->nclauses++;
        }
        emit_clause(ctx, buf + 9, lineno);
        return;
    }

    k68_strncpy(ctx->clauses[ctx->nclauses].text, buf, 255);
    ctx->clauses[ctx->nclauses].lineno = lineno;
    ctx->nclauses++;
}

static void rx_compile(rx_ctx_t *ctx, const char *script, int save_src_lines) {
    size_t slen = k68_strlen(script);
    if (save_src_lines) {
        ctx->src_copy = (char *)k68_malloc(slen + 1);
        if (ctx->src_copy) {
            k68_memcpy(ctx->src_copy, script, slen + 1);
            char *p = ctx->src_copy;
            while (*p && ctx->nsrc_lines < 256) {
                ctx->src_lines[ctx->nsrc_lines++] = p;
                while (*p && *p != '\n' && *p != '\r') p++;
                if (*p == '\r') *p++ = '\0';
                if (*p == '\n') *p++ = '\0';
            }
        }
    }

    /* Strip nested comments, honor quotes, handle comma line continuations, split clauses */
    char clause[256]; size_t ci = 0;
    int cdepth = 0, lineno = 1, clause_line = 1;
    char q = 0;
    const char *p = script;
    while (*p) {
        char c = *p;
        if (cdepth > 0) {
            if (c == '/' && p[1] == '*') { cdepth++; p += 2; continue; }
            if (c == '*' && p[1] == '/') {
                cdepth--; p += 2;
                if (cdepth == 0 && ci > 0 && !rx_is_ws(clause[ci - 1]) && ci + 1 < sizeof(clause)) {
                    clause[ci++] = ' ';
                }
                continue;
            }
            if (c == '\n') lineno++;
            p++; continue;
        }
        if (q) {
            if (c == q) {
                if (p[1] == q) {
                    if (ci + 2 < sizeof(clause)) { clause[ci++] = c; clause[ci++] = c; }
                    p += 2; continue;
                }
                q = 0;
            }
            if (c == '\n') lineno++;
            if (ci + 1 < sizeof(clause)) clause[ci++] = c;
            p++; continue;
        }
        if (c == '/' && p[1] == '*') { cdepth = 1; p += 2; continue; }
        if (c == '\'' || c == '"') {
            if (ci == 0) clause_line = lineno;
            q = c;
            if (ci + 1 < sizeof(clause)) clause[ci++] = c;
            p++; continue;
        }
        if (c == ',') {
            /* Look ahead past spaces/tabs and nested comments for newline continuation */
            const char *la = p + 1;
            int ldepth = 0, extra_nl = 0;
            while (*la) {
                if (ldepth > 0) {
                    if (la[0] == '/' && la[1] == '*') { ldepth++; la += 2; continue; }
                    if (la[0] == '*' && la[1] == '/') { ldepth--; la += 2; continue; }
                    if (*la == '\n') extra_nl++;
                    la++; continue;
                }
                if (*la == ' ' || *la == '\t') { la++; continue; }
                if (la[0] == '/' && la[1] == '*') { ldepth = 1; la += 2; continue; }
                break;
            }
            if (*la == '\r' || *la == '\n') {
                if (*la == '\r') la++;
                if (*la == '\n') { la++; extra_nl++; }
                lineno += extra_nl;
                p = la;
                if (ci + 1 < sizeof(clause)) clause[ci++] = ' ';
                continue;
            }
        }
        if (c == ';' || c == '\n' || c == '\r') {
            if (c == '\n') lineno++;
            if (c == '\r' && p[1] == '\n') { p++; lineno++; }
            clause[ci] = '\0';
            if (ci > 0) emit_clause(ctx, clause, clause_line);
            ci = 0;
            p++; continue;
        }
        if (ci == 0 && rx_is_ws(c)) { p++; continue; }
        if (ci == 0) clause_line = lineno;
        if (ci + 1 < sizeof(clause)) clause[ci++] = c;
        p++;
    }
    clause[ci] = '\0';
    if (ci > 0) emit_clause(ctx, clause, clause_line);
}

static int find_label(rx_ctx_t *ctx, const char *name) {
    char up[32]; k68_strncpy(up, name, 31); rx_str_upper(up);
    for (int i = 0; i < ctx->nlabels; i++) {
        if (k68_strcmp(ctx->labels[i].name, up) == 0) return ctx->labels[i].pc;
    }
    return -1;
}

static int find_matching_end(rx_ctx_t *ctx, int start_pc) {
    int depth = 1;
    for (int i = start_pc + 1; i < ctx->nclauses; i++) {
        const char *t = ctx->clauses[i].text;
        if (kw_match(t, "DO") || kw_match(t, "SELECT")) depth++;
        else if (kw_match(t, "END")) { depth--; if (depth == 0) return i; }
    }
    return ctx->nclauses - 1;
}

/* Skip one logical unit (single statement, DO..END, SELECT..END, or IF..THEN..[ELSE..]) */
static int skip_unit(rx_ctx_t *ctx, int pc) {
    if (pc >= ctx->nclauses) return pc;
    const char *t = ctx->clauses[pc].text;
    if (kw_match(t, "DO") || kw_match(t, "SELECT")) {
        return find_matching_end(ctx, pc) + 1;
    }
    if (kw_match(t, "IF")) {
        int nxt = skip_unit(ctx, pc + 1);
        if (nxt < ctx->nclauses && kw_match(ctx->clauses[nxt].text, "ELSE")) {
            return skip_unit(ctx, nxt + 1);
        }
        return nxt;
    }
    return pc + 1;
}

/* ==================== PARSE Implementation ==================== */

static int parse_read_paren_val(rx_ctx_t *ctx, const char **pp, char *out, size_t osz) {
    const char *p = *pp;
    if (*p != '(') return 0;
    p++;
    char vn[48]; size_t vi = 0;
    while (*p && rx_is_ws(*p)) p++;
    while (*p && *p != ')' && !rx_is_ws(*p) && vi + 1 < sizeof(vn)) vn[vi++] = *p++;
    vn[vi] = '\0';
    while (*p && *p != ')') p++;
    if (*p == ')') p++;
    *pp = p;
    int saved_nv = ctx->no_novalue_trap;
    ctx->no_novalue_trap = 1;
    rx_get_var(ctx, vn, out, osz);
    ctx->no_novalue_trap = saved_nv;
    return 1;
}

static void rx_parse_template(rx_ctx_t *ctx, const char *src_in, const char *tpl) {
    char src[RX_VAL_SZ]; k68_strncpy(src, src_in, sizeof(src));
    int slen = (int)k68_strlen(src);
    int pos = 0;
    const char *p = tpl;

    while (*p) {
        while (*p && rx_is_ws(*p)) p++;
        if (!*p) break;

        /* Check next target variable/placeholder */
        char var[48]; var[0] = '\0';
        int is_dot = 0;
        if (*p != '\'' && *p != '"' && *p != '(' && *p != '=' && *p != '+' && *p != '-' && !rx_is_dig(*p)) {
            size_t vi = 0;
            while (*p && !rx_is_ws(*p) && *p != '\'' && *p != '"' && *p != '(' &&
                   *p != '=' && *p != '+' && *p != '-' && *p != ',' && vi + 1 < sizeof(var)) {
                var[vi++] = *p++;
            }
            var[vi] = '\0';
            if (k68_strcmp(var, ".") == 0) { is_dot = 1; var[0] = '\0'; }
        }

        while (*p && rx_is_ws(*p)) p++;

        /* Pattern delimiter: literal string OR variable (varname) */
        if (*p == '\'' || *p == '"' || *p == '(') {
            char pat[64]; pat[0] = '\0';
            if (*p == '(') {
                parse_read_paren_val(ctx, &p, pat, sizeof(pat));
            } else {
                char q = *p++; size_t pi = 0;
                while (*p && pi + 1 < sizeof(pat)) {
                    if (*p == q) {
                        if (p[1] == q) { pat[pi++] = q; p += 2; continue; }
                        p++; break;
                    }
                    pat[pi++] = *p++;
                }
                pat[pi] = '\0';
            }
            size_t plen = k68_strlen(pat);
            const char *found = (plen > 0 && pos <= slen) ? k68_strstr(src + pos, pat) : NULL;
            char seg[RX_VAL_SZ];
            if (found) {
                int fl = (int)(found - (src + pos));
                if (fl >= (int)sizeof(seg)) fl = (int)sizeof(seg) - 1;
                k68_memcpy(seg, src + pos, (size_t)fl); seg[fl] = '\0';
                pos = (int)(found - src) + (int)plen;
            } else {
                k68_strncpy(seg, pos <= slen ? src + pos : "", sizeof(seg));
                pos = slen;
            }
            if (var[0]) rx_set_var(ctx, var, seg);
            continue;
        }
        /* Positional pattern: =n, +n, -n, n, or =(var), +(var), -(var) */
        if (*p == '=' || *p == '+' || *p == '-' || rx_is_dig(*p)) {
            char mode = '=';
            if (*p == '=' || *p == '+' || *p == '-') mode = *p++;
            int n = 0;
            if (*p == '(') {
                char nb[32];
                parse_read_paren_val(ctx, &p, nb, sizeof(nb));
                n = k68_atoi(nb);
            } else {
                while (rx_is_dig(*p)) { n = n * 10 + (*p - '0'); p++; }
            }
            int new_pos = (mode == '+') ? (pos + n) : (mode == '-') ? (pos - n) : (n - 1);
            if (new_pos < 0) new_pos = 0;
            if (new_pos > slen) new_pos = slen;
            int seg_len = (new_pos > pos) ? (new_pos - pos) : 0;
            char seg[RX_VAL_SZ];
            if (seg_len >= (int)sizeof(seg)) seg_len = (int)sizeof(seg) - 1;
            k68_memcpy(seg, src + pos, (size_t)seg_len); seg[seg_len] = '\0';
            pos = new_pos;
            if (var[0]) rx_set_var(ctx, var, seg);
            continue;
        }

        if (!var[0] && !is_dot) continue;
        if (!*p) {
            /* Last variable gets remainder directly (no leading whitespace stripping per REXX spec) */
            char seg[RX_VAL_SZ];
            k68_strncpy(seg, pos <= slen ? src + pos : "", sizeof(seg));
            if (var[0]) rx_set_var(ctx, var, seg);
            pos = slen;
        } else {
            /* Followed by another variable/dot: skip leading ws, take word, consume at most 1 blank */
            while (pos < slen && rx_is_ws(src[pos])) pos++;
            char seg[RX_VAL_SZ]; size_t si = 0;
            while (pos < slen && !rx_is_ws(src[pos]) && si + 1 < sizeof(seg)) seg[si++] = src[pos++];
            seg[si] = '\0';
            if (pos < slen && (src[pos] == ' ' || src[pos] == '\t')) pos++;
            if (var[0]) rx_set_var(ctx, var, seg);
        }
    }
}

static const char *find_parse_with(const char *s) {
    char q = 0; int pd = 0;
    for (const char *p = s; *p; p++) {
        char c = *p;
        if (q) {
            if (c == q) {
                if (p[1] == q) { p++; continue; }
                q = 0;
            }
            continue;
        }
        if (c == '\'' || c == '"') { q = c; continue; }
        if (c == '(') { pd++; continue; }
        if (c == ')' && pd > 0) { pd--; continue; }
        if (pd == 0 && (p == s || rx_is_ws(p[-1])) && kw_match(p, "WITH")) return p;
    }
    return NULL;
}

static void rx_exec_parse(rx_ctx_t *ctx, const char *args) {
    const char *p = args;
    int do_upper = 0;
    while (*p && rx_is_ws(*p)) p++;
    if (kw_match(p, "UPPER")) { do_upper = 1; p += 5; while (*p && rx_is_ws(*p)) p++; }

    char src_buf[RX_VAL_SZ]; src_buf[0] = '\0';
    int is_arg = 0;
    if (kw_match(p, "ARG")) { is_arg = 1; p += 3; }
    else if (kw_match(p, "PULL")) {
        p += 4;
        if (!rx_queue_pull(src_buf, sizeof(src_buf))) {
            if (ctx->opt_prompt[0]) kcon_puts(ctx->opt_prompt);
            kcon_readline(src_buf, sizeof(src_buf) - 1);
        }
    } else if (kw_match(p, "EXTERNAL") || kw_match(p, "LINEIN")) {
        p += kw_match(p, "EXTERNAL") ? 8 : 6;
        if (ctx->opt_prompt[0]) kcon_puts(ctx->opt_prompt);
        kcon_readline(src_buf, sizeof(src_buf) - 1);
    } else if (kw_match(p, "NUMERIC")) {
        p += 7;
        k68_snprintf(src_buf, sizeof(src_buf), "%d %d %s",
                     ctx->digits, ctx->fuzz, ctx->form_eng ? "ENGINEERING" : "SCIENTIFIC");
    } else if (kw_match(p, "VAR")) {
        p += 3; while (*p && rx_is_ws(*p)) p++;
        char vn[48]; size_t vi = 0;
        while (*p && !rx_is_ws(*p) && vi + 1 < sizeof(vn)) vn[vi++] = *p++;
        vn[vi] = '\0';
        int saved_nv = ctx->no_novalue_trap;
        ctx->no_novalue_trap = 1;
        rx_get_var(ctx, vn, src_buf, sizeof(src_buf));
        ctx->no_novalue_trap = saved_nv;
    } else if (kw_match(p, "VALUE")) {
        p += 5; while (*p && rx_is_ws(*p)) p++;
        const char *w = find_parse_with(p);
        if (w) {
            char ex[192]; size_t el = (size_t)(w - p); if (el > 191) el = 191;
            k68_memcpy(ex, p, el); ex[el] = '\0'; rx_trim(ex);
            rx_eval_expr(ctx, ex, src_buf, sizeof(src_buf));
            p = w + 4;
        }
    } else if (kw_match(p, "SOURCE")) {
        p += 6;
        const char *fp = ctx->file_path[0] ? ctx->file_path : "INLINE";
        k68_snprintf(src_buf, sizeof(src_buf), "COMMAND 0 %s %s rexx %s", fp, fp, ctx->address);
    } else if (kw_match(p, "VERSION")) {
        p += 7;
        k68_strcpy(src_buf, "ARexx 1.15 AmigaOS68k 47.3");
    }

    while (*p && rx_is_ws(*p)) p++;
    rx_frame_t *fr = ctx->frames[ctx->fp];
    int ai = 0;
    while (*p) {
        char tpl_part[160]; size_t ti = 0; char q = 0;
        while (*p && ti + 1 < sizeof(tpl_part)) {
            if (q) {
                if (*p == q) {
                    if (p[1] == q && ti + 2 < sizeof(tpl_part)) { tpl_part[ti++] = *p++; tpl_part[ti++] = *p++; continue; }
                    q = 0;
                }
            } else if (*p == '\'' || *p == '"') q = *p;
            else if (*p == ',') break;
            tpl_part[ti++] = *p++;
        }
        tpl_part[ti] = '\0';
        char part_src[RX_VAL_SZ];
        if (is_arg) k68_strncpy(part_src, (ai < fr->nargs) ? fr->arg_strs[ai] : "", sizeof(part_src));
        else if (ai == 0) k68_strncpy(part_src, src_buf, sizeof(part_src));
        else part_src[0] = '\0';
        if (do_upper) rx_str_upper(part_src);
        rx_parse_template(ctx, part_src, tpl_part);
        ai++;
        if (*p == ',') p++;
        else break;
    }
}

/* ==================== Statement Execution Engine ==================== */

static void rx_exec_unit(rx_ctx_t *ctx);

static void rx_extract_cond_clause(const char *s, rx_do_t *d) {
    char q = 0; int pd = 0;
    for (const char *p = s; *p; p++) {
        if (q) { if (*p == q) { if (p[1] == q) { p++; continue; } q = 0; } continue; }
        if (*p == '\'' || *p == '"') { q = *p; continue; }
        if (*p == '(') { pd++; continue; }
        if (*p == ')' && pd > 0) { pd--; continue; }
        if (pd == 0 && p > s && rx_is_ws(p[-1])) {
            if (kw_match(p, "WHILE")) {
                d->cond_kind = 'W';
                k68_strncpy(d->cond_expr, p + 5, sizeof(d->cond_expr));
                rx_trim(d->cond_expr);
                return;
            }
            if (kw_match(p, "UNTIL")) {
                d->cond_kind = 'U';
                k68_strncpy(d->cond_expr, p + 5, sizeof(d->cond_expr));
                rx_trim(d->cond_expr);
                return;
            }
        }
    }
}

static void rx_exec_do_header(rx_ctx_t *ctx, int do_pc, const char *spec) {
    int end_pc = find_matching_end(ctx, do_pc);
    rx_do_t d; k68_memset(&d, 0, sizeof(d));
    d.start_pc = do_pc;
    d.end_pc = end_pc;

    char s[192]; k68_strncpy(s, spec, sizeof(s)); rx_trim(s);
    if (!s[0]) {
        d.kind = 0; /* simple DO..END */
    } else if (kw_match(s, "FOREVER")) {
        d.kind = 1;
        rx_extract_cond_clause(s + 7, &d);
    } else if (kw_match(s, "WHILE")) {
        d.kind = 4; d.cond_kind = 'W';
        k68_strncpy(d.cond_expr, s + 5, sizeof(d.cond_expr));
    } else if (kw_match(s, "UNTIL")) {
        d.kind = 4; d.cond_kind = 'U';
        k68_strncpy(d.cond_expr, s + 5, sizeof(d.cond_expr));
    } else {
        /* Check controlled loop: var = init [TO end] [BY step] [FOR count] [WHILE/UNTIL cond] */
        const char *eq = k68_strchr(s, '=');
        int is_ctrl = 0;
        if (eq && eq[1] != '=' && rx_is_alpha(s[0])) {
            is_ctrl = 1;
            for (const char *t = s; t < eq; t++) if (!rx_is_symch(*t) && !rx_is_ws(*t)) { is_ctrl = 0; break; }
        }
        if (is_ctrl) {
            d.kind = 3;
            d.by_val = 1.0;
            size_t vn = (size_t)(eq - s); if (vn > 31) vn = 31;
            k68_memcpy(d.ctrl_var, s, vn); d.ctrl_var[vn] = '\0'; rx_trim(d.ctrl_var);

            const char *p = eq + 1;
            char seg[160]; char cur_kw = 'I';
            while (*p) {
                while (*p && rx_is_ws(*p)) p++;
                if (!*p) break;
                size_t si = 0; char q = 0; int pd = 0; char next_kw = 0;
                while (*p && si + 1 < sizeof(seg)) {
                    if (q) {
                        if (*p == q) {
                            if (p[1] == q && si + 2 < sizeof(seg)) { seg[si++] = *p++; seg[si++] = *p++; continue; }
                            q = 0;
                        }
                    } else if (*p == '\'' || *p == '"') q = *p;
                    else if (*p == '(') pd++;
                    else if (*p == ')' && pd > 0) pd--;
                    else if (pd == 0 && si > 0 && rx_is_ws(*(p - 1))) {
                        if (kw_match(p, "TO")) { next_kw = 'T'; break; }
                        if (kw_match(p, "BY")) { next_kw = 'B'; break; }
                        if (kw_match(p, "FOR")) { next_kw = 'F'; break; }
                        if (kw_match(p, "WHILE")) { next_kw = 'W'; break; }
                        if (kw_match(p, "UNTIL")) { next_kw = 'U'; break; }
                    }
                    seg[si++] = *p++;
                }
                seg[si] = '\0'; rx_trim(seg);
                char val[RX_VAL_SZ]; double dv = 0.0;
                if (cur_kw == 'W' || cur_kw == 'U') {
                    d.cond_kind = cur_kw;
                    k68_strncpy(d.cond_expr, seg, sizeof(d.cond_expr));
                } else {
                    rx_eval_expr(ctx, seg, val, sizeof(val));
                    rx_is_num(val, &dv);
                    if (cur_kw == 'I') rx_set_var(ctx, d.ctrl_var, val);
                    else if (cur_kw == 'T') { d.has_end = 1; d.end_val = dv; }
                    else if (cur_kw == 'B') d.by_val = dv;
                    else if (cur_kw == 'F') { d.has_for = 1; d.for_left = (long)dv; }
                }
                if (next_kw == 'T') p += 2;
                else if (next_kw == 'B') p += 2;
                else if (next_kw == 'F') p += 3;
                else if (next_kw == 'W') p += 5;
                else if (next_kw == 'U') p += 5;
                else break;
                cur_kw = next_kw;
            }
        } else {
            /* Repeat count: DO expr [WHILE/UNTIL cond] */
            char cnt_expr[192];
            k68_strncpy(cnt_expr, s, sizeof(cnt_expr));
            rx_extract_cond_clause(cnt_expr, &d);
            if (d.cond_kind) {
                char q = 0; int pd = 0;
                for (size_t i = 0; cnt_expr[i]; i++) {
                    if (q) { if (cnt_expr[i] == q) { if (cnt_expr[i + 1] == q) { i++; continue; } q = 0; } continue; }
                    if (cnt_expr[i] == '\'' || cnt_expr[i] == '"') { q = cnt_expr[i]; continue; }
                    if (cnt_expr[i] == '(') { pd++; continue; }
                    if (cnt_expr[i] == ')' && pd > 0) { pd--; continue; }
                    if (pd == 0 && i > 0 && rx_is_ws(cnt_expr[i - 1]) &&
                        (kw_match(cnt_expr + i, "WHILE") || kw_match(cnt_expr + i, "UNTIL"))) {
                        cnt_expr[i] = '\0'; rx_trim(cnt_expr); break;
                    }
                }
            }
            char val[RX_VAL_SZ]; double dv = 0.0;
            rx_eval_expr(ctx, cnt_expr, val, sizeof(val));
            rx_is_num(val, &dv);
            d.kind = 2;
            d.count_left = (long)dv;
        }
    }

    int skip = 0;
    if (d.kind == 2 && d.count_left <= 0) skip = 1;
    if (d.kind == 3) {
        char tmp[RX_VAL_SZ]; double cv = 0.0;
        rx_get_var(ctx, d.ctrl_var, tmp, sizeof(tmp)); rx_is_num(tmp, &cv);
        if (d.has_end && ((d.by_val >= 0 && cv > d.end_val) || (d.by_val < 0 && cv < d.end_val))) skip = 1;
        if (d.has_for && d.for_left <= 0) skip = 1;
    }
    if (!skip && d.cond_kind == 'W') {
        char cv[RX_VAL_SZ]; rx_eval_expr(ctx, d.cond_expr, cv, sizeof(cv));
        if (!rx_truth(cv)) skip = 1;
    }
    if (skip) { ctx->pc = end_pc + 1; return; }
    if (ctx->do_sp < RX_MAX_DO_STK) ctx->do_stk[ctx->do_sp++] = d;
    ctx->pc = do_pc + 1;
}

static void rx_exec_end(rx_ctx_t *ctx, const char *arg) {
    char ename[32];
    k68_strncpy(ename, arg ? arg : "", sizeof(ename));
    rx_trim(ename);

    if (ctx->sel_sp > 0) {
        int sel_start = ctx->sel_stk[ctx->sel_sp - 1].start_pc;
        if (ctx->do_sp == 0 || sel_start > ctx->do_stk[ctx->do_sp - 1].start_pc) {
            ctx->sel_sp--;
            ctx->pc++;
            return;
        }
    }
    if (ctx->do_sp == 0) { ctx->pc++; return; }
    rx_do_t *d = &ctx->do_stk[ctx->do_sp - 1];
    if (ename[0] && k68_stricmp(d->ctrl_var, ename) != 0) {
        rx_raise_cond(ctx, RX_COND_SYNTAX, 27, ename);
        ctx->do_sp--;
        ctx->pc++;
        return;
    }
    if (d->kind == 0) { ctx->do_sp--; ctx->pc++; return; }

    if (d->cond_kind == 'U') {
        char cv[RX_VAL_SZ]; rx_eval_expr(ctx, d->cond_expr, cv, sizeof(cv));
        if (rx_truth(cv)) { ctx->do_sp--; ctx->pc++; return; }
    }
    if (d->kind == 2) {
        d->count_left--;
        if (d->count_left <= 0) { ctx->do_sp--; ctx->pc++; return; }
    } else if (d->kind == 3) {
        char tmp[RX_VAL_SZ]; double cv = 0.0;
        rx_get_var(ctx, d->ctrl_var, tmp, sizeof(tmp)); rx_is_num(tmp, &cv);
        cv += d->by_val;
        rx_fmt_num_ex(cv, ctx->digits, ctx->form_eng, tmp, sizeof(tmp));
        rx_set_var(ctx, d->ctrl_var, tmp);
        if (d->has_end && ((d->by_val >= 0 && cv > d->end_val) || (d->by_val < 0 && cv < d->end_val))) {
            ctx->do_sp--; ctx->pc++; return;
        }
        if (d->has_for) {
            d->for_left--;
            if (d->for_left <= 0) { ctx->do_sp--; ctx->pc++; return; }
        }
    }
    if (d->cond_kind == 'W') {
        char cv[RX_VAL_SZ]; rx_eval_expr(ctx, d->cond_expr, cv, sizeof(cv));
        if (!rx_truth(cv)) { ctx->do_sp--; ctx->pc++; return; }
    }
    ctx->pc = d->start_pc + 1;
}

static int rx_trace_active(rx_ctx_t *ctx) {
    if (g_rx_global_trace || g_rx_trace_con) return 1;
    return (ctx->trace_mode != 'N' && ctx->trace_mode != 'O');
}

static void rx_exec_host_cmd(rx_ctx_t *ctx, const char *port, const char *cmd) {
    if (ctx->trace_inhibit || ctx->trace_mode == 'S') return;
    char res[RX_VAL_SZ]; res[0] = '\0';
    int rc = arexx_send_to_port_ex(port, cmd, ctx->opt_results, res, sizeof(res));
    char rcb[16]; k68_snprintf(rcb, sizeof(rcb), "%d", rc);
    rx_set_var(ctx, "RC", rcb);
    if (ctx->opt_results && rc == 0) rx_set_var(ctx, "RESULT", res);
    if (rc != 0 && (ctx->trace_mode == 'E' || ctx->trace_mode == 'F' || ctx->trace_mode == 'A' ||
                    ctx->trace_mode == 'R' || ctx->trace_mode == 'I' || ctx->trace_mode == 'C' ||
                    (ctx->trace_mode == 'N' && (rc < 0 || rc >= ctx->opt_failat)))) {
        kcon_printf("   +++ Command returned %d\n", rc);
    }
    if (rc < 0 || rc >= ctx->opt_failat) {
        if (ctx->cond_pc[RX_COND_FAILURE] >= 0) rx_raise_cond(ctx, RX_COND_FAILURE, rc, cmd);
        else if (ctx->cond_pc[RX_COND_ERROR] >= 0) rx_raise_cond(ctx, RX_COND_ERROR, rc, cmd);
    } else if (rc != 0 && ctx->cond_pc[RX_COND_ERROR] >= 0) {
        rx_raise_cond(ctx, RX_COND_ERROR, rc, cmd);
    }
}

static int rx_dispatch_pending_cond(rx_ctx_t *ctx, int trig_pc, int ret_pc) {
    if (ctx->pending_cond < 0) return 0;
    int cond = ctx->pending_cond;
    ctx->pending_cond = -1;
    int tgt = ctx->cond_pc[cond];
    if (tgt < 0) return 0;

    int lineno = (trig_pc >= 0 && trig_pc < ctx->nclauses) ? ctx->clauses[trig_pc].lineno : 0;
    char sb[16]; k68_snprintf(sb, sizeof(sb), "%d", lineno);
    rx_set_var(ctx, "SIGL", sb);
    if (cond == RX_COND_SYNTAX && ctx->pending_err > 0) {
        char eb[16]; k68_snprintf(eb, sizeof(eb), "%d", ctx->pending_err);
        rx_set_var(ctx, "RC", eb);
    }
    k68_strncpy(ctx->last_cond_name, rx_cond_name(cond), sizeof(ctx->last_cond_name));
    k68_strncpy(ctx->last_cond_desc, ctx->pending_desc, sizeof(ctx->last_cond_desc));

    if (ctx->cond_is_call[cond] && ctx->fp + 1 < RX_MAX_FRAMES) {
        k68_strcpy(ctx->last_cond_inst, "CALL");
        k68_strcpy(ctx->last_cond_stat, "DELAY");
        rx_frame_t *fr = (rx_frame_t *)k68_zalloc(sizeof(rx_frame_t));
        if (fr) {
            fr->ret_pc = ret_pc;
            fr->is_func = 0;
            fr->is_proc = 0;
            fr->parent_frame = ctx->fp;
            fr->saved_do_sp = ctx->do_sp;
            fr->saved_sel_sp = ctx->sel_sp;
            ctx->frames[++ctx->fp] = fr;
            ctx->pc = tgt;
            return 1;
        }
    }
    k68_strcpy(ctx->last_cond_inst, "SIGNAL");
    k68_strcpy(ctx->last_cond_stat, "ON");
    ctx->cond_pc[cond] = -1; /* SIGNAL ON disables the trap per REXX spec */
    ctx->do_sp = ctx->frames[ctx->fp]->saved_do_sp;
    ctx->sel_sp = ctx->frames[ctx->fp]->saved_sel_sp;
    ctx->pc = tgt;
    return 1;
}

static void rx_handle_return(rx_ctx_t *ctx, const char *expr, int is_exit) {
    char val[RX_VAL_SZ]; val[0] = '\0';
    int has_val = 0;
    while (*expr && rx_is_ws(*expr)) expr++;
    if (*expr) { rx_eval_expr(ctx, expr, val, sizeof(val)); has_val = 1; }

    if (is_exit || ctx->fp == 0) {
        ctx->stopped = 1;
        ctx->has_ret_val = has_val;
        if (has_val) k68_strncpy(ctx->ret_val, val, RX_VAL_SZ);
        ctx->stop_rc = (is_exit && has_val) ? k68_atoi(val) : 0;
        return;
    }
    rx_frame_t *fr = ctx->frames[ctx->fp];
    int was_func = fr->is_func;
    ctx->pc = fr->ret_pc;
    ctx->do_sp = fr->saved_do_sp;
    ctx->sel_sp = fr->saved_sel_sp;
    ctx->has_ret_val = has_val;
    if (has_val) k68_strncpy(ctx->ret_val, val, RX_VAL_SZ);
    k68_free(fr);
    ctx->frames[ctx->fp--] = NULL;
    if (!was_func) {
        if (has_val) rx_set_var(ctx, "RESULT", val);
        else rx_drop_var(ctx, "RESULT");
    }
}

static void rx_exec_block_or_stmt(rx_ctx_t *ctx) {
    if (ctx->pc >= ctx->nclauses || ctx->stopped) return;
    int target_do = ctx->do_sp, target_sel = ctx->sel_sp, target_fp = ctx->fp;
    int is_compound = kw_match(ctx->clauses[ctx->pc].text, "DO") ||
                      kw_match(ctx->clauses[ctx->pc].text, "SELECT");
    rx_exec_unit(ctx);
    if (is_compound) {
        while (!ctx->stopped && ctx->pc < ctx->nclauses &&
               (ctx->fp > target_fp || ctx->do_sp > target_do || ctx->sel_sp > target_sel)) {
            rx_exec_unit(ctx);
        }
    }
}

static void rx_apply_trace_str(rx_ctx_t *ctx, const char *s) {
    while (*s && rx_is_ws(*s)) s++;
    if (!*s) return;
    while (*s == '?' || *s == '!') {
        if (*s == '?') ctx->trace_inter = (uint8_t)!ctx->trace_inter;
        else ctx->trace_inhibit = (uint8_t)!ctx->trace_inhibit;
        s++;
    }
    if (!*s) return;
    char c = rx_up(*s);
    if (c == 'A' || c == 'C' || c == 'E' || c == 'F' || c == 'I' ||
        c == 'L' || c == 'N' || c == 'O' || c == 'R' || c == 'S') {
        ctx->trace_mode = c;
    }
}

static void rx_exec_address(rx_ctx_t *ctx, const char *p) {
    char val[RX_VAL_SZ];
    while (*p && rx_is_ws(*p)) p++;
    if (!*p) {
        char tmp[24]; k68_strcpy(tmp, ctx->address);
        k68_strcpy(ctx->address, ctx->prev_address);
        k68_strcpy(ctx->prev_address, tmp);
        ctx->pc++; return;
    }
    if (kw_match(p, "VALUE")) {
        rx_eval_expr(ctx, p + 5, val, sizeof(val));
        k68_strcpy(ctx->prev_address, ctx->address);
        k68_strncpy(ctx->address, val, 23); rx_str_upper(ctx->address);
        ctx->pc++; return;
    }
    char port[24]; size_t pi = 0;
    if (*p == '\'' || *p == '"') {
        char q = *p++;
        while (*p && *p != q && pi + 1 < sizeof(port)) port[pi++] = *p++;
        if (*p == q) p++;
        port[pi] = '\0';
        rx_str_upper(port);
    } else {
        while (*p && !rx_is_ws(*p) && pi + 1 < sizeof(port)) port[pi++] = rx_up(*p++);
        port[pi] = '\0';
    }
    while (*p && rx_is_ws(*p)) p++;
    if (!*p) {
        k68_strcpy(ctx->prev_address, ctx->address);
        k68_strcpy(ctx->address, port);
        ctx->pc++; return;
    }
    rx_eval_expr(ctx, p, val, sizeof(val));
    int cur_pc = ctx->pc;
    rx_exec_host_cmd(ctx, port, val);
    if (!rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1) && ctx->pc == cur_pc) ctx->pc++;
}

static void rx_exec_unit(rx_ctx_t *ctx) {
    if (ctx->pc >= ctx->nclauses || ctx->stopped) return;
    if (++ctx->step_budget > 50000) { ctx->stopped = 1; ctx->stop_rc = 10; return; }

    if (rx_dispatch_pending_cond(ctx, ctx->pc, ctx->pc)) return;

    if (g_rx_halt) {
        g_rx_halt = 0;
        if (ctx->cond_pc[RX_COND_HALT] >= 0) {
            rx_raise_cond(ctx, RX_COND_HALT, 0, "HI");
            rx_dispatch_pending_cond(ctx, ctx->pc, ctx->pc);
            return;
        }
        kcon_puts("ARexx: execution halted (HI)\n");
        ctx->stopped = 1;
        ctx->stop_rc = 10;
        return;
    }

    int cur_pc = ctx->pc;
    const char *stmt = ctx->clauses[cur_pc].text;
    if (rx_trace_active(ctx)) {
        char tm = ctx->trace_mode;
        if (tm == 'A' || tm == 'R' || tm == 'I' || g_rx_global_trace || g_rx_trace_con) {
            kcon_printf("   %d *-* %s\n", ctx->clauses[cur_pc].lineno, stmt);
        }
    }

    char val[RX_VAL_SZ];

    if (kw_match(stmt, "NOP")) { ctx->pc++; return; }

    if (kw_match(stmt, "SAY") || kw_match(stmt, "ECHO")) {
        size_t off = kw_match(stmt, "SAY") ? 3 : 4;
        rx_eval_expr(ctx, stmt + off, val, sizeof(val));
        if (!rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) {
            kcon_printf("%s\n", val);
            ctx->pc++;
        }
        return;
    }

    if (kw_match(stmt, "ARG")) {
        char tmp[260];
        k68_snprintf(tmp, sizeof(tmp), "UPPER ARG %s", stmt + 3);
        rx_exec_parse(ctx, tmp);
        ctx->pc++; return;
    }

    if (kw_match(stmt, "UPPER")) {
        const char *p = stmt + 5;
        int saved_nv = ctx->no_novalue_trap;
        ctx->no_novalue_trap = 1;
        while (*p) {
            while (*p && rx_is_ws(*p)) p++;
            if (!*p) break;
            char vn[48]; size_t vi = 0;
            while (*p && !rx_is_ws(*p) && vi + 1 < sizeof(vn)) vn[vi++] = *p++;
            vn[vi] = '\0';
            if (rx_var_exists(ctx, vn)) {
                rx_get_var(ctx, vn, val, sizeof(val));
                rx_str_upper(val);
                rx_set_var(ctx, vn, val);
            }
        }
        ctx->no_novalue_trap = saved_nv;
        ctx->pc++; return;
    }

    if (kw_match(stmt, "PROCEDURE")) {
        rx_frame_t *fr = ctx->frames[ctx->fp];
        if (fr && ctx->fp > 0) {
            fr->is_proc = 1;
            const char *p = stmt + 9;
            while (*p && rx_is_ws(*p)) p++;
            if (kw_match(p, "EXPOSE")) {
                p += 6;
                fr->expose_list[0] = '\0';
                while (*p) {
                    while (*p && rx_is_ws(*p)) p++;
                    if (!*p) break;
                    if (*p == '(') {
                        p++;
                        char vn[48]; size_t vi = 0;
                        while (*p && *p != ')' && !rx_is_ws(*p) && vi + 1 < sizeof(vn)) vn[vi++] = *p++;
                        vn[vi] = '\0';
                        while (*p && *p != ')') p++;
                        if (*p == ')') p++;
                        if (vn[0]) {
                            size_t cur = k68_strlen(fr->expose_list);
                            if (cur + k68_strlen(vn) + 2 < sizeof(fr->expose_list)) {
                                if (cur) k68_strcat(fr->expose_list, " ");
                                k68_strcat(fr->expose_list, vn);
                            }
                            /* Look up indirect var list in parent frame */
                            int saved_fp = ctx->fp, saved_nv = ctx->no_novalue_trap;
                            ctx->fp = fr->parent_frame;
                            ctx->no_novalue_trap = 1;
                            if (rx_var_exists(ctx, vn)) {
                                rx_get_var(ctx, vn, val, sizeof(val));
                                size_t c2 = k68_strlen(fr->expose_list);
                                if (val[0] && c2 + k68_strlen(val) + 2 < sizeof(fr->expose_list)) {
                                    if (c2) k68_strcat(fr->expose_list, " ");
                                    k68_strcat(fr->expose_list, val);
                                }
                            }
                            ctx->fp = saved_fp;
                            ctx->no_novalue_trap = saved_nv;
                        }
                    } else {
                        char vn[48]; size_t vi = 0;
                        while (*p && !rx_is_ws(*p) && vi + 1 < sizeof(vn)) vn[vi++] = *p++;
                        vn[vi] = '\0';
                        size_t cur = k68_strlen(fr->expose_list);
                        if (vn[0] && cur + k68_strlen(vn) + 2 < sizeof(fr->expose_list)) {
                            if (cur) k68_strcat(fr->expose_list, " ");
                            k68_strcat(fr->expose_list, vn);
                        }
                    }
                }
            }
        }
        ctx->pc++; return;
    }

    if (kw_match(stmt, "DROP")) {
        const char *p = stmt + 4;
        int saved_nv = ctx->no_novalue_trap;
        ctx->no_novalue_trap = 1;
        while (*p) {
            while (*p && rx_is_ws(*p)) p++;
            if (!*p) break;
            if (*p == '(') {
                p++;
                char vn[48]; size_t vi = 0;
                while (*p && *p != ')' && !rx_is_ws(*p) && vi + 1 < sizeof(vn)) vn[vi++] = *p++;
                vn[vi] = '\0';
                while (*p && *p != ')') p++;
                if (*p == ')') p++;
                if (vn[0] && rx_var_exists(ctx, vn)) {
                    rx_get_var(ctx, vn, val, sizeof(val));
                    const char *q = val;
                    while (*q) {
                        while (*q && rx_is_ws(*q)) q++;
                        if (!*q) break;
                        char dv[48]; size_t di = 0;
                        while (*q && !rx_is_ws(*q) && di + 1 < sizeof(dv)) dv[di++] = *q++;
                        dv[di] = '\0';
                        if (dv[0]) rx_drop_var(ctx, dv);
                    }
                }
            } else {
                char vn[48]; size_t vi = 0;
                while (*p && !rx_is_ws(*p) && vi + 1 < sizeof(vn)) vn[vi++] = *p++;
                vn[vi] = '\0';
                if (vn[0]) rx_drop_var(ctx, vn);
            }
        }
        ctx->no_novalue_trap = saved_nv;
        ctx->pc++; return;
    }

    if (kw_match(stmt, "PUSH") || kw_match(stmt, "QUEUE")) {
        rx_eval_expr(ctx, stmt + (stmt[0] == 'P' || stmt[0] == 'p' ? 4 : 5), val, sizeof(val));
        if (!rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) {
            if (stmt[0] == 'P' || stmt[0] == 'p') rx_queue_push(val);
            else rx_queue_append(val);
            ctx->pc++;
        }
        return;
    }

    if (kw_match(stmt, "PULL")) {
        char line[RX_VAL_SZ];
        if (!rx_queue_pull(line, sizeof(line))) {
            if (ctx->opt_prompt[0]) kcon_puts(ctx->opt_prompt);
            kcon_readline(line, sizeof(line) - 1);
        }
        rx_str_upper(line);
        rx_parse_template(ctx, line, stmt + 4);
        ctx->pc++; return;
    }

    if (kw_match(stmt, "PARSE")) {
        rx_exec_parse(ctx, stmt + 5);
        if (!rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) ctx->pc++;
        return;
    }

    if (kw_match(stmt, "NUMERIC")) {
        const char *p = stmt + 7; while (*p && rx_is_ws(*p)) p++;
        if (kw_match(p, "DIGITS")) {
            p += 6; while (*p && rx_is_ws(*p)) p++;
            if (!*p) { ctx->digits = 9; }
            else {
                rx_eval_expr(ctx, p, val, sizeof(val));
                int d = k68_atoi(val);
                if (d >= 1 && d <= 14) {
                    ctx->digits = d;
                    if (ctx->fuzz >= ctx->digits) ctx->fuzz = ctx->digits - 1;
                }
            }
        } else if (kw_match(p, "FUZZ")) {
            p += 4; while (*p && rx_is_ws(*p)) p++;
            if (!*p) { ctx->fuzz = 0; }
            else {
                rx_eval_expr(ctx, p, val, sizeof(val));
                int f = k68_atoi(val);
                if (f >= 0 && f < ctx->digits) ctx->fuzz = f;
            }
        } else if (kw_match(p, "FORM")) {
            p += 4; while (*p && rx_is_ws(*p)) p++;
            if (!*p || kw_match(p, "SCIENTIFIC")) ctx->form_eng = 0;
            else if (kw_match(p, "ENGINEERING")) ctx->form_eng = 1;
            else if (kw_match(p, "VALUE")) {
                rx_eval_expr(ctx, p + 5, val, sizeof(val));
                rx_trim(val);
                if (rx_up(val[0]) == 'E') ctx->form_eng = 1;
                else if (rx_up(val[0]) == 'S') ctx->form_eng = 0;
            }
        }
        ctx->pc++; return;
    }

    if (kw_match(stmt, "OPTIONS")) {
        const char *p = stmt + 7;
        while (*p) {
            while (*p && rx_is_ws(*p)) p++;
            if (!*p) break;
            if (kw_match(p, "NO")) {
                p += 2; while (*p && rx_is_ws(*p)) p++;
                if (kw_match(p, "RESULTS")) { ctx->opt_results = 0; p += 7; }
                else if (kw_match(p, "PROMPT")) { ctx->opt_prompt[0] = '\0'; p += 6; }
                else if (kw_match(p, "CACHE")) { ctx->opt_cache = 0; p += 5; }
                else { while (*p && !rx_is_ws(*p)) p++; }
            } else if (kw_match(p, "RESULTS")) { ctx->opt_results = 1; p += 7; }
            else if (kw_match(p, "CACHE")) { ctx->opt_cache = 1; p += 5; }
            else if (kw_match(p, "FAILAT")) {
                p += 6; rx_eval_expr(ctx, p, val, sizeof(val));
                ctx->opt_failat = k68_atoi(val); break;
            } else if (kw_match(p, "PROMPT")) {
                p += 6; rx_eval_expr(ctx, p, val, sizeof(val));
                k68_strncpy(ctx->opt_prompt, val, sizeof(ctx->opt_prompt) - 1);
                ctx->opt_prompt[sizeof(ctx->opt_prompt) - 1] = '\0';
                break;
            } else {
                while (*p && !rx_is_ws(*p)) p++;
            }
        }
        ctx->pc++; return;
    }

    if (kw_match(stmt, "TRACE")) {
        const char *p = stmt + 5; while (*p && rx_is_ws(*p)) p++;
        if (kw_match(p, "VALUE")) {
            rx_eval_expr(ctx, p + 5, val, sizeof(val));
            rx_apply_trace_str(ctx, val);
        } else {
            rx_apply_trace_str(ctx, p);
        }
        ctx->pc++; return;
    }

    if (kw_match(stmt, "INTERPRET")) {
        rx_eval_expr(ctx, stmt + 9, val, sizeof(val));
        rx_exec_string_in_ctx(ctx, val, NULL, 0);
        ctx->pc++; return;
    }

    if (kw_match(stmt, "ADDRESS")) { rx_exec_address(ctx, stmt + 7); return; }
    if (kw_match(stmt, "SHELL"))   { rx_exec_address(ctx, stmt + 5); return; }

    if (kw_match(stmt, "DO")) {
        rx_exec_do_header(ctx, cur_pc, stmt + 2);
        return;
    }

    if (kw_match(stmt, "END")) {
        rx_exec_end(ctx, stmt + 3);
        (void)rx_dispatch_pending_cond(ctx, cur_pc, ctx->pc);
        return;
    }

    if (kw_match(stmt, "BREAK")) {
        while (ctx->do_sp > 0) {
            rx_do_t *d = &ctx->do_stk[--ctx->do_sp];
            if (d->kind == 0) { ctx->pc = d->end_pc + 1; return; }
        }
        ctx->stopped = 1; ctx->stop_rc = 0; return;
    }

    if (kw_match(stmt, "LEAVE") || kw_match(stmt, "ITERATE")) {
        int is_leave = kw_match(stmt, "LEAVE");
        const char *p = stmt + (is_leave ? 5 : 7);
        while (*p && rx_is_ws(*p)) p++;
        char target[32]; k68_strncpy(target, p, 31); rx_trim(target);
        while (ctx->do_sp > 0) {
            rx_do_t *d = &ctx->do_stk[ctx->do_sp - 1];
            if (!target[0] || k68_stricmp(d->ctrl_var, target) == 0) {
                if (is_leave) { ctx->pc = d->end_pc + 1; ctx->do_sp--; }
                else { ctx->pc = d->end_pc; }
                return;
            }
            ctx->do_sp--;
        }
        ctx->pc++; return;
    }

    if (kw_match(stmt, "SELECT")) {
        if (ctx->sel_sp < RX_MAX_SEL_STK) {
            ctx->sel_stk[ctx->sel_sp].start_pc = cur_pc;
            ctx->sel_stk[ctx->sel_sp].matched = 0;
            ctx->sel_sp++;
        }
        ctx->pc++; return;
    }

    if (kw_match(stmt, "WHEN")) {
        if (ctx->sel_sp > 0 && ctx->sel_stk[ctx->sel_sp - 1].matched) {
            ctx->pc = find_matching_end(ctx, ctx->sel_stk[ctx->sel_sp - 1].start_pc);
            return;
        }
        char cond[192]; k68_strncpy(cond, stmt + 4, sizeof(cond)); rx_trim(cond);
        size_t cl = k68_strlen(cond);
        if (cl >= 4 && k68_stricmp(cond + cl - 4, "THEN") == 0) { cond[cl - 4] = '\0'; rx_trim(cond); }
        rx_eval_expr(ctx, cond, val, sizeof(val));
        if (rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) return;
        if (rx_truth(val)) {
            if (ctx->sel_sp > 0) ctx->sel_stk[ctx->sel_sp - 1].matched = 1;
            int saved_fp = ctx->fp, saved_do = ctx->do_sp, cur_sel_sp = ctx->sel_sp;
            ctx->pc++;
            rx_exec_block_or_stmt(ctx);
            if (!ctx->stopped && ctx->fp == saved_fp && ctx->do_sp == saved_do && ctx->sel_sp == cur_sel_sp) {
                ctx->pc = find_matching_end(ctx, ctx->sel_stk[ctx->sel_sp - 1].start_pc);
            }
        } else {
            ctx->pc = skip_unit(ctx, cur_pc + 1);
        }
        return;
    }

    if (kw_match(stmt, "OTHERWISE")) {
        if (ctx->sel_sp > 0 && ctx->sel_stk[ctx->sel_sp - 1].matched) {
            ctx->pc = find_matching_end(ctx, ctx->sel_stk[ctx->sel_sp - 1].start_pc);
            return;
        }
        ctx->pc++;
        int end_pc = (ctx->sel_sp > 0) ? find_matching_end(ctx, ctx->sel_stk[ctx->sel_sp - 1].start_pc) : ctx->nclauses;
        while (!ctx->stopped && ctx->pc < end_pc) rx_exec_unit(ctx);
        return;
    }

    if (kw_match(stmt, "IF")) {
        char cond[192]; k68_strncpy(cond, stmt + 2, sizeof(cond)); rx_trim(cond);
        size_t cl = k68_strlen(cond);
        if (cl >= 4 && k68_stricmp(cond + cl - 4, "THEN") == 0) { cond[cl - 4] = '\0'; rx_trim(cond); }
        rx_eval_expr(ctx, cond, val, sizeof(val));
        if (rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) return;
        if (rx_truth(val)) {
            int saved_fp = ctx->fp, saved_do = ctx->do_sp;
            ctx->pc++;
            int expected_pc = skip_unit(ctx, ctx->pc);
            rx_exec_block_or_stmt(ctx);
            if (!ctx->stopped && ctx->fp == saved_fp && ctx->do_sp == saved_do &&
                ctx->pc == expected_pc && ctx->pc < ctx->nclauses &&
                kw_match(ctx->clauses[ctx->pc].text, "ELSE")) {
                ctx->pc = skip_unit(ctx, ctx->pc + 1);
            }
        } else {
            ctx->pc = skip_unit(ctx, cur_pc + 1);
            if (ctx->pc < ctx->nclauses && kw_match(ctx->clauses[ctx->pc].text, "ELSE")) {
                ctx->pc++;
                rx_exec_block_or_stmt(ctx);
            }
        }
        return;
    }

    if (kw_match(stmt, "ELSE")) {
        ctx->pc = skip_unit(ctx, cur_pc + 1);
        return;
    }

    if (kw_match(stmt, "SIGNAL")) {
        const char *p = stmt + 6; while (*p && rx_is_ws(*p)) p++;
        if (kw_match(p, "ON") || kw_match(p, "OFF")) {
            int on = kw_match(p, "ON"); p += on ? 2 : 3;
            while (*p && rx_is_ws(*p)) p++;
            char cond[24]; size_t ci = 0;
            while (*p && !rx_is_ws(*p) && ci + 1 < sizeof(cond)) cond[ci++] = rx_up(*p++);
            cond[ci] = '\0';
            int cidx = rx_cond_index(cond);
            int tgt = -1;
            if (on) {
                while (*p && rx_is_ws(*p)) p++;
                if (kw_match(p, "NAME")) { p += 4; while (*p && rx_is_ws(*p)) p++; tgt = find_label(ctx, p); }
                else tgt = find_label(ctx, cond);
            }
            if (cidx >= 0) {
                ctx->cond_pc[cidx] = tgt;
                ctx->cond_is_call[cidx] = 0;
            }
            ctx->pc++; return;
        }
        char target[48];
        if (kw_match(p, "VALUE")) {
            rx_eval_expr(ctx, p + 5, val, sizeof(val));
            rx_trim(val);
            k68_strncpy(target, val, sizeof(target));
        } else {
            k68_strncpy(target, p, sizeof(target));
            rx_trim(target);
        }
        int lpc = find_label(ctx, target);
        if (lpc >= 0) {
            char sb[16]; k68_snprintf(sb, sizeof(sb), "%d", ctx->clauses[cur_pc].lineno);
            rx_set_var(ctx, "SIGL", sb);
            ctx->do_sp = ctx->frames[ctx->fp]->saved_do_sp;
            ctx->sel_sp = ctx->frames[ctx->fp]->saved_sel_sp;
            ctx->pc = lpc;
        } else {
            rx_raise_cond(ctx, RX_COND_SYNTAX, 30, target);
            if (!rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) ctx->pc++;
        }
        return;
    }

    if (kw_match(stmt, "CALL")) {
        const char *p = stmt + 4; while (*p && rx_is_ws(*p)) p++;
        if (kw_match(p, "ON") || kw_match(p, "OFF")) {
            int on = kw_match(p, "ON"); p += on ? 2 : 3;
            while (*p && rx_is_ws(*p)) p++;
            char cond[24]; size_t ci = 0;
            while (*p && !rx_is_ws(*p) && ci + 1 < sizeof(cond)) cond[ci++] = rx_up(*p++);
            cond[ci] = '\0';
            int cidx = rx_cond_index(cond);
            int tgt = -1;
            if (on) {
                while (*p && rx_is_ws(*p)) p++;
                if (kw_match(p, "NAME")) { p += 4; while (*p && rx_is_ws(*p)) p++; tgt = find_label(ctx, p); }
                else tgt = find_label(ctx, cond);
            }
            if (cidx >= 0) {
                ctx->cond_pc[cidx] = tgt;
                ctx->cond_is_call[cidx] = 1;
            }
            ctx->pc++; return;
        }
        char fn[48]; size_t fi = 0; int quoted = 0;
        if (*p == '\'' || *p == '"') {
            quoted = 1;
            char q = *p++;
            while (*p && *p != q && fi + 1 < sizeof(fn)) fn[fi++] = rx_up(*p++);
            if (*p == q) p++;
        } else {
            while (*p && !rx_is_ws(*p) && *p != ',' && *p != '(' && fi + 1 < sizeof(fn)) fn[fi++] = rx_up(*p++);
        }
        fn[fi] = '\0';
        int has_paren = 0;
        if (*p == '(') { has_paren = 1; p++; }
        char *abuf = (char *)k68_zalloc(RX_MAX_ARGS * RX_VAL_SZ);
        if (!abuf) { ctx->pc++; return; }
        char *argv[RX_MAX_ARGS]; uint8_t present[RX_MAX_ARGS]; int argc = 0;
        for (int i = 0; i < RX_MAX_ARGS; i++) { argv[i] = abuf + i * RX_VAL_SZ; present[i] = 0; }
        while (*p && argc < RX_MAX_ARGS) {
            while (*p && rx_is_ws(*p)) p++;
            if (!*p || (has_paren && *p == ')')) break;
            char seg[160]; size_t si = 0; char q = 0; int pd = 0;
            while (*p && si + 1 < sizeof(seg)) {
                if (q) {
                    if (*p == q) {
                        if (p[1] == q && si + 2 < sizeof(seg)) { seg[si++] = *p++; seg[si++] = *p++; continue; }
                        q = 0;
                    }
                } else if (*p == '\'' || *p == '"') q = *p;
                else if (*p == '(') pd++;
                else if (*p == ')') { if (pd > 0) pd--; else if (has_paren) break; }
                else if (pd == 0 && *p == ',') break;
                seg[si++] = *p++;
            }
            seg[si] = '\0'; rx_trim(seg);
            if (seg[0]) {
                rx_eval_expr(ctx, seg, argv[argc], RX_VAL_SZ);
                present[argc] = 1;
            }
            argc++;
            if (*p == ',') p++;
        }
        if (rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) { k68_free(abuf); return; }
        int lpc = quoted ? -1 : find_label(ctx, fn);
        if (lpc >= 0 && ctx->fp + 1 < RX_MAX_FRAMES) {
            rx_frame_t *fr = (rx_frame_t *)k68_zalloc(sizeof(rx_frame_t));
            if (fr) {
                fr->ret_pc = cur_pc + 1;
                fr->is_func = 0;
                fr->is_proc = 0;
                fr->parent_frame = ctx->fp;
                fr->saved_do_sp = ctx->do_sp;
                fr->saved_sel_sp = ctx->sel_sp;
                fr->nargs = argc;
                for (int i = 0; i < argc; i++) {
                    k68_strncpy(fr->arg_strs[i], argv[i], 127);
                    fr->arg_present[i] = present[i];
                }
                ctx->frames[++ctx->fp] = fr;
                ctx->pc = lpc;
                k68_free(abuf);
                return;
            }
        } else {
            char res[RX_VAL_SZ]; res[0] = '\0';
            if (rx_call_bif(ctx, fn, argc, argv, present, res, sizeof(res)) ||
                rx_call_external_rexx(ctx, fn, argc, argv, res, sizeof(res))) {
                rx_set_var(ctx, "RESULT", res);
            } else {
                rx_raise_cond(ctx, RX_COND_SYNTAX, 15, fn);
            }
        }
        k68_free(abuf);
        if (!rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) ctx->pc++;
        return;
    }

    if (kw_match(stmt, "RETURN")) { rx_handle_return(ctx, stmt + 6, 0); return; }
    if (kw_match(stmt, "EXIT"))   { rx_handle_return(ctx, stmt + 4, 1); return; }

    /* Assignment: IDENT = EXPR */
    if (rx_is_alpha(stmt[0])) {
        const char *p = stmt;
        while (*p && rx_is_symch(*p)) p++;
        const char *ve = p;
        while (*p && (*p == ' ' || *p == '\t')) p++;
        if (p[0] == '=' && p[1] != '=') {
            char vn[48]; size_t vl = (size_t)(ve - stmt); if (vl > 47) vl = 47;
            k68_memcpy(vn, stmt, vl); vn[vl] = '\0';
            rx_eval_expr(ctx, p + 1, val, sizeof(val));
            if (rx_trace_active(ctx) && (ctx->trace_mode == 'R' || ctx->trace_mode == 'I')) {
                kcon_printf("       >>> \"%s\"\n", val);
            }
            if (!rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) {
                rx_set_var(ctx, vn, val);
                ctx->pc++;
            }
            return;
        }
    }

    /* Bare expression => evaluate and send to current ADDRESS host port */
    rx_eval_expr(ctx, stmt, val, sizeof(val));
    if (rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1)) return;
    if (val[0]) rx_exec_host_cmd(ctx, ctx->address, val);
    if (!rx_dispatch_pending_cond(ctx, cur_pc, cur_pc + 1) && ctx->pc == cur_pc) ctx->pc++;
}

int rx_call_user_func(rx_ctx_t *ctx, const char *name, int argc, char **argv, const uint8_t *present, char *out, size_t osz) {
    int lpc = find_label(ctx, name);
    if (lpc < 0 || ctx->fp + 1 >= RX_MAX_FRAMES) return 0;

    rx_frame_t *fr = (rx_frame_t *)k68_zalloc(sizeof(rx_frame_t));
    if (!fr) return 0;
    int saved_pc = ctx->pc, saved_fp = ctx->fp, saved_do = ctx->do_sp, saved_sel = ctx->sel_sp;
    int saved_stop = ctx->stopped;
    fr->ret_pc = saved_pc;
    fr->is_func = 1;
    fr->is_proc = 0;
    fr->parent_frame = saved_fp;
    fr->saved_do_sp = saved_do;
    fr->saved_sel_sp = saved_sel;
    fr->nargs = argc < RX_MAX_ARGS ? argc : RX_MAX_ARGS;
    for (int i = 0; i < fr->nargs; i++) {
        k68_strncpy(fr->arg_strs[i], argv[i], 127);
        fr->arg_present[i] = present ? present[i] : 1;
    }

    ctx->frames[++ctx->fp] = fr;
    ctx->pc = lpc;
    ctx->has_ret_val = 0;
    ctx->ret_val[0] = '\0';

    while (!ctx->stopped && ctx->fp > saved_fp && ctx->pc < ctx->nclauses) {
        rx_exec_unit(ctx);
    }

    if (out && osz) k68_strncpy(out, ctx->has_ret_val ? ctx->ret_val : "", osz);
    while (ctx->fp > saved_fp) {
        k68_free(ctx->frames[ctx->fp]);
        ctx->frames[ctx->fp--] = NULL;
    }
    ctx->pc = saved_pc;
    ctx->do_sp = saved_do;
    ctx->sel_sp = saved_sel;
    if (!saved_stop) ctx->stopped = 0;
    return 1;
}

int rx_exec_string_in_ctx(rx_ctx_t *parent, const char *code, char *out, size_t osz) {
    rx_ctx_t *sub = (rx_ctx_t *)k68_zalloc(sizeof(rx_ctx_t));
    if (!sub) return 20;
    for (int i = 0; i <= parent->fp; i++) sub->frames[i] = parent->frames[i];
    sub->fp = parent->fp;
    sub->digits = parent->digits;
    sub->fuzz = parent->fuzz;
    sub->form_eng = parent->form_eng;
    sub->opt_results = parent->opt_results;
    sub->opt_failat = parent->opt_failat;
    k68_strcpy(sub->opt_prompt, parent->opt_prompt);
    sub->opt_cache = parent->opt_cache;
    sub->pragma_win = parent->pragma_win;
    sub->trace_mode = parent->trace_mode;
    sub->trace_inhibit = parent->trace_inhibit;
    sub->trace_inter = parent->trace_inter;
    sub->elapsed_t0_ms = parent->elapsed_t0_ms;
    k68_strcpy(sub->address, parent->address);
    k68_strcpy(sub->prev_address, parent->prev_address);
    for (int i = 0; i < RX_COND_COUNT; i++) { sub->cond_pc[i] = -1; sub->cond_is_call[i] = 0; }
    sub->pending_cond = -1;
    rx_compile(sub, code, 0);
    rx_ctx_t *saved_ctx = g_rx_active_ctx;
    g_rx_active_ctx = sub;
    while (!sub->stopped && sub->pc < sub->nclauses) rx_exec_unit(sub);
    g_rx_active_ctx = saved_ctx;
    parent->digits = sub->digits;
    parent->fuzz = sub->fuzz;
    parent->form_eng = sub->form_eng;
    parent->opt_results = sub->opt_results;
    parent->opt_failat = sub->opt_failat;
    k68_strcpy(parent->opt_prompt, sub->opt_prompt);
    parent->opt_cache = sub->opt_cache;
    parent->pragma_win = sub->pragma_win;
    parent->trace_mode = sub->trace_mode;
    parent->trace_inhibit = sub->trace_inhibit;
    parent->trace_inter = sub->trace_inter;
    parent->elapsed_t0_ms = sub->elapsed_t0_ms;
    k68_strcpy(parent->address, sub->address);
    k68_strcpy(parent->prev_address, sub->prev_address);
    if (out && osz) k68_strncpy(out, sub->ret_val, osz);
    if (sub->stopped) {
        parent->stopped = 1;
        parent->stop_rc = sub->stop_rc;
        parent->has_ret_val = sub->has_ret_val;
        k68_strncpy(parent->ret_val, sub->ret_val, RX_VAL_SZ);
    }
    int rc = sub->stop_rc;
    k68_free(sub);
    return rc;
}

static int rx_run_script_ex(const char *script, int argc, char **argv, const char *argstr,
                            const char *file_path, char *result_out, size_t res_sz) {
    if (result_out && res_sz) result_out[0] = '\0';
    if (!script) return 10;

    rx_ctx_t *ctx = (rx_ctx_t *)k68_zalloc(sizeof(rx_ctx_t));
    rx_frame_t *root = (rx_frame_t *)k68_zalloc(sizeof(rx_frame_t));
    if (!ctx || !root) { if (ctx) k68_free(ctx); if (root) k68_free(root); return 20; }

    ctx->frames[0] = root;
    ctx->fp = 0;
    root->parent_frame = -1;
    root->is_proc = 1;
    if (argc > 0 && argv) {
        root->nargs = argc < RX_MAX_ARGS ? argc : RX_MAX_ARGS;
        for (int i = 0; i < root->nargs; i++) {
            k68_strncpy(root->arg_strs[i], argv[i] ? argv[i] : "", 127);
            root->arg_present[i] = 1;
        }
    } else if (argstr && argstr[0]) {
        k68_strncpy(root->arg_strs[0], argstr, 127);
        root->arg_present[0] = 1;
        root->nargs = 1;
    }
    ctx->digits = 9;
    ctx->fuzz = 0;
    ctx->form_eng = 0;
    ctx->opt_failat = 10;
    ctx->trace_mode = 'N';
    ctx->elapsed_t0_ms = (uint32_t)k68_uptime_ms();
    k68_strcpy(ctx->address, "COMMAND");
    k68_strcpy(ctx->prev_address, "COMMAND");
    for (int i = 0; i < RX_COND_COUNT; i++) { ctx->cond_pc[i] = -1; ctx->cond_is_call[i] = 0; }
    ctx->pending_cond = -1;
    if (file_path) k68_strncpy(ctx->file_path, file_path, sizeof(ctx->file_path) - 1);

    rx_compile(ctx, script, 1);
    rx_set_var(ctx, "RC", "0");

    rx_ctx_t *saved_ctx = g_rx_active_ctx;
    g_rx_active_ctx = ctx;
    while (!ctx->stopped && ctx->pc < ctx->nclauses) {
        rx_exec_unit(ctx);
    }
    g_rx_active_ctx = saved_ctx;

    int rc = ctx->stop_rc;
    if (result_out && res_sz && ctx->has_ret_val) {
        k68_strncpy(result_out, ctx->ret_val, res_sz);
    }
    for (int i = 0; i < RX_MAX_FRAMES; i++) {
        if (ctx->frames[i]) { k68_free(ctx->frames[i]); ctx->frames[i] = NULL; }
    }
    if (ctx->src_copy) k68_free(ctx->src_copy);
    k68_free(ctx);
    return rc;
}

static int rx_run_script(const char *script, const char *argstr, const char *file_path,
                         char *result_out, size_t res_sz) {
    return rx_run_script_ex(script, 0, NULL, argstr, file_path, result_out, res_sz);
}

int rx_call_external_rexx(rx_ctx_t *ctx, const char *name, int argc, char **argv, char *out, size_t osz) {
    (void)ctx;
    if (!name || !name[0] || g_ext_fn_depth >= 4) return 0;
    for (const char *p = name; *p; p++) {
        if (*p == '/' || *p == ':' || *p == '\\' || *p == '*') return 0;
    }
    char *buf = (char *)k68_malloc(16384);
    if (!buf) return 0;
    uint32_t sz = 0;
    char lower[64];
    size_t i = 0;
    while (name[i] && i + 1 < sizeof(lower)) {
        char c = name[i];
        lower[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
        i++;
    }
    lower[i] = '\0';

    char path[128];
    k68_snprintf(path, sizeof(path), "REXX:%s.rexx", lower);
    if (vfs_read_all(path, buf, 16383, &sz) != 0) {
        k68_snprintf(path, sizeof(path), "REXX:%s.rexx", name);
        if (vfs_read_all(path, buf, 16383, &sz) != 0) {
            k68_snprintf(path, sizeof(path), "%s.rexx", lower);
            if (vfs_read_all(path, buf, 16383, &sz) != 0) {
                k68_snprintf(path, sizeof(path), "REXX:%s.rx", lower);
                if (vfs_read_all(path, buf, 16383, &sz) != 0) {
                    k68_free(buf);
                    return 0;
                }
            }
        }
    }
    buf[sz] = '\0';
    g_ext_fn_depth++;
    (void)rx_run_script_ex(buf, argc, argv, NULL, path, out, osz);
    g_ext_fn_depth--;
    k68_free(buf);
    return 1;
}

int arexx_get_active_var(const char *name, char *out, size_t osz) {
    if (!g_rx_active_ctx || !name || !out || !osz) return 0;
    char tmp[RX_VAL_SZ];
    int saved_nv = g_rx_active_ctx->no_novalue_trap;
    g_rx_active_ctx->no_novalue_trap = 1;
    const char *v = rx_get_var(g_rx_active_ctx, name, tmp, sizeof(tmp));
    g_rx_active_ctx->no_novalue_trap = saved_nv;
    k68_strncpy(out, v ? v : "", osz);
    return 1;
}

int arexx_set_active_var(const char *name, const char *val) {
    if (!g_rx_active_ctx || !name || !name[0]) return 0;
    rx_set_var(g_rx_active_ctx, name, val ? val : "");
    return 1;
}

int arexx_drop_active_var(const char *name) {
    if (!g_rx_active_ctx || !name || !name[0]) return 0;
    rx_drop_var(g_rx_active_ctx, name);
    return 1;
}

int arexx_exec_string(const char *script, const char *argstr, char *result_out, size_t res_sz) {
    return rx_run_script(script, argstr, NULL, result_out, res_sz);
}

int arexx_exec_file(const char *path, const char *argstr, char *result_out, size_t res_sz) {
    char *buf = (char *)k68_malloc(16384);
    if (!buf) return 20;
    uint32_t sz = 0;
    char used[256]; k68_strncpy(used, path, 255);
    if (vfs_read_all(path, buf, 16383, &sz) != 0) {
        k68_snprintf(used, sizeof(used), "%s.rexx", path);
        if (vfs_read_all(used, buf, 16383, &sz) != 0) {
            k68_snprintf(used, sizeof(used), "REXX:%s.rexx", path);
            if (vfs_read_all(used, buf, 16383, &sz) != 0) {
                k68_snprintf(used, sizeof(used), "REXX:%s", path);
                if (vfs_read_all(used, buf, 16383, &sz) != 0) { k68_free(buf); return 10; }
            }
        }
    }
    buf[sz] = '\0';
    int rc = rx_run_script(buf, argstr, used, result_out, res_sz);
    k68_free(buf);
    return rc;
}
