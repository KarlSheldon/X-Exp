#include "amigabasic.h"
#include "gfx.h"
#include "math68060.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ab_be_put16(int16_t v, uint8_t b[2])
{
    uint16_t u = (uint16_t)v;
    b[0] = (uint8_t)((u >> 8) & 0xffU);
    b[1] = (uint8_t)(u & 0xffU);
}

int16_t ab_be_get16(const uint8_t b[2])
{
    return (int16_t)(((uint16_t)b[0] << 8) | (uint16_t)b[1]);
}

void ab_be_put32(int32_t v, uint8_t b[4])
{
    uint32_t u = (uint32_t)v;
    b[0] = (uint8_t)((u >> 24) & 0xffU);
    b[1] = (uint8_t)((u >> 16) & 0xffU);
    b[2] = (uint8_t)((u >> 8) & 0xffU);
    b[3] = (uint8_t)(u & 0xffU);
}

int32_t ab_be_get32(const uint8_t b[4])
{
    return (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
                     ((uint32_t)b[2] << 8)  | (uint32_t)b[3]);
}

void ab_be_putf32(float v, uint8_t b[4])
{
    uint32_t u;
    memcpy(&u, &v, 4);
    ab_be_put32((int32_t)u, b);
}

float ab_be_getf32(const uint8_t b[4])
{
    uint32_t u = (uint32_t)ab_be_get32(b);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

void ab_be_putf64(double v, uint8_t b[8])
{
    uint64_t u;
    int i;
    memcpy(&u, &v, 8);
    for (i = 0; i < 8; ++i) b[i] = (uint8_t)((u >> (56 - i * 8)) & 0xffULL);
}

double ab_be_getf64(const uint8_t b[8])
{
    uint64_t u = 0;
    double d;
    int i;
    for (i = 0; i < 8; ++i) u = (u << 8) | (uint64_t)b[i];
    memcpy(&d, &u, 8);
    return d;
}

void ab_format_number(double val, AbType type, char *buf, size_t cap)
{
    if (!buf || cap == 0) return;
    if (type == AB_TYPE_INT) snprintf(buf, cap, "%d", (int)(int16_t)val);
    else if (type == AB_TYPE_LNG) snprintf(buf, cap, "%ld", (long)(int32_t)val);
    else if (val == 0.0) snprintf(buf, cap, "0");
    else if (type == AB_TYPE_SNG) snprintf(buf, cap, "%.7g", (double)(float)val);
    else snprintf(buf, cap, "%.15g", val);
}

int ab_translate_english(AbState *st, const char *text, char *out, size_t cap)
{
    static const struct { const char *src; const char *ph; } rules[] = {
        {"HELLO", "HEHLOW"}, {"AMIGA", "AXMIY4GAX"}, {"BASIC", "BEY4SIXK"},
        {"WORLD", "WER4LD"}, {"READY", "REH4DIY"}, {"HISOFT", "HAY4SAAFT"},
        {"MICROSOFT", "MAY4KROXSAAFT"}, {"ERROR", "EH4RER"}, {"SYSTEM", "SIH4STAXM"},
        {"GRAPHICS", "GRAE4FIXKS"}, {"SOUND", "SAW4ND"}, {"SPEECH", "SPIY4CH"},
        {"THE", "DHAX"}, {"IS", "IHZ"}, {"AND", "AEND"}, {NULL, NULL}
    };
    const char *p = text ? text : "";
    size_t op = 0;
    (void)st;
    if (text && *text && out && cap > 1 && ab_sys_translate(text, out, cap) == 0 && out[0] != '\0') {
        return 0;
    }
    while (*p && op + 16 < cap) {
        if (isspace((unsigned char)*p)) { out[op++] = ' '; while (isspace((unsigned char)*p)) p++; continue; }
        if (strchr(".,?!-()", *p)) { out[op++] = *p++; continue; }
        if (isalpha((unsigned char)*p)) {
            char w[64];
            size_t wl = 0;
            int found = 0, r;
            while (isalpha((unsigned char)*p) && wl + 1 < sizeof(w)) w[wl++] = (char)toupper((unsigned char)*p++);
            w[wl] = '\0';
            for (r = 0; rules[r].src; ++r) {
                if (strcmp(w, rules[r].src) == 0) {
                    size_t pl = strlen(rules[r].ph);
                    if (op + pl < cap) { memcpy(out + op, rules[r].ph, pl); op += pl; }
                    found = 1;
                    break;
                }
            }
            if (!found) {
                size_t k;
                for (k = 0; k < wl && op + 2 < cap; ++k) {
                    char c = w[k];
                    if (c == 'A') { out[op++]='A'; out[op++]='E'; }
                    else if (c == 'E') { out[op++]='E'; out[op++]='H'; }
                    else if (c == 'I') { out[op++]='I'; out[op++]='H'; }
                    else if (c == 'O') { out[op++]='A'; out[op++]='A'; }
                    else if (c == 'U') { out[op++]='A'; out[op++]='H'; }
                    else out[op++] = c;
                }
            }
            continue;
        }
        out[op++] = *p++;
    }
    out[op] = '\0';
    return 0;
}

void ab_format_using(const char *fmt, const AbValue *v, char *out, size_t cap, size_t *consumed)
{
    const char *p = fmt;
    size_t op = 0;
    out[0] = '\0';
    while (*p && op + 1 < cap) {
        if (*p == '_' && p[1]) { p++; out[op++] = *p++; continue; }
        if (v->type == AB_TYPE_STR) {
            if (*p == '!') { out[op++] = v->v.s.len ? v->v.s.data[0] : ' '; p++; break; }
            if (*p == '&') {
                size_t cp = v->v.s.len < (cap - op - 1) ? v->v.s.len : (cap - op - 1);
                memcpy(out + op, v->v.s.data, cp); op += cp; p++; break;
            }
            if (*p == '\\') {
                size_t fw = 1, k;
                p++;
                while (*p && *p != '\\') { fw++; p++; }
                if (*p == '\\') { fw++; p++; }
                for (k = 0; k < fw && op + 1 < cap; ++k) out[op++] = k < v->v.s.len ? v->v.s.data[k] : ' ';
                break;
            }
        } else {
            int lp = 0, lm = 0, tp = 0, tm = 0, fs = 0, fd = 0, hc = 0, id = 0, fr = 0, hd = 0, sci = 0;
            const char *start = p;
            if (*p == '+') { lp = 1; p++; }
            else if (*p == '-') { lm = 1; p++; }
            if (p[0] == '*' && p[1] == '*') { fs = 1; id += 2; p += 2; if (*p == '$') { fd = 1; id++; p++; } }
            else if (p[0] == '$' && p[1] == '$') { fd = 1; id += 2; p += 2; }
            if (*p == '#' || *p == '.' || id > 0) {
                while (*p == '#' || *p == ',') { if (*p == '#') id++; else hc = 1; p++; }
                if (*p == '.') { hd = 1; p++; while (*p == '#') { fr++; p++; } }
                if (p[0] == '^' && p[1] == '^' && p[2] == '^' && p[3] == '^') { sci = 1; p += 4; }
                if (*p == '+') { tp = 1; p++; } else if (*p == '-') { tm = 1; p++; }
                if (id + fr > 0) {
                    double dv = (v->type == AB_TYPE_INT) ? (double)v->v.i :
                                (v->type == AB_TYPE_LNG) ? (double)v->v.l :
                                (v->type == AB_TYPE_SNG) ? (double)v->v.f : v->v.d;
                    int neg = dv < 0.0;
                    double mag = ab_fabs(dv);
                    char num[128], raw[128], ip[64], fp[64];
                    if (sci) {
                        snprintf(num, sizeof(num), "%.*E", fr, mag);
                    } else {
                        char *dot;
                        snprintf(raw, sizeof(raw), "%.*f", fr, mag);
                        dot = strchr(raw, '.');
                        if (dot) { *dot = '\0'; snprintf(fp, sizeof(fp), "%.63s", dot + 1); }
                        else fp[0] = '\0';
                        if (hc) {
                            size_t il = strlen(raw), k, cp = 0;
                            for (k = 0; k < il && cp + 2 < sizeof(ip); ++k) {
                                if (k > 0 && (il - k) % 3 == 0) ip[cp++] = ',';
                                ip[cp++] = raw[k];
                            }
                            ip[cp] = '\0';
                        } else snprintf(ip, sizeof(ip), "%.63s", raw);
                        if (hd) snprintf(num, sizeof(num), "%.63s.%.63s", ip, fp);
                        else snprintf(num, sizeof(num), "%.63s", ip);
                    }
                    {
                        int cur_i = (int)(hd ? (strchr(num, '.') - num) : (ptrdiff_t)strlen(num));
                        int pad = id - cur_i - (fd ? 1 : 0) - ((!tm && !tp && (lm || neg) && !lp) ? 1 : 0);
                        int k;
                        if (lp && op + 1 < cap) out[op++] = neg ? '-' : '+';
                        for (k = 0; k < pad && op + 1 < cap; ++k) out[op++] = fs ? '*' : ' ';
                        if (fd && op + 1 < cap) out[op++] = '$';
                        if (!lp && !tm && !tp && neg && op + 1 < cap) out[op++] = '-';
                        { size_t nl = strlen(num), cp = nl < (cap - op - 1) ? nl : (cap - op - 1); memcpy(out + op, num, cp); op += cp; }
                        if (tm && op + 1 < cap) out[op++] = neg ? '-' : ' ';
                        else if (tp && op + 1 < cap) out[op++] = neg ? '-' : '+';
                    }
                    break;
                }
            }
            p = start;
        }
        out[op++] = *p++;
    }
    out[op] = '\0';
    if (consumed) *consumed = (size_t)(p - fmt);
}

static int parse_args(AbState *st, const char **pp, AbValue *args, int max_a, int *out_n)
{
    const char *p = ab_skip_ws(*pp);
    int n = 0;
    *out_n = 0;
    if (*p != '(') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
    p++;
    p = ab_skip_ws(p);
    if (*p == ')') { *pp = p + 1; return 0; }
    for (;;) {
        if (n >= max_a) { ab_raise_error(st, AB_ERR_ARG_COUNT); goto fail; }
        if (ab_eval_expr(st, &p, &args[n]) < 0) goto fail;
        n++;
        p = ab_skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == ')') { p++; break; }
        ab_raise_error(st, AB_ERR_SYNTAX);
        goto fail;
    }
    *pp = p;
    *out_n = n;
    return 0;
fail:
    while (n > 0) ab_val_free(&args[--n]);
    return -1;
}

