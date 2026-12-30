#include "amigabasic.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

char *ab_strdup(const char *s)
{
    size_t n;
    char *c;
    if (!s) return NULL;
    n = strlen(s);
    c = (char *)malloc(n + 1);
    if (!c) return NULL;
    memcpy(c, s, n + 1);
    return c;
}

char *ab_strndup(const char *s, size_t n)
{
    char *c = (char *)malloc(n + 1);
    if (!c) return NULL;
    if (s && n > 0) memcpy(c, s, n);
    c[n] = '\0';
    return c;
}

int ab_str_icmp(const char *a, const char *b)
{
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *b) {
        int ca = toupper((unsigned char)*a);
        int cb = toupper((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++; b++;
    }
    return toupper((unsigned char)*a) - toupper((unsigned char)*b);
}

int ab_str_nicmp(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) {
        int ca = toupper((unsigned char)a[i]);
        int cb = toupper((unsigned char)b[i]);
        if (ca != cb) return ca - cb;
        if (ca == 0) return 0;
    }
    return 0;
}

const char *ab_skip_ws(const char *p)
{
    if (!p) return "";
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    return p;
}

int ab_is_kw(const char *p, const char *kw, const char **after)
{
    size_t len;
    char last;
    if (!p || !kw) return 0;
    p = ab_skip_ws(p);
    len = strlen(kw);
    if (len == 0) return 0;
    if (ab_str_nicmp(p, kw, len) != 0) return 0;
    last = kw[len - 1];
    if (isalnum((unsigned char)last) || last == '_' || last == '.') {
        char next = p[len];
        if (isalnum((unsigned char)next) || next == '_' || next == '.' ||
            next == '$' || next == '%' || next == '&' || next == '!' || next == '#') {
            return 0;
        }
    }
    if (after) *after = p + len;
    return 1;
}

int ab_peek_kw(const char *p, const char *kw)
{
    return ab_is_kw(p, kw, NULL);
}

int ab_parse_ident(const char *p, char *out, size_t cap, AbType *out_type, const char **after)
{
    size_t len = 0;
    AbType t = AB_TYPE_NONE;
    p = ab_skip_ws(p);
    if (!isalpha((unsigned char)*p)) return 0;
    while (isalnum((unsigned char)*p) || *p == '_' || *p == '.') {
        if (len + 2 >= cap) return 0;
        out[len++] = (char)toupper((unsigned char)*p++);
    }
    if (*p == '%') { t = AB_TYPE_INT; out[len++] = '%'; p++; }
    else if (*p == '&') { t = AB_TYPE_LNG; out[len++] = '&'; p++; }
    else if (*p == '!') { t = AB_TYPE_SNG; out[len++] = '!'; p++; }
    else if (*p == '#') { t = AB_TYPE_DBL; out[len++] = '#'; p++; }
    else if (*p == '$') { t = AB_TYPE_STR; out[len++] = '$'; p++; }
    out[len] = '\0';
    if (out_type) *out_type = t;
    if (after) *after = p;
    return 1;
}

int ab_parse_target(const char *p, char *out, size_t cap, const char **after)
{
    size_t len = 0;
    p = ab_skip_ws(p);
    if (!isalnum((unsigned char)*p) && *p != '_') return 0;
    while ((isalnum((unsigned char)*p) || *p == '_' || *p == '.') && len + 1 < cap) {
        out[len++] = (char)toupper((unsigned char)*p++);
    }
    out[len] = '\0';
    if (after) *after = p;
    return len > 0;
}

