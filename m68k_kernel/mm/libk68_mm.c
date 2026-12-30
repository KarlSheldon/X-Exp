#include "k68_kernel.h"
#include <stdarg.h>

/* Freestanding string/memory routines */
void *k68_memset(void *d, int c, size_t n) {
    uint8_t *p = (uint8_t *)d;
    uint8_t b = (uint8_t)c;
    if (n >= 16U) {
        while (((uintptr_t)p & 3U) && n) { *p++ = b; n--; }
        uint32_t w = (uint32_t)b;
        w |= w << 8;
        w |= w << 16;
        uint32_t *wp = (uint32_t *)p;
        while (n >= 16U) {
            wp[0] = w; wp[1] = w; wp[2] = w; wp[3] = w;
            wp += 4;
            n -= 16U;
        }
        while (n >= 4U) {
            *wp++ = w;
            n -= 4U;
        }
        p = (uint8_t *)wp;
    }
    while (n--) *p++ = b;
    return d;
}
void *k68_memcpy(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d;
    const uint8_t *ss = (const uint8_t *)s;
    if (n >= 16U && ((((uintptr_t)dd) | ((uintptr_t)ss)) & 3U) == 0U) {
        uint32_t *dw = (uint32_t *)dd;
        const uint32_t *sw = (const uint32_t *)ss;
        while (n >= 16U) {
            dw[0] = sw[0]; dw[1] = sw[1]; dw[2] = sw[2]; dw[3] = sw[3];
            dw += 4; sw += 4;
            n -= 16U;
        }
        while (n >= 4U) {
            *dw++ = *sw++;
            n -= 4U;
        }
        dd = (uint8_t *)dw;
        ss = (const uint8_t *)sw;
    }
    while (n--) *dd++ = *ss++;
    return d;
}
void *memset(void *d, int c, size_t n) { return k68_memset(d, c, n); }
void *memcpy(void *d, const void *s, size_t n) { return k68_memcpy(d, s, n); }
int k68_memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a, *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) if (pa[i] != pb[i]) return pa[i] - pb[i];
    return 0;
}
size_t k68_strlen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
int k68_strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}
int k68_stricmp(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
    }
    return (uint8_t)*a - (uint8_t)*b;
}
int k68_strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return (uint8_t)a[i] - (uint8_t)b[i];
        if (!a[i]) return 0;
    }
    return 0;
}
int k68_strnicmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
        if (!ca) return 0;
    }
    return 0;
}
char *k68_strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++) != 0); return r; }
char *k68_strncpy(char *d, const char *s, size_t n) {
    if (!n) return d;
    size_t i = 0; for (; i < n - 1 && s[i]; i++) d[i] = s[i];
    d[i] = '\0'; return d;
}
char *k68_strcat(char *d, const char *s) { char *p = d + k68_strlen(d); while ((*p++ = *s++) != 0); return d; }
char *k68_strchr(const char *s, int c) {
    for (; *s; s++) if (*s == (char)c) return (char *)s;
    return (c == 0) ? (char *)s : NULL;
}
char *k68_strstr(const char *hay, const char *ndl) {
    size_t nl = k68_strlen(ndl); if (!nl) return (char *)hay;
    for (; *hay; hay++) if (k68_strncmp(hay, ndl, nl) == 0) return (char *)hay;
    return NULL;
}
long k68_strtol(const char *s, char **end, int base) {
    while (*s == ' ' || *s == '\t') s++;
    int neg = 0; if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if (base == 0) {
        if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
        else if (s[0] == '$') { base = 16; s++; }
        else base = 10;
    }
    long v = 0;
    while (*s) {
        int d = -1;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        if (d < 0 || d >= base) break;
        v = v * base + d; s++;
    }
    if (end) *end = (char *)s;
    return neg ? -v : v;
}
int k68_atoi(const char *s) { return (int)k68_strtol(s, NULL, 10); }

