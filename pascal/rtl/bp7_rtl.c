/* Clean-room Borland Pascal 7.0 & Free Pascal dual-target MC68060 runtime library.
 * Compiled twice:
 *   -DBP7_TARGET_AMIGA : freestanding AmigaDOS Hunk (Exec/DOS LVOs + inline 68060 FPU)
 *   -DBP7_TARGET_POSIX : POSIX / glibc 2.39 ELF32 (+ libamiga_elf.a bridge)
 */
#include "bp7_rtl.h"

#ifdef BP7_TARGET_AMIGA
extern void *SysBase;
extern void *DOSBase;
extern unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14);
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/select.h>
#include <time.h>
#include <math.h>
#include <errno.h>
#include "amigaos68k/amiga_lvo.h"
#endif

int32_t  bp7_exit_code = 0;
int32_t  bp7_io_result = 0;
int32_t  bp7_dos_error_code = 0;
uint32_t bp7_halt_jb[13];
int32_t  bp7_halt_armed = 0;

static int32_t  g_argc = 0;
static char   **g_argv = NULL;
static uint32_t g_rng_state = 0x12345678U;
static int32_t  g_crt_x = 1;
static int32_t  g_crt_y = 1;
static uint32_t g_exc_top = 0;
static uint32_t g_def_exc_vmt = 0;

/* ==================== Low-level helpers ==================== */
static uint32_t c_strlen(const char *s) {
    if (!s) return 0;
    uint32_t n = 0;
    while (s[n]) n++;
    return n;
}

static void c_strcpy_n(char *d, const char *s, uint32_t cap) {
    if (!d || cap == 0) return;
    uint32_t i = 0;
    if (s) {
        while (s[i] && i + 1 < cap) { d[i] = s[i]; i++; }
    }
    d[i] = '\0';
}

void bp7_memcpy(void *d, const void *s, uint32_t n) {
    if (!d || !s || n == 0) return;
    uint8_t *dst = (uint8_t *)d;
    const uint8_t *src = (const uint8_t *)s;
    if (dst == src) return;
    if (dst < src || dst >= src + n) {
        for (uint32_t i = 0; i < n; i++) dst[i] = src[i];
    } else {
        for (uint32_t i = n; i > 0; i--) dst[i - 1] = src[i - 1];
    }
}

void bp7_fillchar(void *d, uint32_t n, uint8_t v) {
    if (!d || n == 0) return;
    uint8_t *dst = (uint8_t *)d;
    for (uint32_t i = 0; i < n; i++) dst[i] = v;
}

#ifdef BP7_TARGET_AMIGA
static uint32_t lvo_call0(void *base, long off) {
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    return (uint32_t)__amiga_lvo_call(base, off, r);
}

static uint32_t amiga_alloc_raw(uint32_t sz, uint32_t reqs) {
    if (!SysBase || sz == 0) return 0;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = sz;
    r[1] = reqs;
    return (uint32_t)__amiga_lvo_call(SysBase, -198, r);
}

static void amiga_free_raw(uint32_t ptr, uint32_t sz) {
    if (!SysBase || !ptr || sz == 0) return;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[9] = ptr; /* A1 */
    r[0] = sz;
    (void)__amiga_lvo_call(SysBase, -210, r);
}

static uint32_t amiga_dos_fh_out(void) {
    return DOSBase ? lvo_call0(DOSBase, -60) : 0;
}

static uint32_t amiga_dos_fh_in(void) {
    return DOSBase ? lvo_call0(DOSBase, -54) : 0;
}

static int32_t amiga_dos_write(uint32_t fh, const void *buf, uint32_t len) {
    if (!DOSBase || !buf || len == 0) return 0;
    if (!fh) fh = amiga_dos_fh_out();
    if (!fh) return 0;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = fh;
    r[2] = (unsigned long)(uintptr_t)buf;
    r[3] = len;
    return (int32_t)__amiga_lvo_call(DOSBase, -48, r);
}

static int32_t amiga_dos_read(uint32_t fh, void *buf, uint32_t len) {
    if (!DOSBase || !buf || len == 0) return 0;
    if (!fh) fh = amiga_dos_fh_in();
    if (!fh) return 0;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = fh;
    r[2] = (unsigned long)(uintptr_t)buf;
    r[3] = len;
    return (int32_t)__amiga_lvo_call(DOSBase, -42, r);
}

static uint32_t amiga_dos_open(const char *name, uint32_t mode) {
    if (!DOSBase || !name) return 0;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)name;
    r[2] = mode;
    return (uint32_t)__amiga_lvo_call(DOSBase, -30, r);
}

static void amiga_dos_close(uint32_t fh) {
    if (!DOSBase || !fh) return;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = fh;
    (void)__amiga_lvo_call(DOSBase, -36, r);
}

static int32_t amiga_dos_seek(uint32_t fh, int32_t pos, int32_t mode) {
    if (!DOSBase || !fh) return -1;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = fh;
    r[2] = (unsigned long)pos;
    r[3] = (unsigned long)mode;
    return (int32_t)__amiga_lvo_call(DOSBase, -66, r);
}

static void raw_write(bp7_file_t *f, const char *buf, uint32_t len) {
    if (!buf || len == 0) return;
    if (!f || !f->handle) {
        (void)amiga_dos_write(0, buf, len);
    } else {
        int32_t w = amiga_dos_write(f->handle, buf, len);
        if (w < 0) bp7_io_result = 101;
    }
}

static int32_t raw_read_byte(bp7_file_t *f, uint8_t *out) {
    uint32_t fh = (f && f->handle) ? f->handle : 0;
    int32_t n = amiga_dos_read(fh, out, 1);
    if (n <= 0) {
        if (f) f->eof_flag = 1;
        return 0;
    }
    return 1;
}
#else
static void raw_write(bp7_file_t *f, const char *buf, uint32_t len) {
    if (!buf || len == 0) return;
    if (!f || !f->handle) {
        (void)fwrite(buf, 1, len, stdout);
        fflush(stdout);
    } else {
        FILE *fp = (FILE *)(uintptr_t)f->handle;
        if (fwrite(buf, 1, len, fp) != len) bp7_io_result = 101;
    }
}

static int32_t raw_read_byte(bp7_file_t *f, uint8_t *out) {
    FILE *fp = (f && f->handle) ? (FILE *)(uintptr_t)f->handle : stdin;
    int c = fgetc(fp);
    if (c == EOF) {
        if (f) f->eof_flag = 1;
        return 0;
    }
    *out = (uint8_t)c;
    return 1;
}
#endif

/* ==================== Lifecycle & args ==================== */
void bp7_rtl_init(int32_t argc, char **argv) {
    g_argc = argc;
    g_argv = argv;
    bp7_exit_code = 0;
    bp7_io_result = 0;
    bp7_dos_error_code = 0;
    g_exc_top = 0;
#ifdef BP7_TARGET_POSIX
    (void)amiga_sysbase();
    g_rng_state ^= (uint32_t)time(NULL) ^ (uint32_t)getpid();
#endif
}

void bp7_rtl_done(void) {
#ifdef BP7_TARGET_POSIX
    fflush(stdout);
    fflush(stderr);
#endif
}

void bp7_halt(int32_t code) {
    bp7_exit_code = code;
    if (bp7_halt_armed) {
        bp7_longjmp(bp7_halt_jb, 1);
    }
#ifdef BP7_TARGET_POSIX
    bp7_rtl_done();
    exit(code);
#endif
}

int32_t bp7_param_count(void) {
    return (g_argc > 1) ? (g_argc - 1) : 0;
}

void bp7_param_str(int32_t idx, uint8_t *dst_sstr, uint32_t max_len) {
    if (idx < 0 || idx >= g_argc || !g_argv || !g_argv[idx]) {
        bp7_sstr_from_cstr(dst_sstr, max_len, "");
        return;
    }
    bp7_sstr_from_cstr(dst_sstr, max_len, g_argv[idx]);
}

/* ==================== Memory ==================== */
uint32_t bp7_alloc(uint32_t sz) {
    if (sz == 0) sz = 4;
#ifdef BP7_TARGET_AMIGA
    uint32_t tot = (sz + 15U) & ~7U;
    uint32_t raw = amiga_alloc_raw(tot, 0x00010001U); /* MEMF_PUBLIC | MEMF_CLEAR */
    if (!raw) return 0;
    uint32_t *hdr = (uint32_t *)(uintptr_t)raw;
    hdr[0] = tot;
    hdr[1] = 0x4250374DU;
    return raw + 8U;
#else
    void *p = calloc(1, sz);
    return (uint32_t)(uintptr_t)p;
#endif
}

uint32_t bp7_alloc_zero(uint32_t sz) {
    return bp7_alloc(sz);
}

