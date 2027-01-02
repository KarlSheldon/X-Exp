/* Freestanding minimal libc shim for linking non-PIC m68k libmbedtls.a /
 * libmbedx509.a / libmbedcrypto.a directly into SYS:Libs/AmiSSL/amissl_v5.library.
 *
 * Does NOT include aminet_lib_common.h (memset/memcpy live in amissl_v5_lib.c).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

extern void *amissl_sys_alloc(unsigned long sz);
extern void  amissl_sys_free(void *p);
extern unsigned long amissl_dos_open(const char *path, long mode);
extern long amissl_dos_close(unsigned long fh);
extern long amissl_dos_read(unsigned long fh, void *buf, long len);
extern long amissl_dos_write(unsigned long fh, const void *buf, long len);
extern long amissl_dos_seek(unsigned long fh, long pos, long mode);
extern void amissl_dos_datestamp(unsigned long ds[3]);
extern void *memset(void *dst, int c, unsigned long n);
extern void *memcpy(void *dst, const void *src, unsigned long n);

/* ---------------- errno ---------------- */
static int g_shim_errno = 0;
int *__errno_location(void) { return &g_shim_errno; }

/* ---------------- Heap (Exec AllocVec/FreeVec with 8-byte size header) ---------------- */
void *malloc(size_t sz) {
    if (sz == 0) sz = 1;
    uint32_t *hdr = (uint32_t *)amissl_sys_alloc((unsigned long)(sz + 8U));
    if (!hdr) return NULL;
    hdr[0] = (uint32_t)sz;
    hdr[1] = 0x53534C35U; /* 'SSL5' */
    return (void *)(hdr + 2);
}

void *calloc(size_t nmemb, size_t sz) {
    size_t total = nmemb * sz;
    void *p = malloc(total);
    if (p && total) memset(p, 0, (unsigned long)total);
    return p;
}

void free(void *p) {
    if (!p) return;
    uint32_t *hdr = ((uint32_t *)p) - 2;
    if (hdr[1] != 0x53534C35U) return;
    hdr[1] = 0U;
    amissl_sys_free((void *)hdr);
}

void *realloc(void *p, size_t sz) {
    if (!p) return malloc(sz);
    if (sz == 0) { free(p); return NULL; }
    uint32_t *hdr = ((uint32_t *)p) - 2;
    size_t old_sz = (hdr[1] == 0x53534C35U) ? (size_t)hdr[0] : 0;
    void *np = malloc(sz);
    if (!np) return NULL;
    if (old_sz) memcpy(np, p, (unsigned long)(old_sz < sz ? old_sz : sz));
    free(p);
    return np;
}

/* ---------------- Memory & Strings ---------------- */
void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d == s || !n) return dst;
    if (d < s) { while (n--) *d++ = *s++; }
    else { d += n; s += n; while (n--) *--d = *--s; }
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *pa = (const unsigned char *)a;
    const unsigned char *pb = (const unsigned char *)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    }
    return 0;
}

void *memchr(const void *s, int c, size_t n) {
    const unsigned char *p = (const unsigned char *)s;
    unsigned char uc = (unsigned char)c;
    for (size_t i = 0; i < n; i++) if (p[i] == uc) return (void *)(p + i);
    return NULL;
}

void explicit_bzero(void *s, size_t n) {
    volatile unsigned char *p = (volatile unsigned char *)s;
    while (n--) *p++ = 0;
}

size_t strlen(const char *s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

size_t strnlen(const char *s, size_t maxlen) {
    size_t n = 0;
    if (!s) return 0;
    while (n < maxlen && s[n]) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char ca = (unsigned char)a[i], cb = (unsigned char)b[i];
        if (ca != cb) return (int)ca - (int)cb;
        if (!ca) return 0;
    }
    return 0;
}

char *strcpy(char *d, const char *s) {
    char *o = d;
    while ((*d++ = *s++) != '\0') {}
    return o;
}

char *strncpy(char *d, const char *s, size_t n) {
    size_t i = 0;
    for (; i < n && s[i]; i++) d[i] = s[i];
    for (; i < n; i++) d[i] = '\0';
    return d;
}

char *strchr(const char *s, int c) {
    char ch = (char)c;
    for (; *s; s++) if (*s == ch) return (char *)s;
    return ch == '\0' ? (char *)s : NULL;
}

char *strrchr(const char *s, int c) {
    const char *last = NULL;
    char ch = (char)c;
    for (; *s; s++) if (*s == ch) last = s;
    return ch == '\0' ? (char *)s : (char *)last;
}