static void emit_ch(char **p, char *end, char c) { if (*p < end) **p = c; (*p)++; }
static void emit_num(char **p, char *end, uint32_t v, int base, int upper, int neg, int w, char pad, int left) {
    const char *dg = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[32]; int i = 0;
    if (v == 0) tmp[i++] = '0';
    while (v && i < 32) { tmp[i++] = dg[v % (uint32_t)base]; v /= (uint32_t)base; }
    int total = i + (neg ? 1 : 0);
    if (left) {
        if (neg) emit_ch(p, end, '-');
        while (i > 0) emit_ch(p, end, tmp[--i]);
        while (total < w) { emit_ch(p, end, ' '); total++; }
    } else if (pad == '0') {
        if (neg) emit_ch(p, end, '-');
        while (total < w) { emit_ch(p, end, '0'); total++; }
        while (i > 0) emit_ch(p, end, tmp[--i]);
    } else {
        while (total < w) { emit_ch(p, end, ' '); total++; }
        if (neg) emit_ch(p, end, '-');
        while (i > 0) emit_ch(p, end, tmp[--i]);
    }
}
int k68_vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap) {
    if (!sz) return 0;
    char *p = buf, *end = buf + sz - 1;
    for (; *fmt; fmt++) {
        if (*fmt != '%') { emit_ch(&p, end, *fmt); continue; }
        fmt++;
        int left = 0; char pad = ' ';
        while (*fmt == '-' || *fmt == '0') {
            if (*fmt == '-') left = 1;
            else if (*fmt == '0') pad = '0';
            fmt++;
        }
        if (left) pad = ' ';
        int w = 0; while (*fmt >= '0' && *fmt <= '9') { w = w * 10 + (*fmt - '0'); fmt++; }
        int prec = -1;
        if (*fmt == '.') {
            fmt++; prec = 0;
            while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); fmt++; }
        }
        if (*fmt == 'l') fmt++;
        if (*fmt == 'l') fmt++;
        switch (*fmt) {
            case '%': emit_ch(&p, end, '%'); break;
            case 'c': emit_ch(&p, end, (char)va_arg(ap, int)); break;
            case 's': {
                const char *s = va_arg(ap, const char *); if (!s) s = "(null)";
                int len = (int)k68_strlen(s);
                if (prec >= 0 && len > prec) len = prec;
                if (!left) { while (len < w) { emit_ch(&p, end, ' '); w--; } }
                for (int si = 0; si < len; si++) emit_ch(&p, end, s[si]);
                if (left) { while (len < w) { emit_ch(&p, end, ' '); len++; } }
                break;
            }
            case 'd': case 'i': {
                int v = va_arg(ap, int); int neg = 0; uint32_t uv;
                if (v < 0) { neg = 1; uv = (uint32_t)(-(v + 1)) + 1U; }
                else uv = (uint32_t)v;
                emit_num(&p, end, uv, 10, 0, neg, w, pad, left); break;
            }
            case 'u': emit_num(&p, end, va_arg(ap, uint32_t), 10, 0, 0, w, pad, left); break;
            case 'x': emit_num(&p, end, va_arg(ap, uint32_t), 16, 0, 0, w, pad, left); break;
            case 'X': emit_num(&p, end, va_arg(ap, uint32_t), 16, 1, 0, w, pad, left); break;
            default: emit_ch(&p, end, '%'); if (*fmt) emit_ch(&p, end, *fmt); break;
        }
    }
    if (p > end) p = end;
    *p = '\0';
    return (int)(p - buf);
}
int k68_snprintf(char *buf, size_t sz, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int r = k68_vsnprintf(buf, sz, fmt, ap); va_end(ap); return r;
}

/* Kernel Heap ($00300000..$006FFFFF, 4 MiB) */
typedef struct khdr { uint32_t sz; uint32_t free; uint32_t magic; struct khdr *next; } khdr_t;
#define KHEAP_MAGIC 0x4B363848U
static khdr_t *g_kh = NULL;

void k68_heap_init(void) {
    /* Carve out CIA-B ($00BFD000), CIA-A ($00BFE000), and BattClock ($00DC0000) pages */
    khdr_t *b0 = (khdr_t *)(uintptr_t)0x00300000U;
    khdr_t *b1 = (khdr_t *)(uintptr_t)0x00BFF000U;
    khdr_t *b2 = (khdr_t *)(uintptr_t)0x00DC1000U;
    b0->sz = 0x008FD000U - sizeof(khdr_t); b0->free = 1; b0->magic = KHEAP_MAGIC; b0->next = b1;
    b1->sz = 0x001C1000U - sizeof(khdr_t); b1->free = 1; b1->magic = KHEAP_MAGIC; b1->next = b2;
    b2->sz = 0x0003E000U - sizeof(khdr_t); b2->free = 1; b2->magic = KHEAP_MAGIC; b2->next = NULL;
    g_kh = b0;
    pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 1U);
}
void *k68_malloc(size_t n) {
    if (!n) n = 8;
    n = (n + 7U) & ~7U;
    for (khdr_t *b = g_kh; b; b = b->next) {
        if (b->free && b->sz >= n) {
            if (b->sz >= n + sizeof(khdr_t) + 16U) {
                khdr_t *nx = (khdr_t *)((uint8_t *)b + sizeof(khdr_t) + n);
                nx->sz = b->sz - (uint32_t)n - sizeof(khdr_t);
                nx->free = 1; nx->magic = KHEAP_MAGIC; nx->next = b->next;
                b->sz = (uint32_t)n; b->next = nx;
            }
            b->free = 0;
            return (uint8_t *)b + sizeof(khdr_t);
        }
    }
    return NULL;
}
void *k68_zalloc(size_t n) { void *p = k68_malloc(n); if (p) k68_memset(p, 0, n); return p; }
void k68_free(void *ptr) {
    if (!ptr) return;
    khdr_t *b = (khdr_t *)((uint8_t *)ptr - sizeof(khdr_t));
    if (b->magic != KHEAP_MAGIC) return;
    b->free = 1;
    for (khdr_t *c = g_kh; c && c->next; ) {
        if (c->free && c->next->free && ((uint8_t *)c + sizeof(khdr_t) + c->sz == (uint8_t *)c->next)) {
            c->sz += sizeof(khdr_t) + c->next->sz; c->next = c->next->next;
        } else c = c->next;
    }
}

/* Global Shared Exec Memory Pool (VA $80000000..$80FFFFFF -> PA $01000000..$01FFFFFF) */
static khdr_t *g_eh = NULL;
static uint32_t g_exec_free = K68_SHARED_EXEC_SZ;

void exec_mem_init(void) {
    g_eh = (khdr_t *)K68_SHARED_EXEC_VA;
    g_eh->sz = K68_SHARED_EXEC_SZ - sizeof(khdr_t);
    g_eh->free = 1; g_eh->magic = 0x45584543U; g_eh->next = NULL;
    g_exec_free = g_eh->sz;
}
/* ---- High-memory Exec Fast RAM region (PV_HMEM bank window, pinned bank 0) ----
 * Added at runtime by k68_hmem_fastram_attach(); lives at VA == PA $80000000.. in
 * the supervisor root table. Only Amiga-side (kernel URP) callers get blocks from
 * it, so POSIX processes never receive pointers they cannot map. */