void bp7_free(uint32_t ptr) {
    if (!ptr) return;
#ifdef BP7_TARGET_AMIGA
    uint32_t *hdr = (uint32_t *)(uintptr_t)(ptr - 8U);
    if (hdr[1] == 0x4250374DU && hdr[0] >= 8U) {
        uint32_t tot = hdr[0];
        hdr[1] = 0;
        amiga_free_raw(ptr - 8U, tot);
    }
#else
    free((void *)(uintptr_t)ptr);
#endif
}

uint32_t bp7_memavail(void) {
#ifdef BP7_TARGET_AMIGA
    return bp7_amiga_avail_mem(0);
#else
    return 64U * 1024U * 1024U;
#endif
}

uint32_t bp7_maxavail(void) {
#ifdef BP7_TARGET_AMIGA
    return bp7_amiga_avail_mem(0x00020000U); /* MEMF_LARGEST */
#else
    return 32U * 1024U * 1024U;
#endif
}

/* ==================== Number Formatting & Parsing ==================== */
static void fmt_uint_dec(uint32_t v, char *buf, int32_t *out_len) {
    char tmp[16];
    int n = 0;
    if (v == 0) {
        tmp[n++] = '0';
    } else {
        while (v > 0) {
            tmp[n++] = (char)('0' + (v % 10U));
            v /= 10U;
        }
    }
    for (int i = 0; i < n; i++) buf[i] = tmp[n - 1 - i];
    buf[n] = '\0';
    *out_len = n;
}

static void fmt_int_dec(int32_t v, char *buf, int32_t *out_len) {
    if (v < 0) {
        buf[0] = '-';
        int32_t n = 0;
        fmt_uint_dec(0U - (uint32_t)v, buf + 1, &n);
        *out_len = n + 1;
    } else {
        fmt_uint_dec((uint32_t)v, buf, out_len);
    }
}

static void fmt_double(double v, int32_t dec, char *buf, int32_t cap) {
    int pos = 0;
    if (cap <= 0) return;
    if (v != v) { c_strcpy_n(buf, "NaN", (uint32_t)cap); return; }
    if (v < 0.0) {
        if (pos + 1 < cap) buf[pos++] = '-';
        v = -v;
    }
    if (v > 1e18) {
        c_strcpy_n(buf, "Inf", (uint32_t)cap);
        return;
    }
    if (dec < 0) dec = 6;
    if (dec > 12) dec = 12;

    double mul = 1.0;
    for (int i = 0; i < dec; i++) mul *= 10.0;
    v += 0.5 / mul;

    double frac_d = 0.0;
    if (v < 1000000000.0) {
        int32_t whole = (int32_t)v;
        if (whole < 0) whole = 0;
        frac_d = v - (double)whole;
        char wtmp[16];
        int32_t wn = 0;
        fmt_uint_dec((uint32_t)whole, wtmp, &wn);
        for (int32_t i = 0; i < wn && pos + 1 < cap; i++) buf[pos++] = wtmp[i];
    } else {
        int32_t hi = (int32_t)(v / 1000000000.0);
        double rem = v - (double)hi * 1000000000.0;
        if (rem < 0.0) {
            hi--;
            rem += 1000000000.0;
        }
        int32_t lo = (int32_t)rem;
        if (lo >= 1000000000) {
            lo -= 1000000000;
            hi++;
        }
        if (lo < 0) lo = 0;
        frac_d = rem - (double)lo;

        char wtmp[16];
        int32_t wn = 0;
        fmt_uint_dec((uint32_t)hi, wtmp, &wn);
        for (int32_t i = 0; i < wn && pos + 1 < cap; i++) buf[pos++] = wtmp[i];

        char ltmp[10];
        uint32_t u = (uint32_t)lo;
        for (int i = 8; i >= 0; i--) {
            ltmp[i] = (char)('0' + (u % 10U));
            u /= 10U;
        }
        for (int i = 0; i < 9 && pos + 1 < cap; i++) buf[pos++] = ltmp[i];
    }

    if (dec > 0 && pos + 1 < cap) {
        buf[pos++] = '.';
        if (frac_d < 0.0) frac_d = 0.0;
        for (int i = 0; i < dec && pos + 1 < cap; i++) {
            frac_d *= 10.0;
            int32_t d = (int32_t)frac_d;
            if (d < 0) d = 0;
            if (d > 9) d = 9;
            buf[pos++] = (char)('0' + d);
            frac_d -= (double)d;
        }
    }
    buf[pos] = '\0';
}

static void write_padded(bp7_file_t *f, const char *s, uint32_t len, int32_t width) {
    if (width > (int32_t)len) {
        int32_t pad = width - (int32_t)len;
        char sp[32];
        for (int i = 0; i < 32; i++) sp[i] = ' ';
        while (pad > 0) {
            int32_t chunk = (pad > 32) ? 32 : pad;
            raw_write(f, sp, (uint32_t)chunk);
            pad -= chunk;
        }
    }
    raw_write(f, s, len);
}

/* ==================== Console & File I/O ==================== */
void bp7_write_cstr(bp7_file_t *f, const char *s, int32_t width) {
    if (!s) s = "";
    write_padded(f, s, c_strlen(s), width);
}

void bp7_write_sstr(bp7_file_t *f, const uint8_t *s, int32_t width) {
    if (!s) return;
    write_padded(f, (const char *)(s + 1), (uint32_t)s[0], width);
}

void bp7_write_astr(bp7_file_t *f, uint32_t h, int32_t width) {
    if (!h) { write_padded(f, "", 0, width); return; }
    uint32_t *hdr = (uint32_t *)(uintptr_t)h;
    write_padded(f, (const char *)(hdr + 2), hdr[0], width);
}

void bp7_write_char(bp7_file_t *f, uint8_t ch, int32_t width) {
    char c = (char)ch;
    write_padded(f, &c, 1, width);
}

void bp7_write_int(bp7_file_t *f, int32_t v, int32_t width) {
    char buf[24];
    int32_t n = 0;
    fmt_int_dec(v, buf, &n);
    write_padded(f, buf, (uint32_t)n, width);
}

void bp7_write_uint(bp7_file_t *f, uint32_t v, int32_t width) {
    char buf[24];
    int32_t n = 0;
    fmt_uint_dec(v, buf, &n);
    write_padded(f, buf, (uint32_t)n, width);
}

void bp7_write_bool(bp7_file_t *f, uint8_t b, int32_t width) {
    const char *s = b ? "TRUE" : "FALSE";
    write_padded(f, s, c_strlen(s), width);
}

void bp7_write_real(bp7_file_t *f, double v, int32_t width, int32_t dec) {
    char buf[64];
    fmt_double(v, dec, buf, (int32_t)sizeof(buf));
    write_padded(f, buf, c_strlen(buf), width);
}

void bp7_write_ln(bp7_file_t *f) {
    raw_write(f, "\n", 1);
}

