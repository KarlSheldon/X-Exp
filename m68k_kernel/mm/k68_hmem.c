/*
 * Clean-room 68060 kernel driver for PV_HMEM ($FF00C000): extended PC memory.
 * Implements extents (>4 GiB), 2032 MiB bank switching + 16 MiB supervisor
 * aperture, pinned bank-0 Exec Fast RAM, prefs persistence, and highmem.library.
 */
#include "k68_kernel.h"
#include "k68_hmem.h"

extern void k68_pflusha_asm(void);

#define HM_BOUNCE_SZ   (64U * 1024U)
#define HM_PREFS_PATH  "ENVARC:Sys/highmem.prefs"

static bool     g_hm_present = false;
static uint8_t *g_hm_bounce = NULL;     /* low KHeap (< $00E00000), VA == PA < ram_size */
static uint32_t g_hm_fast_mib = 0;      /* pinned prefix in bank 0 handed to Exec */
static uint32_t g_hm_ap_off = 0xFFFFFFFFU; /* cached bank-window offset mapped at KHM_APERTURE_VA */

static inline uint32_t hm_rd(uint32_t off) { return pv_r32(KPV_HMEM_BASE + off); }
static inline void     hm_wr(uint32_t off, uint32_t val) { pv_w32(KPV_HMEM_BASE + off, val); }

static int hm_status_to_err(uint32_t st) {
    switch (st) {
        case 0: return 0;
        case 1: return -22;  /* EINVAL */
        case 2: return -12;  /* ENOMEM */
        case 3: return -34;  /* ERANGE / EBOUNDS */
        case 4: return -9;   /* EBADF / EBADH */
        case 5: return -19;  /* ENODEV */
        default: return -5;
    }
}

const char *k68_hmem_strerror(int err) {
    switch (err) {
        case 0:   return "OK";
        case -12: return "Out of extended PC memory";
        case -16: return "Resource busy";
        case -19: return "PV_HMEM not available";
        case -22: return "Invalid argument";
        case -34: return "Out of bounds";
        case -9:  return "Invalid handle";
        default:  return "I/O error";
    }
}

bool k68_hmem_init(void) {
    g_hm_present = false;
    g_hm_ap_off = 0xFFFFFFFFU;
    if (hm_rd(KHM_WIN_BASE) != KHM_WIN_BASE_ADDR) return false;
    if (hm_rd(KHM_WIN_SIZE) != KHM_WIN_BYTES) return false;
    if (!g_hm_bounce) g_hm_bounce = (uint8_t *)k68_malloc(HM_BOUNCE_SZ);
    if (!g_hm_bounce || (uint32_t)(uintptr_t)g_hm_bounce >= 0x00E00000U) return false;
    g_hm_present = true;
    k68_hmem_info_t info;
    k68_hmem_get_info(&info);
    kcon_printf("[HMEM68] pool %lu MiB (%lu MiB free), %lu bank(s) x %lu MiB window @ $%08lx\n",
                (unsigned long)(info.total_bytes >> 20),
                (unsigned long)(info.free_bytes >> 20),
                (unsigned long)info.bank_count,
                (unsigned long)(info.win_size >> 20),
                (unsigned long)info.win_base);
    return true;
}

bool k68_hmem_present(void) { return g_hm_present; }

void k68_hmem_get_info(k68_hmem_info_t *out) {
    if (!out) return;
    k68_memset(out, 0, sizeof(*out));
    if (!g_hm_present) return;
    out->present = true;
    hm_wr(KHM_CMD, KHM_CMD_INFO);
    out->handles = hm_rd(KHM_RESULT);
    uint32_t tlo = hm_rd(KHM_TOTAL_LO), thi = hm_rd(KHM_TOTAL_HI);
    uint32_t flo = hm_rd(KHM_FREE_LO),  fhi = hm_rd(KHM_FREE_HI);
    out->total_bytes = ((uint64_t)thi << 32) | tlo;
    out->free_bytes  = ((uint64_t)fhi << 32) | flo;
    out->win_base    = hm_rd(KHM_WIN_BASE);
    out->win_size    = hm_rd(KHM_WIN_SIZE);
    out->bank_count  = hm_rd(KHM_BANK_COUNT);
    out->bank_sel    = hm_rd(KHM_BANK_SEL);
    out->fast_bytes  = exec_fast_total();
    out->fast_free   = exec_fast_free();
    out->rad_count   = (uint32_t)hmem_rad_count();
}