#define EXEC_FAST_MAGIC 0x46415354U /* 'FAST' */
#define EXEC_FAST_MIN   (64U * 1024U)
static khdr_t  *g_fh = NULL;
static uint32_t g_fast_base = 0, g_fast_size = 0, g_fast_free = 0;
static uint32_t g_kernel_urp_cached = 0;
static uint32_t g_urp_now(void);

static APTR pool_alloc(khdr_t *head, uint32_t magic, ULONG size, uint32_t *freectr) {
    for (khdr_t *b = head; b; b = b->next) {
        if (b->free && b->sz >= size) {
            if (b->sz >= size + sizeof(khdr_t) + 16U) {
                khdr_t *nx = (khdr_t *)((uint8_t *)b + sizeof(khdr_t) + size);
                nx->sz = b->sz - size - sizeof(khdr_t);
                nx->free = 1; nx->magic = magic; nx->next = b->next;
                b->sz = size; b->next = nx;
            }
            b->free = 0;
            *freectr -= b->sz;
            return (uint8_t *)b + sizeof(khdr_t);
        }
    }
    return NULL;
}

static void pool_free(khdr_t *head, uint32_t magic, APTR ptr, uint32_t *freectr) {
    khdr_t *b = (khdr_t *)((uint8_t *)ptr - sizeof(khdr_t));
    if (b->magic != magic || b->free) return;
    b->free = 1; *freectr += b->sz;
    for (khdr_t *c = head; c && c->next; ) {
        if (c->free && c->next->free && ((uint8_t *)c + sizeof(khdr_t) + c->sz == (uint8_t *)c->next)) {
            c->sz += sizeof(khdr_t) + c->next->sz; c->next = c->next->next;
        } else c = c->next;
    }
}

static bool fast_allowed(ULONG flags) {
    if (!g_fh || (flags & MEMF_CHIP)) return false;
    return g_urp_now() == g_kernel_urp_cached;
}

int exec_mem_add_fast_region(void *base, uint32_t size) {
    if (g_fh || !base || size < 1024U * 1024U) return -1;
    g_fh = (khdr_t *)base;
    g_fh->sz = size - sizeof(khdr_t);
    g_fh->free = 1; g_fh->magic = EXEC_FAST_MAGIC; g_fh->next = NULL;
    g_fast_base = (uint32_t)(uintptr_t)base;
    g_fast_size = size;
    g_fast_free = g_fh->sz;
    return 0;
}

int exec_mem_remove_fast_region(void) {
    if (!g_fh) return 0;
    if (g_fh->next || !g_fh->free) return -16; /* EBUSY: blocks still allocated */
    g_fh = NULL; g_fast_base = g_fast_size = g_fast_free = 0;
    return 0;
}

uint32_t exec_fast_total(void) { return g_fast_size; }
uint32_t exec_fast_free(void)  { return g_fh ? g_fast_free : 0U; }
uint32_t exec_fast_base(void)  { return g_fast_base; }
uint32_t exec_shared_total(void) { return K68_SHARED_EXEC_SZ; }
uint32_t exec_shared_free(void)  { return g_exec_free; }

static inline bool in_fast(APTR p) {
    uint32_t a = (uint32_t)(uintptr_t)p;
    return g_fast_size && a >= g_fast_base && a - g_fast_base < g_fast_size;
}

APTR exec_alloc_mem(ULONG size, ULONG flags) {
    if (!size) return NULL;
    size = (size + 7U) & ~7U;
    APTR p = NULL;
    bool fast_ok = fast_allowed(flags);
    if (fast_ok && (flags & MEMF_FAST)) {
        p = pool_alloc(g_fh, EXEC_FAST_MAGIC, size, &g_fast_free);
    }
    if (!p) p = pool_alloc(g_eh, 0x45584543U, size, &g_exec_free);
    if (!p && fast_ok) p = pool_alloc(g_fh, EXEC_FAST_MAGIC, size, &g_fast_free);
    if (p && (flags & MEMF_CLEAR)) k68_memset(p, 0, size);
    return p;
}
void exec_free_mem(APTR ptr, ULONG size) {
    (void)size; if (!ptr) return;
    if (in_fast(ptr)) { if (g_fh) pool_free(g_fh, EXEC_FAST_MAGIC, ptr, &g_fast_free); return; }
    pool_free(g_eh, 0x45584543U, ptr, &g_exec_free);
}
APTR exec_alloc_vec(ULONG size, ULONG flags) {
    ULONG *p = (ULONG *)exec_alloc_mem(size + 4, flags);
    if (!p) return NULL;
    *p = size + 4;
    return p + 1;
}
void exec_free_vec(APTR ptr) {
    if (!ptr) return;
    ULONG *p = (ULONG *)ptr - 1;
    exec_free_mem(p, *p);
}
ULONG exec_avail_mem(ULONG flags) {
    bool only_chip = (flags & MEMF_CHIP) != 0;
    if (flags & MEMF_TOTAL) return K68_SHARED_EXEC_SZ + (only_chip ? 0U : g_fast_size);
    if (flags & MEMF_LARGEST) {
        ULONG mx = 0;
        for (khdr_t *b = g_eh; b; b = b->next) if (b->free && b->sz > mx) mx = b->sz;
        if (!only_chip) for (khdr_t *b = g_fh; b; b = b->next) if (b->free && b->sz > mx) mx = b->sz;
        return mx;
    }
    return g_exec_free + (only_chip ? 0U : exec_fast_free());
}

/* ==================== 68060 3-Level Paged MMU & COW Frame Allocator ==================== */
extern void k68_enable_mmu_asm(uint32_t srp, uint32_t urp, uint32_t dtt0);
extern void k68_set_urp_asm(uint32_t urp);
extern void k68_pflusha_asm(void);