static int is_ws(uint8_t c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

int32_t bp7_read_int(bp7_file_t *f) {
    uint8_t c = 0;
    while (raw_read_byte(f, &c) && is_ws(c)) {}
    int neg = 0;
    if (c == '-') { neg = 1; if (!raw_read_byte(f, &c)) return 0; }
    else if (c == '+') { if (!raw_read_byte(f, &c)) return 0; }
    int32_t v = 0;
    while (c >= '0' && c <= '9') {
        v = v * 10 + (int32_t)(c - '0');
        if (!raw_read_byte(f, &c)) break;
    }
    if (f) f->eoln_flag = (c == '\n');
    return neg ? -v : v;
}

double bp7_read_real(bp7_file_t *f) {
    char buf[64];
    int n = 0;
    uint8_t c = 0;
    while (raw_read_byte(f, &c) && is_ws(c)) {}
    while (n < 62 && !is_ws(c) && c != 0) {
        buf[n++] = (char)c;
        if (!raw_read_byte(f, &c)) break;
    }
    buf[n] = '\0';
    uint8_t tmp[68];
    bp7_sstr_from_cstr(tmp, 64, buf);
    double out = 0.0;
    int32_t code = 0;
    bp7_val_real(tmp, &out, &code);
    return out;
}

uint8_t bp7_read_char(bp7_file_t *f) {
    uint8_t c = 0;
    if (!raw_read_byte(f, &c)) return 0;
    if (f) f->eoln_flag = (c == '\n');
    return c;
}

void bp7_read_sstr(bp7_file_t *f, uint8_t *dst, uint32_t max_len) {
    if (!dst || max_len == 0) return;
    if (max_len > 255) max_len = 255;
    uint32_t n = 0;
    uint8_t c = 0;
    while (raw_read_byte(f, &c)) {
        if (c == '\n') { if (f) f->eoln_flag = 1; break; }
        if (c == '\r') continue;
        if (n < max_len) dst[++n] = c;
    }
    dst[0] = (uint8_t)n;
}

uint32_t bp7_read_astr(bp7_file_t *f) {
    uint32_t cap = 128, len = 0;
    char *buf = (char *)(uintptr_t)bp7_alloc(cap);
    if (!buf) return 0;
    uint8_t c = 0;
    while (raw_read_byte(f, &c)) {
        if (c == '\n') { if (f) f->eoln_flag = 1; break; }
        if (c == '\r') continue;
        if (len + 1 >= cap) {
            uint32_t nc = cap * 2;
            char *nb = (char *)(uintptr_t)bp7_alloc(nc);
            if (!nb) break;
            bp7_memcpy(nb, buf, len);
            bp7_free((uint32_t)(uintptr_t)buf);
            buf = nb;
            cap = nc;
        }
        buf[len++] = (char)c;
    }
    buf[len] = '\0';
    uint32_t h = bp7_astr_from_cstr(buf);
    bp7_free((uint32_t)(uintptr_t)buf);
    return h;
}

void bp7_read_ln(bp7_file_t *f) {
    if (f && f->eoln_flag) { f->eoln_flag = 0; return; }
    uint8_t c = 0;
    while (raw_read_byte(f, &c)) {
        if (c == '\n') break;
    }
}

void bp7_assign_cstr(bp7_file_t *f, const char *name) {
    if (!f) return;
    bp7_fillchar(f, (uint32_t)sizeof(*f), 0);
    c_strcpy_n(f->name, name, (uint32_t)sizeof(f->name));
}

void bp7_assign(bp7_file_t *f, const uint8_t *name_sstr) {
    if (!f) return;
    char tmp[256];
    bp7_sstr_to_cstr(name_sstr, tmp, sizeof(tmp));
    bp7_assign_cstr(f, tmp);
}

void bp7_reset(bp7_file_t *f, uint32_t rec_sz) {
    if (!f) { bp7_io_result = 103; return; }
    f->rec_size = rec_sz ? rec_sz : 1;
    f->eof_flag = 0;
    f->eoln_flag = 0;
    bp7_io_result = 0;
#ifdef BP7_TARGET_AMIGA
    uint32_t fh = amiga_dos_open(f->name, 1005U); /* MODE_OLDFILE */
    if (!fh) { bp7_io_result = 2; f->mode = 0; f->handle = 0; return; }
    f->handle = fh;
    f->mode = 1;
#else
    FILE *fp = fopen(f->name, "rb+");
    if (!fp) fp = fopen(f->name, "rb");
    if (!fp) { bp7_io_result = 2; f->mode = 0; f->handle = 0; return; }
    f->handle = (uint32_t)(uintptr_t)fp;
    f->mode = 3;
#endif
}

void bp7_rewrite(bp7_file_t *f, uint32_t rec_sz) {
    if (!f) { bp7_io_result = 103; return; }
    f->rec_size = rec_sz ? rec_sz : 1;
    f->eof_flag = 0;
    f->eoln_flag = 0;
    bp7_io_result = 0;
#ifdef BP7_TARGET_AMIGA
    uint32_t fh = amiga_dos_open(f->name, 1006U); /* MODE_NEWFILE */
    if (!fh) { bp7_io_result = 3; f->mode = 0; f->handle = 0; return; }
    f->handle = fh;
    f->mode = 2;
#else
    FILE *fp = fopen(f->name, "wb+");
    if (!fp) { bp7_io_result = 3; f->mode = 0; f->handle = 0; return; }
    f->handle = (uint32_t)(uintptr_t)fp;
    f->mode = 2;
#endif
}

void bp7_append(bp7_file_t *f) {
    if (!f) { bp7_io_result = 103; return; }
    f->rec_size = 1;
    f->eof_flag = 0;
    bp7_io_result = 0;
#ifdef BP7_TARGET_AMIGA
    uint32_t fh = amiga_dos_open(f->name, 1004U); /* MODE_READWRITE */
    if (!fh) fh = amiga_dos_open(f->name, 1006U);
    if (!fh) { bp7_io_result = 2; f->mode = 0; f->handle = 0; return; }
    (void)amiga_dos_seek(fh, 0, 1); /* OFFSET_END */
    f->handle = fh;
    f->mode = 4;
#else
    FILE *fp = fopen(f->name, "ab");
    if (!fp) { bp7_io_result = 2; f->mode = 0; f->handle = 0; return; }
    f->handle = (uint32_t)(uintptr_t)fp;
    f->mode = 4;
#endif
}

void bp7_close(bp7_file_t *f) {
    if (!f || !f->handle) return;
#ifdef BP7_TARGET_AMIGA
    amiga_dos_close(f->handle);
#else
    fclose((FILE *)(uintptr_t)f->handle);
#endif
    f->handle = 0;
    f->mode = 0;
}

uint8_t bp7_eof(bp7_file_t *f) {
    if (!f) return 1;
    if (!f->handle) return 1;
    if (f->eof_flag) return 1;
#ifdef BP7_TARGET_AMIGA
    int32_t cur = amiga_dos_seek(f->handle, 0, 0);
    int32_t end = amiga_dos_seek(f->handle, 0, 1);
    (void)amiga_dos_seek(f->handle, cur, -1);
    if (cur >= 0 && end >= 0 && cur >= end) return 1;
    return 0;
#else
    FILE *fp = (FILE *)(uintptr_t)f->handle;
    if (feof(fp)) return 1;
    int c = fgetc(fp);
    if (c == EOF) { f->eof_flag = 1; return 1; }
    ungetc(c, fp);
    return 0;
#endif
}

uint8_t bp7_eoln(bp7_file_t *f) {
    if (!f) return 1;
    return f->eoln_flag ? 1 : 0;
}

int32_t bp7_ioresult(void) {
    int32_t r = bp7_io_result;
    bp7_io_result = 0;
    return r;
}

void bp7_blockread(bp7_file_t *f, void *buf, uint32_t count, int32_t *out_read) {
    if (out_read) *out_read = 0;
    if (!f || !f->handle || !buf) { bp7_io_result = 103; return; }
    uint32_t rsz = f->rec_size ? f->rec_size : 1;
#ifdef BP7_TARGET_AMIGA
    uint32_t bytes = count * rsz;
    int32_t got = amiga_dos_read(f->handle, buf, bytes);
    if (got < 0) { bp7_io_result = 100; got = 0; }
    if ((uint32_t)got < bytes) f->eof_flag = 1;
    if (out_read) *out_read = got / (int32_t)rsz;
#else
    size_t got = fread(buf, rsz, count, (FILE *)(uintptr_t)f->handle);
    if (got < count) f->eof_flag = 1;
    if (out_read) *out_read = (int32_t)got;
#endif
}

void bp7_blockwrite(bp7_file_t *f, const void *buf, uint32_t count, int32_t *out_written) {
    if (out_written) *out_written = 0;
    if (!f || !f->handle || !buf) { bp7_io_result = 103; return; }
    uint32_t rsz = f->rec_size ? f->rec_size : 1;
#ifdef BP7_TARGET_AMIGA
    uint32_t bytes = count * rsz;
    int32_t wr = amiga_dos_write(f->handle, buf, bytes);
    if (wr < 0) { bp7_io_result = 101; wr = 0; }
    if (out_written) *out_written = wr / (int32_t)rsz;
#else
    size_t wr = fwrite(buf, rsz, count, (FILE *)(uintptr_t)f->handle);
    if (out_written) *out_written = (int32_t)wr;
#endif
}

int32_t bp7_filesize(bp7_file_t *f) {
    if (!f || !f->handle) return 0;
    uint32_t rsz = f->rec_size ? f->rec_size : 1;
#ifdef BP7_TARGET_AMIGA
    int32_t cur = amiga_dos_seek(f->handle, 0, 0);
    int32_t end = amiga_dos_seek(f->handle, 0, 1);
    (void)amiga_dos_seek(f->handle, cur, -1);
    return (end > 0) ? (end / (int32_t)rsz) : 0;
#else
    FILE *fp = (FILE *)(uintptr_t)f->handle;
    long cur = ftell(fp);
    fseek(fp, 0, SEEK_END);
    long end = ftell(fp);
    fseek(fp, cur, SEEK_SET);
    return (end > 0) ? (int32_t)(end / (long)rsz) : 0;
#endif
}

int32_t bp7_filepos(bp7_file_t *f) {
    if (!f || !f->handle) return 0;
    uint32_t rsz = f->rec_size ? f->rec_size : 1;
#ifdef BP7_TARGET_AMIGA
    int32_t cur = amiga_dos_seek(f->handle, 0, 0);
    return (cur > 0) ? (cur / (int32_t)rsz) : 0;
#else
    long cur = ftell((FILE *)(uintptr_t)f->handle);
    return (cur > 0) ? (int32_t)(cur / (long)rsz) : 0;
#endif
}

void bp7_seek(bp7_file_t *f, int32_t pos) {
    if (!f || !f->handle) return;
    uint32_t rsz = f->rec_size ? f->rec_size : 1;
#ifdef BP7_TARGET_AMIGA
    (void)amiga_dos_seek(f->handle, pos * (int32_t)rsz, -1);
#else
    (void)fseek((FILE *)(uintptr_t)f->handle, (long)pos * (long)rsz, SEEK_SET);
#endif
    f->eof_flag = 0;
}

void bp7_erase(bp7_file_t *f) {
    if (!f) return;
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)f->name;
    if (!__amiga_lvo_call(DOSBase, -72, r)) bp7_io_result = 2;
#else
    if (unlink(f->name) != 0) bp7_io_result = 2;
#endif
}

