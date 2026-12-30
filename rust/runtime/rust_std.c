#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE
#include "rust_std.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <pthread.h>
#include <regex.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#ifdef __AMIGAOS68K_POSIX__
#include <amigaos68k/amiga_lvo.h>
#endif

static int g_argc = 0;
static char **g_argv = NULL;
static uint64_t g_rng_state = 0x9E3779B97F4A7C15ULL;

static char *rs_strdup(const char *s) {
    if (!s) s = "";
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (!p) rs_panic(__FILE__, __LINE__, "out of memory");
    memcpy(p, s, n + 1);
    return p;
}

/* ==================== Panic & Assertions ==================== */
void rs_panic(const char *file, int line, const char *msg) {
    fprintf(stderr, "thread 'main' panicked at %s:%d:\n%s\n",
            file ? file : "unknown", line, msg ? msg : "explicit panic");
    fflush(stderr);
    abort();
}

void rs_assert_impl(int cond, const char *file, int line, const char *expr) {
    if (!cond) {
        char buf[256];
        snprintf(buf, sizeof(buf), "assertion failed: %s", expr ? expr : "expr");
        rs_panic(file, line, buf);
    }
}

void rs_assert_eq_i64(int64_t a, int64_t b, const char *file, int line) {
    if (a != b) {
        char buf[160];
        snprintf(buf, sizeof(buf), "assertion `left == right` failed\n  left: %lld\n right: %lld",
                 (long long)a, (long long)b);
        rs_panic(file, line, buf);
    }
}

void rs_assert_ne_i64(int64_t a, int64_t b, const char *file, int line) {
    if (a == b) {
        char buf[160];
        snprintf(buf, sizeof(buf), "assertion `left != right` failed: both %lld", (long long)a);
        rs_panic(file, line, buf);
    }
}

void rs_assert_eq_f64(double a, double b, const char *file, int line) {
    if (fabs(a - b) > 1e-9) {
        char buf[160];
        snprintf(buf, sizeof(buf), "assertion `left == right` failed\n  left: %g\n right: %g", a, b);
        rs_panic(file, line, buf);
    }
}

void rs_assert_eq_str(const char *a, const char *b, const char *file, int line) {
    const char *sa = a ? a : "";
    const char *sb = b ? b : "";
    if (strcmp(sa, sb) != 0) {
        char buf[512];
        snprintf(buf, sizeof(buf), "assertion `left == right` failed\n  left: \"%s\"\n right: \"%s\"", sa, sb);
        rs_panic(file, line, buf);
    }
}

void rs_assert_ne_str(const char *a, const char *b, const char *file, int line) {
    const char *sa = a ? a : "";
    const char *sb = b ? b : "";
    if (strcmp(sa, sb) == 0) {
        char buf[512];
        snprintf(buf, sizeof(buf), "assertion `left != right` failed: both \"%s\"", sa);
        rs_panic(file, line, buf);
    }
}

/* ==================== RsString ==================== */
static void rs_string_reserve(RsString *s, size_t need) {
    if (!s) return;
    if (s->cap >= need && s->data) return;
    size_t nc = s->cap ? s->cap * 2 : 32;
    while (nc < need) nc *= 2;
    char *p = (char *)realloc(s->data, nc);
    if (!p) rs_panic(__FILE__, __LINE__, "out of memory");
    s->data = p;
    s->cap = nc;
}

RsString rs_string_new(void) {
    RsString s;
    s.cap = 16;
    s.len = 0;
    s.data = (char *)malloc(s.cap);
    if (!s.data) rs_panic(__FILE__, __LINE__, "out of memory");
    s.data[0] = '\0';
    return s;
}

RsString rs_string_with_capacity(size_t cap) {
    RsString s;
    s.cap = cap < 16 ? 16 : cap + 1;
    s.len = 0;
    s.data = (char *)malloc(s.cap);
    if (!s.data) rs_panic(__FILE__, __LINE__, "out of memory");
    s.data[0] = '\0';
    return s;
}

RsString rs_string_from(const char *t) {
    if (!t) t = "";
    size_t n = strlen(t);
    RsString s;
    s.cap = n + 1 < 16 ? 16 : n + 1;
    s.len = n;
    s.data = (char *)malloc(s.cap);
    if (!s.data) rs_panic(__FILE__, __LINE__, "out of memory");
    memcpy(s.data, t, n + 1);
    return s;
}

RsString rs_string_clone(const RsString *s) {
    return rs_string_from((s && s->data) ? s->data : "");
}

void rs_string_drop(RsString *s) {
    if (!s) return;
    free(s->data);
    s->data = NULL;
    s->len = 0;
    s->cap = 0;
}

void rs_string_push_str(RsString *s, const char *t) {
    if (!s || !t) return;
    size_t n = strlen(t);
    rs_string_reserve(s, s->len + n + 1);
    memcpy(s->data + s->len, t, n + 1);
    s->len += n;
}

void rs_string_push(RsString *s, char c) {
    if (!s) return;
    rs_string_reserve(s, s->len + 2);
    s->data[s->len++] = c;
    s->data[s->len] = '\0';
}

void rs_string_clear(RsString *s) {
    if (!s) return;
    s->len = 0;
    if (s->data) s->data[0] = '\0';
}

const char *rs_string_as_str(const RsString *s) {
    return (s && s->data) ? s->data : "";
}

size_t rs_string_len(const RsString *s) {
    return s ? s->len : 0;
}

int rs_string_is_empty(const RsString *s) {
    return (!s || s->len == 0) ? 1 : 0;
}

RsString rs_string_trim(const char *s) {
    if (!s) return rs_string_new();
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) n--;
    RsString out = rs_string_with_capacity(n + 1);
    if (n > 0) memcpy(out.data, s, n);
    out.data[n] = '\0';
    out.len = n;
    return out;
}

RsString rs_string_to_uppercase(const char *s) {
    RsString out = rs_string_from(s);
    for (size_t i = 0; i < out.len; i++) out.data[i] = (char)toupper((unsigned char)out.data[i]);
    return out;
}

RsString rs_string_to_lowercase(const char *s) {
    RsString out = rs_string_from(s);
    for (size_t i = 0; i < out.len; i++) out.data[i] = (char)tolower((unsigned char)out.data[i]);
    return out;
}

int rs_string_contains(const char *s, const char *sub) {
    if (!s || !sub) return 0;
    return strstr(s, sub) != NULL ? 1 : 0;
}

