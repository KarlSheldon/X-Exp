/* Clean-room AmigaOS 3.1/3.2 GELs / BOBs / AnimOb Engine & Paravirt GPU Helpers.
 * Links into KS_SRCS (.text) on m68k and directly into host unit tests.
 * Pure C11: zero GNU attributes, zero VLAs, zero 64-bit div/mod.
 *
 * Dual-mode compatibility:
 *  - When InitGels(head, tail, gelsInfo) is called with a non-NULL GelsInfo,
 *    operates directly on NDK 3.2 struct GelsInfo / VSprite / Bob / DBufPacket /
 *    AnimComp / AnimOb lists.
 *  - When InitGels(NULL, NULL, NULL) is called (legacy compact mode), uses
 *    internal slots reading classic byte offsets (Y@22, X@24, H@26, W@28,
 *    Depth@30, Me@32, Hit@34, ImageData@36, BobVSprite@18).
 */
#include "wb_port.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/view.h"
#include "graphics/clip.h"
#include "graphics/gels.h"

extern LONG WritePixel(struct RastPort *rp, LONG x, LONG y);
extern void SetAPen(struct RastPort *rp, ULONG pen);
extern void RectFill(struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1);
extern void BltBitMapRastPort(const struct BitMap *srcBM, LONG xSrc, LONG ySrc,
                              struct RastPort *destRP, LONG xDest, LONG yDest,
                              LONG xSize, LONG ySize, ULONG minterm);
extern ULONG gfx_pen_to_argb(const struct RastPort *rp, ULONG pen);

#ifdef PFS3_FREESTANDING
extern void  pv_w32(ULONG addr, ULONG val);
extern ULONG pv_r32(ULONG addr);
extern ULONG k68_pv_buf_to_pa(const void *ptr);
#ifndef KPV_FB_BASE
#define KPV_FB_BASE 0xFF002000UL
#endif
#endif

/* ==================== Paravirt GPU / 2D Accel Helpers ==================== */

BOOL gfx_pv_fill_rect(ULONG *dst_buf, ULONG dst_stride, LONG dx, LONG dy,
                      LONG w, LONG h, ULONG color_argb) {
#ifdef PFS3_FREESTANDING
    if (w <= 0 || h <= 0) return FALSE;
    if (dst_buf && dst_stride == 0) return FALSE;
    ULONG dst_pa = 0;
    if (dst_buf) {
        if (dx < 0 || dy < 0) return FALSE;
        dst_pa = k68_pv_buf_to_pa(dst_buf + (ULONG)dy * dst_stride + (ULONG)dx);
        if (dst_pa >= 0x80000000U) return FALSE;
    }
    pv_w32(KPV_FB_BASE + 0x10U, (ULONG)(dx > 0 ? dx : 0));
    pv_w32(KPV_FB_BASE + 0x14U, (ULONG)(dy > 0 ? dy : 0));
    pv_w32(KPV_FB_BASE + 0x18U, (ULONG)w);
    pv_w32(KPV_FB_BASE + 0x1CU, (ULONG)h);
    pv_w32(KPV_FB_BASE + 0x20U, color_argb);
    pv_w32(KPV_FB_BASE + 0x60U, dst_pa);
    pv_w32(KPV_FB_BASE + 0x64U, dst_stride);
    pv_w32(KPV_FB_BASE + 0x0CU, 8U);
    return TRUE;
#else
    (void)dst_buf; (void)dst_stride; (void)dx; (void)dy;
    (void)w; (void)h; (void)color_argb;
    return FALSE;
#endif
}

BOOL gfx_pv_blit_argb(const ULONG *src_buf, ULONG src_stride, LONG sx, LONG sy,
                      ULONG *dst_buf, ULONG dst_stride, LONG dx, LONG dy,
                      LONG w, LONG h, ULONG op_param, ULONG key_argb) {
#ifdef PFS3_FREESTANDING
    if (!src_buf || src_stride == 0 || w <= 0 || h <= 0) return FALSE;
    if (sx < 0 || sy < 0) return FALSE;
    ULONG src_pa = k68_pv_buf_to_pa(src_buf + (ULONG)sy * src_stride + (ULONG)sx);
    if (src_pa >= 0x80000000U) return FALSE;
    ULONG dst_pa = 0;
    if (dst_buf) {
        if (dst_stride == 0 || dx < 0 || dy < 0) return FALSE;
        dst_pa = k68_pv_buf_to_pa(dst_buf + (ULONG)dy * dst_stride + (ULONG)dx);
        if (dst_pa >= 0x80000000U) return FALSE;
    }
    pv_w32(KPV_FB_BASE + 0x10U, (ULONG)(dx > 0 ? dx : 0));
    pv_w32(KPV_FB_BASE + 0x14U, (ULONG)(dy > 0 ? dy : 0));
    pv_w32(KPV_FB_BASE + 0x18U, (ULONG)w);
    pv_w32(KPV_FB_BASE + 0x1CU, (ULONG)h);
    pv_w32(KPV_FB_BASE + 0x24U, key_argb);
    pv_w32(KPV_FB_BASE + 0x58U, src_pa);
    pv_w32(KPV_FB_BASE + 0x5CU, src_stride);
    pv_w32(KPV_FB_BASE + 0x60U, dst_pa);
    pv_w32(KPV_FB_BASE + 0x64U, dst_stride);
    pv_w32(KPV_FB_BASE + 0x68U, op_param);
    pv_w32(KPV_FB_BASE + 0x0CU, 9U);
    return TRUE;
#else
    (void)src_buf; (void)src_stride; (void)sx; (void)sy;
    (void)dst_buf; (void)dst_stride; (void)dx; (void)dy;
    (void)w; (void)h; (void)op_param; (void)key_argb;
    return FALSE;
#endif
}

BOOL gfx_pv_blit_masked(const ULONG *src_buf, ULONG src_stride, LONG sx, LONG sy,
                        const UBYTE *mask_buf, ULONG mask_bpr, LONG mx, LONG my,
                        ULONG *dst_buf, ULONG dst_stride, LONG dx, LONG dy,
                        LONG w, LONG h, ULONG minterm) {
#ifdef PFS3_FREESTANDING
    if (!src_buf || !mask_buf || !dst_buf || w <= 0 || h <= 0) return FALSE;
    if (src_stride == 0 || dst_stride == 0 || mask_bpr == 0) return FALSE;
    if (sx < 0 || sy < 0 || dx < 0 || dy < 0 || mx < 0 || my < 0 || (mx & 7) != 0) return FALSE;
    ULONG src_pa  = k68_pv_buf_to_pa(src_buf + (ULONG)sy * src_stride + (ULONG)sx);
    ULONG dst_pa  = k68_pv_buf_to_pa(dst_buf + (ULONG)dy * dst_stride + (ULONG)dx);
    ULONG mask_pa = k68_pv_buf_to_pa(mask_buf + (ULONG)my * mask_bpr + (ULONG)(mx >> 3));
    if (src_pa >= 0x80000000U || dst_pa >= 0x80000000U || mask_pa >= 0x80000000U) return FALSE;
    pv_w32(KPV_FB_BASE + 0x18U, (ULONG)w);
    pv_w32(KPV_FB_BASE + 0x1CU, (ULONG)h);
    pv_w32(KPV_FB_BASE + 0x58U, src_pa);
    pv_w32(KPV_FB_BASE + 0x5CU, src_stride);
    pv_w32(KPV_FB_BASE + 0x60U, dst_pa);
    pv_w32(KPV_FB_BASE + 0x64U, dst_stride);
    pv_w32(KPV_FB_BASE + 0x68U, minterm);
    pv_w32(KPV_FB_BASE + 0x6CU, mask_pa);
    pv_w32(KPV_FB_BASE + 0x70U, mask_bpr);
    pv_w32(KPV_FB_BASE + 0x0CU, 10U);
    return TRUE;
#else
    (void)src_buf; (void)src_stride; (void)sx; (void)sy;
    (void)mask_buf; (void)mask_bpr; (void)mx; (void)my;
    (void)dst_buf; (void)dst_stride; (void)dx; (void)dy;
    (void)w; (void)h; (void)minterm;
    return FALSE;
#endif
}

