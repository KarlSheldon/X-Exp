/*
 * X-Exp Native x86_64 Acceleration Bridge Implementation
 * Executes bulk Intuition drawing, DataTypes decoding/scaling, and AmigaWeb
 * DOM/CSS/pixel operations directly on the x86_64 host CPU in freestanding mode.
 */
#include "xexp_bridge.h"
#ifndef XEXP_NO_SMP
#include "smp_pool.h"
#endif

#define XEXP_SMP_MIN_ROWS   16U
#define XEXP_SMP_MIN_PX_BIG 16384U
#define XEXP_SMP_MIN_PX_HVY 8192U

static xexp_bridge_state_t g_xexp;
static uint32_t g_crc32_tab[256];
static int g_crc32_ready = 0;

static inline uint32_t rd32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static inline void wr32_be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static inline uint32_t alpha_blend_argb(uint32_t dst, uint32_t src, uint32_t a) {
    if (a == 0U) return dst;
    if (a >= 255U) return src | 0xFF000000U;
    uint32_t ia = 255U - a;
    uint32_t sr = (src >> 16) & 0xFFU, sg = (src >> 8) & 0xFFU, sb = src & 0xFFU;
    uint32_t dr = (dst >> 16) & 0xFFU, dg = (dst >> 8) & 0xFFU, db = dst & 0xFFU;
    uint32_t r = ((sr * a + dr * ia + 127U) * 257U) >> 16;
    uint32_t g = ((sg * a + dg * ia + 127U) * 257U) >> 16;
    uint32_t b = ((sb * a + db * ia + 127U) * 257U) >> 16;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void init_crc32(void) {
    if (g_crc32_ready) return;
    for (uint32_t i = 0; i < 256U; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) {
            c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
        }
        g_crc32_tab[i] = c;
    }
    g_crc32_ready = 1;
}

static inline int xexp_ranges_overlap(const uint8_t *a, size_t alen, const uint8_t *b, size_t blen) {
    uintptr_t sa = (uintptr_t)a, ea = sa + alen;
    uintptr_t sb = (uintptr_t)b, eb = sb + blen;
    return (sa < eb && sb < ea);
}

#ifndef XEXP_NO_SMP
static void xexp_par_run(uint32_t total, uint32_t min_per, smp_range_fn_t fn, void *ctx) {
    if ((g_xexp.flags & XEXP_CAP_SMP) && smp_pool_worker_count() > 0U && total >= min_per * 2U) {
        smp_parallel_for(total, min_per, fn, ctx);
    } else {
        fn(0U, total, ctx);
    }
}
#else
typedef void (*smp_range_fn_t)(uint32_t begin, uint32_t end, void *ctx);
static void xexp_par_run(uint32_t total, uint32_t min_per, smp_range_fn_t fn, void *ctx) {
    (void)min_per;
    fn(0U, total, ctx);
}
#endif

void xexp_bridge_init(void) {
    g_xexp.flags = XEXP_CAP_ALL;
    g_xexp.cnt_intuition = 0U;
    g_xexp.cnt_datatypes = 0U;
    g_xexp.cnt_web = 0U;
    g_xexp.px_total = 0ULL;
    g_xexp.bytes_total = 0ULL;
#ifndef XEXP_NO_SMP
    smp_pool_set_flags(SMP_FLAG_ALL);
#endif
    init_crc32();
}

const xexp_bridge_state_t *xexp_bridge_get_state(void) {
    return &g_xexp;
}

void xexp_bridge_set_flags(uint32_t flags) {
    g_xexp.flags = flags & XEXP_CAP_ALL;
#ifndef XEXP_NO_SMP
    uint32_t sf = 0U;
    if (g_xexp.flags & XEXP_CAP_SMP)      sf |= SMP_FLAG_PARALLEL;
    if (g_xexp.flags & XEXP_CAP_ASYNC_FB) sf |= SMP_FLAG_ASYNC_FB;
    smp_pool_set_flags(sf);
#endif
}

void xexp_bridge_reset_stats(void) {
    g_xexp.cnt_intuition = 0U;
    g_xexp.cnt_datatypes = 0U;
    g_xexp.cnt_web = 0U;
    g_xexp.px_total = 0ULL;
    g_xexp.bytes_total = 0ULL;
#ifndef XEXP_NO_SMP
    smp_pool_reset_stats();
#endif
}

/* ==================== Intuition Drawing ==================== */

typedef struct {
    uint8_t *dst;
    uint32_t pitch_px;
    int32_t  x, y;
    uint32_t w, h;
    uint32_t c0, c1;
} xexp_rect_ctx_t;

static void fill_rect_slice(uint32_t r0, uint32_t r1, void *vctx) {
    const xexp_rect_ctx_t *c = (const xexp_rect_ctx_t *)vctx;
    uint32_t be_val = __builtin_bswap32(c->c0);
    for (uint32_t row = r0; row < r1; row++) {
        uint32_t *p = (uint32_t *)(c->dst + ((size_t)(c->y + (int32_t)row) * (size_t)c->pitch_px + (size_t)c->x) * 4U);
        for (uint32_t col = 0; col < c->w; col++) {
            p[col] = be_val;
        }
    }
}

