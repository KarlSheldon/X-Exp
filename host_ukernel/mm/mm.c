#include "ukernel.h"
#include "mem_map.h"

/* Low bitmap PMM covering 0..4 GiB (1M pages = 128 KiB bitmap). It is kept for
 * DMA buffers, page tables, the SMP trampoline and the 68060 guest RAM. All
 * usable RAM at/above 4 GiB is handed to the extended "high" pool below. */
#define PMM_MAX_PAGES (1024U * 1024U)
static uint8_t  g_pmm_bitmap[PMM_MAX_PAGES / 8];
static uint64_t g_pmm_total_pages = 0;
static uint64_t g_pmm_free_pages  = 0;
static spinlock_t g_pmm_lock = {0};

static inline void bm_set(uint64_t p) { g_pmm_bitmap[p >> 3] |=  (uint8_t)(1U << (p & 7)); }
static inline void bm_clr(uint64_t p) { g_pmm_bitmap[p >> 3] &= (uint8_t)~(1U << (p & 7)); }
static inline int  bm_get(uint64_t p) { return (g_pmm_bitmap[p >> 3] >> (p & 7)) & 1; }

static void pmm_mark_region(uint64_t start, uint64_t len, int used) {
    uint64_t first = start / 4096ULL;
    uint64_t last  = (start + len + 4095ULL) / 4096ULL;
    if (last > PMM_MAX_PAGES) last = PMM_MAX_PAGES;
    for (uint64_t p = first; p < last; p++) {
        int cur = bm_get(p);
        if (used && !cur) {
            bm_set(p);
            if (g_pmm_free_pages > 0) g_pmm_free_pages--;
        } else if (!used && cur) {
            bm_clr(p);
            g_pmm_free_pages++;
        }
    }
}

/* ---------------- Extended (high) memory pool: 2 MiB chunks >= 4 GiB ---------------- */
static uint64_t  *g_hm_bitmap = NULL;      /* bit set = chunk free; chunk k = 4 GiB + k*2 MiB */
static uint64_t   g_hm_span = 0;           /* chunks covered by the bitmap */
static uint64_t   g_hm_total = 0;          /* usable chunks */
static uint64_t   g_hm_free = 0;
static uint64_t   g_hm_hint = 0;
static uint64_t   g_hm_low_used = 0;       /* chunks donated from low PMM */
static int        g_hm_ready = 0;          /* set by hmem_init() once vmm maps high RAM */
static spinlock_t g_hm_lock = {0};
static uint64_t   g_ram_low_bytes = 0, g_ram_high_bytes = 0;

static void hm_set_range(uint64_t first, uint64_t count, int free) {
    for (uint64_t c = first; c < first + count && c < g_hm_span; c++) {
        uint64_t m = 1ULL << (c & 63);
        int cur = (g_hm_bitmap[c >> 6] & m) != 0;
        if (free && !cur)      { g_hm_bitmap[c >> 6] |= m;  g_hm_free++; g_hm_total++; }
        else if (!free && cur) { g_hm_bitmap[c >> 6] &= ~m; g_hm_free--; g_hm_total--; }
    }
}

/* Withdraw any chunk that overlaps [start, start+len) (boot modules loaded high etc.) */
static void hm_reserve(uint64_t start, uint64_t len) {
    if (!g_hm_bitmap || len == 0) return;
    uint64_t end = start + len;
    if (end <= MM_4GIB) return;
    if (start < MM_4GIB) start = MM_4GIB;
    uint64_t c0 = (start - MM_4GIB) / MM_HCHUNK_SIZE;
    uint64_t c1 = (end - MM_4GIB + MM_HCHUNK_SIZE - 1ULL) / MM_HCHUNK_SIZE;
    hm_set_range(c0, c1 - c0, 0);
}

