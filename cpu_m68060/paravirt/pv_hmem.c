#include "pv_hmem.h"

#if __STDC_HOSTED__
#include <string.h>
#else
void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
#endif

/* PV_HMEM device model - see pv_hmem.h and the PV_HMEM_* register map in m68060.h.
 *
 * Memory policy (one shared chunk pool, 2 MiB granules):
 *  - ALLOC commits N chunks to an extent: the commit is subtracted from FREE at once
 *    (h->reserved), but host chunks are only taken on the first WRITE that touches
 *    them. Unbacked chunks read as zero; a partially written chunk is zero-filled
 *    when it gets backed. ZERO releases fully covered chunks back to the pool.
 *  - Bank memory is best effort: a window chunk is backed (and zeroed) on first
 *    access only if the pool still has more free chunks than outstanding extent
 *    commits, so banks can never steal memory promised to a RAM disk. Bank contents
 *    persist across bank switches until BANK_RELEASE.
 *  - Every bank switch / bank release flushes the 68060 ATC and the JIT cache.
 *    Code in the window is never JIT-compiled (outside JIT page tracking), so it
 *    is always interpreted. */

static inline uint64_t hm_be_free_chunks(const pv_hmem_t *h) {
    return h->have_be ? h->be.free_bytes(h->be.ctx) / PV_HMEM_CHUNK : 0;
}

uint64_t pv_hmem_free_bytes(const pv_hmem_t *h) {
    uint64_t fc = hm_be_free_chunks(h);
    return (fc > h->reserved) ? (fc - h->reserved) * (uint64_t)PV_HMEM_CHUNK : 0;
}

uint32_t pv_hmem_bank_count(const pv_hmem_t *h) {
    if (!h->have_be) return 0;
    uint64_t total = h->be.total_bytes(h->be.ctx);
    uint64_t n = (total + PV_HMEM_WIN_BYTES - 1ULL) / PV_HMEM_WIN_BYTES;
    return (uint32_t)(n > PV_HMEM_MAX_BANKS ? PV_HMEM_MAX_BANKS : n);
}

static void hm_flush_cpu(pv_hmem_t *h) {
    if (!h->cpu) return;
    m68060_atc_flush_all(h->cpu);
    m68060_jit_flush(h->cpu);
    h->window_starved = false;
}

void pv_hmem_init(pv_hmem_t *h, const pv_hmem_backend_t *be, m68060_cpu_t *cpu,
                  uint8_t *ram, uint32_t ram_size) {
    memset(h, 0, sizeof(*h));
    if (be && be->chunk_alloc && be->chunk_free && be->total_bytes && be->free_bytes &&
        be->meta_alloc && be->meta_free) {
        h->be = *be;
        h->have_be = true;
    }
    h->cpu = cpu;
    h->ram = ram;
    h->ram_size = ram_size;
}

static void hm_extent_release(pv_hmem_t *h, pv_hmem_extent_t *x) {
    if (!x->used) return;
    if (x->chunks) {
        for (uint64_t i = 0; i < x->nchunks; i++) {
            if (x->chunks[i]) h->be.chunk_free(h->be.ctx, x->chunks[i]);
        }
        h->be.meta_free(h->be.ctx, x->chunks);
    }
    h->reserved -= (x->nchunks - x->backed);
    memset(x, 0, sizeof(*x));
}

static void hm_bank_release(pv_hmem_t *h, uint32_t bank) {
    uint8_t **tab = h->bank_tab[bank];
    if (!tab) return;
    for (uint32_t i = 0; i < PV_HMEM_WIN_CHUNKS; i++) {
        if (tab[i]) { h->be.chunk_free(h->be.ctx, tab[i]); tab[i] = NULL; h->bank_backed--; }
    }
    h->be.meta_free(h->be.ctx, tab);
    h->bank_tab[bank] = NULL;
}

void pv_hmem_shutdown(pv_hmem_t *h) {
    if (!h->have_be) return;
    for (uint32_t i = 0; i < PV_HMEM_MAX_HANDLES; i++) hm_extent_release(h, &h->ext[i]);
    for (uint32_t b = 0; b < PV_HMEM_MAX_BANKS; b++) hm_bank_release(h, b);
    hm_flush_cpu(h);
}