char *strstr(const char *hay, const char *ndl) {
    if (!*ndl) return (char *)hay;
    size_t nl = strlen(ndl);
    for (; *hay; hay++) {
        if (*hay == *ndl && strncmp(hay, ndl, nl) == 0) return (char *)hay;
    }
    return NULL;
}

/* ---------------- Time & Entropy ---------------- */
static uint64_t g_rng_state = 0xA1B2C3D4E5F60718ULL;
static uint32_t g_rand_seed = 0x12345678U;

static uint64_t shim_xorshift64(void) {
    uint64_t x = g_rng_state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng_state = x;
    return x * 0x2545F4914F6CDD1DULL;
}

static void shim_reseed_from_clock(void) {
    unsigned long ds[3] = {0, 0, 0};
    amissl_dos_datestamp(ds);
    uint64_t mix = ((uint64_t)ds[0] << 32) ^ ((uint64_t)ds[1] << 16) ^ (uint64_t)ds[2];
    g_rng_state ^= mix ^ 0x9E3779B97F4A7C15ULL;
    if (g_rng_state == 0) g_rng_state = 0xD1B54A32D192ED03ULL;
}

int mbedtls_platform_entropy_poll(void *data, unsigned char *output, size_t len, size_t *olen) {
    (void)data;
    shim_reseed_from_clock();
    for (size_t i = 0; i < len; i += 8) {
        uint64_t r = shim_xorshift64();
        size_t take = (len - i) < 8 ? (len - i) : 8;
        for (size_t k = 0; k < take; k++) output[i + k] = (unsigned char)(r >> (k * 8));
    }
    if (olen) *olen = len;
    return 0;
}

long syscall(long num, ...) {
    (void)num;
    g_shim_errno = 38; /* ENOSYS */
    return -1;
}

int rand(void) {
    g_rand_seed = g_rand_seed * 1103515245U + 12345U;
    return (int)((g_rand_seed >> 16) & 0x7FFFU);
}

void srand(unsigned int s) { g_rand_seed = s; }

struct shim_timeval { long tv_sec; long tv_usec; };
struct shim_timespec { long tv_sec; long tv_nsec; };
struct shim_tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
    long tm_gmtoff;
    const char *tm_zone;
};

long time(long *tloc) {
    unsigned long ds[3] = {0, 0, 0};
    amissl_dos_datestamp(ds);
    /* Amiga epoch 1978-01-01 -> Unix epoch 1970-01-01 (+2922 days) */
    long sec = (long)((ds[0] + 2922UL) * 86400UL + ds[1] * 60UL + ds[2] / 50UL);
    if (tloc) *tloc = sec;
    return sec;
}

int gettimeofday(struct shim_timeval *tv, void *tz) {
    (void)tz;
    if (!tv) return -1;
    unsigned long ds[3] = {0, 0, 0};
    amissl_dos_datestamp(ds);
    tv->tv_sec = (long)((ds[0] + 2922UL) * 86400UL + ds[1] * 60UL + ds[2] / 50UL);
    tv->tv_usec = (long)((ds[2] % 50UL) * 20000UL);
    return 0;
}

int clock_gettime(int clk, struct shim_timespec *tp) {
    (void)clk;
    if (!tp) return -1;
    unsigned long ds[3] = {0, 0, 0};
    amissl_dos_datestamp(ds);
    tp->tv_sec = (long)((ds[0] + 2922UL) * 86400UL + ds[1] * 60UL + ds[2] / 50UL);
    tp->tv_nsec = (long)((ds[2] % 50UL) * 20000000UL);
    return 0;
}

static int is_leap(int y) { return ((y % 4 == 0) && (y % 100 != 0)) || (y % 400 == 0); }