BOOL gfx_query_gpu_info(struct GfxGPUInfo *out) {
    if (!out) return FALSE;
    wb_memset(out, 0, sizeof(*out));
#ifdef PFS3_FREESTANDING
    ULONG vp = pv_r32(KPV_FB_BASE + 0x78U);
    out->vendor_id = (UWORD)(vp >> 16);
    out->device_id = (UWORD)(vp & 0xFFFFU);
    out->caps      = pv_r32(KPV_FB_BASE + 0x74U);
    out->vram_mb   = pv_r32(KPV_FB_BASE + 0x7CU);
    pv_w32(KPV_FB_BASE + 0x28U, k68_pv_buf_to_pa(out->name));
    pv_w32(KPV_FB_BASE + 0x0CU, 11U);
    out->name[63] = '\0';
    return TRUE;
#else
    out->vendor_id = 0x1234U;
    out->device_id = 0x1111U;
    out->caps      = GFX_GPU_CAP_FAST_BE_BLIT;
    out->vram_mb   = 16U;
    wb_strncpy(out->name, "Host Software RTG", sizeof(out->name));
    return TRUE;
#endif
}

void gfx_wait_vblank(void) {
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_FB_BASE + 0x0CU, 12U);
#endif
}

/* ==================== Fast Masked Blit (BltMaskBitMapRastPort) ==================== */

static void blit_mask_rect(const struct BitMap *srcBM, LONG xSrc, LONG ySrc,
                           struct RastPort *destRP, LONG xDest, LONG yDest,
                           LONG xSize, LONG ySize, ULONG minterm,
                           const UBYTE *mask, LONG mask_bpr,
                           LONG cx0, LONG cy0, LONG cx1, LONG cy1) {
    LONG ox = xDest + destRP->OriginX;
    LONG oy = yDest + destRP->OriginY;
    LONG dx0 = ox, dy0 = oy, dx1 = ox + xSize, dy1 = oy + ySize;
    if (dx0 < cx0) dx0 = cx0;
    if (dy0 < cy0) dy0 = cy0;
    if (dx1 > cx1) dx1 = cx1;
    if (dy1 > cy1) dy1 = cy1;
    if (dx1 <= dx0 || dy1 <= dy0) return;

    LONG sx_base = xSrc + (dx0 - ox);
    LONG sy_base = ySrc + (dy0 - oy);
    LONG rw = dx1 - dx0;
    LONG rh = dy1 - dy0;

    BOOL src_rtg = ((srcBM->Flags & BMF_RTG_ARGB32) && srcBM->bm_ARGB) ? TRUE : FALSE;
    struct BitMap *dstBM = destRP->BitMap;
    BOOL dst_rtg = ((dstBM->Flags & BMF_RTG_ARGB32) && dstBM->bm_ARGB) ? TRUE : FALSE;
    LONG src_w = src_rtg ? (LONG)srcBM->bm_Width : (LONG)srcBM->BytesPerRow * 8;
    LONG src_h = src_rtg ? (LONG)srcBM->bm_Height : (LONG)srcBM->Rows;

    if (sx_base < 0) { dx0 -= sx_base; rw += sx_base; sx_base = 0; }
    if (sy_base < 0) { dy0 -= sy_base; rh += sy_base; sy_base = 0; }
    if (sx_base + rw > src_w) rw = src_w - sx_base;
    if (sy_base + rh > src_h) rh = src_h - sy_base;
    if (rw <= 0 || rh <= 0) return;

    /* Fast path: offload large RTG->RTG masked blits to paravirt accelerator */
    if (src_rtg && dst_rtg && (rw * rh >= 256) && ((sx_base & 7) == 0) &&
        ((minterm & 0xF0U) == 0xC0U || (minterm & 0xF0U) == 0xE0U)) {
        if (gfx_pv_blit_masked(srcBM->bm_ARGB, srcBM->bm_Stride, sx_base, sy_base,
                               mask, (ULONG)mask_bpr, sx_base, sy_base,
                               dstBM->bm_ARGB, dstBM->bm_Stride, dx0, dy0,
                               rw, rh, minterm)) {
            return;
        }
    }

    if (src_rtg && dst_rtg) {
        for (LONG y = 0; y < rh; y++) {
            const UBYTE *mrow = mask + (ULONG)(sy_base + y) * (ULONG)mask_bpr;
            const ULONG *srow = srcBM->bm_ARGB + (ULONG)(sy_base + y) * srcBM->bm_Stride + (ULONG)sx_base;
            ULONG       *drow = dstBM->bm_ARGB + (ULONG)(dy0 + y) * dstBM->bm_Stride + (ULONG)dx0;
            for (LONG x = 0; x < rw; ) {
                LONG sx = sx_base + x;
                UBYTE mb = mrow[sx >> 3];
                if (mb == 0U && (sx & 7) == 0) { x += 8; continue; }
                if (mb == 0xFFU && (sx & 7) == 0 && (x + 8) <= rw) {
                    wb_memcpy(drow + x, srow + x, 32U);
                    x += 8;
                    continue;
                }
                if (mb & (UBYTE)(0x80U >> (sx & 7))) drow[x] = srow[x];
                x++;
            }
        }
        return;
    }

    ULONG depth = (srcBM->Depth > 8) ? 8U : (ULONG)srcBM->Depth;
    UBYTE old_fg = destRP->FgPen;
    BOOL old_use_argb = destRP->UseFgARGB;
    ULONG old_fg_argb = destRP->FgARGB;
    UBYTE old_dm = destRP->DrawMode;
    destRP->DrawMode = JAM1;
    for (LONG y = 0; y < rh; y++) {
        LONG sy = sy_base + y;
        const UBYTE *mrow = mask + (ULONG)sy * (ULONG)mask_bpr;
        for (LONG x = 0; x < rw; x++) {
            LONG sx = sx_base + x;
            if ((mrow[sx >> 3] & (0x80U >> (sx & 7))) == 0) continue;
            if (src_rtg) {
                gfx_set_fg_argb(destRP, srcBM->bm_ARGB[(ULONG)sy * srcBM->bm_Stride + (ULONG)sx]);
            } else {
                ULONG pen = 0;
                ULONG boff = (ULONG)sy * (ULONG)srcBM->BytesPerRow + (ULONG)(sx >> 3);
                UBYTE bmsk = (UBYTE)(0x80U >> (sx & 7));
                for (ULONG p = 0; p < depth; p++) {
                    const UBYTE *pl = srcBM->Planes[p];
                    if (pl == (const UBYTE *)(uintptr_t)0xFFFFFFFFUL) pen |= (1UL << p);
                    else if (pl && (pl[boff] & bmsk)) pen |= (1UL << p);
                }
                SetAPen(destRP, pen);
            }
            WritePixel(destRP, (dx0 - destRP->OriginX) + x, (dy0 - destRP->OriginY) + y);
        }
    }
    destRP->FgPen = old_fg;
    destRP->UseFgARGB = old_use_argb;
    destRP->FgARGB = old_fg_argb;
    destRP->DrawMode = old_dm;
}

void BltMaskBitMapRastPort(const struct BitMap *srcBM, LONG xSrc, LONG ySrc,
                          struct RastPort *destRP, LONG xDest, LONG yDest,
                          LONG xSize, LONG ySize, ULONG minterm, CONST_APTR bltMask) {
    gfx_flush_hw_blitter();
    if (!srcBM || !destRP || !destRP->BitMap || xSize <= 0 || ySize <= 0) return;
    if (!bltMask) {
        BltBitMapRastPort(srcBM, xSrc, ySrc, destRP, xDest, yDest, xSize, ySize, minterm);
        return;
    }
    BOOL is_rtg = ((srcBM->Flags & BMF_RTG_ARGB32) && srcBM->bm_ARGB) ? TRUE : FALSE;
    LONG src_w = is_rtg ? (LONG)srcBM->bm_Width : (LONG)srcBM->BytesPerRow * 8;
    LONG bpr = (LONG)(srcBM->BytesPerRow ? srcBM->BytesPerRow : (((src_w + 15) / 16) * 2));
    struct BitMap *dstBM = destRP->BitMap;
    LONG bw = (dstBM->Flags & BMF_RTG_ARGB32) ? (LONG)dstBM->bm_Width : (LONG)dstBM->BytesPerRow * 8;
    LONG bh = (dstBM->Flags & BMF_RTG_ARGB32) ? (LONG)dstBM->bm_Height : (LONG)dstBM->Rows;
    const UBYTE *mask = (const UBYTE *)bltMask;

    if (destRP->Layer && destRP->Layer->ClipRect) {
        for (const struct ClipRect *cr = destRP->Layer->ClipRect; cr; cr = cr->Next) {
            if (cr->lobs) continue;
            LONG cx0 = cr->bounds.MinX < 0 ? 0 : cr->bounds.MinX;
            LONG cy0 = cr->bounds.MinY < 0 ? 0 : cr->bounds.MinY;
            LONG cx1 = (cr->bounds.MaxX + 1) > bw ? bw : (cr->bounds.MaxX + 1);
            LONG cy1 = (cr->bounds.MaxY + 1) > bh ? bh : (cr->bounds.MaxY + 1);
            if (cx1 > cx0 && cy1 > cy0) {
                blit_mask_rect(srcBM, xSrc, ySrc, destRP, xDest, yDest, xSize, ySize,
                               minterm, mask, bpr, cx0, cy0, cx1, cy1);
            }
        }
    } else {
        blit_mask_rect(srcBM, xSrc, ySrc, destRP, xDest, yDest, xSize, ySize,
                       minterm, mask, bpr, 0, 0, bw, bh);
    }
    if ((dstBM->Flags & BMF_RTG_ARGB32) && dstBM->bm_ARGB) {
        gfx_invalidate_rect(xDest + destRP->OriginX, yDest + destRP->OriginY, xSize, ySize);
    }
}