static void hm_pool_init(const BootInfo *bi, const mm_ram_summary_t *sum) {
    if (sum->usable_end <= MM_4GIB) return;
    g_hm_span = (sum->usable_end - MM_4GIB) / MM_HCHUNK_SIZE;
    if (g_hm_span == 0) return;
    uint64_t words = (g_hm_span + 63ULL) / 64ULL;
    uint64_t pages = (words * 8ULL + 4095ULL) / 4096ULL;
    g_hm_bitmap = (uint64_t *)(uintptr_t)pmm_alloc_pages((size_t)pages); /* zeroed => all used */
    if (!g_hm_bitmap) { g_hm_span = 0; return; }
    for (uint32_t i = 0; i < bi->mmap_count; i++) {
        const BootMemEntry *e = &bi->mmap[i];
        if (!mm_is_usable_type(e->type)) continue;
        uint64_t first = 0;
        uint64_t n = mm_high_chunk_range(e->phys_start, e->num_pages * 4096ULL, &first);
        if (n) hm_set_range(first, n, 1);
    }
    hm_reserve(bi->kernel_phys_base, bi->kernel_size);
    hm_reserve((uint64_t)(uintptr_t)bi, sizeof(BootInfo));
    hm_reserve(bi->kickstart_rom.phys_addr, bi->kickstart_rom.size);
    hm_reserve(bi->kickstart_ext.phys_addr, bi->kickstart_ext.size);
    hm_reserve(bi->initrd.phys_addr, bi->initrd.size);
    for (uint32_t i = 0; i < bi->num_kmods; i++) hm_reserve(bi->kmods[i].phys_addr, bi->kmods[i].size);
    hm_reserve(bi->fb.fb_phys, bi->fb.fb_size);
}

static uint64_t hm_low_donatable_chunks(void) {
    uint64_t fb = pmm_free_bytes();
    return (fb > HMEM_LOW_RESERVE) ? (fb - HMEM_LOW_RESERVE) / HMEM_CHUNK_SIZE : 0;
}

void hmem_init(const BootInfo *bi) {
    (void)bi;
    g_hm_ready = 1;
    kprintf("[HMEM] pool: %lu MiB free (high %lu MiB in %lu x 2 MiB chunks, low donatable %lu MiB)\n",
            (unsigned long)(hmem_free_bytes() >> 20),
            (unsigned long)((g_hm_free * HMEM_CHUNK_SIZE) >> 20),
            (unsigned long)g_hm_total,
            (unsigned long)((hm_low_donatable_chunks() * HMEM_CHUNK_SIZE) >> 20));
}

uint64_t hmem_alloc_chunk(void) {
    if (!g_hm_ready) return 0;
    uint64_t f = spin_lock_irqsave(&g_hm_lock);
    if (g_hm_free > 0) {
        uint64_t words = (g_hm_span + 63ULL) / 64ULL;
        for (uint64_t n = 0; n < words; n++) {
            uint64_t w = (g_hm_hint + n) % words;
            uint64_t bits = g_hm_bitmap[w];
            if (!bits) continue;
            uint64_t b = (uint64_t)__builtin_ctzll(bits);
            uint64_t c = w * 64ULL + b;
            if (c >= g_hm_span) continue;
            g_hm_bitmap[w] &= ~(1ULL << b);
            g_hm_free--;
            g_hm_hint = w;
            spin_unlock_irqrestore(&g_hm_lock, f);
            return MM_4GIB + c * MM_HCHUNK_SIZE;
        }
    }
    spin_unlock_irqrestore(&g_hm_lock, f);
    /* High pool exhausted (or absent): donate low RAM above the DMA reserve */
    if (hm_low_donatable_chunks() == 0) return 0;
    uint64_t phys = pmm_alloc_pages((size_t)(HMEM_CHUNK_SIZE / 4096ULL));
    if (phys) {
        f = spin_lock_irqsave(&g_hm_lock);
        g_hm_low_used++;
        spin_unlock_irqrestore(&g_hm_lock, f);
    }
    return phys;
}

