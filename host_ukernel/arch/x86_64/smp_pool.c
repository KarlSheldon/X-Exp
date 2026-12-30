/*
 * X-Exp Lock-Free SMP Worker Pool (x86_64 bare-metal microkernel)
 *
 * Uses cache-line-aligned per-AP mailbox slots with short pause-spin followed
 * by sti;hlt idle sleep woken by LAPIC fixed IPI vector 48 (0x30).
 * Zero SSE/XMM usage (-mno-sse -mgeneral-regs-only safe).
 */
#include "ukernel.h"
#include "smp_pool.h"

typedef struct __attribute__((aligned(64))) smp_worker_slot {
    volatile uint32_t req_gen;
    volatile uint32_t done_gen;
    volatile uint32_t sleeping;
    volatile uint32_t online;
    uint8_t           apic_id;
    uint8_t           pad[3];
    smp_range_fn_t    range_fn;
    smp_async_fn_t    async_fn;
    void             *ctx;
    uint32_t          begin;
    uint32_t          end;
    uint32_t          reserved[4];
} smp_worker_slot_t;

static smp_worker_slot_t g_workers[SMP_MAX_CPUS];
static volatile uint32_t g_worker_count = 0U;   /* number of registered AP workers (slots 1..g_worker_count) */
static volatile uint32_t g_pool_flags   = SMP_FLAG_ALL;
static volatile uint32_t g_par_jobs     = 0U;
static volatile uint32_t g_ap_slices    = 0U;
static volatile uint32_t g_async_jobs   = 0U;
static volatile uint32_t g_async_waits  = 0U;
static volatile int      g_in_parallel  = 0;
static volatile uint32_t g_async_slot   = 0U;   /* 0 when inactive, else slot index executing async job */

void smp_pool_init(void) {
    kmemset(g_workers, 0, sizeof(g_workers));
    g_worker_count = 0U;
    g_pool_flags   = SMP_FLAG_ALL;
    g_par_jobs     = 0U;
    g_ap_slices    = 0U;
    g_async_jobs   = 0U;
    g_async_waits  = 0U;
    g_in_parallel  = 0;
    g_async_slot   = 0U;
}

void smp_pool_prepare_ap(uint32_t slot, uint8_t apic_id) {
    if (slot == 0U || slot >= SMP_MAX_CPUS) return;
    g_workers[slot].apic_id  = apic_id;
    g_workers[slot].req_gen  = 0U;
    g_workers[slot].done_gen = 0U;
    g_workers[slot].sleeping = 0U;
    g_workers[slot].online   = 0U;
    g_workers[slot].range_fn = NULL;
    g_workers[slot].async_fn = NULL;
    g_workers[slot].ctx      = NULL;
    __sync_synchronize();
}

void smp_pool_activate_ap(uint32_t slot) {
    if (slot == 0U || slot >= SMP_MAX_CPUS) return;
    __sync_synchronize();
    g_workers[slot].online = 1U;
    if (slot > g_worker_count) g_worker_count = slot;
    __sync_synchronize();
}

static inline void wake_worker_if_sleeping(uint32_t slot) {
    __sync_synchronize();
    if (g_workers[slot].sleeping) {
        apic_send_ipi(g_workers[slot].apic_id, SMP_WAKE_VECTOR);
    }
}

void smp_pool_ap_main(uint32_t slot) {
    if (slot == 0U || slot >= SMP_MAX_CPUS) {
        for (;;) { irq_disable(); cpu_halt(); }
    }
    smp_worker_slot_t *w = &g_workers[slot];
    uint32_t local_tlb_gen = vmm_tlb_gen();
    uint32_t idle_spins = 0U;

    /* Keep IF=1 so fixed IPI vector 48 wakes us out of hlt immediately */
    irq_enable();

    for (;;) {
        uint32_t rg = w->req_gen;
        if (rg != w->done_gen) {
            uint32_t cur_tlb = vmm_tlb_gen();
            if (cur_tlb != local_tlb_gen) {
                write_cr3(read_cr3());
                local_tlb_gen = cur_tlb;
            }
            smp_range_fn_t rfn = w->range_fn;
            smp_async_fn_t afn = w->async_fn;
            void          *ctx = w->ctx;
            uint32_t       beg = w->begin;
            uint32_t       end = w->end;

            if (rfn) {
                rfn(beg, end, ctx);
            } else if (afn) {
                afn(ctx);
            }

            w->range_fn = NULL;
            w->async_fn = NULL;
            __sync_synchronize();
            w->done_gen = rg;
            idle_spins = 0U;
            continue;
        }

        if (idle_spins < 2048U) {
            idle_spins++;
            cpu_pause();
            continue;
        }

        /* Sleep cleanly until LAPIC IPI vector 48 arrives */
        irq_disable();
        w->sleeping = 1U;
        __sync_synchronize();
        if (w->req_gen != w->done_gen) {
            w->sleeping = 0U;
            irq_enable();
            idle_spins = 0U;
            continue;
        }
        /* sti; hlt executes atomically so an IPI cannot be lost between them */
        __asm__ volatile("sti; hlt" : : : "memory");
        w->sleeping = 0U;
        idle_spins = 0U;
    }
}

void smp_pool_set_flags(uint32_t flags) {
    uint32_t nf = flags & SMP_FLAG_ALL;
    if (!(nf & SMP_FLAG_ASYNC_FB)) {
        smp_async_wait();
    }
    g_pool_flags = nf;
}