/* ==================== GELs / BOBs / AnimOb Engine ==================== */

#define MAX_GELS_OBJS 32

typedef struct gel_legacy_rec {
    BOOL    used;
    BOOL    is_bob;
    APTR    obj;
    WORD    x, y;
    UWORD   w_px, h_px;
    UBYTE   depth;
    UWORD   me_mask, hit_mask;
    const UWORD *img;
    struct RastPort *rp;
} gel_legacy_rec_t;

static BOOL              g_legacy_mode = TRUE;
static struct GelsInfo  *g_gels_info = NULL;
static gel_legacy_rec_t  g_gels[MAX_GELS_OBJS];
static void            (*g_coll_table[16])(struct VSprite *, struct VSprite *);

static void gel_read_legacy_vsprite(APTR vSprite, gel_legacy_rec_t *g) {
    const UBYTE *b = (const UBYTE *)vSprite;
    g->y        = (WORD)(((UWORD)b[22] << 8) | b[23]);
    g->x        = (WORD)(((UWORD)b[24] << 8) | b[25]);
    UWORD hw    = (UWORD)(((UWORD)b[26] << 8) | b[27]);
    UWORD ww    = (UWORD)(((UWORD)b[28] << 8) | b[29]);
    UWORD dp    = (UWORD)(((UWORD)b[30] << 8) | b[31]);
    g->me_mask  = (UWORD)(((UWORD)b[32] << 8) | b[33]);
    g->hit_mask = (UWORD)(((UWORD)b[34] << 8) | b[35]);
    g->h_px     = hw ? hw : 16U;
    g->w_px     = ww ? (UWORD)(ww * 16U) : 16U;
    g->depth    = (UBYTE)(dp ? (dp > 8U ? 8U : dp) : 2U);
#ifdef __m68k__
    ULONG ptr = ((ULONG)b[36] << 24) | ((ULONG)b[37] << 16) | ((ULONG)b[38] << 8) | b[39];
    g->img = (const UWORD *)(uintptr_t)ptr;
#else
    g->img = NULL;
    wb_memcpy(&g->img, b + 36, sizeof(g->img));
#endif
}

static struct GelsInfo *gels_for_rp(struct RastPort *rp) {
    if (rp && rp->GelsInfo) return (struct GelsInfo *)rp->GelsInfo;
    return g_gels_info;
}

static ULONG vs_pixel_w(const struct VSprite *vs) {
    return (vs->Width > 0) ? (ULONG)vs->Width * 16U : 16U;
}

static ULONG vs_pixel_h(const struct VSprite *vs) {
    return (vs->Height > 0) ? (ULONG)vs->Height : 16U;
}

static void gel_expand_dirty(BOOL *has_d, LONG *dx0, LONG *dy0, LONG *dx1, LONG *dy1,
                             LONG x, LONG y, LONG w, LONG h) {
    if (w <= 0 || h <= 0) return;
    if (!*has_d) {
        *has_d = TRUE;
        *dx0 = x; *dy0 = y; *dx1 = x + w; *dy1 = y + h;
    } else {
        if (x < *dx0) *dx0 = x;
        if (y < *dy0) *dy0 = y;
        if (x + w > *dx1) *dx1 = x + w;
        if (y + h > *dy1) *dy1 = y + h;
    }
}

void InitGels(APTR head, APTR tail, APTR gelsInfo) {
    for (int i = 0; i < MAX_GELS_OBJS; i++) g_gels[i].used = FALSE;
    for (int i = 0; i < 16; i++) g_coll_table[i] = NULL;

    if (!gelsInfo) {
        g_legacy_mode = TRUE;
        g_gels_info = NULL;
        return;
    }
    g_legacy_mode = FALSE;
    struct GelsInfo *gi = (struct GelsInfo *)gelsInfo;
    struct VSprite *h = (struct VSprite *)head;
    struct VSprite *t = (struct VSprite *)tail;
    g_gels_info = gi;
    gi->gelHead = h;
    gi->gelTail = t;
    if (h) {
        h->PrevVSprite = NULL;
        h->NextVSprite = t;
        h->Y = (WORD)-32768;
        h->X = (WORD)-32768;
    }
    if (t) {
        t->PrevVSprite = h;
        t->NextVSprite = NULL;
        t->Y = (WORD)32767;
        t->X = (WORD)32767;
    }
    if (gi->rightmost == 0 && gi->bottommost == 0) {
        gi->leftmost = 0;
        gi->topmost = 0;
        gi->rightmost = 1024;
        gi->bottommost = 768;
    }
}

void InitMasks(APTR vSprite) {
    if (!vSprite || g_legacy_mode) return;
    struct VSprite *vs = (struct VSprite *)vSprite;
    if (!vs->ImageData || vs->Width <= 0 || vs->Height <= 0) return;

    ULONG ww = (ULONG)vs->Width;
    ULONG hh = (ULONG)vs->Height;
    ULONG plane_words = ww * hh;
    ULONG depth = (vs->Depth > 0) ? (ULONG)vs->Depth : 1U;
    if (depth > 8U && !(vs->Flags & VSF_RTG_ARGB32)) depth = 8U;

    if (!vs->CollMask) {
        vs->CollMask = (WORD *)wb_zalloc(plane_words * 2U);
    }
    if (!vs->BorderLine) {
        vs->BorderLine = (WORD *)wb_zalloc(ww * 2U);
    }
    if (!vs->CollMask || !vs->BorderLine) return;

    wb_memset(vs->CollMask, 0, plane_words * 2U);
    wb_memset(vs->BorderLine, 0, ww * 2U);

    if (vs->Flags & VSF_RTG_ARGB32) {
        const ULONG *px = (const ULONG *)vs->ImageData;
        ULONG wp = ww * 16U;
        for (ULONG r = 0; r < hh; r++) {
            for (ULONG c = 0; c < wp; c++) {
                ULONG p = px[r * wp + c];
                BOOL solid = (vs->Flags & VSF_ALPHA_BLEND)
                             ? ((p & 0xFF000000U) != 0U)
                             : ((p & 0xFF000000U) != 0U || (p & 0x00FFFFFFU) != 0U);
                if (solid) {
                    vs->CollMask[r * ww + (c >> 4)] |= (WORD)(0x8000U >> (c & 15U));
                }
            }
        }
    } else {
        const UWORD *src = (const UWORD *)vs->ImageData;
        for (ULONG pl = 0; pl < depth; pl++) {
            const UWORD *pbase = src + pl * plane_words;
            for (ULONG i = 0; i < plane_words; i++) {
                vs->CollMask[i] |= (WORD)pbase[i];
            }
        }
    }
    for (ULONG r = 0; r < hh; r++) {
        for (ULONG w = 0; w < ww; w++) {
            vs->BorderLine[w] |= vs->CollMask[r * ww + w];
        }
    }
    if (vs->VSBob) {
        vs->VSBob->ImageShadow = vs->CollMask;
    }
}

void AddVSprite(APTR vSprite, struct RastPort *rp) {
    if (!vSprite) return;
    if (g_legacy_mode) {
        for (int i = 0; i < MAX_GELS_OBJS; i++) {
            if (!g_gels[i].used || g_gels[i].obj == vSprite) {
                g_gels[i].used = TRUE;
                g_gels[i].is_bob = FALSE;
                g_gels[i].obj = vSprite;
                g_gels[i].rp = rp;
                gel_read_legacy_vsprite(vSprite, &g_gels[i]);
                return;
            }
        }
        return;
    }
    struct GelsInfo *gi = gels_for_rp(rp);
    if (!gi || !gi->gelHead || !gi->gelTail) return;
    struct VSprite *vs = (struct VSprite *)vSprite;
    /* Avoid double insertion */
    for (struct VSprite *cur = gi->gelHead->NextVSprite; cur && cur != gi->gelTail; cur = cur->NextVSprite) {
        if (cur == vs) return;
    }
    struct VSprite *tail = gi->gelTail;
    struct VSprite *prev = tail->PrevVSprite ? tail->PrevVSprite : gi->gelHead;
    vs->PrevVSprite = prev;
    vs->NextVSprite = tail;
    prev->NextVSprite = vs;
    tail->PrevVSprite = vs;
    vs->Flags |= (WORD)VSPRITE;
}