#define POSIX_MAX_FRAMES 131072U
#define PTE_VALID        0x01U
#define PTE_WP           (1U << 2)
#define PTE_SUPER        (1U << 7)
#define PTE_COW          (1U << 9)  /* Software COW marker (68060 U1 bit, ignored by hardware) */
#define PTE_SHARED       (1U << 10) /* Software MAP_SHARED marker (68060 U2 bit) */

static uint16_t g_frame_ref[POSIX_MAX_FRAMES];
static uint32_t g_total_frames = 0;
static uint32_t g_free_frames = 0;
static uint32_t g_alloc_hint = 0;
static uint32_t g_srp = 0;
static uint32_t g_urp = 0;
static uint32_t g_kernel_urp = 0;

typedef struct pt_free_node { struct pt_free_node *next; } pt_free_node_t;
static pt_free_node_t *g_pt_freelist = NULL;

static uint32_t alloc_pt_page(void) {
    /* 68060 root/pointer tables are 512 bytes aligned to 512B; page tables are 256B aligned to 256B */
    if (!g_pt_freelist) {
        uint8_t *raw = (uint8_t *)k68_zalloc(65536U + 512U);
        if (!raw) return 0;
        uint32_t base = ((uint32_t)(uintptr_t)raw + 511U) & ~511U;
        for (uint32_t off = 0; off < 65536U; off += 512U) {
            pt_free_node_t *n = (pt_free_node_t *)(uintptr_t)(base + off);
            n->next = g_pt_freelist;
            g_pt_freelist = n;
        }
    }
    pt_free_node_t *n = g_pt_freelist;
    g_pt_freelist = n->next;
    k68_memset(n, 0, 512);
    return (uint32_t)(uintptr_t)n;
}

static void free_pt_page(uint32_t addr) {
    if (!addr) return;
    pt_free_node_t *n = (pt_free_node_t *)(uintptr_t)(addr & ~511U);
    n->next = g_pt_freelist;
    g_pt_freelist = n;
}

uint32_t mmu68_total_frames(void) { return g_total_frames; }
uint32_t mmu68_free_frames(void)  { return g_free_frames; }
uint32_t mmu68_current_urp(void)  { return g_urp; }

static inline bool is_posix_pa(uint32_t pa) {
    return pa >= K68_POSIX_POOL_PA && ((pa - K68_POSIX_POOL_PA) / 4096U) < g_total_frames;
}

uint32_t mmu68_alloc_frame(void) {
    if (g_free_frames == 0 || g_total_frames == 0) return 0;
    for (uint32_t step = 0; step < g_total_frames; step++) {
        uint32_t i = g_alloc_hint + step;
        if (i >= g_total_frames) i -= g_total_frames;
        if (g_frame_ref[i] == 0) {
            g_frame_ref[i] = 1;
            g_free_frames--;
            g_alloc_hint = (i + 1U < g_total_frames) ? (i + 1U) : 0U;
            uint32_t pa = K68_POSIX_POOL_PA + i * 4096U;
            k68_memset(k68_phys_to_kva(pa), 0, 4096);
            return pa;
        }
    }
    return 0;
}

void mmu68_ref_frame(uint32_t pa) {
    if (!is_posix_pa(pa)) return;
    uint32_t i = (pa - K68_POSIX_POOL_PA) / 4096U;
    if (g_frame_ref[i] < 65535U) {
        if (g_frame_ref[i] == 0 && g_free_frames > 0) g_free_frames--;
        g_frame_ref[i]++;
    }
}

void mmu68_free_frame(uint32_t pa) {
    if (!is_posix_pa(pa)) return;
    uint32_t i = (pa - K68_POSIX_POOL_PA) / 4096U;
    if (g_frame_ref[i] > 0) {
        g_frame_ref[i]--;
        if (g_frame_ref[i] == 0) {
            g_free_frames++;
            if (i < g_alloc_hint) g_alloc_hint = i;
            pv_w32(KPV_CPUCTL_BASE + KPV_CPUCTL_INV_PAGE, pa);
        }
    }
}

static int map_4k(uint32_t root, uint32_t va, uint32_t pa, uint32_t pte_flags) {
    uint32_t ri = (va >> 25) & 0x7FU;
    uint32_t pi = (va >> 18) & 0x7FU;
    uint32_t pgi = (va >> 12) & 0x3FU;
    uint32_t *rt = (uint32_t *)(uintptr_t)root;
    if ((rt[ri] & 3U) < 2U) {
        uint32_t np = alloc_pt_page();
        if (!np) return -1;
        rt[ri] = np | 0x02U;
    }
    uint32_t *pt = (uint32_t *)(uintptr_t)(rt[ri] & 0xFFFFFE00U);
    if ((pt[pi] & 3U) < 2U) {
        uint32_t np = alloc_pt_page();
        if (!np) return -1;
        pt[pi] = np | 0x02U;
    }
    uint32_t *pg = (uint32_t *)(uintptr_t)(pt[pi] & 0xFFFFFF00U);
    pg[pgi] = (pa & 0xFFFFF000U) | pte_flags | PTE_VALID;
    return 0;
}

static uint32_t *lookup_pte(uint32_t root, uint32_t va) {
    if (!root) return NULL;
    uint32_t ri = (va >> 25) & 0x7FU;
    uint32_t pi = (va >> 18) & 0x7FU;
    uint32_t pgi = (va >> 12) & 0x3FU;
    uint32_t *rt = (uint32_t *)(uintptr_t)root;
    if ((rt[ri] & 3U) < 2U) return NULL;
    uint32_t *pt = (uint32_t *)(uintptr_t)(rt[ri] & 0xFFFFFE00U);
    if ((pt[pi] & 3U) < 2U) return NULL;
    uint32_t *pg = (uint32_t *)(uintptr_t)(pt[pi] & 0xFFFFFF00U);
    return &pg[pgi];
}