int k68_hmem_alloc(uint32_t mib, uint32_t *out_handle) {
    if (!g_hm_present) return -19;
    if (!mib || !out_handle) return -22;
    hm_wr(KHM_LEN, mib);
    hm_wr(KHM_CMD, KHM_CMD_ALLOC);
    uint32_t st = hm_rd(KHM_STATUS);
    if (st != 0) return hm_status_to_err(st);
    *out_handle = hm_rd(KHM_RESULT);
    return 0;
}

int k68_hmem_free(uint32_t handle) {
    if (!g_hm_present) return -19;
    hm_wr(KHM_HANDLE, handle);
    hm_wr(KHM_CMD, KHM_CMD_FREE);
    return hm_status_to_err(hm_rd(KHM_STATUS));
}

int k68_hmem_size_mib(uint32_t handle, uint32_t *out_mib) {
    if (!g_hm_present) return -19;
    if (!out_mib) return -22;
    hm_wr(KHM_HANDLE, handle);
    hm_wr(KHM_CMD, KHM_CMD_QUERY_SIZE);
    uint32_t st = hm_rd(KHM_STATUS);
    if (st != 0) return hm_status_to_err(st);
    *out_mib = hm_rd(KHM_RESULT);
    return 0;
}

int k68_hmem_read(uint32_t handle, uint64_t off, void *buf, uint32_t len) {
    if (!g_hm_present) return -19;
    if (!buf && len) return -22;
    uint8_t *dst = (uint8_t *)buf;
    uint32_t bpa = (uint32_t)(uintptr_t)g_hm_bounce;
    while (len > 0) {
        uint32_t n = (len > HM_BOUNCE_SZ) ? HM_BOUNCE_SZ : len;
        hm_wr(KHM_HANDLE, handle);
        hm_wr(KHM_OFF_LO, (uint32_t)(off & 0xFFFFFFFFULL));
        hm_wr(KHM_OFF_HI, (uint32_t)(off >> 32));
        hm_wr(KHM_LEN, n);
        hm_wr(KHM_BUF_PA, bpa);
        hm_wr(KHM_CMD, KHM_CMD_READ);
        uint32_t st = hm_rd(KHM_STATUS);
        if (st != 0) return hm_status_to_err(st);
        k68_memcpy(dst, g_hm_bounce, n);
        dst += n; off += n; len -= n;
    }
    return 0;
}

int k68_hmem_write(uint32_t handle, uint64_t off, const void *buf, uint32_t len) {
    if (!g_hm_present) return -19;
    if (!buf && len) return -22;
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t bpa = (uint32_t)(uintptr_t)g_hm_bounce;
    while (len > 0) {
        uint32_t n = (len > HM_BOUNCE_SZ) ? HM_BOUNCE_SZ : len;
        k68_memcpy(g_hm_bounce, src, n);
        hm_wr(KHM_HANDLE, handle);
        hm_wr(KHM_OFF_LO, (uint32_t)(off & 0xFFFFFFFFULL));
        hm_wr(KHM_OFF_HI, (uint32_t)(off >> 32));
        hm_wr(KHM_LEN, n);
        hm_wr(KHM_BUF_PA, bpa);
        hm_wr(KHM_CMD, KHM_CMD_WRITE);
        uint32_t st = hm_rd(KHM_STATUS);
        if (st != 0) return hm_status_to_err(st);
        src += n; off += n; len -= n;
    }
    return 0;
}