void RemVSprite(APTR vSprite) {
    if (!vSprite) return;
    if (g_legacy_mode) {
        for (int i = 0; i < MAX_GELS_OBJS; i++) {
            if (g_gels[i].used && g_gels[i].obj == vSprite) {
                g_gels[i].used = FALSE;
                return;
            }
        }
        return;
    }
    struct VSprite *vs = (struct VSprite *)vSprite;
    if (vs->PrevVSprite) vs->PrevVSprite->NextVSprite = vs->NextVSprite;
    if (vs->NextVSprite) vs->NextVSprite->PrevVSprite = vs->PrevVSprite;
    vs->PrevVSprite = NULL;
    vs->NextVSprite = NULL;
}

void AddBob(APTR bob, struct RastPort *rp) {
    if (!bob) return;
    if (g_legacy_mode) {
        const UBYTE *b = (const UBYTE *)bob;
        APTR vs = NULL;
#ifdef __m68k__
        ULONG ptr = ((ULONG)b[18] << 24) | ((ULONG)b[19] << 16) | ((ULONG)b[20] << 8) | b[21];
        vs = (APTR)(uintptr_t)ptr;
#else
        wb_memcpy(&vs, b + 18, sizeof(vs));
#endif
        if (!vs) vs = bob;
        for (int i = 0; i < MAX_GELS_OBJS; i++) {
            if (!g_gels[i].used || g_gels[i].obj == bob) {
                g_gels[i].used = TRUE;
                g_gels[i].is_bob = TRUE;
                g_gels[i].obj = bob;
                g_gels[i].rp = rp;
                gel_read_legacy_vsprite(vs, &g_gels[i]);
                return;
            }
        }
        return;
    }
    struct Bob *b = (struct Bob *)bob;
    if (!b->BobVSprite) return;
    b->Flags &= (WORD)~(BOBNIX | BOBSAWAY);
    b->Flags |= (WORD)BWAITING;
    b->BobVSprite->VSBob = b;
    AddVSprite(b->BobVSprite, rp);
}

static void bob_restore_bg(struct Bob *b, struct RastPort *rp,
                           BOOL *has_d, LONG *dx0, LONG *dy0, LONG *dx1, LONG *dy1) {
    if (!b || !b->BobVSprite || !rp || !rp->BitMap) return;
    struct VSprite *vs = b->BobVSprite;
    if (!(vs->Flags & BACKSAVED)) return;
    WORD *sbuf = (b->DBuffer && b->DBuffer->BufBuffer) ? b->DBuffer->BufBuffer : b->SaveBuffer;
    WORD ox = (b->DBuffer) ? b->DBuffer->BufX : vs->OldX;
    WORD oy = (b->DBuffer) ? b->DBuffer->BufY : vs->OldY;
    if (!sbuf) { vs->Flags &= (WORD)~BACKSAVED; return; }

    struct BitMap *bm = rp->BitMap;
    LONG wp = (LONG)vs_pixel_w(vs);
    LONG hp = (LONG)vs_pixel_h(vs);
    BOOL is_rtg = ((bm->Flags & BMF_RTG_ARGB32) && bm->bm_ARGB) ? TRUE : FALSE;

    if (is_rtg) {
        const ULONG *src = (const ULONG *)sbuf;
        LONG bw = (LONG)bm->bm_Width, bh = (LONG)bm->bm_Height;
        for (LONG r = 0; r < hp; r++) {
            LONG dy = (LONG)oy + rp->OriginY + r;
            if (dy < 0 || dy >= bh) continue;
            LONG c0 = 0, c1 = wp;
            LONG dx = (LONG)ox + rp->OriginX;
            if (dx < 0) c0 = -dx;
            if (dx + c1 > bw) c1 = bw - dx;
            if (c1 > c0) {
                wb_memcpy(bm->bm_ARGB + (ULONG)dy * bm->bm_Stride + (ULONG)(dx + c0),
                          src + (ULONG)r * (ULONG)wp + (ULONG)c0,
                          (ULONG)(c1 - c0) * 4U);
            }
        }
    } else {
        ULONG ww = (ULONG)vs->Width;
        ULONG depth = (bm->Depth > 8) ? 8U : (ULONG)bm->Depth;
        const UBYTE *src = (const UBYTE *)sbuf;
        ULONG sbpr = ww * 2U;
        for (ULONG pl = 0; pl < depth; pl++) {
            UBYTE *dpl = bm->Planes[pl];
            if (!dpl || dpl == (UBYTE *)(uintptr_t)0xFFFFFFFFUL) continue;
            for (LONG r = 0; r < hp; r++) {
                LONG dy = (LONG)oy + r;
                if (dy < 0 || dy >= (LONG)bm->Rows) continue;
                for (ULONG c = 0; c < (ULONG)wp; c++) {
                    LONG dx = (LONG)ox + (LONG)c;
                    if (dx < 0 || dx >= (LONG)bm->BytesPerRow * 8) continue;
                    UBYTE bit = (UBYTE)(0x80U >> (c & 7U));
                    UBYTE db  = (UBYTE)(0x80U >> ((ULONG)dx & 7U));
                    ULONG soff = (pl * (ULONG)hp + (ULONG)r) * sbpr + (c >> 3);
                    ULONG doff = (ULONG)dy * (ULONG)bm->BytesPerRow + ((ULONG)dx >> 3);
                    if (src[soff] & bit) dpl[doff] |= db;
                    else dpl[doff] &= (UBYTE)~db;
                }
            }
        }
    }
    vs->Flags &= (WORD)~BACKSAVED;
    gel_expand_dirty(has_d, dx0, dy0, dx1, dy1,
                     (LONG)ox + rp->OriginX, (LONG)oy + rp->OriginY, wp, hp);
}

static void bob_save_bg(struct Bob *b, struct RastPort *rp) {
    if (!b || !b->BobVSprite || !rp || !rp->BitMap) return;
    struct VSprite *vs = b->BobVSprite;
    if (!(vs->Flags & SAVEBACK)) return;
    WORD *sbuf = (b->DBuffer && b->DBuffer->BufBuffer) ? b->DBuffer->BufBuffer : b->SaveBuffer;
    if (!sbuf) return;

    struct BitMap *bm = rp->BitMap;
    LONG wp = (LONG)vs_pixel_w(vs);
    LONG hp = (LONG)vs_pixel_h(vs);
    BOOL is_rtg = ((bm->Flags & BMF_RTG_ARGB32) && bm->bm_ARGB) ? TRUE : FALSE;

    if (is_rtg) {
        ULONG *dst = (ULONG *)sbuf;
        LONG bw = (LONG)bm->bm_Width, bh = (LONG)bm->bm_Height;
        for (LONG r = 0; r < hp; r++) {
            LONG sy = (LONG)vs->Y + rp->OriginY + r;
            if (sy < 0 || sy >= bh) { wb_memset(dst + (ULONG)r * (ULONG)wp, 0, (ULONG)wp * 4U); continue; }
            LONG c0 = 0, c1 = wp;
            LONG sx = (LONG)vs->X + rp->OriginX;
            if (sx < 0) c0 = -sx;
            if (sx + c1 > bw) c1 = bw - sx;
            if (c1 > c0) {
                wb_memcpy(dst + (ULONG)r * (ULONG)wp + (ULONG)c0,
                          bm->bm_ARGB + (ULONG)sy * bm->bm_Stride + (ULONG)(sx + c0),
                          (ULONG)(c1 - c0) * 4U);
            }
        }
    } else {
        ULONG ww = (ULONG)vs->Width;
        ULONG depth = (bm->Depth > 8) ? 8U : (ULONG)bm->Depth;
        UBYTE *dst = (UBYTE *)sbuf;
        ULONG dbpr = ww * 2U;
        for (ULONG pl = 0; pl < depth; pl++) {
            const UBYTE *spl = bm->Planes[pl];
            for (LONG r = 0; r < hp; r++) {
                LONG sy = (LONG)vs->Y + r;
                for (ULONG c = 0; c < (ULONG)wp; c++) {
                    LONG sx = (LONG)vs->X + (LONG)c;
                    UBYTE bit = (UBYTE)(0x80U >> (c & 7U));
                    ULONG doff = (pl * (ULONG)hp + (ULONG)r) * dbpr + (c >> 3);
                    if (spl && spl != (const UBYTE *)(uintptr_t)0xFFFFFFFFUL &&
                        sy >= 0 && sy < (LONG)bm->Rows &&
                        sx >= 0 && sx < (LONG)bm->BytesPerRow * 8 &&
                        (spl[(ULONG)sy * (ULONG)bm->BytesPerRow + ((ULONG)sx >> 3)] & (0x80U >> ((ULONG)sx & 7U)))) {
                        dst[doff] |= bit;
                    } else {
                        dst[doff] &= (UBYTE)~bit;
                    }
                }
            }
        }
    }
    vs->OldX = vs->X;
    vs->OldY = vs->Y;
    if (b->DBuffer) {
        b->DBuffer->BufX = vs->X;
        b->DBuffer->BufY = vs->Y;
    }
    vs->Flags |= (WORD)BACKSAVED;
}