struct shim_tm *gmtime_r(const long *timep, struct shim_tm *res) {
    if (!timep || !res) return NULL;
    memset(res, 0, sizeof(*res));
    long t = *timep;
    if (t < 0) t = 0;
    long days = t / 86400L;
    long rem = t % 86400L;
    res->tm_hour = (int)(rem / 3600L); rem %= 3600L;
    res->tm_min  = (int)(rem / 60L);
    res->tm_sec  = (int)(rem % 60L);
    res->tm_wday = (int)((days + 4L) % 7L);
    int y = 1970;
    while (days >= (is_leap(y) ? 366 : 365)) { days -= is_leap(y) ? 366 : 365; y++; }
    res->tm_year = y - 1900;
    res->tm_yday = (int)days;
    static const int md[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    int m = 0;
    for (; m < 12; m++) {
        int dim = md[m] + ((m == 1 && is_leap(y)) ? 1 : 0);
        if (days < dim) break;
        days -= dim;
    }
    res->tm_mon = m;
    res->tm_mday = (int)days + 1;
    res->tm_zone = "UTC";
    return res;
}

/* ---------------- Lightweight printf / snprintf ---------------- */
static void put_ch(char *buf, size_t sz, size_t *pos, char c) {
    if (*pos + 1 < sz && buf) buf[*pos] = c;
    (*pos)++;
}

int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap) {
    size_t pos = 0;
    if (!fmt) { if (buf && sz) buf[0] = '\0'; return 0; }
    for (const char *p = fmt; *p; p++) {
        if (*p != '%') { put_ch(buf, sz, &pos, *p); continue; }
        p++;
        int pad_zero = 0, width = 0, is_long = 0;
        if (*p == '-') p++;
        if (*p == '0') { pad_zero = 1; p++; }
        while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
        if (*p == 'l' || *p == 'z') { is_long = 1; p++; if (*p == 'l') p++; }
        char spec = *p;
        if (spec == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            while (*s) put_ch(buf, sz, &pos, *s++);
        } else if (spec == 'c') {
            put_ch(buf, sz, &pos, (char)va_arg(ap, int));
        } else if (spec == 'd' || spec == 'i' || spec == 'u' || spec == 'x' || spec == 'X' || spec == 'p') {
            unsigned long uv = 0;
            int neg = 0;
            if (spec == 'd' || spec == 'i') {
                long sv = is_long ? va_arg(ap, long) : (long)va_arg(ap, int);
                if (sv < 0) { neg = 1; uv = (unsigned long)(-(sv + 1)) + 1UL; }
                else uv = (unsigned long)sv;
            } else if (spec == 'p') {
                uv = (unsigned long)(uintptr_t)va_arg(ap, void *);
            } else {
                uv = is_long ? va_arg(ap, unsigned long) : (unsigned long)va_arg(ap, unsigned int);
            }
            unsigned long base = (spec == 'x' || spec == 'X' || spec == 'p') ? 16UL : 10UL;
            const char *digs = (spec == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
            char tmp[24]; int tn = 0;
            if (uv == 0) tmp[tn++] = '0';
            while (uv) { tmp[tn++] = digs[uv % base]; uv /= base; }
            if (neg) put_ch(buf, sz, &pos, '-');
            while (tn + neg < width) { put_ch(buf, sz, &pos, pad_zero ? '0' : ' '); width--; }
            while (tn > 0) put_ch(buf, sz, &pos, tmp[--tn]);
        } else {
            put_ch(buf, sz, &pos, spec);
        }
    }
    if (buf && sz) buf[(pos < sz) ? pos : (sz - 1)] = '\0';
    return (int)pos;
}

int snprintf(char *buf, size_t sz, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(buf, sz, fmt, ap);
    va_end(ap);
    return r;
}

int sprintf(char *buf, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(buf, 4096, fmt, ap);
    va_end(ap);
    return r;
}

extern int  amissl_dos_delete(const char *path);
extern int  amissl_dos_rename(const char *oldp, const char *newp);
extern int  amissl_dos_stat(const char *path, unsigned long *sz_out, int *is_dir_out);
extern long amissl_dos_puts(const char *s, long len);

int printf(const char *fmt, ...) {
    char buf[512];
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (r > 0) (void)amissl_dos_puts(buf, (long)(r < 511 ? r : 511));
    return r;
}
int puts(const char *s) {
    if (!s) return -1;
    long n = (long)strlen(s);
    if (n > 0) (void)amissl_dos_puts(s, n);
    (void)amissl_dos_puts("\n", 1);
    return (int)(n + 1);
}
int putchar(int c) {
    char ch = (char)c;
    (void)amissl_dos_puts(&ch, 1);
    return c;
}

/* ---------------- Stdio backed by dos.library (plus virtual /dev/urandom) ---------------- */
typedef struct {
    unsigned long fh;
    int is_urandom;
    int err;
    int eof;
} SHIM_FILE;

SHIM_FILE *fopen(const char *path, const char *mode) {
    if (!path || !mode) return NULL;
    if (strcmp(path, "/dev/urandom") == 0 || strcmp(path, "/dev/random") == 0) {
        SHIM_FILE *f = (SHIM_FILE *)malloc(sizeof(SHIM_FILE));
        if (!f) return NULL;
        f->fh = 0; f->is_urandom = 1; f->err = 0; f->eof = 0;
        return f;
    }
    long dmode = (mode[0] == 'w') ? 1006 : 1005; /* MODE_NEWFILE / MODE_OLDFILE */
    unsigned long fh = amissl_dos_open(path, dmode);
    if (!fh) return NULL;
    SHIM_FILE *f = (SHIM_FILE *)malloc(sizeof(SHIM_FILE));
    if (!f) { amissl_dos_close(fh); return NULL; }
    f->fh = fh; f->is_urandom = 0; f->err = 0; f->eof = 0;
    return f;
}

int fclose(SHIM_FILE *f) {
    if (!f) return -1;
    if (!f->is_urandom && f->fh) amissl_dos_close(f->fh);
    free(f);
    return 0;
}

size_t fread(void *ptr, size_t size, size_t nmemb, SHIM_FILE *f) {
    if (!f || !ptr || size == 0 || nmemb == 0) return 0;
    size_t want = size * nmemb;
    if (f->is_urandom) {
        size_t got = 0;
        mbedtls_platform_entropy_poll(NULL, (unsigned char *)ptr, want, &got);
        return got / size;
    }
    long n = amissl_dos_read(f->fh, ptr, (long)want);
    if (n <= 0) { if (n < 0) f->err = 1; else f->eof = 1; return 0; }
    return (size_t)n / size;
}

size_t fwrite(const void *ptr, size_t size, size_t nmemb, SHIM_FILE *f) {
    if (!f || f->is_urandom || !ptr || size == 0 || nmemb == 0) return 0;
    size_t want = size * nmemb;
    long n = amissl_dos_write(f->fh, ptr, (long)want);
    if (n < 0) { f->err = 1; return 0; }
    return (size_t)n / size;
}

int fseek(SHIM_FILE *f, long off, int whence) {
    if (!f || f->is_urandom) return -1;
    long dmode = (whence == 0) ? -1 : ((whence == 1) ? 0 : 1);
    return (amissl_dos_seek(f->fh, off, dmode) < 0) ? -1 : 0;
}

long ftell(SHIM_FILE *f) {
    if (!f || f->is_urandom) return -1;
    return amissl_dos_seek(f->fh, 0, 0);
}

char *fgets(char *s, int n, SHIM_FILE *f) {
    if (!s || n <= 1 || !f || f->is_urandom) return NULL;
    int i = 0;
    while (i + 1 < n) {
        char c = 0;
        long r = amissl_dos_read(f->fh, &c, 1);
        if (r <= 0) { if (i == 0) { f->eof = 1; return NULL; } break; }
        s[i++] = c;
        if (c == '\n') break;
    }
    s[i] = '\0';
    return s;
}

int ferror(SHIM_FILE *f) { return f ? f->err : 1; }
int feof(SHIM_FILE *f) { return f ? f->eof : 1; }
void setbuf(SHIM_FILE *f, char *buf) { (void)f; (void)buf; }
int remove(const char *path) { return amissl_dos_delete(path); }
int rename(const char *o, const char *n) { return amissl_dos_rename(o, n); }

/* ---------------- Minimal X.509 helpers (mbedtls_x509_crt_parse_cn_inet_pton / parse_path) ---------------- */
int inet_pton(int af, const char *src, void *dst) {
    if (!src || !dst) return 0;
    if (af == 2) { /* AF_INET */
        unsigned char *o = (unsigned char *)dst;
        const char *p = src;
        for (int i = 0; i < 4; i++) {
            if (*p < '0' || *p > '9') return 0;
            unsigned int v = 0;
            while (*p >= '0' && *p <= '9') { v = v * 10U + (unsigned int)(*p - '0'); if (v > 255U) return 0; p++; }
            o[i] = (unsigned char)v;
            if (i < 3) { if (*p != '.') return 0; p++; }
        }
        return (*p == '\0') ? 1 : 0;
    }
    return 0;
}
int amissl_is_heap_ptr(const void *p) {
    if (!p) return 0;
    const uint32_t *hdr = ((const uint32_t *)p) - 2;
    return hdr[1] == 0x53534C35U;
}

extern void *amissl_dos_opendir(const char *name);
extern void *amissl_dos_readdir(void *dir);
extern int   amissl_dos_closedir(void *dir);

void *opendir(const char *name) { return amissl_dos_opendir(name); }
void *readdir(void *dir) { return amissl_dos_readdir(dir); }
int   closedir(void *dir) { return amissl_dos_closedir(dir); }
int   stat(const char *path, void *st) {
    unsigned long sz = 0; int is_dir = 0;
    if (amissl_dos_stat(path, &sz, &is_dir) != 0) return -1;
    if (st) {
        unsigned long *w = (unsigned long *)st;
        w[0] = sz;
    }
    return 0;
}

