#include "abasic.h"
#include "gfx.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Explicit big-endian encoding/decoding for MKI$/MKS$/MKD$ & CVI/CVS/CVD */
int ab_be_encode_i32(int32_t v, uint8_t out[4])
{
    uint32_t u = (uint32_t)v;
    out[0] = (uint8_t)((u >> 24) & 0xffU);
    out[1] = (uint8_t)((u >> 16) & 0xffU);
    out[2] = (uint8_t)((u >> 8) & 0xffU);
    out[3] = (uint8_t)(u & 0xffU);
    return 4;
}

int32_t ab_be_decode_i32(const uint8_t in[4])
{
    uint32_t u = ((uint32_t)in[0] << 24) |
                 ((uint32_t)in[1] << 16) |
                 ((uint32_t)in[2] << 8)  |
                 ((uint32_t)in[3]);
    return (int32_t)u;
}

int ab_be_encode_f32(float v, uint8_t out[4])
{
    uint32_t u;
    memcpy(&u, &v, 4);
    return ab_be_encode_i32((int32_t)u, out);
}

float ab_be_decode_f32(const uint8_t in[4])
{
    uint32_t u = (uint32_t)ab_be_decode_i32(in);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

int ab_be_encode_f64(double v, uint8_t out[8])
{
    uint64_t u;
    int i;
    memcpy(&u, &v, 8);
    for (i = 0; i < 8; ++i) {
        out[i] = (uint8_t)((u >> (56 - i * 8)) & 0xffULL);
    }
    return 8;
}

double ab_be_decode_f64(const uint8_t in[8])
{
    uint64_t u = 0;
    double d;
    int i;
    for (i = 0; i < 8; ++i) {
        u = (u << 8) | (uint64_t)in[i];
    }
    memcpy(&d, &u, 8);
    return d;
}

void ab_format_number(double val, AbType type, char *buf, size_t cap)
{
    size_t len;
    if (!buf || cap == 0) return;
    if (type == AB_TYPE_INT) {
        snprintf(buf, cap, "%ld", (long)(int32_t)val);
        return;
    }
    if (val == 0.0) {
        snprintf(buf, cap, "0");
        return;
    }
    if (type == AB_TYPE_SNG) {
        snprintf(buf, cap, "%.7g", (double)(float)val);
    } else {
        snprintf(buf, cap, "%.15g", val);
    }
    /* Normalize trailing zeros aren't printed by %g */
    len = strlen(buf);
    (void)len;
}

/* Built-in rule-based English to Amiga Narrator phoneme fallback
 * (Errata Appendix D phoneme table) */
int ab_translate_english(AbState *st, const char *text, char *out, size_t cap)
{
    int status = 0;
    if (ab_sys_translate(text, out, cap, &status) == 0) {
        st->last_status = status;
        return 0;
    }
    /* Fallback English -> simplified Narrator phonemes */
    {
        static const struct { const char *src; const char *ph; } rules[] = {
            {"HELLO", "HEHLOW"}, {"AMIGA", "AXMIY4GAX"}, {"BASIC", "BEY4SIXK"},
            {"ABASIC", "EYBEY4SIXK"}, {"WORLD", "WER4LD"}, {"READY", "REH4DIY"},
            {"ERROR", "EH4RER"}, {"SYSTEM", "SIH4STAXM"}, {"SOUND", "SAW4ND"},
            {"SPEECH", "SPIY4CH"}, {"GRAPHICS", "GRAE4FIXKS"}, {"COMMODORE", "KAA4MAXDOR"},
            {"THE", "DHAX"}, {"IS", "IHZ"}, {"AND", "AEND"}, {"YOU", "YUW"},
            {"THIS", "DHIHS"}, {"THAT", "DHAET"}, {"TEST", "TEH4ST"},
            {NULL, NULL}
        };
        const char *p = text;
        size_t op = 0;
        while (*p && op + 16 < cap) {
            if (isspace((unsigned char)*p)) {
                out[op++] = ' ';
                while (isspace((unsigned char)*p)) p++;
                continue;
            }
            if (*p == '.' || *p == ',' || *p == '?' || *p == '!' || *p == '-' ||
                *p == '(' || *p == ')') {
                out[op++] = *p++;
                continue;
            }
            if (isalpha((unsigned char)*p)) {
                char word[64];
                size_t wl = 0;
                int matched = 0, r;
                while (isalpha((unsigned char)*p) && wl + 1 < sizeof(word)) {
                    word[wl++] = (char)toupper((unsigned char)*p++);
                }
                word[wl] = '\0';
                for (r = 0; rules[r].src; ++r) {
                    if (strcmp(word, rules[r].src) == 0) {
                        size_t pl = strlen(rules[r].ph);
                        if (op + pl < cap) {
                            memcpy(out + op, rules[r].ph, pl);
                            op += pl;
                        }
                        matched = 1;
                        break;
                    }
                }
                if (!matched) {
                    size_t k;
                    for (k = 0; k < wl && op + 3 < cap; ++k) {
                        char c = word[k];
                        if (k + 1 < wl) {
                            char c2 = word[k + 1];
                            if (c == 'T' && c2 == 'H') { out[op++]='T'; out[op++]='H'; k++; continue; }
                            if (c == 'S' && c2 == 'H') { out[op++]='S'; out[op++]='H'; k++; continue; }
                            if (c == 'C' && c2 == 'H') { out[op++]='C'; out[op++]='H'; k++; continue; }
                            if (c == 'E' && c2 == 'E') { out[op++]='I'; out[op++]='Y'; k++; continue; }
                            if (c == 'O' && c2 == 'O') { out[op++]='U'; out[op++]='W'; k++; continue; }
                        }
                        switch (c) {
                        case 'A': out[op++]='A'; out[op++]='E'; break;
                        case 'E': out[op++]='E'; out[op++]='H'; break;
                        case 'I': out[op++]='I'; out[op++]='H'; break;
                        case 'O': out[op++]='A'; out[op++]='A'; break;
                        case 'U': out[op++]='A'; out[op++]='H'; break;
                        case 'C': out[op++]='K'; break;
                        case 'Q': out[op++]='K'; break;
                        case 'X': out[op++]='K'; out[op++]='S'; break;
                        default:  out[op++]=c; break;
                        }
                    }
                }
                continue;
            }
            out[op++] = *p++;
        }
        out[op] = '\0';
        st->last_status = 0;
        return 0;
    }
}

/* PRINT USING formatter: handles #, ., +, -, trailing - (Errata R-48),
 * **, $$, **$, commas, ^^^, !, &, \  \, _ escape. */
void ab_format_using(const char *fmt, const AbValue *v, char *out, size_t cap,
                     size_t *out_consumed)
{
    const char *p = fmt;
    size_t op = 0;
    out[0] = '\0';

    while (*p && op + 1 < cap) {
        if (*p == '_' && p[1]) {
            p++;
            out[op++] = *p++;
            continue;
        }
        if (v->type == AB_TYPE_STR) {
            if (*p == '!') {
                if (v->v.s.len > 0) out[op++] = v->v.s.data[0];
                else out[op++] = ' ';
                p++;
                break;
            }
            if (*p == '&') {
                size_t cp = v->v.s.len < (cap - op - 1) ? v->v.s.len : (cap - op - 1);
                memcpy(out + op, v->v.s.data, cp);
                op += cp;
                p++;
                break;
            }
            if (*p == '\\') {
                size_t field_w = 1;
                size_t k;
                p++;
                while (*p && *p != '\\') { field_w++; p++; }
                if (*p == '\\') { field_w++; p++; }
                for (k = 0; k < field_w && op + 1 < cap; ++k) {
                    out[op++] = (k < v->v.s.len) ? v->v.s.data[k] : ' ';
                }
                break;
            }
        } else {
            int lead_plus = 0, lead_minus = 0, trail_plus = 0, trail_minus = 0;
            int fill_star = 0, float_dollar = 0, has_comma = 0;
            int int_digits = 0, frac_digits = 0, has_dot = 0, sci = 0;
            const char *start = p;
            if (*p == '+') { lead_plus = 1; p++; }
            else if (*p == '-') { lead_minus = 1; p++; }
            if (p[0] == '*' && p[1] == '*') {
                fill_star = 1;
                int_digits += 2;
                p += 2;
                if (*p == '$') { float_dollar = 1; int_digits++; p++; }
            } else if (p[0] == '$' && p[1] == '$') {
                float_dollar = 1;
                int_digits += 2;
                p += 2;
            }
            if (*p == '#' || (has_dot = (*p == '.')) || int_digits > 0) {
                if (!has_dot) {
                    while (*p == '#' || *p == ',') {
                        if (*p == '#') int_digits++;
                        else has_comma = 1;
                        p++;
                    }
                    if (*p == '.') { has_dot = 1; p++; }
                } else {
                    p++;
                }
                if (has_dot) {
                    while (*p == '#') { frac_digits++; p++; }
                }
                if (p[0] == '^' && p[1] == '^' && p[2] == '^' && p[3] == '^') {
                    sci = 1;
                    p += 4;
                }
                if (*p == '+') { trail_plus = 1; p++; }
                else if (*p == '-') { trail_minus = 1; p++; }

                if (int_digits + frac_digits > 0) {
                    double dv = (v->type == AB_TYPE_INT) ? (double)v->v.i :
                                (v->type == AB_TYPE_SNG) ? (double)v->v.f : v->v.d;
                    int neg = (dv < 0.0);
                    double mag = fabs(dv);
                    char num[128];
                    char intpart[64];
                    char fracpart[64];
                    char sign_ch = 0;
                    int total_int = int_digits;
                    if (neg) {
                        if (trail_minus) sign_ch = '-';
                        else if (lead_plus || trail_plus) sign_ch = '-';
                        else sign_ch = '-';
                    } else {
                        if (lead_plus || trail_plus) sign_ch = '+';
                    }

                    if (sci) {
                        snprintf(num, sizeof(num), "%.*E", frac_digits, mag);
                    } else {
                        char raw[128];
                        char *dot;
                        snprintf(raw, sizeof(raw), "%.*f", frac_digits, mag);
                        dot = strchr(raw, '.');
                        if (dot) {
                            *dot = '\0';
                            snprintf(fracpart, sizeof(fracpart), "%s", dot + 1);
                        } else {
                            fracpart[0] = '\0';
                        }
                        if (has_comma) {
                            size_t il = strlen(raw);
                            size_t k, cp = 0;
                            for (k = 0; k < il && cp + 2 < sizeof(intpart); ++k) {
                                if (k > 0 && (il - k) % 3 == 0) intpart[cp++] = ',';
                                intpart[cp++] = raw[k];
                            }
                            intpart[cp] = '\0';
                        } else {
                            snprintf(intpart, sizeof(intpart), "%.63s", raw);
                        }
                        if (has_dot) {
                            snprintf(num, sizeof(num), "%s.%s", intpart, fracpart);
                        } else {
                            snprintf(num, sizeof(num), "%s", intpart);
                        }
                    }

                    {
                        int cur_int = (int)(has_dot ? (strchr(num, '.') - num) : (ptrdiff_t)strlen(num));
                        int need_sign_lead = (!trail_minus && !trail_plus && (lead_plus || lead_minus || neg));
                        int pad = total_int - cur_int - (float_dollar ? 1 : 0) - (need_sign_lead && !lead_plus ? 1 : 0);
                        int k;
                        char pad_ch = fill_star ? '*' : ' ';
                        if (lead_plus && sign_ch && op + 1 < cap) out[op++] = sign_ch;
                        if (pad < 0) pad = 0;
                        if (pad > 0 && !lead_plus && !trail_minus && !trail_plus && neg && !float_dollar) {
                            /* emit spaces then minus */
                        }
                        for (k = 0; k < pad && op + 1 < cap; ++k) out[op++] = pad_ch;
                        if (float_dollar && op + 1 < cap) out[op++] = '$';
                        if (!lead_plus && !trail_minus && !trail_plus && neg && op + 1 < cap) out[op++] = '-';
                        {
                            size_t nl = strlen(num);
                            size_t cp = nl < (cap - op - 1) ? nl : (cap - op - 1);
                            memcpy(out + op, num, cp);
                            op += cp;
                        }
                        if (trail_minus && op + 1 < cap) out[op++] = neg ? '-' : ' ';
                        else if (trail_plus && op + 1 < cap) out[op++] = neg ? '-' : '+';
                    }
                    break;
                } else {
                    p = start;
                }
            } else {
                p = start;
            }
        }
        out[op++] = *p++;
    }
    out[op] = '\0';
    if (out_consumed) *out_consumed = (size_t)(p - fmt);
}

static int parse_arglist(AbState *st, const char **pp, AbValue *args,
                         int max_args, int *out_count)
{
    const char *p = ab_skip_ws(*pp);
    int n = 0;
    *out_count = 0;
    if (*p != '(') {
        ab_raise_error(st, ERR_PAREN_REQ);
        return -1;
    }
    p++;
    p = ab_skip_ws(p);
    if (*p == ')') {
        *pp = p + 1;
        return 0;
    }
    for (;;) {
        if (n >= max_args) {
            ab_raise_error(st, ERR_TOO_MANY_ARGS);
            goto fail;
        }
        if (ab_eval_expr(st, &p, &args[n]) < 0) goto fail;
        n++;
        p = ab_skip_ws(p);
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p == ')') {
            p++;
            break;
        }
        ab_raise_error(st, ERR_PAREN_REQ);
        goto fail;
    }
    *pp = p;
    *out_count = n;
    return 0;
fail:
    while (n > 0) ab_val_free(&args[--n]);
    return -1;
}