void bp7_rename(bp7_file_t *f, const uint8_t *new_sstr) {
    if (!f) return;
    char nn[256];
    bp7_sstr_to_cstr(new_sstr, nn, sizeof(nn));
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)f->name;
    r[2] = (unsigned long)(uintptr_t)nn;
    if (!__amiga_lvo_call(DOSBase, -78, r)) bp7_io_result = 2;
#else
    if (rename(f->name, nn) != 0) bp7_io_result = 2;
#endif
    c_strcpy_n(f->name, nn, sizeof(f->name));
}

void bp7_mkdir(const uint8_t *path_sstr) {
    char p[256];
    bp7_sstr_to_cstr(path_sstr, p, sizeof(p));
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)p;
    uint32_t lk = (uint32_t)__amiga_lvo_call(DOSBase, -120, r);
    if (lk) {
        for (int i = 0; i < 14; i++) r[i] = 0;
        r[1] = lk;
        (void)__amiga_lvo_call(DOSBase, -90, r);
    } else bp7_io_result = 3;
#else
    if (mkdir(p, 0755) != 0) bp7_io_result = 3;
#endif
}

void bp7_rmdir(const uint8_t *path_sstr) {
    char p[256];
    bp7_sstr_to_cstr(path_sstr, p, sizeof(p));
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)p;
    if (!__amiga_lvo_call(DOSBase, -72, r)) bp7_io_result = 3;
#else
    if (rmdir(p) != 0) bp7_io_result = 3;
#endif
}

void bp7_chdir(const uint8_t *path_sstr) {
    char p[256];
    bp7_sstr_to_cstr(path_sstr, p, sizeof(p));
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)p;
    r[2] = (unsigned long)-2L; /* ACCESS_READ */
    uint32_t lk = (uint32_t)__amiga_lvo_call(DOSBase, -84, r);
    if (lk) {
        for (int i = 0; i < 14; i++) r[i] = 0;
        r[1] = lk;
        (void)__amiga_lvo_call(DOSBase, -126, r);
    } else bp7_io_result = 3;
#else
    if (chdir(p) != 0) bp7_io_result = 3;
#endif
}

void bp7_getdir(uint8_t drv, uint8_t *dst_sstr, uint32_t max_len) {
    (void)drv;
    char buf[256];
    buf[0] = '\0';
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)buf;
    r[2] = sizeof(buf);
    (void)__amiga_lvo_call(DOSBase, -564, r);
#else
    if (!getcwd(buf, sizeof(buf))) buf[0] = '\0';
#endif
    bp7_sstr_from_cstr(dst_sstr, max_len, buf);
}

uint8_t bp7_file_exists_cstr(const char *path) {
    if (!path || !path[0]) return 0;
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)path;
    r[2] = (unsigned long)-2L;
    uint32_t lk = (uint32_t)__amiga_lvo_call(DOSBase, -84, r);
    if (!lk) return 0;
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = lk;
    (void)__amiga_lvo_call(DOSBase, -90, r);
    return 1;
#else
    struct stat st;
    return (stat(path, &st) == 0 && S_ISREG(st.st_mode)) ? 1 : 0;
#endif
}

uint8_t bp7_file_exists(const uint8_t *s) {
    char p[256];
    bp7_sstr_to_cstr(s, p, sizeof(p));
    return bp7_file_exists_cstr(p);
}

uint8_t bp7_dir_exists_cstr(const char *path) {
    if (!path || !path[0]) return 0;
#ifdef BP7_TARGET_AMIGA
    return bp7_file_exists_cstr(path);
#else
    struct stat st;
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
#endif
}

uint8_t bp7_dir_exists(const uint8_t *s) {
    char p[256];
    bp7_sstr_to_cstr(s, p, sizeof(p));
    return bp7_dir_exists_cstr(p);
}

/* ==================== ShortString ==================== */
void bp7_sstr_copy(uint8_t *dst, uint32_t max_len, const uint8_t *src) {
    if (!dst) return;
    if (max_len > 255) max_len = 255;
    if (!src) { dst[0] = 0; return; }
    uint32_t n = src[0];
    if (n > max_len) n = max_len;
    bp7_memcpy(dst + 1, src + 1, n);
    dst[0] = (uint8_t)n;
}

void bp7_sstr_from_cstr(uint8_t *dst, uint32_t max_len, const char *src) {
    if (!dst) return;
    if (max_len > 255) max_len = 255;
    uint32_t n = 0;
    if (src) {
        while (src[n] && n < max_len) {
            dst[n + 1] = (uint8_t)src[n];
            n++;
        }
    }
    dst[0] = (uint8_t)n;
}

void bp7_sstr_from_char(uint8_t *dst, uint32_t max_len, uint8_t ch) {
    if (!dst || max_len == 0) { if (dst) dst[0] = 0; return; }
    dst[0] = 1;
    dst[1] = ch;
}

void bp7_sstr_to_cstr(const uint8_t *src, char *dst, uint32_t cap) {
    if (!dst || cap == 0) return;
    uint32_t n = src ? src[0] : 0;
    if (n >= cap) n = cap - 1;
    for (uint32_t i = 0; i < n; i++) dst[i] = (char)src[i + 1];
    dst[n] = '\0';
}

void bp7_sstr_concat(uint8_t *dst, uint32_t max_len, const uint8_t *a, const uint8_t *b) {
    uint8_t tmp[256];
    if (max_len > 255) max_len = 255;
    uint32_t al = a ? a[0] : 0;
    uint32_t bl = b ? b[0] : 0;
    if (al > max_len) al = max_len;
    if (al + bl > max_len) bl = max_len - al;
    for (uint32_t i = 0; i < al; i++) tmp[i + 1] = a[i + 1];
    for (uint32_t i = 0; i < bl; i++) tmp[al + i + 1] = b[i + 1];
    tmp[0] = (uint8_t)(al + bl);
    bp7_memcpy(dst, tmp, al + bl + 1);
}

int32_t bp7_sstr_cmp(const uint8_t *a, const uint8_t *b) {
    uint32_t al = a ? a[0] : 0;
    uint32_t bl = b ? b[0] : 0;
    uint32_t m = (al < bl) ? al : bl;
    for (uint32_t i = 0; i < m; i++) {
        if (a[i + 1] != b[i + 1]) return (int32_t)a[i + 1] - (int32_t)b[i + 1];
    }
    return (int32_t)al - (int32_t)bl;
}

void bp7_sstr_sub(uint8_t *dst, uint32_t max_len, const uint8_t *src, int32_t idx, int32_t cnt) {
    uint8_t tmp[256];
    if (max_len > 255) max_len = 255;
    if (!src || cnt <= 0) { if (dst) dst[0] = 0; return; }
    if (idx < 1) idx = 1;
    int32_t sl = (int32_t)src[0];
    if (idx > sl) { if (dst) dst[0] = 0; return; }
    if (idx - 1 + cnt > sl) cnt = sl - (idx - 1);
    if ((uint32_t)cnt > max_len) cnt = (int32_t)max_len;
    for (int32_t i = 0; i < cnt; i++) tmp[i + 1] = src[idx + i];
    tmp[0] = (uint8_t)cnt;
    bp7_memcpy(dst, tmp, (uint32_t)cnt + 1);
}

int32_t bp7_sstr_pos(const uint8_t *sub, const uint8_t *s) {
    if (!sub || !s || sub[0] == 0) return 0;
    uint32_t ul = sub[0], sl = s[0];
    if (ul > sl) return 0;
    for (uint32_t i = 0; i + ul <= sl; i++) {
        uint32_t k = 0;
        while (k < ul && s[i + k + 1] == sub[k + 1]) k++;
        if (k == ul) return (int32_t)(i + 1);
    }
    return 0;
}

void bp7_sstr_delete(uint8_t *s, int32_t idx, int32_t cnt) {
    if (!s || cnt <= 0) return;
    if (idx < 1) idx = 1;
    int32_t sl = (int32_t)s[0];
    if (idx > sl) return;
    if (idx - 1 + cnt > sl) cnt = sl - (idx - 1);
    for (int32_t i = idx; i + cnt <= sl; i++) s[i] = s[i + cnt];
    s[0] = (uint8_t)(sl - cnt);
}

