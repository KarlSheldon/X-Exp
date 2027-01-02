/* Clean-room AmigaOS 3.1/3.2 graphics.library extended LVOs (74 functions)
 * Host-safe C11: zero VLAs, zero __attribute__, zero <math.h>.
 * Links into .extrom (m68k) and test_workbench_subsystems (host).
 */
#include "wb_port.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/view.h"
#include "graphics/text.h"
#include "utility/tagitem.h"

/* External graphics_layers.c helpers */
extern LONG ReadPixel(struct RastPort *rp, LONG x, LONG y);
extern LONG WritePixel(struct RastPort *rp, LONG x, LONG y);
extern void SetAPen(struct RastPort *rp, ULONG pen);
extern void SetBPen(struct RastPort *rp, ULONG pen);
extern void SetDrMd(struct RastPort *rp, ULONG drmd);
extern void RectFill(struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1);
extern void ScrollRaster(struct RastPort *rp, LONG dx, LONG dy, LONG xMin, LONG yMin, LONG xMax, LONG yMax);
extern void Move(struct RastPort *rp, LONG x, LONG y);
extern void Draw(struct RastPort *rp, LONG x, LONG y);
extern void DrawEllipse(struct RastPort *rp, LONG xCenter, LONG yCenter, LONG a, LONG b);
extern void BltBitMapRastPort(const struct BitMap *srcBM, LONG xSrc, LONG ySrc,
                              struct RastPort *destRP, LONG xDest, LONG yDest,
                              LONG xSize, LONG ySize, ULONG minterm);
extern void SetRGB32(struct ViewPort *vp, ULONG n, ULONG r, ULONG g, ULONG b);
extern void LockLayerRom(struct Layer *l);
extern void UnlockLayerRom(struct Layer *l);

/* ==================== RPTAG constants (NDK graphics/rpattr.h) ==================== */
#define OS32_RPTAG_Font            0x80000000U
#define OS32_RPTAG_APen            0x80000001U
#define OS32_RPTAG_BPen            0x80000002U
#define OS32_RPTAG_DrMd            0x80000003U
#define OS32_RPTAG_OutLinePen      0x80000004U
#define OS32_RPTAG_WriteMask       0x80000005U
#define OS32_RPTAG_MaxPen          0x80000006U
#define OS32_RPTAG_DrawBounds      0x80000007U

/* ==================== GfxNew / GfxAssociate / GfxLookUp / GfxFree ==================== */
#define GFX_ASSOC_MAX 64
typedef struct gfx_ext_node {
    struct Node ln;
    ULONG       type;
    APTR        assoc;
    ULONG       magic;
} gfx_ext_node_t;

static struct {
    APTR assoc;
    APTR node;
} g_gfx_assoc[GFX_ASSOC_MAX];

APTR GfxNew(ULONG gfxNodeType) {
    gfx_ext_node_t *n = (gfx_ext_node_t *)wb_zalloc(sizeof(gfx_ext_node_t));
    if (!n) return NULL;
    n->type = gfxNodeType;
    n->magic = 0x4746584EU; /* 'GFXN' */
    return n;
}

void GfxFree(APTR gfxNodePtr) {
    if (!gfxNodePtr) return;
    for (int i = 0; i < GFX_ASSOC_MAX; i++) {
        if (g_gfx_assoc[i].node == gfxNodePtr) {
            g_gfx_assoc[i].assoc = NULL;
            g_gfx_assoc[i].node = NULL;
        }
    }
    wb_free(gfxNodePtr);
}

void GfxAssociate(APTR associateNode, APTR gfxNodePtr) {
    if (!associateNode || !gfxNodePtr) return;
    for (int i = 0; i < GFX_ASSOC_MAX; i++) {
        if (g_gfx_assoc[i].assoc == associateNode) {
            g_gfx_assoc[i].node = gfxNodePtr;
            return;
        }
    }
    for (int i = 0; i < GFX_ASSOC_MAX; i++) {
        if (!g_gfx_assoc[i].assoc) {
            g_gfx_assoc[i].assoc = associateNode;
            g_gfx_assoc[i].node = gfxNodePtr;
            return;
        }
    }
}

APTR GfxLookUp(APTR associateNode) {
    if (!associateNode) return NULL;
    for (int i = 0; i < GFX_ASSOC_MAX; i++) {
        if (g_gfx_assoc[i].assoc == associateNode) return g_gfx_assoc[i].node;
    }
    return NULL;
}

/* ==================== Color / Pen / RastPort Attributes ==================== */
void SetOutlinePen(struct RastPort *rp, ULONG pen) {
    if (rp) rp->AOlPen = (UBYTE)pen;
}

void SetWriteMask(struct RastPort *rp, ULONG msk) {
    if (rp) rp->Mask = (UBYTE)msk;
}

void SetMaxPen(struct RastPort *rp, ULONG maxpen) {
    if (rp) rp->Mask = (UBYTE)(maxpen ? maxpen : 0xFFU);
}

void SetRGB32CM(struct ColorMap *cm, ULONG n, ULONG r, ULONG g, ULONG b) {
    if (!cm || !cm->ColorTable || n >= (ULONG)cm->Count) return;
    ULONG rr = (r >> 24) & 0xFFU;
    ULONG gg = (g >> 24) & 0xFFU;
    ULONG bb = (b >> 24) & 0xFFU;
    cm->ColorTable[n] = 0xFF000000U | (rr << 16) | (gg << 8) | bb;
}

/* FindColor (-1008, a3/d1/d2/d3/d4): nearest Euclidean RGB pen in ColorMap */
LONG FindColor(const struct ColorMap *cm, ULONG r, ULONG g, ULONG b, LONG maxcolor) {
    if (!cm || !cm->ColorTable || cm->Count == 0) return -1;
    LONG limit = (maxcolor < 0 || maxcolor >= (LONG)cm->Count) ? (LONG)cm->Count - 1 : maxcolor;
    LONG tr = (LONG)((r >> 24) & 0xFFU);
    LONG tg = (LONG)((g >> 24) & 0xFFU);
    LONG tb = (LONG)((b >> 24) & 0xFFU);
    LONG best_idx = 0;
    ULONG best_dist = 0xFFFFFFFFU;
    for (LONG i = 0; i <= limit; i++) {
        ULONG c = cm->ColorTable[i];
        LONG dr = (LONG)((c >> 16) & 0xFFU) - tr;
        LONG dg = (LONG)((c >> 8) & 0xFFU) - tg;
        LONG db = (LONG)(c & 0xFFU) - tb;
        ULONG dist = (ULONG)(dr * dr + dg * dg + db * db);
        if (dist < best_dist) {
            best_dist = dist;
            best_idx = i;
            if (dist == 0) break;
        }
    }
    return best_idx;
}