void RemIBob(APTR bob, struct RastPort *rp, struct ViewPort *vp) {
    (void)vp;
    if (!bob) return;
    if (g_legacy_mode) {
        RemVSprite(bob);
        return;
    }
    struct Bob *b = (struct Bob *)bob;
    BOOL has_d = FALSE;
    LONG dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;
    bob_restore_bg(b, rp, &has_d, &dx0, &dy0, &dx1, &dy1);
    b->Flags |= (WORD)BOBNIX;
    b->Flags &= (WORD)~(BDRAWN | BWAITING);
    if (b->BobVSprite) {
        b->BobVSprite->Flags &= (WORD)~BACKSAVED;
        RemVSprite(b->BobVSprite);
    }
    if (has_d && rp && rp->BitMap && (rp->BitMap->Flags & BMF_RTG_ARGB32)) {
        gfx_invalidate_rect(dx0, dy0, dx1 - dx0, dy1 - dy0);
    }
}

void SortGList(struct RastPort *rp) {
    if (g_legacy_mode) {
        for (int i = 0; i < MAX_GELS_OBJS - 1; i++) {
            if (!g_gels[i].used) continue;
            for (int j = i + 1; j < MAX_GELS_OBJS; j++) {
                if (!g_gels[j].used) continue;
                if (g_gels[j].y < g_gels[i].y ||
                    (g_gels[j].y == g_gels[i].y && g_gels[j].x < g_gels[i].x)) {
                    gel_legacy_rec_t tmp = g_gels[i];
                    g_gels[i] = g_gels[j];
                    g_gels[j] = tmp;
                }
            }
        }
        return;
    }
    struct GelsInfo *gi = gels_for_rp(rp);
    if (!gi || !gi->gelHead || !gi->gelTail) return;

    struct VSprite *arr[MAX_GELS_OBJS];
    int n = 0;
    for (struct VSprite *v = gi->gelHead->NextVSprite; v && v != gi->gelTail && n < MAX_GELS_OBJS; v = v->NextVSprite) {
        arr[n++] = v;
    }
    if (n <= 1) return;

    /* Primary sort: (Y, X) */
    for (int i = 0; i < n - 1; i++) {
        for (int j = i + 1; j < n; j++) {
            if (arr[j]->Y < arr[i]->Y || (arr[j]->Y == arr[i]->Y && arr[j]->X < arr[i]->X)) {
                struct VSprite *t = arr[i];
                arr[i] = arr[j];
                arr[j] = t;
            }
        }
    }

    /* Secondary topological pass for Bob->Before / Bob->After (bounded cycle guard) */
    for (int pass = 0; pass < n; pass++) {
        BOOL moved = FALSE;
        for (int i = 0; i < n; i++) {
            struct Bob *b = arr[i]->VSBob;
            if (!b) continue;
            if (b->Before && b->Before->BobVSprite) {
                for (int j = 0; j < i; j++) {
                    if (arr[j] == b->Before->BobVSprite) {
                        struct VSprite *t = arr[i];
                        for (int k = i; k > j; k--) arr[k] = arr[k - 1];
                        arr[j] = t;
                        moved = TRUE;
                        break;
                    }
                }
            }
            if (b->After && b->After->BobVSprite) {
                for (int j = i + 1; j < n; j++) {
                    if (arr[j] == b->After->BobVSprite) {
                        struct VSprite *t = arr[i];
                        for (int k = i; k < j; k++) arr[k] = arr[k + 1];
                        arr[j] = t;
                        moved = TRUE;
                        break;
                    }
                }
            }
        }
        if (!moved) break;
    }

    /* Relink doubly-linked list and DrawPath / ClearPath */
    gi->gelHead->NextVSprite = arr[0];
    arr[0]->PrevVSprite = gi->gelHead;
    gi->gelHead->DrawPath = arr[0];
    for (int i = 0; i < n; i++) {
        arr[i]->NextVSprite = (i + 1 < n) ? arr[i + 1] : gi->gelTail;
        arr[i]->DrawPath    = (i + 1 < n) ? arr[i + 1] : NULL;
        arr[i]->ClearPath   = (i > 0) ? arr[i - 1] : NULL;
        if (i + 1 < n) arr[i + 1]->PrevVSprite = arr[i];
    }
    gi->gelTail->PrevVSprite = arr[n - 1];
    gi->gelTail->ClearPath   = arr[n - 1];
}