int rs_string_starts_with(const char *s, const char *pre) {
    if (!s || !pre) return 0;
    return strncmp(s, pre, strlen(pre)) == 0 ? 1 : 0;
}

int rs_string_ends_with(const char *s, const char *suf) {
    if (!s || !suf) return 0;
    size_t sl = strlen(s), xl = strlen(suf);
    if (xl > sl) return 0;
    return strcmp(s + (sl - xl), suf) == 0 ? 1 : 0;
}

RsString rs_string_replace(const char *s, const char *from, const char *to) {
    if (!s) return rs_string_new();
    if (!from || !*from) return rs_string_from(s);
    if (!to) to = "";
    size_t fl = strlen(from);
    RsString out = rs_string_new();
    const char *p = s;
    while (*p) {
        const char *hit = strstr(p, from);
        if (!hit) { rs_string_push_str(&out, p); break; }
        while (p < hit) rs_string_push(&out, *p++);
        rs_string_push_str(&out, to);
        p = hit + fl;
    }
    return out;
}

int rs_string_split_count(const char *s, const char *delim) {
    if (!s) return 0;
    if (!delim || !*delim) return 1;
    int cnt = 1;
    size_t dl = strlen(delim);
    const char *p = s;
    while ((p = strstr(p, delim)) != NULL) { cnt++; p += dl; }
    return cnt;
}

RsString rs_string_split_get(const char *s, const char *delim, int idx) {
    if (!s || idx < 0) return rs_string_new();
    if (!delim || !*delim) return idx == 0 ? rs_string_from(s) : rs_string_new();
    size_t dl = strlen(delim);
    const char *p = s;
    int cur = 0;
    while (cur < idx) {
        const char *hit = strstr(p, delim);
        if (!hit) return rs_string_new();
        p = hit + dl;
        cur++;
    }
    const char *end = strstr(p, delim);
    size_t n = end ? (size_t)(end - p) : strlen(p);
    RsString out = rs_string_with_capacity(n + 1);
    if (n > 0) memcpy(out.data, p, n);
    out.data[n] = '\0';
    out.len = n;
    return out;
}

int rs_string_eq(const char *a, const char *b) {
    return strcmp(a ? a : "", b ? b : "") == 0 ? 1 : 0;
}

RsString rs_string_concat(const char *a, const char *b) {
    RsString out = rs_string_from(a);
    rs_string_push_str(&out, b);
    return out;
}

RsString rs_string_repeat(const char *s, int64_t n) {
    RsString out = rs_string_new();
    if (!s || n <= 0) return out;
    for (int64_t i = 0; i < n; i++) rs_string_push_str(&out, s);
    return out;
}

RsString rs_string_chars_rev(const char *s) {
    if (!s) return rs_string_new();
    size_t n = strlen(s);
    RsString out = rs_string_with_capacity(n + 1);
    for (size_t i = 0; i < n; i++) out.data[i] = s[n - 1 - i];
    out.data[n] = '\0';
    out.len = n;
    return out;
}

RsString rs_to_string_i64(int64_t v) {
    char b[48];
    snprintf(b, sizeof(b), "%lld", (long long)v);
    return rs_string_from(b);
}

RsString rs_to_string_f64(double v) {
    char b[64];
    snprintf(b, sizeof(b), "%g", v);
    return rs_string_from(b);
}

RsString rs_to_string_bool(int v) {
    return rs_string_from(v ? "true" : "false");
}

/* ==================== Option & Result ==================== */
RsOptI64 rs_opt_i64_some(int64_t v) { RsOptI64 o = { 1, v }; return o; }
RsOptI64 rs_opt_i64_none(void)      { RsOptI64 o = { 0, 0 }; return o; }
int64_t  rs_opt_i64_unwrap(RsOptI64 o, const char *f, int l) {
    if (!o.is_some) rs_panic(f, l, "called `Option::unwrap()` on a `None` value");
    return o.val;
}
int64_t  rs_opt_i64_unwrap_or(RsOptI64 o, int64_t d) { return o.is_some ? o.val : d; }
int64_t  rs_opt_i64_expect(RsOptI64 o, const char *m, const char *f, int l) {
    if (!o.is_some) rs_panic(f, l, m ? m : "expect failed");
    return o.val;
}

RsOptF64 rs_opt_f64_some(double v) { RsOptF64 o = { 1, v }; return o; }
RsOptF64 rs_opt_f64_none(void)     { RsOptF64 o = { 0, 0.0 }; return o; }
double   rs_opt_f64_unwrap(RsOptF64 o, const char *f, int l) {
    if (!o.is_some) rs_panic(f, l, "called `Option::unwrap()` on a `None` value");
    return o.val;
}
double   rs_opt_f64_unwrap_or(RsOptF64 o, double d) { return o.is_some ? o.val : d; }

RsOptStr rs_opt_str_some(const char *s) { RsOptStr o; o.is_some = 1; o.val = rs_string_from(s); return o; }
RsOptStr rs_opt_str_none(void)          { RsOptStr o; o.is_some = 0; o.val = rs_string_new(); return o; }
RsString rs_opt_str_unwrap(RsOptStr o, const char *f, int l) {
    if (!o.is_some) rs_panic(f, l, "called `Option::unwrap()` on a `None` value");
    return o.val;
}
RsString rs_opt_str_unwrap_or(RsOptStr o, const char *d) { return o.is_some ? o.val : rs_string_from(d); }

RsResI64 rs_res_i64_ok(int64_t v)      { RsResI64 r; r.is_ok = 1; r.ok = v; r.err = rs_string_new(); return r; }
RsResI64 rs_res_i64_err(const char *e) { RsResI64 r; r.is_ok = 0; r.ok = 0; r.err = rs_string_from(e); return r; }
int64_t  rs_res_i64_unwrap(RsResI64 r, const char *f, int l) {
    if (!r.is_ok) rs_panic(f, l, r.err.data ? r.err.data : "Result::unwrap() on Err");
    return r.ok;
}
int64_t  rs_res_i64_unwrap_or(RsResI64 r, int64_t d) { return r.is_ok ? r.ok : d; }
int64_t  rs_res_i64_expect(RsResI64 r, const char *m, const char *f, int l) {
    if (!r.is_ok) rs_panic(f, l, m ? m : "expect failed");
    return r.ok;
}