static void free_args(AbValue *args, int n)
{
    int i;
    for (i = 0; i < n; ++i) ab_val_free(&args[i]);
}

/* Forward declaration for recursive descent */
static int eval_imp(AbState *st, const char **pp, AbValue *out);

static int eval_user_fn(AbState *st, AbUserFn *fn, const char **pp, AbValue *out)
{
    AbValue arg_vals[ABASIC_MAX_FN_ARGS];
    AbValue saved_vals[ABASIC_MAX_FN_ARGS];
    int saved_exists[ABASIC_MAX_FN_ARGS];
    AbVar *param_vars[ABASIC_MAX_FN_ARGS];
    int n = 0, i;
    const char *ep;
    int rc;

    if (fn->num_args > 0) {
        if (parse_arglist(st, pp, arg_vals, ABASIC_MAX_FN_ARGS, &n) < 0) return -1;
        if (n != fn->num_args) {
            free_args(arg_vals, n);
            ab_raise_error(st, ERR_ILLEGAL_FUNC);
            return -1;
        }
    } else {
        const char *p = ab_skip_ws(*pp);
        if (*p == '(') {
            p++;
            p = ab_skip_ws(p);
            if (*p != ')') {
                ab_raise_error(st, ERR_PAREN_REQ);
                return -1;
            }
            *pp = p + 1;
        }
    }

    for (i = 0; i < fn->num_args; ++i) {
        AbVar *v = ab_var_find(st, fn->args[i]);
        saved_exists[i] = (v != NULL);
        if (v) {
            saved_vals[i] = ab_read_elem(v, &v->scalar);
        } else {
            v = ab_var_get_or_create(st, fn->args[i], fn->arg_types[i]);
            saved_vals[i] = ab_val_int(0);
        }
        param_vars[i] = v;
        ab_assign_value(st, v, &v->scalar, &arg_vals[i]);
        ab_val_free(&arg_vals[i]);
    }

    ep = fn->expr;
    rc = ab_eval_expr(st, &ep, out);

    for (i = 0; i < fn->num_args; ++i) {
        if (saved_exists[i]) {
            ab_assign_value(st, param_vars[i], &param_vars[i]->scalar, &saved_vals[i]);
            ab_val_free(&saved_vals[i]);
        }
    }
    return rc;
}