void bp7_sstr_insert(const uint8_t *ins, uint8_t *s, uint32_t max_len, int32_t idx) {
    if (!ins || !s) return;
    if (max_len > 255) max_len = 255;
    uint8_t tmp[256];
    int32_t sl = s[0], il = ins[0];
    if (idx < 1) idx = 1;
    if (idx > sl + 1) idx = sl + 1;
    int32_t o = 0;
    for (int32_t i = 1; i < idx && (uint32_t)o < max_len; i++) tmp[++o] = s[i];
    for (int32_t i = 1; i <= il && (uint32_t)o < max_len; i++) tmp[++o] = ins[i];
    for (int32_t i = idx; i <= sl && (uint32_t)o < max_len; i++) tmp[++o] = s[i];
    tmp[0] = (uint8_t)o;
    bp7_memcpy(s, tmp, (uint32_t)o + 1);
}

void bp7_str_int(int32_t val, int32_t width, uint8_t *dst, uint32_t max_len) {
    char num[24], out[256];
    int32_t n = 0;
    fmt_int_dec(val, num, &n);
    int32_t pad = (width > n) ? (width - n) : 0;
    int32_t o = 0;
    while (pad-- > 0 && o < 250) out[o++] = ' ';
    for (int32_t i = 0; i < n && o < 254; i++) out[o++] = num[i];
    out[o] = '\0';
    bp7_sstr_from_cstr(dst, max_len, out);
}

void bp7_str_real(double val, int32_t width, int32_t dec, uint8_t *dst, uint32_t max_len) {
    char num[64], out[256];
    fmt_double(val, dec, num, (int32_t)sizeof(num));
    int32_t n = (int32_t)c_strlen(num);
    int32_t pad = (width > n) ? (width - n) : 0;
    int32_t o = 0;
    while (pad-- > 0 && o < 250) out[o++] = ' ';
    for (int32_t i = 0; i < n && o < 254; i++) out[o++] = num[i];
    out[o] = '\0';
    bp7_sstr_from_cstr(dst, max_len, out);
}

void bp7_val_int(const uint8_t *s, int32_t *out_val, int32_t *out_code) {
    if (!s || s[0] == 0) { if (out_val) *out_val = 0; if (out_code) *out_code = 1; return; }
    uint32_t i = 1, sl = s[0];
    while (i <= sl && (s[i] == ' ' || s[i] == '\t')) i++;
    int neg = 0;
    if (i <= sl && (s[i] == '-' || s[i] == '+')) { neg = (s[i] == '-'); i++; }
    if (i > sl || s[i] < '0' || s[i] > '9') { if (out_val) *out_val = 0; if (out_code) *out_code = (int32_t)i; return; }
    int32_t v = 0;
    while (i <= sl && s[i] >= '0' && s[i] <= '9') {
        v = v * 10 + (int32_t)(s[i] - '0');
        i++;
    }
    if (out_val) *out_val = neg ? -v : v;
    if (out_code) *out_code = (i > sl) ? 0 : (int32_t)i;
}

void bp7_val_real(const uint8_t *s, double *out_val, int32_t *out_code) {
    if (!s || s[0] == 0) { if (out_val) *out_val = 0.0; if (out_code) *out_code = 1; return; }
    uint32_t i = 1, sl = s[0];
    while (i <= sl && (s[i] == ' ' || s[i] == '\t')) i++;
    int neg = 0;
    if (i <= sl && (s[i] == '-' || s[i] == '+')) { neg = (s[i] == '-'); i++; }
    double v = 0.0;
    int got = 0;
    while (i <= sl && s[i] >= '0' && s[i] <= '9') { v = v * 10.0 + (double)(s[i] - '0'); i++; got = 1; }
    if (i <= sl && s[i] == '.') {
        i++;
        double f = 0.1;
        while (i <= sl && s[i] >= '0' && s[i] <= '9') { v += (double)(s[i] - '0') * f; f *= 0.1; i++; got = 1; }
    }
    if (!got) { if (out_val) *out_val = 0.0; if (out_code) *out_code = (int32_t)i; return; }
    if (out_val) *out_val = neg ? -v : v;
    if (out_code) *out_code = (i > sl) ? 0 : (int32_t)i;
}

uint8_t bp7_upcase(uint8_t ch) {
    return (ch >= 'a' && ch <= 'z') ? (uint8_t)(ch - 32) : ch;
}

void bp7_sstr_upper(uint8_t *dst, uint32_t max_len, const uint8_t *src) {
    bp7_sstr_copy(dst, max_len, src);
    for (uint32_t i = 1; i <= dst[0]; i++) dst[i] = bp7_upcase(dst[i]);
}

void bp7_sstr_lower(uint8_t *dst, uint32_t max_len, const uint8_t *src) {
    bp7_sstr_copy(dst, max_len, src);
    for (uint32_t i = 1; i <= dst[0]; i++) {
        if (dst[i] >= 'A' && dst[i] <= 'Z') dst[i] = (uint8_t)(dst[i] + 32);
    }
}

void bp7_sstr_trim(uint8_t *dst, uint32_t max_len, const uint8_t *src) {
    if (!src) { if (dst) dst[0] = 0; return; }
    uint32_t l = 1, r = src[0];
    while (l <= r && (src[l] == ' ' || src[l] == '\t' || src[l] == '\r' || src[l] == '\n')) l++;
    while (r >= l && (src[r] == ' ' || src[r] == '\t' || src[r] == '\r' || src[r] == '\n')) r--;
    if (r < l) { dst[0] = 0; return; }
    uint32_t n = r - l + 1;
    if (n > max_len) n = max_len;
    if (n > 255) n = 255;
    bp7_memcpy(dst + 1, src + l, n);
    dst[0] = (uint8_t)n;
}

/* ==================== AnsiString ==================== */
static uint32_t astr_alloc_len(const char *src, uint32_t len) {
    if (len == 0) return 0;
    uint32_t cap = len + 1;
    uint32_t h = bp7_alloc(8U + cap);
    if (!h) return 0;
    uint32_t *hdr = (uint32_t *)(uintptr_t)h;
    hdr[0] = len;
    hdr[1] = cap;
    char *d = (char *)(hdr + 2);
    if (src) bp7_memcpy(d, src, len);
    d[len] = '\0';
    return h;
}

uint32_t bp7_astr_from_cstr(const char *s) {
    return s ? astr_alloc_len(s, c_strlen(s)) : 0;
}

uint32_t bp7_astr_from_sstr(const uint8_t *s) {
    return s ? astr_alloc_len((const char *)(s + 1), s[0]) : 0;
}

uint32_t bp7_astr_from_char(uint8_t ch) {
    char c = (char)ch;
    return astr_alloc_len(&c, 1);
}

void bp7_astr_to_sstr(uint32_t h, uint8_t *dst, uint32_t max_len) {
    if (!dst) return;
    if (!h) { dst[0] = 0; return; }
    if (max_len > 255) max_len = 255;
    uint32_t *hdr = (uint32_t *)(uintptr_t)h;
    uint32_t n = hdr[0];
    if (n > max_len) n = max_len;
    bp7_memcpy(dst + 1, (const char *)(hdr + 2), n);
    dst[0] = (uint8_t)n;
}

uint32_t bp7_astr_cstr(uint32_t h) {
    static const char empty[1] = { 0 };
    if (!h) return (uint32_t)(uintptr_t)empty;
    return h + 8U;
}

uint32_t bp7_astr_len(uint32_t h) {
    return h ? ((uint32_t *)(uintptr_t)h)[0] : 0;
}

uint32_t bp7_astr_dup(uint32_t h) {
    if (!h) return 0;
    uint32_t *hdr = (uint32_t *)(uintptr_t)h;
    return astr_alloc_len((const char *)(hdr + 2), hdr[0]);
}

void bp7_astr_free(uint32_t h) {
    if (h) bp7_free(h);
}

uint32_t bp7_astr_concat(uint32_t a, uint32_t b) {
    uint32_t al = bp7_astr_len(a), bl = bp7_astr_len(b);
    if (al + bl == 0) return 0;
    uint32_t h = bp7_alloc(8U + al + bl + 1U);
    if (!h) return 0;
    uint32_t *hdr = (uint32_t *)(uintptr_t)h;
    hdr[0] = al + bl;
    hdr[1] = al + bl + 1U;
    char *d = (char *)(hdr + 2);
    if (al) bp7_memcpy(d, (const char *)(uintptr_t)(a + 8U), al);
    if (bl) bp7_memcpy(d + al, (const char *)(uintptr_t)(b + 8U), bl);
    d[al + bl] = '\0';
    return h;
}

int32_t bp7_astr_cmp(uint32_t a, uint32_t b) {
    uint32_t al = bp7_astr_len(a), bl = bp7_astr_len(b);
    const char *ap = a ? (const char *)(uintptr_t)(a + 8U) : "";
    const char *bp = b ? (const char *)(uintptr_t)(b + 8U) : "";
    uint32_t m = (al < bl) ? al : bl;
    for (uint32_t i = 0; i < m; i++) {
        if ((uint8_t)ap[i] != (uint8_t)bp[i]) return (int32_t)(uint8_t)ap[i] - (int32_t)(uint8_t)bp[i];
    }
    return (int32_t)al - (int32_t)bl;
}