uint8_t *pv_hmem_translate(pv_hmem_t *h, uint32_t pa, uint32_t size) {
    if (!h->have_be || !pv_hmem_in_window(pa)) return NULL;
    uint32_t rel = pa - PV_HMEM_WIN_BASE_ADDR;
    uint32_t ci = rel / PV_HMEM_CHUNK;
    uint32_t co = rel % PV_HMEM_CHUNK;
    if (size == 0 || (uint64_t)co + size > PV_HMEM_CHUNK) return NULL;
    uint32_t bank = (rel < h->pin_bytes) ? 0U : h->bank_sel;
    if (bank >= pv_hmem_bank_count(h)) { h->window_starved = true; return NULL; }
    uint8_t **tab = h->bank_tab[bank];
    if (!tab) {
        tab = (uint8_t **)h->be.meta_alloc(h->be.ctx, PV_HMEM_WIN_CHUNKS * sizeof(uint8_t *));
        if (!tab) { h->window_starved = true; return NULL; }
        h->bank_tab[bank] = tab;
    }
    if (!tab[ci]) {
        if (hm_be_free_chunks(h) <= h->reserved) { h->window_starved = true; return NULL; }
        uint8_t *c = (uint8_t *)h->be.chunk_alloc(h->be.ctx);
        if (!c) { h->window_starved = true; return NULL; }
        memset(c, 0, PV_HMEM_CHUNK);
        tab[ci] = c;
        h->bank_backed++;
    }
    return tab[ci] + co;
}

static pv_hmem_extent_t *hm_get_extent(pv_hmem_t *h, uint32_t handle) {
    if (handle == 0 || handle > PV_HMEM_MAX_HANDLES) return NULL;
    pv_hmem_extent_t *x = &h->ext[handle - 1U];
    return x->used ? x : NULL;
}

static void hm_guest_written(pv_hmem_t *h, uint32_t pa, uint32_t len) {
    if (!h->cpu || !h->cpu->jit || len == 0) return;
    uint32_t pg0 = pa >> 12;
    uint32_t pg1 = (pa + len - 1U) >> 12;
    for (uint32_t pg = pg0; pg <= pg1; pg++) {
        if (m68060_jit_page_has_code(h->cpu, pg << 12)) m68060_jit_on_write(h->cpu, pg << 12, 4096U);
    }
}

/* Validate HANDLE/OFF/LEN (+BUF_PA when needs_buf). Returns status. */
static uint32_t hm_check_xfer(pv_hmem_t *h, pv_hmem_extent_t **out_x, uint64_t *out_off, bool needs_buf) {
    pv_hmem_extent_t *x = hm_get_extent(h, h->handle);
    if (!x) return PV_HMEM_ST_EBADH;
    uint64_t off = ((uint64_t)h->off_hi << 32) | h->off_lo;
    uint64_t len = h->len;
    if (len > PV_HMEM_MAX_XFER) return PV_HMEM_ST_EINVAL;
    uint64_t size = x->nchunks * (uint64_t)PV_HMEM_CHUNK;
    if (off > size || len > size - off) return PV_HMEM_ST_EBOUNDS;
    if (needs_buf && ((uint64_t)h->buf_pa + len > (uint64_t)h->ram_size)) return PV_HMEM_ST_EBOUNDS;
    *out_x = x;
    *out_off = off;
    return PV_HMEM_ST_OK;
}

static uint32_t hm_cmd_alloc(pv_hmem_t *h) {
    uint64_t mib = h->len;
    if (mib == 0) return PV_HMEM_ST_EINVAL;
    uint64_t n = (mib * (1ULL << 20) + PV_HMEM_CHUNK - 1ULL) / PV_HMEM_CHUNK;
    uint32_t slot = PV_HMEM_MAX_HANDLES;
    for (uint32_t i = 0; i < PV_HMEM_MAX_HANDLES; i++) if (!h->ext[i].used) { slot = i; break; }
    if (slot == PV_HMEM_MAX_HANDLES) return PV_HMEM_ST_ENOMEM;
    uint64_t fc = hm_be_free_chunks(h);
    if (fc < h->reserved || n > fc - h->reserved) return PV_HMEM_ST_ENOMEM;
    uint8_t **tab = (uint8_t **)h->be.meta_alloc(h->be.ctx, (size_t)(n * sizeof(uint8_t *)));
    if (!tab) return PV_HMEM_ST_ENOMEM;
    pv_hmem_extent_t *x = &h->ext[slot];
    x->used = true;
    x->nchunks = n;
    x->backed = 0;
    x->chunks = tab;
    h->reserved += n;
    h->result = slot + 1U;
    return PV_HMEM_ST_OK;
}