static void populate_shared_maps(uint32_t root, bool is_super) {
    /* 0..16 MiB identity map (Vectors, KRAM, KHeap $00300000..$00DFFFFF, Ext ROM, Primary ROM) */
    for (uint32_t pa = 0; pa < 0x01000000U; pa += 4096U) {
        uint32_t fl = 0;
        if (!is_super) {
            if (pa == 0x00BFD000U || pa == 0x00BFE000U || pa == 0x00DC0000U || pa == 0x00DFF000U) fl = 0x40U;
            else if (pa >= 0x00E00000U && pa < 0x00F80000U) fl = PTE_WP;
            else if (pa >= 0x00F80000U) fl = PTE_WP;
            else if (pa == 0) fl = PTE_WP;
            else fl = PTE_SUPER;
        }
        map_4k(root, pa, pa, fl);
    }
    /* Shared Exec Pool: VA $D0000000..$D0FFFFFF -> PA $01000000..$01FFFFFF (U:RWX / S:RWX) */
    for (uint32_t off = 0; off < K68_SHARED_EXEC_SZ; off += 4096U) {
        map_4k(root, K68_SHARED_EXEC_VA + off, K68_SHARED_EXEC_PA + off, 0);
    }
    /* Supervisor-only linear physical window: VA $E2000000.. -> PA $02000000..ram_size */
    if (is_super) {
        uint32_t pool_sz = g_total_frames * 4096U;
        for (uint32_t off = 0; off < pool_sz; off += 4096U) {
            uint32_t pa = K68_POSIX_POOL_PA + off;
            map_4k(root, K68_PHYS_WIN_VA + pa, pa, PTE_SUPER);
        }
    }
}

void mmu68_init(void) {
    uint32_t ram_sz = pv_r32(KPV_SYS_BASE + 0x04);
    if (ram_sz <= K68_POSIX_POOL_PA) ram_sz = K68_POSIX_POOL_PA + (32U * 1024U * 1024U);
    uint32_t pool_sz = ram_sz - K68_POSIX_POOL_PA;
    if (pool_sz > K68_POSIX_POOL_MAX) pool_sz = K68_POSIX_POOL_MAX;
    g_total_frames = pool_sz / 4096U;
    if (g_total_frames > POSIX_MAX_FRAMES) g_total_frames = POSIX_MAX_FRAMES;
    g_free_frames = g_total_frames;
    g_alloc_hint = 0;
    k68_memset(g_frame_ref, 0, sizeof(g_frame_ref));

    g_srp = alloc_pt_page();
    g_urp = alloc_pt_page();
    g_kernel_urp = g_urp;
    g_kernel_urp_cached = g_urp;
    populate_shared_maps(g_srp, true);
    populate_shared_maps(g_urp, false);
    /* DTT0: $FF000000..$FFFFFFFF Transparently translated, Supervisor-only (S=1), non-cacheable */
    uint32_t dtt0 = 0xFF00A040U;
    k68_enable_mmu_asm(g_srp, g_urp, dtt0);
}

uint32_t mmu68_create_user_space(void) {
    uint32_t urp = alloc_pt_page();
    if (!urp) return 0;
    populate_shared_maps(urp, false);
    return urp;
}

void mmu68_free_user_space(uint32_t urp) {
    if (!urp || urp == g_kernel_urp || urp == g_srp) return;
    if (g_urp == urp) mmu68_switch_urp(g_kernel_urp);
    uint32_t *rt = (uint32_t *)(uintptr_t)urp;
    for (uint32_t ri = 0; ri < 128; ri++) {
        if ((rt[ri] & 3U) < 2U) continue;
        uint32_t pt_addr = rt[ri] & 0xFFFFFE00U;
        uint32_t *pt = (uint32_t *)(uintptr_t)pt_addr;
        for (uint32_t pi = 0; pi < 128; pi++) {
            if ((pt[pi] & 3U) < 2U) continue;
            uint32_t pg_addr = pt[pi] & 0xFFFFFF00U;
            uint32_t *pg = (uint32_t *)(uintptr_t)pg_addr;
            for (uint32_t pgi = 0; pgi < 64; pgi++) {
                uint32_t pte = pg[pgi];
                if ((pte & 3U) == 0) continue;
                uint32_t va = (ri << 25) | (pi << 18) | (pgi << 12);
                if (va >= K68_POSIX_VA_BASE && va < K68_POSIX_VA_END) {
                    mmu68_free_frame(pte & 0xFFFFF000U);
                }
            }
            free_pt_page(pg_addr);
        }
        free_pt_page(pt_addr);
    }
    free_pt_page(urp);
    k68_pflusha_asm();
}

int mmu68_map_user_page_noflush(uint32_t urp, uint32_t va, uint32_t pa, bool writable) {
    uint32_t *pte_p = lookup_pte(urp, va);
    if (pte_p && (*pte_p & 3U) != 0 && va >= K68_POSIX_VA_BASE && va < K68_POSIX_VA_END) {
        uint32_t old_pa = *pte_p & 0xFFFFF000U;
        if (old_pa != (pa & 0xFFFFF000U)) mmu68_free_frame(old_pa);
    }
    return map_4k(urp, va, pa, writable ? 0 : PTE_WP);
}

int mmu68_map_user_page(uint32_t urp, uint32_t va, uint32_t pa, bool writable) {
    int rc = mmu68_map_user_page_noflush(urp, va, pa, writable);
    if (urp == g_urp) k68_pflush_page_asm(va);
    return rc;
}