void SetRPAttrsA(struct RastPort *rp, const struct TagItem *tags) {
    if (!rp || !tags) return;
    struct TagItem *p = (struct TagItem *)tags;
    struct TagItem *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case OS32_RPTAG_Font:       rp->Font = (struct TextFont *)(uintptr_t)ti->ti_Data; break;
            case OS32_RPTAG_APen:       SetAPen(rp, (ULONG)ti->ti_Data); break;
            case OS32_RPTAG_BPen:       SetBPen(rp, (ULONG)ti->ti_Data); break;
            case OS32_RPTAG_DrMd:       SetDrMd(rp, (ULONG)ti->ti_Data); break;
            case OS32_RPTAG_OutLinePen: rp->AOlPen = (UBYTE)ti->ti_Data; break;
            case OS32_RPTAG_WriteMask:  rp->Mask = (UBYTE)ti->ti_Data; break;
            case OS32_RPTAG_MaxPen:     rp->Mask = (UBYTE)(ti->ti_Data ? ti->ti_Data : 0xFFU); break;
            default: break;
        }
    }
}

void GetRPAttrsA(const struct RastPort *rp, const struct TagItem *tags) {
    if (!rp || !tags) return;
    struct TagItem *p = (struct TagItem *)tags;
    struct TagItem *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (!ti->ti_Data) continue;
        ULONG *out = (ULONG *)(uintptr_t)ti->ti_Data;
        switch (ti->ti_Tag) {
            case OS32_RPTAG_Font:       *(IPTR *)(uintptr_t)ti->ti_Data = (IPTR)(uintptr_t)rp->Font; break;
            case OS32_RPTAG_APen:       *out = (ULONG)rp->FgPen; break;
            case OS32_RPTAG_BPen:       *out = (ULONG)rp->BgPen; break;
            case OS32_RPTAG_DrMd:       *out = (ULONG)rp->DrawMode; break;
            case OS32_RPTAG_OutLinePen: *out = (ULONG)rp->AOlPen; break;
            case OS32_RPTAG_WriteMask:  *out = (ULONG)rp->Mask; break;
            case OS32_RPTAG_MaxPen:     *out = (ULONG)rp->Mask; break;
            case OS32_RPTAG_DrawBounds: {
                struct Rectangle *r = (struct Rectangle *)(uintptr_t)ti->ti_Data;
                r->MinX = 0; r->MinY = 0;
                r->MaxX = rp->BitMap ? (WORD)(rp->BitMap->bm_Width - 1) : 0;
                r->MaxY = rp->BitMap ? (WORD)(rp->BitMap->bm_Height - 1) : 0;
                break;
            }
            default: break;
        }
    }
}

/* ==================== Scaling & Font Matching ==================== */
UWORD ScalerDiv(UWORD factor, UWORD numerator, UWORD denominator) {
    if (denominator == 0) return 0;
    ULONG num = (ULONG)factor * (ULONG)numerator;
    return (UWORD)(num / (ULONG)denominator);
}

/* NDK struct BitScaleArgs layout (big-endian on m68k, native struct on host) */
struct os32_bsa {
    UWORD bsa_SrcX, bsa_SrcY;
    UWORD bsa_SrcWidth, bsa_SrcHeight;
    UWORD bsa_XSrcFactor, bsa_YSrcFactor;
    UWORD bsa_DestX, bsa_DestY;
    UWORD bsa_DestWidth, bsa_DestHeight;
    UWORD bsa_XDestFactor, bsa_YDestFactor;
    struct BitMap *bsa_SrcBitMap;
    struct BitMap *bsa_DestBitMap;
    ULONG bsa_Flags;
    UWORD bsa_XDDA, bsa_YDDA;
    LONG  bsa_Reserved1, bsa_Reserved2;
};

void BitMapScale(APTR bitScaleArgs) {
    struct os32_bsa *bsa = (struct os32_bsa *)bitScaleArgs;
    if (!bsa || !bsa->bsa_SrcBitMap || !bsa->bsa_DestBitMap) return;
    struct BitMap *sbm = bsa->bsa_SrcBitMap;
    struct BitMap *dbm = bsa->bsa_DestBitMap;
    UWORD dw = bsa->bsa_DestWidth ? bsa->bsa_DestWidth
             : ScalerDiv(bsa->bsa_SrcWidth, bsa->bsa_XDestFactor, bsa->bsa_XSrcFactor);
    UWORD dh = bsa->bsa_DestHeight ? bsa->bsa_DestHeight
             : ScalerDiv(bsa->bsa_SrcHeight, bsa->bsa_YDestFactor, bsa->bsa_YSrcFactor);
    bsa->bsa_DestWidth = dw;
    bsa->bsa_DestHeight = dh;
    if (dw == 0 || dh == 0 || bsa->bsa_SrcWidth == 0 || bsa->bsa_SrcHeight == 0) return;
    if (!sbm->bm_ARGB || !dbm->bm_ARGB) return;
    for (UWORD y = 0; y < dh; y++) {
        UWORD sy = (UWORD)(bsa->bsa_SrcY + ((ULONG)y * bsa->bsa_SrcHeight) / dh);
        UWORD dy = (UWORD)(bsa->bsa_DestY + y);
        if (sy >= sbm->bm_Height || dy >= dbm->bm_Height) continue;
        for (UWORD x = 0; x < dw; x++) {
            UWORD sx = (UWORD)(bsa->bsa_SrcX + ((ULONG)x * bsa->bsa_SrcWidth) / dw);
            UWORD dx = (UWORD)(bsa->bsa_DestX + x);
            if (sx >= sbm->bm_Width || dx >= dbm->bm_Width) continue;
            dbm->bm_ARGB[(ULONG)dy * dbm->bm_Width + dx] =
                sbm->bm_ARGB[(ULONG)sy * sbm->bm_Width + sx];
        }
    }
}

WORD WeighTAMatch(const struct TextAttr *req, const struct TextAttr *target, const struct TagItem *tags) {
    (void)tags;
    if (!req || !target) return 0;
    WORD score = 1000;
    if (req->ta_YSize != target->ta_YSize) {
        WORD diff = (WORD)(req->ta_YSize - target->ta_YSize);
        if (diff < 0) diff = (WORD)-diff;
        score -= (WORD)(diff * 20);
    }
    if ((req->ta_Style & 0x07U) != (target->ta_Style & 0x07U)) score -= 50;
    if (score < 0) score = 0;
    return score;
}

void AskFont(struct RastPort *rp, struct TextAttr *ta) {
    if (!rp || !ta) return;
    wb_memset(ta, 0, sizeof(*ta));
    if (rp->Font) {
        ta->ta_Name  = rp->Font->tf_Message.mn_Node.ln_Name;
        ta->ta_YSize = rp->Font->tf_YSize;
        ta->ta_Style = rp->Font->tf_Style;
        ta->ta_Flags = rp->Font->tf_Flags;
    } else {
        ta->ta_Name  = (STRPTR)"topaz.font";
        ta->ta_YSize = rp->TxHeight ? rp->TxHeight : 8;
    }
}

/* ==================== Drawing, Flood, Scroll & Regions ==================== */
void AreaEllipse(struct RastPort *rp, LONG xCenter, LONG yCenter, LONG a, LONG b) {
    DrawEllipse(rp, xCenter, yCenter, a, b);
}