static int eval_builtin(AbState *st, const char *name, const char **pp, AbValue *out)
{
    AbValue args[8];
    int n = 0;
    const char *p = ab_skip_ws(*pp);

    /* Zero-arg constants/functions */
    if (strcmp(name, "PI") == 0) {
        *out = ab_val_dbl(ABASIC_PI); /* Errata R-85: double precision */
        return 0;
    }
    if (strcmp(name, "ERR") == 0) {
        *out = ab_val_int(st->last_err);
        return 0;
    }
    if (strcmp(name, "ERL") == 0) {
        *out = ab_val_int((int32_t)st->last_erl);
        return 0;
    }
    if (strcmp(name, "STATUS") == 0) {
        *out = ab_val_int(st->last_status);
        return 0;
    }
    if (strcmp(name, "EXECBASE") == 0) {
        *out = ab_val_int((int32_t)ab_sys_execbase());
        return 0;
    }
    if (strcmp(name, "ERR$") == 0) {
        if (*p == '(') {
            if (parse_arglist(st, pp, args, 1, &n) < 0) return -1;
            int code = (n == 1) ? ab_val_to_int(st, &args[0]) : st->last_err;
            const char *msg = ab_error_message(code);
            free_args(args, n);
            *out = ab_val_str_copy(msg, (uint16_t)strlen(msg));
            return 0;
        }
        const char *msg = st->last_err_msg[0] ? st->last_err_msg
                                              : ab_error_message(st->last_err);
        *out = ab_val_str_copy(msg, (uint16_t)strlen(msg));
        return 0;
    }
    if (strcmp(name, "INPLAY") == 0) {
        if (*p == '(') {
            if (parse_arglist(st, pp, args, 1, &n) < 0) return -1;
            int ch = (n == 1) ? ab_val_to_int(st, &args[0]) : -1;
            int mask = ab_sys_sound_inplay() | st->sound_ch_active;
            free_args(args, n);
            if (ch >= 0 && ch <= 3) *out = ab_val_int((mask & (1 << ch)) ? -1 : 0);
            else *out = ab_val_int(mask);
            return 0;
        }
        *out = ab_val_int(ab_sys_sound_inplay() | st->sound_ch_active);
        return 0;
    }
    if (strcmp(name, "FRE") == 0) {
        if (*p == '(') {
            if (parse_arglist(st, pp, args, 1, &n) < 0) return -1;
            free_args(args, n);
        }
        *out = ab_val_int((int32_t)ab_sys_free_mem());
        return 0;
    }
    if (strcmp(name, "RND") == 0) {
        double arg = 1.0;
        if (*p == '(') {
            if (parse_arglist(st, pp, args, 1, &n) < 0) return -1;
            if (n >= 1) arg = ab_val_to_double(st, &args[0]);
            free_args(args, n);
        }
        if (arg < 0.0) st->rng_state = (uint32_t)(-arg * 65537.0) ^ 0x9e3779b9U;
        if (arg != 0.0) {
            st->rng_state = st->rng_state * 1664525U + 1013904223U;
        }
        *out = ab_val_dbl((double)(st->rng_state >> 8) / 16777216.0);
        return 0;
    }
    if (strcmp(name, "POS") == 0) {
        if (*p == '(') {
            if (parse_arglist(st, pp, args, 1, &n) < 0) return -1;
            free_args(args, n);
        }
        if (st->gfx && st->gfx->open && !st->gfx->is_ide) {
            *out = ab_val_int(st->gfx->text_cx + 1);
        } else {
            *out = ab_val_int(st->col + 1);
        }
        return 0;
    }

    /* VARPTR(var) — Errata R-148 string descriptor layout */
    if (strcmp(name, "VARPTR") == 0) {
        char vname[128];
        AbType vtype = AB_TYPE_NONE;
        const char *q = ab_skip_ws(*pp);
        AbVar *v;
        void *eptr;
        if (*q != '(') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        q++;
        if (!ab_parse_ident(q, vname, sizeof(vname), &vtype, &q)) {
            ab_raise_error(st, ERR_VAR_REQUIRED);
            return -1;
        }
        v = ab_var_get_or_create(st, vname, vtype);
        q = ab_skip_ws(q);
        if (*q == '(') {
            int32_t idxs[ABASIC_MAX_DIMS];
            int nd = 0;
            char arr_key[132];
            q++;
            for (;;) {
                if (nd >= ABASIC_MAX_DIMS) { ab_raise_error(st, ERR_SUBSCRIPT); return -1; }
                if (ab_eval_int(st, &q, &idxs[nd]) < 0) return -1;
                nd++;
                q = ab_skip_ws(q);
                if (*q == ',') { q++; continue; }
                if (*q == ')') { q++; break; }
                ab_raise_error(st, ERR_PAREN_REQ);
                return -1;
            }
            snprintf(arr_key, sizeof(arr_key), "%s()", vname);
            v = ab_var_find(st, arr_key);
            if (!v) { ab_raise_error(st, ERR_SUBSCRIPT); return -1; }
            eptr = ab_var_elem_ptr(st, v, nd, idxs, 0);
            if (!eptr) return -1;
        } else {
            eptr = &v->scalar;
        }
        q = ab_skip_ws(q);
        if (*q != ')') { ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        *pp = q + 1;
        *out = ab_val_int((int32_t)ab_sys_register_ptr(eptr));
        return 0;
    }

    /* Functions requiring parentheses */
    if (strcmp(name, "ABS") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(fabs(ab_val_to_double(st, &args[0])));
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "ATN") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(atan(ab_val_to_double(st, &args[0])));
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "COS") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(cos(ab_val_to_double(st, &args[0])));
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "SIN") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(sin(ab_val_to_double(st, &args[0])));
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "TAN") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        double x = ab_val_to_double(st, &args[0]);
        *out = ab_val_dbl(sin(x) / cos(x)); /* Errata R-84: sin/cos */
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "SQR") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        double x = ab_val_to_double(st, &args[0]);
        free_args(args, n);
        if (x < 0.0) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(sqrt(x));
        return 0;
    }
    if (strcmp(name, "EXP") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(exp(ab_val_to_double(st, &args[0])));
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "LOG") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        double x = ab_val_to_double(st, &args[0]);
        free_args(args, n);
        if (x <= 0.0) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(log(x));
        return 0;
    }
    if (strcmp(name, "LOG10") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        double x = ab_val_to_double(st, &args[0]);
        free_args(args, n);
        if (x <= 0.0) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(log10(x));
        return 0;
    }
    if (strcmp(name, "INT") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(floor(ab_val_to_double(st, &args[0])));
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "FIX") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        double x = ab_val_to_double(st, &args[0]);
        *out = ab_val_dbl(x < 0.0 ? ceil(x) : floor(x));
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "CINT") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_int(ab_val_to_int(st, &args[0]));
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "CSNG") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_sng(ab_val_to_sng(st, &args[0]));
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "CDBL") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_dbl(ab_val_to_double(st, &args[0]));
        free_args(args, n);
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "SGN") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        double x = ab_val_to_double(st, &args[0]);
        *out = ab_val_int(x > 0.0 ? 1 : (x < 0.0 ? -1 : 0));
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "DEC") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1 || args[0].type != AB_TYPE_STR) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        const char *s = ab_skip_ws(args[0].v.s.data);
        int32_t res = 0;
        if (s[0] == '&' && (s[1] == 'H' || s[1] == 'h')) res = (int32_t)strtoul(s + 2, NULL, 16);
        else if (s[0] == '&' && (s[1] == 'O' || s[1] == 'o')) res = (int32_t)strtoul(s + 2, NULL, 8);
        else if (s[0] == '&' && (s[1] == 'B' || s[1] == 'b')) res = (int32_t)strtoul(s + 2, NULL, 2);
        else res = (int32_t)strtoul(s, NULL, 16);
        free_args(args, n);
        *out = ab_val_int(res);
        return 0;
    }

    /* String functions */
    if (strcmp(name, "ASC") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1 || args[0].type != AB_TYPE_STR) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        if (args[0].v.s.len == 0) { free_args(args, n); ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        *out = ab_val_int((unsigned char)args[0].v.s.data[0]);
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "CHR$") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        int32_t c = ab_val_to_int(st, &args[0]);
        char ch = (char)(c & 0xff);
        free_args(args, n);
        *out = ab_val_str_copy(&ch, 1);
        return 0;
    }
    if (strcmp(name, "LEN") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1 || args[0].type != AB_TYPE_STR) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        *out = ab_val_int((int32_t)args[0].v.s.len);
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "LEFT$") == 0) {
        if (parse_arglist(st, pp, args, 2, &n) < 0 || n != 2 || args[0].type != AB_TYPE_STR) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        int32_t cnt = ab_val_to_int(st, &args[1]);
        if (cnt < 0) cnt = 0;
        if (cnt > args[0].v.s.len) cnt = args[0].v.s.len;
        *out = ab_val_str_copy(args[0].v.s.data, (uint16_t)cnt);
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "RIGHT$") == 0) {
        if (parse_arglist(st, pp, args, 2, &n) < 0 || n != 2 || args[0].type != AB_TYPE_STR) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        int32_t cnt = ab_val_to_int(st, &args[1]);
        if (cnt < 0) cnt = 0;
        if (cnt > args[0].v.s.len) cnt = args[0].v.s.len;
        *out = ab_val_str_copy(args[0].v.s.data + (args[0].v.s.len - cnt), (uint16_t)cnt);
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "MID$") == 0) {
        if (parse_arglist(st, pp, args, 3, &n) < 0 || n < 2 || args[0].type != AB_TYPE_STR) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        int32_t pos = ab_val_to_int(st, &args[1]);
        int32_t cnt = (n == 3) ? ab_val_to_int(st, &args[2]) : (int32_t)args[0].v.s.len;
        if (pos < 1 || cnt < 0 || pos > args[0].v.s.len) {
            *out = ab_val_str_copy("", 0);
        } else {
            int32_t avail = (int32_t)args[0].v.s.len - (pos - 1);
            if (cnt > avail) cnt = avail;
            *out = ab_val_str_copy(args[0].v.s.data + (pos - 1), (uint16_t)cnt);
        }
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "INSTR") == 0) {
        if (parse_arglist(st, pp, args, 3, &n) < 0 || n < 2) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        int32_t start = 1;
        AbValue *hay = &args[0], *ndl = &args[1];
        if (n == 3) { start = ab_val_to_int(st, &args[0]); hay = &args[1]; ndl = &args[2]; }
        if (hay->type != AB_TYPE_STR || ndl->type != AB_TYPE_STR) { free_args(args, n); ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        if (start < 1) start = 1;
        int32_t found = 0;
        if (ndl->v.s.len == 0) found = start;
        else if (start <= hay->v.s.len && ndl->v.s.len <= hay->v.s.len) {
            int32_t i;
            for (i = start - 1; i <= (int32_t)hay->v.s.len - (int32_t)ndl->v.s.len; ++i) {
                if (memcmp(hay->v.s.data + i, ndl->v.s.data, ndl->v.s.len) == 0) {
                    found = i + 1;
                    break;
                }
            }
        }
        free_args(args, n);
        *out = ab_val_int(found);
        return 0;
    }
    if (strcmp(name, "HEX$") == 0) {
        char buf[32];
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        snprintf(buf, sizeof(buf), "%lX", (unsigned long)(uint32_t)ab_val_to_int(st, &args[0]));
        free_args(args, n);
        *out = ab_val_str_copy(buf, (uint16_t)strlen(buf));
        return 0;
    }
    if (strcmp(name, "OCT$") == 0) {
        char buf[32];
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        snprintf(buf, sizeof(buf), "%lo", (unsigned long)(uint32_t)ab_val_to_int(st, &args[0]));
        free_args(args, n);
        *out = ab_val_str_copy(buf, (uint16_t)strlen(buf));
        return 0;
    }
    if (strcmp(name, "SPACE$") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        int32_t cnt = ab_val_to_int(st, &args[0]);
        free_args(args, n);
        if (cnt < 0 || cnt > ABASIC_MAX_STR_LEN) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        char *buf = (char *)malloc((size_t)cnt + 1);
        memset(buf, ' ', (size_t)cnt);
        buf[cnt] = '\0';
        *out = ab_val_str_copy(buf, (uint16_t)cnt);
        free(buf);
        return 0;
    }
    if (strcmp(name, "STRING$") == 0) {
        if (parse_arglist(st, pp, args, 2, &n) < 0 || n != 2) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        int32_t cnt = ab_val_to_int(st, &args[0]);
        char ch = 0;
        if (args[1].type == AB_TYPE_STR) {
            if (args[1].v.s.len == 0) { free_args(args, n); ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
            ch = args[1].v.s.data[0];
        } else {
            ch = (char)(ab_val_to_int(st, &args[1]) & 0xff);
        }
        free_args(args, n);
        if (cnt < 0 || cnt > ABASIC_MAX_STR_LEN) { ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        char *buf = (char *)malloc((size_t)cnt + 1);
        memset(buf, (unsigned char)ch, (size_t)cnt);
        buf[cnt] = '\0';
        *out = ab_val_str_copy(buf, (uint16_t)cnt);
        free(buf);
        return 0;
    }
    if (strcmp(name, "STR$") == 0) {
        char buf[66];
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1; }
        double dv = ab_val_to_double(st, &args[0]);
        char raw[64];
        ab_format_number(dv, args[0].type, raw, sizeof(raw));
        if (dv >= 0.0) snprintf(buf, sizeof(buf), " %s", raw);
        else snprintf(buf, sizeof(buf), "%s", raw);
        free_args(args, n);
        *out = ab_val_str_copy(buf, (uint16_t)strlen(buf));
        return 0;
    }
    if (strcmp(name, "VAL") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1 || args[0].type != AB_TYPE_STR) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        const char *s = ab_skip_ws(args[0].v.s.data);
        double dv = 0.0;
        if (s[0] == '&' && (s[1] == 'H' || s[1] == 'h')) dv = (double)(int32_t)strtoul(s + 2, NULL, 16);
        else if (s[0] == '&' && (s[1] == 'O' || s[1] == 'o')) dv = (double)(int32_t)strtoul(s + 2, NULL, 8);
        else if (s[0] == '&' && (s[1] == 'B' || s[1] == 'b')) dv = (double)(int32_t)strtoul(s + 2, NULL, 2);
        else dv = strtod(s, NULL);
        free_args(args, n);
        *out = ab_val_dbl(dv);
        return 0;
    }
    if (strcmp(name, "TRANSLATE$") == 0) {
        char ph[512];
        /* Errata R-134: parenthesized string argument */
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1 || args[0].type != AB_TYPE_STR) { free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_PAREN_REQ); return -1; }
        ab_translate_english(st, args[0].v.s.data, ph, sizeof(ph));
        free_args(args, n);
        if (strlen(ph) > 255) ph[255] = '\0';
        *out = ab_val_str_copy(ph, (uint16_t)strlen(ph));
        return 0;
    }

    /* Binary conversions (big-endian) */
    if (strcmp(name, "MKI$") == 0) {
        uint8_t b[4];
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        ab_be_encode_i32(ab_val_to_int(st, &args[0]), b);
        free_args(args, n);
        *out = ab_val_str_copy((const char *)b, 4);
        return 0;
    }
    if (strcmp(name, "MKS$") == 0) {
        uint8_t b[4];
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        ab_be_encode_f32(ab_val_to_sng(st, &args[0]), b);
        free_args(args, n);
        *out = ab_val_str_copy((const char *)b, 4);
        return 0;
    }
    if (strcmp(name, "MKD$") == 0) {
        uint8_t b[8];
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        ab_be_encode_f64(ab_val_to_double(st, &args[0]), b);
        free_args(args, n);
        *out = ab_val_str_copy((const char *)b, 8);
        return 0;
    }
    if (strcmp(name, "CVI") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1 || args[0].type != AB_TYPE_STR || args[0].v.s.len < 4) {
            free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1;
        }
        *out = ab_val_int(ab_be_decode_i32((const uint8_t *)args[0].v.s.data));
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "CVS") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1 || args[0].type != AB_TYPE_STR || args[0].v.s.len < 4) {
            free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1;
        }
        *out = ab_val_sng(ab_be_decode_f32((const uint8_t *)args[0].v.s.data));
        free_args(args, n);
        return 0;
    }
    if (strcmp(name, "CVD") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1 || args[0].type != AB_TYPE_STR || args[0].v.s.len < 8) {
            free_args(args, n); if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC); return -1;
        }
        *out = ab_val_dbl(ab_be_decode_f64((const uint8_t *)args[0].v.s.data));
        free_args(args, n);
        return 0;
    }

    /* File functions */
    if (strcmp(name, "EOF") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        int fn = ab_val_to_int(st, &args[0]);
        free_args(args, n);
        *out = ab_val_int(ab_file_eof(st, fn));
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "LOC") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        int fn = ab_val_to_int(st, &args[0]);
        free_args(args, n);
        *out = ab_val_int(ab_file_loc(st, fn));
        return st->err_trapped ? -1 : 0;
    }
    if (strcmp(name, "LOF") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        int fn = ab_val_to_int(st, &args[0]);
        free_args(args, n);
        *out = ab_val_int(ab_file_lof(st, fn));
        return st->err_trapped ? -1 : 0;
    }

    /* Graphics & memory functions */
    if (strcmp(name, "PIXEL") == 0) {
        if (parse_arglist(st, pp, args, 2, &n) < 0 || n != 2) { free_args(args, n); return -1; }
        int32_t x = ab_val_to_int(st, &args[0]);
        int32_t y = ab_val_to_int(st, &args[1]);
        free_args(args, n);
        if (!st->gfx || !st->gfx->open) {
            if (ab_ensure_gfx(st, 0) < 0) return -1;
        }
        *out = ab_val_int(gfx_get_pixel(st->gfx, x, y));
        return 0;
    }
    if (strcmp(name, "PEEK") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        uintptr_t addr = (uintptr_t)(uint32_t)ab_val_to_int(st, &args[0]);
        free_args(args, n);
        *out = ab_val_int((int32_t)ab_sys_peek8(addr));
        return 0;
    }
    if (strcmp(name, "PEEK_W") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        uintptr_t addr = (uintptr_t)(uint32_t)ab_val_to_int(st, &args[0]);
        free_args(args, n);
        *out = ab_val_int((int32_t)ab_sys_peek16(addr));
        return 0;
    }
    if (strcmp(name, "PEEK_L") == 0) {
        if (parse_arglist(st, pp, args, 1, &n) < 0 || n != 1) { free_args(args, n); return -1; }
        uintptr_t addr = (uintptr_t)(uint32_t)ab_val_to_int(st, &args[0]);
        free_args(args, n);
        *out = ab_val_int((int32_t)ab_sys_peek32(addr));
        return 0;
    }

    /* SOUND(mask, override, cycles, vol, period) -> assigned channel (Errata R-133) */
    if (strcmp(name, "SOUND") == 0) {
        if (parse_arglist(st, pp, args, 5, &n) < 0 || n < 5) {
            free_args(args, n);
            if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC);
            return -1;
        }
        int mask = ab_val_to_int(st, &args[0]);
        int ovr  = ab_val_to_int(st, &args[1]);
        int32_t cyc = ab_val_to_int(st, &args[2]);
        int32_t vol = ab_val_to_int(st, &args[3]);
        int32_t per = ab_val_to_int(st, &args[4]);
        int ch = 0;
        free_args(args, n);
        if (mask < 1 || mask > 15) mask = 1;
        ab_sys_sound_play(mask, ovr, cyc, vol, per,
                          st->wave_pending_len > 0 ? st->wave_pending : NULL,
                          st->wave_pending_len, &ch);
        st->sound_ch_active |= (1 << (ch & 3));
        *out = ab_val_int(ch);
        return 0;
    }
    if (strcmp(name, "NARRATE") == 0) {
        if (parse_arglist(st, pp, args, 8, &n) < 0 || n < 1 || args[0].type != AB_TYPE_STR) {
            free_args(args, n);
            if (!st->err_trapped) ab_raise_error(st, ERR_ILLEGAL_FUNC);
            return -1;
        }
        int status = 0;
        int32_t params[8];
        int np = 0, i;
        for (i = 1; i < n && np < 8; ++i) params[np++] = ab_val_to_int(st, &args[i]);
        ab_sys_narrate(args[0].v.s.data, params, np, &status);
        st->last_status = status;
        free_args(args, n);
        *out = ab_val_int(status);
        return 0;
    }

    return 1; /* not a built-in function */
}