uint32_t bp7_astr_sub(uint32_t h, int32_t idx, int32_t cnt) {
    if (!h || cnt <= 0) return 0;
    int32_t sl = (int32_t)bp7_astr_len(h);
    if (idx < 1) idx = 1;
    if (idx > sl) return 0;
    if (idx - 1 + cnt > sl) cnt = sl - (idx - 1);
    return astr_alloc_len((const char *)(uintptr_t)(h + 8U + (uint32_t)(idx - 1)), (uint32_t)cnt);
}

int32_t bp7_astr_pos(uint32_t sub, uint32_t h) {
    uint32_t ul = bp7_astr_len(sub), sl = bp7_astr_len(h);
    if (ul == 0 || ul > sl) return 0;
    const char *sp = (const char *)(uintptr_t)(sub + 8U);
    const char *hp = (const char *)(uintptr_t)(h + 8U);
    for (uint32_t i = 0; i + ul <= sl; i++) {
        uint32_t k = 0;
        while (k < ul && hp[i + k] == sp[k]) k++;
        if (k == ul) return (int32_t)(i + 1);
    }
    return 0;
}

uint32_t bp7_astr_upper(uint32_t h) {
    uint32_t nh = bp7_astr_dup(h);
    if (!nh) return 0;
    uint32_t *hdr = (uint32_t *)(uintptr_t)nh;
    char *d = (char *)(hdr + 2);
    for (uint32_t i = 0; i < hdr[0]; i++) d[i] = (char)bp7_upcase((uint8_t)d[i]);
    return nh;
}

uint32_t bp7_astr_lower(uint32_t h) {
    uint32_t nh = bp7_astr_dup(h);
    if (!nh) return 0;
    uint32_t *hdr = (uint32_t *)(uintptr_t)nh;
    char *d = (char *)(hdr + 2);
    for (uint32_t i = 0; i < hdr[0]; i++) {
        if (d[i] >= 'A' && d[i] <= 'Z') d[i] = (char)(d[i] + 32);
    }
    return nh;
}

uint32_t bp7_astr_trim(uint32_t h) {
    uint32_t sl = bp7_astr_len(h);
    if (sl == 0) return 0;
    const char *d = (const char *)(uintptr_t)(h + 8U);
    uint32_t l = 0, r = sl;
    while (l < r && is_ws((uint8_t)d[l])) l++;
    while (r > l && is_ws((uint8_t)d[r - 1])) r--;
    return astr_alloc_len(d + l, r - l);
}

uint32_t bp7_astr_from_int(int32_t val) {
    char buf[24]; int32_t n = 0;
    fmt_int_dec(val, buf, &n);
    return astr_alloc_len(buf, (uint32_t)n);
}

uint32_t bp7_astr_from_real(double val) {
    char buf[64];
    fmt_double(val, 6, buf, (int32_t)sizeof(buf));
    return bp7_astr_from_cstr(buf);
}

uint32_t bp7_astr_setlength(uint32_t h, int32_t new_len) {
    if (new_len <= 0) return 0;
    uint32_t nh = bp7_alloc(8U + (uint32_t)new_len + 1U);
    if (!nh) return 0;
    uint32_t *hdr = (uint32_t *)(uintptr_t)nh;
    hdr[0] = (uint32_t)new_len;
    hdr[1] = (uint32_t)new_len + 1U;
    uint32_t old = bp7_astr_len(h);
    uint32_t cp = (old < (uint32_t)new_len) ? old : (uint32_t)new_len;
    if (cp) bp7_memcpy(hdr + 2, (const char *)(uintptr_t)(h + 8U), cp);
    ((char *)(hdr + 2))[new_len] = '\0';
    return nh;
}

uint8_t bp7_astr_get_char(uint32_t h, int32_t idx1) {
    if (!h || idx1 < 1 || (uint32_t)idx1 > bp7_astr_len(h)) return 0;
    return (uint8_t)((const char *)(uintptr_t)(h + 8U))[idx1 - 1];
}

uint32_t bp7_astr_set_char(uint32_t h, int32_t idx1, uint8_t ch) {
    if (!h || idx1 < 1 || (uint32_t)idx1 > bp7_astr_len(h)) return h;
    ((char *)(uintptr_t)(h + 8U))[idx1 - 1] = (char)ch;
    return h;
}

/* ==================== Sets ==================== */
void bp7_set_zero(uint8_t *s) { bp7_fillchar(s, 32, 0); }
void bp7_set_add(uint8_t *s, uint32_t v) { if (v < 256) s[v >> 3] |= (uint8_t)(1U << (v & 7)); }
void bp7_set_range(uint8_t *s, uint32_t lo, uint32_t hi) {
    if (lo > hi) return;
    if (hi > 255) hi = 255;
    for (uint32_t i = lo; i <= hi; i++) s[i >> 3] |= (uint8_t)(1U << (i & 7));
}
uint8_t bp7_set_in(uint32_t v, const uint8_t *s) {
    return (v < 256 && (s[v >> 3] & (1U << (v & 7)))) ? 1 : 0;
}
void bp7_set_union(uint8_t *dst, const uint8_t *a, const uint8_t *b) {
    for (int i = 0; i < 32; i++) dst[i] = (uint8_t)(a[i] | b[i]);
}
void bp7_set_diff(uint8_t *dst, const uint8_t *a, const uint8_t *b) {
    for (int i = 0; i < 32; i++) dst[i] = (uint8_t)(a[i] & (uint8_t)~b[i]);
}
void bp7_set_inter(uint8_t *dst, const uint8_t *a, const uint8_t *b) {
    for (int i = 0; i < 32; i++) dst[i] = (uint8_t)(a[i] & b[i]);
}
uint8_t bp7_set_eq(const uint8_t *a, const uint8_t *b) {
    for (int i = 0; i < 32; i++) if (a[i] != b[i]) return 0;
    return 1;
}
uint8_t bp7_set_le(const uint8_t *a, const uint8_t *b) {
    for (int i = 0; i < 32; i++) if ((a[i] & b[i]) != a[i]) return 0;
    return 1;
}
void bp7_set_incl(uint8_t *s, uint32_t v) { bp7_set_add(s, v); }
void bp7_set_excl(uint8_t *s, uint32_t v) { if (v < 256) s[v >> 3] &= (uint8_t)~(1U << (v & 7)); }

/* ==================== Math & Random ==================== */
int32_t bp7_round(double x) {
    return (x >= 0.0) ? (int32_t)(x + 0.5) : (int32_t)(x - 0.5);
}

int32_t bp7_trunc(double x) {
    return (int32_t)x;
}

#ifdef BP7_TARGET_AMIGA
double bp7_sqrt(double x) {
    double r; __asm__("fsqrt.x %1, %0" : "=f"(r) : "f"(x)); return r;
}
double bp7_sin(double x) {
    double r; __asm__("fsin.x %1, %0" : "=f"(r) : "f"(x)); return r;
}
double bp7_cos(double x) {
    double r; __asm__("fcos.x %1, %0" : "=f"(r) : "f"(x)); return r;
}
double bp7_exp(double x) {
    double r; __asm__("fetox.x %1, %0" : "=f"(r) : "f"(x)); return r;
}
double bp7_ln(double x) {
    double r; __asm__("flogn.x %1, %0" : "=f"(r) : "f"(x)); return r;
}
double bp7_arctan(double x) {
    double r; __asm__("fatan.x %1, %0" : "=f"(r) : "f"(x)); return r;
}
#else
double bp7_sqrt(double x)   { return sqrt(x); }
double bp7_sin(double x)    { return sin(x); }
double bp7_cos(double x)    { return cos(x); }
double bp7_exp(double x)    { return exp(x); }
double bp7_ln(double x)     { return log(x); }
double bp7_arctan(double x) { return atan(x); }
#endif

static uint32_t rng_next(void) {
    g_rng_state = g_rng_state * 1664525U + 1013904223U;
    return g_rng_state;
}

int32_t bp7_random_int(int32_t range) {
    if (range <= 0) return 0;
    return (int32_t)((rng_next() >> 1) % (uint32_t)range);
}

double bp7_random_real(void) {
    return (double)(rng_next() >> 8) / 16777216.0;
}

void bp7_randomize(void) {
#ifdef BP7_TARGET_POSIX
    g_rng_state ^= (uint32_t)time(NULL) * 2654435761U;
#else
    g_rng_state ^= 0x9E3779B9U;
#endif
}

/* ==================== OOP / RTTI / Exceptions ==================== */
uint8_t bp7_is_instance(uint32_t obj, uint32_t target_vmt) {
    if (!obj || !target_vmt) return 0;
    uint32_t vmt = *(uint32_t *)(uintptr_t)obj;
    int guard = 0;
    while (vmt && guard++ < 64) {
        if (vmt == target_vmt) return 1;
        vmt = *(uint32_t *)(uintptr_t)(vmt + 4U);
    }
    return 0;
}