/* Bounded iterative scanline flood-fill (zero recursion, zero VLAs) */
void Flood(struct RastPort *rp, ULONG mode, LONG x, LONG y) {
    if (!rp || !rp->BitMap) return;
    LONG w = (LONG)rp->BitMap->bm_Width;
    LONG h = (LONG)rp->BitMap->bm_Height;
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    LONG target_pen = ReadPixel(rp, x, y);
    LONG fill_pen = (LONG)rp->FgPen;
    LONG outline_pen = (LONG)rp->AOlPen;
    if (mode == 0 && target_pen == outline_pen) return;
    if (mode != 0 && target_pen == fill_pen) return;

    enum { STACK_MAX = 2048 };
    WORD *sx = (WORD *)wb_malloc(STACK_MAX * sizeof(WORD));
    WORD *sy = (WORD *)wb_malloc(STACK_MAX * sizeof(WORD));
    if (!sx || !sy) { wb_free(sx); wb_free(sy); return; }

    int sp = 0;
    sx[sp] = (WORD)x; sy[sp] = (WORD)y; sp++;
    int guard = 0;
    while (sp > 0 && guard < 131072) {
        guard++;
        sp--;
        LONG cx = sx[sp], cy = sy[sp];
        if (cx < 0 || cy < 0 || cx >= w || cy >= h) continue;
        LONG p = ReadPixel(rp, cx, cy);
        if (mode == 0 ? (p == outline_pen || p == fill_pen) : (p != target_pen)) continue;
        WritePixel(rp, cx, cy);
        if (sp + 4 < STACK_MAX) {
            if (cx + 1 < w) { sx[sp] = (WORD)(cx + 1); sy[sp] = (WORD)cy; sp++; }
            if (cx - 1 >= 0){ sx[sp] = (WORD)(cx - 1); sy[sp] = (WORD)cy; sp++; }
            if (cy + 1 < h) { sx[sp] = (WORD)cx; sy[sp] = (WORD)(cy + 1); sp++; }
            if (cy - 1 >= 0){ sx[sp] = (WORD)cx; sy[sp] = (WORD)(cy - 1); sp++; }
        }
    }
    wb_free(sx);
    wb_free(sy);
}

void ScrollRasterBF(struct RastPort *rp, LONG dx, LONG dy, LONG xMin, LONG yMin, LONG xMax, LONG yMax) {
    if (!rp) return;
    UBYTE old_fg = rp->FgPen;
    ScrollRaster(rp, dx, dy, xMin, yMin, xMax, yMax);
    SetAPen(rp, rp->BgPen);
    if (dx > 0) RectFill(rp, xMax - dx + 1, yMin, xMax, yMax);
    else if (dx < 0) RectFill(rp, xMin, yMin, xMin - dx - 1, yMax);
    if (dy > 0) RectFill(rp, xMin, yMax - dy + 1, xMax, yMax);
    else if (dy < 0) RectFill(rp, xMin, yMin, xMax, yMin - dy - 1);
    SetAPen(rp, old_fg);
}

/* BltMaskBitMapRastPort moved to m68k_kernel/gui/gels_bobs_engine.c */

BOOL AttemptLockLayerRom(struct Layer *layer) {
    if (!layer) return FALSE;
    LockLayerRom(layer);
    return TRUE;
}

static BOOL rect_intersects(const struct Rectangle *a, const struct Rectangle *b) {
    return (a->MinX <= b->MaxX && a->MaxX >= b->MinX &&
            a->MinY <= b->MaxY && a->MaxY >= b->MinY);
}

static void reg_recompute_bounds(struct Region *r) {
    if (!r) return;
    struct RegionRectangle *rr = r->RegionRectangle;
    if (!rr) {
        r->bounds.MinX = r->bounds.MinY = 0;
        r->bounds.MaxX = r->bounds.MaxY = -1;
        return;
    }
    r->bounds = rr->bounds;
    for (rr = rr->Next; rr; rr = rr->Next) {
        if (rr->bounds.MinX < r->bounds.MinX) r->bounds.MinX = rr->bounds.MinX;
        if (rr->bounds.MinY < r->bounds.MinY) r->bounds.MinY = rr->bounds.MinY;
        if (rr->bounds.MaxX > r->bounds.MaxX) r->bounds.MaxX = rr->bounds.MaxX;
        if (rr->bounds.MaxY > r->bounds.MaxY) r->bounds.MaxY = rr->bounds.MaxY;
    }
}

BOOL XorRectRegion(struct Region *region, const struct Rectangle *rect) {
    if (!region || !rect) return FALSE;
    /* Clean-room: if rect already equals an entry, remove it; otherwise add it */
    struct RegionRectangle **pp = &region->RegionRectangle;
    while (*pp) {
        if ((*pp)->bounds.MinX == rect->MinX && (*pp)->bounds.MinY == rect->MinY &&
            (*pp)->bounds.MaxX == rect->MaxX && (*pp)->bounds.MaxY == rect->MaxY) {
            struct RegionRectangle *rm = *pp;
            *pp = rm->Next;
            wb_free(rm);
            reg_recompute_bounds(region);
            return TRUE;
        }
        pp = &(*pp)->Next;
    }
    return OrRectRegion(region, rect);
}

BOOL OrRegionRegion(const struct Region *srcRegion, struct Region *destRegion) {
    if (!srcRegion || !destRegion) return FALSE;
    for (struct RegionRectangle *rr = srcRegion->RegionRectangle; rr; rr = rr->Next) {
        if (!OrRectRegion(destRegion, &rr->bounds)) return FALSE;
    }
    return TRUE;
}

BOOL XorRegionRegion(const struct Region *srcRegion, struct Region *destRegion) {
    if (!srcRegion || !destRegion) return FALSE;
    for (struct RegionRectangle *rr = srcRegion->RegionRectangle; rr; rr = rr->Next) {
        if (!XorRectRegion(destRegion, &rr->bounds)) return FALSE;
    }
    return TRUE;
}

BOOL AndRegionRegion(const struct Region *srcRegion, struct Region *destRegion) {
    if (!srcRegion || !destRegion) return FALSE;
    struct Region *tmp = NewRegion();
    if (!tmp) return FALSE;
    for (struct RegionRectangle *a = destRegion->RegionRectangle; a; a = a->Next) {
        for (struct RegionRectangle *b = srcRegion->RegionRectangle; b; b = b->Next) {
            if (rect_intersects(&a->bounds, &b->bounds)) {
                struct Rectangle isec;
                isec.MinX = (a->bounds.MinX > b->bounds.MinX) ? a->bounds.MinX : b->bounds.MinX;
                isec.MinY = (a->bounds.MinY > b->bounds.MinY) ? a->bounds.MinY : b->bounds.MinY;
                isec.MaxX = (a->bounds.MaxX < b->bounds.MaxX) ? a->bounds.MaxX : b->bounds.MaxX;
                isec.MaxY = (a->bounds.MaxY < b->bounds.MaxY) ? a->bounds.MaxY : b->bounds.MaxY;
                OrRectRegion(tmp, &isec);
            }
        }
    }
    ClearRegion(destRegion);
    OrRegionRegion(tmp, destRegion);
    DisposeRegion(tmp);
    return TRUE;
}

