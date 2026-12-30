#ifndef AMIGAOS68K_PV_HMEM_H
#define AMIGAOS68K_PV_HMEM_H

/* PV_HMEM device model ($FF00C000): extended host memory for the 68060 guest.
 *  - Extents ("handles"): committed, lazily backed byte arrays used by the m68k
 *    RAM disk (copy in/out of guest RAM via READ/WRITE).
 *  - Bank window: 68k PA $80000000..$FEFFFFFF (2032 MiB) shows bank BANK_SEL of a
 *    lazily backed bank store; switching flushes the ATC and the JIT.
 * The memory itself comes from an abstract chunk backend: the bare-metal ukernel
 * plugs in the mm.c high pool, host unit tests plug in malloc. */

#include "m68060.h"

typedef struct {
    void    *(*chunk_alloc)(void *ctx);            /* one PV_HMEM_CHUNK block, contents undefined, or NULL */
    void     (*chunk_free)(void *ctx, void *chunk);
    uint64_t (*total_bytes)(void *ctx);
    uint64_t (*free_bytes)(void *ctx);
    void    *(*meta_alloc)(void *ctx, size_t bytes); /* small bookkeeping arrays; must return zeroed memory */
    void     (*meta_free)(void *ctx, void *p);
    void     *ctx;
} pv_hmem_backend_t;

#define PV_HMEM_WIN_CHUNKS (PV_HMEM_WIN_BYTES / PV_HMEM_CHUNK) /* 1016 */
#define PV_HMEM_MAX_BANKS  256U                                  /* 256 x 2032 MiB ~= 508 GiB */

typedef struct {
    bool      used;
    uint64_t  nchunks;   /* committed size */
    uint64_t  backed;    /* chunks currently backed by host memory */
    uint8_t **chunks;    /* nchunks entries, NULL = never written (reads as zero) */
} pv_hmem_extent_t;

typedef struct {
    pv_hmem_backend_t be;
    bool              have_be;
    m68060_cpu_t     *cpu;       /* for ATC/JIT maintenance; may be NULL */
    uint8_t          *ram;       /* guest RAM (PA 0) */
    uint32_t          ram_size;

    uint32_t handle, off_lo, off_hi, len, buf_pa, status, result, bank_sel;
    uint32_t pin_bytes;          /* window prefix pinned to bank 0 (never switched) */

    uint64_t reserved;           /* committed-but-unbacked extent chunks (guaranteed to extents) */
    uint64_t bank_backed;        /* chunks currently backing bank memory */
    bool     window_starved;     /* a window access found no memory (cached as MMIO in ATC) */
    pv_hmem_extent_t ext[PV_HMEM_MAX_HANDLES];
    uint8_t **bank_tab[PV_HMEM_MAX_BANKS];
} pv_hmem_t;

void     pv_hmem_init(pv_hmem_t *h, const pv_hmem_backend_t *be, m68060_cpu_t *cpu,
                      uint8_t *ram, uint32_t ram_size);
void     pv_hmem_shutdown(pv_hmem_t *h);   /* returns every chunk to the backend */
uint32_t pv_hmem_mmio_read(pv_hmem_t *h, uint32_t off);
void     pv_hmem_mmio_write(pv_hmem_t *h, uint32_t off, uint32_t val);

static inline bool pv_hmem_in_window(uint32_t pa) {
    return pa >= PV_HMEM_WIN_BASE_ADDR && (pa - PV_HMEM_WIN_BASE_ADDR) < PV_HMEM_WIN_BYTES;
}
/* Host pointer for [pa, pa+size) inside the bank window (backing it on first touch),
 * or NULL if unbacked / pool exhausted / crosses a chunk. */
uint8_t *pv_hmem_translate(pv_hmem_t *h, uint32_t pa, uint32_t size);

uint32_t pv_hmem_bank_count(const pv_hmem_t *h);
uint64_t pv_hmem_free_bytes(const pv_hmem_t *h);

#endif /* AMIGAOS68K_PV_HMEM_H */