RsResStr rs_res_str_ok(const char *s)  { RsResStr r; r.is_ok = 1; r.ok = rs_string_from(s); r.err = rs_string_new(); return r; }
RsResStr rs_res_str_err(const char *e) { RsResStr r; r.is_ok = 0; r.ok = rs_string_new(); r.err = rs_string_from(e); return r; }
RsString rs_res_str_unwrap(RsResStr r, const char *f, int l) {
    if (!r.is_ok) rs_panic(f, l, r.err.data ? r.err.data : "Result::unwrap() on Err");
    return r.ok;
}
RsString rs_res_str_unwrap_or(RsResStr r, const char *d) { return r.is_ok ? r.ok : rs_string_from(d); }
RsString rs_res_str_expect(RsResStr r, const char *m, const char *f, int l) {
    if (!r.is_ok) rs_panic(f, l, m ? m : "expect failed");
    return r.ok;
}

RsResI64 rs_parse_i64(const char *s) {
    if (!s || !*s) return rs_res_i64_err("cannot parse integer from empty string");
    char *end = NULL;
    errno = 0;
    long long v = strtoll(s, &end, 10);
    while (end && isspace((unsigned char)*end)) end++;
    if (errno || !end || *end != '\0') return rs_res_i64_err("invalid digit found in string");
    return rs_res_i64_ok((int64_t)v);
}

RsResF64 rs_parse_f64(const char *s) {
    RsResF64 r;
    if (!s || !*s) { r.is_ok = 0; r.ok = 0.0; r.err = rs_string_from("cannot parse float from empty string"); return r; }
    char *end = NULL;
    errno = 0;
    double v = strtod(s, &end);
    while (end && isspace((unsigned char)*end)) end++;
    if (errno || !end || *end != '\0') { r.is_ok = 0; r.ok = 0.0; r.err = rs_string_from("invalid float literal"); return r; }
    r.is_ok = 1; r.ok = v; r.err = rs_string_new();
    return r;
}

double rs_res_f64_unwrap_or(RsResF64 r, double d) { return r.is_ok ? r.ok : d; }

/* ==================== RsVec ==================== */
static void rs_vec_grow(RsVec *v, size_t need) {
    if (v->cap >= need) return;
    size_t nc = v->cap ? v->cap * 2 : 8;
    while (nc < need) nc *= 2;
    if (v->kind == 0) {
        v->items = (int64_t *)realloc(v->items, nc * sizeof(int64_t));
    } else if (v->kind == 1) {
        v->strs = (char **)realloc(v->strs, nc * sizeof(char *));
    } else {
        v->fvals = (double *)realloc(v->fvals, nc * sizeof(double));
    }
    v->cap = nc;
}

RsVec rs_vec_new(void)     { RsVec v; memset(&v, 0, sizeof(v)); v.kind = 0; return v; }
RsVec rs_vec_new_str(void) { RsVec v; memset(&v, 0, sizeof(v)); v.kind = 1; return v; }
RsVec rs_vec_new_f64(void) { RsVec v; memset(&v, 0, sizeof(v)); v.kind = 2; return v; }

RsVec rs_vec_clone(const RsVec *v) {
    RsVec out;
    memset(&out, 0, sizeof(out));
    if (!v) return out;
    out.kind = v->kind;
    for (size_t i = 0; i < v->len; i++) {
        if (v->kind == 0) rs_vec_push_i64(&out, v->items[i]);
        else if (v->kind == 1) rs_vec_push_str(&out, v->strs[i]);
        else rs_vec_push_f64(&out, v->fvals[i]);
    }
    return out;
}

void rs_vec_drop(RsVec *v) {
    if (!v) return;
    if (v->kind == 1 && v->strs) {
        for (size_t i = 0; i < v->len; i++) free(v->strs[i]);
        free(v->strs);
    }
    free(v->items);
    free(v->fvals);
    memset(v, 0, sizeof(*v));
}

void rs_vec_push_i64(RsVec *v, int64_t x) {
    if (!v) return;
    v->kind = 0;
    rs_vec_grow(v, v->len + 1);
    v->items[v->len++] = x;
}

void rs_vec_push_f64(RsVec *v, double x) {
    if (!v) return;
    v->kind = 2;
    rs_vec_grow(v, v->len + 1);
    v->fvals[v->len++] = x;
}

void rs_vec_push_str(RsVec *v, const char *s) {
    if (!v) return;
    v->kind = 1;
    rs_vec_grow(v, v->len + 1);
    v->strs[v->len++] = rs_strdup(s);
}

int64_t rs_vec_pop_i64(RsVec *v) {
    if (!v || v->len == 0) return 0;
    return v->items[--v->len];
}

RsOptI64 rs_vec_pop_opt_i64(RsVec *v) {
    if (!v || v->len == 0) return rs_opt_i64_none();
    return rs_opt_i64_some(v->items[--v->len]);
}

int64_t rs_vec_get_i64(const RsVec *v, size_t idx) {
    if (!v || idx >= v->len) rs_panic(__FILE__, __LINE__, "index out of bounds");
    return v->items[idx];
}

double rs_vec_get_f64(const RsVec *v, size_t idx) {
    if (!v || idx >= v->len) rs_panic(__FILE__, __LINE__, "index out of bounds");
    return v->fvals[idx];
}

const char *rs_vec_get_str(const RsVec *v, size_t idx) {
    if (!v || idx >= v->len) rs_panic(__FILE__, __LINE__, "index out of bounds");
    return v->strs[idx] ? v->strs[idx] : "";
}

void rs_vec_set_i64(RsVec *v, size_t idx, int64_t x) {
    if (!v || idx >= v->len) rs_panic(__FILE__, __LINE__, "index out of bounds");
    v->items[idx] = x;
}

void rs_vec_set_str(RsVec *v, size_t idx, const char *s) {
    if (!v || idx >= v->len) rs_panic(__FILE__, __LINE__, "index out of bounds");
    free(v->strs[idx]);
    v->strs[idx] = rs_strdup(s);
}

size_t rs_vec_len(const RsVec *v)      { return v ? v->len : 0; }
int    rs_vec_is_empty(const RsVec *v) { return (!v || v->len == 0) ? 1 : 0; }

void rs_vec_clear(RsVec *v) {
    if (!v) return;
    if (v->kind == 1 && v->strs) {
        for (size_t i = 0; i < v->len; i++) free(v->strs[i]);
    }
    v->len = 0;
}