void hmem_free_chunk(uint64_t phys) {
    if (!phys) return;
    if (phys < MM_4GIB) {
        pmm_free_pages(phys, (size_t)(HMEM_CHUNK_SIZE / 4096ULL));
        uint64_t f = spin_lock_irqsave(&g_hm_lock);
        if (g_hm_low_used) g_hm_low_used--;
        spin_unlock_irqrestore(&g_hm_lock, f);
        return;
    }
    uint64_t c = (phys - MM_4GIB) / MM_HCHUNK_SIZE;
    if (c >= g_hm_span) return;
    uint64_t f = spin_lock_irqsave(&g_hm_lock);
    uint64_t m = 1ULL << (c & 63);
    if (!(g_hm_bitmap[c >> 6] & m)) { g_hm_bitmap[c >> 6] |= m; g_hm_free++; }
    spin_unlock_irqrestore(&g_hm_lock, f);
}

uint64_t hmem_total_bytes(void) {
    return (g_hm_total + g_hm_low_used + hm_low_donatable_chunks()) * HMEM_CHUNK_SIZE;
}
uint64_t hmem_free_bytes(void) {
    return (g_hm_free + hm_low_donatable_chunks()) * HMEM_CHUNK_SIZE;
}

uint64_t mm_total_ram_bytes(void) { return g_ram_low_bytes + g_ram_high_bytes; }

void pmm_init(const BootInfo *bi) {
    kmemset(g_pmm_bitmap, 0xFF, sizeof(g_pmm_bitmap));
    g_pmm_total_pages = 0;
    g_pmm_free_pages = 0;

    mm_ram_summary_t sum;
    mm_summarize_ram(bi->mmap, bi->mmap_count, &sum);
    g_ram_low_bytes  = sum.low_bytes;
    g_ram_high_bytes = sum.high_bytes;

    for (uint32_t i = 0; i < bi->mmap_count; i++) {
        const BootMemEntry *e = &bi->mmap[i];
        if (mm_is_usable_type(e->type)) {
            uint64_t len = e->num_pages * 4096ULL;
            uint64_t lo = 0;
            mm_split_at_4g(e->phys_start, len, &lo, NULL);
            if (lo) {
                /* Only the part below 4 GiB belongs to the low PMM (fixes straddle over-count) */
                pmm_mark_region(e->phys_start, lo, 0);
                g_pmm_total_pages += lo / 4096ULL;
            }
        }
    }

    /* Protect low 1 MiB (real-mode trampoline, IVT, EBDA) */
    pmm_mark_region(0, 0x100000ULL, 1);
    /* Protect kernel image */
    pmm_mark_region(bi->kernel_phys_base, bi->kernel_size, 1);
    /* Protect BootInfo & loaded modules */
    pmm_mark_region((uint64_t)(uintptr_t)bi, sizeof(BootInfo), 1);
    if (bi->kickstart_rom.phys_addr) pmm_mark_region(bi->kickstart_rom.phys_addr, bi->kickstart_rom.size, 1);
    if (bi->kickstart_ext.phys_addr) pmm_mark_region(bi->kickstart_ext.phys_addr, bi->kickstart_ext.size, 1);
    if (bi->initrd.phys_addr)        pmm_mark_region(bi->initrd.phys_addr, bi->initrd.size, 1);
    for (uint32_t i = 0; i < bi->num_kmods; i++) {
        pmm_mark_region(bi->kmods[i].phys_addr, bi->kmods[i].size, 1);
    }
    if (bi->fb.fb_phys && bi->fb.fb_phys < (4ULL << 30)) {
        pmm_mark_region(bi->fb.fb_phys, bi->fb.fb_size, 1);
    }
    /* Reserve 0x8000 explicitly for SMP AP trampoline */
    pmm_mark_region(0x8000, 0x2000, 1);

    hm_pool_init(bi, &sum);
    kprintf("[PMM] total RAM: %lu MiB (low %lu MiB, high %lu MiB)\n",
            (unsigned long)((sum.low_bytes + sum.high_bytes) >> 20),
            (unsigned long)(sum.low_bytes >> 20),
            (unsigned long)(sum.high_bytes >> 20));
}