int k68_hmem_zero(uint32_t handle, uint64_t off, uint64_t len) {
    if (!g_hm_present) return -19;
    while (len > 0) {
        uint32_t n = (len > KHM_MAX_XFER) ? KHM_MAX_XFER : (uint32_t)len;
        hm_wr(KHM_HANDLE, handle);
        hm_wr(KHM_OFF_LO, (uint32_t)(off & 0xFFFFFFFFULL));
        hm_wr(KHM_OFF_HI, (uint32_t)(off >> 32));
        hm_wr(KHM_LEN, n);
        hm_wr(KHM_CMD, KHM_CMD_ZERO);
        uint32_t st = hm_rd(KHM_STATUS);
        if (st != 0) return hm_status_to_err(st);
        off += n; len -= n;
    }
    return 0;
}

int k68_hmem_select_bank(uint32_t bank) {
    if (!g_hm_present) return -19;
    hm_wr(KHM_BANK_SEL, bank);
    uint32_t st = hm_rd(KHM_STATUS);
    if (st != 0) return hm_status_to_err(st);
    k68_pflusha_asm();
    return 0;
}

uint32_t k68_hmem_current_bank(void) { return g_hm_present ? hm_rd(KHM_BANK_SEL) : 0U; }
uint32_t k68_hmem_bank_count(void)   { return g_hm_present ? hm_rd(KHM_BANK_COUNT) : 0U; }

int k68_hmem_bank_release(uint32_t bank) {
    if (!g_hm_present) return -19;
    hm_wr(KHM_OFF_LO, bank);
    hm_wr(KHM_CMD, KHM_CMD_BANK_RELEASE);
    uint32_t st = hm_rd(KHM_STATUS);
    if (st == 0) k68_pflusha_asm();
    return hm_status_to_err(st);
}

uint32_t k68_hmem_switchable_base(void) {
    return g_hm_present ? hm_rd(KHM_PIN_BYTES) : 0U;
}

void *k68_hmem_window_ptr(uint32_t win_off, uint32_t len) {
    if (!g_hm_present || len == 0 || len > KHM_APERTURE_SZ) return NULL;
    if (win_off >= KHM_WIN_BYTES || len > KHM_WIN_BYTES - win_off) return NULL;
    uint32_t base_off = win_off & ~(KHM_APERTURE_SZ - 1U);
    if (base_off > KHM_WIN_BYTES - KHM_APERTURE_SZ) base_off = KHM_WIN_BYTES - KHM_APERTURE_SZ;
    if (win_off < base_off || (win_off - base_off) + len > KHM_APERTURE_SZ) {
        base_off = win_off & ~0xFFFU;
        if (base_off + KHM_APERTURE_SZ > KHM_WIN_BYTES) base_off = KHM_WIN_BYTES - KHM_APERTURE_SZ;
    }
    if (g_hm_ap_off != base_off) {
        if (mmu68_map_super_range(KHM_APERTURE_VA, KHM_WIN_BASE_ADDR + base_off, KHM_APERTURE_SZ) != 0) {
            return NULL;
        }
        g_hm_ap_off = base_off;
    }
    return (void *)(uintptr_t)(KHM_APERTURE_VA + (win_off - base_off));
}