int rs_vec_contains_i64(const RsVec *v, int64_t x) {
    if (!v || v->kind != 0) return 0;
    for (size_t i = 0; i < v->len; i++) if (v->items[i] == x) return 1;
    return 0;
}

int rs_vec_contains_str(const RsVec *v, const char *s) {
    if (!v || v->kind != 1 || !s) return 0;
    for (size_t i = 0; i < v->len; i++) if (v->strs[i] && strcmp(v->strs[i], s) == 0) return 1;
    return 0;
}

static int cmp_i64(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

void rs_vec_sort_i64(RsVec *v) {
    if (!v || v->kind != 0 || v->len < 2) return;
    qsort(v->items, v->len, sizeof(int64_t), cmp_i64);
}

void rs_vec_reverse_i64(RsVec *v) {
    if (!v || v->kind != 0 || v->len < 2) return;
    for (size_t i = 0; i < v->len / 2; i++) {
        int64_t t = v->items[i];
        v->items[i] = v->items[v->len - 1 - i];
        v->items[v->len - 1 - i] = t;
    }
}

int64_t rs_vec_sum_i64(const RsVec *v) {
    if (!v || v->kind != 0) return 0;
    int64_t s = 0;
    for (size_t i = 0; i < v->len; i++) s += v->items[i];
    return s;
}

RsString rs_vec_join(const RsVec *v, const char *sep) {
    RsString out = rs_string_new();
    if (!v) return out;
    if (!sep) sep = "";
    for (size_t i = 0; i < v->len; i++) {
        if (i > 0) rs_string_push_str(&out, sep);
        if (v->kind == 1) rs_string_push_str(&out, v->strs[i] ? v->strs[i] : "");
        else if (v->kind == 0) {
            char b[48]; snprintf(b, sizeof(b), "%lld", (long long)v->items[i]);
            rs_string_push_str(&out, b);
        } else {
            char b[64]; snprintf(b, sizeof(b), "%g", v->fvals[i]);
            rs_string_push_str(&out, b);
        }
    }
    return out;
}

RsString rs_vec_debug(const RsVec *v) {
    RsString out = rs_string_from("[");
    if (v) {
        for (size_t i = 0; i < v->len; i++) {
            if (i > 0) rs_string_push_str(&out, ", ");
            if (v->kind == 1) {
                rs_string_push(&out, '"');
                rs_string_push_str(&out, v->strs[i] ? v->strs[i] : "");
                rs_string_push(&out, '"');
            } else if (v->kind == 0) {
                char b[48]; snprintf(b, sizeof(b), "%lld", (long long)v->items[i]);
                rs_string_push_str(&out, b);
            } else {
                char b[64]; snprintf(b, sizeof(b), "%g", v->fvals[i]);
                rs_string_push_str(&out, b);
            }
        }
    }
    rs_string_push(&out, ']');
    return out;
}

/* ==================== RsHashMap ==================== */
static void rs_map_grow(RsHashMap *m, size_t need) {
    if (m->cap >= need) return;
    size_t nc = m->cap ? m->cap * 2 : 16;
    while (nc < need) nc *= 2;
    RsMapEntry *ne = (RsMapEntry *)realloc(m->entries, nc * sizeof(RsMapEntry));
    if (!ne) rs_panic(__FILE__, __LINE__, "out of memory");
    memset(ne + m->cap, 0, (nc - m->cap) * sizeof(RsMapEntry));
    m->entries = ne;
    m->cap = nc;
}

static int rs_map_find(const RsHashMap *m, const char *k) {
    if (!m || !k) return -1;
    for (size_t i = 0; i < m->cap; i++) {
        if (m->entries[i].used && m->entries[i].key && strcmp(m->entries[i].key, k) == 0)
            return (int)i;
    }
    return -1;
}

static int rs_map_slot(RsHashMap *m, const char *k) {
    int idx = rs_map_find(m, k);
    if (idx >= 0) return idx;
    for (size_t i = 0; i < m->cap; i++) {
        if (!m->entries[i].used) {
            m->entries[i].key = rs_strdup(k);
            m->entries[i].used = 1;
            m->len++;
            return (int)i;
        }
    }
    size_t old = m->cap;
    rs_map_grow(m, old + 16);
    m->entries[old].key = rs_strdup(k);
    m->entries[old].used = 1;
    m->len++;
    return (int)old;
}

RsHashMap rs_map_new(void) {
    RsHashMap m;
    m.entries = NULL; m.len = 0; m.cap = 0;
    rs_map_grow(&m, 16);
    return m;
}

void rs_map_drop(RsHashMap *m) {
    if (!m) return;
    for (size_t i = 0; i < m->cap; i++) {
        if (m->entries[i].used) {
            free(m->entries[i].key);
            free(m->entries[i].sval);
        }
    }
    free(m->entries);
    memset(m, 0, sizeof(*m));
}

void rs_map_insert_i64(RsHashMap *m, const char *k, int64_t v) {
    if (!m || !k) return;
    int i = rs_map_slot(m, k);
    free(m->entries[i].sval); m->entries[i].sval = NULL;
    m->entries[i].kind = 0; m->entries[i].ival = v;
}

void rs_map_insert_f64(RsHashMap *m, const char *k, double v) {
    if (!m || !k) return;
    int i = rs_map_slot(m, k);
    free(m->entries[i].sval); m->entries[i].sval = NULL;
    m->entries[i].kind = 2; m->entries[i].fval = v;
}

void rs_map_insert_str(RsHashMap *m, const char *k, const char *v) {
    if (!m || !k) return;
    int i = rs_map_slot(m, k);
    free(m->entries[i].sval);
    m->entries[i].kind = 1; m->entries[i].sval = rs_strdup(v);
}

RsOptI64 rs_map_get_i64(const RsHashMap *m, const char *k) {
    int i = rs_map_find(m, k);
    if (i < 0) return rs_opt_i64_none();
    return rs_opt_i64_some(m->entries[i].ival);
}

RsOptStr rs_map_get_str(const RsHashMap *m, const char *k) {
    int i = rs_map_find(m, k);
    if (i < 0 || !m->entries[i].sval) return rs_opt_str_none();
    return rs_opt_str_some(m->entries[i].sval);
}

int64_t rs_map_get_i64_or(const RsHashMap *m, const char *k, int64_t d) {
    int i = rs_map_find(m, k);
    return (i >= 0) ? m->entries[i].ival : d;
}

const char *rs_map_get_str_or(const RsHashMap *m, const char *k, const char *d) {
    int i = rs_map_find(m, k);
    return (i >= 0 && m->entries[i].sval) ? m->entries[i].sval : (d ? d : "");
}

int rs_map_contains_key(const RsHashMap *m, const char *k) { return rs_map_find(m, k) >= 0 ? 1 : 0; }

void rs_map_remove(RsHashMap *m, const char *k) {
    int i = rs_map_find(m, k);
    if (i < 0) return;
    free(m->entries[i].key); m->entries[i].key = NULL;
    free(m->entries[i].sval); m->entries[i].sval = NULL;
    m->entries[i].used = 0;
    if (m->len > 0) m->len--;
}

size_t rs_map_len(const RsHashMap *m)      { return m ? m->len : 0; }
int    rs_map_is_empty(const RsHashMap *m) { return (!m || m->len == 0) ? 1 : 0; }

void rs_map_clear(RsHashMap *m) {
    if (!m) return;
    for (size_t i = 0; i < m->cap; i++) {
        if (m->entries[i].used) {
            free(m->entries[i].key); m->entries[i].key = NULL;
            free(m->entries[i].sval); m->entries[i].sval = NULL;
            m->entries[i].used = 0;
        }
    }
    m->len = 0;
}

RsVec rs_map_keys(const RsHashMap *m) {
    RsVec v = rs_vec_new_str();
    if (!m) return v;
    for (size_t i = 0; i < m->cap; i++) {
        if (m->entries[i].used && m->entries[i].key) rs_vec_push_str(&v, m->entries[i].key);
    }
    return v;
}

/* ==================== Rust-style Formatter ==================== */
static void fmt_append(char *out, size_t cap, size_t *pos, const char *s) {
    if (!out || !s || *pos + 1 >= cap) return;
    size_t n = strlen(s);
    if (*pos + n >= cap) n = cap - *pos - 1;
    memcpy(out + *pos, s, n);
    *pos += n;
    out[*pos] = '\0';
}

static void fmt_one(char *out, size_t cap, size_t *pos, const char *spec, const RsFmtArg *a) {
    char tmp[128];
    int debug = 0, hex_lo = 0, hex_hi = 0, bin = 0, oct = 0;
    int zero_pad = 0, width = 0, prec = -1;
    const char *p = spec;
    if (*p == ':') {
        p++;
        if (*p == '?') { debug = 1; p++; }
        if (*p == '0') { zero_pad = 1; p++; }
        while (isdigit((unsigned char)*p)) { width = width * 10 + (*p - '0'); p++; }
        if (*p == '.') {
            p++; prec = 0;
            while (isdigit((unsigned char)*p)) { prec = prec * 10 + (*p - '0'); p++; }
        }
        if (*p == 'x') hex_lo = 1;
        else if (*p == 'X') hex_hi = 1;
        else if (*p == 'b') bin = 1;
        else if (*p == 'o') oct = 1;
        else if (*p == '?') debug = 1;
    }

    if (a->type == RS_FMT_I64 || a->type == RS_FMT_U64) {
        uint64_t uv = (a->type == RS_FMT_U64) ? a->uval : (uint64_t)a->ival;
        if (bin) {
            char bbuf[72]; int bi = 0;
            if (uv == 0) bbuf[bi++] = '0';
            else {
                char rev[72]; int ri = 0;
                while (uv) { rev[ri++] = (char)('0' + (uv & 1)); uv >>= 1; }
                while (ri > 0) bbuf[bi++] = rev[--ri];
            }
            bbuf[bi] = '\0';
            if (zero_pad && width > bi && width < 70) {
                char pbuf[72]; int pad = width - bi;
                memset(pbuf, '0', (size_t)pad);
                memcpy(pbuf + pad, bbuf, (size_t)bi + 1);
                fmt_append(out, cap, pos, pbuf);
            } else fmt_append(out, cap, pos, bbuf);
            return;
        }
        if (hex_lo || hex_hi) {
            char f[32];
            if (zero_pad && width > 0) snprintf(f, sizeof(f), "%%0%dll%c", width, hex_hi ? 'X' : 'x');
            else snprintf(f, sizeof(f), "%%ll%c", hex_hi ? 'X' : 'x');
            snprintf(tmp, sizeof(tmp), f, (unsigned long long)uv);
            fmt_append(out, cap, pos, tmp);
            return;
        }
        if (oct) {
            snprintf(tmp, sizeof(tmp), "%llo", (unsigned long long)uv);
            fmt_append(out, cap, pos, tmp);
            return;
        }
        if (zero_pad && width > 0) {
            char f[32]; snprintf(f, sizeof(f), "%%0%dlld", width);
            snprintf(tmp, sizeof(tmp), f, (long long)a->ival);
        } else if (a->type == RS_FMT_U64) {
            snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)a->uval);
        } else {
            snprintf(tmp, sizeof(tmp), "%lld", (long long)a->ival);
        }
        fmt_append(out, cap, pos, tmp);
    } else if (a->type == RS_FMT_F64) {
        if (prec >= 0) {
            char f[32]; snprintf(f, sizeof(f), "%%.%df", prec);
            snprintf(tmp, sizeof(tmp), f, a->fval);
        } else {
            snprintf(tmp, sizeof(tmp), "%g", a->fval);
        }
        fmt_append(out, cap, pos, tmp);
    } else if (a->type == RS_FMT_BOOL) {
        fmt_append(out, cap, pos, a->ival ? "true" : "false");
    } else if (a->type == RS_FMT_CHAR) {
        char cb[4] = { (char)(a->uval & 0xFFU), '\0', 0, 0 };
        if (debug) { fmt_append(out, cap, pos, "'"); fmt_append(out, cap, pos, cb); fmt_append(out, cap, pos, "'"); }
        else fmt_append(out, cap, pos, cb);
    } else if (a->type == RS_FMT_VEC) {
        RsString ds = rs_vec_debug(a->vval);
        fmt_append(out, cap, pos, ds.data);
        rs_string_drop(&ds);
    } else {
        if (debug) {
            fmt_append(out, cap, pos, "\"");
            fmt_append(out, cap, pos, a->sval ? a->sval : "");
            fmt_append(out, cap, pos, "\"");
        } else {
            fmt_append(out, cap, pos, a->sval ? a->sval : "");
        }
    }
}