static void free_args(AbValue *a, int n) { while (n > 0) ab_val_free(&a[--n]); }

static int eval_imp(AbState *st, const char **pp, AbValue *out);

static int eval_builtin(AbState *st, const char *name, const char **pp, AbValue *out)
{
    AbValue a[6];
    int n = 0;
    const char *p = ab_skip_ws(*pp);

    /* Zero-arg built-ins */
    if (strcmp(name, "ERR") == 0)   { *out = ab_val_int((int16_t)st->last_err); return 0; }
    if (strcmp(name, "ERL") == 0)   { *out = ab_val_lng((int32_t)st->last_erl); return 0; }
    if (strcmp(name, "TIMER") == 0) { *out = ab_val_dbl(ab_sys_timer()); return 0; }
    if (strcmp(name, "COMMAND$") == 0) { *out = ab_val_str(st->command_str, (uint16_t)strlen(st->command_str)); return 0; }
    if (strcmp(name, "DATE$") == 0) { char b[32]; ab_sys_date_str(b, sizeof(b)); *out = ab_val_str(b, (uint16_t)strlen(b)); return 0; }
    if (strcmp(name, "TIME$") == 0) { char b[32]; ab_sys_time_str(b, sizeof(b)); *out = ab_val_str(b, (uint16_t)strlen(b)); return 0; }
    if (strcmp(name, "INKEY$") == 0) {
        int k = st->getkey_fn ? st->getkey_fn(st->io_ctx, 0) : 0;
        if (k <= 0 && st->gfx && st->gfx->open && !st->gfx->is_ide) {
            GfxEvent ev;
            if (gfx_plat_poll_event(st->gfx, &ev) && ev.type == GFX_EVT_KEY) k = ev.key;
        }
        if (k > 0 && k < 256) { char c = (char)k; *out = ab_val_str(&c, 1); }
        else *out = ab_val_str("", 0);
        return 0;
    }
    if (strcmp(name, "CSRLIN") == 0) {
        *out = ab_val_int((int16_t)((st->gfx && st->gfx->open && !st->gfx->is_ide) ? st->gfx->text_row + 1 : st->row + 1));
        return 0;
    }
    if (strcmp(name, "POS") == 0) {
        if (*p == '(') { if (parse_args(st, pp, a, 1, &n) < 0) return -1; free_args(a, n); }
        *out = ab_val_int((int16_t)((st->gfx && st->gfx->open && !st->gfx->is_ide) ? st->gfx->text_col + 1 : st->col + 1));
        return 0;
    }
    if (strcmp(name, "FRE") == 0) {
        if (*p == '(') { if (parse_args(st, pp, a, 1, &n) < 0) return -1; free_args(a, n); }
        *out = ab_val_lng((int32_t)ab_sys_free_mem());
        return 0;
    }
    if (strcmp(name, "RND") == 0) {
        double arg = 1.0;
        if (*p == '(') { if (parse_args(st, pp, a, 1, &n) < 0) return -1; if (n) arg = ab_val_to_double(st, &a[0]); free_args(a, n); }
        if (arg < 0.0) st->rng_state = (uint32_t)(-arg * 65537.0) ^ 0x9e3779b9U;
        if (arg != 0.0) st->rng_state = st->rng_state * 1664525U + 1013904223U;
        *out = ab_val_dbl((double)(st->rng_state >> 8) / 16777216.0);
        return 0;
    }

    /* VARPTR / SADD / LBOUND / UBOUND */
    if (strcmp(name, "VARPTR") == 0 || strcmp(name, "SADD") == 0) {
        int is_sadd = (strcmp(name, "SADD") == 0);
        char vn[64]; AbType vt; const char *q = ab_skip_ws(*pp);
        AbVar *v; void *eptr;
        if (*q != '(') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        q++;
        if (!ab_parse_ident(q, vn, sizeof(vn), &vt, &q)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        v = ab_var_get_or_create(st, vn, vt);
        eptr = &v->scalar;
        q = ab_skip_ws(q);
        if (*q != ')') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        *pp = q + 1;
        if (is_sadd && v->type == AB_TYPE_STR) *out = ab_val_lng((int32_t)ab_sys_register_ptr(v->scalar.s.data));
        else *out = ab_val_lng((int32_t)ab_sys_register_ptr(eptr));
        return 0;
    }
    if (strcmp(name, "LBOUND") == 0 || strcmp(name, "UBOUND") == 0) {
        int is_ub = (name[0] == 'U');
        char vn[64]; AbType vt; int32_t dim = 1;
        const char *q = ab_skip_ws(*pp);
        AbVar *v;
        if (*q != '(') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        q++;
        if (!ab_parse_ident(q, vn, sizeof(vn), &vt, &q)) { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        q = ab_skip_ws(q);
        if (*q == ',') { q++; if (ab_eval_lng(st, &q, &dim) < 0) return -1; }
        q = ab_skip_ws(q);
        if (*q != ')') { ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        *pp = q + 1;
        v = ab_var_find_scoped(st, vn, 1);
        if (!v || dim < 1 || dim > v->num_dims) { ab_raise_error(st, AB_ERR_SUBSCRIPT); return -1; }
        *out = ab_val_lng(is_ub ? v->ubounds[dim - 1] : v->lbounds[dim - 1]);
        return 0;
    }

    /* Math (68060-safe) */
    if (strcmp(name, "ABS") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_dbl(ab_fabs(ab_val_to_double(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "SQR") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } double x = ab_val_to_double(st, &a[0]); free_args(a, n); if (x < 0.0) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } *out = ab_val_dbl(ab_sqrt(x)); return 0; }
    if (strcmp(name, "SIN") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_dbl(ab_sin(ab_val_to_double(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "COS") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_dbl(ab_cos(ab_val_to_double(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "TAN") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_dbl(ab_tan(ab_val_to_double(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "ATN") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_dbl(ab_atan(ab_val_to_double(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "EXP") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_dbl(ab_exp(ab_val_to_double(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "LOG") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } double x = ab_val_to_double(st, &a[0]); free_args(a, n); if (x <= 0.0) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } *out = ab_val_dbl(ab_log(x)); return 0; }
    if (strcmp(name, "LOG10") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } double x = ab_val_to_double(st, &a[0]); free_args(a, n); if (x <= 0.0) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } *out = ab_val_dbl(ab_log10(x)); return 0; }
    if (strcmp(name, "INT") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_dbl(ab_floor(ab_val_to_double(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "FIX") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } double x = ab_val_to_double(st, &a[0]); *out = ab_val_dbl(x < 0.0 ? ab_ceil(x) : ab_floor(x)); free_args(a, n); return 0; }
    if (strcmp(name, "CINT") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_int(ab_val_to_int(st, &a[0])); free_args(a, n); return st->err_trapped ? -1 : 0; }
    if (strcmp(name, "CLNG") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_lng(ab_val_to_lng(st, &a[0])); free_args(a, n); return st->err_trapped ? -1 : 0; }
    if (strcmp(name, "CSNG") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_sng(ab_val_to_sng(st, &a[0])); free_args(a, n); return st->err_trapped ? -1 : 0; }
    if (strcmp(name, "CDBL") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_dbl(ab_val_to_double(st, &a[0])); free_args(a, n); return st->err_trapped ? -1 : 0; }
    if (strcmp(name, "SGN") == 0)  { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } double x = ab_val_to_double(st, &a[0]); *out = ab_val_int(x > 0.0 ? 1 : (x < 0.0 ? -1 : 0)); free_args(a, n); return 0; }

    /* Strings */
    if (strcmp(name, "ASC") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR || a[0].v.s.len == 0) { free_args(a, n); if (!st->err_trapped) ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } *out = ab_val_int((uint8_t)a[0].v.s.data[0]); free_args(a, n); return 0; }
    if (strcmp(name, "CHR$") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } char c = (char)(ab_val_to_lng(st, &a[0]) & 0xff); free_args(a, n); *out = ab_val_str(&c, 1); return 0; }
    if (strcmp(name, "LEN") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR) { free_args(a, n); if (!st->err_trapped) ab_raise_error(st, AB_ERR_TYPE_MISMATCH); return -1; } *out = ab_val_lng(a[0].v.s.len); free_args(a, n); return 0; }
    if (strcmp(name, "LEFT$") == 0) { if (parse_args(st, pp, a, 2, &n) < 0 || n != 2 || a[0].type != AB_TYPE_STR) { free_args(a, n); return -1; } int32_t k = ab_val_to_lng(st, &a[1]); if (k < 0) k = 0; if (k > a[0].v.s.len) k = a[0].v.s.len; *out = ab_val_str(a[0].v.s.data, (uint16_t)k); free_args(a, n); return 0; }
    if (strcmp(name, "RIGHT$") == 0) { if (parse_args(st, pp, a, 2, &n) < 0 || n != 2 || a[0].type != AB_TYPE_STR) { free_args(a, n); return -1; } int32_t k = ab_val_to_lng(st, &a[1]); if (k < 0) k = 0; if (k > a[0].v.s.len) k = a[0].v.s.len; *out = ab_val_str(a[0].v.s.data + (a[0].v.s.len - k), (uint16_t)k); free_args(a, n); return 0; }
    if (strcmp(name, "MID$") == 0) {
        if (parse_args(st, pp, a, 3, &n) < 0 || n < 2 || a[0].type != AB_TYPE_STR) { free_args(a, n); return -1; }
        int32_t pos = ab_val_to_lng(st, &a[1]);
        int32_t cnt = (n == 3) ? ab_val_to_lng(st, &a[2]) : (int32_t)a[0].v.s.len;
        if (pos < 1 || cnt <= 0 || pos > a[0].v.s.len) *out = ab_val_str("", 0);
        else { int32_t av = a[0].v.s.len - (pos - 1); if (cnt > av) cnt = av; *out = ab_val_str(a[0].v.s.data + pos - 1, (uint16_t)cnt); }
        free_args(a, n); return 0;
    }
    if (strcmp(name, "UCASE$") == 0 || strcmp(name, "LCASE$") == 0) {
        int up = (name[0] == 'U'); uint16_t i;
        if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR) { free_args(a, n); return -1; }
        *out = ab_val_str(a[0].v.s.data, a[0].v.s.len);
        for (i = 0; i < out->v.s.len; ++i)
            out->v.s.data[i] = (char)(up ? toupper((unsigned char)out->v.s.data[i]) : tolower((unsigned char)out->v.s.data[i]));
        free_args(a, n); return 0;
    }
    if (strcmp(name, "LTRIM$") == 0 || strcmp(name, "RTRIM$") == 0) {
        if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR) { free_args(a, n); return -1; }
        const char *s = a[0].v.s.data; size_t l = a[0].v.s.len;
        if (name[0] == 'L') { while (l > 0 && *s == ' ') { s++; l--; } }
        else { while (l > 0 && s[l - 1] == ' ') l--; }
        *out = ab_val_str(s, (uint16_t)l); free_args(a, n); return 0;
    }
    if (strcmp(name, "INSTR") == 0) {
        if (parse_args(st, pp, a, 3, &n) < 0 || n < 2) { free_args(a, n); return -1; }
        int32_t start = 1, found = 0; AbValue *h = &a[0], *nd = &a[1];
        if (n == 3) { start = ab_val_to_lng(st, &a[0]); h = &a[1]; nd = &a[2]; }
        if (h->type == AB_TYPE_STR && nd->type == AB_TYPE_STR && start >= 1) {
            if (nd->v.s.len == 0) found = start;
            else if (start <= h->v.s.len && nd->v.s.len <= h->v.s.len) {
                int32_t i;
                for (i = start - 1; i <= h->v.s.len - nd->v.s.len; ++i)
                    if (memcmp(h->v.s.data + i, nd->v.s.data, nd->v.s.len) == 0) { found = i + 1; break; }
            }
        }
        free_args(a, n); *out = ab_val_lng(found); return 0;
    }
    if (strcmp(name, "HEX$") == 0) { char b[32]; if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } snprintf(b, sizeof(b), "%lX", (unsigned long)(uint32_t)ab_val_to_lng(st, &a[0])); free_args(a, n); *out = ab_val_str(b, (uint16_t)strlen(b)); return 0; }
    if (strcmp(name, "OCT$") == 0) { char b[32]; if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } snprintf(b, sizeof(b), "%lo", (unsigned long)(uint32_t)ab_val_to_lng(st, &a[0])); free_args(a, n); *out = ab_val_str(b, (uint16_t)strlen(b)); return 0; }
    if (strcmp(name, "SPACE$") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } int32_t k = ab_val_to_lng(st, &a[0]); free_args(a, n); if (k < 0 || k > AB_MAX_STR_LEN) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } char *b = (char *)malloc((size_t)k + 1); memset(b, ' ', (size_t)k); b[k] = 0; *out = ab_val_str(b, (uint16_t)k); free(b); return 0; }
    if (strcmp(name, "STRING$") == 0) { if (parse_args(st, pp, a, 2, &n) < 0 || n != 2) { free_args(a, n); return -1; } int32_t k = ab_val_to_lng(st, &a[0]); char c = (a[1].type == AB_TYPE_STR && a[1].v.s.len) ? a[1].v.s.data[0] : (char)ab_val_to_lng(st, &a[1]); free_args(a, n); if (k < 0 || k > AB_MAX_STR_LEN) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } char *b = (char *)malloc((size_t)k + 1); memset(b, (uint8_t)c, (size_t)k); b[k] = 0; *out = ab_val_str(b, (uint16_t)k); free(b); return 0; }
    if (strcmp(name, "STR$") == 0) { char b[66], r[64]; if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } double dv = ab_val_to_double(st, &a[0]); ab_format_number(dv, a[0].type, r, sizeof(r)); if (dv >= 0.0) snprintf(b, sizeof(b), " %s", r); else snprintf(b, sizeof(b), "%s", r); free_args(a, n); *out = ab_val_str(b, (uint16_t)strlen(b)); return 0; }
    if (strcmp(name, "VAL") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR) { free_args(a, n); return -1; } const char *s = ab_skip_ws(a[0].v.s.data); double dv = (s[0] == '&' && (s[1]=='H'||s[1]=='h')) ? (double)(int32_t)strtoul(s+2,NULL,16) : strtod(s, NULL); free_args(a, n); *out = ab_val_dbl(dv); return 0; }
    if (strcmp(name, "TRANSLATE$") == 0) { char ph[512]; if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR) { free_args(a, n); return -1; } ab_translate_english(st, a[0].v.s.data, ph, sizeof(ph)); free_args(a, n); *out = ab_val_str(ph, (uint16_t)strlen(ph)); return 0; }
    if (strcmp(name, "INPUT$") == 0) {
        if (parse_args(st, pp, a, 2, &n) < 0 || n < 1) { free_args(a, n); return -1; }
        int32_t cnt = ab_val_to_lng(st, &a[0]);
        if (cnt < 0 || cnt > 4096) { free_args(a, n); ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; }
        char *buf = (char *)malloc((size_t)cnt + 1);
        if (n == 2) {
            int fnum = (int)ab_val_to_lng(st, &a[1]);
            int got = ab_file_read_chars(st, fnum, cnt, buf);
            if (got < 0) { free(buf); free_args(a, n); return -1; }
            *out = ab_val_str(buf, (uint16_t)got);
        } else {
            int k;
            for (k = 0; k < cnt; ++k) buf[k] = (char)(st->getkey_fn ? st->getkey_fn(st->io_ctx, 1) : fgetc(stdin));
            *out = ab_val_str(buf, (uint16_t)cnt);
        }
        free(buf); free_args(a, n); return 0;
    }

    /* Binary conversions (big-endian Microsoft AmigaBASIC sizes: CVI=2, CVL=4, CVS=4, CVD=8) */
    if (strcmp(name, "MKI$") == 0) { uint8_t b[2]; if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } ab_be_put16(ab_val_to_int(st, &a[0]), b); free_args(a, n); *out = ab_val_str((char*)b, 2); return 0; }
    if (strcmp(name, "MKL$") == 0) { uint8_t b[4]; if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } ab_be_put32(ab_val_to_lng(st, &a[0]), b); free_args(a, n); *out = ab_val_str((char*)b, 4); return 0; }
    if (strcmp(name, "MKS$") == 0) { uint8_t b[4]; if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } ab_be_putf32(ab_val_to_sng(st, &a[0]), b); free_args(a, n); *out = ab_val_str((char*)b, 4); return 0; }
    if (strcmp(name, "MKD$") == 0) { uint8_t b[8]; if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } ab_be_putf64(ab_val_to_double(st, &a[0]), b); free_args(a, n); *out = ab_val_str((char*)b, 8); return 0; }
    if (strcmp(name, "CVI") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR || a[0].v.s.len < 2) { free_args(a, n); ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } *out = ab_val_int(ab_be_get16((uint8_t*)a[0].v.s.data)); free_args(a, n); return 0; }
    if (strcmp(name, "CVL") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR || a[0].v.s.len < 4) { free_args(a, n); ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } *out = ab_val_lng(ab_be_get32((uint8_t*)a[0].v.s.data)); free_args(a, n); return 0; }
    if (strcmp(name, "CVS") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR || a[0].v.s.len < 4) { free_args(a, n); ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } *out = ab_val_sng(ab_be_getf32((uint8_t*)a[0].v.s.data)); free_args(a, n); return 0; }
    if (strcmp(name, "CVD") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1 || a[0].type != AB_TYPE_STR || a[0].v.s.len < 8) { free_args(a, n); ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; } *out = ab_val_dbl(ab_be_getf64((uint8_t*)a[0].v.s.data)); free_args(a, n); return 0; }

    /* Files */
    if (strcmp(name, "EOF") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_int((int16_t)ab_file_eof(st, (int)ab_val_to_lng(st, &a[0]))); free_args(a, n); return st->err_trapped ? -1 : 0; }
    if (strcmp(name, "LOC") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_lng(ab_file_loc(st, (int)ab_val_to_lng(st, &a[0]))); free_args(a, n); return st->err_trapped ? -1 : 0; }
    if (strcmp(name, "LOF") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_lng(ab_file_lof(st, (int)ab_val_to_lng(st, &a[0]))); free_args(a, n); return st->err_trapped ? -1 : 0; }

    /* Memory */
    if (strcmp(name, "PEEK") == 0)  { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_int(ab_sys_peek8((uintptr_t)(uint32_t)ab_val_to_lng(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "PEEKW") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_lng(ab_sys_peek16((uintptr_t)(uint32_t)ab_val_to_lng(st, &a[0]))); free_args(a, n); return 0; }
    if (strcmp(name, "PEEKL") == 0) { if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; } *out = ab_val_lng((int32_t)ab_sys_peek32((uintptr_t)(uint32_t)ab_val_to_lng(st, &a[0]))); free_args(a, n); return 0; }

    /* Graphics / Events / Objects */
    if (strcmp(name, "POINT") == 0) {
        if (parse_args(st, pp, a, 2, &n) < 0 || n < 1) { free_args(a, n); return -1; }
        if (!st->gfx || !st->gfx->open) { if (ab_ensure_gfx(st, 0) < 0) { free_args(a, n); return -1; } }
        if (n == 2) *out = ab_val_int((int16_t)gfx_point(st->gfx, ab_val_to_lng(st, &a[0]), ab_val_to_lng(st, &a[1])));
        else { int32_t m = ab_val_to_lng(st, &a[0]); *out = ab_val_int((int16_t)(m == 0 ? st->gfx->cur_x : (m == 1 ? st->gfx->cur_y : st->gfx->fg_pen))); }
        free_args(a, n); return 0;
    }
    if (strcmp(name, "MOUSE") == 0) {
        if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; }
        int32_t m = ab_val_to_lng(st, &a[0]);
        int res = 0;
        if (st->gfx) {
            if (m == 0) res = st->gfx->mouse_btn ? -1 : 0;
            else if (m == 1) res = st->gfx->mouse_x;
            else if (m == 2) res = st->gfx->mouse_y;
            else if (m == 3) res = st->gfx->mouse_down_x;
            else if (m == 4) res = st->gfx->mouse_down_y;
        }
        *out = ab_val_int((int16_t)res); free_args(a, n); return 0;
    }
    if (strcmp(name, "MENU") == 0) {
        if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; }
        int32_t m = ab_val_to_lng(st, &a[0]);
        *out = ab_val_int((int16_t)(m == 0 ? st->last_menu_id : st->last_menu_item));
        free_args(a, n); return 0;
    }
    if (strcmp(name, "WINDOW") == 0) {
        if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; }
        int32_t m = ab_val_to_lng(st, &a[0]);
        int res = 0;
        if (st->gfx) {
            if (m == 0 || m == 1) res = st->gfx->active_win > 0 ? st->gfx->active_win : 1;
            else if (m == 2) res = st->gfx->width;
            else if (m == 3) res = st->gfx->height;
        }
        *out = ab_val_int((int16_t)res); free_args(a, n); return 0;
    }
    if (strcmp(name, "STICK") == 0 || strcmp(name, "STRIG") == 0) {
        if (parse_args(st, pp, a, 1, &n) < 0) { free_args(a, n); return -1; }
        free_args(a, n); *out = ab_val_int(0); return 0;
    }
    if (strncmp(name, "OBJECT.", 7) == 0) {
        if (parse_args(st, pp, a, 1, &n) < 0 || n != 1) { free_args(a, n); return -1; }
        int id = (int)ab_val_to_lng(st, &a[0]);
        free_args(a, n);
        if (!st->gfx || id < 1 || id >= GFX_MAX_OBJECTS) { *out = ab_val_int(0); return 0; }
        if (strcmp(name, "OBJECT.X") == 0) *out = ab_val_dbl(st->gfx->objects[id].x);
        else if (strcmp(name, "OBJECT.Y") == 0) *out = ab_val_dbl(st->gfx->objects[id].y);
        else if (strcmp(name, "OBJECT.VX") == 0) *out = ab_val_dbl(st->gfx->objects[id].vx);
        else if (strcmp(name, "OBJECT.VY") == 0) *out = ab_val_dbl(st->gfx->objects[id].vy);
        else if (strcmp(name, "OBJECT.HIT") == 0) *out = ab_val_int((int16_t)gfx_object_hit(st->gfx, id));
        else *out = ab_val_int(0);
        return 0;
    }

    return 1; /* not builtin */
}