int k68_hmem_fastram_attach(uint32_t mib) {
    if (!g_hm_present) return -19;
    if (mib == 0) return k68_hmem_fastram_detach();
    if (exec_fast_total() != 0) return -16; /* detach first */
    /* Align to 2 MiB granule; cap at KHM_FASTRAM_MAX_MIB (1024 MiB, <= 2 MiB KHeap PT overhead) */
    uint32_t cap = KHM_FASTRAM_MAX_MIB;
    if (mib > cap) mib = cap;
    mib = (mib + 1U) & ~1U;
    if (mib == 0) mib = 2U;
    uint32_t bytes = mib << 20;
    hm_wr(KHM_PIN_BYTES, bytes);
    if (hm_rd(KHM_STATUS) != 0) return hm_status_to_err(hm_rd(KHM_STATUS));
    uint32_t pinned = hm_rd(KHM_PIN_BYTES);
    if (pinned < bytes) { hm_wr(KHM_PIN_BYTES, 0); return -12; }
    if (mmu68_map_super_range(KHM_WIN_BASE_ADDR, KHM_WIN_BASE_ADDR, pinned) != 0) {
        hm_wr(KHM_PIN_BYTES, 0);
        return -12;
    }
    if (exec_mem_add_fast_region((void *)(uintptr_t)KHM_WIN_BASE_ADDR, pinned) != 0) {
        mmu68_unmap_super_range(KHM_WIN_BASE_ADDR, pinned);
        hm_wr(KHM_PIN_BYTES, 0);
        return -12;
    }
    g_hm_fast_mib = pinned >> 20;
    return 0;
}

int k68_hmem_fastram_detach(void) {
    if (!g_hm_present) return -19;
    uint32_t cur = exec_fast_total();
    if (cur == 0) return 0;
    int rc = exec_mem_remove_fast_region();
    if (rc != 0) return rc;
    mmu68_unmap_super_range(KHM_WIN_BASE_ADDR, cur);
    hm_wr(KHM_PIN_BYTES, 0);
    g_hm_fast_mib = 0;
    k68_pflusha_asm();
    return 0;
}

uint32_t k68_hmem_fastram_mib(void) { return g_hm_fast_mib; }

int k68_hmem_bank_selftest(uint32_t banks, char *report, uint32_t report_sz) {
    if (!g_hm_present) return -19;
    uint32_t bc = k68_hmem_bank_count();
    if (bc == 0) return -19;
    if (banks == 0 || banks > bc) banks = bc;
    if (banks > 8) banks = 8;
    uint32_t saved_bank = k68_hmem_current_bank();
    uint32_t base = k68_hmem_switchable_base();
    /* Test two offsets spanning a 2 MiB chunk boundary */
    uint32_t offs[3] = { base + 0x1000U, base + KHM_CHUNK - 0x100U, base + KHM_CHUNK + 0x2000U };
    if (offs[2] + 64U >= KHM_WIN_BYTES) return -34;

    int fail = 0;
    uint32_t fail_bank = 0, fail_off = 0, exp = 0, got = 0;
    for (uint32_t b = 0; b < banks; b++) {
        if (k68_hmem_select_bank(b) != 0) { fail = -5; fail_bank = b; break; }
        for (int i = 0; i < 3; i++) {
            volatile uint32_t *p = (volatile uint32_t *)k68_hmem_window_ptr(offs[i], 16);
            if (!p) { fail = -12; fail_bank = b; fail_off = offs[i]; break; }
            for (uint32_t k = 0; k < 4; k++) p[k] = 0xB0000000U | (b << 16) | ((uint32_t)i << 8) | k;
        }
        if (fail) break;
    }
    if (!fail) {
        for (uint32_t b = banks; b > 0; b--) {
            uint32_t idx = b - 1U;
            if (k68_hmem_select_bank(idx) != 0) { fail = -5; fail_bank = idx; break; }
            for (int i = 0; i < 3; i++) {
                volatile uint32_t *p = (volatile uint32_t *)k68_hmem_window_ptr(offs[i], 16);
                if (!p) { fail = -12; fail_bank = idx; fail_off = offs[i]; break; }
                for (uint32_t k = 0; k < 4; k++) {
                    uint32_t want = 0xB0000000U | (idx << 16) | ((uint32_t)i << 8) | k;
                    uint32_t v = p[k];
                    if (v != want) { fail = -5; fail_bank = idx; fail_off = offs[i]; exp = want; got = v; break; }
                }
                if (fail) break;
            }
            if (fail) break;
        }
    }
    (void)k68_hmem_select_bank(saved_bank);
    /* Release scratch chunks in banks we touched (never bank 0 while pinned) */
    for (uint32_t b = 1; b < banks; b++) (void)k68_hmem_bank_release(b);
    if (!g_hm_fast_mib) (void)k68_hmem_bank_release(0);

    if (report && report_sz) {
        if (!fail) {
            k68_snprintf(report, report_sz, "PASS: %lu bank(s) verified across 2 MiB boundary (base=+$%lx)",
                         (unsigned long)banks, (unsigned long)base);
        } else {
            k68_snprintf(report, report_sz, "FAIL: bank=%lu off=+$%lx exp=0x%08lx got=0x%08lx (rc=%d)",
                         (unsigned long)fail_bank, (unsigned long)fail_off,
                         (unsigned long)exp, (unsigned long)got, fail);
        }
    }
    return fail;
}

