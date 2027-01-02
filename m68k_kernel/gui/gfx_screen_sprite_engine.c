/* Clean-room Multi-Screen Mixed-Mode Z-Order Compositor, Enhanced Hardware
 * Sprite Engine (SimpleSprite + ExtSprite, ViewPort binding, AGA 16/32/64-px,
 * attached 16-color pairs, X/Y replication, Z-priority, pixel-accurate
 * collision), View/ViewPort/DBufInfo, and SYS_AMIGA_LVO op 40 scene engine.
 *
 * Placed in KS_SRCS (.text) to free .extrom space.
 * Pure C11: zero GNU attributes, zero VLAs, zero POSIX headers, zero 64-bit div/mod.
 */
#include "wb_port.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/view.h"
#include "graphics/gels.h"
#include "utility/tagitem.h"
#include "intuition/intuition.h"
#include "../gui/gfx_screen_sprite_engine.h"

/* External graphics_layers.c helpers */
extern struct BitMap *gfx_get_screen_bm(void);
extern struct ColorMap *gfx_get_global_cm(void);
extern void gfx_invalidate_rect(LONG x, LONG y, LONG w, LONG h);
extern void gfx_present_full(void);
extern void InitBitMap(struct BitMap *bm, LONG depth, LONG width, LONG height);

#ifdef PFS3_FREESTANDING
extern struct Screen *OpenScreenTagList(const struct NewScreen *ns, const struct TagItem *tags);
extern BOOL CloseScreen(struct Screen *s);
extern void ScreenDepth(struct Screen *scr, ULONG flags, APTR reserved);
extern void ScreenPosition(struct Screen *scr, ULONG flags, LONG x1, LONG y1, LONG x2, LONG y2);
extern void MoveScreen(struct Screen *scr, LONG dx, LONG dy);
extern void intuition_redraw_all(void);
extern struct Screen *intuition_get_wb_screen(void);
#endif

/* ==================== Screen List Head & Mode Classification ==================== */

#define MAX_SCREEN_STACK 16
#define MAX_SCENE_SCREENS 16
#define MAX_SCENE_BOBS 32
#define MAX_SPRITE_SLOTS 32
#define SPR_MAX_PIX_SAVE (128U * 128U)

static struct Screen **g_screen_head_ptr = NULL;
static struct View    *g_merged_view = NULL;
static struct View    *g_active_view = NULL;
static BOOL            g_multi_screen_rendered = FALSE;

void gfx_set_screen_list_head(struct Screen **head_ptr) {
    g_screen_head_ptr = head_ptr;
}

static struct Screen *get_front_screen(struct Screen *override_front) {
    if (override_front) return override_front;
    if (g_screen_head_ptr && *g_screen_head_ptr) return *g_screen_head_ptr;
    return NULL;
}

BOOL gfx_is_multi_screen_active(struct Screen *front_screen) {
    struct Screen *f = get_front_screen(front_screen);
    if (!f) return FALSE;
    if (f->NextScreen != NULL) return TRUE;
    if (f->TopEdge != 0 || f->LeftEdge != 0) return TRUE;
    if (f->sc_BitMapPtr && f->sc_BitMapPtr != gfx_get_screen_bm()) return TRUE;
    if (f->sc_ModeFlags & (SCR_MF_HAM6 | SCR_MF_HAM8 | SCR_MF_EHB)) return TRUE;
    return FALSE;
}

void gfx_screen_classify_mode(struct Screen *s, ULONG display_id, UWORD w, UWORD h, UWORD depth) {
    if (!s) return;
    ULONG mf = s->sc_ModeFlags & (SCR_MF_OWN_BITMAP | SCR_MF_OWN_COLORMAP);
    BOOL is_rtg = FALSE;
    if (depth >= 15U || (display_id & 0x50000000U) == 0x50000000U) {
        is_rtg = TRUE;
        mf |= SCR_MF_RTG;
    } else {
        if (display_id & V_HAM) {
            mf |= (depth >= 7U) ? SCR_MF_HAM8 : SCR_MF_HAM6;
        }
        if (display_id & V_EXTRA_HALFBRITE) {
            mf |= SCR_MF_EHB;
        }
        if (display_id & V_LACE) {
            mf |= SCR_MF_LACE;
        }
        if (display_id & V_SUPERHIRES) {
            mf |= SCR_MF_SUPERHIRES;
        } else if ((display_id & V_HIRES) || w >= 640U) {
            mf |= SCR_MF_HIRES;
        } else {
            mf |= SCR_MF_LORES;
        }
    }

    s->sc_DisplayID = display_id;
    s->sc_ModeFlags = mf;
    s->ViewPort.Modes = (UWORD)(display_id & 0xFFFFU);
    if (!is_rtg) {
        if (mf & SCR_MF_HIRES)      s->ViewPort.Modes |= V_HIRES;
        if (mf & SCR_MF_LACE)       s->ViewPort.Modes |= V_LACE;
        if (mf & SCR_MF_HAM6)       s->ViewPort.Modes |= V_HAM;
        if (mf & SCR_MF_HAM8)       s->ViewPort.Modes |= V_HAM;
        if (mf & SCR_MF_EHB)        s->ViewPort.Modes |= V_EXTRA_HALFBRITE;
        if (mf & SCR_MF_SUPERHIRES) s->ViewPort.Modes |= V_SUPERHIRES;
    }

    /* Classic aspect scaling for mixed-mode screens hosted on RTG framebuffer */
    if (is_rtg || (mf & SCR_MF_SUPERHIRES)) {
        s->sc_ScaleXNum = 1U; s->sc_ScaleXDen = 1U;
        s->sc_ScaleYNum = 1U; s->sc_ScaleYDen = 1U;
    } else if (mf & SCR_MF_LORES) {
        s->sc_ScaleXNum = 2U; s->sc_ScaleXDen = 1U;
        s->sc_ScaleYNum = (mf & SCR_MF_LACE) ? 1U : 2U;
        s->sc_ScaleYDen = 1U;
    } else {
        /* HiRes */
        s->sc_ScaleXNum = 1U; s->sc_ScaleXDen = 1U;
        s->sc_ScaleYNum = (mf & SCR_MF_LACE) ? 1U : 2U;
        s->sc_ScaleYDen = 1U;
    }
    (void)h;
}

struct BitMap *gfx_screen_alloc_backing(UWORD w, UWORD h, UWORD depth, ULONG mode_flags) {
    if (w == 0) w = 320U;
    if (h == 0) h = 200U;
    struct BitMap *bm = (struct BitMap *)wb_zalloc(sizeof(struct BitMap));
    if (!bm) return NULL;
    if ((mode_flags & SCR_MF_RTG) || depth >= 15U) {
        ULONG npix = (ULONG)w * (ULONG)h;
        bm->bm_ARGB = (ULONG *)wb_zalloc(npix * 4U);
        if (!bm->bm_ARGB) { wb_free(bm); return NULL; }
        bm->BytesPerRow = (UWORD)(w * 4U);
        bm->Rows = h;
        bm->Flags = BMF_RTG_ARGB32;
        bm->Depth = 32U;
        bm->bm_Width = w;
        bm->bm_Height = h;
        bm->bm_Stride = w;
        return bm;
    }
    if (depth == 0) depth = 4U;
    if (depth > 8U) depth = 8U;
    InitBitMap(bm, (LONG)depth, (LONG)w, (LONG)h);
    bm->bm_Width = w;
    bm->bm_Height = h;
    bm->bm_Stride = 0;
    bm->bm_ARGB = NULL;
    bm->Flags = 0;
    ULONG plane_sz = (ULONG)bm->BytesPerRow * (ULONG)h;
    for (UWORD p = 0; p < depth; p++) {
        bm->Planes[p] = (UBYTE *)wb_zalloc(plane_sz);
        if (!bm->Planes[p]) {
            gfx_screen_free_backing(bm);
            return NULL;
        }
    }
    return bm;
}

void gfx_screen_free_backing(struct BitMap *bm) {
    if (!bm) return;
    if (bm->Flags & BMF_RTG_ARGB32) {
        if (bm->bm_ARGB) { wb_free(bm->bm_ARGB); bm->bm_ARGB = NULL; }
    } else {
        for (int p = 0; p < 8; p++) {
            if (bm->Planes[p] && bm->Planes[p] != (UBYTE *)(uintptr_t)0xFFFFFFFFUL) {
                wb_free(bm->Planes[p]);
                bm->Planes[p] = NULL;
            }
        }
    }
    wb_free(bm);
}

/* ==================== Palette Helper ==================== */

static const ULONG g_default_spr_pal[16] = {
    0x00000000U, 0xFFFF4444U, 0xFF111111U, 0xFFFFEEAAU,
    0xFF44AAFFU, 0xFF44FF88U, 0xFFFFAA00U, 0xFFCCCCCCU,
    0xFF222244U, 0xFFAA44FFU, 0xFF00DDDDU, 0xFFFFFF44U,
    0xFFFF66CCU, 0xFF88FF44U, 0xFF6688FFU, 0xFFFFFFFFU,
};

