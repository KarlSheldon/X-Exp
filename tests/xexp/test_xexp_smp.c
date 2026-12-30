#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <pthread.h>
#include <time.h>

#include "xexp_bridge.h"
#include "smp_pool.h"

/* Real POSIX pthread-backed implementation of smp_pool API for host unit testing */
static uint32_t g_test_flags = SMP_FLAG_ALL;
static uint32_t g_test_workers = 3U; /* simulate 4-core CPU (BSP + 3 APs) */
static uint32_t g_test_par_jobs = 0U;
static uint32_t g_test_ap_slices = 0U;

typedef struct {
    smp_range_fn_t fn;
    void          *ctx;
    uint32_t       beg;
    uint32_t       end;
} test_slice_arg_t;

static void *test_thread_entry(void *vp) {
    test_slice_arg_t *a = (test_slice_arg_t *)vp;
    a->fn(a->beg, a->end, a->ctx);
    return NULL;
}

void smp_pool_init(void) { g_test_flags = SMP_FLAG_ALL; g_test_par_jobs = 0; g_test_ap_slices = 0; }
void smp_pool_prepare_ap(uint32_t slot, uint8_t apic_id) { (void)slot; (void)apic_id; }
void smp_pool_activate_ap(uint32_t slot) { (void)slot; }
void smp_pool_ap_main(uint32_t slot) { (void)slot; }
void smp_pool_set_flags(uint32_t flags) { g_test_flags = flags & SMP_FLAG_ALL; }
uint32_t smp_pool_get_flags(void) { return g_test_flags; }
uint32_t smp_pool_worker_count(void) { return g_test_workers; }
void smp_pool_reset_stats(void) { g_test_par_jobs = 0; g_test_ap_slices = 0; }
void smp_pool_get_stats(smp_pool_stats_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->online_cpus = g_test_workers + 1U;
    out->worker_cpus = g_test_workers;
    out->parallel_jobs = g_test_par_jobs;
    out->ap_slices = g_test_ap_slices;
    out->enabled_flags = g_test_flags;
}
bool smp_async_try_submit(smp_async_fn_t fn, void *ctx) { (void)fn; (void)ctx; return false; }
void smp_async_wait(void) {}
bool smp_async_busy(void) { return false; }

void smp_parallel_for(uint32_t total, uint32_t min_per_worker,
                      smp_range_fn_t fn, void *ctx) {
    if (!fn || total == 0U) return;
    if (!g_test_workers || !(g_test_flags & SMP_FLAG_PARALLEL) || total < min_per_worker * 2U) {
        fn(0U, total, ctx);
        return;
    }
    uint32_t k = g_test_workers + 1U;
    uint32_t max_k = total / (min_per_worker ? min_per_worker : 1U);
    if (k > max_k) k = max_k;
    if (k < 2U) { fn(0U, total, ctx); return; }

    uint32_t base = total / k;
    uint32_t rem  = total % k;
    uint32_t cur  = base + (rem > 0U ? 1U : 0U);
    uint32_t b_end = cur;

    pthread_t th[SMP_MAX_CPUS];
    test_slice_arg_t args[SMP_MAX_CPUS];
    uint32_t spawned = 0U;
    for (uint32_t i = 1U; i < k; i++) {
        uint32_t ch = base + (i < rem ? 1U : 0U);
        args[spawned].fn  = fn;
        args[spawned].ctx = ctx;
        args[spawned].beg = cur;
        args[spawned].end = cur + ch;
        cur += ch;
        if (pthread_create(&th[spawned], NULL, test_thread_entry, &args[spawned]) == 0) {
            spawned++;
        } else {
            fn(args[spawned].beg, args[spawned].end, ctx);
        }
    }
    fn(0U, b_end, ctx);
    for (uint32_t i = 0U; i < spawned; i++) pthread_join(th[i], NULL);
    g_test_par_jobs++;
    g_test_ap_slices += spawned;
}