uint32_t bp7_as_instance(uint32_t obj, uint32_t target_vmt) {
    if (!obj) return 0;
    if (!bp7_is_instance(obj, target_vmt)) {
        bp7_exc_raise_msg(g_def_exc_vmt, "Invalid class typecast");
        return 0;
    }
    return obj;
}

void bp7_class_name(uint32_t obj, uint8_t *dst_sstr, uint32_t max_len) {
    if (!obj) { bp7_sstr_from_cstr(dst_sstr, max_len, ""); return; }
    uint32_t vmt = *(uint32_t *)(uintptr_t)obj;
    const char *nm = vmt ? *(const char **)(uintptr_t)(vmt + 8U) : "";
    bp7_sstr_from_cstr(dst_sstr, max_len, nm ? nm : "");
}

void bp7_exc_set_default_vmt(uint32_t vmt) {
    g_def_exc_vmt = vmt;
}

void bp7_exc_push(bp7_exc_frame_t *f) {
    if (!f) return;
    f->prev = g_exc_top;
    f->exc_obj = 0;
    f->state = 0;
    g_exc_top = (uint32_t)(uintptr_t)f;
}

void bp7_exc_pop(void) {
    if (!g_exc_top) return;
    bp7_exc_frame_t *f = (bp7_exc_frame_t *)(uintptr_t)g_exc_top;
    g_exc_top = f->prev;
}

void bp7_exc_raise(uint32_t exc_obj) {
    if (!g_exc_top) {
        bp7_write_cstr(NULL, "Unhandled exception: ", 0);
        uint8_t cn[64];
        bp7_class_name(exc_obj, cn, 63);
        bp7_write_sstr(NULL, cn, 0);
        uint32_t msg = bp7_exc_message_astr(exc_obj);
        if (msg) {
            bp7_write_cstr(NULL, ": ", 0);
            bp7_write_astr(NULL, msg, 0);
        }
        bp7_write_ln(NULL);
        bp7_halt(217);
        return;
    }
    bp7_exc_frame_t *f = (bp7_exc_frame_t *)(uintptr_t)g_exc_top;
    f->exc_obj = exc_obj;
    f->state = 1;
    g_exc_top = f->prev;
    bp7_longjmp(f->jb, 1);
}

uint32_t bp7_exc_current(void) {
    return g_exc_top ? ((bp7_exc_frame_t *)(uintptr_t)g_exc_top)->exc_obj : 0;
}

void bp7_exc_reraise(void) {
    bp7_exc_raise(bp7_exc_current());
}

uint8_t bp7_exc_match(uint32_t target_vmt) {
    uint32_t obj = bp7_exc_current();
    return bp7_is_instance(obj, target_vmt);
}

void bp7_exc_raise_msg(uint32_t vmt, const char *msg) {
    uint32_t use_vmt = vmt ? vmt : g_def_exc_vmt;
    uint32_t sz = (use_vmt && *(uint32_t *)(uintptr_t)use_vmt >= 8U)
                  ? *(uint32_t *)(uintptr_t)use_vmt : 8U;
    uint32_t obj = bp7_alloc_zero(sz);
    if (obj) {
        *(uint32_t *)(uintptr_t)obj = use_vmt;
        *(uint32_t *)(uintptr_t)(obj + 4U) = bp7_astr_from_cstr(msg ? msg : "Exception");
    }
    bp7_exc_raise(obj);
}

uint32_t bp7_exc_message_astr(uint32_t exc_obj) {
    if (!exc_obj) return 0;
    return *(uint32_t *)(uintptr_t)(exc_obj + 4U);
}

/* ==================== Crt ==================== */
void bp7_crt_clrscr(void) { raw_write(NULL, "\033[2J\033[H", 7); g_crt_x = 1; g_crt_y = 1; }
void bp7_crt_clreol(void) { raw_write(NULL, "\033[K", 3); }
void bp7_crt_gotoxy(int32_t x, int32_t y) {
    if (x < 1) x = 1;
    if (y < 1) y = 1;
    g_crt_x = x; g_crt_y = y;
    char buf[32]; int32_t n = 0;
    raw_write(NULL, "\033[", 2);
    fmt_int_dec(y, buf, &n); raw_write(NULL, buf, (uint32_t)n);
    raw_write(NULL, ";", 1);
    fmt_int_dec(x, buf, &n); raw_write(NULL, buf, (uint32_t)n);
    raw_write(NULL, "H", 1);
}
static const uint8_t g_ansi_fg[16] = { 30,34,32,36,31,35,33,37,90,94,92,96,91,95,93,97 };
static const uint8_t g_ansi_bg[8]  = { 40,44,42,46,41,45,43,47 };
void bp7_crt_textcolor(int32_t c) {
    char buf[16]; int32_t n = 0;
    raw_write(NULL, "\033[", 2);
    fmt_int_dec(g_ansi_fg[c & 15], buf, &n); raw_write(NULL, buf, (uint32_t)n);
    raw_write(NULL, "m", 1);
}
void bp7_crt_textbackground(int32_t c) {
    char buf[16]; int32_t n = 0;
    raw_write(NULL, "\033[", 2);
    fmt_int_dec(g_ansi_bg[c & 7], buf, &n); raw_write(NULL, buf, (uint32_t)n);
    raw_write(NULL, "m", 1);
}
void bp7_crt_normvideo(void) { raw_write(NULL, "\033[0m", 4); }
void bp7_crt_highvideo(void) { raw_write(NULL, "\033[1m", 4); }
void bp7_crt_lowvideo(void)  { raw_write(NULL, "\033[2m", 4); }
uint8_t bp7_crt_keypressed(void) {
#ifdef BP7_TARGET_POSIX
    fd_set fds; struct timeval tv = { 0, 0 };
    FD_ZERO(&fds); FD_SET(0, &fds);
    return (select(1, &fds, NULL, NULL, &tv) > 0) ? 1 : 0;
#else
    return 0;
#endif
}
uint8_t bp7_crt_readkey(void) {
    uint8_t c = 0;
    (void)raw_read_byte(NULL, &c);
    return c;
}
void bp7_crt_delay(uint32_t ms) {
#ifdef BP7_TARGET_AMIGA
    bp7_amiga_dos_delay((ms + 19U) / 20U);
#else
    usleep(ms * 1000U);
#endif
}
int32_t bp7_crt_wherex(void) { return g_crt_x; }
int32_t bp7_crt_wherey(void) { return g_crt_y; }

/* ==================== Dos ==================== */
void bp7_dos_getdate(uint16_t *y, uint16_t *m, uint16_t *d, uint16_t *dow) {
#ifdef BP7_TARGET_POSIX
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (y) *y = (uint16_t)(tm ? tm->tm_year + 1900 : 2026);
    if (m) *m = (uint16_t)(tm ? tm->tm_mon + 1 : 1);
    if (d) *d = (uint16_t)(tm ? tm->tm_mday : 1);
    if (dow) *dow = (uint16_t)(tm ? tm->tm_wday : 0);
#else
    if (y) *y = 2026;
    if (m) *m = 12;
    if (d) *d = 25;
    if (dow) *dow = 5;
#endif
}

void bp7_dos_gettime(uint16_t *h, uint16_t *m, uint16_t *s, uint16_t *s100) {
#ifdef BP7_TARGET_POSIX
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (h) *h = (uint16_t)(tm ? tm->tm_hour : 0);
    if (m) *m = (uint16_t)(tm ? tm->tm_min : 0);
    if (s) *s = (uint16_t)(tm ? tm->tm_sec : 0);
    if (s100) *s100 = 0;
#else
    if (h) *h = 0;
    if (m) *m = 0;
    if (s) *s = 0;
    if (s100) *s100 = 0;
#endif
}

void bp7_dos_findfirst(const uint8_t *path, uint16_t attr, bp7_searchrec_t *sr) {
    (void)path; (void)attr;
    if (!sr) return;
    bp7_fillchar(sr, (uint32_t)sizeof(*sr), 0);
    bp7_dos_error_code = 18;
#ifdef BP7_TARGET_POSIX
    char p[256];
    bp7_sstr_to_cstr(path, p, sizeof(p));
    if (!p[0] || p[0] == '*') c_strcpy_n(p, ".", sizeof(p));
    DIR *dp = opendir(p);
    if (!dp) { bp7_dos_error_code = 3; return; }
    sr->dir_handle = (uint32_t)(uintptr_t)dp;
    bp7_dos_findnext(sr);
#endif
}

