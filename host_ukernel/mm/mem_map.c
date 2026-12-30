#include "mem_map.h"

/* Pure memory-map arithmetic shared by the bare-metal PMM/high pool (mm.c)
 * and the host unit tests (tests/cpu_m68060/test_m68060.c). */

int mm_is_usable_type(uint32_t type) {
    return type == BI_MEM_CONVENTIONAL || type == BI_MEM_BS_CODE || type == BI_MEM_BS_DATA;
}

int mm_is_ram_type(uint32_t type) {
    switch (type) {
        case BI_MEM_LOADER_CODE: case BI_MEM_LOADER_DATA:
        case BI_MEM_BS_CODE:     case BI_MEM_BS_DATA:
        case BI_MEM_RT_CODE:     case BI_MEM_RT_DATA:
        case BI_MEM_CONVENTIONAL:
        case BI_MEM_ACPI_RECLAIM: case BI_MEM_ACPI_NVS:
        case BI_MEM_PERSISTENT:
            return 1;
        default:
            return 0;
    }
}

void mm_split_at_4g(uint64_t start, uint64_t len, uint64_t *out_low, uint64_t *out_high) {
    uint64_t end = start + len;
    if (end < start) end = ~0ULL; /* overflow guard */
    uint64_t low = 0, high = 0;
    if (start < MM_4GIB) {
        uint64_t lend = end < MM_4GIB ? end : MM_4GIB;
        low = lend - start;
    }
    if (end > MM_4GIB) {
        uint64_t hstart = start > MM_4GIB ? start : MM_4GIB;
        high = end - hstart;
    }
    if (out_low)  *out_low = low;
    if (out_high) *out_high = high;
}

uint64_t mm_high_chunk_range(uint64_t start, uint64_t len, uint64_t *out_first) {
    uint64_t end = start + len;
    if (end < start) end = ~0ULL;
    if (start < MM_4GIB) start = MM_4GIB;
    if (end <= start) { if (out_first) *out_first = 0; return 0; }
    uint64_t c0 = (start - MM_4GIB + MM_HCHUNK_SIZE - 1ULL) / MM_HCHUNK_SIZE;
    uint64_t c1 = (end - MM_4GIB) / MM_HCHUNK_SIZE;
    if (out_first) *out_first = c0;
    return (c1 > c0) ? (c1 - c0) : 0;
}

void mm_summarize_ram(const BootMemEntry *map, uint32_t count, mm_ram_summary_t *out) {
    mm_ram_summary_t s = {0, 0, 0, 0, 0};
    for (uint32_t i = 0; i < count; i++) {
        const BootMemEntry *e = &map[i];
        uint64_t len = e->num_pages * 4096ULL;
        uint64_t end = e->phys_start + len;
        if (len == 0) continue;
        if (mm_is_ram_type(e->type) && end > s.ram_end) s.ram_end = end;
        if (!mm_is_usable_type(e->type)) continue;
        uint64_t lo = 0, hi = 0;
        mm_split_at_4g(e->phys_start, len, &lo, &hi);
        s.low_bytes  += lo;
        s.high_bytes += hi;
        s.high_chunks += mm_high_chunk_range(e->phys_start, len, (uint64_t *)0);
        if (end > s.usable_end) s.usable_end = end;
    }
    if (out) *out = s;
}