int rs_fmt_buf(char *out, size_t cap, const char *fmt, int nargs, const RsFmtArg *args) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    if (!fmt) return 0;
    size_t pos = 0;
    int ai = 0;
    for (const char *p = fmt; *p; p++) {
        if (*p == '{' && p[1] == '{') {
            if (pos + 1 < cap) { out[pos++] = '{'; out[pos] = '\0'; }
            p++;
            continue;
        }
        if (*p == '}' && p[1] == '}') {
            if (pos + 1 < cap) { out[pos++] = '}'; out[pos] = '\0'; }
            p++;
            continue;
        }
        if (*p == '{') {
            const char *end = strchr(p + 1, '}');
            if (end) {
                char spec[32];
                size_t sl = (size_t)(end - (p + 1));
                if (sl >= sizeof(spec)) sl = sizeof(spec) - 1;
                memcpy(spec, p + 1, sl);
                spec[sl] = '\0';
                if (ai < nargs && args) fmt_one(out, cap, &pos, spec, &args[ai++]);
                p = end;
                continue;
            }
        }
        if (pos + 1 < cap) { out[pos++] = *p; out[pos] = '\0'; }
    }
    return (int)pos;
}

RsString rs_format(const char *fmt, int nargs, const RsFmtArg *args) {
    char buf[4096];
    rs_fmt_buf(buf, sizeof(buf), fmt, nargs, args);
    return rs_string_from(buf);
}