/* ==================== View / ViewPort / Copper / DBuf ==================== */
#ifndef PFS3_FREESTANDING
static ULONG g_vbeam_counter = 0;
#endif
void FreeCopList(APTR copList);

void InitView(APTR view) {
    if (view) wb_memset(view, 0, 18);
}

void InitVPort(struct ViewPort *vp) {
    if (vp) wb_memset(vp, 0, sizeof(*vp));
}

/* MakeVPort, MrgCop, LoadView, ScrollVPort moved to m68k_kernel/gui/gfx_screen_sprite_engine.c (.text) */

LONG VBeamPos(void) {
#ifdef PFS3_FREESTANDING
    UWORD vposr  = *(volatile UWORD *)(uintptr_t)0x00DFF004U;
    UWORD vhposr = *(volatile UWORD *)(uintptr_t)0x00DFF006U;
    return (LONG)(((ULONG)(vposr & 1U) << 8) | (ULONG)((vhposr >> 8) & 0xFFU));
#else
    g_vbeam_counter = (g_vbeam_counter + 17U) % 312U;
    return (LONG)g_vbeam_counter;
#endif
}

#define MAX_UCOP_SLOTS 8
#define MAX_UCOP_PAIRS 256
typedef struct ucop_rec {
    APTR  ucop;
    UWORD pairs[MAX_UCOP_PAIRS * 2];
    ULONG count;
} ucop_rec_t;
static ucop_rec_t g_ucop_pool[MAX_UCOP_SLOTS];

static ucop_rec_t *ucop_find(APTR copList, BOOL create) {
    if (!copList) return NULL;
    for (int i = 0; i < MAX_UCOP_SLOTS; i++) {
        if (g_ucop_pool[i].ucop == copList) return &g_ucop_pool[i];
    }
    if (!create) return NULL;
    for (int i = 0; i < MAX_UCOP_SLOTS; i++) {
        if (!g_ucop_pool[i].ucop) {
            g_ucop_pool[i].ucop = copList;
            g_ucop_pool[i].count = 0U;
            return &g_ucop_pool[i];
        }
    }
    return NULL;
}

const UWORD *gfx_ucoplist_get_words(APTR ucop, ULONG *out_pairs) {
    ucop_rec_t *r = ucop_find(ucop, FALSE);
    if (!r || r->count == 0U) {
        if (out_pairs) *out_pairs = 0U;
        return NULL;
    }
    if (out_pairs) *out_pairs = r->count;
    return r->pairs;
}

#ifdef PFS3_FREESTANDING
void gfx_sync_view_to_chipset(APTR view) {
    ULONG ctl = pv_r32(KPV_CHIPSET_BASE + KPV_CS_CTL);
    if (!view) {
        pv_w32(KPV_CHIPSET_BASE + KPV_CS_CTL, ctl | 1U);
        return;
    }
    pv_w32(KPV_CHIPSET_BASE + KPV_CS_CTL, ctl & ~1U);
    struct View *vx = (struct View *)view;
    for (struct ViewPort *vp = vx->ViewPort; vp; vp = vp->Next) {
        ULONG np = 0U;
        const UWORD *w = gfx_ucoplist_get_words(vp->UCopIns, &np);
        if (w && np > 0U) {
            pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG0, k68_pv_buf_to_pa(w));
            pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG1, np);
            pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 5U);
            break;
        }
    }
}
#endif

void FreeVPortCopLists(struct ViewPort *vp) {
    if (!vp) return;
    vp->DspIns = NULL;
    vp->SprIns = NULL;
    vp->ClrIns = NULL;
    if (vp->UCopIns) { FreeCopList(vp->UCopIns); vp->UCopIns = NULL; }
}

void FreeCopList(APTR copList) {
    ucop_rec_t *r = ucop_find(copList, FALSE);
    if (r) { r->ucop = NULL; r->count = 0U; }
}

void FreeCprList(APTR cprList) {
    FreeCopList(cprList);
}

APTR UCopperListInit(APTR uCopList, WORD n) {
    (void)n;
    if (uCopList) {
        wb_memset(uCopList, 0, 16);
        ucop_rec_t *r = ucop_find(uCopList, TRUE);
        if (r) r->count = 0U;
    }
    return uCopList;
}

void CBump(APTR copList) {
    ucop_rec_t *r = ucop_find(copList, TRUE);
    if (r && r->count < MAX_UCOP_PAIRS) {
        r->pairs[r->count * 2U + 0U] = 0x1FEU;
        r->pairs[r->count * 2U + 1U] = 0U;
        r->count++;
    }
}

void CMove(APTR copList, APTR destination, LONG data) {
    ucop_rec_t *r = ucop_find(copList, TRUE);
    if (!r || r->count >= MAX_UCOP_PAIRS) return;
    ULONG addr = (ULONG)(uintptr_t)destination;
    UWORD reg = (UWORD)(addr & 0x01FEU);
    r->pairs[r->count * 2U + 0U] = reg;
    r->pairs[r->count * 2U + 1U] = (UWORD)(data & 0xFFFFU);
    r->count++;
}

void CWait(APTR copList, LONG v, LONG h) {
    ucop_rec_t *r = ucop_find(copList, TRUE);
    if (!r || r->count >= MAX_UCOP_PAIRS) return;
    UWORD ir1 = (UWORD)(((ULONG)(v & 0xFFL) << 8) | (ULONG)(h & 0xFEL) | 1U);
    r->pairs[r->count * 2U + 0U] = ir1;
    r->pairs[r->count * 2U + 1U] = 0xFFFEU;
    r->count++;
}

/* VideoControl moved to m68k_kernel/gui/gfx_screen_sprite_engine.c (.text) */

WORD CalcIVG(APTR view, struct ViewPort *vp) {
    (void)view;
    if (!vp) return 3;
    WORD gap = (WORD)(vp->DyOffset > 0 ? 3 : 4);
    return gap;
}

APTR AttachPalExtra(struct ColorMap *cm, struct ViewPort *vp) {
    (void)vp;
    return (APTR)cm;
}

ULONG SetChipRev(ULONG want) {
    return want ? want : 0x0FU; /* SETCHIPREV_AA */
}

ULONG CoerceMode(struct ViewPort *vp, ULONG monitorid, ULONG flags) {
    (void)vp; (void)flags;
    return monitorid;
}

/* ChangeVPBitMap, AllocDBufInfo, FreeDBufInfo moved to m68k_kernel/gui/gfx_screen_sprite_engine.c (.text) */

