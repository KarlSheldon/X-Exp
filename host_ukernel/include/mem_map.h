#ifndef AMIGAOS68K_MEM_MAP_H
#define AMIGAOS68K_MEM_MAP_H

/* Pure (freestanding + host-testable) helpers that classify the UEFI memory map.
 * No ukernel dependencies: only <stdint.h> via bootinfo.h. */

#include "bootinfo.h"

#define MM_4GIB        (4ULL << 30)
#define MM_HCHUNK_SIZE (2ULL << 20)   /* high-pool allocation granule: 2 MiB */

typedef struct {
    uint64_t low_bytes;      /* usable RAM below 4 GiB (part of a region that straddles 4 GiB counts here only for its low part) */
    uint64_t high_bytes;     /* usable RAM at/above 4 GiB */
    uint64_t usable_end;     /* highest end address of any usable region */
    uint64_t ram_end;        /* highest end address of any RAM-like region (usable + loader + runtime + ACPI + persistent) */
    uint64_t high_chunks;    /* number of whole 2 MiB chunks fully inside usable regions >= 4 GiB */
} mm_ram_summary_t;

/* Free-for-the-taking after ExitBootServices (same policy as the low PMM). */
int  mm_is_usable_type(uint32_t type);
/* Anything that is backed by DRAM (and therefore should be identity mapped write-back). */
int  mm_is_ram_type(uint32_t type);

/* Split [start, start+len) at 4 GiB. Returns low/high byte counts. */
void mm_split_at_4g(uint64_t start, uint64_t len, uint64_t *out_low, uint64_t *out_high);

/* Whole 2 MiB chunks of [start, start+len) that lie at/above 4 GiB.
 * *out_first is the chunk index relative to 4 GiB (chunk k covers 4G + k*2M). Returns the count. */
uint64_t mm_high_chunk_range(uint64_t start, uint64_t len, uint64_t *out_first);

void mm_summarize_ram(const BootMemEntry *map, uint32_t count, mm_ram_summary_t *out);

#endif /* AMIGAOS68K_MEM_MAP_H */
