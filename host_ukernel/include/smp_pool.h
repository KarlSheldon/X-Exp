#ifndef AMIGAOS68K_SMP_POOL_H
#define AMIGAOS68K_SMP_POOL_H

#include <stdint.h>
#include <stdbool.h>

#define SMP_MAX_CPUS      8U
#define SMP_WAKE_VECTOR   48U

#define SMP_FLAG_PARALLEL (1U << 0)
#define SMP_FLAG_ASYNC_FB (1U << 1)
#define SMP_FLAG_ALL      (SMP_FLAG_PARALLEL | SMP_FLAG_ASYNC_FB)

typedef void (*smp_range_fn_t)(uint32_t begin, uint32_t end, void *ctx);
typedef void (*smp_async_fn_t)(void *ctx);

typedef struct smp_pool_stats {
    uint32_t online_cpus;
    uint32_t worker_cpus;
    uint32_t parallel_jobs;
    uint32_t ap_slices;
    uint32_t async_fb_jobs;
    uint32_t async_fb_waits;
    uint32_t enabled_flags;
} smp_pool_stats_t;

void smp_pool_init(void);
void smp_pool_prepare_ap(uint32_t slot, uint8_t apic_id);
void smp_pool_activate_ap(uint32_t slot);
void smp_pool_ap_main(uint32_t slot);

void     smp_pool_set_flags(uint32_t flags);
uint32_t smp_pool_get_flags(void);
uint32_t smp_pool_worker_count(void);
void     smp_pool_get_stats(smp_pool_stats_t *out);
void     smp_pool_reset_stats(void);

void smp_parallel_for(uint32_t total, uint32_t min_per_worker,
                      smp_range_fn_t fn, void *ctx);
bool smp_async_try_submit(smp_async_fn_t fn, void *ctx);
void smp_async_wait(void);
bool smp_async_busy(void);

#endif /* AMIGAOS68K_SMP_POOL_H */