static void draw_vsprite_pixels(struct VSprite *vs, struct RastPort *rp, struct ViewPort *vp,
                                BOOL *has_d, LONG *dx0, LONG *dy0, LONG *dx1, LONG *dy1) {
    struct BitMap *bm = rp->BitMap;
    LONG wp = (LONG)vs_pixel_w(vs);
    LONG hp = (LONG)vs_pixel_h(vs);
    LONG ox = (LONG)vs->X + rp->OriginX;
    LONG oy = (LONG)vs->Y + rp->OriginY;
    gel_expand_dirty(has_d, dx0, dy0, dx1, dy1, ox, oy, wp, hp);

    if (!vs->ImageData) {
        UBYTE old_fg = rp->FgPen;
        SetAPen(rp, (ULONG)(((ULONG)vs->X + (ULONG)vs->Y) % 6U + 1U));
        RectFill(rp, vs->X, vs->Y, vs->X + wp - 1, vs->Y + hp - 1);
        SetAPen(rp, old_fg);
        return;
    }

    BOOL is_rtg = ((bm->Flags & BMF_RTG_ARGB32) && bm->bm_ARGB) ? TRUE : FALSE;
    const WORD *mask = (vs->VSBob && vs->VSBob->ImageShadow) ? vs->VSBob->ImageShadow : vs->CollMask;
    ULONG ww = (ULONG)vs->Width;

    if (vs->Flags & VSF_RTG_ARGB32) {
        const ULONG *src = (const ULONG *)vs->ImageData;
        if (is_rtg) {
            LONG bw = (LONG)bm->bm_Width, bh = (LONG)bm->bm_Height;
            BOOL strict_alpha = (vs->Flags & VSF_ALPHA_BLEND) != 0;
            /* Fast paravirt blit when unmasked, fully inside bounds, and not strict alpha */
            if (!mask && !strict_alpha && ox >= 0 && oy >= 0 && ox + wp <= bw && oy + hp <= bh &&
                wp * hp >= 256) {
                BOOL all_opaque = TRUE;
                ULONG np = (ULONG)wp * (ULONG)hp;
                for (ULONG i = 0; i < np; i++) {
                    if (((src[i] >> 24) & 0xFFU) != 0xFFU) { all_opaque = FALSE; break; }
                }
                if (all_opaque) {
                    if (gfx_pv_blit_argb(src, (ULONG)wp, 0, 0, bm->bm_ARGB, bm->bm_Stride, ox, oy, wp, hp, 0U, 0U)) {
                        return;
                    }
                    for (LONG r = 0; r < hp; r++) {
                        wb_memcpy(bm->bm_ARGB + (ULONG)(oy + r) * bm->bm_Stride + (ULONG)ox,
                                  src + (ULONG)r * (ULONG)wp, (ULONG)wp * 4U);
                    }
                    return;
                }
            }
            LONG r0 = (oy < 0) ? -oy : 0;
            LONG r1 = (oy + hp > bh) ? (bh - oy) : hp;
            LONG c0 = (ox < 0) ? -ox : 0;
            LONG c1 = (ox + wp > bw) ? (bw - ox) : wp;
            if (r1 <= r0 || c1 <= c0) return;

            if (!mask) {
                for (LONG r = r0; r < r1; r++) {
                    ULONG *drow = bm->bm_ARGB + (ULONG)(oy + r) * bm->bm_Stride + (ULONG)(ox + c0);
                    const ULONG *srow = src + (ULONG)r * (ULONG)wp + (ULONG)c0;
                    LONG span = c1 - c0;
                    for (LONG c = 0; c < span; c++) {
                        ULONG sp = srow[c];
                        ULONG a = sp >> 24;
                        if (a == 255U) {
                            drow[c] = sp;
                        } else if (a > 0U) {
                            ULONG dp = drow[c];
                            ULONG inv = 255U - a;
                            ULONG rr = (((sp >> 16) & 255U) * a + ((dp >> 16) & 255U) * inv + 127U) >> 8;
                            ULONG gg = (((sp >> 8)  & 255U) * a + ((dp >> 8)  & 255U) * inv + 127U) >> 8;
                            ULONG bb = ((sp & 255U)         * a + (dp & 255U)         * inv + 127U) >> 8;
                            drow[c] = 0xFF000000U | (rr << 16) | (gg << 8) | bb;
                        } else if (!strict_alpha && (sp & 0x00FFFFFFU) != 0U) {
                            drow[c] = sp | 0xFF000000U;
                        }
                    }
                }
            } else {
                for (LONG r = r0; r < r1; r++) {
                    ULONG *drow = bm->bm_ARGB + (ULONG)(oy + r) * bm->bm_Stride;
                    const ULONG *srow = src + (ULONG)r * (ULONG)wp;
                    const WORD *mrow = mask + (ULONG)r * ww;
                    for (LONG c = c0; c < c1; c++) {
                        if (!(mrow[(ULONG)c >> 4] & (WORD)(0x8000U >> ((ULONG)c & 15U)))) continue;
                        ULONG sp = srow[c];
                        ULONG a = sp >> 24;
                        if (a == 255U) {
                            drow[ox + c] = sp;
                        } else if (a > 0U) {
                            ULONG dp = drow[ox + c];
                            ULONG inv = 255U - a;
                            ULONG rr = (((sp >> 16) & 255U) * a + ((dp >> 16) & 255U) * inv + 127U) >> 8;
                            ULONG gg = (((sp >> 8)  & 255U) * a + ((dp >> 8)  & 255U) * inv + 127U) >> 8;
                            ULONG bb = ((sp & 255U)         * a + (dp & 255U)         * inv + 127U) >> 8;
                            drow[ox + c] = 0xFF000000U | (rr << 16) | (gg << 8) | bb;
                        } else if (!strict_alpha && (sp & 0x00FFFFFFU) != 0U) {
                            drow[ox + c] = sp | 0xFF000000U;
                        }
                    }
                }
            }
        }
        return;
    }

    /* Planar cookie-cut honoring PlanePick / PlaneOnOff */
    ULONG plane_words = ww * (ULONG)hp;
    ULONG depth = (vs->Depth > 0) ? (ULONG)vs->Depth : 1U;
    if (depth > 8U) depth = 8U;
    UBYTE pick  = vs->PlanePick ? (UBYTE)vs->PlanePick : 0xFFU;
    UBYTE onoff = (UBYTE)vs->PlaneOnOff;
    const UWORD *src = (const UWORD *)vs->ImageData;

    if (is_rtg) {
        /* Fast direct ARGB32 scanline blitter using ViewPort->ColorMap / RastPort->ColorMap LUT */
        const struct ColorMap *cm = (vp && vp->ColorMap) ? vp->ColorMap : rp->ColorMap;
        ULONG lut[256];
        ULONG nlut = onoff ? 256U : ((depth >= 8U) ? 256U : (1UL << depth));
        if (nlut > 256U) nlut = 256U;
        for (ULONG i = 0; i < nlut; i++) {
            if (cm && cm->ColorTable && i < (ULONG)cm->Count) lut[i] = cm->ColorTable[i] | 0xFF000000U;
            else lut[i] = gfx_pen_to_argb(rp, i) | 0xFF000000U;
        }
        LONG bw = (LONG)bm->bm_Width, bh = (LONG)bm->bm_Height;
        for (LONG r = 0; r < hp; r++) {
            LONG dy = oy + r;
            if (dy < 0 || dy >= bh) continue;
            ULONG *drow = bm->bm_ARGB + (ULONG)dy * bm->bm_Stride;
            for (LONG c = 0; c < wp; c++) {
                LONG dx = ox + c;
                if (dx < 0 || dx >= bw) continue;
                ULONG wi = (ULONG)r * ww + ((ULONG)c >> 4);
                UWORD bit = (UWORD)(0x8000U >> ((ULONG)c & 15U));
                if (mask && !(mask[wi] & (WORD)bit)) continue;
                ULONG pen = 0;
                ULONG src_pl = 0;
                for (ULONG pl = 0; pl < 8U; pl++) {
                    if (pick & (1U << pl)) {
                        if (src_pl < depth && (src[src_pl * plane_words + wi] & bit)) pen |= (1UL << pl);
                        src_pl++;
                    } else if (onoff & (1U << pl)) {
                        pen |= (1UL << pl);
                    }
                }
                if (mask || pen != 0U) {
                    drow[dx] = lut[pen & 0xFFU];
                }
            }
        }
        return;
    }

    /* Direct planar destination cookie-cut (avoids per-pixel SetAPen/WritePixel) */
    ULONG ddepth = (bm->Depth > 8U) ? 8U : (ULONG)bm->Depth;
    LONG bpw = (LONG)bm->BytesPerRow * 8;
    for (LONG r = 0; r < hp; r++) {
        LONG dy = oy + r;
        if (dy < 0 || dy >= (LONG)bm->Rows) continue;
        for (LONG c = 0; c < wp; c++) {
            LONG dx = ox + c;
            if (dx < 0 || dx >= bpw) continue;
            ULONG wi = (ULONG)r * ww + ((ULONG)c >> 4);
            UWORD bit = (UWORD)(0x8000U >> ((ULONG)c & 15U));
            if (mask && !(mask[wi] & (WORD)bit)) continue;
            ULONG pen = 0;
            ULONG src_pl = 0;
            for (ULONG pl = 0; pl < 8U; pl++) {
                if (pick & (1U << pl)) {
                    if (src_pl < depth && (src[src_pl * plane_words + wi] & bit)) pen |= (1UL << pl);
                    src_pl++;
                } else if (onoff & (1U << pl)) {
                    pen |= (1UL << pl);
                }
            }
            if (!mask && pen == 0U) continue;
            ULONG doff = (ULONG)dy * (ULONG)bm->BytesPerRow + ((ULONG)dx >> 3);
            UBYTE dmsk = (UBYTE)(0x80U >> ((ULONG)dx & 7U));
            for (ULONG dp = 0; dp < ddepth; dp++) {
                UBYTE *dpl = bm->Planes[dp];
                if (!dpl || dpl == (UBYTE *)(uintptr_t)0xFFFFFFFFUL) continue;
                if (pen & (1UL << dp)) dpl[doff] |= dmsk;
                else dpl[doff] &= (UBYTE)~dmsk;
            }
        }
    }
}