int mmu68_map_user_page_shared_noflush(uint32_t urp, uint32_t va, uint32_t pa, bool writable) {
    uint32_t *pte_p = lookup_pte(urp, va);
    if (pte_p && (*pte_p & 3U) != 0 && va >= K68_POSIX_VA_BASE && va < K68_POSIX_VA_END) {
        uint32_t old_pa = *pte_p & 0xFFFFF000U;
        if (old_pa != (pa & 0xFFFFF000U)) mmu68_free_frame(old_pa);
    }
    return map_4k(urp, va, pa, (writable ? 0 : PTE_WP) | PTE_SHARED);
}

int mmu68_map_user_page_shared(uint32_t urp, uint32_t va, uint32_t pa, bool writable) {
    int rc = mmu68_map_user_page_shared_noflush(urp, va, pa, writable);
    if (urp == g_urp) k68_pflush_page_asm(va);
    return rc;
}

uint32_t mmu68_translate_pa(uint32_t urp, uint32_t va) {
    uint32_t *pte_p = lookup_pte(urp, va);
    if (!pte_p || (*pte_p & 3U) == 0) return 0;
    return (*pte_p & 0xFFFFF000U) | (va & 0xFFFU);
}

void mmu68_unmap_user_page_noflush(uint32_t urp, uint32_t va) {
    uint32_t *pte_p = lookup_pte(urp, va);
    if (!pte_p || (*pte_p & 3U) == 0) return;
    if (va >= K68_POSIX_VA_BASE && va < K68_POSIX_VA_END) {
        mmu68_free_frame(*pte_p & 0xFFFFF000U);
    }
    *pte_p = 0;
}

void mmu68_unmap_user_page(uint32_t urp, uint32_t va) {
    mmu68_unmap_user_page_noflush(urp, va);
    if (urp == g_urp) k68_pflush_page_asm(va);
}

int mmu68_protect_user_page_prot_noflush(uint32_t urp, uint32_t va, bool readable, bool writable) {
    uint32_t *pte_p = lookup_pte(urp, va);
    if (!pte_p || (*pte_p & 3U) == 0) return -1;
    uint32_t pte = *pte_p;
    uint32_t pa = pte & 0xFFFFF000U;
    uint32_t keep_shared = pte & PTE_SHARED;
    if (!readable && !writable) {
        pte = pa | PTE_SUPER | PTE_WP | keep_shared | PTE_VALID;
    } else if (writable) {
        if (!keep_shared && is_posix_pa(pa) && g_frame_ref[(pa - K68_POSIX_POOL_PA) / 4096U] > 1U) {
            /* Keep COW armed so parent/child diverge on next write instead of corrupting shared RAM */
            pte = pa | PTE_WP | PTE_COW | PTE_VALID;
        } else {
            pte = pa | keep_shared | PTE_VALID;
        }
    } else {
        pte = pa | PTE_WP | keep_shared | PTE_VALID;
    }
    *pte_p = pte;
    return 0;
}

int mmu68_protect_user_page_prot(uint32_t urp, uint32_t va, bool readable, bool writable) {
    int rc = mmu68_protect_user_page_prot_noflush(urp, va, readable, writable);
    if (rc == 0 && urp == g_urp) k68_pflush_page_asm(va);
    return rc;
}

int mmu68_protect_user_page_noflush(uint32_t urp, uint32_t va, bool writable) {
    return mmu68_protect_user_page_prot_noflush(urp, va, true, writable);
}

int mmu68_protect_user_page(uint32_t urp, uint32_t va, bool writable) {
    return mmu68_protect_user_page_prot(urp, va, true, writable);
}

uint32_t mmu68_get_page_props(uint32_t urp, uint32_t va) {
    uint32_t root = urp ? urp : g_urp;
    uint32_t *pte_p = lookup_pte(root, va);
    if (!pte_p || (*pte_p & 3U) == 0U) return KMMU_MAPP_INVALID;
    uint32_t pte = *pte_p;
    uint32_t props = 0U;
    if (pte & PTE_WP)    props |= KMMU_MAPP_WRITEPROTECTED;
    if (pte & PTE_SUPER) props |= KMMU_MAPP_SUPERVISORONLY;
    uint32_t cm = pte & 0x60U;
    if (cm == 0x20U)      props |= KMMU_MAPP_COPYBACK;
    else if (cm == 0x40U) props |= KMMU_MAPP_CACHEINHIBIT;
    else if (cm == 0x60U) props |= (KMMU_MAPP_CACHEINHIBIT | KMMU_MAPP_IMPRECISE);
    return props;
}

int mmu68_set_page_props(uint32_t urp, uint32_t va, uint32_t size, uint32_t flags, uint32_t mask) {
    if (size == 0U) return 0;
    uint32_t root = urp ? urp : g_urp;
    uint32_t start = va & 0xFFFFF000U;
    uint32_t end = (va + size + 0xFFFU) & 0xFFFFF000U;
    if (end < start) return -1;
    int updated = 0;
    for (uint32_t addr = start; addr < end; addr += 4096U) {
        uint32_t *pte_p = lookup_pte(root, addr);
        if (!pte_p || (*pte_p & 3U) == 0U) continue;
        uint32_t pte = *pte_p;
        if (mask & KMMU_MAPP_WRITEPROTECTED) {
            if (flags & KMMU_MAPP_WRITEPROTECTED) pte |= PTE_WP;
            else pte &= ~PTE_WP;
        }
        if (mask & KMMU_MAPP_SUPERVISORONLY) {
            if (flags & KMMU_MAPP_SUPERVISORONLY) pte |= PTE_SUPER;
            else pte &= ~PTE_SUPER;
        }
        if (mask & (KMMU_MAPP_CACHEINHIBIT | KMMU_MAPP_COPYBACK | KMMU_MAPP_IMPRECISE)) {
            pte &= ~0x60U;
            if ((flags & KMMU_MAPP_CACHEINHIBIT) && (flags & KMMU_MAPP_IMPRECISE)) pte |= 0x60U;
            else if (flags & KMMU_MAPP_CACHEINHIBIT) pte |= 0x40U;
            else if (flags & KMMU_MAPP_COPYBACK) pte |= 0x20U;
        }
        *pte_p = pte;
        updated++;
    }
    if (updated > 0 && root == g_urp) k68_pflusha_asm();
    return updated > 0 ? 0 : -1;
}