void SyncSBitMap(struct Layer *layer) {
    if (!layer || !layer->SuperBitMap || !layer->rp || !layer->rp->BitMap) return;
    if (layer->SuperBitMap->bm_ARGB && layer->rp->BitMap->bm_ARGB) {
        ULONG w = (ULONG)(layer->bounds.MaxX - layer->bounds.MinX + 1);
        ULONG h = (ULONG)(layer->bounds.MaxY - layer->bounds.MinY + 1);
        if (w > layer->SuperBitMap->bm_Width) w = layer->SuperBitMap->bm_Width;
        if (h > layer->SuperBitMap->bm_Height) h = layer->SuperBitMap->bm_Height;
        for (ULONG y = 0; y < h; y++) {
            wb_memcpy(layer->SuperBitMap->bm_ARGB + y * layer->SuperBitMap->bm_Stride,
                      layer->rp->BitMap->bm_ARGB + (ULONG)(layer->bounds.MinY + (LONG)y) * layer->rp->BitMap->bm_Stride + (ULONG)layer->bounds.MinX,
                      (size_t)w * 4U);
        }
    }
}
void CopySBitMap(struct Layer *layer) {
    if (!layer || !layer->SuperBitMap || !layer->rp || !layer->rp->BitMap) return;
    if (layer->SuperBitMap->bm_ARGB && layer->rp->BitMap->bm_ARGB) {
        ULONG w = (ULONG)(layer->bounds.MaxX - layer->bounds.MinX + 1);
        ULONG h = (ULONG)(layer->bounds.MaxY - layer->bounds.MinY + 1);
        if (w > layer->SuperBitMap->bm_Width) w = layer->SuperBitMap->bm_Width;
        if (h > layer->SuperBitMap->bm_Height) h = layer->SuperBitMap->bm_Height;
        for (ULONG y = 0; y < h; y++) {
            wb_memcpy(layer->rp->BitMap->bm_ARGB + (ULONG)(layer->bounds.MinY + (LONG)y) * layer->rp->BitMap->bm_Stride + (ULONG)layer->bounds.MinX,
                      layer->SuperBitMap->bm_ARGB + y * layer->SuperBitMap->bm_Stride,
                      (size_t)w * 4U);
        }
    }
}

APTR InitTmpRas(APTR tmpRas, APTR buffer, LONG size) {
    if (tmpRas) {
        ULONG *p = (ULONG *)tmpRas;
        p[0] = (ULONG)(uintptr_t)buffer;
        p[1] = (ULONG)size;
    }
    return tmpRas;
}

static void exec_bltnode(APTR blit) {
    gfx_flush_hw_blitter();
    /* Standard Amiga struct bltnode: ln_Succ(0), fn(4), stat(8), blitsize(10), beamsync(12), cleanup(14) */
    if (!blit) return;
    typedef int (*bltn_fn_t)(APTR);
    typedef void (*bltn_clean_t)(APTR);
#ifdef __m68k__
    union { bltn_fn_t fn; UBYTE bytes[sizeof(bltn_fn_t)]; } pun_fn;
    union { bltn_clean_t fn; UBYTE bytes[sizeof(bltn_clean_t)]; } pun_cl;
    UBYTE *raw = (UBYTE *)blit;
    for (size_t i = 0; i < sizeof(bltn_fn_t); i++) pun_fn.bytes[i] = raw[4 + i];
    if (pun_fn.fn) {
        int guard = 0;
        while (guard++ < 64 && pun_fn.fn(blit) != 0) { }
    }
    if (raw[8] & 0x40U) { /* CLEANME */
        for (size_t i = 0; i < sizeof(bltn_clean_t); i++) pun_cl.bytes[i] = raw[14 + i];
        if (pun_cl.fn) pun_cl.fn(blit);
    }
#else
    struct os_bltnode {
        APTR ln_Succ;
        bltn_fn_t fn;
        UBYTE stat;
        UBYTE pad;
        UWORD blitsize;
        WORD  beamsync;
        bltn_clean_t cleanup;
    };
    const struct os_bltnode *bn = (const struct os_bltnode *)blit;
    if (bn->fn) {
        int guard = 0;
        while (guard++ < 64 && bn->fn(blit) != 0) { }
    }
    if ((bn->stat & 0x40U) && bn->cleanup) { /* CLEANME */
        bn->cleanup(blit);
    }
#endif
}

void QBlit(APTR blit) { exec_bltnode(blit); }
void QBSBlit(APTR blit) { exec_bltnode(blit); }

/* Sprite engine (GetSprite, FreeSprite, ChangeSprite, MoveSprite,
 * AllocSpriteDataA, FreeSpriteData, GetExtSpriteA, ChangeExtSpriteA,
 * gfx_*_sprites_*) moved to m68k_kernel/gui/gfx_screen_sprite_engine.c (.text).
 * GELs / BOBs / AnimOb engine moved to m68k_kernel/gui/gels_bobs_engine.c (.text). */

/* ==================== Syscall Scene Controller (SYS_AMIGA_LVO op 40) ==================== */
#include "graphics/gels.h"
#include "intuition/intuition.h"

extern LONG gfx_sprite_scene_op(LONG subop, IPTR a1, IPTR a2, IPTR a3);
extern void gfx_scene_recomposite_now(void);
extern ULONG gels_get_last_collision_mask(void);
#ifdef PFS3_FREESTANDING
extern struct Screen *OpenScreenTagList(const struct NewScreen *ns, const struct TagItem *tags);
extern BOOL CloseScreen(struct Screen *s);
extern void ScreenDepth(struct Screen *scr, ULONG flags, APTR reserved);
extern void ScreenPosition(struct Screen *scr, ULONG flags, LONG x1, LONG y1, LONG x2, LONG y2);
extern struct Screen *intuition_get_wb_screen(void);
extern void intuition_set_custom_screen_input_cb(intuition_scr_input_cb_t cb);
#endif

#define MAX_SCENE_SCREENS 16
#define MAX_SCENE_BOBS    32

typedef struct sc_scr_open { WORD left, top; UWORD w, h, depth, flags; ULONG display_id; char title[64]; } sc_scr_open_t;
typedef struct sc_scr_info { LONG handle; WORD left, top; UWORD w, h, depth; WORD z_order; ULONG display_id, mode_flags; char title[64]; } sc_scr_info_t;
typedef struct sc_scr_blit { LONG handle; WORD x, y; UWORD w, h, fmt, pad; ULONG src_ptr; } sc_scr_blit_t;
typedef struct sc_scr_pal  { LONG handle; UWORD start_pen, count; ULONG argb_ptr; } sc_scr_pal_t;
typedef struct sc_spr_alloc_e { WORD req_num; UWORD w, h, depth; ULONG flags; LONG screen_handle; } sc_spr_alloc_e_t;
typedef struct sc_spr_mov_e   { LONG slot; WORD x, y, z_priority; UBYTE x_rep, y_rep; LONG screen_handle; } sc_spr_mov_e_t;
typedef struct sc_bob_create { LONG screen_handle; UWORD w, h, depth, me_mask, hit_mask; WORD z_order; UWORD pad; ULONG flags; } sc_bob_create_t;
typedef struct sc_bob_update { LONG handle; WORD x, y, z_order; UWORD me_mask, hit_mask, visible; } sc_bob_update_t;

