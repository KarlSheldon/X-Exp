/* Clean-room chunky.library v4.1 (8-bit chunky pixel/vector/blit graphics).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-108 (14 functions).
 */
#include "aminet_lib_common.h"

typedef struct {
    ULONG  w, h, stride;
    UBYTE *pixels;
    ULONG  bytes;
} chk_bm_t;

struct Library *chk_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 4;
    lib->lib_Revision = 1;
    return lib;
}

chk_bm_t *c_CHK_AllocBitMap(ULONG w, ULONG h) {
    if (!w || !h || w > 2048 || h > 2048) return NULL;
    chk_bm_t *bm = (chk_bm_t *)am_AllocMem(sizeof(*bm), MEMF_PUBLIC | MEMF_CLEAR);
    if (!bm) return NULL;
    bm->w = w; bm->h = h; bm->stride = w; bm->bytes = w * h;
    bm->pixels = (UBYTE *)am_AllocMem(bm->bytes, MEMF_PUBLIC | MEMF_CLEAR);
    if (!bm->pixels) { am_FreeMem(bm, sizeof(*bm)); return NULL; }
    return bm;
}
void c_CHK_FreeBitMap(chk_bm_t *bm) {
    if (!bm) return;
    if (bm->pixels && bm->bytes) am_FreeMem(bm->pixels, bm->bytes);
    am_FreeMem(bm, sizeof(*bm));
}
void c_CHK_Clear(chk_bm_t *bm, ULONG pen) {
    if (bm && bm->pixels) memset(bm->pixels, (int)(pen & 0xFFU), bm->bytes);
}
void c_CHK_Plot(chk_bm_t *bm, LONG x, LONG y, ULONG pen) {
    if (!bm || !bm->pixels || x < 0 || y < 0 || (ULONG)x >= bm->w || (ULONG)y >= bm->h) return;
    bm->pixels[(ULONG)y * bm->stride + (ULONG)x] = (UBYTE)(pen & 0xFFU);
}
ULONG c_CHK_ReadPixel(chk_bm_t *bm, LONG x, LONG y) {
    if (!bm || !bm->pixels || x < 0 || y < 0 || (ULONG)x >= bm->w || (ULONG)y >= bm->h) return 0;
    return (ULONG)bm->pixels[(ULONG)y * bm->stride + (ULONG)x];
}
void c_CHK_DrawLine(chk_bm_t *bm, LONG x0, LONG y0, LONG x1, LONG y1, ULONG pen) {
    if (!bm || !bm->pixels) return;
    LONG dx = x1 - x0; if (dx < 0) dx = -dx;
    LONG dy = y1 - y0; if (dy < 0) dy = -dy;
    dy = -dy;
    LONG sx = x0 < x1 ? 1 : -1;
    LONG sy = y0 < y1 ? 1 : -1;
    LONG err = dx + dy, guard = 0;
    while (guard++ < 4096) {
        c_CHK_Plot(bm, x0, y0, pen);
        if (x0 == x1 && y0 == y1) break;
        LONG e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
void c_CHK_DrawRect(chk_bm_t *bm, LONG x, LONG y, LONG w, LONG h, ULONG pen) {
    if (!bm || w <= 0 || h <= 0) return;
    c_CHK_DrawLine(bm, x, y, x + w - 1, y, pen);
    c_CHK_DrawLine(bm, x, y + h - 1, x + w - 1, y + h - 1, pen);
    c_CHK_DrawLine(bm, x, y, x, y + h - 1, pen);
    c_CHK_DrawLine(bm, x + w - 1, y, x + w - 1, y + h - 1, pen);
}
void c_CHK_FillRect(chk_bm_t *bm, LONG x, LONG y, LONG w, LONG h, ULONG pen) {
    if (!bm || !bm->pixels || w <= 0 || h <= 0) return;
    LONG x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    LONG x1 = x + w; if (x1 > (LONG)bm->w) x1 = (LONG)bm->w;
    LONG y1 = y + h; if (y1 > (LONG)bm->h) y1 = (LONG)bm->h;
    if (x0 >= x1 || y0 >= y1) return;
    for (LONG yy = y0; yy < y1; yy++) {
        memset(bm->pixels + (ULONG)yy * bm->stride + (ULONG)x0, (int)(pen & 0xFFU), (unsigned long)(x1 - x0));
    }
}
void c_CHK_DrawEllipse(chk_bm_t *bm, LONG cx, LONG cy, LONG rx, LONG ry, ULONG pen) {
    if (!bm || rx <= 0 || ry <= 0) return;
    LONG x = 0, y = ry;
    LONG rx2 = rx * rx, ry2 = ry * ry;
    LONG d1 = ry2 - rx2 * ry + (rx2 >> 2);
    LONG dx = 2 * ry2 * x, dy = 2 * rx2 * y;
    while (dx < dy) {
        c_CHK_Plot(bm, cx + x, cy + y, pen); c_CHK_Plot(bm, cx - x, cy + y, pen);
        c_CHK_Plot(bm, cx + x, cy - y, pen); c_CHK_Plot(bm, cx - x, cy - y, pen);
        if (d1 < 0) { x++; dx += 2 * ry2; d1 += dx + ry2; }
        else { x++; y--; dx += 2 * ry2; dy -= 2 * rx2; d1 += dx - dy + ry2; }
    }
    LONG d2 = ry2 * (x * x + x) + rx2 * (y - 1) * (y - 1) - rx2 * ry2;
    while (y >= 0) {
        c_CHK_Plot(bm, cx + x, cy + y, pen); c_CHK_Plot(bm, cx - x, cy + y, pen);
        c_CHK_Plot(bm, cx + x, cy - y, pen); c_CHK_Plot(bm, cx - x, cy - y, pen);
        if (d2 > 0) { y--; dy -= 2 * rx2; d2 += rx2 - dy; }
        else { y--; x++; dx += 2 * ry2; dy -= 2 * rx2; d2 += dx - dy + rx2; }
    }
}
void c_CHK_Scroll(chk_bm_t *bm, LONG dx, LONG dy) {
    if (!bm || !bm->pixels || (!dx && !dy)) return;
    if (dy > 0 && (ULONG)dy < bm->h) {
        am_memmove(bm->pixels + (ULONG)dy * bm->stride, bm->pixels, (bm->h - (ULONG)dy) * bm->stride);
        memset(bm->pixels, 0, (ULONG)dy * bm->stride);
    } else if (dy < 0 && (ULONG)(-dy) < bm->h) {
        ULONG ady = (ULONG)(-dy);
        am_memmove(bm->pixels, bm->pixels + ady * bm->stride, (bm->h - ady) * bm->stride);
        memset(bm->pixels + (bm->h - ady) * bm->stride, 0, ady * bm->stride);
    }
    (void)dx;
}
void c_CHK_Scale(chk_bm_t *src, chk_bm_t *dst) {
    if (!src || !dst || !src->pixels || !dst->pixels) return;
    for (ULONG y = 0; y < dst->h; y++) {
        ULONG sy = (y * src->h) / dst->h;
        for (ULONG x = 0; x < dst->w; x++) {
            ULONG sx = (x * src->w) / dst->w;
            dst->pixels[y * dst->stride + x] = src->pixels[sy * src->stride + sx];
        }
    }
}
void c_CHK_Blit(chk_bm_t *src, chk_bm_t *dst, LONG dx, LONG dy, LONG transp_pen) {
    if (!src || !dst || !src->pixels || !dst->pixels) return;
    for (ULONG y = 0; y < src->h; y++) {
        LONG yy = dy + (LONG)y;
        if (yy < 0 || (ULONG)yy >= dst->h) continue;
        for (ULONG x = 0; x < src->w; x++) {
            LONG xx = dx + (LONG)x;
            if (xx < 0 || (ULONG)xx >= dst->w) continue;
            UBYTE p = src->pixels[y * src->stride + x];
            if (transp_pen >= 0 && (LONG)p == transp_pen) continue;
            dst->pixels[(ULONG)yy * dst->stride + (ULONG)xx] = p;
        }
    }
}
void c_CHK_ChunkyToPlanar(chk_bm_t *bm, UBYTE *const *planes, ULONG bpr, ULONG depth) {
    if (!bm || !bm->pixels || !planes) return;
    if (depth > 8) depth = 8;
    for (ULONG y = 0; y < bm->h; y++) {
        ULONG ro = y * bpr;
        for (ULONG x = 0; x < bm->w; x++) {
            UBYTE p = bm->pixels[y * bm->stride + x];
            ULONG bi = x >> 3;
            UBYTE m = (UBYTE)(0x80U >> (x & 7U));
            for (ULONG d = 0; d < depth; d++) {
                if (!planes[d]) continue;
                if ((p >> d) & 1U) planes[d][ro + bi] |= m;
                else planes[d][ro + bi] &= (UBYTE)~m;
            }
        }
    }
}
void c_CHK_PlanarToChunky(const UBYTE *const *planes, ULONG bpr, ULONG depth, chk_bm_t *bm) {
    if (!bm || !bm->pixels || !planes) return;
    if (depth > 8) depth = 8;
    for (ULONG y = 0; y < bm->h; y++) {
        ULONG ro = y * bpr;
        for (ULONG x = 0; x < bm->w; x++) {
            ULONG bi = x >> 3;
            UBYTE m = (UBYTE)(0x80U >> (x & 7U));
            UBYTE p = 0;
            for (ULONG d = 0; d < depth; d++) {
                if (planes[d] && (planes[d][ro + bi] & m)) p |= (UBYTE)(1U << d);
            }
            bm->pixels[y * bm->stride + x] = p;
        }
    }
}

AMINET_LIB_BASE_STUBS(chk, chk_init)
LVO_FN2(_chk_alloc,  c_CHK_AllocBitMap,    "%d0", "%d1")
LVO_FN1(_chk_free,   c_CHK_FreeBitMap,     "%a0")
LVO_FN2(_chk_clr,    c_CHK_Clear,          "%a0", "%d0")
LVO_FN4(_chk_plot,   c_CHK_Plot,           "%a0", "%d0", "%d1", "%d2")
LVO_FN3(_chk_read,   c_CHK_ReadPixel,      "%a0", "%d0", "%d1")
LVO_FN6(_chk_line,   c_CHK_DrawLine,       "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN6(_chk_rect,   c_CHK_DrawRect,       "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN6(_chk_frect,  c_CHK_FillRect,       "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN6(_chk_ell,    c_CHK_DrawEllipse,    "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN3(_chk_scroll, c_CHK_Scroll,         "%a0", "%d0", "%d1")
LVO_FN2(_chk_scale,  c_CHK_Scale,          "%a0", "%a1")
LVO_FN5(_chk_blit,   c_CHK_Blit,           "%a0", "%a1", "%d0", "%d1", "%d2")
LVO_FN4(_chk_c2p,    c_CHK_ChunkyToPlanar, "%a0", "%a1", "%d0", "%d1")
LVO_FN4(_chk_p2c,    c_CHK_PlanarToChunky, "%a0", "%d0", "%d1", "%a1")

static const ULONG g_chk_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_chk_open_entry, (ULONG)_chk_close_entry, (ULONG)_chk_expunge_entry, (ULONG)_chk_extfunc_entry,
    (ULONG)_chk_alloc,  /* -30 */ (ULONG)_chk_free,   /* -36 */
    (ULONG)_chk_clr,    /* -42 */ (ULONG)_chk_plot,   /* -48 */
    (ULONG)_chk_read,   /* -54 */ (ULONG)_chk_line,   /* -60 */
    (ULONG)_chk_rect,   /* -66 */ (ULONG)_chk_frect,  /* -72 */
    (ULONG)_chk_ell,    /* -78 */ (ULONG)_chk_scroll, /* -84 */
    (ULONG)_chk_scale,  /* -90 */ (ULONG)_chk_blit,   /* -96 */
    (ULONG)_chk_c2p,    /* -102 */ (ULONG)_chk_p2c,   /* -108 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(chk, "chunky.library", "chunky 4.1 (Clean-Room)", 4)