static uint32_t hm_cmd_rw(pv_hmem_t *h, bool is_write) {
    pv_hmem_extent_t *x = NULL;
    uint64_t off = 0;
    uint32_t st = hm_check_xfer(h, &x, &off, true);
    if (st != PV_HMEM_ST_OK) return st;
    uint32_t len = h->len, done = 0;
    while (done < len) {
        uint64_t pos = off + done;
        uint64_t ci = pos / PV_HMEM_CHUNK;
        uint32_t co = (uint32_t)(pos % PV_HMEM_CHUNK);
        uint32_t n = PV_HMEM_CHUNK - co;
        if (n > len - done) n = len - done;
        uint8_t *g = h->ram + h->buf_pa + done;
        if (is_write) {
            if (!x->chunks[ci]) {
                uint8_t *c = (uint8_t *)h->be.chunk_alloc(h->be.ctx);
                if (!c) return PV_HMEM_ST_ENOMEM; /* backend shrank below commit */
                if (co != 0 || n != PV_HMEM_CHUNK) memset(c, 0, PV_HMEM_CHUNK);
                x->chunks[ci] = c;
                x->backed++;
                h->reserved--;
            }
            memcpy(x->chunks[ci] + co, g, n);
        } else {
            if (x->chunks[ci]) memcpy(g, x->chunks[ci] + co, n);
            else memset(g, 0, n);
        }
        done += n;
    }
    if (!is_write) hm_guest_written(h, h->buf_pa, len);
    return PV_HMEM_ST_OK;
}

static uint32_t hm_cmd_zero(pv_hmem_t *h) {
    pv_hmem_extent_t *x = NULL;
    uint64_t off = 0;
    uint32_t st = hm_check_xfer(h, &x, &off, false);
    if (st != PV_HMEM_ST_OK) return st;
    uint32_t len = h->len, done = 0;
    while (done < len) {
        uint64_t pos = off + done;
        uint64_t ci = pos / PV_HMEM_CHUNK;
        uint32_t co = (uint32_t)(pos % PV_HMEM_CHUNK);
        uint32_t n = PV_HMEM_CHUNK - co;
        if (n > len - done) n = len - done;
        if (x->chunks[ci]) {
            if (co == 0 && n == PV_HMEM_CHUNK) { /* whole chunk: give memory back, keep commit */
                h->be.chunk_free(h->be.ctx, x->chunks[ci]);
                x->chunks[ci] = NULL;
                x->backed--;
                h->reserved++;
            } else {
                memset(x->chunks[ci] + co, 0, n);
            }
        }
        done += n;
    }
    return PV_HMEM_ST_OK;
}

static uint32_t hm_map_bank(pv_hmem_t *h, uint32_t bank) {
    if (bank >= pv_hmem_bank_count(h)) return PV_HMEM_ST_EINVAL;
    if (bank != h->bank_sel) {
        h->bank_sel = bank;
        hm_flush_cpu(h);
    }
    return PV_HMEM_ST_OK;
}

