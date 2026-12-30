#include "ukernel.h"
#include <stdarg.h>

void *kmemset(void *dst, int c, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    while (n--) *p++ = (uint8_t)c;
    return dst;
}

void *kmemcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
    return dst;
}

void *kmemmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else if (d > s) {
        d += n; s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

int kmemcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    }
    return 0;
}

/* Clang sometimes emits calls to standard memcpy/memset/memmove/memcmp */
void *memset(void *dst, int c, size_t n) { return kmemset(dst, c, n); }
void *memcpy(void *dst, const void *src, size_t n) { return kmemcpy(dst, src, n); }
void *memmove(void *dst, const void *src, size_t n) { return kmemmove(dst, src, n); }
int   memcmp(const void *a, const void *b, size_t n) { return kmemcmp(a, b, n); }

size_t kstrlen(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

int kstrcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}

int kstrncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return (uint8_t)a[i] - (uint8_t)b[i];
        if (!a[i]) return 0;
    }
    return 0;
}

char *kstrncpy(char *dst, const char *src, size_t n) {
    if (n == 0) return dst;
    size_t i = 0;
    for (; i < n - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = '\0';
    return dst;
}

static void fmt_emit(char **out, char *end, void (*sink)(char), char c) {
    if (out) {
        if (*out < end) **out = c;
        (*out)++;
    } else if (sink) {
        sink(c);
    }
}

static void fmt_uint(char **out, char *end, void (*sink)(char),
                     uint64_t val, int base, int upper, int width, char pad) {
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[32];
    int i = 0;
    if (val == 0) tmp[i++] = '0';
    while (val > 0 && i < 32) {
        tmp[i++] = digits[val % (uint64_t)base];
        val /= (uint64_t)base;
    }
    while (i < width && i < 32) tmp[i++] = pad;
    while (i > 0) fmt_emit(out, end, sink, tmp[--i]);
}

static void kvformat(char **out, char *end, void (*sink)(char), const char *fmt, va_list ap) {
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            fmt_emit(out, end, sink, *fmt);
            continue;
        }
        fmt++;
        char pad = ' ';
        if (*fmt == '0') { pad = '0'; fmt++; }
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        int is_long = 0;
        while (*fmt == 'l') { is_long++; fmt++; }
        switch (*fmt) {
            case '%': fmt_emit(out, end, sink, '%'); break;
            case 'c': fmt_emit(out, end, sink, (char)va_arg(ap, int)); break;
            case 's': {
                const char *s = va_arg(ap, const char *);
                if (!s) s = "(null)";
                while (*s) fmt_emit(out, end, sink, *s++);
                break;
            }
            case 'd': case 'i': {
                int64_t v = is_long ? va_arg(ap, int64_t) : (int64_t)va_arg(ap, int);
                if (v < 0) { fmt_emit(out, end, sink, '-'); v = -v; }
                fmt_uint(out, end, sink, (uint64_t)v, 10, 0, width, pad);
                break;
            }
            case 'u': {
                uint64_t v = is_long ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
                fmt_uint(out, end, sink, v, 10, 0, width, pad);
                break;
            }
            case 'x': {
                uint64_t v = is_long ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
                fmt_uint(out, end, sink, v, 16, 0, width, pad);
                break;
            }
            case 'X': {
                uint64_t v = is_long ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
                fmt_uint(out, end, sink, v, 16, 1, width, pad);
                break;
            }
            case 'p': {
                uint64_t v = (uint64_t)(uintptr_t)va_arg(ap, void *);
                fmt_emit(out, end, sink, '0');
                fmt_emit(out, end, sink, 'x');
                fmt_uint(out, end, sink, v, 16, 0, 16, '0');
                break;
            }
            default:
                fmt_emit(out, end, sink, '%');
                fmt_emit(out, end, sink, *fmt);
                break;
        }
    }
}

static spinlock_t g_print_lock = {0};

static void kprint_sink(char c) {
    if (c == '\n') serial_putc('\r');
    serial_putc(c);
}

void kprintf(const char *fmt, ...) {
    uint64_t f = spin_lock_irqsave(&g_print_lock);
    va_list ap;
    va_start(ap, fmt);
    kvformat(NULL, NULL, kprint_sink, fmt, ap);
    va_end(ap);
    spin_unlock_irqrestore(&g_print_lock, f);
}

void ksnprintf(char *buf, size_t sz, const char *fmt, ...) {
    if (!buf || sz == 0) return;
    char *p = buf;
    char *end = buf + sz - 1;
    va_list ap;
    va_start(ap, fmt);
    kvformat(&p, end, NULL, fmt, ap);
    va_end(ap);
    if (p > end) p = end;
    *p = '\0';
}

void kpanic(const char *msg) {
    irq_disable();
    kprintf("\n*** UKERNEL PANIC: %s ***\n", msg ? msg : "fatal error");
    fb_console_puts("\n*** UKERNEL PANIC: ");
    fb_console_puts(msg ? msg : "fatal error");
    fb_console_puts(" ***\n");
    for (;;) cpu_halt();
}