void mmu68_flush_all(void) {
    k68_pflusha_asm();
}

uint32_t mmu68_clone_cow(uint32_t src_urp) {
    uint32_t dst_urp = mmu68_create_user_space();
    if (!dst_urp) return 0;
    uint32_t *srt = (uint32_t *)(uintptr_t)src_urp;
    /* Clone private POSIX range ($01000000..$BFFFFFFF -> ri 0..95) with Write-Protect + COW */
    for (uint32_t ri = 0; ri < 96; ri++) {
        if ((srt[ri] & 3U) < 2U) continue;
        uint32_t *spt = (uint32_t *)(uintptr_t)(srt[ri] & 0xFFFFFE00U);
        for (uint32_t pi = 0; pi < 128; pi++) {
            if (ri == 0 && pi < 64) continue; /* skip low 16 MiB */
            if ((spt[pi] & 3U) < 2U) continue;
            uint32_t *spg = (uint32_t *)(uintptr_t)(spt[pi] & 0xFFFFFF00U);
            for (uint32_t pgi = 0; pgi < 64; pgi++) {
                uint32_t pte = spg[pgi];
                if ((pte & 3U) == 0) continue;
                uint32_t pa = pte & 0xFFFFF000U;
                uint32_t va = (ri << 25) | (pi << 18) | (pgi << 12);
                if (is_posix_pa(pa)) {
                    uint32_t cfl;
                    if (pte & PTE_SHARED) {
                        cfl = (pte & (PTE_WP | PTE_SHARED | PTE_SUPER));
                    } else if (pte & PTE_SUPER) {
                        cfl = PTE_SUPER | PTE_WP;
                    } else {
                        cfl = (pte & PTE_WP) && !(pte & PTE_COW) ? PTE_WP : (PTE_WP | PTE_COW);
                        spg[pgi] = pa | cfl | PTE_VALID;
                    }
                    mmu68_ref_frame(pa);
                    if (map_4k(dst_urp, va, pa, cfl) != 0) {
                        mmu68_free_user_space(dst_urp);
                        return 0;
                    }
                }
            }
        }
    }
    k68_pflusha_asm();
    return dst_urp;
}

int mmu68_resolve_cow(uint32_t urp, uint32_t fa) {
    if (fa < K68_POSIX_VA_BASE || fa >= K68_POSIX_VA_END) return -1;
    uint32_t *pte_p = lookup_pte(urp, fa);
    if (!pte_p) return -1;
    uint32_t pte = *pte_p;
    if ((pte & 3U) == 0 || !(pte & PTE_COW)) return -1;
    uint32_t old_pa = pte & 0xFFFFF000U;
    if (!is_posix_pa(old_pa)) return -1;
    uint32_t idx = (old_pa - K68_POSIX_POOL_PA) / 4096U;
    if (g_frame_ref[idx] > 1) {
        uint32_t new_pa = mmu68_alloc_frame();
        if (!new_pa) return -1;
        k68_memcpy(k68_phys_to_kva(new_pa), k68_phys_to_kva(old_pa), 4096);
        mmu68_free_frame(old_pa);
        *pte_p = new_pa | PTE_VALID;
    } else {
        *pte_p = old_pa | PTE_VALID;
    }
    if (urp == g_urp) k68_pflush_page_asm(fa);
    return 0;
}

int mmu68_translate_user(uint32_t urp, uint32_t va, bool write, uint32_t *out_pa) {
    uint32_t *pte_p = lookup_pte(urp, va);
    if (!pte_p) return -1;
    uint32_t pte = *pte_p;
    uint32_t udt = pte & 3U;
    if (udt == 0 || udt == 2) return -1;
    if (pte & PTE_SUPER) return -1;
    if (write && (pte & PTE_WP)) {
        if ((pte & PTE_COW) && mmu68_resolve_cow(urp, va) == 0) {
            pte = *pte_p;
        } else {
            return -1;
        }
    }
    if (out_pa) *out_pa = (pte & 0xFFFFF000U) | (va & 0xFFFU);
    return 0;
}

int copy_from_user(uint32_t urp, void *dst, uint32_t uva, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    while (n > 0) {
        uint32_t pa = 0;
        if (mmu68_translate_user(urp, uva, false, &pa) != 0) return -14; /* -EFAULT */
        uint32_t off = uva & 0xFFFU;
        uint32_t ch = 4096U - off;
        if (ch > n) ch = (uint32_t)n;
        k68_memcpy(d, k68_phys_to_kva(pa), ch);
        d += ch; uva += ch; n -= ch;
    }
    return 0;
}

int copy_to_user(uint32_t urp, uint32_t uva, const void *src, size_t n) {
    const uint8_t *s = (const uint8_t *)src;
    while (n > 0) {
        uint32_t pa = 0;
        if (mmu68_translate_user(urp, uva, true, &pa) != 0) return -14; /* -EFAULT */
        uint32_t off = uva & 0xFFFU;
        uint32_t ch = 4096U - off;
        if (ch > n) ch = (uint32_t)n;
        k68_memcpy(k68_phys_to_kva(pa), s, ch);
        s += ch; uva += ch; n -= ch;
    }
    return 0;
}