typedef struct scene_bob_slot {
    BOOL used, visible;
    WORD z_order;
    LONG screen_handle;
    struct RastPort *rp;
    struct ViewPort *vp;
    struct Bob bob;
    struct VSprite vs;
    ULONG *argb;
} scene_bob_slot_t;

typedef struct sc_scr_ev { ULONG type; LONG x, y; ULONG code, qual, w, h; } sc_scr_ev_t;
#define SC_EV_CAP 32
typedef struct sc_ev_ring { sc_scr_ev_t q[SC_EV_CAP]; int h, t, cnt; } sc_ev_ring_t;

static struct Screen   *g_scene_screens[MAX_SCENE_SCREENS];
static sc_ev_ring_t    *g_scene_evq[MAX_SCENE_SCREENS];
#ifdef PFS3_FREESTANDING
static char             g_scene_titles[MAX_SCENE_SCREENS][64];
static BOOL             g_scene_cb_registered = FALSE;
static BOOL scene_scr_input_cb(struct Screen *front_scr, ULONG ev_type, LONG x, LONG y, ULONG code, ULONG qual) {
    if (!front_scr) return FALSE;
    for (int i = 1; i < MAX_SCENE_SCREENS; i++) {
        if (g_scene_screens[i] == front_scr && g_scene_evq[i]) {
            sc_ev_ring_t *r = g_scene_evq[i];
            if (r->cnt < SC_EV_CAP) {
                sc_scr_ev_t *e = &r->q[r->t];
                e->type = ev_type; e->x = x; e->y = y;
                e->code = code; e->qual = qual;
                e->w = (ULONG)front_scr->Width;
                e->h = (ULONG)front_scr->Height;
                r->t = (r->t + 1) % SC_EV_CAP;
                r->cnt++;
            }
            return TRUE;
        }
    }
    return FALSE;
}
#endif
static scene_bob_slot_t g_scene_bobs[MAX_SCENE_BOBS];
static struct GelsInfo  g_scene_gi;
static struct VSprite   g_scene_head_vs, g_scene_tail_vs;
static struct collTable g_scene_coll;
static BOOL             g_scene_gi_ready = FALSE;

static struct Screen *scene_get_screen(LONG handle) {
    if (handle > 0 && handle < MAX_SCENE_SCREENS) return g_scene_screens[handle];
#ifdef PFS3_FREESTANDING
    if (handle == 0) return intuition_get_wb_screen();
#endif
    return NULL;
}

static void scene_ensure_gels(struct RastPort *rp) {
    if (!g_scene_gi_ready) {
        wb_memset(&g_scene_gi, 0, sizeof(g_scene_gi));
        wb_memset(&g_scene_coll, 0, sizeof(g_scene_coll));
        g_scene_gi.collHandler = &g_scene_coll;
        g_scene_gi.rightmost = 1024; g_scene_gi.bottommost = 768;
        InitGels(&g_scene_head_vs, &g_scene_tail_vs, &g_scene_gi);
        g_scene_gi_ready = TRUE;
    }
    if (rp) rp->GelsInfo = &g_scene_gi;
}