int ab_parse_number(const char *p, AbValue *out, const char **after)
{
    p = ab_skip_ws(p);
    if (*p == '&') {
        char base = (char)toupper((unsigned char)p[1]);
        uint32_t u = 0;
        int digits = 0;
        const char *q = p + 2;
        if (base == 'H') {
            while (isxdigit((unsigned char)*q)) {
                uint32_t d = isdigit((unsigned char)*q) ? (uint32_t)(*q - '0')
                                                       : (uint32_t)(toupper((unsigned char)*q) - 'A' + 10);
                u = (u << 4) | d; q++; digits++;
            }
        } else if (base == 'O') {
            while (*q >= '0' && *q <= '7') { u = (u << 3) | (uint32_t)(*q - '0'); q++; digits++; }
        } else if (base == 'B') {
            while (*q == '0' || *q == '1') { u = (u << 1) | (uint32_t)(*q - '0'); q++; digits++; }
        } else return 0;
        if (digits == 0) return 0;
        if (*q == '&') { *out = ab_val_lng((int32_t)u); q++; }
        else if ((int32_t)u >= -32768 && (int32_t)u <= 32767) *out = ab_val_int((int16_t)u);
        else *out = ab_val_lng((int32_t)u);
        if (after) *after = q;
        return 1;
    }

    if (!isdigit((unsigned char)*p) && *p != '.') return 0;
    if (*p == '.' && !isdigit((unsigned char)p[1])) return 0;

    {
        char nb[128];
        size_t len = 0;
        int is_fp = 0, is_dbl = 0;
        const char *q = p;
        while (isdigit((unsigned char)*q)) { if (len + 1 < sizeof(nb)) nb[len++] = *q; q++; }
        if (*q == '.') {
            is_fp = 1;
            if (len + 1 < sizeof(nb)) nb[len++] = *q;
            q++;
            while (isdigit((unsigned char)*q)) { if (len + 1 < sizeof(nb)) nb[len++] = *q; q++; }
        }
        if (*q == 'E' || *q == 'e' || *q == 'D' || *q == 'd') {
            is_fp = 1;
            if (*q == 'D' || *q == 'd') is_dbl = 1;
            if (len + 1 < sizeof(nb)) nb[len++] = 'E';
            q++;
            if (*q == '+' || *q == '-') { if (len + 1 < sizeof(nb)) nb[len++] = *q; q++; }
            while (isdigit((unsigned char)*q)) { if (len + 1 < sizeof(nb)) nb[len++] = *q; q++; }
        }
        nb[len] = '\0';
        double dv = strtod(nb, NULL);
        if (*q == '%') { *out = ab_val_int((int16_t)dv); q++; }
        else if (*q == '&') { *out = ab_val_lng((int32_t)dv); q++; }
        else if (*q == '!') { *out = ab_val_sng((float)dv); q++; }
        else if (*q == '#') { *out = ab_val_dbl(dv); q++; }
        else if (is_dbl || (is_fp && len > 8)) { *out = ab_val_dbl(dv); }
        else if (is_fp) { *out = ab_val_dbl(dv); }
        else if (dv >= -32768.0 && dv <= 32767.0) { *out = ab_val_int((int16_t)dv); }
        else if (dv >= -2147483648.0 && dv <= 2147483647.0) { *out = ab_val_lng((int32_t)dv); }
        else { *out = ab_val_dbl(dv); }
        if (after) *after = q;
        return 1;
    }
}

int ab_parse_string_lit(const char *p, char **out_buf, uint16_t *out_len, const char **after)
{
    const char *s, *q;
    size_t len;
    char *buf;
    p = ab_skip_ws(p);
    if (*p != '"') return 0;
    p++; s = q = p;
    while (*q && *q != '"') q++;
    len = (size_t)(q - s);
    if (len > AB_MAX_STR_LEN) len = AB_MAX_STR_LEN;
    buf = (char *)malloc(len + 1);
    if (!buf) return 0;
    if (len > 0) memcpy(buf, s, len);
    buf[len] = '\0';
    if (*q == '"') q++;
    if (out_buf) *out_buf = buf; else free(buf);
    if (out_len) *out_len = (uint16_t)len;
    if (after) *after = q;
    return 1;
}

const char *ab_find_stmt_end(const char *p)
{
    int in_q = 0, paren = 0;
    if (!p) return "";
    while (*p) {
        if (in_q) { if (*p == '"') in_q = 0; p++; continue; }
        if (*p == '"') { in_q = 1; p++; continue; }
        if (*p == '(') { paren++; p++; continue; }
        if (*p == ')' && paren > 0) { paren--; p++; continue; }
        if (paren == 0 && *p == ':') return p;
        if (*p == '\'') { while (*p) p++; return p; }
        p++;
    }
    return p;
}
