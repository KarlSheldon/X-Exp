/*
 * X-Exp Native x86_64 Acceleration Bridge Implementation
 * Executes bulk Intuition drawing, DataTypes decoding/scaling, and AmigaWeb
 * DOM/CSS/pixel operations directly on the x86_64 host CPU in freestanding mode.
 */
#include "xexp_bridge.h"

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

void xexp_bridge_init(void) {
    g_xexp.flags = XEXP_CAP_ALL;
    g_xexp.cnt_intuition = 0U;
    g_xexp.cnt_datatypes = 0U;
    g_xexp.cnt_web = 0U;
    g_xexp.px_total = 0ULL;
    g_xexp.bytes_total = 0ULL;
    init_crc32();
}

const xexp_bridge_state_t *xexp_bridge_get_state(void) {
    return &g_xexp;
}

void xexp_bridge_set_flags(uint32_t flags) {
    g_xexp.flags = flags & XEXP_CAP_ALL;
}

void xexp_bridge_reset_stats(void) {
    g_xexp.cnt_intuition = 0U;
    g_xexp.cnt_datatypes = 0U;
    g_xexp.cnt_web = 0U;
    g_xexp.px_total = 0ULL;
    g_xexp.bytes_total = 0ULL;
}

/* ==================== Intuition Drawing ==================== */