void rs_print(const char *fmt, int nargs, const RsFmtArg *args) {
    char buf[4096];
    rs_fmt_buf(buf, sizeof(buf), fmt, nargs, args);
    fputs(buf, stdout);
    fflush(stdout);
}

void rs_println(const char *fmt, int nargs, const RsFmtArg *args) {
    char buf[4096];
    rs_fmt_buf(buf, sizeof(buf), fmt, nargs, args);
    fputs(buf, stdout);
    fputc('\n', stdout);
    fflush(stdout);
}

void rs_eprint(const char *fmt, int nargs, const RsFmtArg *args) {
    char buf[4096];
    rs_fmt_buf(buf, sizeof(buf), fmt, nargs, args);
    fputs(buf, stderr);
    fflush(stderr);
}

void rs_eprintln(const char *fmt, int nargs, const RsFmtArg *args) {
    char buf[4096];
    rs_fmt_buf(buf, sizeof(buf), fmt, nargs, args);
    fputs(buf, stderr);
    fputc('\n', stderr);
    fflush(stderr);
}

/* ==================== std::fs ==================== */
RsResStr rs_fs_read_to_string(const char *path) {
    if (!path) return rs_res_str_err("null path");
    FILE *f = fopen(path, "rb");
    if (!f) return rs_res_str_err(strerror(errno));
    RsString out = rs_string_new();
    char buf[1024];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf) - 1, f)) > 0) {
        buf[n] = '\0';
        rs_string_push_str(&out, buf);
    }
    fclose(f);
    RsResStr r; r.is_ok = 1; r.ok = out; r.err = rs_string_new();
    return r;
}

RsResI64 rs_fs_write(const char *path, const char *content) {
    if (!path) return rs_res_i64_err("null path");
    FILE *f = fopen(path, "wb");
    if (!f) return rs_res_i64_err(strerror(errno));
    size_t len = content ? strlen(content) : 0;
    size_t w = len > 0 ? fwrite(content, 1, len, f) : 0;
    fclose(f);
    if (w != len) return rs_res_i64_err("short write");
    return rs_res_i64_ok((int64_t)w);
}

int rs_fs_exists(const char *path) {
    if (!path) return 0;
    struct stat st;
    return stat(path, &st) == 0 ? 1 : 0;
}

RsResI64 rs_fs_create_dir_all(const char *path) {
    if (!path || !*path) return rs_res_i64_err("empty path");
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0755);
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return rs_res_i64_err(strerror(errno));
    return rs_res_i64_ok(0);
}

RsResI64 rs_fs_remove_file(const char *path) {
    if (!path) return rs_res_i64_err("null path");
    if (unlink(path) != 0) return rs_res_i64_err(strerror(errno));
    return rs_res_i64_ok(0);
}

/* ==================== std::env ==================== */
void rs_env_init(int argc, char **argv) { g_argc = argc; g_argv = argv; }
int  rs_env_args_len(void) { return g_argc; }
RsString rs_env_arg(int idx) {
    if (idx >= 0 && idx < g_argc && g_argv && g_argv[idx]) return rs_string_from(g_argv[idx]);
    return rs_string_new();
}
RsOptStr rs_env_var(const char *name) {
    if (!name) return rs_opt_str_none();
    const char *v = getenv(name);
    return v ? rs_opt_str_some(v) : rs_opt_str_none();
}
void rs_env_set_var(const char *name, const char *val) {
    if (name && val) setenv(name, val, 1);
}
RsString rs_env_current_dir(void) {
    char b[512];
    if (getcwd(b, sizeof(b))) return rs_string_from(b);
    return rs_string_from(".");
}

/* ==================== std::process ==================== */
int  rs_process_run(const char *cmd) { return cmd ? system(cmd) : -1; }
void rs_process_exit(int code)       { exit(code); }

/* ==================== std::time & std::sync ==================== */
uint64_t rs_time_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

void rs_thread_sleep_ms(uint64_t ms) {
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000ULL);
    ts.tv_nsec = (long)((ms % 1000ULL) * 1000000ULL);
    nanosleep(&ts, NULL);
}

RsMutex rs_mutex_new(void) {
    pthread_mutex_t *pm = (pthread_mutex_t *)malloc(sizeof(pthread_mutex_t));
    if (pm) pthread_mutex_init(pm, NULL);
    RsMutex m = { pm };
    return m;
}
void rs_mutex_lock(RsMutex *m)   { if (m && m->handle) pthread_mutex_lock((pthread_mutex_t *)m->handle); }
void rs_mutex_unlock(RsMutex *m) { if (m && m->handle) pthread_mutex_unlock((pthread_mutex_t *)m->handle); }
void rs_mutex_drop(RsMutex *m) {
    if (m && m->handle) {
        pthread_mutex_destroy((pthread_mutex_t *)m->handle);
        free(m->handle);
        m->handle = NULL;
    }
}