static int eval_primary(AbState *st, const char **pp, AbValue *out)
{
    const char *p = ab_skip_ws(*pp);
    AbValue v;
    if (++st->eval_depth > 64) { st->eval_depth--; ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }

    if (*p == '(') {
        p++;
        if (eval_imp(st, &p, out) < 0) { st->eval_depth--; return -1; }
        p = ab_skip_ws(p);
        if (*p != ')') { ab_val_free(out); st->eval_depth--; ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        *pp = p + 1; st->eval_depth--; return 0;
    }
    if (*p == '"') {
        char *buf = NULL; uint16_t len = 0;
        if (!ab_parse_string_lit(p, &buf, &len, &p)) { st->eval_depth--; ab_raise_error(st, AB_ERR_SYNTAX); return -1; }
        out->type = AB_TYPE_STR; out->v.s.data = buf; out->v.s.len = len;
        *pp = p; st->eval_depth--; return 0;
    }
    if (ab_parse_number(p, &v, &p)) { *out = v; *pp = p; st->eval_depth--; return 0; }

    if (isalpha((unsigned char)*p)) {
        char name[64]; AbType vt = AB_TYPE_NONE; const char *after = NULL;
        int rc;
        if (!ab_parse_ident(p, name, sizeof(name), &vt, &after)) { st->eval_depth--; ab_raise_error(st, AB_ERR_SYNTAX); return -1; }

        /* User-defined HiSoft/AmigaBASIC FUNCTION */
        {
            AbSubDef *fn = ab_sub_find(st, name);
            if (fn && fn->is_func) {
                /* Check if inside same function referencing return variable without '(' */
                if (st->call_sp > 0 && st->call_stack[st->call_sp - 1].sub == fn &&
                    *ab_skip_ws(after) != '(') {
                    *out = st->call_stack[st->call_sp - 1].func_ret;
                    if (out->type == AB_TYPE_STR) *out = ab_val_str(out->v.s.data ? out->v.s.data : "", out->v.s.len);
                    *pp = after; st->eval_depth--; return 0;
                }
                *pp = after;
                rc = ab_invoke_function(st, fn, pp, out);
                st->eval_depth--;
                return rc;
            }
        }

        /* User DEF FN */
        if (name[0] == 'F' && name[1] == 'N' && name[2] != '\0') {
            AbUserFn *ufn = ab_fn_find(st, name);
            if (ufn) {
                AbValue av[AB_MAX_PARAMS], sv[AB_MAX_PARAMS];
                int exists[AB_MAX_PARAMS], na = 0, i;
                AbVar *pv[AB_MAX_PARAMS];
                const char *ep;
                *pp = after;
                if (ufn->num_args > 0) {
                    if (parse_args(st, pp, av, AB_MAX_PARAMS, &na) < 0 || na != ufn->num_args) {
                        free_args(av, na); st->eval_depth--; if (!st->err_trapped) ab_raise_error(st, AB_ERR_ARG_COUNT); return -1;
                    }
                }
                for (i = 0; i < ufn->num_args; ++i) {
                    AbVar *lv = ab_var_find_scoped(st, ufn->args[i], 0);
                    exists[i] = (lv != NULL);
                    if (lv) sv[i] = ab_read_elem(lv, &lv->scalar);
                    else { lv = ab_var_create_local(st, ufn->args[i], ufn->arg_types[i]); sv[i] = ab_val_int(0); }
                    pv[i] = lv;
                    ab_assign_value(st, lv, &lv->scalar, &av[i]);
                    ab_val_free(&av[i]);
                }
                ep = ufn->expr;
                rc = ab_eval_expr(st, &ep, out);
                for (i = 0; i < ufn->num_args; ++i) {
                    if (exists[i]) { ab_assign_value(st, pv[i], &pv[i]->scalar, &sv[i]); ab_val_free(&sv[i]); }
                }
                st->eval_depth--;
                return rc;
            }
        }

        rc = eval_builtin(st, name, &after, out);
        if (rc == 0) { *pp = after; st->eval_depth--; return 0; }
        if (rc < 0) { st->eval_depth--; return -1; }

        /* Variable or array element */
        p = ab_skip_ws(after);
        if (*p == '(') {
            int32_t idxs[AB_MAX_DIMS]; int nd = 0;
            AbVar *arr; void *eptr;
            p++;
            for (;;) {
                if (nd >= AB_MAX_DIMS) { st->eval_depth--; ab_raise_error(st, AB_ERR_SUBSCRIPT); return -1; }
                if (ab_eval_lng(st, &p, &idxs[nd]) < 0) { st->eval_depth--; return -1; }
                nd++;
                p = ab_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == ')') { p++; break; }
                st->eval_depth--; ab_raise_error(st, AB_ERR_SYNTAX); return -1;
            }
            arr = ab_var_find_scoped(st, name, 1);
            if (!arr) {
                int32_t lb[AB_MAX_DIMS], ub[AB_MAX_DIMS]; int d;
                for (d = 0; d < nd; ++d) { lb[d] = st->option_base; ub[d] = 10; }
                if (ab_var_dim(st, name, vt, nd, lb, ub, 0) < 0) { st->eval_depth--; return -1; }
                arr = ab_var_find_scoped(st, name, 1);
            }
            eptr = ab_var_elem_ptr(st, arr, nd, idxs);
            if (!eptr) { st->eval_depth--; return -1; }
            *out = ab_read_elem(arr, eptr);
            *pp = p; st->eval_depth--; return 0;
        } else {
            AbVar *var = ab_var_get_or_create(st, name, vt);
            if (!var) { st->eval_depth--; return -1; }
            *out = ab_read_elem(var, &var->scalar);
            *pp = after; st->eval_depth--; return 0;
        }
    }

    st->eval_depth--;
    ab_raise_error(st, AB_ERR_SYNTAX);
    return -1;
}