static int g_pass = 0, g_fail = 0;

static void check_eq(const char *name, const uint8_t *a, const uint8_t *b, size_t n) {
    if (memcmp(a, b, n) == 0) {
        g_pass++;
    } else {
        size_t first = 0;
        while (first < n && a[first] == b[first]) first++;
        fprintf(stderr, "FAIL %s: mismatch at byte %zu (single=0x%02x multi=0x%02x)\n",
                name, first, a[first], b[first]);
        g_fail++;
    }
}

static void check_true(const char *name, int cond) {
    if (cond) g_pass++;
    else { fprintf(stderr, "FAIL %s\n", name); g_fail++; }
}

static void fill_pattern(uint8_t *buf, size_t n, uint32_t seed) {
    uint32_t s = seed;
    for (size_t i = 0; i < n; i++) {
        s = s * 1664525U + 1013904223U;
        buf[i] = (uint8_t)(s >> 24);
    }
}

int main(void) {
    xexp_bridge_init();

    const uint32_t W = 317U, H = 193U; /* odd non-power-of-two dims */
    const uint32_t N = W * H;
    size_t sz4 = (size_t)N * 4U;

    uint8_t *src = malloc(sz4 + 2048U);
    uint8_t *s_out = malloc(sz4);
    uint8_t *m_out = malloc(sz4);
    uint8_t *s_dst = malloc(sz4);
    uint8_t *m_dst = malloc(sz4);
    if (!src || !s_out || !m_out || !s_dst || !m_dst) return 1;

    fill_pattern(src, sz4 + 2048U, 0x12345678U);
    fill_pattern(s_dst, sz4, 0xCAFEBABEU);
    memcpy(m_dst, s_dst, sz4);

    /* 1. fill_rect */
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_fill_rect(s_out, W, 3, 5, W - 7, H - 9, 0xFF336699U);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_bridge_reset_stats();
    xexp_exec_fill_rect(m_out, W, 3, 5, W - 7, H - 9, 0xFF336699U);
    check_eq("fill_rect", s_out, m_out, sz4);
    check_true("fill_rect_used_smp", g_test_par_jobs > 0 && g_test_ap_slices > 0);

    /* 2. grad_rect */
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_grad_rect(s_out, W, 0, 0, W, H, 0xFF112233U, 0xFFDDEEFFU);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_grad_rect(m_out, W, 0, 0, W, H, 0xFF112233U, 0xFFDDEEFFU);
    check_eq("grad_rect", s_out, m_out, sz4);

    /* 3. blend_rect */
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_blend_rect(s_out, W, 0, 0, W, H, 0x99EE6622U);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_blend_rect(m_out, W, 0, 0, W, H, 0x99EE6622U);
    check_eq("blend_rect", s_out, m_out, sz4);

    /* 4. xor_rect */
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_xor_rect(s_out, W, 1, 2, W - 3, H - 4, 0x00A55A3CU);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_xor_rect(m_out, W, 1, 2, W - 3, H - 4, 0x00A55A3CU);
    check_eq("xor_rect", s_out, m_out, sz4);

    /* 5. blit_copy disjoint */
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_blit_copy(src, s_out, W, W, W, H, 0, 0, 0, 0);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_blit_copy(src, m_out, W, W, W, H, 0, 0, 0, 0);
    check_eq("blit_copy_disjoint", s_out, m_out, sz4);

    /* 6. blit_copy overlapping downward */
    memcpy(s_out, src, sz4);
    memcpy(m_out, src, sz4);
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_blit_copy(s_out, s_out, W, W, W - 10, H - 20, 0, 0, 5, 10);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_blit_copy(m_out, m_out, W, W, W - 10, H - 20, 0, 0, 5, 10);
    check_eq("blit_copy_overlap", s_out, m_out, sz4);

    /* 7. blit_alpha */
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_blit_alpha(src, s_dst, W, W, W, H, 0, 0, 0, 0);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_blit_alpha(src, m_dst, W, W, W, H, 0, 0, 0, 0);
    check_eq("blit_alpha", s_dst, m_dst, sz4);

    /* 8. DataTypes pixel conversions */
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_dt_rgb24_to_argb(src, s_out, N);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_dt_rgb24_to_argb(src, m_out, N);
    check_eq("dt_rgb24_to_argb", s_out, m_out, sz4);

    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_dt_rgba32_to_argb(src, s_out, N);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_dt_rgba32_to_argb(src, m_out, N);
    check_eq("dt_rgba32_to_argb", s_out, m_out, sz4);

    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_dt_bgra32_to_argb(src, s_out, N);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_dt_bgra32_to_argb(src, m_out, N);
    check_eq("dt_bgra32_to_argb", s_out, m_out, sz4);

    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_dt_gray8_to_argb(src, s_out, N);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_dt_gray8_to_argb(src, m_out, N);
    check_eq("dt_gray8_to_argb", s_out, m_out, sz4);

    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_dt_clut8_to_argb(src, s_out, N);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_dt_clut8_to_argb(src, m_out, N);
    check_eq("dt_clut8_to_argb", s_out, m_out, sz4);

    /* 9. DataTypes scalers */
    uint32_t dw = 259U, dh = 157U;
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_dt_scale_nearest(src, s_out, W, H, dw, dh);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_dt_scale_nearest(src, m_out, W, H, dw, dh);
    check_eq("dt_scale_nearest", s_out, m_out, (size_t)dw * dh * 4U);

    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_dt_scale_bilinear(src, s_out, W, H, dw, dh);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_dt_scale_bilinear(src, m_out, W, H, dw, dh);
    check_eq("dt_scale_bilinear", s_out, m_out, (size_t)dw * dh * 4U);

    /* 10. Web kernels */
    fill_pattern(s_dst, sz4, 0x87654321U);
    memcpy(m_dst, s_dst, sz4);
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_web_blit_alpha_op(src, s_dst, N, 173U);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_web_blit_alpha_op(src, m_dst, N, 173U);
    check_eq("web_blit_alpha_op", s_dst, m_dst, sz4);

    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_web_box_blur_h(src, s_out, W, H, 5U);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_web_box_blur_h(src, m_out, W, H, 5U);
    check_eq("web_box_blur_h", s_out, m_out, sz4);

    /* 11. Below-threshold and SMP-OFF fallback */
    xexp_bridge_reset_stats();
    xexp_bridge_set_flags(XEXP_CAP_ALL & ~XEXP_CAP_SMP);
    xexp_exec_fill_rect(m_out, W, 0, 0, W, H, 0xFF00FF00U);
    check_true("smp_off_zero_jobs", g_test_par_jobs == 0U);
    xexp_bridge_set_flags(XEXP_CAP_ALL);
    xexp_exec_fill_rect(m_out, 16, 0, 0, 8, 8, 0xFF00FF00U);
    check_true("small_rect_zero_jobs", g_test_par_jobs == 0U);

    /* 12. Real pthread benchmark sanity */
    uint32_t bw = 1024U, bh = 512U;
    uint8_t *ba = malloc((size_t)bw * bh * 4U);
    uint8_t *bb = malloc((size_t)bw * bh * 4U);
    uint32_t s_us = 0, m_us = 0;
    uint32_t ratio = xexp_exec_smp_bench(ba, bb, bw, bh, &s_us, &m_us);
    printf("[test_xexp_smp] 1024x512x8 bench: single=%u us multi(4T)=%u us ratio=%u.%02ux\n",
           s_us, m_us, ratio / 100U, ratio % 100U);
    check_true("bench_nonzero", s_us > 0U && m_us > 0U);
    free(ba); free(bb);

    free(src); free(s_out); free(m_out); free(s_dst); free(m_dst);
    printf("test_xexp_smp: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
