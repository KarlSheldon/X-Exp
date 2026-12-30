#ifndef AW_FAST_ASCII_H
#define AW_FAST_ASCII_H

/*
 * Zero-syscall inline ASCII character classification and case-insensitive
 * string helpers for AmigaWeb on MC68060.
 *
 * On m68k Linux glibc 2.39, __ctype_b_loc(), __ctype_tolower_loc(),
 * strcasecmp(), strncasecmp(), and strcasestr() invoke __m68k_read_tp(),
 * which fires TRAP #0 (SYS_get_thread_area) into the kernel on every call.
 * Include this header AFTER all system <...> headers.
 */
#include <stddef.h>

static inline int aw_ascii_tolower(int c) {
    return (c >= 'A' && c <= 'Z') ? (c + 32) : c;
}

static inline int aw_ascii_toupper(int c) {
    return (c >= 'a' && c <= 'z') ? (c - 32) : c;
}

static inline int aw_ascii_isspace(int c) {
    return (c == ' ' || c == '\t' || c == '\n' ||
            c == '\r' || c == '\f' || c == '\v');
}

static inline int aw_ascii_isdigit(int c) {
    return (c >= '0' && c <= '9');
}

static inline int aw_ascii_isalpha(int c) {
    return ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'));
}

static inline int aw_ascii_isalnum(int c) {
    return (aw_ascii_isalpha(c) || aw_ascii_isdigit(c));
}

static inline int aw_ascii_strcasecmp(const char *a, const char *b) {
    if (!a || !b) return (a == b) ? 0 : (a ? 1 : -1);
    while (*a && *b) {
        int ca = aw_ascii_tolower((unsigned char)*a);
        int cb = aw_ascii_tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return aw_ascii_tolower((unsigned char)*a) - aw_ascii_tolower((unsigned char)*b);
}

static inline int aw_ascii_strncasecmp(const char *a, const char *b, size_t n) {
    if (!a || !b || n == 0) return (n == 0 || a == b) ? 0 : (a ? 1 : -1);
    while (n > 0 && *a && *b) {
        int ca = aw_ascii_tolower((unsigned char)*a);
        int cb = aw_ascii_tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
        n--;
    }
    if (n == 0) return 0;
    return aw_ascii_tolower((unsigned char)*a) - aw_ascii_tolower((unsigned char)*b);
}

static inline char *aw_ascii_strcasestr(const char *hay, const char *needle) {
    if (!hay || !needle) return NULL;
    if (!*needle) return (char *)hay;
    int n0 = aw_ascii_tolower((unsigned char)needle[0]);
    for (const char *h = hay; *h; h++) {
        if (aw_ascii_tolower((unsigned char)*h) != n0) continue;
        const char *p = h + 1;
        const char *q = needle + 1;
        while (*q && *p &&
               aw_ascii_tolower((unsigned char)*p) == aw_ascii_tolower((unsigned char)*q)) {
            p++;
            q++;
        }
        if (!*q) return (char *)h;
    }
    return NULL;
}

#undef isspace
#define isspace(c) aw_ascii_isspace((int)(unsigned char)(c))
#undef isdigit
#define isdigit(c) aw_ascii_isdigit((int)(unsigned char)(c))
#undef isalpha
#define isalpha(c) aw_ascii_isalpha((int)(unsigned char)(c))
#undef isalnum
#define isalnum(c) aw_ascii_isalnum((int)(unsigned char)(c))
#undef tolower
#define tolower(c) aw_ascii_tolower((int)(unsigned char)(c))
#undef toupper
#define toupper(c) aw_ascii_toupper((int)(unsigned char)(c))
#undef strcasecmp
#define strcasecmp(a, b) aw_ascii_strcasecmp((a), (b))
#undef strncasecmp
#define strncasecmp(a, b, n) aw_ascii_strncasecmp((a), (b), (n))
#undef strcasestr
#define strcasestr(h, n) aw_ascii_strcasestr((h), (n))

#endif /* AW_FAST_ASCII_H */