LONG gfx_scene_ctl(LONG subop, IPTR a1, IPTR a2, IPTR a3) {
    if (subop >= 10 && subop <= 15) {
        IPTR vp_ptr = 0;
        if (subop == 10 && a1) {
            const sc_spr_alloc_e_t *r = (const sc_spr_alloc_e_t *)a1;
            struct Screen *s = (r->screen_handle > 0) ? scene_get_screen(r->screen_handle) : NULL;
            vp_ptr = s ? (IPTR)&s->ViewPort : 0;
        } else if (subop == 13 && a1) {
            const sc_spr_mov_e_t *r = (const sc_spr_mov_e_t *)a1;
            struct Screen *s = (r->screen_handle > 0) ? scene_get_screen(r->screen_handle) : NULL;
            vp_ptr = s ? (IPTR)&s->ViewPort : 0;
        }
        LONG rc = gfx_sprite_scene_op(subop, a1, a2, vp_ptr);
        if (subop == 15 && rc == 0) gfx_scene_recomposite_now();
        return rc;
    }
    switch (subop) {
    case 0: { /* AMIGA_GFX_SCR_OPEN */
#ifdef PFS3_FREESTANDING
        const sc_scr_open_t *r = (const sc_scr_open_t *)a1;
        if (!r) return -1;
        int slot = -1;
        for (int i = 1; i < MAX_SCENE_SCREENS; i++) {
            if (!g_scene_screens[i]) { slot = i; break; }
        }
        if (slot < 0) return -1;
        wb_strncpy(g_scene_titles[slot], r->title[0] ? r->title : "AmI x64 Mixed Screen", 63);
        g_scene_titles[slot][63] = '\0';
        struct TagItem tags[9]; int t = 0;
        tags[t].ti_Tag = SA_Left;      tags[t].ti_Data = (IPTR)(LONG)r->left; t++;
        tags[t].ti_Tag = SA_Top;       tags[t].ti_Data = (IPTR)(LONG)r->top; t++;
        tags[t].ti_Tag = SA_Width;     tags[t].ti_Data = (IPTR)r->w; t++;
        tags[t].ti_Tag = SA_Height;    tags[t].ti_Data = (IPTR)r->h; t++;
        tags[t].ti_Tag = SA_Depth;     tags[t].ti_Data = (IPTR)(r->depth ? r->depth : 4U); t++;
        tags[t].ti_Tag = SA_DisplayID; tags[t].ti_Data = (IPTR)r->display_id; t++;
        tags[t].ti_Tag = SA_Title;     tags[t].ti_Data = (IPTR)g_scene_titles[slot]; t++;
        if (r->flags & 1U) { tags[t].ti_Tag = SA_Behind; tags[t].ti_Data = 1; t++; }
        tags[t].ti_Tag = TAG_DONE;     tags[t].ti_Data = 0;
        struct Screen *s = OpenScreenTagList(NULL, tags);
        if (!s) return -1;
        if (!g_scene_cb_registered) {
            intuition_set_custom_screen_input_cb(scene_scr_input_cb);
            g_scene_cb_registered = TRUE;
        }
        if (g_scene_evq[slot]) wb_free(g_scene_evq[slot]);
        g_scene_evq[slot] = (sc_ev_ring_t *)wb_zalloc(sizeof(sc_ev_ring_t));
        g_scene_screens[slot] = s;
        return (LONG)slot;
#else
        (void)a1; return -1;
#endif
    }
    case 1: { /* SCR_CLOSE */
#ifdef PFS3_FREESTANDING
        LONG h = (LONG)a1;
        if (h <= 0 || h >= MAX_SCENE_SCREENS || !g_scene_screens[h]) return -1;
        CloseScreen(g_scene_screens[h]);
        g_scene_screens[h] = NULL;
        if (g_scene_evq[h]) { wb_free(g_scene_evq[h]); g_scene_evq[h] = NULL; }
        return 0;
#else
        (void)a1; return -1;
#endif
    }
    case 2: { /* SCR_DEPTH */
#ifdef PFS3_FREESTANDING
        struct Screen *s = scene_get_screen((LONG)a1);
        if (!s) return -1;
        ScreenDepth(s, (ULONG)a2, NULL); return 0;
#else
        (void)a1; (void)a2; return -1;
#endif
    }
    case 3: { /* SCR_MOVE */
#ifdef PFS3_FREESTANDING
        struct Screen *s = scene_get_screen((LONG)a1);
        if (!s) return -1;
        LONG x = (LONG)(WORD)((a2 >> 16) & 0xFFFFU);
        LONG y = (LONG)(WORD)(a2 & 0xFFFFU);
        ScreenPosition(s, (ULONG)a3, x, y, 0, 0); return 0;
#else
        (void)a1; (void)a2; (void)a3; return -1;
#endif
    }
    case 4: { /* SCR_SET_PALETTE */
        const sc_scr_pal_t *r = (const sc_scr_pal_t *)a1;
        if (!r || !r->argb_ptr) return -1;
        struct Screen *s = scene_get_screen(r->handle);
        if (!s || !s->ViewPort.ColorMap || !s->ViewPort.ColorMap->ColorTable) return -1;
        const ULONG *src = (const ULONG *)(uintptr_t)r->argb_ptr;
        struct ColorMap *cm = s->ViewPort.ColorMap;
        for (ULONG i = 0; i < (ULONG)r->count; i++) {
            ULONG pen = (ULONG)r->start_pen + i;
            if (pen < (ULONG)cm->Count) cm->ColorTable[pen] = src[i] | 0xFF000000U;
        }
        gfx_scene_recomposite_now();
        return 0;
    }
    case 5: { /* SCR_BLIT_RECT */
        const sc_scr_blit_t *r = (const sc_scr_blit_t *)a1;
        if (!r || !r->src_ptr) return -1;
        struct Screen *s = scene_get_screen(r->handle);
        if (!s) return -1;
        struct BitMap *bm = s->RastPort.BitMap ? s->RastPort.BitMap : s->sc_BitMapPtr;
        if (!bm) return -1;
        if (r->fmt == 0U && (bm->Flags & BMF_RTG_ARGB32) && bm->bm_ARGB) {
            const ULONG *src = (const ULONG *)(uintptr_t)r->src_ptr;
            LONG sx0 = 0, cw = (LONG)r->w, dx0 = (LONG)r->x;
            if (dx0 < 0) { sx0 = -dx0; cw += dx0; dx0 = 0; }
            if (dx0 + cw > (LONG)bm->bm_Width) cw = (LONG)bm->bm_Width - dx0;
            if (cw > 0) {
                for (UWORD row = 0; row < r->h; row++) {
                    LONG dy = (LONG)r->y + (LONG)row;
                    if (dy < 0 || dy >= (LONG)bm->bm_Height) continue;
                    wb_memcpy(&bm->bm_ARGB[(ULONG)dy * bm->bm_Stride + (ULONG)dx0],
                              &src[(ULONG)row * r->w + (ULONG)sx0],
                              (size_t)cw * 4U);
                }
            }
        } else if (r->fmt == 1U && !(bm->Flags & BMF_RTG_ARGB32) && bm->Planes[0]) {
            const UBYTE *src = (const UBYTE *)(uintptr_t)r->src_ptr;
            ULONG depth = bm->Depth > 8U ? 8U : bm->Depth;
            for (UWORD row = 0; row < r->h; row++) {
                LONG dy = (LONG)r->y + (LONG)row;
                if (dy < 0 || dy >= (LONG)bm->Rows) continue;
                for (UWORD col = 0; col < r->w; col++) {
                    LONG dx = (LONG)r->x + (LONG)col;
                    if (dx < 0 || dx >= (LONG)bm->BytesPerRow * 8) continue;
                    UBYTE pen = src[(ULONG)row * r->w + col];
                    ULONG off = (ULONG)dy * bm->BytesPerRow + ((ULONG)dx >> 3);
                    UBYTE msk = (UBYTE)(0x80U >> ((ULONG)dx & 7U));
                    for (ULONG p = 0; p < depth; p++) {
                        if (!bm->Planes[p]) continue;
                        if (pen & (1U << p)) bm->Planes[p][off] |= msk;
                        else bm->Planes[p][off] &= (UBYTE)~msk;
                    }
                }
            }
        } else return -1;
        gfx_scene_recomposite_now();
        return 0;
    }
    case 6: { /* SCR_QUERY_STACK */
#ifdef PFS3_FREESTANDING
        sc_scr_info_t *out = (sc_scr_info_t *)a1;
        ULONG max_n = (ULONG)a2;
        if (!out || max_n == 0) return 0;
        extern struct Screen *gfx_get_front_screen_ptr(void);
        struct Screen *f = gfx_get_front_screen_ptr();
        if (!f) f = intuition_get_wb_screen();
        ULONG n = 0;
        for (struct Screen *s = f; s && n < max_n; s = s->NextScreen, n++) {
            wb_memset(&out[n], 0, sizeof(out[n]));
            for (int i = 1; i < MAX_SCENE_SCREENS; i++) if (g_scene_screens[i] == s) { out[n].handle = i; break; }
            out[n].left = s->LeftEdge; out[n].top = s->TopEdge;
            out[n].w = (UWORD)s->Width; out[n].h = (UWORD)s->Height;
            out[n].depth = s->BitMap[5]; out[n].z_order = (WORD)n;
            out[n].display_id = s->sc_DisplayID; out[n].mode_flags = s->sc_ModeFlags;
            if (s->Title) { wb_strncpy(out[n].title, (const char *)s->Title, 63); out[n].title[63] = '\0'; }
        }
        return (LONG)n;
#else
        (void)a1; (void)a2; return 0;
#endif
    }
    case 7: { /* AMIGA_GFX_SCR_POLL_EVENT: a1=out_ev*, a2=handle */
#ifdef PFS3_FREESTANDING
        sc_scr_ev_t *out = (sc_scr_ev_t *)a1;
        LONG h = (LONG)a2;
        if (!out || h <= 0 || h >= MAX_SCENE_SCREENS || !g_scene_screens[h]) return -1;
        sc_ev_ring_t *r = g_scene_evq[h];
        if (!r || r->cnt == 0) return 0;
        *out = r->q[r->h];
        r->h = (r->h + 1) % SC_EV_CAP;
        r->cnt--;
        return 1;
#else
        (void)a1; (void)a2; return -1;
#endif
    }
    case 8: { /* AMIGA_GFX_SCR_IS_FRONT: a1=handle */
#ifdef PFS3_FREESTANDING
        LONG h = (LONG)a1;
        if (h <= 0 || h >= MAX_SCENE_SCREENS || !g_scene_screens[h]) return 0;
        extern struct Screen *gfx_get_front_screen_ptr(void);
        return (g_scene_screens[h] == gfx_get_front_screen_ptr()) ? 1 : 0;
#else
        (void)a1; return 0;
#endif
    }
    case 20: { /* BOB_CREATE */
        const sc_bob_create_t *r = (const sc_bob_create_t *)a1;
        if (!r || r->w == 0 || r->h == 0) return -1;
        int idx = -1;
        for (int i = 0; i < MAX_SCENE_BOBS; i++) if (!g_scene_bobs[i].used) { idx = i; break; }
        if (idx < 0) return -1;
        struct Screen *s = scene_get_screen(r->screen_handle);
        scene_bob_slot_t *bs = &g_scene_bobs[idx];
        wb_memset(bs, 0, sizeof(*bs));
        bs->used = TRUE; bs->visible = TRUE; bs->z_order = r->z_order; bs->screen_handle = r->screen_handle;
        bs->rp = s ? &s->RastPort : NULL; bs->vp = s ? &s->ViewPort : NULL;
        if (bs->rp) scene_ensure_gels(bs->rp);
        UWORD ww = (UWORD)((r->w + 15U) / 16U);
        bs->vs.Width = (WORD)ww; bs->vs.Height = (WORD)r->h;
        bs->vs.Depth = (WORD)(r->depth ? r->depth : 32U);
        bs->vs.MeMask = (WORD)r->me_mask; bs->vs.HitMask = (WORD)r->hit_mask;
        bs->vs.Flags = (WORD)VSF_RTG_ARGB32;
        if (r->flags & 2U) bs->vs.Flags |= (WORD)VSF_ALPHA_BLEND;
        if (r->flags & 8U) bs->vs.Flags |= (WORD)SAVEBACK;
        bs->vs.VSBob = &bs->bob; bs->bob.BobVSprite = &bs->vs;
        ULONG npix = (ULONG)ww * 16U * (ULONG)r->h;
        bs->argb = (ULONG *)wb_zalloc(npix * 4U);
        bs->vs.ImageData = (WORD *)bs->argb;
        if (r->flags & 8U) bs->bob.SaveBuffer = (WORD *)wb_zalloc(npix * 4U);
        if (r->flags & 4U) {
            bs->bob.DBuffer = (struct DBufPacket *)wb_zalloc(sizeof(struct DBufPacket));
            if (bs->bob.DBuffer) bs->bob.DBuffer->BufBuffer = (WORD *)wb_zalloc(npix * 4U);
        }
        bs->vs.CollMask = (WORD *)wb_zalloc((ULONG)ww * (ULONG)r->h * 2U);
        bs->vs.BorderLine = (WORD *)wb_zalloc((ULONG)ww * 2U);
        bs->bob.ImageShadow = bs->vs.CollMask;
        if (bs->rp) AddBob(&bs->bob, bs->rp);
        return (LONG)idx;
    }
    case 21: { /* BOB_DESTROY */
        LONG h = (LONG)a1;
        if (h < 0 || h >= MAX_SCENE_BOBS || !g_scene_bobs[h].used) return -1;
        scene_bob_slot_t *bs = &g_scene_bobs[h];
        if (bs->rp) RemIBob(&bs->bob, bs->rp, bs->vp);
        if (bs->argb) wb_free(bs->argb);
        if (bs->bob.SaveBuffer) wb_free(bs->bob.SaveBuffer);
        if (bs->bob.DBuffer) { if (bs->bob.DBuffer->BufBuffer) wb_free(bs->bob.DBuffer->BufBuffer); wb_free(bs->bob.DBuffer); }
        if (bs->vs.CollMask) wb_free(bs->vs.CollMask);
        if (bs->vs.BorderLine) wb_free(bs->vs.BorderLine);
        wb_memset(bs, 0, sizeof(*bs));
        return 0;
    }
    case 22: { /* BOB_SET_PIXELS */
        LONG h = (LONG)a1;
        const ULONG *src = (const ULONG *)a2;
        if (h < 0 || h >= MAX_SCENE_BOBS || !g_scene_bobs[h].used || !src) return -1;
        scene_bob_slot_t *bs = &g_scene_bobs[h];
        wb_memcpy(bs->argb, src, (ULONG)bs->vs.Width * 16U * (ULONG)bs->vs.Height * 4U);
        InitMasks(&bs->vs);
        return 0;
    }
    case 23: { /* BOB_UPDATE */
        const sc_bob_update_t *r = (const sc_bob_update_t *)a1;
        if (!r || r->handle < 0 || r->handle >= MAX_SCENE_BOBS || !g_scene_bobs[r->handle].used) return -1;
        scene_bob_slot_t *bs = &g_scene_bobs[r->handle];
        bs->vs.X = r->x; bs->vs.Y = r->y; bs->z_order = r->z_order;
        bs->vs.MeMask = (WORD)r->me_mask; bs->vs.HitMask = (WORD)r->hit_mask;
        bs->visible = r->visible ? TRUE : FALSE;
        return 0;
    }
    case 24: { /* BOB_DRAW_ALL */
        LONG sh = (LONG)a1;
        struct Screen *s = scene_get_screen(sh);
        struct RastPort *rp = s ? &s->RastPort : NULL;
        struct ViewPort *vp = s ? &s->ViewPort : NULL;
        if (!rp) return -1;
        scene_ensure_gels(rp);
        for (int i = 0; i < MAX_SCENE_BOBS; i++) { g_scene_bobs[i].bob.Before = NULL; g_scene_bobs[i].bob.After = NULL; }
        int order[MAX_SCENE_BOBS]; int nb = 0;
        for (int i = 0; i < MAX_SCENE_BOBS; i++) {
            if (g_scene_bobs[i].used && g_scene_bobs[i].visible && g_scene_bobs[i].screen_handle == sh) order[nb++] = i;
        }
        for (int i = 0; i < nb - 1; i++)
            for (int j = i + 1; j < nb; j++)
                if (g_scene_bobs[order[j]].z_order < g_scene_bobs[order[i]].z_order) { int t = order[i]; order[i] = order[j]; order[j] = t; }
        g_scene_head_vs.NextVSprite = &g_scene_tail_vs;
        g_scene_tail_vs.PrevVSprite = &g_scene_head_vs;
        for (int i = 0; i < nb; i++) {
            struct VSprite *vs = &g_scene_bobs[order[i]].vs;
            struct VSprite *prev = g_scene_tail_vs.PrevVSprite;
            vs->PrevVSprite = prev; vs->NextVSprite = &g_scene_tail_vs;
            prev->NextVSprite = vs; g_scene_tail_vs.PrevVSprite = vs;
            if (i > 0) g_scene_bobs[order[i]].bob.After = &g_scene_bobs[order[i - 1]].bob;
        }
        if (nb > 0) { SortGList(rp); DrawGList(rp, vp); DoCollision(rp); }
        gfx_scene_recomposite_now();
        return (LONG)gels_get_last_collision_mask();
    }
    case 25: return (LONG)gels_get_last_collision_mask();
    default: return -1;
    }
}

ULONG gfx_scene_bob_buf_bytes(LONG handle) {
    if (handle < 0 || handle >= MAX_SCENE_BOBS || !g_scene_bobs[handle].used) return 0U;
    return (ULONG)g_scene_bobs[handle].vs.Width * 16U * (ULONG)g_scene_bobs[handle].vs.Height * 4U;
}