void bp7_dos_findnext(bp7_searchrec_t *sr) {
    if (!sr) return;
#ifdef BP7_TARGET_POSIX
    DIR *dp = (DIR *)(uintptr_t)sr->dir_handle;
    if (!dp) { bp7_dos_error_code = 18; return; }
    struct dirent *de = readdir(dp);
    if (!de) {
        closedir(dp);
        sr->dir_handle = 0;
        bp7_dos_error_code = 18;
        return;
    }
    bp7_sstr_from_cstr(sr->name, 255, de->d_name);
    struct stat st;
    if (stat(de->d_name, &st) == 0) {
        sr->size = (uint32_t)st.st_size;
        sr->attr = S_ISDIR(st.st_mode) ? 0x10 : 0x20;
    }
    bp7_dos_error_code = 0;
#else
    bp7_dos_error_code = 18;
#endif
}

void bp7_dos_getenv(const uint8_t *name, uint8_t *dst, uint32_t max_len) {
    char nm[128];
    bp7_sstr_to_cstr(name, nm, sizeof(nm));
#ifdef BP7_TARGET_POSIX
    const char *v = getenv(nm);
    bp7_sstr_from_cstr(dst, max_len, v ? v : "");
#else
    char val[256]; val[0] = '\0';
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)nm;
    r[2] = (unsigned long)(uintptr_t)val;
    r[3] = sizeof(val);
    r[4] = 0;
    int32_t got = (int32_t)__amiga_lvo_call(DOSBase, -906, r);
    if (got >= 0) bp7_sstr_from_cstr(dst, max_len, val);
    else bp7_sstr_from_cstr(dst, max_len, "");
#endif
}

void bp7_dos_exec(const uint8_t *prog, const uint8_t *cmdline) {
    char p[256], a[256], full[520];
    bp7_sstr_to_cstr(prog, p, sizeof(p));
    bp7_sstr_to_cstr(cmdline, a, sizeof(a));
    uint32_t pl = c_strlen(p);
    bp7_memcpy(full, p, pl);
    if (a[0]) {
        full[pl++] = ' ';
        uint32_t al = c_strlen(a);
        bp7_memcpy(full + pl, a, al);
        pl += al;
    }
    full[pl] = '\0';
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = (unsigned long)(uintptr_t)full;
    r[2] = 0;
    r[3] = 0;
    int32_t ok = (int32_t)__amiga_lvo_call(DOSBase, -222, r);
    bp7_dos_error_code = ok ? 0 : 2;
#else
    int rc = system(full);
    bp7_dos_error_code = (rc == 0) ? 0 : 1;
#endif
}

int32_t bp7_dos_error(void) {
    return bp7_dos_error_code;
}

/* ==================== Strings (PChar) ==================== */
uint32_t bp7_pchar_len(uint32_t p) {
    return p ? c_strlen((const char *)(uintptr_t)p) : 0;
}
uint32_t bp7_pchar_copy(uint32_t dst, uint32_t src) {
    if (!dst || !src) return dst;
    const char *s = (const char *)(uintptr_t)src;
    char *d = (char *)(uintptr_t)dst;
    while ((*d++ = *s++) != '\0') {}
    return dst;
}
int32_t bp7_pchar_comp(uint32_t a, uint32_t b) {
    const char *ap = a ? (const char *)(uintptr_t)a : "";
    const char *bp = b ? (const char *)(uintptr_t)b : "";
    while (*ap && *ap == *bp) { ap++; bp++; }
    return (int32_t)(uint8_t)*ap - (int32_t)(uint8_t)*bp;
}
void bp7_pchar_to_sstr(uint32_t p, uint8_t *dst, uint32_t max_len) {
    bp7_sstr_from_cstr(dst, max_len, p ? (const char *)(uintptr_t)p : "");
}
uint32_t bp7_sstr_to_pchar(uint32_t dst, const uint8_t *src) {
    if (!dst) return 0;
    bp7_sstr_to_cstr(src, (char *)(uintptr_t)dst, 256);
    return dst;
}

/* ==================== AmigaOS Bridge ==================== */
uint32_t bp7_amiga_sysbase(void) {
#ifdef BP7_TARGET_AMIGA
    return (uint32_t)(uintptr_t)SysBase;
#else
    return (uint32_t)(uintptr_t)amiga_sysbase();
#endif
}

uint32_t bp7_amiga_open_lib(const uint8_t *name_sstr, uint32_t ver) {
    char nm[128];
    bp7_sstr_to_cstr(name_sstr, nm, sizeof(nm));
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = ver;
    r[9] = (unsigned long)(uintptr_t)nm;
    return (uint32_t)__amiga_lvo_call(SysBase, -552, r);
#else
    return (uint32_t)(uintptr_t)amiga_open_library(nm, ver);
#endif
}

void bp7_amiga_close_lib(uint32_t lib) {
    if (!lib) return;
#ifdef BP7_TARGET_AMIGA
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[9] = lib;
    (void)__amiga_lvo_call(SysBase, -414, r);
#else
    amiga_close_library((void *)(uintptr_t)lib);
#endif
}

uint32_t bp7_amiga_avail_mem(uint32_t reqs) {
    uint32_t sb = bp7_amiga_sysbase();
    if (!sb) return 0;
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[1] = reqs;
    return (uint32_t)__amiga_lvo_call((void *)(uintptr_t)sb, -216, r);
}

uint32_t bp7_amiga_alloc_mem(uint32_t sz, uint32_t reqs) {
    uint32_t sb = bp7_amiga_sysbase();
    if (!sb) return 0;
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = sz;
    r[1] = reqs;
    return (uint32_t)__amiga_lvo_call((void *)(uintptr_t)sb, -198, r);
}

void bp7_amiga_free_mem(uint32_t ptr, uint32_t sz) {
    uint32_t sb = bp7_amiga_sysbase();
    if (!sb || !ptr || !sz) return;
    unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
    r[9] = ptr;
    r[0] = sz;
    (void)__amiga_lvo_call((void *)(uintptr_t)sb, -210, r);
}

uint32_t bp7_amiga_lvo(uint32_t lib, int32_t neg_lvo, uint32_t regs14_ptr) {
    if (!lib || !regs14_ptr) return 0;
    return (uint32_t)__amiga_lvo_call((void *)(uintptr_t)lib, neg_lvo, (const unsigned long *)(uintptr_t)regs14_ptr);
}

void bp7_amiga_dos_puts(const uint8_t *sstr) {
    char buf[256];
    bp7_sstr_to_cstr(sstr, buf, sizeof(buf));
#ifdef BP7_TARGET_AMIGA
    if (DOSBase) {
        unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
        r[1] = (unsigned long)(uintptr_t)buf;
        (void)__amiga_lvo_call(DOSBase, -948, r);
    }
#else
    fputs(buf, stdout);
    fflush(stdout);
#endif
}

void bp7_amiga_dos_delay(uint32_t ticks) {
#ifdef BP7_TARGET_AMIGA
    if (DOSBase && ticks > 0) {
        unsigned long r[14]; for (int i = 0; i < 14; i++) r[i] = 0;
        r[1] = ticks;
        (void)__amiga_lvo_call(DOSBase, -198, r);
    }
#else
    if (ticks > 0) usleep(ticks * 20000U);
#endif
}

int32_t bp7_amiga_wb_open_win(const uint8_t *title, uint32_t w, uint32_t h, uint32_t flags) {
#ifdef BP7_TARGET_POSIX
    char t[128]; bp7_sstr_to_cstr(title, t, sizeof(t));
    return (int32_t)amiga_wb_win_open(t, w, h, flags);
#else
    (void)title; (void)w; (void)h; (void)flags;
    return -1;
#endif
}

int32_t bp7_amiga_wb_blit(int32_t h, uint32_t argb_ptr, uint32_t w, uint32_t bh) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_wb_win_blit(h, (const uint32_t *)(uintptr_t)argb_ptr, w, bh);
#else
    (void)h; (void)argb_ptr; (void)w; (void)bh;
    return -1;
#endif
}

int32_t bp7_amiga_wb_poll(int32_t h, uint32_t ev_ptr, uint32_t wait_ms) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_wb_win_poll_event(h, (amiga_wb_event_t *)(uintptr_t)ev_ptr, wait_ms);
#else
    (void)h; (void)ev_ptr; (void)wait_ms;
    return 0;
#endif
}

int32_t bp7_amiga_wb_close_win(int32_t h) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_wb_win_close(h);
#else
    (void)h; return -1;
#endif
}

int32_t bp7_amiga_wb_open_file(const uint8_t *path) {
#ifdef BP7_TARGET_POSIX
    char p[256]; bp7_sstr_to_cstr(path, p, sizeof(p));
    return (int32_t)amiga_wb_open_file(p);
#else
    (void)path; return -1;
#endif
}

int32_t bp7_amiga_wb_open_drawer(const uint8_t *path) {
#ifdef BP7_TARGET_POSIX
    char p[256]; bp7_sstr_to_cstr(path, p, sizeof(p));
    return (int32_t)amiga_wb_open_drawer(p);
#else
    (void)path; return -1;
#endif
}
