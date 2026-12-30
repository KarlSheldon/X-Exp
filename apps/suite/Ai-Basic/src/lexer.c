#include "abasic.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>

char *ab_strdup(const char *s)
{
    size_t n;
    char *copy;
    if (!s) return NULL;
    n = strlen(s);
    copy = (char *)malloc(n + 1);
    if (!copy) return NULL;
    memcpy(copy, s, n + 1);
    return copy;
}

char *ab_strndup(const char *s, size_t n)
{
    char *copy = (char *)malloc(n + 1);
    if (!copy) return NULL;
    if (s && n > 0) memcpy(copy, s, n);
    copy[n] = '\0';
    return copy;
}

int ab_str_icmp(const char *a, const char *b)
{
    unsigned char ca, cb;
    if (!a) a = "";
    if (!b) b = "";
    while (*a && *b) {
        ca = (unsigned char)toupper((unsigned char)*a);
        cb = (unsigned char)toupper((unsigned char)*b);
        if (ca != cb) return (int)ca - (int)cb;
        a++;
        b++;
    }
    return (int)toupper((unsigned char)*a) - (int)toupper((unsigned char)*b);
}

int ab_str_nicmp(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) {
        unsigned char ca = (unsigned char)toupper((unsigned char)a[i]);
        unsigned char cb = (unsigned char)toupper((unsigned char)b[i]);
        if (ca != cb) return (int)ca - (int)cb;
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

static int is_ident_char(char c)
{
    return isalnum((unsigned char)c) || c == '_' || c == '.';
}

/* Match keyword case-insensitively at p; ensure it is not followed by an
 * identifier character (unless keyword itself ends in $ or # or ( ). */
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
    if (isalnum((unsigned char)last) || last == '_') {
        char next = p[len];
        if (isalnum((unsigned char)next) || next == '_' || next == '$' ||
            next == '%' || next == '!' || next == '#') {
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

int ab_parse_line_number(const char *p, uint32_t *out_line, const char **after)
{
    unsigned long val = 0;
    int digits = 0;
    p = ab_skip_ws(p);
    while (isdigit((unsigned char)*p)) {
        val = val * 10UL + (unsigned long)(*p - '0');
        if (val > 65535UL) return 0;
        p++;
        digits++;
    }
    if (digits == 0) return 0;
    if (out_line) *out_line = (uint32_t)val;
    if (after) *after = p;
    return 1;
}

/* Parses an ABasiC identifier (uppercase normalized), returning optional type suffix */
int ab_parse_ident(const char *p, char *out, size_t cap, AbType *out_type,
                   const char **after)
{
    size_t len = 0;
    AbType t = AB_TYPE_NONE;
    p = ab_skip_ws(p);
    if (!isalpha((unsigned char)*p)) return 0;
    while (is_ident_char(*p)) {
        if (len + 2 >= cap) return 0;
        out[len++] = (char)toupper((unsigned char)*p);
        p++;
    }
    if (*p == '%') {
        t = AB_TYPE_INT;
        out[len++] = '%';
        p++;
    } else if (*p == '!') {
        t = AB_TYPE_SNG;
        out[len++] = '!';
        p++;
    } else if (*p == '#') {
        t = AB_TYPE_DBL;
        out[len++] = '#';
        p++;
    } else if (*p == '$') {
        t = AB_TYPE_STR;
        out[len++] = '$';
        p++;
    }
    out[len] = '\0';
    if (out_type) *out_type = t;
    if (after) *after = p;
    return 1;
}

/* Parses integer, hex (&H), octal (&O), binary (&B), single, or double literals */
int ab_parse_number(const char *p, AbValue *out, const char **after)
{
    p = ab_skip_ws(p);
    if (*p == '&') {
        char base_ch = (char)toupper((unsigned char)p[1]);
        uint32_t uval = 0;
        int digits = 0;
        const char *q = p + 2;
        if (base_ch == 'H') {
            while (isxdigit((unsigned char)*q)) {
                uint32_t d;
                if (isdigit((unsigned char)*q)) d = (uint32_t)(*q - '0');
                else d = (uint32_t)(toupper((unsigned char)*q) - 'A' + 10);
                uval = (uval << 4) | d;
                q++;
                digits++;
            }
            if (digits == 0) return 0;
            *out = ab_val_int((int32_t)uval);
            if (after) *after = q;
            return 1;
        } else if (base_ch == 'O') {
            while (*q >= '0' && *q <= '7') {
                uval = (uval << 3) | (uint32_t)(*q - '0');
                q++;
                digits++;
            }
            if (digits == 0) return 0;
            *out = ab_val_int((int32_t)uval);
            if (after) *after = q;
            return 1;
        } else if (base_ch == 'B') {
            while (*q == '0' || *q == '1') {
                uval = (uval << 1) | (uint32_t)(*q - '0');
                q++;
                digits++;
            }
            if (digits == 0) return 0;
            *out = ab_val_int((int32_t)uval);
            if (after) *after = q;
            return 1;
        }
        return 0;
    }

    if (!isdigit((unsigned char)*p) && *p != '.') return 0;
    if (*p == '.' && !isdigit((unsigned char)p[1])) return 0;

    {
        char numbuf[128];
        size_t len = 0;
        int is_float = 0;
        int is_dbl = 0;
        const char *q = p;
        while (isdigit((unsigned char)*q)) {
            if (len + 1 < sizeof(numbuf)) numbuf[len++] = *q;
            q++;
        }
        if (*q == '.') {
            is_float = 1;
            if (len + 1 < sizeof(numbuf)) numbuf[len++] = *q;
            q++;
            while (isdigit((unsigned char)*q)) {
                if (len + 1 < sizeof(numbuf)) numbuf[len++] = *q;
                q++;
            }
        }
        if (*q == 'E' || *q == 'e' || *q == 'D' || *q == 'd') {
            is_float = 1;
            if (*q == 'D' || *q == 'd') is_dbl = 1;
            if (len + 1 < sizeof(numbuf)) numbuf[len++] = 'E';
            q++;
            if (*q == '+' || *q == '-') {
                if (len + 1 < sizeof(numbuf)) numbuf[len++] = *q;
                q++;
            }
            while (isdigit((unsigned char)*q)) {
                if (len + 1 < sizeof(numbuf)) numbuf[len++] = *q;
                q++;
            }
        }
        numbuf[len] = '\0';

        if (*q == '%') {
            double dv = strtod(numbuf, NULL);
            *out = ab_val_int((int32_t)dv);
            q++;
        } else if (*q == '#') {
            *out = ab_val_dbl(strtod(numbuf, NULL));
            q++;
        } else if (*q == '!') {
            *out = ab_val_sng((float)strtod(numbuf, NULL));
            q++;
        } else if (is_dbl || (is_float && len > 8)) {
            *out = ab_val_dbl(strtod(numbuf, NULL));
        } else if (is_float) {
            double dv = strtod(numbuf, NULL);
            *out = ab_val_dbl(dv);
        } else {
            double dv = strtod(numbuf, NULL);
            if (dv >= -2147483648.0 && dv <= 2147483647.0) {
                *out = ab_val_int((int32_t)dv);
            } else {
                *out = ab_val_dbl(dv);
            }
        }
        if (after) *after = q;
        return 1;
    }
}

int ab_parse_string_lit(const char *p, char **out_buf, uint16_t *out_len,
                        const char **after)
{
    const char *start, *q;
    size_t len;
    char *buf;
    p = ab_skip_ws(p);
    if (*p != '"') return 0;
    p++;
    start = p;
    q = p;
    while (*q && *q != '"') q++;
    len = (size_t)(q - start);
    if (len > ABASIC_MAX_STR_LEN) len = ABASIC_MAX_STR_LEN;
    buf = (char *)malloc(len + 1);
    if (!buf) return 0;
    memcpy(buf, start, len);
    buf[len] = '\0';
    if (*q == '"') q++;
    if (out_buf) *out_buf = buf;
    else free(buf);
    if (out_len) *out_len = (uint16_t)len;
    if (after) *after = q;
    return 1;
}

/* Finds the end of the current statement (':' or '\'' or 'REM' or '\0')
 * outside quotes and parentheses. */
const char *ab_find_stmt_end(const char *p)
{
    int in_quote = 0;
    int paren = 0;
    if (!p) return "";
    while (*p) {
        if (in_quote) {
            if (*p == '"') in_quote = 0;
            p++;
            continue;
        }
        if (*p == '"') {
            in_quote = 1;
            p++;
            continue;
        }
        if (*p == '(') { paren++; p++; continue; }
        if (*p == ')' && paren > 0) { paren--; p++; continue; }
        if (paren == 0 && *p == ':') {
            return p;
        }
        if (*p == '\'') {
            /* Rest of line is comment */
            while (*p) p++;
            return p;
        }
        p++;
    }
    return p;
}