/* ==================== std::net ==================== */
int rs_tcp_connect(const char *host, int port) {
    if (!host || port <= 0 || port > 65535) return -1;
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char pbuf[16]; snprintf(pbuf, sizeof(pbuf), "%d", port);
    if (getaddrinfo(host, pbuf, &hints, &res) != 0 || !res) return -1;
    int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd >= 0 && connect(fd, res->ai_addr, res->ai_addrlen) != 0) { close(fd); fd = -1; }
    freeaddrinfo(res);
    return fd;
}
int rs_tcp_write(int fd, const char *data, size_t len) {
    if (fd < 0 || !data) return -1;
    return (int)send(fd, data, len, 0);
}
RsString rs_tcp_read(int fd, size_t max_bytes) {
    if (fd < 0 || max_bytes == 0) return rs_string_new();
    if (max_bytes > 65536) max_bytes = 65536;
    char *buf = (char *)malloc(max_bytes + 1);
    if (!buf) return rs_string_new();
    ssize_t n = recv(fd, buf, max_bytes, 0);
    if (n <= 0) { free(buf); return rs_string_new(); }
    buf[n] = '\0';
    RsString s = rs_string_from(buf);
    free(buf);
    return s;
}
void rs_tcp_close(int fd) { if (fd >= 0) close(fd); }

/* ==================== Bundled Crate: arexx ==================== */
RsString rs_arexx_send(const char *port, const char *cmd) {
    if (!port || !cmd) return rs_string_from("ERR: missing args");
#ifdef __AMIGAOS68K_POSIX__
    char res[512]; res[0] = '\0';
    int rc = amiga_rexx_send(port, cmd, res, sizeof(res));
    if (rc == 0) return rs_string_from(res);
    char msg[128]; snprintf(msg, sizeof(msg), "RC=%d %s", rc, res);
    return rs_string_from(msg);
#else
    char msg[256]; snprintf(msg, sizeof(msg), "HOST-AREXX(%s): %s", port, cmd);
    return rs_string_from(msg);
#endif
}

RsString rs_arexx_exec(const char *script) {
    if (!script) return rs_string_from("ERR: missing script");
#ifdef __AMIGAOS68K_POSIX__
    char res[512]; res[0] = '\0';
    int is_file = rs_fs_exists(script);
    int rc = amiga_rexx_exec(script, is_file, "", res, sizeof(res));
    if (rc == 0) return rs_string_from(res);
    char msg[128]; snprintf(msg, sizeof(msg), "RC=%d %s", rc, res);
    return rs_string_from(msg);
#else
    return rs_string_from("HOST-AREXX-EXEC: OK");
#endif
}

RsString rs_arexx_ports(void) {
#ifdef __AMIGAOS68K_POSIX__
    char res[512]; res[0] = '\0';
    if (amiga_rexx_exec("SHOW('P')", 0, "", res, sizeof(res)) == 0 && res[0])
        return rs_string_from(res);
    return rs_string_from("REXX WORKBENCH RUSTIDE.1");
#else
    return rs_string_from("REXX WORKBENCH RUSTIDE.1 (host)");
#endif
}

/* ==================== Bundled Crate: amiga ==================== */
RsString rs_amiga_clip_read(void) {
#ifdef __AMIGAOS68K_POSIX__
    char buf[8192]; buf[0] = '\0';
    int n = amiga_clip_read(0, buf, sizeof(buf) - 1U);
    if (n > 0) { buf[n] = '\0'; return rs_string_from(buf); }
    return rs_string_new();
#else
    return rs_string_new();
#endif
}

int rs_amiga_clip_write(const char *text) {
    if (!text) return 0;
#ifdef __AMIGAOS68K_POSIX__
    return amiga_clip_write_ex(0, text, (unsigned long)strlen(text), 0U, "RustApp") >= 0 ? 1 : 0;
#else
    return 1;
#endif
}

RsString rs_amiga_sys_info(void) {
#ifdef __AMIGAOS68K_POSIX__
    amiga_mem_info_t mi; memset(&mi, 0, sizeof(mi));
    if (amiga_mem_query(&mi) == 0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "AmI x64 MC68060 | ExecFree=%luK Fast=%luK HMem=%lu/%luMiB",
                 (unsigned long)(mi.exec_free_bytes / 1024U),
                 (unsigned long)(mi.exec_fast_bytes / 1024U),
                 (unsigned long)mi.hmem_free_mib,
                 (unsigned long)mi.hmem_total_mib);
        return rs_string_from(buf);
    }
    return rs_string_from("AmI x64 MC68060 (Kickstart 3.1/3.2 compat)");
#else
    return rs_string_from("AmI x64 Rust Runtime (host x86_64)");
#endif
}

/* ==================== Bundled Crate: serde_json ==================== */
RsString rs_json_escape(const char *s) {
    RsString out = rs_string_new();
    if (!s) return out;
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') { rs_string_push(&out, '\\'); rs_string_push(&out, *s); }
        else if (*s == '\n') rs_string_push_str(&out, "\\n");
        else if (*s == '\r') rs_string_push_str(&out, "\\r");
        else if (*s == '\t') rs_string_push_str(&out, "\\t");
        else rs_string_push(&out, *s);
    }
    return out;
}

int rs_json_is_valid(const char *s) {
    if (!s) return 0;
    while (*s && isspace((unsigned char)*s)) s++;
    if (*s != '{' && *s != '[' && *s != '"') return 0;
    int depth = 0, in_str = 0, esc = 0;
    for (; *s; s++) {
        if (in_str) {
            if (esc) esc = 0;
            else if (*s == '\\') esc = 1;
            else if (*s == '"') in_str = 0;
        } else {
            if (*s == '"') in_str = 1;
            else if (*s == '{' || *s == '[') depth++;
            else if (*s == '}' || *s == ']') { depth--; if (depth < 0) return 0; }
        }
    }
    return (depth == 0 && !in_str) ? 1 : 0;
}

static const char *json_find_key_val(const char *json, const char *key) {
    if (!json || !key) return NULL;
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return NULL;
    p += strlen(pat);
    while (*p && (isspace((unsigned char)*p) || *p == ':')) p++;
    return p;
}

RsOptStr rs_json_get_str(const char *json, const char *key) {
    const char *p = json_find_key_val(json, key);
    if (!p || *p != '"') return rs_opt_str_none();
    p++;
    RsString out = rs_string_new();
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') rs_string_push(&out, '\n');
            else if (*p == 't') rs_string_push(&out, '\t');
            else rs_string_push(&out, *p);
        } else rs_string_push(&out, *p);
        p++;
    }
    RsOptStr o; o.is_some = 1; o.val = out; return o;
}