int xexp_exec_fill_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y,
                        uint32_t w, uint32_t h, uint32_t argb) {
    if (!dst || !pitch_px || !w || !h) return -1;
    xexp_rect_ctx_t ctx = { dst, pitch_px, x, y, w, h, argb, 0U };
    if ((uint64_t)w * (uint64_t)h >= XEXP_SMP_MIN_PX_BIG && h >= XEXP_SMP_MIN_ROWS) {
        xexp_par_run(h, 8U, fill_rect_slice, &ctx);
    } else {
        fill_rect_slice(0U, h, &ctx);
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

static void grad_rect_slice(uint32_t r0, uint32_t r1, void *vctx) {
    const xexp_rect_ctx_t *c = (const xexp_rect_ctx_t *)vctx;
    int32_t tr = (int32_t)((c->c0 >> 16) & 0xFFU);
    int32_t tg = (int32_t)((c->c0 >> 8)  & 0xFFU);
    int32_t tb = (int32_t)(c->c0 & 0xFFU);
    int32_t br = (int32_t)((c->c1 >> 16) & 0xFFU);
    int32_t bg = (int32_t)((c->c1 >> 8)  & 0xFFU);
    int32_t bb = (int32_t)(c->c1 & 0xFFU);
    uint32_t denom = (c->h > 1U) ? (c->h - 1U) : 1U;
    for (uint32_t row = r0; row < r1; row++) {
        uint32_t r = (uint32_t)(tr + ((br - tr) * (int32_t)row) / (int32_t)denom);
        uint32_t g = (uint32_t)(tg + ((bg - tg) * (int32_t)row) / (int32_t)denom);
        uint32_t b = (uint32_t)(tb + ((bb - tb) * (int32_t)row) / (int32_t)denom);
        uint32_t be_val = __builtin_bswap32(0xFF000000U | (r << 16) | (g << 8) | b);
        uint32_t *p = (uint32_t *)(c->dst + ((size_t)(c->y + (int32_t)row) * (size_t)c->pitch_px + (size_t)c->x) * 4U);
        for (uint32_t col = 0; col < c->w; col++) {
            p[col] = be_val;
        }
    }
}

int xexp_exec_grad_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y,
                        uint32_t w, uint32_t h, uint32_t c_top, uint32_t c_bot) {
    if (!dst || !pitch_px || !w || !h) return -1;
    xexp_rect_ctx_t ctx = { dst, pitch_px, x, y, w, h, c_top, c_bot };
    if ((uint64_t)w * (uint64_t)h >= XEXP_SMP_MIN_PX_BIG && h >= XEXP_SMP_MIN_ROWS) {
        xexp_par_run(h, 8U, grad_rect_slice, &ctx);
    } else {
        grad_rect_slice(0U, h, &ctx);
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

static void blend_rect_slice(uint32_t r0, uint32_t r1, void *vctx) {
    const xexp_rect_ctx_t *c = (const xexp_rect_ctx_t *)vctx;
    uint32_t a = (c->c0 >> 24) & 0xFFU;
    for (uint32_t row = r0; row < r1; row++) {
        uint8_t *p = c->dst + ((size_t)(c->y + (int32_t)row) * (size_t)c->pitch_px + (size_t)c->x) * 4U;
        for (uint32_t col = 0; col < c->w; col++, p += 4) {
            uint32_t out = alpha_blend_argb(rd32_be(p), c->c0, a);
            wr32_be(p, out);
        }
    }
}

int xexp_exec_blend_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y,
                         uint32_t w, uint32_t h, uint32_t argb) {
    if (!dst || !pitch_px || !w || !h) return -1;
    uint32_t a = (argb >> 24) & 0xFFU;
    if (a == 0U) return 0;
    if (a == 255U) return xexp_exec_fill_rect(dst, pitch_px, x, y, w, h, argb);
    xexp_rect_ctx_t ctx = { dst, pitch_px, x, y, w, h, argb, 0U };
    if ((uint64_t)w * (uint64_t)h >= XEXP_SMP_MIN_PX_HVY && h >= XEXP_SMP_MIN_ROWS) {
        xexp_par_run(h, 8U, blend_rect_slice, &ctx);
    } else {
        blend_rect_slice(0U, h, &ctx);
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

static void xor_rect_slice(uint32_t r0, uint32_t r1, void *vctx) {
    const xexp_rect_ctx_t *c = (const xexp_rect_ctx_t *)vctx;
    uint32_t be_mask = __builtin_bswap32(c->c0 & 0x00FFFFFFU);
    for (uint32_t row = r0; row < r1; row++) {
        uint32_t *p = (uint32_t *)(c->dst + ((size_t)(c->y + (int32_t)row) * (size_t)c->pitch_px + (size_t)c->x) * 4U);
        for (uint32_t col = 0; col < c->w; col++) {
            p[col] ^= be_mask;
        }
    }
}

int xexp_exec_xor_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y,
                       uint32_t w, uint32_t h, uint32_t mask) {
    if (!dst || !pitch_px || !w || !h) return -1;
    xexp_rect_ctx_t ctx = { dst, pitch_px, x, y, w, h, mask, 0U };
    if ((uint64_t)w * (uint64_t)h >= XEXP_SMP_MIN_PX_BIG && h >= XEXP_SMP_MIN_ROWS) {
        xexp_par_run(h, 8U, xor_rect_slice, &ctx);
    } else {
        xor_rect_slice(0U, h, &ctx);
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

typedef struct {
    const uint8_t *src;
    uint8_t       *dst;
    uint32_t       src_pitch, dst_pitch;
    uint32_t       w, h, sx, sy, dx, dy;
} xexp_blit_ctx_t;

static void blit_copy_slice(uint32_t r0, uint32_t r1, void *vctx) {
    const xexp_blit_ctx_t *c = (const xexp_blit_ctx_t *)vctx;
    size_t row_bytes = (size_t)c->w * 4U;
    for (uint32_t row = r0; row < r1; row++) {
        const uint8_t *sp = c->src + ((size_t)(c->sy + row) * (size_t)c->src_pitch + (size_t)c->sx) * 4U;
        uint8_t *dp = c->dst + ((size_t)(c->dy + row) * (size_t)c->dst_pitch + (size_t)c->dx) * 4U;
        for (size_t i = 0; i < row_bytes; i++) dp[i] = sp[i];
    }
}

int xexp_exec_blit_copy(const uint8_t *src, uint8_t *dst, uint32_t src_pitch, uint32_t dst_pitch,
                        uint32_t w, uint32_t h, uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy) {
    if (!src || !dst || !src_pitch || !dst_pitch || !w || !h) return -1;
    size_t row_bytes = (size_t)w * 4U;
    size_t s_span = ((size_t)(sy + h - 1U) * (size_t)src_pitch + (size_t)sx) * 4U + row_bytes;
    size_t d_span = ((size_t)(dy + h - 1U) * (size_t)dst_pitch + (size_t)dx) * 4U + row_bytes;
    int disjoint = !xexp_ranges_overlap(src, s_span, dst, d_span);
    if (!disjoint && src == dst) {
        if (dy + h <= sy || sy + h <= dy) disjoint = 1;
    }
    if (disjoint && (uint64_t)w * (uint64_t)h >= XEXP_SMP_MIN_PX_BIG && h >= XEXP_SMP_MIN_ROWS) {
        xexp_blit_ctx_t ctx = { src, dst, src_pitch, dst_pitch, w, h, sx, sy, dx, dy };
        xexp_par_run(h, 8U, blit_copy_slice, &ctx);
    } else {
        int rev = (src == dst && dy > sy);
        for (uint32_t r = 0; r < h; r++) {
            uint32_t row = rev ? (h - 1U - r) : r;
            const uint8_t *sp = src + ((size_t)(sy + row) * (size_t)src_pitch + (size_t)sx) * 4U;
            uint8_t *dp = dst + ((size_t)(dy + row) * (size_t)dst_pitch + (size_t)dx) * 4U;
            if (sp == dp) continue;
            if (dp < sp || dp >= sp + row_bytes) {
                for (size_t i = 0; i < row_bytes; i++) dp[i] = sp[i];
            } else {
                for (size_t i = row_bytes; i > 0; i--) dp[i - 1] = sp[i - 1];
            }
        }
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

static void blit_alpha_slice(uint32_t r0, uint32_t r1, void *vctx) {
    const xexp_blit_ctx_t *c = (const xexp_blit_ctx_t *)vctx;
    for (uint32_t row = r0; row < r1; row++) {
        const uint8_t *sp = c->src + ((size_t)(c->sy + row) * (size_t)c->src_pitch + (size_t)c->sx) * 4U;
        uint8_t *dp = c->dst + ((size_t)(c->dy + row) * (size_t)c->dst_pitch + (size_t)c->dx) * 4U;
        for (uint32_t col = 0; col < c->w; col++, sp += 4, dp += 4) {
            uint32_t sv = rd32_be(sp);
            uint32_t a = sv >> 24;
            if (a == 0U) continue;
            if (a == 255U) {
                wr32_be(dp, sv);
            } else {
                wr32_be(dp, alpha_blend_argb(rd32_be(dp), sv, a));
            }
        }
    }
}

int xexp_exec_blit_alpha(const uint8_t *src, uint8_t *dst, uint32_t src_pitch, uint32_t dst_pitch,
                         uint32_t w, uint32_t h, uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy) {
    if (!src || !dst || !src_pitch || !dst_pitch || !w || !h) return -1;
    xexp_blit_ctx_t ctx = { src, dst, src_pitch, dst_pitch, w, h, sx, sy, dx, dy };
    size_t row_bytes = (size_t)w * 4U;
    size_t s_span = ((size_t)(sy + h - 1U) * (size_t)src_pitch + (size_t)sx) * 4U + row_bytes;
    size_t d_span = ((size_t)(dy + h - 1U) * (size_t)dst_pitch + (size_t)dx) * 4U + row_bytes;
    int disjoint = !xexp_ranges_overlap(src, s_span, dst, d_span);
    if (!disjoint && src == dst && (dy + h <= sy || sy + h <= dy)) disjoint = 1;
    if (disjoint && (uint64_t)w * (uint64_t)h >= XEXP_SMP_MIN_PX_HVY && h >= XEXP_SMP_MIN_ROWS) {
        xexp_par_run(h, 8U, blit_alpha_slice, &ctx);
    } else {
        blit_alpha_slice(0U, h, &ctx);
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

/* ==================== DataTypes Acceleration ==================== */

typedef struct {
    const uint8_t *src;
    uint8_t       *dst;
    uint32_t       param;
} xexp_pix_ctx_t;

static void rgb24_slice(uint32_t i0, uint32_t i1, void *vctx) {
    const xexp_pix_ctx_t *c = (const xexp_pix_ctx_t *)vctx;
    const uint8_t *s = c->src + (size_t)i0 * 3U;
    uint8_t *d = c->dst + (size_t)i0 * 4U;
    for (uint32_t i = i0; i < i1; i++, s += 3, d += 4) {
        d[0] = 0xFFU;
        d[1] = s[0];
        d[2] = s[1];
        d[3] = s[2];
    }
}

int xexp_exec_dt_rgb24_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix) {
    if (!src || !dst) return -1;
    xexp_pix_ctx_t ctx = { src, dst, 0U };
    if (npix >= XEXP_SMP_MIN_PX_BIG && !xexp_ranges_overlap(src, (size_t)npix * 3U, dst, (size_t)npix * 4U)) {
        xexp_par_run(npix, 4096U, rgb24_slice, &ctx);
    } else {
        rgb24_slice(0U, npix, &ctx);
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += (uint64_t)npix * 3ULL;
    return 0;
}

static void rgba32_slice(uint32_t i0, uint32_t i1, void *vctx) {
    const xexp_pix_ctx_t *c = (const xexp_pix_ctx_t *)vctx;
    const uint8_t *s = c->src + (size_t)i0 * 4U;
    uint8_t *d = c->dst + (size_t)i0 * 4U;
    for (uint32_t i = i0; i < i1; i++, s += 4, d += 4) {
        uint8_t r = s[0], g = s[1], b = s[2], a = s[3];
        d[0] = a; d[1] = r; d[2] = g; d[3] = b;
    }
}

int xexp_exec_dt_rgba32_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix) {
    if (!src || !dst) return -1;
    xexp_pix_ctx_t ctx = { src, dst, 0U };
    if (npix >= XEXP_SMP_MIN_PX_BIG && (src == dst || !xexp_ranges_overlap(src, (size_t)npix * 4U, dst, (size_t)npix * 4U))) {
        xexp_par_run(npix, 4096U, rgba32_slice, &ctx);
    } else {
        rgba32_slice(0U, npix, &ctx);
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += (uint64_t)npix * 4ULL;
    return 0;
}

static void bgra32_slice(uint32_t i0, uint32_t i1, void *vctx) {
    const xexp_pix_ctx_t *c = (const xexp_pix_ctx_t *)vctx;
    const uint8_t *s = c->src + (size_t)i0 * 4U;
    uint8_t *d = c->dst + (size_t)i0 * 4U;
    for (uint32_t i = i0; i < i1; i++, s += 4, d += 4) {
        uint8_t b = s[0], g = s[1], r = s[2], a = s[3];
        d[0] = a; d[1] = r; d[2] = g; d[3] = b;
    }
}

int xexp_exec_dt_bgra32_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix) {
    if (!src || !dst) return -1;
    xexp_pix_ctx_t ctx = { src, dst, 0U };
    if (npix >= XEXP_SMP_MIN_PX_BIG && (src == dst || !xexp_ranges_overlap(src, (size_t)npix * 4U, dst, (size_t)npix * 4U))) {
        xexp_par_run(npix, 4096U, bgra32_slice, &ctx);
    } else {
        bgra32_slice(0U, npix, &ctx);
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += (uint64_t)npix * 4ULL;
    return 0;
}

static void gray8_slice(uint32_t i0, uint32_t i1, void *vctx) {
    const xexp_pix_ctx_t *c = (const xexp_pix_ctx_t *)vctx;
    uint8_t *d = c->dst + (size_t)i0 * 4U;
    for (uint32_t i = i0; i < i1; i++, d += 4) {
        uint8_t y = c->src[i];
        d[0] = 0xFFU; d[1] = y; d[2] = y; d[3] = y;
    }
}

int xexp_exec_dt_gray8_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix) {
    if (!src || !dst) return -1;
    xexp_pix_ctx_t ctx = { src, dst, 0U };
    if (npix >= XEXP_SMP_MIN_PX_BIG && !xexp_ranges_overlap(src, (size_t)npix, dst, (size_t)npix * 4U)) {
        xexp_par_run(npix, 4096U, gray8_slice, &ctx);
    } else {
        gray8_slice(0U, npix, &ctx);
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += npix;
    return 0;
}

static void clut8_slice(uint32_t i0, uint32_t i1, void *vctx) {
    const xexp_pix_ctx_t *c = (const xexp_pix_ctx_t *)vctx;
    const uint8_t *pal = c->src;
    const uint8_t *idx = c->src + 1024U;
    uint8_t *d = c->dst + (size_t)i0 * 4U;
    for (uint32_t i = i0; i < i1; i++, d += 4) {
        const uint8_t *pe = pal + ((uint32_t)idx[i] * 4U);
        d[0] = pe[0]; d[1] = pe[1]; d[2] = pe[2]; d[3] = pe[3];
    }
}

int xexp_exec_dt_clut8_to_argb(const uint8_t *pal_and_idx, uint8_t *dst, uint32_t npix) {
    if (!pal_and_idx || !dst) return -1;
    xexp_pix_ctx_t ctx = { pal_and_idx, dst, 0U };
    if (npix >= XEXP_SMP_MIN_PX_BIG && !xexp_ranges_overlap(pal_and_idx, 1024U + (size_t)npix, dst, (size_t)npix * 4U)) {
        xexp_par_run(npix, 4096U, clut8_slice, &ctx);
    } else {
        clut8_slice(0U, npix, &ctx);
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += npix;
    return 0;
}

uint32_t xexp_exec_dt_byterun1(const uint8_t *src, uint32_t slen, uint8_t *dst, uint32_t dlen) {
    if (!src || !dst) return 0U;
    uint32_t si = 0U, di = 0U;
    while (si < slen && di < dlen) {
        int8_t n = (int8_t)src[si++];
        if (n >= 0) {
            uint32_t cnt = (uint32_t)n + 1U;
            if (cnt > dlen - di) cnt = dlen - di;
            if (cnt > slen - si) cnt = slen - si;
            for (uint32_t k = 0; k < cnt; k++) dst[di + k] = src[si + k];
            si += cnt;
            di += cnt;
        } else if (n != -128) {
            uint32_t cnt = (uint32_t)(1 - (int32_t)n);
            if (si >= slen) break;
            uint8_t val = src[si++];
            if (cnt > dlen - di) cnt = dlen - di;
            for (uint32_t k = 0; k < cnt; k++) dst[di + k] = val;
            di += cnt;
        }
    }
    g_xexp.cnt_datatypes++;
    g_xexp.bytes_total += di;
    return di;
}

int xexp_exec_dt_planar_to_chunky(const uint8_t *src, uint8_t *dst,
                                  uint32_t width, uint32_t depth, uint32_t rowbytes) {
    if (!src || !dst || !width || !depth || depth > 8U || !rowbytes) return -1;
    for (uint32_t x = 0; x < width; x++) dst[x] = 0U;
    for (uint32_t p = 0; p < depth; p++) {
        const uint8_t *plane = src + (size_t)p * (size_t)rowbytes;
        uint8_t bit = (uint8_t)(1U << p);
        for (uint32_t bx = 0; bx < rowbytes; bx++) {
            uint8_t b = plane[bx];
            if (!b) continue;
            uint32_t base_x = bx * 8U;
            if (base_x >= width) break;
            uint32_t lim = (width - base_x < 8U) ? (width - base_x) : 8U;
            for (uint32_t k = 0; k < lim; k++) {
                if (b & (uint8_t)(0x80U >> k)) dst[base_x + k] |= bit;
            }
        }
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += width;
    g_xexp.bytes_total += (uint64_t)depth * (uint64_t)rowbytes;
    return 0;
}

typedef struct {
    const uint8_t *src;
    uint8_t       *dst;
    uint32_t       sw, sh, dw, dh;
    uint32_t       x_step, y_step;
} xexp_scale_ctx_t;

static void scale_nearest_slice(uint32_t y0, uint32_t y1, void *vctx) {
    const xexp_scale_ctx_t *c = (const xexp_scale_ctx_t *)vctx;
    uint32_t sy_fp = y0 * c->y_step;
    for (uint32_t dy = y0; dy < y1; dy++, sy_fp += c->y_step) {
        uint32_t sy = sy_fp >> 16;
        if (sy >= c->sh) sy = c->sh - 1U;
        const uint32_t *srow = (const uint32_t *)(c->src + (size_t)sy * (size_t)c->sw * 4U);
        uint32_t *drow = (uint32_t *)(c->dst + (size_t)dy * (size_t)c->dw * 4U);
        uint32_t sx_fp = 0U;
        for (uint32_t dx = 0; dx < c->dw; dx++, sx_fp += c->x_step) {
            uint32_t sx = sx_fp >> 16;
            if (sx >= c->sw) sx = c->sw - 1U;
            drow[dx] = srow[sx];
        }
    }
}

int xexp_exec_dt_scale_nearest(const uint8_t *src, uint8_t *dst,
                               uint32_t sw, uint32_t sh, uint32_t dw, uint32_t dh) {
    if (!src || !dst || !sw || !sh || !dw || !dh) return -1;
    xexp_scale_ctx_t ctx = {
        src, dst, sw, sh, dw, dh,
        (uint32_t)(((uint64_t)sw << 16) / dw),
        (uint32_t)(((uint64_t)sh << 16) / dh)
    };
    if ((uint64_t)dw * (uint64_t)dh >= XEXP_SMP_MIN_PX_HVY && dh >= XEXP_SMP_MIN_ROWS &&
        !xexp_ranges_overlap(src, (size_t)sw * sh * 4U, dst, (size_t)dw * dh * 4U)) {
        xexp_par_run(dh, 8U, scale_nearest_slice, &ctx);
    } else {
        scale_nearest_slice(0U, dh, &ctx);
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += (uint64_t)dw * (uint64_t)dh;
    return 0;
}

static void scale_bilinear_slice(uint32_t dy0, uint32_t dy1, void *vctx) {
    const xexp_scale_ctx_t *c = (const xexp_scale_ctx_t *)vctx;
    uint32_t sy_fp = dy0 * c->y_step;
    for (uint32_t dy = dy0; dy < dy1; dy++, sy_fp += c->y_step) {
        uint32_t y0 = sy_fp >> 16;
        uint32_t y1 = (y0 + 1U < c->sh) ? (y0 + 1U) : y0;
        uint32_t fy = (sy_fp >> 8) & 0xFFU;
        uint32_t ify = 256U - fy;
        const uint8_t *r0 = c->src + (size_t)y0 * (size_t)c->sw * 4U;
        const uint8_t *r1 = c->src + (size_t)y1 * (size_t)c->sw * 4U;
        uint8_t *dp = c->dst + (size_t)dy * (size_t)c->dw * 4U;
        uint32_t sx_fp = 0U;
        for (uint32_t dx = 0; dx < c->dw; dx++, sx_fp += c->x_step, dp += 4) {
            uint32_t x0 = sx_fp >> 16;
            uint32_t x1 = (x0 + 1U < c->sw) ? (x0 + 1U) : x0;
            uint32_t fx = (sx_fp >> 8) & 0xFFU;
            uint32_t ifx = 256U - fx;
            const uint8_t *p00 = r0 + x0 * 4U;
            const uint8_t *p01 = r0 + x1 * 4U;
            const uint8_t *p10 = r1 + x0 * 4U;
            const uint8_t *p11 = r1 + x1 * 4U;
            for (int ch = 0; ch < 4; ch++) {
                uint32_t top = (uint32_t)p00[ch] * ifx + (uint32_t)p01[ch] * fx;
                uint32_t bot = (uint32_t)p10[ch] * ifx + (uint32_t)p11[ch] * fx;
                dp[ch] = (uint8_t)((top * ify + bot * fy) >> 16);
            }
        }
    }
}

int xexp_exec_dt_scale_bilinear(const uint8_t *src, uint8_t *dst,
                                uint32_t sw, uint32_t sh, uint32_t dw, uint32_t dh) {
    if (!src || !dst || !sw || !sh || !dw || !dh) return -1;
    if (sw == dw && sh == dh) {
        size_t nb = (size_t)sw * (size_t)sh * 4U;
        for (size_t i = 0; i < nb; i++) dst[i] = src[i];
        g_xexp.cnt_datatypes++;
        g_xexp.px_total += (uint64_t)dw * (uint64_t)dh;
        return 0;
    }
    xexp_scale_ctx_t ctx = {
        src, dst, sw, sh, dw, dh,
        (uint32_t)(((uint64_t)(sw > 1U ? sw - 1U : 0U) << 16) / (dw > 1U ? dw - 1U : 1U)),
        (uint32_t)(((uint64_t)(sh > 1U ? sh - 1U : 0U) << 16) / (dh > 1U ? dh - 1U : 1U))
    };
    if ((uint64_t)dw * (uint64_t)dh >= XEXP_SMP_MIN_PX_HVY && dh >= XEXP_SMP_MIN_ROWS &&
        !xexp_ranges_overlap(src, (size_t)sw * sh * 4U, dst, (size_t)dw * dh * 4U)) {
        xexp_par_run(dh, 8U, scale_bilinear_slice, &ctx);
    } else {
        scale_bilinear_slice(0U, dh, &ctx);
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += (uint64_t)dw * (uint64_t)dh;
    return 0;
}

uint32_t xexp_exec_dt_adler32(const uint8_t *src, uint32_t len, uint32_t init) {
    uint32_t a = init & 0xFFFFU;
    uint32_t b = (init >> 16) & 0xFFFFU;
    if (init == 0U) { a = 1U; b = 0U; }
    uint32_t i = 0U;
    while (i < len) {
        uint32_t blk = len - i;
        if (blk > 5552U) blk = 5552U;
        for (uint32_t k = 0; k < blk; k++) {
            a += src[i + k];
            b += a;
        }
        a %= 65521U;
        b %= 65521U;
        i += blk;
    }
    g_xexp.cnt_datatypes++;
    g_xexp.bytes_total += len;
    return (b << 16) | a;
}

uint32_t xexp_exec_dt_crc32(const uint8_t *src, uint32_t len, uint32_t init) {
    init_crc32();
    uint32_t c = init ^ 0xFFFFFFFFU;
    for (uint32_t i = 0; i < len; i++) {
        c = g_crc32_tab[(c ^ src[i]) & 0xFFU] ^ (c >> 8);
    }
    g_xexp.cnt_datatypes++;
    g_xexp.bytes_total += len;
    return c ^ 0xFFFFFFFFU;
}

/* ==================== Web Browser Acceleration ==================== */

uint32_t xexp_exec_web_fnv1a(const uint8_t *src, uint32_t len, uint32_t seed) {
    uint32_t h = seed ? seed : 2166136261U;
    for (uint32_t i = 0; i < len; i++) {
        h ^= src[i];
        h *= 16777619U;
    }
    g_xexp.cnt_web++;
    g_xexp.bytes_total += len;
    return h;
}

void xexp_exec_web_lower_ascii(const uint8_t *src, uint8_t *dst, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        uint8_t c = src[i];
        dst[i] = (c >= 'A' && c <= 'Z') ? (uint8_t)(c + 32U) : c;
    }
    g_xexp.cnt_web++;
    g_xexp.bytes_total += len;
}

uint32_t xexp_exec_web_find_char(const uint8_t *src, uint32_t len, uint8_t ch) {
    g_xexp.cnt_web++;
    g_xexp.bytes_total += len;
    for (uint32_t i = 0; i < len; i++) {
        if (src[i] == ch) return i;
    }
    return 0xFFFFFFFFU;
}

static inline uint8_t ascii_lc(uint8_t c) {
    return (c >= 'A' && c <= 'Z') ? (uint8_t)(c + 32U) : c;
}

uint32_t xexp_exec_web_find_substr(const uint8_t *hay, uint32_t hay_len,
                                   const uint8_t *needle, uint32_t nlen, int ci) {
    g_xexp.cnt_web++;
    g_xexp.bytes_total += hay_len;
    if (nlen == 0U) return 0U;
    if (nlen > hay_len) return 0xFFFFFFFFU;
    uint32_t limit = hay_len - nlen;
    uint8_t n0 = ci ? ascii_lc(needle[0]) : needle[0];
    for (uint32_t i = 0; i <= limit; i++) {
        uint8_t h0 = ci ? ascii_lc(hay[i]) : hay[i];
        if (h0 != n0) continue;
        uint32_t k = 1U;
        if (ci) {
            while (k < nlen && ascii_lc(hay[i + k]) == ascii_lc(needle[k])) k++;
        } else {
            while (k < nlen && hay[i + k] == needle[k]) k++;
        }
        if (k == nlen) return i;
    }
    return 0xFFFFFFFFU;
}

static void web_alpha_op_slice(uint32_t i0, uint32_t i1, void *vctx) {
    const xexp_pix_ctx_t *c = (const xexp_pix_ctx_t *)vctx;
    uint32_t opacity = c->param;
    const uint8_t *s = c->src + (size_t)i0 * 4U;
    uint8_t *d = c->dst + (size_t)i0 * 4U;
    for (uint32_t i = i0; i < i1; i++, s += 4, d += 4) {
        uint32_t sv = rd32_be(s);
        uint32_t a = ((sv >> 24) * opacity + 127U) / 255U;
        if (a == 0U) continue;
        if (a >= 255U) wr32_be(d, sv | 0xFF000000U);
        else wr32_be(d, alpha_blend_argb(rd32_be(d), sv, a));
    }
}

int xexp_exec_web_blit_alpha_op(const uint8_t *src, uint8_t *dst, uint32_t npix, uint32_t opacity) {
    if (!src || !dst) return -1;
    if (opacity > 255U) opacity = 255U;
    xexp_pix_ctx_t ctx = { src, dst, opacity };
    if (npix >= XEXP_SMP_MIN_PX_HVY && (src == dst || !xexp_ranges_overlap(src, (size_t)npix * 4U, dst, (size_t)npix * 4U))) {
        xexp_par_run(npix, 2048U, web_alpha_op_slice, &ctx);
    } else {
        web_alpha_op_slice(0U, npix, &ctx);
    }
    g_xexp.cnt_web++;
    g_xexp.px_total += npix;
    return 0;
}

typedef struct {
    const uint8_t *src;
    uint8_t       *dst;
    uint32_t       w, h, radius;
} xexp_blur_ctx_t;

static void box_blur_h_slice(uint32_t y0, uint32_t y1, void *vctx) {
    const xexp_blur_ctx_t *c = (const xexp_blur_ctx_t *)vctx;
    uint32_t win = c->radius * 2U + 1U;
    for (uint32_t y = y0; y < y1; y++) {
        const uint8_t *sr = c->src + (size_t)y * (size_t)c->w * 4U;
        uint8_t *dr = c->dst + (size_t)y * (size_t)c->w * 4U;
        uint32_t sa = 0U, sr_s = 0U, sg = 0U, sb = 0U;
        for (int32_t k = -(int32_t)c->radius; k <= (int32_t)c->radius; k++) {
            uint32_t cx = (k < 0) ? 0U : (((uint32_t)k >= c->w) ? (c->w - 1U) : (uint32_t)k);
            const uint8_t *p = sr + cx * 4U;
            sa += p[0]; sr_s += p[1]; sg += p[2]; sb += p[3];
        }
        for (uint32_t x = 0; x < c->w; x++) {
            uint8_t *o = dr + x * 4U;
            o[0] = (uint8_t)(sa / win);
            o[1] = (uint8_t)(sr_s / win);
            o[2] = (uint8_t)(sg / win);
            o[3] = (uint8_t)(sb / win);
            int32_t lx = (int32_t)x - (int32_t)c->radius;
            int32_t rx = (int32_t)x + (int32_t)c->radius + 1;
            uint32_t clx = (lx < 0) ? 0U : (uint32_t)lx;
            uint32_t crx = (rx >= (int32_t)c->w) ? (c->w - 1U) : (uint32_t)rx;
            const uint8_t *pl = sr + clx * 4U;
            const uint8_t *pr = sr + crx * 4U;
            sa = sa + pr[0] - pl[0];
            sr_s = sr_s + pr[1] - pl[1];
            sg = sg + pr[2] - pl[2];
            sb = sb + pr[3] - pl[3];
        }
    }
}

int xexp_exec_web_box_blur_h(const uint8_t *src, uint8_t *dst, uint32_t w, uint32_t h, uint32_t radius) {
    if (!src || !dst || !w || !h) return -1;
    if (radius == 0U) {
        size_t nb = (size_t)w * (size_t)h * 4U;
        for (size_t i = 0; i < nb; i++) dst[i] = src[i];
        return 0;
    }
    if (radius > 16U) radius = 16U;
    xexp_blur_ctx_t ctx = { src, dst, w, h, radius };
    if ((uint64_t)w * (uint64_t)h >= XEXP_SMP_MIN_PX_HVY && h >= XEXP_SMP_MIN_ROWS &&
        !xexp_ranges_overlap(src, (size_t)w * h * 4U, dst, (size_t)w * h * 4U)) {
        xexp_par_run(h, 8U, box_blur_h_slice, &ctx);
    } else {
        box_blur_h_slice(0U, h, &ctx);
    }
    g_xexp.cnt_web++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

/* ==================== Honest SMP Speedup Micro-Benchmark ==================== */

#ifndef XEXP_HOST_TEST
#include "ukernel.h"
static uint64_t xexp_bench_us(void) {
    if (g_acpi.pm_timer_port) {
        uint32_t t = inl((uint16_t)g_acpi.pm_timer_port) & 0x00FFFFFFU;
        return ((uint64_t)t * 100ULL) / 358ULL;
    }
    return timer_ms() * 1000ULL;
}
#else
#include <time.h>
static uint64_t xexp_bench_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000L);
}
#endif

static uint32_t xexp_bench_diff_us(uint64_t t0, uint64_t t1) {
#ifndef XEXP_HOST_TEST
    if (g_acpi.pm_timer_port) {
        /* Handle 24-bit PM timer wraparound (~4.68 s) */
        const uint64_t max_us = ((0x01000000ULL) * 100ULL) / 358ULL;
        uint64_t d = (t1 >= t0) ? (t1 - t0) : (t1 + max_us - t0);
        return (d > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : (uint32_t)d;
    }
#endif
    return (t1 >= t0) ? (uint32_t)(t1 - t0) : 1U;
}

uint32_t xexp_exec_smp_bench(uint8_t *buf_a, uint8_t *buf_b, uint32_t w, uint32_t h,
                             uint32_t *out_single_us, uint32_t *out_multi_us) {
    if (!buf_a || !buf_b || w < 32U || h < 32U) return 100U;
    uint32_t saved_flags = g_xexp.flags;
    uint32_t saved_ci = g_xexp.cnt_intuition;
    uint32_t saved_cd = g_xexp.cnt_datatypes;
    uint32_t saved_cw = g_xexp.cnt_web;
    uint64_t saved_px = g_xexp.px_total;
    uint64_t saved_by = g_xexp.bytes_total;

    const int iters = 8;
    /* Pass 1: single-core */
    g_xexp.flags = saved_flags & ~XEXP_CAP_SMP;
    uint64_t t0 = xexp_bench_us();
    for (int i = 0; i < iters; i++) {
        (void)xexp_exec_grad_rect(buf_a, w, 0, 0, w, h, 0xFF103060U, 0xFF80C0F0U);
        (void)xexp_exec_blend_rect(buf_a, w, 0, 0, w, h, 0x80FF8822U);
        (void)xexp_exec_dt_scale_bilinear(buf_a, buf_b, w, h, w, h);
        (void)xexp_exec_web_box_blur_h(buf_a, buf_b, w, h, 3U);
    }
    uint64_t t1 = xexp_bench_us();
    uint32_t s_us = xexp_bench_diff_us(t0, t1);
    if (s_us == 0U) s_us = 1U;

    /* Pass 2: multi-core (if AP workers online) */
    uint32_t m_us = s_us;
#ifndef XEXP_NO_SMP
    if (smp_pool_worker_count() > 0U) {
        g_xexp.flags = saved_flags | XEXP_CAP_SMP;
        uint64_t t2 = xexp_bench_us();
        for (int i = 0; i < iters; i++) {
            (void)xexp_exec_grad_rect(buf_a, w, 0, 0, w, h, 0xFF103060U, 0xFF80C0F0U);
            (void)xexp_exec_blend_rect(buf_a, w, 0, 0, w, h, 0x80FF8822U);
            (void)xexp_exec_dt_scale_bilinear(buf_a, buf_b, w, h, w, h);
            (void)xexp_exec_web_box_blur_h(buf_a, buf_b, w, h, 3U);
        }
        uint64_t t3 = xexp_bench_us();
        m_us = xexp_bench_diff_us(t2, t3);
        if (m_us == 0U) m_us = 1U;
    }
#endif

    g_xexp.flags = saved_flags;
    g_xexp.cnt_intuition = saved_ci;
    g_xexp.cnt_datatypes = saved_cd;
    g_xexp.cnt_web = saved_cw;
    g_xexp.px_total = saved_px;
    g_xexp.bytes_total = saved_by;

    if (out_single_us) *out_single_us = s_us;
    if (out_multi_us)  *out_multi_us  = m_us;
    uint32_t ratio = (uint32_t)(((uint64_t)s_us * 100ULL) / (uint64_t)m_us);
    return ratio ? ratio : 100U;
}