/* ==================== Prefs (ENVARC:Sys/highmem.prefs) ==================== */
void k68_hmem_prefs_defaults(k68_hmem_prefs_t *p) {
    if (!p) return;
    k68_memset(p, 0, sizeof(*p));
    k68_strcpy(p->rad_fs, "PFS3");
    k68_strcpy(p->rad_label, "BigRAM");
}

int k68_hmem_prefs_load(k68_hmem_prefs_t *p, const char *path) {
    k68_hmem_prefs_defaults(p);
    const char *fp = (path && path[0]) ? path : HM_PREFS_PATH;
    char buf[512];
    uint32_t got = 0;
    if (vfs_read_all(fp, buf, sizeof(buf) - 1, &got) != 0 || got == 0) return -2;
    buf[got] = '\0';
    char *s = buf;
    while (*s) {
        char *nl = k68_strchr(s, '\n');
        if (nl) *nl = '\0';
        if (k68_strnicmp(s, "FASTRAM_MIB=", 12) == 0) p->fastram_mib = (uint32_t)k68_atoi(s + 12);
        else if (k68_strnicmp(s, "RAD_MIB=", 8) == 0) p->rad_mib = (uint32_t)k68_atoi(s + 8);
        else if (k68_strnicmp(s, "RAD_FS=", 7) == 0)  k68_strncpy(p->rad_fs, s + 7, sizeof(p->rad_fs) - 1);
        else if (k68_strnicmp(s, "RAD_LABEL=", 10) == 0) k68_strncpy(p->rad_label, s + 10, sizeof(p->rad_label) - 1);
        if (!nl) break;
        s = nl + 1;
    }
    /* Strip trailing \r */
    for (int i = (int)k68_strlen(p->rad_fs) - 1; i >= 0 && p->rad_fs[i] == '\r'; i--) p->rad_fs[i] = '\0';
    for (int i = (int)k68_strlen(p->rad_label) - 1; i >= 0 && p->rad_label[i] == '\r'; i--) p->rad_label[i] = '\0';
    return 0;
}

int k68_hmem_prefs_save(const k68_hmem_prefs_t *p, const char *path) {
    if (!p) return -22;
    const char *fp = (path && path[0]) ? path : HM_PREFS_PATH;
    (void)vfs_mkdir("ENVARC:Sys");
    char buf[256];
    int n = k68_snprintf(buf, sizeof(buf),
                         "FASTRAM_MIB=%lu\nRAD_MIB=%lu\nRAD_FS=%s\nRAD_LABEL=%s\n",
                         (unsigned long)p->fastram_mib,
                         (unsigned long)p->rad_mib,
                         p->rad_fs[0] ? p->rad_fs : "PFS3",
                         p->rad_label[0] ? p->rad_label : "BigRAM");
    return (n > 0) ? vfs_write_all(fp, buf, (uint32_t)n) : -22;
}