uint64_t pmm_alloc_pages(size_t count) {
    if (count == 0) count = 1;
    uint64_t f = spin_lock_irqsave(&g_pmm_lock);
    uint64_t run = 0;
    uint64_t start = 0;
    /* Start above 1 MiB so DMA buffers stay cleanly in low 4 GiB RAM */
    for (uint64_t p = 256; p < PMM_MAX_PAGES; p++) {
        if (!bm_get(p)) {
            if (run == 0) start = p;
            run++;
            if (run == count) {
                for (uint64_t k = 0; k < count; k++) bm_set(start + k);
                g_pmm_free_pages -= count;
                spin_unlock_irqrestore(&g_pmm_lock, f);
                uint64_t phys = start * 4096ULL;
                kmemset((void *)phys, 0, count * 4096ULL);
                return phys;
            }
        } else {
            run = 0;
        }
    }
    spin_unlock_irqrestore(&g_pmm_lock, f);
    kprintf("[PMM] Out of physical pages (requested %lu)\n", (unsigned long)count);
    return 0;
}

void pmm_free_pages(uint64_t phys, size_t count) {
    uint64_t f = spin_lock_irqsave(&g_pmm_lock);
    uint64_t start = phys / 4096ULL;
    for (size_t k = 0; k < count && (start + k) < PMM_MAX_PAGES; k++) {
        if (bm_get(start + k)) {
            bm_clr(start + k);
            g_pmm_free_pages++;
        }
    }
    spin_unlock_irqrestore(&g_pmm_lock, f);
}

uint64_t pmm_total_bytes(void) { return g_pmm_total_pages * 4096ULL; }
uint64_t pmm_free_bytes(void)  { return g_pmm_free_pages  * 4096ULL; }

/* 4-level paging: identity map 0..4 GiB (2 MiB huge pages), then every RAM
 * region above 4 GiB (1 GiB pages when CPUID.80000001h:EDX[26] is set, else
 * 2 MiB pages), plus dynamic 4 KiB MMIO mappings above 4 GiB (PCIe 64-bit BARs /
 * ECAM / GOP). Huge pages are split on demand when a 4 KiB mapping lands in them. */
static uint64_t *g_pml4 = NULL;
static spinlock_t g_vmm_lock = {0};

#define VMM_PS        (1ULL << 7)
#define VMM_ADDR_MASK 0x000FFFFFFFFFF000ULL

/* tbl: table whose entries each span 'span' bytes (512 GiB for PML4, 1 GiB for PDPT,
 * 2 MiB for PD). Returns the next-level table, allocating or splitting a huge page. */
static uint64_t *vmm_next_table(uint64_t *tbl, size_t idx, uint64_t flags, uint64_t span) {
    uint64_t ent = tbl[idx];
    if (ent & VMM_PRESENT) {
        if (!(ent & VMM_PS)) return (uint64_t *)(uintptr_t)(ent & VMM_ADDR_MASK);
        if (span != (1ULL << 30) && span != (2ULL << 20)) return NULL;
        /* Split huge page into 512 equivalent smaller mappings */
        uint64_t next = pmm_alloc_pages(1);
        if (!next) kpanic("VMM out of page table memory (split)");
        uint64_t *nt = (uint64_t *)(uintptr_t)next;
        uint64_t base = ent & VMM_ADDR_MASK & ~(span - 1ULL);
        uint64_t keep = (ent & 0x1FULL) | (ent & VMM_NOEXEC) | VMM_PRESENT; /* P/W/U/PWT/PCD/NX */
        uint64_t sub  = span / 512ULL;
        for (uint64_t i = 0; i < 512; i++) {
            nt[i] = (base + i * sub) | keep | (span == (1ULL << 30) ? VMM_PS : 0);
        }
        tbl[idx] = next | VMM_PRESENT | VMM_WRITABLE | (ent & VMM_USER);
        return nt;
    }
    uint64_t next = pmm_alloc_pages(1);
    if (!next) kpanic("VMM out of page table memory");
    tbl[idx] = next | flags | VMM_PRESENT | VMM_WRITABLE;
    return (uint64_t *)(uintptr_t)next;
}