static int eval_unary(AbState *st, const char **pp, AbValue *out);

static int eval_pow(AbState *st, const char **pp, AbValue *out)
{
    if (eval_primary(st, pp, out) < 0) return -1;
    while (*ab_skip_ws(*pp) == '^') {
        const char *p = ab_skip_ws(*pp) + 1;
        AbValue rhs; double a, b;
        if (eval_unary(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
        a = ab_val_to_double(st, out); b = ab_val_to_double(st, &rhs);
        ab_val_free(out); ab_val_free(&rhs);
        if (st->err_trapped) return -1;
        *out = ab_val_dbl(ab_pow(a, b));
        *pp = p;
    }
    return 0;
}

static int eval_unary(AbState *st, const char **pp, AbValue *out)
{
    const char *p = ab_skip_ws(*pp);
    if (*p == '+') { p++; if (eval_unary(st, &p, out) < 0) return -1; *pp = p; return 0; }
    if (*p == '-') {
        p++;
        if (eval_unary(st, &p, out) < 0) return -1;
        if (out->type == AB_TYPE_INT) out->v.i = (int16_t)-out->v.i;
        else if (out->type == AB_TYPE_LNG) out->v.l = -out->v.l;
        else if (out->type == AB_TYPE_SNG) out->v.f = -out->v.f;
        else if (out->type == AB_TYPE_DBL) out->v.d = -out->v.d;
        else { ab_val_free(out); ab_raise_error(st, AB_ERR_TYPE_MISMATCH); return -1; }
        *pp = p; return 0;
    }
    return eval_pow(st, pp, out);
}

static int eval_mul(AbState *st, const char **pp, AbValue *out)
{
    if (eval_unary(st, pp, out) < 0) return -1;
    for (;;) {
        const char *p = ab_skip_ws(*pp);
        if (*p == '*' || *p == '/') {
            char op = *p++; AbValue rhs; double a, b;
            if (eval_unary(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_double(st, out); b = ab_val_to_double(st, &rhs);
            ab_val_free(out); ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            if (op == '/') { if (b == 0.0) { ab_raise_error(st, AB_ERR_DIV_ZERO); return -1; } *out = ab_val_dbl(a / b); }
            else *out = ab_val_dbl(a * b);
            *pp = p;
        } else break;
    }
    return 0;
}

static int eval_idiv(AbState *st, const char **pp, AbValue *out)
{
    if (eval_mul(st, pp, out) < 0) return -1;
    while (*ab_skip_ws(*pp) == '\\') {
        const char *p = ab_skip_ws(*pp) + 1; AbValue rhs; int32_t a, b;
        if (eval_mul(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
        a = ab_val_to_lng(st, out); b = ab_val_to_lng(st, &rhs);
        ab_val_free(out); ab_val_free(&rhs);
        if (st->err_trapped) return -1;
        if (b == 0) { ab_raise_error(st, AB_ERR_DIV_ZERO); return -1; }
        *out = ab_val_lng(a / b); *pp = p;
    }
    return 0;
}

static int eval_mod(AbState *st, const char **pp, AbValue *out)
{
    if (eval_idiv(st, pp, out) < 0) return -1;
    for (;;) {
        const char *after;
        if (ab_is_kw(*pp, "MOD", &after)) {
            AbValue rhs; int32_t a, b;
            if (eval_idiv(st, &after, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_lng(st, out); b = ab_val_to_lng(st, &rhs);
            ab_val_free(out); ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            if (b == 0) { ab_raise_error(st, AB_ERR_DIV_ZERO); return -1; }
            *out = ab_val_lng(a % b); *pp = after;
        } else break;
    }
    return 0;
}

static int eval_add(AbState *st, const char **pp, AbValue *out)
{
    if (eval_mod(st, pp, out) < 0) return -1;
    for (;;) {
        const char *p = ab_skip_ws(*pp);
        if (*p == '+' || *p == '-') {
            char op = *p++; AbValue rhs;
            if (eval_mod(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
            if (op == '+' && out->type == AB_TYPE_STR && rhs.type == AB_TYPE_STR) {
                uint32_t nl = (uint32_t)out->v.s.len + rhs.v.s.len;
                if (nl > AB_MAX_STR_LEN) { ab_val_free(out); ab_val_free(&rhs); ab_raise_error(st, AB_ERR_STR_TOO_LONG); return -1; }
                char *b = (char *)malloc(nl + 1);
                memcpy(b, out->v.s.data, out->v.s.len);
                memcpy(b + out->v.s.len, rhs.v.s.data, rhs.v.s.len);
                b[nl] = 0;
                ab_val_free(out); ab_val_free(&rhs);
                out->type = AB_TYPE_STR; out->v.s.data = b; out->v.s.len = (uint16_t)nl;
            } else {
                double a = ab_val_to_double(st, out), b = ab_val_to_double(st, &rhs);
                ab_val_free(out); ab_val_free(&rhs);
                if (st->err_trapped) return -1;
                *out = ab_val_dbl(op == '+' ? a + b : a - b);
            }
            *pp = p;
        } else break;
    }
    return 0;
}

static int eval_rel(AbState *st, const char **pp, AbValue *out)
{
    if (eval_add(st, pp, out) < 0) return -1;
    for (;;) {
        const char *p = ab_skip_ws(*pp);
        int op = 0;
        if (p[0]=='<' && p[1]=='>') { op=2; p+=2; }
        else if (p[0]=='>' && p[1]=='<') { op=2; p+=2; }
        else if ((p[0]=='<' && p[1]=='=') || (p[0]=='=' && p[1]=='<')) { op=5; p+=2; }
        else if ((p[0]=='>' && p[1]=='=') || (p[0]=='=' && p[1]=='>')) { op=6; p+=2; }
        else if (*p=='=') { op=1; p++; }
        else if (*p=='<') { op=3; p++; }
        else if (*p=='>') { op=4; p++; }
        else break;
        AbValue rhs; int cmp = 0, r = 0;
        if (eval_add(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
        if (out->type == AB_TYPE_STR && rhs.type == AB_TYPE_STR) {
            uint16_t ml = out->v.s.len < rhs.v.s.len ? out->v.s.len : rhs.v.s.len;
            cmp = memcmp(out->v.s.data, rhs.v.s.data, ml);
            if (!cmp) cmp = (int)out->v.s.len - (int)rhs.v.s.len;
        } else if (out->type == AB_TYPE_STR || rhs.type == AB_TYPE_STR) {
            ab_val_free(out); ab_val_free(&rhs); ab_raise_error(st, AB_ERR_TYPE_MISMATCH); return -1;
        } else {
            double a = ab_val_to_double(st, out), b = ab_val_to_double(st, &rhs);
            cmp = a < b ? -1 : (a > b ? 1 : 0);
        }
        ab_val_free(out); ab_val_free(&rhs);
        switch (op) { case 1: r=cmp==0; break; case 2: r=cmp!=0; break; case 3: r=cmp<0; break; case 4: r=cmp>0; break; case 5: r=cmp<=0; break; case 6: r=cmp>=0; break; }
        *out = ab_val_int(r ? -1 : 0); *pp = p;
    }
    return 0;
}

static int eval_not(AbState *st, const char **pp, AbValue *out)
{
    const char *a;
    if (ab_is_kw(*pp, "NOT", &a)) {
        if (eval_not(st, &a, out) < 0) return -1;
        int32_t v = ab_val_to_lng(st, out); ab_val_free(out);
        *out = ab_val_lng(~v); *pp = a; return 0;
    }
    return eval_rel(st, pp, out);
}

#define BIN_BIT(fn_name, next_fn, kw, expr) \
static int fn_name(AbState *st, const char **pp, AbValue *out) { \
    if (next_fn(st, pp, out) < 0) return -1; \
    for (;;) { const char *af; if (ab_is_kw(*pp, kw, &af)) { \
        AbValue rhs; int32_t a, b; \
        if (next_fn(st, &af, &rhs) < 0) { ab_val_free(out); return -1; } \
        a = ab_val_to_lng(st, out); b = ab_val_to_lng(st, &rhs); \
        ab_val_free(out); ab_val_free(&rhs); \
        *out = ab_val_lng(expr); *pp = af; \
    } else break; } return 0; }

BIN_BIT(eval_and, eval_not, "AND", (a & b))
BIN_BIT(eval_or,  eval_and, "OR",  (a | b))
BIN_BIT(eval_xor, eval_or,  "XOR", (a ^ b))
BIN_BIT(eval_eqv, eval_xor, "EQV", (~(a ^ b)))
BIN_BIT(eval_imp, eval_eqv, "IMP", ((~a) | b))

int ab_eval_expr(AbState *st, const char **pp, AbValue *out) { return eval_imp(st, pp, out); }
int ab_eval_num(AbState *st, const char **pp, double *out) { AbValue v; if (ab_eval_expr(st, pp, &v) < 0) return -1; *out = ab_val_to_double(st, &v); ab_val_free(&v); return st->err_trapped ? -1 : 0; }
int ab_eval_lng(AbState *st, const char **pp, int32_t *out) { AbValue v; if (ab_eval_expr(st, pp, &v) < 0) return -1; *out = ab_val_to_lng(st, &v); ab_val_free(&v); return st->err_trapped ? -1 : 0; }
int ab_eval_str(AbState *st, const char **pp, char **out, uint16_t *len) { AbValue v; if (ab_eval_expr(st, pp, &v) < 0) return -1; if (v.type != AB_TYPE_STR) { ab_val_free(&v); ab_raise_error(st, AB_ERR_TYPE_MISMATCH); return -1; } *out = v.v.s.data; *len = v.v.s.len; return 0; }