int copy_str_from_user(uint32_t urp, char *dst, uint32_t uva, size_t max) {
    if (!max) return -14;
    size_t i = 0;
    while (i + 1 < max) {
        uint32_t pa = 0;
        if (mmu68_translate_user(urp, uva + (uint32_t)i, false, &pa) != 0) return -14;
        uint32_t off = (uva + (uint32_t)i) & 0xFFFU;
        const char *kp = (const char *)k68_phys_to_kva(pa);
        uint32_t lim = 4096U - off;
        for (uint32_t k = 0; k < lim && i + 1 < max; k++) {
            char c = kp[k];
            dst[i++] = c;
            if (c == '\0') return (int)(i - 1);
        }
    }
    dst[max - 1] = '\0';
    return (int)(max - 1);
}

extern BPTR     g_last_hunk_seg;
extern uint32_t g_last_hunk_stk;
extern uint32_t g_last_hunk_stk_sz;

static inline int fault_addr_readable(uint32_t a, uint32_t len) {
    if (a >= 0x00e00000U && a <= 0x00fffff0U && len <= 0x01000000U - a) return 1;
    if (a >= 0xd0000000U && a <= 0xd0fffff0U && len <= 0xd1000000U - a) return 1;
    return 0;
}

int mmu68_handle_access_fault(uint32_t fa, uint32_t fslw, uint32_t pc, const uint32_t *regs) {
    if ((fslw & (1U << 11)) && mmu68_resolve_cow(g_urp, fa) == 0) {
        return 0;
    }
    kcon_printf("\n[68060 MMU FAULT] fa=0x%08x fslw=0x%08x pc=0x%08x\n", fa, fslw, pc);
    if (regs) {
        kcon_printf("[FAULT-REGS] d0=%08x d1=%08x d2=%08x d3=%08x a0=%08x a1=%08x a2=%08x a3=%08x a4=%08x a5=%08x a6=%08x sp=%08x\n",
                    regs[0], regs[1], regs[2], regs[3], regs[8], regs[9],
                    regs[10], regs[11], regs[12], regs[13], regs[14],
                    (uint32_t)(uintptr_t)&regs[19]);
        kcon_printf("[FAULT-STK] ");
        for (int i = 19; i < 39; i++) kcon_printf("%08x ", regs[i]);
        kcon_printf("\n");
        uint32_t a6 = regs[14];
        if (fault_addr_readable(a6, 20U)) {
            uint32_t lnp = *(const uint32_t *)(uintptr_t)(a6 + 10U);
            if (fault_addr_readable(lnp, 32U)) {
                char lname[48];
                const char *s = (const char *)(uintptr_t)lnp;
                int k = 0;
                while (k < 47 && fault_addr_readable(lnp + (uint32_t)k, 1U) && s[k] != '\0') {
                    char c = s[k];
                    lname[k++] = (c >= 32 && c < 127) ? c : '?';
                }
                lname[k] = '\0';
                kcon_printf("[FAULT-A6] lib='%s' (0x%08x)\n", lname, a6);
            }
        }
    }
    if ((pc & 1U) == 0 && fault_addr_readable(pc - 8U, 16U)) {
        const uint16_t *w = (const uint16_t *)(uintptr_t)(pc - 8U);
        kcon_printf("[FAULT-CODE] @pc-8: %04x %04x %04x %04x | @pc: %04x %04x %04x %04x\n",
                    w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
    }
    if (g_last_hunk_seg != 0) {
        kcon_printf("[FAULT-HUNK] stk=0x%08x..0x%08x", g_last_hunk_stk, g_last_hunk_stk + g_last_hunk_stk_sz);
        BPTR s = g_last_hunk_seg;
        for (int hi = 0; hi < 256 && s != 0; hi++) {
            uint32_t np = (uint32_t)s << 2;
            if (!fault_addr_readable(np - 4U, 12U)) break;
            uint32_t total = *(const uint32_t *)(uintptr_t)(np - 4U);
            uint32_t next_b = *(const uint32_t *)(uintptr_t)np;
            uint32_t body = np + 4U;
            if (hi == 0 || hi == 77) {
                kcon_printf(" h%d=0x%08x(sz=0x%x)", hi, body, total);
            }
            if (total >= 8U && pc >= body && pc < (np - 4U) + total) {
                kcon_printf(" pc_hunk=%d off=0x%x(base=0x%08x sz=0x%x)", hi, pc - body, body, total);
            }
            s = (BPTR)next_b;
        }
        kcon_printf("\n");
    }
    return -1;
}

static uint32_t g_urp_now(void) { return g_urp; }

/* Supervisor-only mappings (SRP) used by the PV_HMEM Fast RAM region and the
 * sliding bank aperture. 'len' is rounded up to 4 KiB pages. */
int mmu68_map_super_range(uint32_t va, uint32_t pa, uint32_t len) {
    if (!g_srp) return -1;
    for (uint32_t off = 0; off < len; off += 4096U) {
        if (map_4k(g_srp, va + off, pa + off, 0) != 0) return -12;
    }
    k68_pflusha_asm();
    return 0;
}

void mmu68_unmap_super_range(uint32_t va, uint32_t len) {
    for (uint32_t off = 0; off < len; off += 4096U) {
        uint32_t *pte = lookup_pte(g_srp, va + off);
        if (pte) *pte = 0;
    }
    k68_pflusha_asm();
}

void mmu68_switch_urp(uint32_t urp) {
    if (!urp) urp = g_kernel_urp;
    g_urp = urp;
    k68_set_urp_asm(urp);
}