static int cpu_has_1g_pages(void) {
    uint32_t a = 0x80000000U, b = 0, c = 0, d = 0;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    if (a < 0x80000001U) return 0;
    a = 0x80000001U; b = c = d = 0;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    return (d >> 26) & 1U;
}

/* Identity map [start, end) (2 MiB aligned) write-back with 1 GiB / 2 MiB pages.
 * Called before CR3 switch only, so no locking / invlpg needed. */
static void vmm_map_ram_range(uint64_t start, uint64_t end, int use_1g) {
    uint64_t a = start;
    while (a < end) {
        size_t i4 = (a >> 39) & 0x1FF, i3 = (a >> 30) & 0x1FF, i2 = (a >> 21) & 0x1FF;
        uint64_t *pdpt = vmm_next_table(g_pml4, i4, 0, 1ULL << 39);
        if (use_1g && !(pdpt[i3] & VMM_PRESENT) &&
            (a & ((1ULL << 30) - 1ULL)) == 0 && a + (1ULL << 30) <= end) {
            pdpt[i3] = a | VMM_PRESENT | VMM_WRITABLE | VMM_PS;
            a += 1ULL << 30;
            continue;
        }
        if ((pdpt[i3] & VMM_PRESENT) && (pdpt[i3] & VMM_PS)) { /* already covered by 1 GiB page */
            a = (a | ((1ULL << 30) - 1ULL)) + 1ULL;
            continue;
        }
        uint64_t *pd = vmm_next_table(pdpt, i3, 0, 1ULL << 30);
        if (!(pd[i2] & VMM_PRESENT)) pd[i2] = a | VMM_PRESENT | VMM_WRITABLE | VMM_PS;
        a += 2ULL << 20;
    }
}

static bool g_pat_wc = false;

static void vmm_init_pat(void) {
    uint32_t a = 1U, b = 0, c = 0, d = 0;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    if (!((d >> 16) & 1U)) { g_pat_wc = false; return; } /* No PAT support */
    uint64_t pat = rdmsr(0x277U);
    /* Set PAT4 (bits 39:32, selected by PTE bit 7=PAT, PWT=0, PCD=0) to 0x01 (Write-Combining) */
    pat = (pat & ~(0xFFULL << 32)) | (0x01ULL << 32);
    wrmsr(0x277U, pat);
    g_pat_wc = true;
}

void vmm_init(const BootInfo *bi) {
    g_pml4 = (uint64_t *)(uintptr_t)pmm_alloc_pages(1);
    uint64_t *pdpt = (uint64_t *)(uintptr_t)pmm_alloc_pages(1);
    g_pml4[0] = (uint64_t)(uintptr_t)pdpt | VMM_PRESENT | VMM_WRITABLE;

    /* Identity map 0..4 GiB using four 1 GiB PDs of 2 MiB huge pages */
    for (int g = 0; g < 4; g++) {
        uint64_t *pd = (uint64_t *)(uintptr_t)pmm_alloc_pages(1);
        pdpt[g] = (uint64_t)(uintptr_t)pd | VMM_PRESENT | VMM_WRITABLE;
        for (int i = 0; i < 512; i++) {
            uint64_t phys = ((uint64_t)g << 30) | ((uint64_t)i << 21);
            pd[i] = phys | VMM_PRESENT | VMM_WRITABLE | (1ULL << 7);
        }
    }

    /* Identity map all RAM above 4 GiB (holes / 64-bit BAR windows stay unmapped) */
    int use_1g = cpu_has_1g_pages();
    uint64_t mapped = 0;
    for (uint32_t i = 0; i < bi->mmap_count; i++) {
        const BootMemEntry *e = &bi->mmap[i];
        if (!mm_is_ram_type(e->type)) continue;
        uint64_t s = e->phys_start, en = e->phys_start + e->num_pages * 4096ULL;
        if (en <= MM_4GIB) continue;
        if (s < MM_4GIB) s = MM_4GIB;
        s &= ~((2ULL << 20) - 1ULL);
        en = (en + (2ULL << 20) - 1ULL) & ~((2ULL << 20) - 1ULL);
        vmm_map_ram_range(s, en, use_1g);
        mapped += en - s;
    }
    if (mapped) {
        kprintf("[VMM] identity-mapped %lu MiB RAM above 4 GiB using %s pages\n",
                (unsigned long)(mapped >> 20), use_1g ? "1 GiB" : "2 MiB");
    }

    /* Ensure LAPIC, IOAPIC, and GOP FB are mapped (also covers >4 GiB GOP/ECAM) */
    write_cr3((uint64_t)(uintptr_t)g_pml4);
    vmm_init_pat();
    if (bi->fb.fb_phys >= (4ULL << 30) && bi->fb.fb_size > 0) {
        vmm_map_mmio(bi->fb.fb_phys, bi->fb.fb_size);
    }
}