static int eval_primary(AbState *st, const char **pp, AbValue *out)
{
    const char *p = ab_skip_ws(*pp);
    AbValue v;
    if (++st->eval_depth > 64) {
        st->eval_depth--;
        ab_raise_error(st, ERR_EXPR_COMPLEX);
        return -1;
    }

    if (*p == '(') {
        p++;
        if (eval_imp(st, &p, out) < 0) { st->eval_depth--; return -1; }
        p = ab_skip_ws(p);
        if (*p != ')') {
            ab_val_free(out);
            st->eval_depth--;
            ab_raise_error(st, ERR_PAREN_REQ);
            return -1;
        }
        *pp = p + 1;
        st->eval_depth--;
        return 0;
    }

    if (*p == '"') {
        char *buf = NULL;
        uint16_t len = 0;
        if (!ab_parse_string_lit(p, &buf, &len, &p)) {
            st->eval_depth--;
            ab_raise_error(st, ERR_SYNTAX);
            return -1;
        }
        out->type = AB_TYPE_STR;
        out->v.s.data = buf;
        out->v.s.len = len;
        *pp = p;
        st->eval_depth--;
        return 0;
    }

    if (ab_parse_number(p, &v, &p)) {
        *out = v;
        *pp = p;
        st->eval_depth--;
        return 0;
    }

    if (isalpha((unsigned char)*p)) {
        char name[128];
        AbType vtype = AB_TYPE_NONE;
        const char *after = NULL;
        int rc;
        if (!ab_parse_ident(p, name, sizeof(name), &vtype, &after)) {
            st->eval_depth--;
            ab_raise_error(st, ERR_SYNTAX);
            return -1;
        }
        /* User-defined FN call */
        if (name[0] == 'F' && name[1] == 'N' && name[2] != '\0') {
            AbUserFn *fn = ab_fn_find(st, name);
            if (fn) {
                *pp = after;
                rc = eval_user_fn(st, fn, pp, out);
                st->eval_depth--;
                return rc;
            }
            /* Note: only fail UNDEF_FUNC if not a plain variable starting with FN */
            if (*ab_skip_ws(after) == '(') {
                st->eval_depth--;
                ab_raise_error(st, ERR_UNDEF_FUNC);
                return -1;
            }
        }
        /* Built-in function or constant */
        rc = eval_builtin(st, name, &after, out);
        if (rc == 0) {
            *pp = after;
            st->eval_depth--;
            return 0;
        }
        if (rc < 0) {
            st->eval_depth--;
            return -1;
        }

        /* Variable or array element */
        p = ab_skip_ws(after);
        if (*p == '(') {
            int32_t idxs[ABASIC_MAX_DIMS];
            int nd = 0;
            char arr_key[132];
            AbVar *arr;
            void *eptr;
            p++;
            for (;;) {
                if (nd >= ABASIC_MAX_DIMS) { st->eval_depth--; ab_raise_error(st, ERR_SUBSCRIPT); return -1; }
                if (ab_eval_int(st, &p, &idxs[nd]) < 0) { st->eval_depth--; return -1; }
                nd++;
                p = ab_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == ')') { p++; break; }
                st->eval_depth--;
                ab_raise_error(st, ERR_PAREN_REQ);
                return -1;
            }
            snprintf(arr_key, sizeof(arr_key), "%s()", name);
            arr = ab_var_find(st, arr_key);
            if (!arr) {
                /* Auto-DIM to 10 per classic BASIC */
                int32_t defs[ABASIC_MAX_DIMS];
                int d;
                for (d = 0; d < nd; ++d) defs[d] = 10;
                if (ab_var_dim(st, name, vtype, nd, defs) < 0) { st->eval_depth--; return -1; }
                arr = ab_var_find(st, arr_key);
            }
            eptr = ab_var_elem_ptr(st, arr, nd, idxs, 0);
            if (!eptr) { st->eval_depth--; return -1; }
            *out = ab_read_elem(arr, eptr);
            *pp = p;
            st->eval_depth--;
            return 0;
        } else {
            AbVar *var = ab_var_get_or_create(st, name, vtype);
            if (!var) { st->eval_depth--; return -1; }
            *out = ab_read_elem(var, &var->scalar);
            *pp = after;
            st->eval_depth--;
            return 0;
        }
    }

    st->eval_depth--;
    ab_raise_error(st, ERR_OPERAND_MISSING);
    return -1;
}