int xexp_exec_fill_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y,
                        uint32_t w, uint32_t h, uint32_t argb) {
    if (!dst || !pitch_px || !w || !h) return -1;
    uint32_t be_val = __builtin_bswap32(argb);
    for (uint32_t row = 0; row < h; row++) {
        uint32_t *p = (uint32_t *)(dst + ((size_t)(y + (int32_t)row) * (size_t)pitch_px + (size_t)x) * 4U);
        for (uint32_t col = 0; col < w; col++) {
            p[col] = be_val;
        }
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

int xexp_exec_grad_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y,
                        uint32_t w, uint32_t h, uint32_t c_top, uint32_t c_bot) {
    if (!dst || !pitch_px || !w || !h) return -1;
    int32_t tr = (int32_t)((c_top >> 16) & 0xFFU);
    int32_t tg = (int32_t)((c_top >> 8)  & 0xFFU);
    int32_t tb = (int32_t)(c_top & 0xFFU);
    int32_t br = (int32_t)((c_bot >> 16) & 0xFFU);
    int32_t bg = (int32_t)((c_bot >> 8)  & 0xFFU);
    int32_t bb = (int32_t)(c_bot & 0xFFU);
    uint32_t denom = (h > 1U) ? (h - 1U) : 1U;
    for (uint32_t row = 0; row < h; row++) {
        uint32_t r = (uint32_t)(tr + ((br - tr) * (int32_t)row) / (int32_t)denom);
        uint32_t g = (uint32_t)(tg + ((bg - tg) * (int32_t)row) / (int32_t)denom);
        uint32_t b = (uint32_t)(tb + ((bb - tb) * (int32_t)row) / (int32_t)denom);
        uint32_t be_val = __builtin_bswap32(0xFF000000U | (r << 16) | (g << 8) | b);
        uint32_t *p = (uint32_t *)(dst + ((size_t)(y + (int32_t)row) * (size_t)pitch_px + (size_t)x) * 4U);
        for (uint32_t col = 0; col < w; col++) {
            p[col] = be_val;
        }
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

int xexp_exec_blend_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y,
                         uint32_t w, uint32_t h, uint32_t argb) {
    if (!dst || !pitch_px || !w || !h) return -1;
    uint32_t a = (argb >> 24) & 0xFFU;
    if (a == 0U) return 0;
    if (a == 255U) return xexp_exec_fill_rect(dst, pitch_px, x, y, w, h, argb);
    for (uint32_t row = 0; row < h; row++) {
        uint8_t *p = dst + ((size_t)(y + (int32_t)row) * (size_t)pitch_px + (size_t)x) * 4U;
        for (uint32_t col = 0; col < w; col++, p += 4) {
            uint32_t out = alpha_blend_argb(rd32_be(p), argb, a);
            wr32_be(p, out);
        }
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

int xexp_exec_xor_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y,
                       uint32_t w, uint32_t h, uint32_t mask) {
    if (!dst || !pitch_px || !w || !h) return -1;
    uint32_t be_mask = __builtin_bswap32(mask & 0x00FFFFFFU);
    for (uint32_t row = 0; row < h; row++) {
        uint32_t *p = (uint32_t *)(dst + ((size_t)(y + (int32_t)row) * (size_t)pitch_px + (size_t)x) * 4U);
        for (uint32_t col = 0; col < w; col++) {
            p[col] ^= be_mask;
        }
    }
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

int xexp_exec_blit_copy(const uint8_t *src, uint8_t *dst, uint32_t src_pitch, uint32_t dst_pitch,
                        uint32_t w, uint32_t h, uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy) {
    if (!src || !dst || !src_pitch || !dst_pitch || !w || !h) return -1;
    size_t row_bytes = (size_t)w * 4U;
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
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

int xexp_exec_blit_alpha(const uint8_t *src, uint8_t *dst, uint32_t src_pitch, uint32_t dst_pitch,
                         uint32_t w, uint32_t h, uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy) {
    if (!src || !dst || !src_pitch || !dst_pitch || !w || !h) return -1;
    for (uint32_t row = 0; row < h; row++) {
        const uint8_t *sp = src + ((size_t)(sy + row) * (size_t)src_pitch + (size_t)sx) * 4U;
        uint8_t *dp = dst + ((size_t)(dy + row) * (size_t)dst_pitch + (size_t)dx) * 4U;
        for (uint32_t col = 0; col < w; col++, sp += 4, dp += 4) {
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
    g_xexp.cnt_intuition++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}

/* ==================== DataTypes Acceleration ==================== */

int xexp_exec_dt_rgb24_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix) {
    if (!src || !dst) return -1;
    for (uint32_t i = 0; i < npix; i++, src += 3, dst += 4) {
        dst[0] = 0xFFU;
        dst[1] = src[0];
        dst[2] = src[1];
        dst[3] = src[2];
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += (uint64_t)npix * 3ULL;
    return 0;
}

int xexp_exec_dt_rgba32_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix) {
    if (!src || !dst) return -1;
    for (uint32_t i = 0; i < npix; i++, src += 4, dst += 4) {
        uint8_t r = src[0], g = src[1], b = src[2], a = src[3];
        dst[0] = a; dst[1] = r; dst[2] = g; dst[3] = b;
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += (uint64_t)npix * 4ULL;
    return 0;
}

int xexp_exec_dt_bgra32_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix) {
    if (!src || !dst) return -1;
    for (uint32_t i = 0; i < npix; i++, src += 4, dst += 4) {
        uint8_t b = src[0], g = src[1], r = src[2], a = src[3];
        dst[0] = a; dst[1] = r; dst[2] = g; dst[3] = b;
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += (uint64_t)npix * 4ULL;
    return 0;
}

int xexp_exec_dt_gray8_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix) {
    if (!src || !dst) return -1;
    for (uint32_t i = 0; i < npix; i++, dst += 4) {
        uint8_t y = src[i];
        dst[0] = 0xFFU; dst[1] = y; dst[2] = y; dst[3] = y;
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += npix;
    g_xexp.bytes_total += npix;
    return 0;
}

int xexp_exec_dt_clut8_to_argb(const uint8_t *pal_and_idx, uint8_t *dst, uint32_t npix) {
    if (!pal_and_idx || !dst) return -1;
    const uint8_t *pal = pal_and_idx;
    const uint8_t *idx = pal_and_idx + 1024U;
    for (uint32_t i = 0; i < npix; i++, dst += 4) {
        const uint8_t *pe = pal + ((uint32_t)idx[i] * 4U);
        dst[0] = pe[0]; dst[1] = pe[1]; dst[2] = pe[2]; dst[3] = pe[3];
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

int xexp_exec_dt_scale_nearest(const uint8_t *src, uint8_t *dst,
                               uint32_t sw, uint32_t sh, uint32_t dw, uint32_t dh) {
    if (!src || !dst || !sw || !sh || !dw || !dh) return -1;
    uint32_t x_step = (uint32_t)(((uint64_t)sw << 16) / dw);
    uint32_t y_step = (uint32_t)(((uint64_t)sh << 16) / dh);
    uint32_t sy_fp = 0U;
    for (uint32_t dy = 0; dy < dh; dy++, sy_fp += y_step) {
        uint32_t sy = sy_fp >> 16;
        if (sy >= sh) sy = sh - 1U;
        const uint32_t *srow = (const uint32_t *)(src + (size_t)sy * (size_t)sw * 4U);
        uint32_t *drow = (uint32_t *)(dst + (size_t)dy * (size_t)dw * 4U);
        uint32_t sx_fp = 0U;
        for (uint32_t dx = 0; dx < dw; dx++, sx_fp += x_step) {
            uint32_t sx = sx_fp >> 16;
            if (sx >= sw) sx = sw - 1U;
            drow[dx] = srow[sx];
        }
    }
    g_xexp.cnt_datatypes++;
    g_xexp.px_total += (uint64_t)dw * (uint64_t)dh;
    return 0;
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
    uint32_t x_step = (uint32_t)(((uint64_t)(sw > 1U ? sw - 1U : 0U) << 16) / (dw > 1U ? dw - 1U : 1U));
    uint32_t y_step = (uint32_t)(((uint64_t)(sh > 1U ? sh - 1U : 0U) << 16) / (dh > 1U ? dh - 1U : 1U));
    uint32_t sy_fp = 0U;
    for (uint32_t dy = 0; dy < dh; dy++, sy_fp += y_step) {
        uint32_t y0 = sy_fp >> 16;
        uint32_t y1 = (y0 + 1U < sh) ? (y0 + 1U) : y0;
        uint32_t fy = (sy_fp >> 8) & 0xFFU;
        uint32_t ify = 256U - fy;
        const uint8_t *r0 = src + (size_t)y0 * (size_t)sw * 4U;
        const uint8_t *r1 = src + (size_t)y1 * (size_t)sw * 4U;
        uint8_t *dp = dst + (size_t)dy * (size_t)dw * 4U;
        uint32_t sx_fp = 0U;
        for (uint32_t dx = 0; dx < dw; dx++, sx_fp += x_step, dp += 4) {
            uint32_t x0 = sx_fp >> 16;
            uint32_t x1 = (x0 + 1U < sw) ? (x0 + 1U) : x0;
            uint32_t fx = (sx_fp >> 8) & 0xFFU;
            uint32_t ifx = 256U - fx;
            const uint8_t *p00 = r0 + x0 * 4U;
            const uint8_t *p01 = r0 + x1 * 4U;
            const uint8_t *p10 = r1 + x0 * 4U;
            const uint8_t *p11 = r1 + x1 * 4U;
            for (int c = 0; c < 4; c++) {
                uint32_t top = (uint32_t)p00[c] * ifx + (uint32_t)p01[c] * fx;
                uint32_t bot = (uint32_t)p10[c] * ifx + (uint32_t)p11[c] * fx;
                dp[c] = (uint8_t)((top * ify + bot * fy) >> 16);
            }
        }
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

int xexp_exec_web_blit_alpha_op(const uint8_t *src, uint8_t *dst, uint32_t npix, uint32_t opacity) {
    if (!src || !dst) return -1;
    if (opacity > 255U) opacity = 255U;
    for (uint32_t i = 0; i < npix; i++, src += 4, dst += 4) {
        uint32_t sv = rd32_be(src);
        uint32_t a = ((sv >> 24) * opacity + 127U) / 255U;
        if (a == 0U) continue;
        if (a >= 255U) wr32_be(dst, sv | 0xFF000000U);
        else wr32_be(dst, alpha_blend_argb(rd32_be(dst), sv, a));
    }
    g_xexp.cnt_web++;
    g_xexp.px_total += npix;
    return 0;
}

int xexp_exec_web_box_blur_h(const uint8_t *src, uint8_t *dst, uint32_t w, uint32_t h, uint32_t radius) {
    if (!src || !dst || !w || !h) return -1;
    if (radius == 0U) {
        size_t nb = (size_t)w * (size_t)h * 4U;
        for (size_t i = 0; i < nb; i++) dst[i] = src[i];
        return 0;
    }
    if (radius > 16U) radius = 16U;
    uint32_t win = radius * 2U + 1U;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *sr = src + (size_t)y * (size_t)w * 4U;
        uint8_t *dr = dst + (size_t)y * (size_t)w * 4U;
        uint32_t sa = 0U, sr_s = 0U, sg = 0U, sb = 0U;
        for (int32_t k = -(int32_t)radius; k <= (int32_t)radius; k++) {
            uint32_t cx = (k < 0) ? 0U : (((uint32_t)k >= w) ? (w - 1U) : (uint32_t)k);
            const uint8_t *p = sr + cx * 4U;
            sa += p[0]; sr_s += p[1]; sg += p[2]; sb += p[3];
        }
        for (uint32_t x = 0; x < w; x++) {
            uint8_t *o = dr + x * 4U;
            o[0] = (uint8_t)(sa / win);
            o[1] = (uint8_t)(sr_s / win);
            o[2] = (uint8_t)(sg / win);
            o[3] = (uint8_t)(sb / win);
            int32_t lx = (int32_t)x - (int32_t)radius;
            int32_t rx = (int32_t)x + (int32_t)radius + 1;
            uint32_t clx = (lx < 0) ? 0U : (uint32_t)lx;
            uint32_t crx = (rx >= (int32_t)w) ? (w - 1U) : (uint32_t)rx;
            const uint8_t *pl = sr + clx * 4U;
            const uint8_t *pr = sr + crx * 4U;
            sa = sa + pr[0] - pl[0];
            sr_s = sr_s + pr[1] - pl[1];
            sg = sg + pr[2] - pl[2];
            sb = sb + pr[3] - pl[3];
        }
    }
    g_xexp.cnt_web++;
    g_xexp.px_total += (uint64_t)w * (uint64_t)h;
    return 0;
}