void DrawGList(struct RastPort *rp, struct ViewPort *vp) {
    if (!rp || !rp->BitMap) return;

    if (g_legacy_mode) {
        UBYTE old_fg = rp->FgPen;
        UBYTE old_dm = rp->DrawMode;
        rp->DrawMode = JAM1;
        BOOL has_d = FALSE;
        LONG dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;
        for (int i = 0; i < MAX_GELS_OBJS; i++) {
            gel_legacy_rec_t *g = &g_gels[i];
            if (!g->used) continue;
            gel_expand_dirty(&has_d, &dx0, &dy0, &dx1, &dy1,
                             (LONG)g->x + rp->OriginX, (LONG)g->y + rp->OriginY,
                             (LONG)g->w_px, (LONG)g->h_px);
            if (!g->img) {
                SetAPen(rp, (ULONG)((i % 6) + 1));
                RectFill(rp, g->x, g->y, g->x + g->w_px - 1, g->y + g->h_px - 1);
                continue;
            }
            UWORD wwords = (UWORD)((g->w_px + 15U) / 16U);
            ULONG plane_words = (ULONG)wwords * (ULONG)g->h_px;
            if ((rp->BitMap->Flags & BMF_RTG_ARGB32) && rp->BitMap->bm_ARGB) {
                ULONG lut[256];
                ULONG nlut = (g->depth >= 8U) ? 256U : (1UL << g->depth);
                for (ULONG li = 0; li < nlut; li++) lut[li] = gfx_pen_to_argb(rp, li) | 0xFF000000U;
                LONG bw = (LONG)rp->BitMap->bm_Width, bh = (LONG)rp->BitMap->bm_Height;
                LONG ox = (LONG)g->x + rp->OriginX, oy = (LONG)g->y + rp->OriginY;
                LONG r0 = (oy < 0) ? -oy : 0;
                LONG r1 = (oy + (LONG)g->h_px > bh) ? (bh - oy) : (LONG)g->h_px;
                LONG c0 = (ox < 0) ? -ox : 0;
                LONG c1 = (ox + (LONG)g->w_px > bw) ? (bw - ox) : (LONG)g->w_px;
                for (LONG row = r0; row < r1; row++) {
                    ULONG *drow = rp->BitMap->bm_ARGB + (ULONG)(oy + row) * rp->BitMap->bm_Stride + (ULONG)ox;
                    ULONG rw_off = (ULONG)row * wwords;
                    for (LONG col = c0; col < c1; col++) {
                        ULONG wi = rw_off + ((ULONG)col >> 4);
                        UWORD bit = (UWORD)(0x8000U >> ((ULONG)col & 15U));
                        ULONG pen = 0;
                        for (UBYTE pl = 0; pl < g->depth; pl++) {
                            if (g->img[(ULONG)pl * plane_words + wi] & bit) pen |= (1UL << pl);
                        }
                        if (pen != 0) drow[col] = lut[pen & 255U];
                    }
                }
            } else {
                for (UWORD row = 0; row < g->h_px; row++) {
                    for (UWORD col = 0; col < g->w_px; col++) {
                        ULONG wi = (ULONG)row * wwords + (col >> 4);
                        UWORD bit = (UWORD)(0x8000U >> (col & 15U));
                        ULONG pen = 0;
                        for (UBYTE pl = 0; pl < g->depth; pl++) {
                            if (g->img[(ULONG)pl * plane_words + wi] & bit) pen |= (1UL << pl);
                        }
                        if (pen != 0) {
                            SetAPen(rp, pen);
                            WritePixel(rp, (LONG)g->x + (LONG)col, (LONG)g->y + (LONG)row);
                        }
                    }
                }
            }
        }
        rp->FgPen = old_fg;
        rp->DrawMode = old_dm;
        if (has_d) gfx_invalidate_rect(dx0, dy0, dx1 - dx0, dy1 - dy0);
        return;
    }

    struct GelsInfo *gi = gels_for_rp(rp);
    if (!gi || !gi->gelHead || !gi->gelTail) return;

    BOOL has_d = FALSE;
    LONG dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;

    /* Pass 1: reverse ClearPath restore + handle BOBSAWAY */
    for (struct VSprite *v = gi->gelTail->PrevVSprite; v && v != gi->gelHead; ) {
        struct VSprite *prev = v->PrevVSprite;
        struct Bob *b = v->VSBob;
        if (b && (v->Flags & BACKSAVED)) {
            bob_restore_bg(b, rp, &has_d, &dx0, &dy0, &dx1, &dy1);
        }
        if (b && (b->Flags & BOBSAWAY)) {
            b->Flags |= (WORD)BOBNIX;
            b->Flags &= (WORD)~(BDRAWN | BWAITING);
            RemVSprite(v);
        }
        v = prev;
    }

    /* Pass 2: forward DrawPath save + composite */
    for (struct VSprite *v = gi->gelHead->NextVSprite; v && v != gi->gelTail; v = v->NextVSprite) {
        struct Bob *b = v->VSBob;
        if (b) {
            if (v->Flags & SAVEBACK) bob_save_bg(b, rp);
            draw_vsprite_pixels(v, rp, vp, &has_d, &dx0, &dy0, &dx1, &dy1);
            b->Flags |= (WORD)BDRAWN;
        } else {
            draw_vsprite_pixels(v, rp, vp, &has_d, &dx0, &dy0, &dx1, &dy1);
        }
    }

    if (has_d && (rp->BitMap->Flags & BMF_RTG_ARGB32)) {
        gfx_invalidate_rect(dx0, dy0, dx1 - dx0, dy1 - dy0);
    }
}

static ULONG g_gels_last_coll_mask = 0;

ULONG gels_get_last_collision_mask(void) {
    return g_gels_last_coll_mask;
}

void SetCollision(ULONG num, APTR routine, APTR gelsInfo) {
    if (num >= 16U) return;
    void (*fn)(struct VSprite *, struct VSprite *) = (void (*)(struct VSprite *, struct VSprite *))routine;
    g_coll_table[num] = fn;
    struct GelsInfo *gi = gelsInfo ? (struct GelsInfo *)gelsInfo : g_gels_info;
    if (gi && gi->collHandler) {
        gi->collHandler->collPtrs[num] = fn;
    }
}

static void fire_coll(struct GelsInfo *gi, ULONG idx, struct VSprite *a, struct VSprite *b) {
    void (*fn)(struct VSprite *, struct VSprite *) = NULL;
    if (gi && gi->collHandler) fn = gi->collHandler->collPtrs[idx];
    if (!fn) fn = g_coll_table[idx];
    if (fn) fn(a, b);
}

static BOOL vs_pixel_collides(const struct VSprite *a, const struct VSprite *b) {
    LONG ax0 = (LONG)a->X, ay0 = (LONG)a->Y;
    LONG aw  = (LONG)vs_pixel_w(a), ah = (LONG)vs_pixel_h(a);
    LONG bx0 = (LONG)b->X, by0 = (LONG)b->Y;
    LONG bw  = (LONG)vs_pixel_w(b), bh = (LONG)vs_pixel_h(b);

    LONG ix0 = ax0 > bx0 ? ax0 : bx0;
    LONG iy0 = ay0 > by0 ? ay0 : by0;
    LONG ix1 = (ax0 + aw) < (bx0 + bw) ? (ax0 + aw) : (bx0 + bw);
    LONG iy1 = (ay0 + ah) < (by0 + bh) ? (ay0 + ah) : (by0 + bh);
    if (ix1 <= ix0 || iy1 <= iy0) return FALSE;

    const WORD *am = (a->VSBob && a->VSBob->ImageShadow) ? a->VSBob->ImageShadow : a->CollMask;
    const WORD *bm = (b->VSBob && b->VSBob->ImageShadow) ? b->VSBob->ImageShadow : b->CollMask;
    if (!am || !bm) return TRUE; /* Bounding-box fallback when masks not supplied */

    ULONG aww = (ULONG)a->Width, bww = (ULONG)b->Width;
    for (LONG y = iy0; y < iy1; y++) {
        ULONG ar = (ULONG)(y - ay0);
        ULONG br = (ULONG)(y - by0);
        for (LONG x = ix0; x < ix1; x++) {
            ULONG ac = (ULONG)(x - ax0);
            ULONG bc = (ULONG)(x - bx0);
            BOOL ahit = (am[ar * aww + (ac >> 4)] & (WORD)(0x8000U >> (ac & 15U))) != 0;
            BOOL bhit = (bm[br * bww + (bc >> 4)] & (WORD)(0x8000U >> (bc & 15U))) != 0;
            if (ahit && bhit) return TRUE;
        }
    }
    return FALSE;
}

void DoCollision(struct RastPort *rp) {
    g_gels_last_coll_mask = 0;
    if (g_legacy_mode) {
        for (int i = 0; i < MAX_GELS_OBJS; i++) {
            if (!g_gels[i].used) continue;
            for (int j = i + 1; j < MAX_GELS_OBJS; j++) {
                if (!g_gels[j].used) continue;
                gel_legacy_rec_t *a = &g_gels[i], *b = &g_gels[j];
                if (!(a->hit_mask & b->me_mask) && !(b->hit_mask & a->me_mask)) continue;
                int overlap = (a->x < b->x + (WORD)b->w_px) && (a->x + (WORD)a->w_px > b->x) &&
                              (a->y < b->y + (WORD)b->h_px) && (a->y + (WORD)a->h_px > b->y);
                if (overlap) {
                    g_gels_last_coll_mask |= (ULONG)(a->hit_mask & b->me_mask) | (ULONG)(b->hit_mask & a->me_mask);
                    if (g_coll_table[1]) g_coll_table[1]((struct VSprite *)a->obj, (struct VSprite *)b->obj);
                }
            }
        }
        return;
    }

    struct GelsInfo *gi = gels_for_rp(rp);
    if (!gi || !gi->gelHead || !gi->gelTail) return;

    /* Boundary collision checks -> collHandler[0] (bits 16..19 in g_gels_last_coll_mask) */
    for (struct VSprite *a = gi->gelHead->NextVSprite; a && a != gi->gelTail; a = a->NextVSprite) {
        ULONG hits = 0;
        LONG aw = (LONG)vs_pixel_w(a), ah = (LONG)vs_pixel_h(a);
        if ((LONG)a->Y < (LONG)gi->topmost)           hits |= TOPHIT;
        if ((LONG)a->Y + ah > (LONG)gi->bottommost)   hits |= BOTTOMHIT;
        if ((LONG)a->X < (LONG)gi->leftmost)          hits |= LEFTHIT;
        if ((LONG)a->X + aw > (LONG)gi->rightmost)    hits |= RIGHTHIT;
        if (hits) {
            g_gels_last_coll_mask |= (hits << 16);
            fire_coll(gi, 0U, a, (struct VSprite *)(uintptr_t)hits);
        }
    }

    /* Pairwise MeMask/HitMask + pixel-accurate CollMask collision */
    for (struct VSprite *a = gi->gelHead->NextVSprite; a && a != gi->gelTail; a = a->NextVSprite) {
        for (struct VSprite *b = a->NextVSprite; b && b != gi->gelTail; b = b->NextVSprite) {
            UWORD m = (UWORD)(((UWORD)a->HitMask & (UWORD)b->MeMask) |
                              ((UWORD)b->HitMask & (UWORD)a->MeMask));
            if (!m) continue;
            if (!vs_pixel_collides(a, b)) continue;
            g_gels_last_coll_mask |= (ULONG)m;
            BOOL fired = FALSE;
            for (ULONG bit = 1U; bit < 16U; bit++) {
                if (m & (UWORD)(1U << bit)) {
                    fire_coll(gi, bit, a, b);
                    fired = TRUE;
                }
            }
            if (!fired && (m & 1U)) fire_coll(gi, 1U, a, b);
        }
    }
}