void k68_hmem_boot_apply(void) {
    if (!g_hm_present) return;
    k68_hmem_prefs_t p;
    if (k68_hmem_prefs_load(&p, NULL) != 0) return;
    if (p.fastram_mib > 0) {
        if (k68_hmem_fastram_attach(p.fastram_mib) == 0) {
            kcon_printf("[HMEM68] Attached %lu MiB Exec Fast RAM @ $%08x\n",
                        (unsigned long)g_hm_fast_mib, KHM_WIN_BASE_ADDR);
        }
    }
    if (p.rad_mib > 0) {
        char dev[16];
        if (hmem_rad_create(p.rad_mib, p.rad_fs, p.rad_label, dev, sizeof(dev)) == 0) {
            kcon_printf("[HMEM68] Auto-mounted %s: (%lu MiB %s '%s')\n",
                        dev, (unsigned long)p.rad_mib, p.rad_fs, p.rad_label);
        }
    }
}

/* ==================== highmem.library v1.0 LVO Handlers ==================== */
typedef struct {
    uint32_t hm_Present;
    uint32_t hm_TotalLo, hm_TotalHi;
    uint32_t hm_FreeLo, hm_FreeHi;
    uint32_t hm_WinBase, hm_WinSize;
    uint32_t hm_BankCount, hm_BankSel;
    uint32_t hm_Handles;
    uint32_t hm_FastBytes, hm_FastFree;
    uint32_t hm_RadCount;
} hm_abi_info_t;

void hm_lib_get_info(hm_abi_info_t *out) {
    if (!out) return;
    k68_hmem_info_t i;
    k68_hmem_get_info(&i);
    out->hm_Present   = i.present ? 1U : 0U;
    out->hm_TotalLo   = (uint32_t)(i.total_bytes & 0xFFFFFFFFULL);
    out->hm_TotalHi   = (uint32_t)(i.total_bytes >> 32);
    out->hm_FreeLo    = (uint32_t)(i.free_bytes & 0xFFFFFFFFULL);
    out->hm_FreeHi    = (uint32_t)(i.free_bytes >> 32);
    out->hm_WinBase   = i.win_base;
    out->hm_WinSize   = i.win_size;
    out->hm_BankCount = i.bank_count;
    out->hm_BankSel   = i.bank_sel;
    out->hm_Handles   = i.handles;
    out->hm_FastBytes = i.fast_bytes;
    out->hm_FastFree  = i.fast_free;
    out->hm_RadCount  = i.rad_count;
}
uint32_t hm_lib_alloc(uint32_t mib) { uint32_t h = 0; return (k68_hmem_alloc(mib, &h) == 0) ? h : 0U; }
int32_t  hm_lib_free(uint32_t h) { return k68_hmem_free(h); }
int32_t  hm_lib_read(uint32_t h, uint32_t ohi, uint32_t olo, void *buf, uint32_t len) {
    return k68_hmem_read(h, ((uint64_t)ohi << 32) | olo, buf, len);
}
int32_t  hm_lib_write(uint32_t h, uint32_t ohi, uint32_t olo, const void *buf, uint32_t len) {
    return k68_hmem_write(h, ((uint64_t)ohi << 32) | olo, buf, len);
}
int32_t  hm_lib_zero(uint32_t h, uint32_t ohi, uint32_t olo, uint32_t len) {
    return k68_hmem_zero(h, ((uint64_t)ohi << 32) | olo, len);
}
int32_t  hm_lib_select_bank(uint32_t b) { return k68_hmem_select_bank(b); }
uint32_t hm_lib_current_bank(void) { return k68_hmem_current_bank(); }
uint32_t hm_lib_bank_count(void) { return k68_hmem_bank_count(); }
void    *hm_lib_window_ptr(uint32_t off, uint32_t len) { return k68_hmem_window_ptr(off, len); }
int32_t  hm_lib_create_rad(uint32_t mib, const char *fs, const char *lbl) {
    char d[16];
    return hmem_rad_create(mib, fs, lbl, d, sizeof(d));
}
int32_t  hm_lib_remove_rad(const char *dev) { return hmem_rad_remove(dev); }