static volatile uint32_t g_vmm_tlb_gen = 1U;

void vmm_map_page(uint64_t virt, uint64_t phys, uint64_t flags) {
    uint64_t f = spin_lock_irqsave(&g_vmm_lock);
    size_t i4 = (virt >> 39) & 0x1FF;
    size_t i3 = (virt >> 30) & 0x1FF;
    size_t i2 = (virt >> 21) & 0x1FF;
    size_t i1 = (virt >> 12) & 0x1FF;
    uint64_t *pdpt = vmm_next_table(g_pml4, i4, 0, 1ULL << 39);
    if (pdpt) {
        uint64_t *pd = vmm_next_table(pdpt, i3, 0, 1ULL << 30);
        if (pd) {
            uint64_t *pt = vmm_next_table(pd, i2, 0, 2ULL << 20);
            if (pt) {
                pt[i1] = (phys & ~0xFFFULL) | flags | VMM_PRESENT;
                __asm__ volatile("invlpg (%0)" : : "r"(virt) : "memory");
                __sync_add_and_fetch(&g_vmm_tlb_gen, 1U);
            }
        }
    }
    spin_unlock_irqrestore(&g_vmm_lock, f);
}

void vmm_map_mmio(uint64_t phys, uint64_t size) {
    if (phys < (4ULL << 30) && (phys + size) <= (4ULL << 30)) return;
    uint64_t start = phys & ~0xFFFULL;
    uint64_t end   = (phys + size + 0xFFFULL) & ~0xFFFULL;
    for (uint64_t p = start; p < end; p += 4096ULL) {
        vmm_map_page(p, p, VMM_WRITABLE | VMM_PCD | VMM_PWT);
    }
    __sync_add_and_fetch(&g_vmm_tlb_gen, 1U);
}

bool vmm_has_pat_wc(void) {
    return g_pat_wc;
}

uint64_t vmm_pml4_phys(void) {
    return (uint64_t)(uintptr_t)g_pml4;
}

void vmm_sync_pat_ap(void) {
    uint32_t a = 1U, b = 0, c = 0, d = 0;
    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    if (!((d >> 16) & 1U)) return;
    uint64_t pat = rdmsr(0x277U);
    pat = (pat & ~(0xFFULL << 32)) | (0x01ULL << 32);
    wrmsr(0x277U, pat);
}

uint32_t vmm_tlb_gen(void) {
    return g_vmm_tlb_gen;
}

bool vmm_map_wc(uint64_t phys, uint64_t size) {
    if (!phys || !size || !g_pml4) return false;
    uint64_t cap = 64ULL << 20; /* Cap WC aperture remap cleanly at 64 MiB */
    if (size > cap) size = cap;
    uint64_t start = phys & ~0xFFFULL;
    uint64_t end   = (phys + size + 0xFFFULL) & ~0xFFFULL;
    uint64_t flags = VMM_WRITABLE | (g_pat_wc ? VMM_PAT : VMM_PWT);
    for (uint64_t p = start; p < end; p += 4096ULL) {
        vmm_map_page(p, p, flags);
    }
    /* Flush full TLB so split 2 MiB huge-page entries are replaced cleanly */
    write_cr3(read_cr3());
    __sync_add_and_fetch(&g_vmm_tlb_gen, 1U);
    return g_pat_wc;
}