/* ==================== AnimOb / AnimComp / GBuffers ==================== */

static BOOL alloc_comp_buffers(struct AnimComp *ac, struct RastPort *rp, BOOL dbuf) {
    if (!ac || !ac->AnimBob || !ac->AnimBob->BobVSprite) return TRUE;
    struct Bob *b = ac->AnimBob;
    struct VSprite *vs = b->BobVSprite;
    ULONG ww = (vs->Width > 0) ? (ULONG)vs->Width : 1U;
    ULONG hh = (vs->Height > 0) ? (ULONG)vs->Height : 1U;
    ULONG wp = ww * 16U;
    BOOL rtg = (rp && rp->BitMap && (rp->BitMap->Flags & BMF_RTG_ARGB32)) ? TRUE : FALSE;
    ULONG depth = (rp && rp->BitMap && rp->BitMap->Depth > 0) ? (ULONG)rp->BitMap->Depth :
                  ((vs->Depth > 0) ? (ULONG)vs->Depth : 1U);
    ULONG save_bytes = rtg ? (wp * hh * 4U) : (ww * 2U * hh * depth);

    if (!b->SaveBuffer) {
        b->SaveBuffer = (WORD *)wb_zalloc(save_bytes);
        if (!b->SaveBuffer) return FALSE;
    }
    if (!vs->CollMask) {
        vs->CollMask = (WORD *)wb_zalloc(ww * hh * 2U);
        if (!vs->CollMask) return FALSE;
    }
    if (!vs->BorderLine) {
        vs->BorderLine = (WORD *)wb_zalloc(ww * 2U);
        if (!vs->BorderLine) return FALSE;
    }
    b->ImageShadow = vs->CollMask;
    if (dbuf && !b->DBuffer) {
        b->DBuffer = (struct DBufPacket *)wb_zalloc(sizeof(struct DBufPacket));
        if (!b->DBuffer) return FALSE;
        b->DBuffer->BufBuffer = (WORD *)wb_zalloc(save_bytes);
        if (!b->DBuffer->BufBuffer) return FALSE;
    }
    return TRUE;
}

BOOL GetGBuffers(APTR anOb, struct RastPort *rp, BOOL dbuf) {
    if (!anOb) return FALSE;
    struct AnimOb *ob = (struct AnimOb *)anOb;
    for (struct AnimComp *c = ob->HeadComp; c; c = c->NextComp) {
        struct AnimComp *s = c;
        int guard = 0;
        while (s && guard++ < 64) {
            if (!alloc_comp_buffers(s, rp, dbuf)) return FALSE;
            s = s->NextSeq;
            if (s == c) break;
        }
    }
    return TRUE;
}

void FreeGBuffers(APTR anOb, struct RastPort *rp, BOOL dbuf) {
    (void)rp;
    if (!anOb) return;
    struct AnimOb *ob = (struct AnimOb *)anOb;
    for (struct AnimComp *c = ob->HeadComp; c; c = c->NextComp) {
        struct AnimComp *s = c;
        int guard = 0;
        while (s && guard++ < 64) {
            struct Bob *b = s->AnimBob;
            if (b && b->BobVSprite) {
                struct VSprite *vs = b->BobVSprite;
                if (b->SaveBuffer) { wb_free(b->SaveBuffer); b->SaveBuffer = NULL; }
                if (vs->CollMask)  { wb_free(vs->CollMask);  vs->CollMask = NULL; b->ImageShadow = NULL; }
                if (vs->BorderLine){ wb_free(vs->BorderLine);vs->BorderLine = NULL; }
                if (dbuf && b->DBuffer) {
                    if (b->DBuffer->BufBuffer) wb_free(b->DBuffer->BufBuffer);
                    wb_free(b->DBuffer);
                    b->DBuffer = NULL;
                }
            }
            s = s->NextSeq;
            if (s == c) break;
        }
    }
}

void InitGMasks(APTR anOb) {
    if (!anOb || g_legacy_mode) return;
    struct AnimOb *ob = (struct AnimOb *)anOb;
    for (struct AnimComp *c = ob->HeadComp; c; c = c->NextComp) {
        struct AnimComp *s = c;
        int guard = 0;
        while (s && guard++ < 64) {
            if (s->AnimBob && s->AnimBob->BobVSprite) {
                InitMasks(s->AnimBob->BobVSprite);
            }
            s = s->NextSeq;
            if (s == c) break;
        }
    }
}

void AddAnimOb(APTR anOb, APTR anKey, struct RastPort *rp) {
    if (!anOb || !anKey) return;
    struct AnimOb *ob = (struct AnimOb *)anOb;
    struct AnimOb **key = (struct AnimOb **)anKey;
    ob->PrevOb = NULL;
    ob->NextOb = *key;
    if (*key) (*key)->PrevOb = ob;
    *key = ob;

    for (struct AnimComp *c = ob->HeadComp; c; c = c->NextComp) {
        c->HeadOb = ob;
        if (c->AnimBob) {
            c->AnimBob->BobComp = c;
            if (c->AnimBob->BobVSprite) {
                c->AnimBob->BobVSprite->X = (WORD)((ob->AnX >> ANFRACSIZE) + c->XTrans);
                c->AnimBob->BobVSprite->Y = (WORD)((ob->AnY >> ANFRACSIZE) + c->YTrans);
            }
            AddBob(c->AnimBob, rp);
        }
    }
}

void Animate(APTR anKey, struct RastPort *rp) {
    if (!anKey) {
        if (rp) DrawGList(rp, NULL);
        return;
    }
    struct AnimOb *ob = *(struct AnimOb **)anKey;
    while (ob) {
        ob->Clock = (WORD)(ob->Clock + 1);
        ob->AnOldX = ob->AnX;
        ob->AnOldY = ob->AnY;
        ob->XVel = (WORD)(ob->XVel + ob->XAccel);
        ob->YVel = (WORD)(ob->YVel + ob->YAccel);
        ob->AnX  = (WORD)(ob->AnX + ob->XVel);
        ob->AnY  = (WORD)(ob->AnY + ob->YVel);
        if (ob->AnimORoutine) ob->AnimORoutine(ob);

        for (struct AnimComp *c = ob->HeadComp; c; c = c->NextComp) {
            struct AnimComp *active = c;
            if (c->TimeSet > 0) {
                c->Timer = (WORD)(c->Timer - 1);
                if (c->Timer <= 0) {
                    c->Timer = c->TimeSet;
                    if (c->NextSeq) {
                        if (c->Flags & RINGTRIGGER) {
                            ob->AnX = (WORD)(ob->AnX + ob->RingXTrans);
                            ob->AnY = (WORD)(ob->AnY + ob->RingYTrans);
                        }
                        if (c->AnimBob && c->AnimBob->BobVSprite) RemVSprite(c->AnimBob->BobVSprite);
                        active = c->NextSeq;
                        active->Timer = active->TimeSet;
                        active->HeadOb = ob;
                        if (active->AnimBob) AddBob(active->AnimBob, rp);
                        if (c->PrevComp) c->PrevComp->NextComp = active;
                        else ob->HeadComp = active;
                        active->PrevComp = c->PrevComp;
                        active->NextComp = c->NextComp;
                        if (c->NextComp) c->NextComp->PrevComp = active;
                        c = active;
                    }
                }
            }
            if (active->AnimCRoutine) active->AnimCRoutine(active);
            if (active->AnimBob && active->AnimBob->BobVSprite) {
                active->AnimBob->BobVSprite->X = (WORD)((ob->AnX >> ANFRACSIZE) + active->XTrans);
                active->AnimBob->BobVSprite->Y = (WORD)((ob->AnY >> ANFRACSIZE) + active->YTrans);
            }
        }
        ob = ob->NextOb;
    }
    if (rp) {
        SortGList(rp);
        DrawGList(rp, NULL);
    }
}