static void hm_cmd(pv_hmem_t *h, uint32_t cmd) {
    h->result = 0;
    if (!h->have_be) { h->status = PV_HMEM_ST_ENODEV; return; }
    switch (cmd) {
        case PV_HMEM_CMD_ALLOC: h->status = hm_cmd_alloc(h); break;
        case PV_HMEM_CMD_FREE: {
            pv_hmem_extent_t *x = hm_get_extent(h, h->handle);
            if (!x) { h->status = PV_HMEM_ST_EBADH; break; }
            hm_extent_release(h, x);
            if (h->window_starved) hm_flush_cpu(h); /* let starved window pages retry */
            h->status = PV_HMEM_ST_OK;
            break;
        }
        case PV_HMEM_CMD_READ:  h->status = hm_cmd_rw(h, false); break;
        case PV_HMEM_CMD_WRITE: h->status = hm_cmd_rw(h, true); break;
        case PV_HMEM_CMD_ZERO:  h->status = hm_cmd_zero(h); break;
        case PV_HMEM_CMD_MAP_BANK: h->status = hm_map_bank(h, h->off_lo); break;
        case PV_HMEM_CMD_INFO: {
            uint32_t n = 0;
            for (uint32_t i = 0; i < PV_HMEM_MAX_HANDLES; i++) n += h->ext[i].used ? 1U : 0U;
            h->result = n;
            h->status = PV_HMEM_ST_OK;
            break;
        }
        case PV_HMEM_CMD_QUERY_SIZE: {
            pv_hmem_extent_t *x = hm_get_extent(h, h->handle);
            if (!x) { h->status = PV_HMEM_ST_EBADH; break; }
            h->result = (uint32_t)((x->nchunks * (uint64_t)PV_HMEM_CHUNK) >> 20);
            h->status = PV_HMEM_ST_OK;
            break;
        }
        case PV_HMEM_CMD_BANK_RELEASE: {
            uint32_t bank = h->off_lo;
            if (bank >= PV_HMEM_MAX_BANKS || (bank == 0 && h->pin_bytes)) { h->status = PV_HMEM_ST_EINVAL; break; }
            hm_bank_release(h, bank);
            if (bank == h->bank_sel) hm_flush_cpu(h);
            h->status = PV_HMEM_ST_OK;
            break;
        }
        default: h->status = PV_HMEM_ST_EINVAL; break;
    }
}

uint32_t pv_hmem_mmio_read(pv_hmem_t *h, uint32_t off) {
    switch (off) {
        case PV_HMEM_TOTAL_LO:   return h->have_be ? (uint32_t)h->be.total_bytes(h->be.ctx) : 0U;
        case PV_HMEM_TOTAL_HI:   return h->have_be ? (uint32_t)(h->be.total_bytes(h->be.ctx) >> 32) : 0U;
        case PV_HMEM_FREE_LO:    return (uint32_t)pv_hmem_free_bytes(h);
        case PV_HMEM_FREE_HI:    return (uint32_t)(pv_hmem_free_bytes(h) >> 32);
        case PV_HMEM_WIN_BASE:   return PV_HMEM_WIN_BASE_ADDR;
        case PV_HMEM_WIN_SIZE:   return PV_HMEM_WIN_BYTES;
        case PV_HMEM_BANK_SEL:   return h->bank_sel;
        case PV_HMEM_BANK_COUNT: return pv_hmem_bank_count(h);
        case PV_HMEM_HANDLE:     return h->handle;
        case PV_HMEM_OFF_LO:     return h->off_lo;
        case PV_HMEM_OFF_HI:     return h->off_hi;
        case PV_HMEM_LEN:        return h->len;
        case PV_HMEM_BUF_PA:     return h->buf_pa;
        case PV_HMEM_STATUS:     return h->status;
        case PV_HMEM_RESULT:     return h->result;
        case PV_HMEM_PIN_BYTES:  return h->pin_bytes;
    }
    return 0;
}

void pv_hmem_mmio_write(pv_hmem_t *h, uint32_t off, uint32_t val) {
    switch (off) {
        case PV_HMEM_BANK_SEL:
            h->status = h->have_be ? hm_map_bank(h, val) : PV_HMEM_ST_ENODEV;
            break;
        case PV_HMEM_HANDLE: h->handle = val; break;
        case PV_HMEM_OFF_LO: h->off_lo = val; break;
        case PV_HMEM_OFF_HI: h->off_hi = val; break;
        case PV_HMEM_LEN:    h->len = val; break;
        case PV_HMEM_BUF_PA: h->buf_pa = val; break;
        case PV_HMEM_CMD:    hm_cmd(h, val); break;
        case PV_HMEM_PIN_BYTES: {
            uint64_t v = ((uint64_t)val + PV_HMEM_CHUNK - 1ULL) & ~((uint64_t)PV_HMEM_CHUNK - 1ULL);
            if (v > PV_HMEM_WIN_BYTES) v = PV_HMEM_WIN_BYTES;
            if ((uint32_t)v != h->pin_bytes) { h->pin_bytes = (uint32_t)v; hm_flush_cpu(h); }
            h->status = PV_HMEM_ST_OK;
            break;
        }
        default: break;
    }
}