/* Kernel Heap (coalescing free-list backed by 16 MiB PMM arena) */
typedef struct heap_hdr {
    uint64_t size;
    uint32_t free;
    uint32_t magic;
    struct heap_hdr *next;
} heap_hdr_t;

#define HEAP_MAGIC 0x48454150U
static heap_hdr_t *g_heap_head = NULL;
static spinlock_t g_heap_lock = {0};

void heap_init(void) {
    size_t pages = 4096; /* 16 MiB kernel heap */
    uint64_t base = pmm_alloc_pages(pages);
    if (!base) kpanic("heap_init: cannot allocate 16 MiB heap");
    g_heap_head = (heap_hdr_t *)(uintptr_t)base;
    g_heap_head->size  = (pages * 4096ULL) - sizeof(heap_hdr_t);
    g_heap_head->free  = 1;
    g_heap_head->magic = HEAP_MAGIC;
    g_heap_head->next  = NULL;
}

void *kmalloc(size_t size) {
    if (size == 0) size = 16;
    size = (size + 15ULL) & ~15ULL;
    uint64_t f = spin_lock_irqsave(&g_heap_lock);
    for (heap_hdr_t *b = g_heap_head; b; b = b->next) {
        if (b->free && b->size >= size) {
            if (b->size >= size + sizeof(heap_hdr_t) + 32ULL) {
                heap_hdr_t *n = (heap_hdr_t *)((uint8_t *)b + sizeof(heap_hdr_t) + size);
                n->size  = b->size - size - sizeof(heap_hdr_t);
                n->free  = 1;
                n->magic = HEAP_MAGIC;
                n->next  = b->next;
                b->size  = size;
                b->next  = n;
            }
            b->free = 0;
            spin_unlock_irqrestore(&g_heap_lock, f);
            return (void *)((uint8_t *)b + sizeof(heap_hdr_t));
        }
    }
    spin_unlock_irqrestore(&g_heap_lock, f);
    /* Fallback for very large allocations (> heap): direct PMM */
    if (size >= 65536) {
        size_t pages = (size + 4095ULL) / 4096ULL;
        return (void *)(uintptr_t)pmm_alloc_pages(pages);
    }
    kprintf("[HEAP] Out of memory (req %lu)\n", (unsigned long)size);
    return NULL;
}

void *kzalloc(size_t size) {
    void *p = kmalloc(size);
    if (p) kmemset(p, 0, size);
    return p;
}

void kfree(void *ptr) {
    if (!ptr) return;
    heap_hdr_t *b = (heap_hdr_t *)((uint8_t *)ptr - sizeof(heap_hdr_t));
    if (b->magic != HEAP_MAGIC) return; /* ignore direct PMM blocks */
    uint64_t f = spin_lock_irqsave(&g_heap_lock);
    b->free = 1;
    for (heap_hdr_t *c = g_heap_head; c && c->next; ) {
        if (c->free && c->next->free &&
            ((uint8_t *)c + sizeof(heap_hdr_t) + c->size == (uint8_t *)c->next)) {
            c->size += sizeof(heap_hdr_t) + c->next->size;
            c->next = c->next->next;
        } else {
            c = c->next;
        }
    }
    spin_unlock_irqrestore(&g_heap_lock, f);
}

void *dma_alloc_coherent(size_t size, uint64_t *out_phys) {
    size_t pages = (size + 4095ULL) / 4096ULL;
    if (pages == 0) pages = 1;
    uint64_t phys = pmm_alloc_pages(pages);
    if (out_phys) *out_phys = phys;
    return (void *)(uintptr_t)phys;
}