static int eval_unary(AbState *st, const char **pp, AbValue *out);

static int eval_pow(AbState *st, const char **pp, AbValue *out)
{
    if (eval_primary(st, pp, out) < 0) return -1;
    for (;;) {
        const char *p = ab_skip_ws(*pp);
        if (*p == '^' || (p[0] == '*' && p[1] == '*')) {
            AbValue rhs;
            double a, b;
            p += (*p == '^') ? 1 : 2;
            if (eval_unary(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_double(st, out);
            b = ab_val_to_double(st, &rhs);
            ab_val_free(out);
            ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            *out = ab_val_dbl(pow(a, b));
            *pp = p;
        } else {
            break;
        }
    }
    return 0;
}

static int eval_unary(AbState *st, const char **pp, AbValue *out)
{
    const char *p = ab_skip_ws(*pp);
    if (*p == '+') {
        p++;
        if (eval_unary(st, &p, out) < 0) return -1;
        *pp = p;
        return 0;
    }
    if (*p == '-') {
        p++;
        if (eval_unary(st, &p, out) < 0) return -1;
        if (out->type == AB_TYPE_INT) out->v.i = -out->v.i;
        else if (out->type == AB_TYPE_SNG) out->v.f = -out->v.f;
        else if (out->type == AB_TYPE_DBL) out->v.d = -out->v.d;
        else { ab_val_free(out); ab_raise_error(st, ERR_TYPE_MISMATCH); return -1; }
        *pp = p;
        return 0;
    }
    return eval_pow(st, pp, out);
}

static int eval_mul(AbState *st, const char **pp, AbValue *out)
{
    if (eval_unary(st, pp, out) < 0) return -1;
    for (;;) {
        const char *p = ab_skip_ws(*pp);
        if ((*p == '*' && p[1] != '*') || *p == '/') {
            char op = *p++;
            AbValue rhs;
            double a, b;
            if (eval_unary(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_double(st, out);
            b = ab_val_to_double(st, &rhs);
            ab_val_free(out);
            ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            if (op == '/') {
                if (b == 0.0) { ab_raise_error(st, ERR_DIV_ZERO); return -1; }
                *out = ab_val_dbl(a / b);
            } else {
                *out = ab_val_dbl(a * b);
            }
            *pp = p;
        } else {
            break;
        }
    }
    return 0;
}

static int eval_idiv(AbState *st, const char **pp, AbValue *out)
{
    if (eval_mul(st, pp, out) < 0) return -1;
    for (;;) {
        const char *p = ab_skip_ws(*pp);
        if (*p == '\\') {
            AbValue rhs;
            int32_t a, b;
            p++;
            if (eval_mul(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_int(st, out);
            b = ab_val_to_int(st, &rhs);
            ab_val_free(out);
            ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            if (b == 0) { ab_raise_error(st, ERR_DIV_ZERO); return -1; }
            *out = ab_val_int(a / b);
            *pp = p;
        } else {
            break;
        }
    }
    return 0;
}

static int eval_mod(AbState *st, const char **pp, AbValue *out)
{
    if (eval_idiv(st, pp, out) < 0) return -1;
    for (;;) {
        const char *after;
        if (ab_is_kw(*pp, "MOD", &after)) {
            AbValue rhs;
            int32_t a, b;
            if (eval_idiv(st, &after, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_int(st, out);
            b = ab_val_to_int(st, &rhs);
            ab_val_free(out);
            ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            if (b == 0) { ab_raise_error(st, ERR_DIV_ZERO); return -1; }
            *out = ab_val_int(a % b);
            *pp = after;
        } else {
            break;
        }
    }
    return 0;
}

static int eval_add(AbState *st, const char **pp, AbValue *out)
{
    if (eval_mod(st, pp, out) < 0) return -1;
    for (;;) {
        const char *p = ab_skip_ws(*pp);
        if (*p == '+' || *p == '-') {
            char op = *p++;
            AbValue rhs;
            if (eval_mod(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
            if (op == '+' && out->type == AB_TYPE_STR && rhs.type == AB_TYPE_STR) {
                uint32_t nl = (uint32_t)out->v.s.len + (uint32_t)rhs.v.s.len;
                if (nl > ABASIC_MAX_STR_LEN) {
                    ab_val_free(out);
                    ab_val_free(&rhs);
                    ab_raise_error(st, ERR_STRING_TOO_LONG);
                    return -1;
                }
                char *buf = (char *)malloc(nl + 1);
                memcpy(buf, out->v.s.data, out->v.s.len);
                memcpy(buf + out->v.s.len, rhs.v.s.data, rhs.v.s.len);
                buf[nl] = '\0';
                ab_val_free(out);
                ab_val_free(&rhs);
                out->type = AB_TYPE_STR;
                out->v.s.data = buf;
                out->v.s.len = (uint16_t)nl;
            } else {
                double a = ab_val_to_double(st, out);
                double b = ab_val_to_double(st, &rhs);
                ab_val_free(out);
                ab_val_free(&rhs);
                if (st->err_trapped) return -1;
                *out = ab_val_dbl(op == '+' ? (a + b) : (a - b));
            }
            *pp = p;
        } else {
            break;
        }
    }
    return 0;
}

static int eval_rel(AbState *st, const char **pp, AbValue *out)
{
    if (eval_add(st, pp, out) < 0) return -1;
    for (;;) {
        const char *p = ab_skip_ws(*pp);
        int op = 0; /* 1:=, 2:<>, 3:<, 4:>, 5:<=, 6:>= */
        if (p[0] == '<' && (p[1] == '>' || p[1] == '=')) { op = (p[1] == '>') ? 2 : 5; p += 2; }
        else if (p[0] == '>' && (p[1] == '<' || p[1] == '=')) { op = (p[1] == '<') ? 2 : 6; p += 2; }
        else if (p[0] == '=' && (p[1] == '<' || p[1] == '>')) { op = (p[1] == '<') ? 5 : 6; p += 2; }
        else if (*p == '=') { op = 1; p++; }
        else if (*p == '<') { op = 3; p++; }
        else if (*p == '>') { op = 4; p++; }
        else break;

        AbValue rhs;
        int cmp = 0, res = 0;
        if (eval_add(st, &p, &rhs) < 0) { ab_val_free(out); return -1; }
        if (out->type == AB_TYPE_STR && rhs.type == AB_TYPE_STR) {
            uint16_t minl = out->v.s.len < rhs.v.s.len ? out->v.s.len : rhs.v.s.len;
            cmp = memcmp(out->v.s.data, rhs.v.s.data, minl);
            if (cmp == 0) cmp = (int)out->v.s.len - (int)rhs.v.s.len;
        } else if (out->type == AB_TYPE_STR || rhs.type == AB_TYPE_STR) {
            ab_val_free(out);
            ab_val_free(&rhs);
            ab_raise_error(st, ERR_TYPE_MISMATCH);
            return -1;
        } else {
            double a = ab_val_to_double(st, out);
            double b = ab_val_to_double(st, &rhs);
            cmp = (a < b) ? -1 : (a > b ? 1 : 0);
        }
        ab_val_free(out);
        ab_val_free(&rhs);
        switch (op) {
        case 1: res = (cmp == 0); break;
        case 2: res = (cmp != 0); break;
        case 3: res = (cmp < 0);  break;
        case 4: res = (cmp > 0);  break;
        case 5: res = (cmp <= 0); break;
        case 6: res = (cmp >= 0); break;
        }
        *out = ab_val_int(res ? -1 : 0);
        *pp = p;
    }
    return 0;
}

static int eval_not(AbState *st, const char **pp, AbValue *out)
{
    const char *after;
    if (ab_is_kw(*pp, "NOT", &after)) {
        int32_t v;
        if (eval_not(st, &after, out) < 0) return -1;
        v = ab_val_to_int(st, out);
        ab_val_free(out);
        if (st->err_trapped) return -1;
        *out = ab_val_int(~v);
        *pp = after;
        return 0;
    }
    return eval_rel(st, pp, out);
}

static int eval_and(AbState *st, const char **pp, AbValue *out)
{
    if (eval_not(st, pp, out) < 0) return -1;
    for (;;) {
        const char *after;
        if (ab_is_kw(*pp, "AND", &after)) {
            AbValue rhs;
            int32_t a, b;
            if (eval_not(st, &after, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_int(st, out); b = ab_val_to_int(st, &rhs);
            ab_val_free(out); ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            *out = ab_val_int(a & b);
            *pp = after;
        } else break;
    }
    return 0;
}

static int eval_or(AbState *st, const char **pp, AbValue *out)
{
    if (eval_and(st, pp, out) < 0) return -1;
    for (;;) {
        const char *after;
        if (ab_is_kw(*pp, "OR", &after)) {
            AbValue rhs;
            int32_t a, b;
            if (eval_and(st, &after, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_int(st, out); b = ab_val_to_int(st, &rhs);
            ab_val_free(out); ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            *out = ab_val_int(a | b);
            *pp = after;
        } else break;
    }
    return 0;
}

static int eval_xor(AbState *st, const char **pp, AbValue *out)
{
    if (eval_or(st, pp, out) < 0) return -1;
    for (;;) {
        const char *after;
        if (ab_is_kw(*pp, "XOR", &after)) {
            AbValue rhs;
            int32_t a, b;
            if (eval_or(st, &after, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_int(st, out); b = ab_val_to_int(st, &rhs);
            ab_val_free(out); ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            *out = ab_val_int(a ^ b);
            *pp = after;
        } else break;
    }
    return 0;
}

static int eval_eqv(AbState *st, const char **pp, AbValue *out)
{
    if (eval_xor(st, pp, out) < 0) return -1;
    for (;;) {
        const char *after;
        if (ab_is_kw(*pp, "EQV", &after)) {
            AbValue rhs;
            int32_t a, b;
            if (eval_xor(st, &after, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_int(st, out); b = ab_val_to_int(st, &rhs);
            ab_val_free(out); ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            *out = ab_val_int(~(a ^ b));
            *pp = after;
        } else break;
    }
    return 0;
}

static int eval_imp(AbState *st, const char **pp, AbValue *out)
{
    if (eval_eqv(st, pp, out) < 0) return -1;
    for (;;) {
        const char *after;
        if (ab_is_kw(*pp, "IMP", &after)) {
            AbValue rhs;
            int32_t a, b;
            if (eval_eqv(st, &after, &rhs) < 0) { ab_val_free(out); return -1; }
            a = ab_val_to_int(st, out); b = ab_val_to_int(st, &rhs);
            ab_val_free(out); ab_val_free(&rhs);
            if (st->err_trapped) return -1;
            *out = ab_val_int((~a) | b);
            *pp = after;
        } else break;
    }
    return 0;
}

int ab_eval_expr(AbState *st, const char **pp, AbValue *out)
{
    return eval_imp(st, pp, out);
}

int ab_eval_num(AbState *st, const char **pp, double *out)
{
    AbValue v;
    if (ab_eval_expr(st, pp, &v) < 0) return -1;
    *out = ab_val_to_double(st, &v);
    ab_val_free(&v);
    return st->err_trapped ? -1 : 0;
}

int ab_eval_int(AbState *st, const char **pp, int32_t *out)
{
    AbValue v;
    if (ab_eval_expr(st, pp, &v) < 0) return -1;
    *out = ab_val_to_int(st, &v);
    ab_val_free(&v);
    return st->err_trapped ? -1 : 0;
}

int ab_eval_str(AbState *st, const char **pp, char **out_buf, uint16_t *out_len)
{
    AbValue v;
    if (ab_eval_expr(st, pp, &v) < 0) return -1;
    if (v.type != AB_TYPE_STR) {
        ab_val_free(&v);
        ab_raise_error(st, ERR_TYPE_MISMATCH);
        return -1;
    }
    *out_buf = v.v.s.data;
    *out_len = v.v.s.len;
    return 0;
}