static ULONG read_cm_color(const struct ColorMap *cm, ULONG idx) {
    if (cm && cm->ColorTable && idx < (ULONG)cm->Count) {
        return cm->ColorTable[idx] | 0xFF000000U;
    }
    if (idx < 16U) return g_default_spr_pal[idx] | 0xFF000000U;
    ULONG v = (idx * 29U) & 0xFFU;
    return 0xFF000000U | (v << 16) | (((v + 85U) & 0xFFU) << 8) | ((v + 170U) & 0xFFU);
}

static void build_planar_lut(ULONG lut[256], const struct ColorMap *cm, ULONG depth, BOOL ehb) {
    ULONG n = (depth >= 8U) ? 256U : (1UL << depth);
    for (ULONG i = 0; i < n; i++) {
        if (ehb && i >= 32U && i < 64U) {
            ULONG base = read_cm_color(cm, i - 32U);
            lut[i] = 0xFF000000U | ((base >> 1) & 0x007F7F7FU);
        } else {
            lut[i] = read_cm_color(cm, i);
        }
    }
    for (ULONG i = n; i < 256U; i++) lut[i] = 0xFF000000U;
}

static ULONG read_planar_pen_row(const struct BitMap *bm, ULONG depth, ULONG sy, ULONG sx) {
    ULONG byte_off = sy * (ULONG)bm->BytesPerRow + (sx >> 3);
    UBYTE mask = (UBYTE)(0x80U >> (sx & 7U));
    ULONG pen = 0;
    for (ULONG p = 0; p < depth; p++) {
        const UBYTE *pl = bm->Planes[p];
        uintptr_t pa = (uintptr_t)pl;
#ifdef PFS3_FREESTANDING
        if (pa >= 0x00001000UL && pa < 0xE0000000UL && (pl[byte_off] & mask)) {
#else
        if (pa >= 0x00001000UL && pl != (const UBYTE *)(uintptr_t)0xFFFFFFFFUL && (pl[byte_off] & mask)) {
#endif
            pen |= (1UL << p);
        }
    }
    return pen;
}

/* ==================== Scanline Mixed-Mode Screen Blitter ==================== */

static void blit_screen_to_dst(struct BitMap *dst_bm, const struct BitMap *src_bm,
                               const struct ColorMap *cm, ULONG mode_flags,
                               LONG dst_x, LONG dst_y, LONG rx_off, LONG ry_off,
                               LONG sx_num, LONG sx_den, LONG sy_num, LONG sy_den,
                               LONG max_vis_w, LONG max_vis_h,
                               LONG *out_vx, LONG *out_vy, LONG *out_vw, LONG *out_vh) {
    if (!dst_bm || !dst_bm->bm_ARGB || !src_bm) return;
    if (sx_num <= 0) sx_num = 1;
    if (sx_den <= 0) sx_den = 1;
    if (sy_num <= 0) sy_num = 1;
    if (sy_den <= 0) sy_den = 1;

    LONG dw = (LONG)dst_bm->bm_Width, dh = (LONG)dst_bm->bm_Height;
    ULONG dst_st = dst_bm->bm_Stride;
    BOOL is_rtg = ((src_bm->Flags & BMF_RTG_ARGB32) && src_bm->bm_ARGB) ? TRUE : FALSE;
    LONG sw = is_rtg ? (LONG)src_bm->bm_Width : (LONG)(src_bm->BytesPerRow * 8U);
    LONG sh = is_rtg ? (LONG)src_bm->bm_Height : (LONG)src_bm->Rows;
    if (max_vis_w > 0 && sw > max_vis_w) sw = max_vis_w;
    if (max_vis_h > 0 && sh > max_vis_h) sh = max_vis_h;

    /* Auto-fit scaling: if screen is larger than remaining destination, clamp without expanding */
    if (dst_x + (sw * sx_num) / sx_den > dw && (sw * 1) <= dw) {
        /* keep 1:1 if scaling overflows */
        if (sx_num > 1 && dst_x + sw <= dw) { sx_num = 1; sx_den = 1; }
    }
    if (dst_y + (sh * sy_num) / sy_den > dh && (sh * 1) <= dh) {
        if (sy_num > 1 && dst_y + sh <= dh) { sy_num = 1; sy_den = 1; }
    }

    LONG out_w = (sw * sx_num) / sx_den;
    LONG out_h = (sh * sy_num) / sy_den;
    LONG x0 = dst_x < 0 ? 0 : dst_x;
    LONG y0 = dst_y < 0 ? 0 : dst_y;
    LONG x1 = dst_x + out_w; if (x1 > dw) x1 = dw;
    LONG y1 = dst_y + out_h; if (y1 > dh) y1 = dh;
    if (out_vx) *out_vx = x0;
    if (out_vy) *out_vy = y0;
    if (out_vw) *out_vw = (x1 > x0) ? (x1 - x0) : 0;
    if (out_vh) *out_vh = (y1 > y0) ? (y1 - y0) : 0;
    if (x1 <= x0 || y1 <= y0) return;

    LONG src_w_lim = is_rtg ? (LONG)src_bm->bm_Width : (LONG)(src_bm->BytesPerRow * 8U);
    LONG src_h_lim = is_rtg ? (LONG)src_bm->bm_Height : (LONG)src_bm->Rows;

    if (is_rtg) {
        if (sx_num == sx_den && sy_num == sy_den) {
            LONG copy_w = x1 - x0;
            for (LONG py = y0; py < y1; py++) {
                LONG sy = ry_off + (py - dst_y);
                if (sy < 0 || sy >= src_h_lim) continue;
                LONG sx = rx_off + (x0 - dst_x);
                if (sx < 0) continue;
                LONG cw = copy_w;
                if (sx + cw > src_w_lim) cw = src_w_lim - sx;
                if (cw > 0) {
                    wb_memcpy(dst_bm->bm_ARGB + (ULONG)py * dst_st + (ULONG)x0,
                              src_bm->bm_ARGB + (ULONG)sy * src_bm->bm_Stride + (ULONG)sx,
                              (ULONG)cw * 4U);
                }
            }
        } else {
            for (LONG py = y0; py < y1; py++) {
                LONG sy = ry_off + ((py - dst_y) * sy_den) / sy_num;
                if (sy < 0 || sy >= src_h_lim) continue;
                ULONG *drow = dst_bm->bm_ARGB + (ULONG)py * dst_st;
                const ULONG *srow = src_bm->bm_ARGB + (ULONG)sy * src_bm->bm_Stride;
                for (LONG px = x0; px < x1; px++) {
                    LONG sx = rx_off + ((px - dst_x) * sx_den) / sx_num;
                    if (sx >= 0 && sx < src_w_lim) drow[px] = srow[sx];
                }
            }
        }
        return;
    }

    ULONG depth = src_bm->Depth;
    if (depth == 0) return;
    if (depth > 8U) depth = 8U;

    BOOL is_ham6 = (mode_flags & SCR_MF_HAM6) != 0;
    BOOL is_ham8 = (mode_flags & SCR_MF_HAM8) != 0;
    BOOL is_ehb  = (mode_flags & SCR_MF_EHB) != 0;

    if (is_ham6 || is_ham8) {
        ULONG bg0 = read_cm_color(cm, 0);
        for (LONG py = y0; py < y1; py++) {
            LONG sy = ry_off + ((py - dst_y) * sy_den) / sy_num;
            if (sy < 0 || sy >= src_h_lim) continue;
            ULONG *drow = dst_bm->bm_ARGB + (ULONG)py * dst_st;
            ULONG cur_r = (bg0 >> 16) & 0xFFU;
            ULONG cur_g = (bg0 >> 8)  & 0xFFU;
            ULONG cur_b = bg0 & 0xFFU;
            LONG last_sx = -1;
            /* Pre-walk from 0..rx_off if scrolled horizontally */
            for (LONG pre = 0; pre < rx_off && pre < src_w_lim; pre++) {
                ULONG p = read_planar_pen_row(src_bm, depth, (ULONG)sy, (ULONG)pre);
                if (is_ham6) {
                    ULONG ctrl = (p >> 4) & 3U, val = p & 0x0FU;
                    if (ctrl == 0U) { ULONG c = read_cm_color(cm, val); cur_r = (c>>16)&255U; cur_g = (c>>8)&255U; cur_b = c&255U; }
                    else if (ctrl == 1U) cur_b = (val << 4) | val;
                    else if (ctrl == 2U) cur_r = (val << 4) | val;
                    else                 cur_g = (val << 4) | val;
                } else {
                    ULONG ctrl = (p >> 6) & 3U, val = p & 0x3FU;
                    if (ctrl == 0U) { ULONG c = read_cm_color(cm, val); cur_r = (c>>16)&255U; cur_g = (c>>8)&255U; cur_b = c&255U; }
                    else if (ctrl == 1U) cur_b = (val << 2) | (val >> 4);
                    else if (ctrl == 2U) cur_r = (val << 2) | (val >> 4);
                    else                 cur_g = (val << 2) | (val >> 4);
                }
            }
            for (LONG px = x0; px < x1; px++) {
                LONG sx = rx_off + ((px - dst_x) * sx_den) / sx_num;
                if (sx < 0 || sx >= src_w_lim) continue;
                if (sx != last_sx) {
                    last_sx = sx;
                    ULONG p = read_planar_pen_row(src_bm, depth, (ULONG)sy, (ULONG)sx);
                    if (is_ham6) {
                        ULONG ctrl = (p >> 4) & 3U, val = p & 0x0FU;
                        if (ctrl == 0U) { ULONG c = read_cm_color(cm, val); cur_r = (c>>16)&255U; cur_g = (c>>8)&255U; cur_b = c&255U; }
                        else if (ctrl == 1U) cur_b = (val << 4) | val;
                        else if (ctrl == 2U) cur_r = (val << 4) | val;
                        else                 cur_g = (val << 4) | val;
                    } else {
                        ULONG ctrl = (p >> 6) & 3U, val = p & 0x3FU;
                        if (ctrl == 0U) { ULONG c = read_cm_color(cm, val); cur_r = (c>>16)&255U; cur_g = (c>>8)&255U; cur_b = c&255U; }
                        else if (ctrl == 1U) cur_b = (val << 2) | (val >> 4);
                        else if (ctrl == 2U) cur_r = (val << 2) | (val >> 4);
                        else                 cur_g = (val << 2) | (val >> 4);
                    }
                }
                drow[px] = 0xFF000000U | (cur_r << 16) | (cur_g << 8) | cur_b;
            }
        }
        return;
    }

    ULONG lut[256];
    build_planar_lut(lut, cm, depth, is_ehb);
    for (LONG py = y0; py < y1; py++) {
        LONG sy = ry_off + ((py - dst_y) * sy_den) / sy_num;
        if (sy < 0 || sy >= src_h_lim) continue;
        ULONG *drow = dst_bm->bm_ARGB + (ULONG)py * dst_st;
        if (sx_num == 2 && sx_den == 1 && rx_off == 0) {
            for (LONG px = x0; px < x1; px++) {
                LONG sx = (px - dst_x) >> 1;
                if (sx >= 0 && sx < src_w_lim) {
                    drow[px] = lut[read_planar_pen_row(src_bm, depth, (ULONG)sy, (ULONG)sx) & 0xFFU];
                }
            }
        } else {
            for (LONG px = x0; px < x1; px++) {
                LONG sx = rx_off + ((px - dst_x) * sx_den) / sx_num;
                if (sx >= 0 && sx < src_w_lim) {
                    drow[px] = lut[read_planar_pen_row(src_bm, depth, (ULONG)sy, (ULONG)sx) & 0xFFU];
                }
            }
        }
    }
}

BOOL gfx_composite_active_multiscreen(struct BitMap *dst_bm) {
    if (!g_screen_head_ptr || !gfx_is_multi_screen_active(*g_screen_head_ptr)) return FALSE;
    gfx_composite_screens_zorder(dst_bm, *g_screen_head_ptr);
    return TRUE;
}

void gfx_composite_screens_zorder(struct BitMap *dst_bm, struct Screen *front_screen) {
    if (!dst_bm || !dst_bm->bm_ARGB) return;
    struct Screen *front = get_front_screen(front_screen);
    if (!front) { g_multi_screen_rendered = FALSE; return; }

    struct Screen *stack[MAX_SCREEN_STACK];
    int count = 0;
    for (struct Screen *s = front; s && count < MAX_SCREEN_STACK; s = s->NextScreen) {
        s->sc_ZOrder = (WORD)count;
        stack[count++] = s;
    }

    /* Fast single-screen Workbench path: zero overhead copy */
    if (count == 1 && front->sc_BitMapPtr == dst_bm &&
        front->LeftEdge == 0 && front->TopEdge == 0 &&
        !(front->sc_ModeFlags & (SCR_MF_HAM6 | SCR_MF_HAM8 | SCR_MF_EHB))) {
        g_multi_screen_rendered = FALSE;
        return;
    }

    g_multi_screen_rendered = TRUE;
    LONG dw = (LONG)dst_bm->bm_Width, dh = (LONG)dst_bm->bm_Height;
    ULONG dst_st = dst_bm->bm_Stride;
    BOOL dst_has_base_screen = FALSE;
    for (int idx = 0; idx < count; idx++) {
        struct BitMap *sbm = stack[idx]->RastPort.BitMap ? stack[idx]->RastPort.BitMap : stack[idx]->sc_BitMapPtr;
        if (sbm == dst_bm && stack[idx]->LeftEdge == 0 && stack[idx]->TopEdge == 0) {
            dst_has_base_screen = TRUE;
            break;
        }
    }
    /* Clear backing display to black only when no base screen already renders directly into dst_bm */
    if (!dst_has_base_screen) {
        for (LONG y = 0; y < dh; y++) {
            ULONG *row = dst_bm->bm_ARGB + (ULONG)y * dst_st;
            for (LONG x = 0; x < dw; x++) row[x] = 0xFF000000U;
        }
    }

    /* Composite strictly back-to-front */
    for (int idx = count - 1; idx >= 0; idx--) {
        struct Screen *s = stack[idx];
        struct BitMap *sbm = s->RastPort.BitMap ? s->RastPort.BitMap : s->sc_BitMapPtr;
        if (!sbm) continue;
        const struct ColorMap *cm = s->ViewPort.ColorMap ? s->ViewPort.ColorMap :
                                    (s->RastPort.ColorMap ? s->RastPort.ColorMap : gfx_get_global_cm());
        LONG rx = 0, ry = 0;
        if (s->ViewPort.RasInfo) {
            const struct RasInfo *ri = (const struct RasInfo *)s->ViewPort.RasInfo;
            if (ri->BitMap) sbm = ri->BitMap;
            rx = (LONG)ri->RxOffset;
            ry = (LONG)ri->RyOffset;
        }
        LONG dx = (LONG)s->LeftEdge;
        LONG dy = (LONG)s->TopEdge;
        LONG sxn = s->sc_ScaleXNum ? (LONG)s->sc_ScaleXNum : 1;
        LONG sxd = s->sc_ScaleXDen ? (LONG)s->sc_ScaleXDen : 1;
        LONG syn = s->sc_ScaleYNum ? (LONG)s->sc_ScaleYNum : 1;
        LONG syd = s->sc_ScaleYDen ? (LONG)s->sc_ScaleYDen : 1;

        /* Skip self-blit if this screen IS dst_bm at (0,0) (pixels already drawn!) */
        if (sbm == dst_bm && dx == 0 && dy == 0 && rx == 0 && ry == 0) {
            gfx_composite_viewport_sprites(dst_bm, &s->ViewPort,
                                           0, 0, dw, dh, 1, 1, 1, 1);
            continue;
        }

        /* Classic Amiga 2-px copper separator bar when dragged down over a screen behind */
        if (dy > 0 && idx < count - 1) {
            LONG bar_x0 = dx < 0 ? 0 : dx;
            LONG bar_w = ((LONG)s->Width * sxn) / sxd;
            if (bar_w <= 0) bar_w = dw;
            LONG bar_x1 = bar_x0 + bar_w;
            if (bar_x1 > dw) bar_x1 = dw;
            if (dy - 2 >= 0 && dy - 2 < dh) {
                ULONG *r0 = dst_bm->bm_ARGB + (ULONG)(dy - 2) * dst_st;
                for (LONG px = bar_x0; px < bar_x1; px++) r0[px] = 0xFF101018U;
            }
            if (dy - 1 >= 0 && dy - 1 < dh) {
                ULONG *r1 = dst_bm->bm_ARGB + (ULONG)(dy - 1) * dst_st;
                for (LONG px = bar_x0; px < bar_x1; px++) r1[px] = 0xFF000000U;
            }
        }

        LONG vx = 0, vy = 0, vw = 0, vh = 0;
        blit_screen_to_dst(dst_bm, sbm, cm, s->sc_ModeFlags,
                           dx, dy, rx, ry, sxn, sxd, syn, syd,
                           (LONG)s->Width, (LONG)s->Height,
                           &vx, &vy, &vw, &vh);

        /* Composite ViewPort-bound sprites in screen Z-order (occluded by front screens!) */
        if (vw > 0 && vh > 0) {
            gfx_composite_viewport_sprites(dst_bm, &s->ViewPort,
                                           vx, vy, vw, vh, sxn, sxd, syn, syd);
        }
    }
    gfx_invalidate_rect(0, 0, dw, dh);
}

/* ==================== Enhanced Hardware Sprite Engine ==================== */

typedef struct sprite_slot {
    BOOL             used;
    BOOL             active;
    BOOL             attached;
    WORD             attached_partner;
    WORD             num;
    WORD             z_priority;
    WORD             x, y;
    UWORD            w, h;
    UWORD            word_width;   /* 1=16px, 2=32px, 4=64px AGA */
    UBYTE            depth;        /* 2=4-col, 4=16-col attached, 32=RTG ARGB */
    UBYTE            x_rep, y_rep; /* 1, 2, or 4 */
    struct ViewPort *vp;           /* NULL = global overlay sprite */
    UWORD           *data;
    UBYTE           *raw_indices;  /* optional pen index cache (0..15) for dynamic ColorMap */
    ULONG           *argb;         /* decoded ARGB pixel cache (w * h) */
    ULONG            palette[16];
    BOOL             saved;
    WORD             save_x, save_y;
    UWORD            save_w, save_h;
    ULONG           *save_buf;
} sprite_slot_t;

typedef struct spr_data_hdr {
    ULONG  magic;       /* 'SPRD' */
    UWORD  w, h;
    UBYTE  depth;
    UBYTE  word_width;
    UBYTE  x_rep, y_rep;
    UBYTE  attached;
    UBYTE  pad;
    ULONG *argb;
    UBYTE *raw_indices;
} spr_data_hdr_t;

static ULONG         g_sprite_mask = 0;
static sprite_slot_t g_sprites[MAX_SPRITE_SLOTS];
static ULONG         g_spr_coll_mask = 0; /* bits 0..7: spr-spr, bits 8..15: spr-playfield */
static BOOL          g_spr_prev_dirty = FALSE;
static LONG          g_spr_px0 = 0, g_spr_py0 = 0, g_spr_px1 = 0, g_spr_py1 = 0;

static void spr_load_vp_palette(sprite_slot_t *sl, const struct ViewPort *vp) {
    const struct ColorMap *cm = (vp && vp->ColorMap) ? vp->ColorMap : gfx_get_global_cm();
    if (cm && cm->ColorTable && cm->Count >= 32U) {
        if (sl->attached || sl->depth == 4U) {
            sl->palette[0] = 0x00000000U;
            for (int i = 1; i < 16; i++) sl->palette[i] = cm->ColorTable[16 + i] | 0xFF000000U;
        } else {
            ULONG base = 16U + (ULONG)(((sl->num >= 0 && sl->num < 8) ? (sl->num >> 1) : 0) * 4);
            sl->palette[0] = 0x00000000U;
            sl->palette[1] = cm->ColorTable[base + 1U] | 0xFF000000U;
            sl->palette[2] = cm->ColorTable[base + 2U] | 0xFF000000U;
            sl->palette[3] = cm->ColorTable[base + 3U] | 0xFF000000U;
            for (int i = 4; i < 16; i++) sl->palette[i] = g_default_spr_pal[i];
        }
    } else {
        wb_memcpy(sl->palette, g_default_spr_pal, sizeof(sl->palette));
    }
}

static void spr_rebuild_argb_from_indices(sprite_slot_t *sl) {
    if (!sl || !sl->raw_indices || !sl->w || !sl->h) return;
    ULONG npix = (ULONG)sl->w * (ULONG)sl->h;
    if (!sl->argb) sl->argb = (ULONG *)wb_zalloc(npix * 4U);
    if (!sl->argb) return;
    for (ULONG i = 0; i < npix; i++) {
        UBYTE ci = sl->raw_indices[i] & 0x0FU;
        sl->argb[i] = ci ? (sl->palette[ci] | 0xFF000000U) : 0x00000000U;
    }
}

static void spr_decode_classic_aga(sprite_slot_t *sl, const UWORD *words, UWORD word_w,
                                   const UWORD *odd_words) {
    if (!sl || !words) return;
    if (word_w != 1U && word_w != 2U && word_w != 4U) word_w = 1U;
    UWORD w = (UWORD)(word_w * 16U);
    UWORD h = sl->h ? sl->h : 16U;
    if (h > 128U) h = 128U;
    sl->w = w;
    sl->h = h;
    sl->word_width = word_w;
    sl->depth = odd_words ? 4U : 2U;
    ULONG npix = (ULONG)w * (ULONG)h;
    if (sl->raw_indices) { wb_free(sl->raw_indices); sl->raw_indices = NULL; }
    if (sl->argb) { wb_free(sl->argb); sl->argb = NULL; }
    sl->raw_indices = (UBYTE *)wb_zalloc(npix);
    sl->argb = (ULONG *)wb_zalloc(npix * 4U);
    if (!sl->raw_indices || !sl->argb) return;

    ULONG hdr_words = (ULONG)word_w * 2U;
    ULONG row_words = (ULONG)word_w * 2U;
    for (UWORD row = 0; row < h; row++) {
        for (UWORD wi = 0; wi < word_w; wi++) {
            UWORD p0 = words[hdr_words + (ULONG)row * row_words + wi];
            UWORD p1 = words[hdr_words + (ULONG)row * row_words + word_w + wi];
            UWORD p2 = odd_words ? odd_words[hdr_words + (ULONG)row * row_words + wi] : 0U;
            UWORD p3 = odd_words ? odd_words[hdr_words + (ULONG)row * row_words + word_w + wi] : 0U;
            for (UWORD b = 0; b < 16U; b++) {
                UWORD bit = (UWORD)(0x8000U >> b);
                UBYTE ci = (UBYTE)(((p0 & bit) ? 1U : 0U) |
                                   ((p1 & bit) ? 2U : 0U) |
                                   ((p2 & bit) ? 4U : 0U) |
                                   ((p3 & bit) ? 8U : 0U));
                ULONG idx = (ULONG)row * w + (ULONG)wi * 16U + b;
                sl->raw_indices[idx] = ci;
                sl->argb[idx] = ci ? (sl->palette[ci] | 0xFF000000U) : 0x00000000U;
            }
        }
    }
}

static BOOL spr_pixel_opaque(const sprite_slot_t *sl, LONG lx, LONG ly) {
    if (!sl || !sl->argb) return FALSE;
    LONG rx = sl->x_rep ? (LONG)sl->x_rep : 1;
    LONG ry = sl->y_rep ? (LONG)sl->y_rep : 1;
    LONG sx = (rx == 1) ? lx : (lx / rx);
    LONG sy = (ry == 1) ? ly : (ly / ry);
    if (sx < 0 || sy < 0 || sx >= (LONG)sl->w || sy >= (LONG)sl->h) return FALSE;
    return ((sl->argb[(ULONG)sy * sl->w + (ULONG)sx] >> 24) & 0xFFU) > 0U;
}

static void spr_check_pair_collision(int ia, int ib) {
    const sprite_slot_t *a = &g_sprites[ia];
    const sprite_slot_t *b = &g_sprites[ib];
    if (!a->used || !a->active || !a->argb || !b->used || !b->active || !b->argb) return;
    if (a->attached && a->attached_partner == ib) return;
    if (a->vp != b->vp) return;
    LONG arx = a->x_rep ? (LONG)a->x_rep : 1;
    LONG ary = a->y_rep ? (LONG)a->y_rep : 1;
    LONG brx = b->x_rep ? (LONG)b->x_rep : 1;
    LONG bry = b->y_rep ? (LONG)b->y_rep : 1;
    LONG aw = (LONG)a->w * arx;
    LONG ah = (LONG)a->h * ary;
    LONG bw = (LONG)b->w * brx;
    LONG bh = (LONG)b->h * bry;
    LONG ix0 = a->x > b->x ? a->x : b->x;
    LONG iy0 = a->y > b->y ? a->y : b->y;
    LONG ix1 = (a->x + aw) < (b->x + bw) ? (a->x + aw) : (b->x + bw);
    LONG iy1 = (a->y + ah) < (b->y + bh) ? (a->y + ah) : (b->y + bh);
    if (ix1 <= ix0 || iy1 <= iy0) return;

    if (arx == 1 && ary == 1 && brx == 1 && bry == 1) {
        /* Fast 1:1 collision path: zero divisions */
        for (LONG y = iy0; y < iy1; y++) {
            const ULONG *arow = a->argb + (ULONG)(y - a->y) * a->w + (ULONG)(ix0 - a->x);
            const ULONG *brow = b->argb + (ULONG)(y - b->y) * b->w + (ULONG)(ix0 - b->x);
            LONG span = ix1 - ix0;
            for (LONG c = 0; c < span; c++) {
                if ((arow[c] & 0xFF000000U) && (brow[c] & 0xFF000000U)) {
                    g_spr_coll_mask |= (1UL << (ia & 7));
                    g_spr_coll_mask |= (1UL << (ib & 7));
                    return;
                }
            }
        }
        return;
    }

    for (LONG y = iy0; y < iy1; y++) {
        for (LONG x = ix0; x < ix1; x++) {
            if (spr_pixel_opaque(a, x - a->x, y - a->y) &&
                spr_pixel_opaque(b, x - b->x, y - b->y)) {
                g_spr_coll_mask |= (1UL << (ia & 7));
                g_spr_coll_mask |= (1UL << (ib & 7));
                return;
            }
        }
    }
}

static void spr_composite_one(struct BitMap *dst_bm, sprite_slot_t *sl,
                              LONG clip_x0, LONG clip_y0, LONG clip_x1, LONG clip_y1,
                              LONG off_x, LONG off_y,
                              LONG sx_num, LONG sx_den, LONG sy_num, LONG sy_den,
                              BOOL save_under) {
    if (!dst_bm || !dst_bm->bm_ARGB || !sl || !sl->argb || !sl->w || !sl->h) return;
    if (sx_num <= 0) sx_num = 1;
    if (sx_den <= 0) sx_den = 1;
    if (sy_num <= 0) sy_num = 1;
    if (sy_den <= 0) sy_den = 1;

    LONG xr = sl->x_rep ? (LONG)sl->x_rep : 1;
    LONG yr = sl->y_rep ? (LONG)sl->y_rep : 1;
    LONG draw_x = off_x + ((LONG)sl->x * sx_num) / sx_den;
    LONG draw_y = off_y + ((LONG)sl->y * sy_num) / sy_den;
    LONG draw_w = ((LONG)sl->w * xr * sx_num) / sx_den;
    LONG draw_h = ((LONG)sl->h * yr * sy_num) / sy_den;

    LONG x0 = draw_x < clip_x0 ? clip_x0 : draw_x;
    LONG y0 = draw_y < clip_y0 ? clip_y0 : draw_y;
    LONG x1 = draw_x + draw_w; if (x1 > clip_x1) x1 = clip_x1;
    LONG y1 = draw_y + draw_h; if (y1 > clip_y1) y1 = clip_y1;
    if (x1 <= x0 || y1 <= y0) return;

    UWORD cw = (UWORD)(x1 - x0), ch = (UWORD)(y1 - y0);
    ULONG need = (ULONG)cw * (ULONG)ch;
    if (save_under && need <= SPR_MAX_PIX_SAVE) {
        if (!sl->save_buf) sl->save_buf = (ULONG *)wb_malloc(need * 4U);
        else if (need > (ULONG)sl->save_w * (ULONG)sl->save_h) {
            wb_free(sl->save_buf);
            sl->save_buf = (ULONG *)wb_malloc(need * 4U);
        }
        if (sl->save_buf) {
            sl->save_x = (WORD)x0; sl->save_y = (WORD)y0;
            sl->save_w = cw; sl->save_h = ch;
            sl->saved = TRUE;
        }
    }

    ULONG st = dst_bm->bm_Stride;
    ULONG bg_sample = dst_bm->bm_ARGB[(ULONG)clip_y0 * st + (ULONG)clip_x0] & 0x00FFFFFFU;
    BOOL pf_hit = FALSE;
    BOOL is_1to1 = (sx_num == sx_den && sy_num == sy_den && xr == 1 && yr == 1);

    if (is_1to1) {
        LONG sx0 = x0 - draw_x;
        LONG sy0 = y0 - draw_y;
        for (LONG r = 0; r < (LONG)ch; r++) {
            ULONG *drow = dst_bm->bm_ARGB + (ULONG)(y0 + r) * st + (ULONG)x0;
            if (sl->saved && sl->save_buf) {
                wb_memcpy(sl->save_buf + (ULONG)r * cw, drow, (ULONG)cw * 4U);
            }
            const ULONG *srow = sl->argb + (ULONG)(sy0 + r) * sl->w + (ULONG)sx0;
            for (LONG c = 0; c < (LONG)cw; c++) {
                ULONG sp = srow[c];
                ULONG a = sp >> 24;
                if (a == 0U) continue;
                if (!pf_hit && (drow[c] & 0x00FFFFFFU) != bg_sample) {
                    pf_hit = TRUE;
                    g_spr_coll_mask |= (1UL << (8 + (sl->num & 7)));
                }
                if (a == 255U) {
                    drow[c] = sp;
                } else {
                    ULONG dp = drow[c];
                    ULONG inv = 256U - a;
                    ULONG cr = (((sp >> 16) & 255U) * a + ((dp >> 16) & 255U) * inv) >> 8;
                    ULONG cg = (((sp >> 8)  & 255U) * a + ((dp >> 8)  & 255U) * inv) >> 8;
                    ULONG cb = ((sp & 255U)         * a + (dp & 255U)         * inv) >> 8;
                    drow[c] = 0xFF000000U | (cr << 16) | (cg << 8) | cb;
                }
            }
        }
        return;
    }

    /* Scaled path: 16.16 fixed-point stepping (zero per-pixel divisions) */
    ULONG u_step = (draw_w > 0) ? ((((ULONG)sl->w << 16) + (ULONG)draw_w - 1U) / (ULONG)draw_w) : 0U;
    ULONG v_step = (draw_h > 0) ? ((((ULONG)sl->h << 16) + (ULONG)draw_h - 1U) / (ULONG)draw_h) : 0U;
    ULONG u_start = (ULONG)(x0 - draw_x) * u_step;
    ULONG v_cur   = (ULONG)(y0 - draw_y) * v_step;
    ULONG max_sx  = (ULONG)sl->w - 1U;
    ULONG max_sy  = (ULONG)sl->h - 1U;

    for (LONG r = 0; r < (LONG)ch; r++) {
        ULONG sy = v_cur >> 16;
        if (sy > max_sy) sy = max_sy;
        v_cur += v_step;
        ULONG *drow = dst_bm->bm_ARGB + (ULONG)(y0 + r) * st + (ULONG)x0;
        if (sl->saved && sl->save_buf) {
            wb_memcpy(sl->save_buf + (ULONG)r * cw, drow, (ULONG)cw * 4U);
        }
        const ULONG *pix = sl->argb + sy * sl->w;
        ULONG u_cur = u_start;
        for (LONG c = 0; c < (LONG)cw; c++) {
            ULONG sx = u_cur >> 16;
            if (sx > max_sx) sx = max_sx;
            u_cur += u_step;
            ULONG sp = pix[sx];
            ULONG a = sp >> 24;
            if (a == 0U) continue;
            if (!pf_hit && (drow[c] & 0x00FFFFFFU) != bg_sample) {
                pf_hit = TRUE;
                g_spr_coll_mask |= (1UL << (8 + (sl->num & 7)));
            }
            if (a == 255U) {
                drow[c] = sp;
            } else {
                ULONG dp = drow[c];
                ULONG inv = 256U - a;
                ULONG cr = (((sp >> 16) & 255U) * a + ((dp >> 16) & 255U) * inv) >> 8;
                ULONG cg = (((sp >> 8)  & 255U) * a + ((dp >> 8)  & 255U) * inv) >> 8;
                ULONG cb = ((sp & 255U)         * a + (dp & 255U)         * inv) >> 8;
                drow[c] = 0xFF000000U | (cr << 16) | (cg << 8) | cb;
            }
        }
    }
}

static int spr_collect_sorted(int out[MAX_SPRITE_SLOTS], const struct ViewPort *vp_filter, BOOL match_vp) {
    int n = 0;
    for (int i = 0; i < MAX_SPRITE_SLOTS; i++) {
        sprite_slot_t *sl = &g_sprites[i];
        if (!sl->used || !sl->active || !sl->argb) continue;
        if (match_vp && sl->vp != vp_filter) continue;
        out[n++] = i;
    }
    /* Sort ascending by z_priority so highest priority draws last (on top) */
    for (int i = 0; i < n - 1; i++) {
        for (int j = i + 1; j < n; j++) {
            if (g_sprites[out[j]].z_priority < g_sprites[out[i]].z_priority) {
                int t = out[i]; out[i] = out[j]; out[j] = t;
            }
        }
    }
    return n;
}

void gfx_composite_viewport_sprites(struct BitMap *dst_bm, const struct ViewPort *vp,
                                    LONG dst_x, LONG dst_y, LONG vis_w, LONG vis_h,
                                    LONG sx_num, LONG sx_den, LONG sy_num, LONG sy_den) {
    if (!dst_bm || !dst_bm->bm_ARGB || !vp || vis_w <= 0 || vis_h <= 0) return;
    int order[MAX_SPRITE_SLOTS];
    int n = spr_collect_sorted(order, vp, TRUE);
    for (int i = 0; i < n; i++) {
        for (int j = i + 1; j < n; j++) spr_check_pair_collision(order[i], order[j]);
    }
    for (int i = 0; i < n; i++) {
        spr_composite_one(dst_bm, &g_sprites[order[i]],
                          dst_x, dst_y, dst_x + vis_w, dst_y + vis_h,
                          dst_x, dst_y, sx_num, sx_den, sy_num, sy_den, FALSE);
    }
}

BOOL gfx_has_active_sprites(void) {
    for (int i = 0; i < MAX_SPRITE_SLOTS; i++) {
        if (g_sprites[i].used && g_sprites[i].active && g_sprites[i].argb) return TRUE;
    }
    return FALSE;
}

void gfx_composite_sprites_before_present(struct BitMap *scr_bm) {
    if (!scr_bm || !scr_bm->bm_ARGB) return;
    for (int i = 0; i < MAX_SPRITE_SLOTS; i++) g_sprites[i].saved = FALSE;
    LONG sw = (LONG)scr_bm->bm_Width, sh = (LONG)scr_bm->bm_Height;
    int order[MAX_SPRITE_SLOTS];
    /* When multi-screen Z-order composited ViewPort sprites already, only overlay global (vp==NULL) sprites */
    int n = spr_collect_sorted(order, NULL, g_multi_screen_rendered);
    for (int i = 0; i < n; i++) {
        for (int j = i + 1; j < n; j++) spr_check_pair_collision(order[i], order[j]);
    }
    for (int i = 0; i < n; i++) {
        spr_composite_one(scr_bm, &g_sprites[order[i]],
                          0, 0, sw, sh, 0, 0, 1, 1, 1, 1, TRUE);
    }
}

BOOL gfx_get_sprite_dirty_bounds(LONG *x0, LONG *y0, LONG *x1, LONG *y1) {
    BOOL has = g_spr_prev_dirty;
    LONG ux0 = g_spr_px0, uy0 = g_spr_py0, ux1 = g_spr_px1, uy1 = g_spr_py1;
    BOOL cur_has = FALSE;
    LONG cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
    for (int i = 0; i < MAX_SPRITE_SLOTS; i++) {
        sprite_slot_t *sl = &g_sprites[i];
        if (!sl->saved) continue;
        LONG sx0 = (LONG)sl->save_x, sy0 = (LONG)sl->save_y;
        LONG sx1 = sx0 + (LONG)sl->save_w, sy1 = sy0 + (LONG)sl->save_h;
        if (!cur_has) { cur_has = TRUE; cx0 = sx0; cy0 = sy0; cx1 = sx1; cy1 = sy1; }
        else {
            if (sx0 < cx0) cx0 = sx0;
            if (sy0 < cy0) cy0 = sy0;
            if (sx1 > cx1) cx1 = sx1;
            if (sy1 > cy1) cy1 = sy1;
        }
        if (!has) { has = TRUE; ux0 = sx0; uy0 = sy0; ux1 = sx1; uy1 = sy1; }
        else {
            if (sx0 < ux0) ux0 = sx0;
            if (sy0 < uy0) uy0 = sy0;
            if (sx1 > ux1) ux1 = sx1;
            if (sy1 > uy1) uy1 = sy1;
        }
    }
    g_spr_prev_dirty = cur_has;
    g_spr_px0 = cx0; g_spr_py0 = cy0; g_spr_px1 = cx1; g_spr_py1 = cy1;
    if (has && x0 && y0 && x1 && y1) {
        *x0 = ux0; *y0 = uy0; *x1 = ux1; *y1 = uy1;
    }
    return has;
}

void gfx_restore_sprites_after_present(struct BitMap *scr_bm) {
    if (!scr_bm || !scr_bm->bm_ARGB) return;
    ULONG st = scr_bm->bm_Stride;
    for (int i = MAX_SPRITE_SLOTS - 1; i >= 0; i--) {
        sprite_slot_t *sl = &g_sprites[i];
        if (!sl->saved || !sl->save_buf) continue;
        for (UWORD r = 0; r < sl->save_h; r++) {
            ULONG *drow = scr_bm->bm_ARGB + (ULONG)(sl->save_y + r) * st + (ULONG)sl->save_x;
            const ULONG *srow = sl->save_buf + (ULONG)r * sl->save_w;
            wb_memcpy(drow, srow, (ULONG)sl->save_w * 4U);
        }
        sl->saved = FALSE;
    }
}

ULONG gfx_sprite_peek_collisions(void) { return g_spr_coll_mask; }

ULONG gfx_sprite_get_collisions(void) {
    ULONG v = g_spr_coll_mask;
    g_spr_coll_mask = 0;
    return v;
}

void gfx_sprite_set_zpriority(WORD num, WORD zpri) {
    if (num >= 0 && num < MAX_SPRITE_SLOTS && g_sprites[num].used) {
        g_sprites[num].z_priority = zpri;
    }
}

void gfx_sprite_set_viewport(WORD num, struct ViewPort *vp) {
    if (num >= 0 && num < MAX_SPRITE_SLOTS && g_sprites[num].used) {
        g_sprites[num].vp = vp;
        spr_load_vp_palette(&g_sprites[num], vp);
        spr_rebuild_argb_from_indices(&g_sprites[num]);
    }
}

void gfx_sprite_reset_all(void) {
    for (int i = 0; i < MAX_SPRITE_SLOTS; i++) {
        if (g_sprites[i].argb) wb_free(g_sprites[i].argb);
        if (g_sprites[i].raw_indices) wb_free(g_sprites[i].raw_indices);
        if (g_sprites[i].save_buf) wb_free(g_sprites[i].save_buf);
        wb_memset(&g_sprites[i], 0, sizeof(sprite_slot_t));
    }
    g_sprite_mask = 0;
    g_spr_coll_mask = 0;
    g_spr_prev_dirty = FALSE;
}

static void spr_write_num(APTR sprite, WORD num) {
    if (!sprite) return;
    UBYTE *b = (UBYTE *)sprite;
    b[10] = (UBYTE)(((UWORD)num >> 8) & 0xFFU);
    b[11] = (UBYTE)((UWORD)num & 0xFFU);
}

static void spr_init_slot(sprite_slot_t *sl, WORD num) {
    if (sl->argb) { wb_free(sl->argb); sl->argb = NULL; }
    if (sl->raw_indices) { wb_free(sl->raw_indices); sl->raw_indices = NULL; }
    if (sl->save_buf) { wb_free(sl->save_buf); sl->save_buf = NULL; }
    wb_memset(sl, 0, sizeof(*sl));
    sl->used = TRUE;
    sl->num = num;
    sl->attached_partner = -1;
    sl->z_priority = (num < 8) ? (WORD)(7 - num) : (WORD)(8 + num);
    sl->word_width = 1U;
    sl->x_rep = 1U;
    sl->y_rep = 1U;
    wb_memcpy(sl->palette, g_default_spr_pal, sizeof(sl->palette));
}

WORD GetSprite(APTR sprite, WORD num) {
    WORD picked = -1;
    if (num >= 0 && num < 8) {
        ULONG bit = 1U << (ULONG)num;
        if (g_sprite_mask & bit) return -1;
        g_sprite_mask |= bit;
        picked = num;
    } else if (num >= 8 && num < MAX_SPRITE_SLOTS) {
        if (g_sprites[num].used) return -1;
        picked = num;
    } else {
        for (WORD i = 7; i >= 1; i--) {
            ULONG bit = 1U << (ULONG)i;
            if (!(g_sprite_mask & bit)) { g_sprite_mask |= bit; picked = i; break; }
        }
        if (picked < 0) {
            for (WORD i = 8; i < MAX_SPRITE_SLOTS; i++) {
                if (!g_sprites[i].used) { picked = i; break; }
            }
        }
    }
    if (picked < 0) return -1;
    spr_init_slot(&g_sprites[picked], picked);
    spr_write_num(sprite, picked);
    return picked;
}

void FreeSprite(WORD num) {
    if (num < 0 || num >= MAX_SPRITE_SLOTS) return;
    sprite_slot_t *sl = &g_sprites[num];
    if (sl->attached && sl->attached_partner >= 0 && sl->attached_partner < MAX_SPRITE_SLOTS) {
        WORD partner = sl->attached_partner;
        sl->attached = FALSE;
        sl->attached_partner = -1;
        sprite_slot_t *ps = &g_sprites[partner];
        ps->attached = FALSE;
        ps->attached_partner = -1;
        FreeSprite(partner);
    }
    if (num < 8) g_sprite_mask &= ~(1U << (ULONG)num);
    if (sl->argb) { wb_free(sl->argb); sl->argb = NULL; }
    if (sl->raw_indices) { wb_free(sl->raw_indices); sl->raw_indices = NULL; }
    if (sl->save_buf) { wb_free(sl->save_buf); sl->save_buf = NULL; }
    sl->used = FALSE;
    sl->active = FALSE;
    sl->vp = NULL;
}

void ChangeSprite(struct ViewPort *vp, APTR sprite, APTR newData) {
    if (!sprite || !newData) return;
    const UBYTE *b = (const UBYTE *)sprite;
    WORD num = (WORD)(((UWORD)b[10] << 8) | b[11]);
    UWORD h  = (UWORD)(((UWORD)b[4] << 8) | b[5]);
    if (num < 0 || num >= MAX_SPRITE_SLOTS || !g_sprites[num].used) return;
    sprite_slot_t *sl = &g_sprites[num];
    if (vp) sl->vp = vp;
    sl->h = h ? h : 16U;
    sl->data = (UWORD *)newData;
    const spr_data_hdr_t *dh = (const spr_data_hdr_t *)newData;
    if (dh->magic == 0x53505244U && dh->argb && dh->w && dh->h) {
        ULONG npix = (ULONG)dh->w * (ULONG)dh->h;
        if (sl->argb) wb_free(sl->argb);
        if (sl->raw_indices) { wb_free(sl->raw_indices); sl->raw_indices = NULL; }
        sl->argb = (ULONG *)wb_malloc(npix * 4U);
        if (dh->raw_indices) {
            sl->raw_indices = (UBYTE *)wb_malloc(npix);
            if (sl->raw_indices) wb_memcpy(sl->raw_indices, dh->raw_indices, npix);
        }
        sl->w = dh->w;
        sl->h = dh->h;
        sl->depth = dh->depth;
        sl->word_width = dh->word_width ? dh->word_width : 1U;
        sl->x_rep = dh->x_rep ? dh->x_rep : 1U;
        sl->y_rep = dh->y_rep ? dh->y_rep : 1U;
        if (dh->attached) sl->attached = TRUE;
        spr_load_vp_palette(sl, sl->vp);
        if (sl->raw_indices && dh->depth <= 4U) {
            spr_rebuild_argb_from_indices(sl);
        } else if (sl->argb) {
            wb_memcpy(sl->argb, dh->argb, npix * 4U);
        }
        sl->active = (sl->argb != NULL);
    } else {
        const UWORD *odd_words = NULL;
        if (sl->attached && sl->attached_partner >= 0 && sl->attached_partner < MAX_SPRITE_SLOTS &&
            g_sprites[sl->attached_partner].data) {
            odd_words = g_sprites[sl->attached_partner].data;
        }
        spr_load_vp_palette(sl, sl->vp);
        spr_decode_classic_aga(sl, (const UWORD *)newData, sl->word_width ? sl->word_width : 1U, odd_words);
        sl->active = (sl->argb != NULL);
    }
}

void MoveSprite(struct ViewPort *vp, APTR sprite, WORD x, WORD y) {
    if (!sprite) return;
    UBYTE *b = (UBYTE *)sprite;
    WORD num = (WORD)(((UWORD)b[10] << 8) | b[11]);
    b[6] = (UBYTE)(((UWORD)x >> 8) & 0xFFU); b[7] = (UBYTE)((UWORD)x & 0xFFU);
    b[8] = (UBYTE)(((UWORD)y >> 8) & 0xFFU); b[9] = (UBYTE)((UWORD)y & 0xFFU);
    if (num >= 0 && num < MAX_SPRITE_SLOTS && g_sprites[num].used) {
        sprite_slot_t *sl = &g_sprites[num];
        if (vp && sl->vp != vp) {
            sl->vp = vp;
            spr_load_vp_palette(sl, vp);
            if (sl->raw_indices && sl->depth <= 4U) spr_rebuild_argb_from_indices(sl);
        }
        sl->x = x;
        sl->y = y;
    }
}

APTR AllocSpriteDataA(const struct BitMap *bm, const struct TagItem *tags) {
    spr_data_hdr_t *dh = (spr_data_hdr_t *)wb_zalloc(sizeof(*dh));
    if (!dh) return NULL;
    dh->magic = 0x53505244U;
    UWORD req_w = (UWORD)GetTagData(SPRITEA_Width, 0U, (struct TagItem *)tags);
    UWORD req_h = (UWORD)GetTagData(SPRITEA_OutputHeight, 0U, (struct TagItem *)tags);
    ULONG xrep  = GetTagData(SPRITEA_XReplication, 1U, (struct TagItem *)tags);
    ULONG yrep  = GetTagData(SPRITEA_YReplication, 1U, (struct TagItem *)tags);
    BOOL  att   = GetTagData(SPRITEA_Attached, 0U, (struct TagItem *)tags) ? TRUE : FALSE;
    if (xrep != 1U && xrep != 2U && xrep != 4U) xrep = 1U;
    if (yrep != 1U && yrep != 2U && yrep != 4U) yrep = 1U;
    dh->x_rep = (UBYTE)xrep;
    dh->y_rep = (UBYTE)yrep;
    dh->attached = att ? 1U : 0U;

    if (!bm) {
        dh->w = req_w ? req_w : 16U;
        dh->h = req_h ? req_h : 16U;
        dh->word_width = (UWORD)((dh->w + 15U) / 16U);
        dh->depth = att ? 4U : 2U;
        return dh;
    }
    BOOL is_rtg = ((bm->Flags & BMF_RTG_ARGB32) && bm->bm_ARGB) ? TRUE : FALSE;
    UWORD w = req_w ? req_w : (is_rtg ? (UWORD)bm->bm_Width : (UWORD)(bm->BytesPerRow * 8U));
    UWORD h = req_h ? req_h : (is_rtg ? (UWORD)bm->bm_Height : (UWORD)bm->Rows);
    if (w > 128U) w = 128U;
    if (h > 128U) h = 128U;
    dh->w = w; dh->h = h;
    dh->word_width = (UWORD)((w + 15U) / 16U);
    if (dh->word_width != 1U && dh->word_width != 2U && dh->word_width != 4U) dh->word_width = 1U;
    dh->depth = is_rtg ? 32U : (att ? 4U : (UBYTE)(bm->Depth ? bm->Depth : 2U));

    ULONG npix = (ULONG)w * (ULONG)h;
    if (npix > 0U) {
        dh->argb = (ULONG *)wb_zalloc(npix * 4U);
        if (!is_rtg) dh->raw_indices = (UBYTE *)wb_zalloc(npix);
        if (dh->argb) {
            UWORD sw = is_rtg ? (UWORD)bm->bm_Width : (UWORD)(bm->BytesPerRow * 8U);
            UWORD sh = is_rtg ? (UWORD)bm->bm_Height : (UWORD)bm->Rows;
            for (UWORD r = 0; r < h; r++) {
                if (r >= sh) break;
                for (UWORD c = 0; c < w; c++) {
                    if (c >= sw) break;
                    ULONG idx = (ULONG)r * w + c;
                    if (is_rtg) {
                        dh->argb[idx] = bm->bm_ARGB[(ULONG)r * bm->bm_Stride + c];
                    } else {
                        ULONG pen = read_planar_pen_row(bm, dh->depth > 8U ? 8U : dh->depth, r, c);
                        if (dh->raw_indices) dh->raw_indices[idx] = (UBYTE)(pen & 0x0FU);
                        dh->argb[idx] = pen ? g_default_spr_pal[pen & 15U] : 0U;
                    }
                }
            }
        }
    }
    return dh;
}

void FreeSpriteData(APTR sp) {
    if (!sp) return;
    spr_data_hdr_t *dh = (spr_data_hdr_t *)sp;
    if (dh->magic == 0x53505244U) {
        if (dh->argb) wb_free(dh->argb);
        if (dh->raw_indices) wb_free(dh->raw_indices);
        dh->magic = 0;
    }
    wb_free(sp);
}

LONG GetExtSpriteA(APTR ss, const struct TagItem *tags) {
    LONG req_num = (LONG)GetTagData(GSTAG_SPRITE_NUM, (ULONG)-1L, (struct TagItem *)tags);
    BOOL want_att  = GetTagData(GSTAG_ATTACHED, 0U, (struct TagItem *)tags) ? TRUE : FALSE;
    BOOL want_soft = GetTagData(GSTAG_SOFTSPRITE, 0U, (struct TagItem *)tags) ? TRUE : FALSE;

    if (want_att) {
        WORD start = (req_num >= 0 && (req_num & 1) == 0 && req_num + 1 < MAX_SPRITE_SLOTS)
                     ? (WORD)req_num : (want_soft ? 8 : 0);
        WORD end = (req_num >= 0) ? (WORD)(start + 2) : (want_soft ? MAX_SPRITE_SLOTS : 8);
        for (WORD pair = start; pair + 1 < end; pair += 2) {
            if (pair < 8 && (g_sprite_mask & (3UL << (ULONG)pair))) continue;
            if (g_sprites[pair].used || g_sprites[pair + 1].used) continue;
            if (pair < 8) g_sprite_mask |= (3UL << (ULONG)pair);
            spr_init_slot(&g_sprites[pair], pair);
            spr_init_slot(&g_sprites[pair + 1], (WORD)(pair + 1));
            g_sprites[pair].attached = TRUE;
            g_sprites[pair].attached_partner = (WORD)(pair + 1);
            g_sprites[pair].depth = 4U;
            g_sprites[pair + 1].attached = TRUE;
            g_sprites[pair + 1].attached_partner = pair;
            g_sprites[pair + 1].depth = 4U;
            spr_write_num(ss, pair);
            return (LONG)pair;
        }
        return -1L;
    }

    if (want_soft && req_num < 0) {
        for (WORD i = 8; i < MAX_SPRITE_SLOTS; i++) {
            if (!g_sprites[i].used) {
                spr_init_slot(&g_sprites[i], i);
                spr_write_num(ss, i);
                return (LONG)i;
            }
        }
        return -1L;
    }

    return (LONG)GetSprite(ss, (WORD)req_num);
}

ULONG ChangeExtSpriteA(struct ViewPort *vp, APTR oldsp, APTR newsp, const struct TagItem *tags) {
    (void)tags;
    if (!oldsp || !newsp) return 0;
    ChangeSprite(vp, oldsp, newsp);
    return 1;
}

/* ==================== View / ViewPort / DBufInfo ==================== */

ULONG MakeVPort(APTR view, struct ViewPort *vp) {
    if (!vp) return 1U;
    if (view) {
        struct View *v = (struct View *)view;
        /* Ensure vp is linked in v->ViewPort list (avoid duplicate) */
        BOOL found = FALSE;
        for (struct ViewPort *p = v->ViewPort; p; p = p->Next) {
            if (p == vp) { found = TRUE; break; }
        }
        if (!found) {
            vp->Next = v->ViewPort;
            v->ViewPort = vp;
        }
        vp->Modes |= (UWORD)(v->Modes & (V_HIRES | V_LACE | V_HAM | V_EXTRA_HALFBRITE | V_SUPERHIRES));
    }
    return 0U; /* MVP_OK */
}

ULONG MrgCop(APTR view) {
    g_merged_view = (struct View *)view;
    return 0U; /* MCOP_OK */
}

void LoadView(APTR view) {
    g_active_view = (struct View *)view;
#ifdef PFS3_FREESTANDING
    extern void gfx_sync_view_to_chipset(APTR view);
    gfx_sync_view_to_chipset(view);
#endif
    if (!view) return;
    struct View *v = (struct View *)view;
    struct BitMap *dst = gfx_get_screen_bm();
    if (!dst || !dst->bm_ARGB || !v->ViewPort) return;

    struct ViewPort *stack[MAX_SCREEN_STACK];
    int n = 0;
    for (struct ViewPort *vp = v->ViewPort; vp && n < MAX_SCREEN_STACK; vp = vp->Next) {
        stack[n++] = vp;
    }
    for (int i = n - 1; i >= 0; i--) {
        struct ViewPort *vp = stack[i];
        if (!vp->RasInfo) continue;
        struct RasInfo *ri = (struct RasInfo *)vp->RasInfo;
        if (!ri->BitMap) continue;
        ULONG mf = 0;
        if (vp->Modes & V_HAM) mf |= (ri->BitMap->Depth >= 7U) ? SCR_MF_HAM8 : SCR_MF_HAM6;
        if (vp->Modes & V_EXTRA_HALFBRITE) mf |= SCR_MF_EHB;
        LONG vx = 0, vy = 0, vw = 0, vh = 0;
        blit_screen_to_dst(dst, ri->BitMap, vp->ColorMap, mf,
                           (LONG)v->DxOffset + (LONG)vp->DxOffset,
                           (LONG)v->DyOffset + (LONG)vp->DyOffset,
                           (LONG)ri->RxOffset, (LONG)ri->RyOffset,
                           1, 1, 1, 1,
                           (LONG)vp->DWidth, (LONG)vp->DHeight,
                           &vx, &vy, &vw, &vh);
        if (vw > 0 && vh > 0) {
            gfx_composite_viewport_sprites(dst, vp, vx, vy, vw, vh, 1, 1, 1, 1);
        }
    }
    gfx_invalidate_rect(0, 0, (LONG)dst->bm_Width, (LONG)dst->bm_Height);
    gfx_present_full();
}

void ScrollVPort(struct ViewPort *vp) {
    if (!vp) return;
    if (g_active_view) {
        LoadView(g_active_view);
    } else if (g_screen_head_ptr && *g_screen_head_ptr) {
        struct BitMap *dst = gfx_get_screen_bm();
        if (dst) {
            gfx_composite_screens_zorder(dst, *g_screen_head_ptr);
            gfx_present_full();
        }
    }
}

ULONG VideoControl(struct ColorMap *cm, struct TagItem *tags) {
    (void)cm; (void)tags;
    return 0U;
}

APTR AllocDBufInfo(struct ViewPort *vp) {
    struct DBufInfo *dbi = (struct DBufInfo *)wb_zalloc(sizeof(struct DBufInfo));
    if (dbi) {
        dbi->dbi_UserData1 = (APTR)vp;
        dbi->dbi_MatchLong = 0x44425546U; /* 'DBUF' */
    }
    return dbi;
}

void FreeDBufInfo(APTR dbi) {
    if (dbi) wb_free(dbi);
}

void ChangeVPBitMap(struct ViewPort *vp, struct BitMap *bm, APTR dbi) {
    if (!vp || !bm) return;
    if (vp->RasInfo) {
        ((struct RasInfo *)vp->RasInfo)->BitMap = bm;
    }
    if (dbi) {
        struct DBufInfo *d = (struct DBufInfo *)dbi;
        d->dbi_Count1++;
        d->dbi_Count2++;
    }
    /* Keep owning Screen in sync if found */
    if (g_screen_head_ptr && *g_screen_head_ptr) {
        for (struct Screen *s = *g_screen_head_ptr; s; s = s->NextScreen) {
            if (&s->ViewPort == vp) {
                s->sc_BitMapPtr = bm;
                s->RastPort.BitMap = bm;
                break;
            }
        }
        gfx_composite_screens_zorder(gfx_get_screen_bm(), *g_screen_head_ptr);
        gfx_present_full();
    } else if (g_active_view) {
        LoadView(g_active_view);
    }
}

struct View *gfx_get_active_view(void) { return g_active_view ? g_active_view : g_merged_view; }

/* ==================== Sprite Scene Subops (10..15) for SYS_AMIGA_LVO op 40 ==================== */
typedef struct sc_spr_alloc_s { WORD req_num; UWORD w, h, depth; ULONG flags; LONG screen_handle; } sc_spr_alloc_s_t;
typedef struct sc_spr_pix_s   { LONG slot; UWORD fmt, has_pal; ULONG src_ptr, pal16_ptr; } sc_spr_pix_s_t;
typedef struct sc_spr_mov_s   { LONG slot; WORD x, y, z_priority; UBYTE x_rep, y_rep; LONG screen_handle; } sc_spr_mov_s_t;

LONG gfx_sprite_scene_op(LONG subop, IPTR a1, IPTR a2, IPTR a3) {
    switch (subop) {
    case 10: { /* SPR_ALLOC */
        const sc_spr_alloc_s_t *r = (const sc_spr_alloc_s_t *)a1;
        if (!r) return -1;
        struct TagItem tags[4]; int t = 0;
        tags[t].ti_Tag = GSTAG_SPRITE_NUM; tags[t].ti_Data = (IPTR)(LONG)r->req_num; t++;
        if (r->flags & 1U) { tags[t].ti_Tag = GSTAG_ATTACHED; tags[t].ti_Data = 1; t++; }
        if (r->flags & 2U) { tags[t].ti_Tag = GSTAG_SOFTSPRITE; tags[t].ti_Data = 1; t++; }
        tags[t].ti_Tag = TAG_DONE; tags[t].ti_Data = 0;
        UBYTE ss[12]; wb_memset(ss, 0, sizeof(ss));
        LONG slot = GetExtSpriteA(ss, tags);
        if (slot < 0) return -1;
        sprite_slot_t *sl = &g_sprites[slot];
        sl->w = r->w ? r->w : 16U; sl->h = r->h ? r->h : 16U;
        if (sl->w > 128U) sl->w = 128U;
        if (sl->h > 128U) sl->h = 128U;
        sl->word_width = (UWORD)((sl->w + 15U) / 16U);
        sl->depth = (UBYTE)(r->depth ? r->depth : 32U);
        if (a3) { sl->vp = (struct ViewPort *)a3; spr_load_vp_palette(sl, sl->vp); }
        return slot;
    }
    case 11: FreeSprite((WORD)a1); return 0;
    case 12: { /* SPR_SET_PIXELS */
        const sc_spr_pix_s_t *r = (const sc_spr_pix_s_t *)a1;
        if (!r || !r->src_ptr || r->slot < 0 || r->slot >= MAX_SPRITE_SLOTS || !g_sprites[r->slot].used) return -1;
        sprite_slot_t *sl = &g_sprites[r->slot];
        if (r->has_pal && r->pal16_ptr) wb_memcpy(sl->palette, (const void *)(uintptr_t)r->pal16_ptr, sizeof(sl->palette));
        ULONG npix = (ULONG)sl->w * (ULONG)sl->h;
        if (!sl->argb) sl->argb = (ULONG *)wb_zalloc(npix * 4U);
        if (!sl->argb) return -1;
        if (r->fmt == 0U) {
            wb_memcpy(sl->argb, (const void *)(uintptr_t)r->src_ptr, npix * 4U);
        } else {
            if (!sl->raw_indices) sl->raw_indices = (UBYTE *)wb_zalloc(npix);
            const UBYTE *src = (const UBYTE *)(uintptr_t)r->src_ptr;
            for (ULONG i = 0; i < npix; i++) {
                UBYTE ci = src[i] & 0x0FU;
                if (sl->raw_indices) sl->raw_indices[i] = ci;
                sl->argb[i] = ci ? (sl->palette[ci] | 0xFF000000U) : 0U;
            }
        }
        sl->active = TRUE;
        return 0;
    }
    case 13: { /* SPR_MOVE */
        const sc_spr_mov_s_t *r = (const sc_spr_mov_s_t *)a1;
        if (!r || r->slot < 0 || r->slot >= MAX_SPRITE_SLOTS || !g_sprites[r->slot].used) return -1;
        sprite_slot_t *sl = &g_sprites[r->slot];
        sl->x = r->x; sl->y = r->y; sl->z_priority = r->z_priority;
        if (r->x_rep == 1U || r->x_rep == 2U || r->x_rep == 4U) sl->x_rep = r->x_rep;
        if (r->y_rep == 1U || r->y_rep == 2U || r->y_rep == 4U) sl->y_rep = r->y_rep;
        if (r->screen_handle >= 0) {
            sl->vp = (struct ViewPort *)a3;
            spr_load_vp_palette(sl, sl->vp);
            if (sl->raw_indices && sl->depth <= 4U) spr_rebuild_argb_from_indices(sl);
        }
        return 0;
    }
    case 14: return (LONG)(a1 ? gfx_sprite_get_collisions() : gfx_sprite_peek_collisions());
    case 15: {
        LONG slot = (LONG)a1;
        if (slot < 0 || slot >= MAX_SPRITE_SLOTS || !g_sprites[slot].used) return -1;
        g_sprites[slot].active = a2 ? TRUE : FALSE;
        return 0;
    }
    default: return -1;
    }
}

ULONG gfx_scene_spr_buf_bytes(LONG slot, UWORD fmt) {
    if (slot < 0 || slot >= MAX_SPRITE_SLOTS || !g_sprites[slot].used) return 0U;
    return (ULONG)g_sprites[slot].w * (ULONG)g_sprites[slot].h * (fmt == 0U ? 4U : 1U);
}

void gfx_scene_recomposite_now(void) {
#ifdef PFS3_FREESTANDING
    gfx_composite_screens_zorder(gfx_get_screen_bm(), get_front_screen(NULL));
    gfx_present_full();
#endif
}

struct Screen *gfx_get_front_screen_ptr(void) {
    return get_front_screen(NULL);
}