uint32_t smp_pool_get_flags(void) {
    return g_pool_flags;
}

uint32_t smp_pool_worker_count(void) {
    return g_worker_count;
}

void smp_pool_get_stats(smp_pool_stats_t *out) {
    if (!out) return;
    out->online_cpus    = smp_online_cpus();
    out->worker_cpus    = g_worker_count;
    out->parallel_jobs  = g_par_jobs;
    out->ap_slices      = g_ap_slices;
    out->async_fb_jobs  = g_async_jobs;
    out->async_fb_waits = g_async_waits;
    out->enabled_flags  = g_pool_flags;
}

void smp_pool_reset_stats(void) {
    g_par_jobs    = 0U;
    g_ap_slices   = 0U;
    g_async_jobs  = 0U;
    g_async_waits = 0U;
}

bool smp_async_busy(void) {
    uint32_t s = g_async_slot;
    if (s == 0U || s >= SMP_MAX_CPUS) return false;
    return g_workers[s].req_gen != g_workers[s].done_gen;
}

void smp_async_wait(void) {
    uint32_t s = g_async_slot;
    if (s == 0U || s >= SMP_MAX_CPUS) return;
    if (g_workers[s].req_gen != g_workers[s].done_gen) {
        g_async_waits++;
        while (g_workers[s].req_gen != g_workers[s].done_gen) {
            cpu_pause();
        }
        __sync_synchronize();
    }
    g_async_slot = 0U;
}

bool smp_async_try_submit(smp_async_fn_t fn, void *ctx) {
    if (!fn) return false;
    uint32_t wc = g_worker_count;
    if (wc == 0U || !(g_pool_flags & SMP_FLAG_ASYNC_FB)) return false;

    /* Dedicated async slot is always the highest-numbered AP worker */
    uint32_t slot = wc;
    if (!g_workers[slot].online) return false;

    /* If a previous async job is still finishing, wait cleanly */
    if (g_async_slot != 0U) {
        smp_async_wait();
    }

    smp_worker_slot_t *w = &g_workers[slot];
    w->range_fn = NULL;
    w->async_fn = fn;
    w->ctx      = ctx;
    w->begin    = 0U;
    w->end      = 0U;
    __sync_synchronize();
    g_async_slot = slot;
    w->req_gen++;
    wake_worker_if_sleeping(slot);
    g_async_jobs++;
    return true;
}

void smp_parallel_for(uint32_t total, uint32_t min_per_worker,
                      smp_range_fn_t fn, void *ctx) {
    if (!fn || total == 0U) return;
    if (min_per_worker == 0U) min_per_worker = 1U;

    uint32_t wc = g_worker_count;
    if (wc == 0U || !(g_pool_flags & SMP_FLAG_PARALLEL) ||
        g_in_parallel || total < min_per_worker * 2U) {
        fn(0U, total, ctx);
        return;
    }

    /* Choose available AP slots without ever deadlocking against async FB */
    uint32_t async_busy_slot = smp_async_busy() ? g_async_slot : 0U;
    uint32_t avail_slots[SMP_MAX_CPUS];
    uint32_t n_ap = 0U;
    for (uint32_t s = 1U; s <= wc && s < SMP_MAX_CPUS; s++) {
        if (!g_workers[s].online) continue;
        if (s == async_busy_slot) continue;
        avail_slots[n_ap++] = s;
    }
    if (n_ap == 0U) {
        /* Single AP is busy with async FB; wait cleanly or run on BSP */
        fn(0U, total, ctx);
        return;
    }

    uint32_t max_k = total / min_per_worker;
    if (max_k < 2U) {
        fn(0U, total, ctx);
        return;
    }
    uint32_t k = n_ap + 1U; /* BSP + n_ap APs */
    if (k > max_k) k = max_k;
    if (k < 2U) {
        fn(0U, total, ctx);
        return;
    }
    uint32_t use_ap = k - 1U;

    g_in_parallel = 1;

    uint32_t base  = total / k;
    uint32_t rem   = total % k;
    uint32_t cur   = 0U;
    uint32_t b_end = base + (rem > 0U ? 1U : 0U);
    cur = b_end;

    uint32_t expected_gen[SMP_MAX_CPUS];
    for (uint32_t i = 0U; i < use_ap; i++) {
        uint32_t s = avail_slots[i];
        uint32_t chunk = base + ((i + 1U) < rem ? 1U : 0U);
        uint32_t e = cur + chunk;
        smp_worker_slot_t *w = &g_workers[s];
        w->async_fn = NULL;
        w->range_fn = fn;
        w->ctx      = ctx;
        w->begin    = cur;
        w->end      = e;
        expected_gen[i] = w->req_gen + 1U;
        cur = e;
    }
    __sync_synchronize();
    for (uint32_t i = 0U; i < use_ap; i++) {
        uint32_t s = avail_slots[i];
        g_workers[s].req_gen = expected_gen[i];
        wake_worker_if_sleeping(s);
    }

    /* Execute slice 0 on BSP concurrently with AP slices */
    fn(0U, b_end, ctx);

    /* Wait for all dispatched AP slices to finish */
    for (uint32_t i = 0U; i < use_ap; i++) {
        uint32_t s = avail_slots[i];
        while (g_workers[s].done_gen != expected_gen[i]) {
            cpu_pause();
        }
    }
    __sync_synchronize();

    g_par_jobs++;
    g_ap_slices += use_ap;
    g_in_parallel = 0;
}