RsOptI64 rs_json_get_i64(const char *json, const char *key) {
    const char *p = json_find_key_val(json, key);
    if (!p || (!isdigit((unsigned char)*p) && *p != '-')) return rs_opt_i64_none();
    return rs_opt_i64_some((int64_t)strtoll(p, NULL, 10));
}

RsString rs_json_kv_str(const char *k, const char *v) {
    RsString esc = rs_json_escape(v);
    char b[1024];
    snprintf(b, sizeof(b), "{\"%s\":\"%s\"}", k ? k : "", esc.data ? esc.data : "");
    rs_string_drop(&esc);
    return rs_string_from(b);
}

RsString rs_json_kv_i64(const char *k, int64_t v) {
    char b[256];
    snprintf(b, sizeof(b), "{\"%s\":%lld}", k ? k : "", (long long)v);
    return rs_string_from(b);
}

/* ==================== Bundled Crate: rand ==================== */
void rs_rand_seed(uint64_t seed) { g_rng_state = seed ? seed : 0x9E3779B97F4A7C15ULL; }
uint64_t rs_rand_u64(void) {
    uint64_t x = g_rng_state;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    g_rng_state = x;
    return x * 0x2545F4914F6CDD1DULL;
}
int64_t rs_rand_range(int64_t lo, int64_t hi) {
    if (hi <= lo) return lo;
    uint64_t span = (uint64_t)(hi - lo);
    return lo + (int64_t)(rs_rand_u64() % span);
}
double rs_rand_f64(void) { return (double)(rs_rand_u64() >> 11) * (1.0 / 9007199254740992.0); }

/* ==================== Bundled Crate: sha2 & crc32 ==================== */
static const uint32_t g_sha_k[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static uint32_t ror32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

RsString rs_sha256_hex(const char *s) {
    if (!s) s = "";
    size_t len = strlen(s);
    uint32_t h[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    size_t padded = ((len + 9 + 63) / 64) * 64;
    uint8_t *buf = (uint8_t *)calloc(padded, 1);
    if (!buf) return rs_string_new();
    memcpy(buf, s, len);
    buf[len] = 0x80;
    uint64_t bits = (uint64_t)len * 8ULL;
    for (int i = 0; i < 8; i++) buf[padded - 1 - i] = (uint8_t)(bits >> (i * 8));
    for (size_t off = 0; off < padded; off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            w[i] = ((uint32_t)buf[off + i*4] << 24) | ((uint32_t)buf[off + i*4 + 1] << 16) |
                   ((uint32_t)buf[off + i*4 + 2] << 8) | buf[off + i*4 + 3];
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ror32(w[i-15], 7) ^ ror32(w[i-15], 18) ^ (w[i-15] >> 3);
            uint32_t s1 = ror32(w[i-2], 17) ^ ror32(w[i-2], 19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0], b=h[1], c=h[2], d=h[3], e=h[4], f=h[5], g=h[6], hh=h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = hh + S1 + ch + g_sha_k[i] + w[i];
            uint32_t S0 = ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }
    free(buf);
    char hex[65];
    for (int i = 0; i < 8; i++) snprintf(hex + i*8, 9, "%08x", h[i]);
    hex[64] = '\0';
    return rs_string_from(hex);
}

uint32_t rs_crc32(const char *s) {
    if (!s) return 0;
    uint32_t crc = 0xFFFFFFFFU;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        crc ^= *p;
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320U & (uint32_t)(-(int32_t)(crc & 1U)));
    }
    return ~crc;
}

/* ==================== Bundled Crate: regex ==================== */
int rs_regex_is_match(const char *pattern, const char *text) {
    if (!pattern || !text) return 0;
    regex_t re;
    if (regcomp(&re, pattern, REG_EXTENDED | REG_NOSUB) != 0) return 0;
    int ok = regexec(&re, text, 0, NULL, 0) == 0 ? 1 : 0;
    regfree(&re);
    return ok;
}

RsOptStr rs_regex_find(const char *pattern, const char *text) {
    if (!pattern || !text) return rs_opt_str_none();
    regex_t re;
    if (regcomp(&re, pattern, REG_EXTENDED) != 0) return rs_opt_str_none();
    regmatch_t m;
    RsOptStr out;
    if (regexec(&re, text, 1, &m, 0) == 0 && m.rm_so >= 0) {
        size_t n = (size_t)(m.rm_eo - m.rm_so);
        RsString s = rs_string_with_capacity(n + 1);
        memcpy(s.data, text + m.rm_so, n);
        s.data[n] = '\0'; s.len = n;
        out.is_some = 1; out.val = s;
    } else {
        out = rs_opt_str_none();
    }
    regfree(&re);
    return out;
}

/* ==================== Bundled Crate: chrono ==================== */
RsString rs_chrono_now_rfc3339(void) {
    time_t now = time(NULL);
    struct tm tm_utc;
    gmtime_r(&now, &tm_utc);
    char b[40];
    strftime(b, sizeof(b), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);
    return rs_string_from(b);
}
int64_t rs_chrono_timestamp(void) { return (int64_t)time(NULL); }

/* ==================== Bundled Crate: flate2 ==================== */
uint32_t rs_flate2_adler32(const char *s) {
    uint32_t a = 1, b = 0;
    if (!s) return 1;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        a = (a + *p) % 65521U;
        b = (b + a) % 65521U;
    }
    return (b << 16) | a;
}
uint32_t rs_flate2_crc32(const char *s) { return rs_crc32(s); }

/* ==================== Bundled Crate: clap ==================== */
int rs_clap_has_flag(const char *flag) {
    if (!flag || !g_argv) return 0;
    for (int i = 1; i < g_argc; i++) if (g_argv[i] && strcmp(g_argv[i], flag) == 0) return 1;
    return 0;
}
RsString rs_clap_opt(const char *flag, const char *def) {
    if (flag && g_argv) {
        size_t fl = strlen(flag);
        for (int i = 1; i < g_argc; i++) {
            if (!g_argv[i]) continue;
            if (strcmp(g_argv[i], flag) == 0 && i + 1 < g_argc) return rs_string_from(g_argv[i + 1]);
            if (strncmp(g_argv[i], flag, fl) == 0 && g_argv[i][fl] == '=') return rs_string_from(g_argv[i] + fl + 1);
        }
    }
    return rs_string_from(def ? def : "");
}
