/* Clean-room System Toolbar & Window-Attached Menu Chrome Engine.
 * Supports 4-edge docked icon/tile toolbars (TOP, BOTTOM, LEFT, RIGHT) with
 * user-defined tile dimensions (12..96 px), ARGB32 / struct Image / built-in
 * GlowIcon graphics, separators, toggle/checked/disabled states, tooltips,
 * and menu-equivalent IDCMP_MENUPICK dispatch, plus fixed window-attached menus.
 *
 * Pure C11: zero __attribute__, zero VLAs, zero 64-bit div/mod.
 * Links into .text on m68k (and directly into host tests).
 */
#include "wb_port.h"
#include "intuition/intuition.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "utility/tagitem.h"
#include "libraries/toolbar.h"
#include "libraries/ribbon.h"

#define TB_SEP_EXTENT 7

typedef struct tb_tile_entry {
    BOOL  used;
    UWORD tile_id;
    UWORD menu_code;
    UWORD flags;
    UWORD gfx_type;
    APTR  gfx_data;
    UWORD gfx_w;
    UWORD gfx_h;
    ULONG accent_argb;
    char  label[24];
    char  tooltip[64];
} tb_tile_entry_t;

typedef struct tb_strip {
    ULONG magic;
    ULONG dock_edge;
    WORD  tile_w;
    WORD  tile_h;
    WORD  pad;
    WORD  gap;
    ULONG flags;
    ULONG bg_argb;
    BOOL  has_bg;
    BOOL  visible;
    struct Window *owner_win;
    int   tile_cnt;
    tb_tile_entry_t tiles[TB_MAX_TILES];
} tb_strip_t;

#define TB_STRIP_MAGIC 0x54425331U /* "TBS1" */

/* Active interactive state */
static struct Window *g_tb_press_win = NULL;
static ULONG          g_tb_press_edge = 0;
static int            g_tb_press_idx = -1;

static struct Window *g_tb_hover_win = NULL;
static ULONG          g_tb_hover_edge = 0;
static int            g_tb_hover_idx = -1;

#ifndef PFS3_FREESTANDING
static win_tb_host_event_fn     g_host_ev_sink = NULL;
static win_tb_host_menu_open_fn g_host_menu_sink = NULL;

void win_tb_set_host_event_sink(win_tb_host_event_fn ev_fn, win_tb_host_menu_open_fn menu_fn) {
    g_host_ev_sink = ev_fn;
    g_host_menu_sink = menu_fn;
}
#endif

static tb_strip_t *tb_validate(APTR p) {
    tb_strip_t *s = (tb_strip_t *)p;
    if (!s || s->magic != TB_STRIP_MAGIC) return NULL;
    return s;
}

static WORD tb_clamp_dim(LONG v, WORD def_v) {
    if (v <= 0) return def_v;
    if (v < TB_MIN_TILE_DIM) return TB_MIN_TILE_DIM;
    if (v > TB_MAX_TILE_DIM) return TB_MAX_TILE_DIM;
    return (WORD)v;
}

static IPTR tb_tag_get(const struct TagItem *tags, Tag id, IPTR def_val) {
    if (!tags) return def_val;
    const struct TagItem *t = tags;
    int guard = 0;
    while (guard++ < 128 && t->ti_Tag != TAG_DONE) {
        if (t->ti_Tag == TAG_MORE) {
            t = (const struct TagItem *)(uintptr_t)t->ti_Data;
            if (!t) break;
            continue;
        }
        if (t->ti_Tag == TAG_SKIP) { t += (1 + (int)t->ti_Data); continue; }
        if (t->ti_Tag == id) return t->ti_Data;
        t++;
    }
    return def_val;
}

static BOOL tb_tag_has(const struct TagItem *tags, Tag id, IPTR *out_val) {
    if (!tags) return FALSE;
    const struct TagItem *t = tags;
    int guard = 0;
    while (guard++ < 128 && t->ti_Tag != TAG_DONE) {
        if (t->ti_Tag == TAG_MORE) {
            t = (const struct TagItem *)(uintptr_t)t->ti_Data;
            if (!t) break;
            continue;
        }
        if (t->ti_Tag == TAG_SKIP) { t += (1 + (int)t->ti_Data); continue; }
        if (t->ti_Tag == id) {
            if (out_val) *out_val = t->ti_Data;
            return TRUE;
        }
        t++;
    }
    return FALSE;
}

static void tb_bevel_cols(ULONG bg, ULONG *out_hi, ULONG *out_sh) {
#ifdef PFS3_FREESTANDING
    intuition_theme_bevel_colors(bg, out_hi, out_sh);
#else
    if (out_hi) *out_hi = gfx_argb_shade(bg, 48);
    if (out_sh) *out_sh = gfx_argb_shade(bg, -64);
#endif
}

static ULONG tb_contrast_fg(ULONG bg) {
    return (gfx_argb_luma(bg) < 128) ? 0xFFFFFFFFU : 0xFF141820U;
}

void win_tb_post_event(struct Window *win, ULONG cls, UWORD code, UWORD qual) {
    if (!win) return;
#ifdef PFS3_FREESTANDING
    intuition_post_msg(win, cls, code, qual, NULL);
#else
    if (g_host_ev_sink) g_host_ev_sink(win, cls, code, qual);
#endif
}

void win_tb_sync_menu_check(struct Window *win, UWORD menu_code) {
    if (!win || !win->MenuStrip || menu_code == MENUNULL) return;
    ULONG mn = MENUNUM(menu_code);
    ULONG itn = ITEMNUM(menu_code);
    ULONG sbn = SUBNUM(menu_code);
    struct Menu *m = win->MenuStrip;
    for (ULONG i = 0; i < mn && m; i++) m = m->NextMenu;
    if (!m) return;
    struct MenuItem *it = m->FirstItem;
    for (ULONG i = 0; i < itn && it; i++) it = it->NextItem;
    if (!it) return;
    struct MenuItem *list = m->FirstItem;
    if (sbn != NOSUB) {
        list = it->SubItem;
        it = it->SubItem;
        for (ULONG i = 0; i < sbn && it; i++) it = it->NextItem;
        if (!it) return;
    }
    if (it->Flags & CHECKIT) {
        if (it->Flags & MENUTOGGLE) {
            it->Flags ^= CHECKED;
        } else if (it->MutualExclude) {
            ULONG idx = 0;
            for (struct MenuItem *o = list; o; o = o->NextItem, idx++) {
                if (it->MutualExclude & (1UL << idx)) o->Flags &= ~CHECKED;
            }
            it->Flags |= CHECKED;
        }
    }
}

static void tb_ensure_base_borders(struct Window *win) {
    if (!win) return;
    if (win->Flags & WFLG_BORDERLESS) {
        win->BaseBorderLeft = 0;
        win->BaseBorderTop = 0;
        win->BaseBorderRight = 0;
        win->BaseBorderBottom = 0;
        return;
    }
    if (win->BaseBorderTop == 0 && win->BaseBorderLeft == 0) {
        win->BaseBorderLeft = 4;
        win->BaseBorderTop = 20;
        win->BaseBorderRight = (WORD)((win->Flags & (WFLG_SIZEGADGET | WFLG_VSCROLL)) ? 18 : 4);
        win->BaseBorderBottom = (WORD)((win->Flags & (WFLG_SIZEGADGET | WFLG_HSCROLL)) ? 16 : 4);
    }
}

static WORD tb_strip_thickness(const tb_strip_t *s) {
    if (!s || !s->visible) return 0;
    if (s->dock_edge == TB_DOCK_TOP || s->dock_edge == TB_DOCK_BOTTOM) {
        return (WORD)(s->tile_h + s->pad * 2);
    }
    return (WORD)(s->tile_w + s->pad * 2);
}

static WORD tb_edge_thickness(APTR p) {
    if (!p) return 0;
    if (win_rb_is_ribbon(p)) return win_rb_thickness(p);
    tb_strip_t *s = tb_validate(p);
    return (s && s->visible) ? tb_strip_thickness(s) : 0;
}

void win_chrome_recalc_borders(struct Window *win) {
    if (!win) return;
    tb_ensure_base_borders(win);
    LONG bl = win->BaseBorderLeft;
    LONG bt = win->BaseBorderTop;
    LONG br = win->BaseBorderRight;
    LONG bb = win->BaseBorderBottom;

    if (win->WinMenuEnabled && win->MenuStrip) bt += TB_MENUBAR_H;
    bt += tb_edge_thickness(win->WinToolbars[TB_DOCK_TOP]);
    bb += tb_edge_thickness(win->WinToolbars[TB_DOCK_BOTTOM]);
    bl += tb_edge_thickness(win->WinToolbars[TB_DOCK_LEFT]);
    br += tb_edge_thickness(win->WinToolbars[TB_DOCK_RIGHT]);

    if (bl > 127) bl = 127;
    if (bt > 127) bt = 127;
    if (br > 127) br = 127;
    if (bb > 127) bb = 127;
    win->BorderLeft   = (BYTE)bl;
    win->BorderTop    = (BYTE)bt;
    win->BorderRight  = (BYTE)br;
    win->BorderBottom = (BYTE)bb;
    win->GZZWidth  = (WORD)((win->Width > bl + br) ? (win->Width - bl - br) : 0);
    win->GZZHeight = (WORD)((win->Height > bt + bb) ? (win->Height - bt - bb) : 0);
    win->NeedsRedraw = TRUE;
}

BOOL win_chrome_get_rect(struct Window *win, ULONG dock_edge,
                         LONG *ox, LONG *oy, LONG *ow, LONG *oh) {
    if (!win) return FALSE;
    tb_ensure_base_borders(win);
    LONG fx0 = win->BaseBorderLeft;
    LONG fy0 = win->BaseBorderTop;
    LONG fx1 = (LONG)win->Width - win->BaseBorderRight;
    LONG fy1 = (LONG)win->Height - win->BaseBorderBottom;
    if (fx1 < fx0) fx1 = fx0;
    if (fy1 < fy0) fy1 = fy0;

    LONG mbar_h = (win->WinMenuEnabled && win->MenuStrip) ? TB_MENUBAR_H : 0;
    LONG top_h = tb_edge_thickness(win->WinToolbars[TB_DOCK_TOP]);
    LONG bot_h = tb_edge_thickness(win->WinToolbars[TB_DOCK_BOTTOM]);
    LONG lft_w = tb_edge_thickness(win->WinToolbars[TB_DOCK_LEFT]);
    LONG rgt_w = tb_edge_thickness(win->WinToolbars[TB_DOCK_RIGHT]);

    LONG rx = 0, ry = 0, rw = 0, rh = 0;
    if (dock_edge == TB_DOCK_MENUBAR) {
        if (!mbar_h) return FALSE;
        rx = fx0; ry = fy0; rw = fx1 - fx0; rh = mbar_h;
    } else if (dock_edge == TB_DOCK_TOP) {
        if (!top_h) return FALSE;
        rx = fx0; ry = fy0 + mbar_h; rw = fx1 - fx0; rh = top_h;
    } else if (dock_edge == TB_DOCK_BOTTOM) {
        if (!bot_h) return FALSE;
        rx = fx0; ry = fy1 - bot_h; rw = fx1 - fx0; rh = bot_h;
    } else if (dock_edge == TB_DOCK_LEFT) {
        if (!lft_w) return FALSE;
        rx = fx0; ry = fy0 + mbar_h + top_h; rw = lft_w;
        rh = (fy1 - bot_h) - (fy0 + mbar_h + top_h);
    } else if (dock_edge == TB_DOCK_RIGHT) {
        if (!rgt_w) return FALSE;
        rx = fx1 - rgt_w; ry = fy0 + mbar_h + top_h; rw = rgt_w;
        rh = (fy1 - bot_h) - (fy0 + mbar_h + top_h);
    } else {
        return FALSE;
    }
    if (rw < 0) rw = 0;
    if (rh < 0) rh = 0;
    if (ox) *ox = rx;
    if (oy) *oy = ry;
    if (ow) *ow = rw;
    if (oh) *oh = rh;
    return (rw > 0 && rh > 0);
}

static BOOL tb_tile_rect(struct Window *win, const tb_strip_t *s, int idx,
                         LONG *ox, LONG *oy, LONG *ow, LONG *oh) {
    if (!win || !s || idx < 0 || idx >= s->tile_cnt) return FALSE;
    LONG sx = 0, sy = 0, sw = 0, sh = 0;
    if (!win_chrome_get_rect(win, s->dock_edge, &sx, &sy, &sw, &sh)) return FALSE;
    BOOL horiz = (s->dock_edge == TB_DOCK_TOP || s->dock_edge == TB_DOCK_BOTTOM);
    LONG pos = horiz ? (sx + s->pad) : (sy + s->pad);
    for (int i = 0; i <= idx; i++) {
        const tb_tile_entry_t *te = &s->tiles[i];
        LONG ext = (te->flags & TBF_SEPARATOR) ? TB_SEP_EXTENT : (horiz ? s->tile_w : s->tile_h);
        if (i == idx) {
            if (horiz) {
                if (ox) *ox = pos;
                if (oy) *oy = sy + s->pad;
                if (ow) *ow = ext;
                if (oh) *oh = s->tile_h;
                return (pos + ext <= sx + sw + 2);
            } else {
                if (ox) *ox = sx + s->pad;
                if (oy) *oy = pos;
                if (ow) *ow = s->tile_w;
                if (oh) *oh = ext;
                return (pos + ext <= sy + sh + 2);
            }
        }
        pos += ext + s->gap;
    }
    return FALSE;
}

/* ==================== Procedural Built-in GlowIcon Renderer ==================== */
void win_tb_draw_builtin_icon(struct RastPort *rp, ULONG id, LONG x, LONG y,
                              LONG w, LONG h, ULONG acc, BOOL disabled) {
    if (w < 6 || h < 6) return;
    ULONG fg   = disabled ? 0xFF888C94U : 0xFF1F2A38U;
    ULONG wht  = disabled ? 0xFFD0D4D8U : 0xFFFAFBFDU;
    ULONG blue = disabled ? 0xFF8892A0U : (acc ? acc : 0xFF2B6CC4U);
    ULONG grn  = disabled ? 0xFF8EA090U : 0xFF2A9D58U;
    ULONG red  = disabled ? 0xFFA08C8CU : 0xFFD04538U;
    ULONG ylw  = disabled ? 0xFFB8B090U : 0xFFE6B438U;
    LONG sz = (w < h) ? w : h;
    LONG m = (sz <= 14) ? 0 : (sz / 6);
    if (sz > 14 && m < 1) m = 1;
    LONG bsz = sz - m * 2;
    if (bsz < 6) bsz = sz;
    LONG bx = x + (w - bsz) / 2;
    LONG by = y + (h - bsz) / 2;
    LONG bw = bsz, bh = bsz;
    LONG cx = bx + bw / 2, cy = by + bh / 2;

    switch (id) {
        case TBI_NEW:
            gfx_fill_rect_argb(rp, bx + 1, by, bw - 2, bh, wht);
            gfx_draw_bevel(rp, bx + 1, by, bw - 2, bh, FALSE, wht, fg);
            gfx_fill_rect_argb(rp, bx + bw - 5, by, 4, 4, blue);
            break;
        case TBI_OPEN:
        case TBI_FOLDER:
            gfx_fill_rect_argb(rp, bx, by + 1, bw / 2, 3, ylw);
            gfx_fill_rect_argb(rp, bx, by + 3, bw, bh - 3, ylw);
            gfx_draw_bevel(rp, bx, by + 3, bw, bh - 3, FALSE, 0xFFFFE588U, fg);
            if (id == TBI_OPEN) gfx_fill_rect_argb(rp, bx + 2, by + bh / 2, bw - 4, bh / 2 - 2, 0xFFFFE27AU);
            break;
        case TBI_SAVE:
            gfx_fill_rect_argb(rp, bx, by, bw, bh, blue);
            gfx_draw_bevel(rp, bx, by, bw, bh, FALSE, 0xFF8AB4F0U, fg);
            gfx_fill_rect_argb(rp, bx + 2, by + 1, bw - 4, bh / 3 + 1, wht);
            gfx_fill_rect_argb(rp, bx + 2, by + bh - bh / 3 - 1, bw - 4, bh / 3, 0xFFDCE2E8U);
            gfx_fill_rect_argb(rp, bx + bw - 5, by + 2, 2, bh / 4, fg);
            break;
        case TBI_PRINT:
            gfx_fill_rect_argb(rp, bx + 2, by, bw - 4, bh / 3 + 1, wht);
            gfx_fill_rect_argb(rp, bx, by + bh / 3, bw, bh / 2, 0xFF56606CU);
            gfx_draw_bevel(rp, bx, by + bh / 3, bw, bh / 2, FALSE, 0xFF98A2B0U, fg);
            gfx_fill_rect_argb(rp, bx + 2, by + bh - bh / 3 - 1, bw - 4, bh / 3 + 1, wht);
            gfx_fill_rect_argb(rp, bx + 3, by + bh - 2, bw - 6, 1, blue);
            break;
        case TBI_CUT:
            gfx_draw_line_argb(rp, bx + 1, by + 1, bx + bw - 2, by + bh - 3, fg);
            gfx_draw_line_argb(rp, bx + bw - 2, by + 1, bx + 1, by + bh - 3, fg);
            gfx_fill_rect_argb(rp, bx + 1, by + bh - 4, 4, 4, red);
            gfx_fill_rect_argb(rp, bx + bw - 5, by + bh - 4, 4, 4, red);
            break;
        case TBI_COPY:
            gfx_fill_rect_argb(rp, bx, by, bw - 3, bh - 3, 0xFFD0D8E2U);
            gfx_draw_bevel(rp, bx, by, bw - 3, bh - 3, FALSE, wht, fg);
            gfx_fill_rect_argb(rp, bx + 3, by + 3, bw - 3, bh - 3, wht);
            gfx_draw_bevel(rp, bx + 3, by + 3, bw - 3, bh - 3, FALSE, wht, blue);
            break;
        case TBI_PASTE:
            gfx_fill_rect_argb(rp, bx + 1, by + 2, bw - 2, bh - 2, 0xFFB88848U);
            gfx_fill_rect_argb(rp, bx + 3, by + 4, bw - 6, bh - 6, wht);
            gfx_fill_rect_argb(rp, bx + bw / 3, by, bw / 3, 4, fg);
            break;
        case TBI_UNDO:
            gfx_fill_rect_argb(rp, bx + 2, cy - 1, bw - 4, 3, blue);
            gfx_draw_line_argb(rp, bx + 1, cy, bx + 5, cy - 4, blue);
            gfx_draw_line_argb(rp, bx + 1, cy, bx + 5, cy + 4, blue);
            gfx_draw_line_argb(rp, bx + 2, cy, bx + 6, cy - 4, blue);
            gfx_draw_line_argb(rp, bx + 2, cy, bx + 6, cy + 4, blue);
            break;
        case TBI_REDO:
            gfx_fill_rect_argb(rp, bx + 2, cy - 1, bw - 4, 3, grn);
            gfx_draw_line_argb(rp, bx + bw - 2, cy, bx + bw - 6, cy - 4, grn);
            gfx_draw_line_argb(rp, bx + bw - 2, cy, bx + bw - 6, cy + 4, grn);
            gfx_draw_line_argb(rp, bx + bw - 3, cy, bx + bw - 7, cy - 4, grn);
            gfx_draw_line_argb(rp, bx + bw - 3, cy, bx + bw - 7, cy + 4, grn);
            break;
        case TBI_SEARCH:
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw / 2 + 2, bh / 2 + 2, 0xFFD2E8FFU);
            gfx_draw_bevel(rp, bx + 1, by + 1, bw / 2 + 2, bh / 2 + 2, FALSE, blue, fg);
            gfx_draw_line_argb(rp, cx, cy, bx + bw - 1, by + bh - 1, fg);
            gfx_draw_line_argb(rp, cx + 1, cy, bx + bw - 1, by + bh - 2, fg);
            break;
        case TBI_ZOOMIN:
        case TBI_ZOOMOUT:
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw - 2, bh - 2, 0xFFE4F0FFU);
            gfx_draw_bevel(rp, bx + 1, by + 1, bw - 2, bh - 2, FALSE, blue, fg);
            gfx_fill_rect_argb(rp, bx + 3, cy - 1, bw - 6, 2, blue);
            if (id == TBI_ZOOMIN) gfx_fill_rect_argb(rp, cx - 1, by + 3, 2, bh - 6, blue);
            break;
        case TBI_INFO:
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw - 2, bh - 2, blue);
            gfx_fill_rect_argb(rp, cx - 1, by + 3, 2, 2, wht);
            gfx_fill_rect_argb(rp, cx - 1, by + 6, 2, bh - 8, wht);
            break;
        case TBI_PREFS:
            gfx_fill_rect_argb(rp, bx + 1, by + 2, bw - 2, 2, fg);
            gfx_fill_rect_argb(rp, bx + 1, cy, bw - 2, 2, fg);
            gfx_fill_rect_argb(rp, bx + 1, by + bh - 4, bw - 2, 2, fg);
            gfx_fill_rect_argb(rp, bx + bw / 3, by + 1, 4, 4, blue);
            gfx_fill_rect_argb(rp, bx + bw - bw / 3 - 2, cy - 1, 4, 4, red);
            gfx_fill_rect_argb(rp, bx + bw / 2 - 2, by + bh - 5, 4, 4, grn);
            break;
        case TBI_RUN:
            for (LONG r = 0; r < bh / 2; r++) {
                LONG hh = bh - r * 2;
                if (hh > 0 && bx + 2 + r < bx + bw - 1)
                    gfx_fill_rect_argb(rp, bx + 2 + r, by + r, 2, hh, grn);
            }
            break;
        case TBI_STOP:
            gfx_fill_rect_argb(rp, bx + 2, by + 2, bw - 4, bh - 4, red);
            gfx_draw_bevel(rp, bx + 2, by + 2, bw - 4, bh - 4, FALSE, 0xFFFF9088U, fg);
            break;
        case TBI_LEFT:
            gfx_fill_rect_argb(rp, cx - 1, cy - 1, bw / 2, 3, blue);
            gfx_draw_line_argb(rp, bx + 1, cy, cx + 1, by + 2, blue);
            gfx_draw_line_argb(rp, bx + 1, cy, cx + 1, by + bh - 3, blue);
            gfx_draw_line_argb(rp, bx + 2, cy, cx + 2, by + 2, blue);
            gfx_draw_line_argb(rp, bx + 2, cy, cx + 2, by + bh - 3, blue);
            break;
        case TBI_RIGHT:
            gfx_fill_rect_argb(rp, bx + 1, cy - 1, bw / 2, 3, blue);
            gfx_draw_line_argb(rp, bx + bw - 2, cy, cx - 1, by + 2, blue);
            gfx_draw_line_argb(rp, bx + bw - 2, cy, cx - 1, by + bh - 3, blue);
            gfx_draw_line_argb(rp, bx + bw - 3, cy, cx - 2, by + 2, blue);
            gfx_draw_line_argb(rp, bx + bw - 3, cy, cx - 2, by + bh - 3, blue);
            break;
        case TBI_UP:
            gfx_fill_rect_argb(rp, cx - 1, cy - 1, 3, bh / 2, blue);
            gfx_draw_line_argb(rp, cx, by + 1, bx + 2, cy + 1, blue);
            gfx_draw_line_argb(rp, cx, by + 1, bx + bw - 3, cy + 1, blue);
            break;
        case TBI_DOWN:
            gfx_fill_rect_argb(rp, cx - 1, by + 1, 3, bh / 2, blue);
            gfx_draw_line_argb(rp, cx, by + bh - 2, bx + 2, cy - 1, blue);
            gfx_draw_line_argb(rp, cx, by + bh - 2, bx + bw - 3, cy - 1, blue);
            break;
        case TBI_HOME:
            gfx_draw_line_argb(rp, cx, by + 1, bx, cy, red);
            gfx_draw_line_argb(rp, cx, by + 1, bx + bw - 1, cy, red);
            gfx_fill_rect_argb(rp, bx + 2, cy, bw - 4, bh / 2, ylw);
            gfx_fill_rect_argb(rp, cx - 2, by + bh - 5, 4, 5, fg);
            break;
        case TBI_HELP:
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw - 2, bh - 2, grn);
            if (bh >= 14) {
                gfx_draw_text_argb(rp, cx - 3, cy + 4, "?", 1, wht, 0, FALSE);
            } else {
                gfx_fill_rect_argb(rp, cx - 1, by + 3, 3, 1, wht);
                gfx_fill_rect_argb(rp, cx + 1, by + 4, 1, 2, wht);
                gfx_fill_rect_argb(rp, cx, by + 5, 1, 2, wht);
                gfx_fill_rect_argb(rp, cx, by + bh - 3, 1, 1, wht);
            }
            break;
        case TBI_CLOSE:
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw - 2, bh - 2, red);
            gfx_draw_line_argb(rp, bx + 3, by + 3, bx + bw - 4, by + bh - 4, wht);
            gfx_draw_line_argb(rp, bx + bw - 4, by + 3, bx + 3, by + bh - 4, wht);
            break;
        /* Office / MS Word procedural glyphs (25..44) */
        case RBI_BOLD:
            gfx_fill_rect_argb(rp, bx + 2, by + 1, 3, bh - 2, fg);
            gfx_fill_rect_argb(rp, bx + 2, by + 1, bw - 5, 2, fg);
            gfx_fill_rect_argb(rp, bx + 2, cy - 1, bw - 4, 2, fg);
            gfx_fill_rect_argb(rp, bx + 2, by + bh - 3, bw - 4, 2, fg);
            gfx_fill_rect_argb(rp, bx + bw - 4, by + 2, 2, (bh / 2) - 2, fg);
            gfx_fill_rect_argb(rp, bx + bw - 3, cy, 2, (bh / 2) - 2, fg);
            break;
        case RBI_ITALIC:
            gfx_fill_rect_argb(rp, cx - 1, by + 1, 5, 2, fg);
            gfx_fill_rect_argb(rp, cx - 4, by + bh - 3, 5, 2, fg);
            gfx_draw_line_argb(rp, cx + 1, by + 2, cx - 2, by + bh - 3, fg);
            gfx_draw_line_argb(rp, cx + 2, by + 2, cx - 1, by + bh - 3, fg);
            break;
        case RBI_UNDERLINE:
            gfx_fill_rect_argb(rp, bx + 2, by + 1, 2, bh - 5, fg);
            gfx_fill_rect_argb(rp, bx + bw - 4, by + 1, 2, bh - 5, fg);
            gfx_fill_rect_argb(rp, bx + 3, by + bh - 5, bw - 6, 2, fg);
            gfx_fill_rect_argb(rp, bx + 1, by + bh - 2, bw - 2, 2, blue);
            break;
        case RBI_STRIKE:
            gfx_fill_rect_argb(rp, bx + 3, by + 2, bw - 6, 2, fg);
            gfx_fill_rect_argb(rp, bx + 3, by + bh - 4, bw - 6, 2, fg);
            gfx_fill_rect_argb(rp, bx + 3, by + 3, 2, cy - by - 2, fg);
            gfx_fill_rect_argb(rp, bx + bw - 5, cy + 1, 2, by + bh - cy - 4, fg);
            gfx_fill_rect_argb(rp, bx, cy, bw, 2, red);
            break;
        case RBI_ALIGN_LEFT:
            gfx_fill_rect_argb(rp, bx + 1, by + 2, bw - 2, 2, fg);
            gfx_fill_rect_argb(rp, bx + 1, by + 5, (bw * 2) / 3, 2, blue);
            gfx_fill_rect_argb(rp, bx + 1, by + 8, bw - 2, 2, fg);
            if (bh >= 13) gfx_fill_rect_argb(rp, bx + 1, by + 11, (bw * 3) / 5, 2, blue);
            break;
        case RBI_ALIGN_CENTER:
            gfx_fill_rect_argb(rp, bx + 1, by + 2, bw - 2, 2, fg);
            gfx_fill_rect_argb(rp, bx + bw / 5, by + 5, (bw * 3) / 5, 2, blue);
            gfx_fill_rect_argb(rp, bx + 1, by + 8, bw - 2, 2, fg);
            if (bh >= 13) gfx_fill_rect_argb(rp, bx + bw / 4, by + 11, bw / 2, 2, blue);
            break;
        case RBI_ALIGN_RIGHT:
            gfx_fill_rect_argb(rp, bx + 1, by + 2, bw - 2, 2, fg);
            gfx_fill_rect_argb(rp, bx + bw / 3, by + 5, bw - bw / 3 - 1, 2, blue);
            gfx_fill_rect_argb(rp, bx + 1, by + 8, bw - 2, 2, fg);
            if (bh >= 13) gfx_fill_rect_argb(rp, bx + (bw * 2) / 5, by + 11, bw - (bw * 2) / 5 - 1, 2, blue);
            break;
        case RBI_ALIGN_JUSTIFY:
            gfx_fill_rect_argb(rp, bx + 1, by + 2, bw - 2, 2, fg);
            gfx_fill_rect_argb(rp, bx + 1, by + 5, bw - 2, 2, blue);
            gfx_fill_rect_argb(rp, bx + 1, by + 8, bw - 2, 2, fg);
            if (bh >= 13) gfx_fill_rect_argb(rp, bx + 1, by + 11, bw - 2, 2, blue);
            break;
        case RBI_BULLETS:
            for (int row = 0; row < 3; row++) {
                LONG ry = by + 2 + row * (bh / 3);
                gfx_fill_rect_argb(rp, bx + 1, ry, 2, 2, blue);
                gfx_fill_rect_argb(rp, bx + 5, ry, bw - 6, 2, fg);
            }
            break;
        case RBI_NUMBERS:
            for (int row = 0; row < 3; row++) {
                LONG ry = by + 2 + row * (bh / 3);
                gfx_fill_rect_argb(rp, bx + 1, ry, 3, 2, red);
                gfx_fill_rect_argb(rp, bx + 6, ry, bw - 7, 2, fg);
            }
            break;
        case RBI_FONTCOLOR:
            gfx_draw_line_argb(rp, cx, by + 1, bx + 2, by + bh - 4, fg);
            gfx_draw_line_argb(rp, cx, by + 1, bx + bw - 3, by + bh - 4, fg);
            gfx_fill_rect_argb(rp, bx + 3, cy + 1, bw - 6, 2, fg);
            gfx_fill_rect_argb(rp, bx + 1, by + bh - 3, bw - 2, 3, red);
            break;
        case RBI_HIGHLIGHT:
            gfx_fill_rect_argb(rp, bx + 1, by + bh - 4, bw - 2, 4, ylw);
            gfx_draw_line_argb(rp, bx + 3, by + bh - 5, bx + bw - 2, by + 1, fg);
            gfx_draw_line_argb(rp, bx + 4, by + bh - 5, bx + bw - 1, by + 2, grn);
            break;
        case RBI_TABLE:
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw - 2, bh - 2, wht);
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw - 2, 3, blue);
            gfx_draw_bevel(rp, bx + 1, by + 1, bw - 2, bh - 2, FALSE, fg, fg);
            gfx_fill_rect_argb(rp, cx, by + 1, 1, bh - 2, fg);
            gfx_fill_rect_argb(rp, bx + 1, cy, bw - 2, 1, fg);
            break;
        case RBI_PICTURE:
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw - 2, bh - 2, 0xFFB8DCFFU);
            gfx_fill_rect_argb(rp, bx + 3, by + 3, 3, 3, ylw);
            gfx_fill_rect_argb(rp, bx + 1, by + bh - 5, bw - 2, 4, grn);
            gfx_draw_line_argb(rp, bx + 2, by + bh - 4, cx, cy, 0xFF1F7040U);
            gfx_draw_line_argb(rp, cx, cy, bx + bw - 2, by + bh - 4, 0xFF1F7040U);
            gfx_draw_bevel(rp, bx + 1, by + 1, bw - 2, bh - 2, FALSE, fg, fg);
            break;
        case RBI_LINK:
            gfx_draw_bevel(rp, bx, cy - 2, bw / 2 + 1, 5, FALSE, blue, blue);
            gfx_draw_bevel(rp, bx + bw / 2 - 1, cy - 2, bw / 2 + 1, 5, FALSE, blue, blue);
            gfx_fill_rect_argb(rp, cx - 2, cy, 5, 1, blue);
            break;
        case RBI_CHART:
            gfx_fill_rect_argb(rp, bx + 1, by + bh - 2, bw - 2, 1, fg);
            gfx_fill_rect_argb(rp, bx + 2, cy, 3, bh - (cy - by) - 2, blue);
            gfx_fill_rect_argb(rp, bx + 6, by + 2, 3, bh - 4, grn);
            if (bw >= 13) gfx_fill_rect_argb(rp, bx + 10, by + 4, 3, bh - 6, red);
            break;
        case RBI_PAGESETUP:
            gfx_fill_rect_argb(rp, bx + 1, by, bw - 2, bh, wht);
            gfx_draw_bevel(rp, bx + 1, by, bw - 2, bh, FALSE, wht, fg);
            gfx_fill_rect_argb(rp, bx + 3, by + 2, 1, bh - 4, blue);
            gfx_fill_rect_argb(rp, bx + 2, by + 3, bw - 4, 1, blue);
            break;
        case RBI_COLUMNS:
            gfx_fill_rect_argb(rp, bx + 1, by + 1, bw / 2 - 2, bh - 2, 0xFFD0E4FFU);
            gfx_draw_bevel(rp, bx + 1, by + 1, bw / 2 - 2, bh - 2, FALSE, blue, fg);
            gfx_fill_rect_argb(rp, cx + 1, by + 1, bw / 2 - 2, bh - 2, 0xFFD0E4FFU);
            gfx_draw_bevel(rp, cx + 1, by + 1, bw / 2 - 2, bh - 2, FALSE, blue, fg);
            break;
        case RBI_SPELLCHECK:
            gfx_draw_text_argb(rp, bx + 1, cy + 1, "A", 1, fg, 0, FALSE);
            gfx_draw_line_argb(rp, bx + 2, by + bh - 4, cx, by + bh - 2, grn);
            gfx_draw_line_argb(rp, cx, by + bh - 2, bx + bw - 2, cy - 1, grn);
            gfx_draw_line_argb(rp, cx, by + bh - 1, bx + bw - 1, cy, grn);
            break;
        case RBI_RULER:
            gfx_fill_rect_argb(rp, bx, cy - 3, bw, 6, ylw);
            gfx_draw_bevel(rp, bx, cy - 3, bw, 6, FALSE, 0xFFFFEFA8U, fg);
            for (LONG rx = bx + 2; rx < bx + bw - 1; rx += 3) {
                gfx_fill_rect_argb(rp, rx, cy - 3, 1, ((rx - bx) % 6 == 2) ? 4 : 2, fg);
            }
            break;
        default:
            gfx_fill_rect_argb(rp, bx + 2, by + 2, bw - 4, bh - 4, blue);
            gfx_draw_bevel(rp, bx + 2, by + 2, bw - 4, bh - 4, FALSE, wht, fg);
            break;
    }
}

static void tb_draw_win_menubar(struct Window *win, struct RastPort *rp) {
    if (!win || !rp || !win->WinMenuEnabled || !win->MenuStrip) return;
    LONG rx = 0, ry = 0, rw = 0, rh = 0;
    if (!win_chrome_get_rect(win, TB_DOCK_MENUBAR, &rx, &ry, &rw, &rh)) return;
    LONG sx = win->LeftEdge + rx;
    LONG sy = win->TopEdge + ry;
    ULONG bg = gfx_pen_to_argb(rp, 2);
    ULONG fg = tb_contrast_fg(bg);
    ULONG acc = gfx_pen_to_argb(rp, 3);
    ULONG hi_bg = acc;
    ULONG hi_fg = tb_contrast_fg(acc);
    rx_theme_t th;
    rx_get_theme(&th);
    if (th.has_ext_colors) {
        bg = th.menu_bg;
        fg = th.menu_fg;
        hi_bg = th.menu_hi_bg;
        hi_fg = th.menu_hi_fg;
    }
    ULONG dis = gfx_argb_shade(bg, (gfx_argb_luma(bg) < 128) ? 60 : -65);
    ULONG shine = 0, shadow = 0;
    tb_bevel_cols(bg, &shine, &shadow);

    gfx_fill_gradient_v_argb(rp, sx, sy, rw, rh - 1,
                             gfx_argb_shade(bg, 14), gfx_argb_shade(bg, -10));
    gfx_fill_rect_argb(rp, sx, sy + rh - 1, rw, 1, shadow);

    int sel_menu = -1;
    BOOL is_open = FALSE;
#ifdef PFS3_FREESTANDING
    is_open = intuition_is_win_menu_open(win, &sel_menu);
#endif
    LONG ty = sy + (rh + (LONG)(rp->TxBaseline ? rp->TxBaseline : 7)) / 2;
    if (ty > sy + rh - 3) ty = sy + rh - 3;

    LONG mx = sx + 6;
    int mi = 0;
    for (struct Menu *m = win->MenuStrip; m; m = m->NextMenu, mi++) {
        const char *name = m->MenuName ? m->MenuName : "";
        WORD tw = TextLength(rp, name, (ULONG)wb_strlen(name));
        LONG mw = (LONG)tw + 14;
        if (mx + mw > sx + rw) break;
        m->LeftEdge = (WORD)mx;
        m->TopEdge  = (WORD)sy;
        m->Width    = (WORD)mw;
        m->Height   = (WORD)rh;
        BOOL en = (m->Flags & MENUENABLED) != 0;
        BOOL hi = is_open && (mi == sel_menu) && en;
        if (hi) gfx_fill_rect_argb(rp, mx, sy + 1, mw, rh - 2, hi_bg);
        ULONG tc = !en ? dis : (hi ? hi_fg : fg);
        gfx_draw_text_argb(rp, mx + 7, ty, name, -1, tc, 0, FALSE);
        mx += mw + 2;
    }
}

void win_chrome_draw(struct Window *win, struct RastPort *rp) {
    if (!win || !rp) return;
    struct Rectangle old_clip = rp->ClipBounds;
    BOOL old_has_clip = rp->HasClip;
    WORD old_ox = rp->OriginX, old_oy = rp->OriginY;
    rp->OriginX = 0; rp->OriginY = 0;
    rp->HasClip = TRUE;

    /* 1. Window-attached fixed menu bar */
    LONG rx = 0, ry = 0, rw = 0, rh = 0;
    if (win_chrome_get_rect(win, TB_DOCK_MENUBAR, &rx, &ry, &rw, &rh)) {
        rp->ClipBounds.MinX = (WORD)(win->LeftEdge + rx);
        rp->ClipBounds.MinY = (WORD)(win->TopEdge + ry);
        rp->ClipBounds.MaxX = (WORD)(win->LeftEdge + rx + rw - 1);
        rp->ClipBounds.MaxY = (WORD)(win->TopEdge + ry + rh - 1);
        tb_draw_win_menubar(win, rp);
    }

    /* 2. Four docked icon/tile toolbars */
    ULONG def_bg = gfx_pen_to_argb(rp, 0);
    ULONG acc = gfx_pen_to_argb(rp, 3);
    const char *tip_str = NULL;
    LONG tip_x = 0, tip_y = 0;

    for (ULONG edge = 0; edge < 4U; edge++) {
        if (win_rb_is_ribbon(win->WinToolbars[edge])) {
            if (!win_chrome_get_rect(win, edge, &rx, &ry, &rw, &rh)) continue;
            LONG sx = win->LeftEdge + rx;
            LONG sy = win->TopEdge + ry;
            rp->ClipBounds.MinX = (WORD)sx;
            rp->ClipBounds.MinY = (WORD)sy;
            rp->ClipBounds.MaxX = (WORD)(sx + rw - 1);
            rp->ClipBounds.MaxY = (WORD)(sy + rh - 1);
            win_rb_draw(win, win->WinToolbars[edge], rp, sx, sy, rw, rh,
                        &tip_str, &tip_x, &tip_y);
            continue;
        }
        tb_strip_t *s = tb_validate(win->WinToolbars[edge]);
        if (!s || !s->visible) continue;
        if (!win_chrome_get_rect(win, edge, &rx, &ry, &rw, &rh)) continue;
        LONG sx = win->LeftEdge + rx;
        LONG sy = win->TopEdge + ry;
        rp->ClipBounds.MinX = (WORD)sx;
        rp->ClipBounds.MinY = (WORD)sy;
        rp->ClipBounds.MaxX = (WORD)(sx + rw - 1);
        rp->ClipBounds.MaxY = (WORD)(sy + rh - 1);

        ULONG bg = s->has_bg ? s->bg_argb : gfx_argb_shade(def_bg, 6);
        ULONG hi = 0, sh = 0;
        tb_bevel_cols(bg, &hi, &sh);
        ULONG fg = tb_contrast_fg(bg);
        BOOL horiz = (edge == TB_DOCK_TOP || edge == TB_DOCK_BOTTOM);

        if (horiz) {
            gfx_fill_gradient_v_argb(rp, sx, sy, rw, rh,
                                     gfx_argb_shade(bg, 10), gfx_argb_shade(bg, -8));
        } else {
            gfx_fill_rect_argb(rp, sx, sy, rw, rh, bg);
        }
        /* Subtle border separating strip from interior */
        if (edge == TB_DOCK_TOP)    gfx_fill_rect_argb(rp, sx, sy + rh - 1, rw, 1, sh);
        if (edge == TB_DOCK_BOTTOM) gfx_fill_rect_argb(rp, sx, sy, rw, 1, hi);
        if (edge == TB_DOCK_LEFT)   gfx_fill_rect_argb(rp, sx + rw - 1, sy, 1, rh, sh);
        if (edge == TB_DOCK_RIGHT)  gfx_fill_rect_argb(rp, sx, sy, 1, rh, hi);

        for (int i = 0; i < s->tile_cnt; i++) {
            LONG tx = 0, ty = 0, tw = 0, th = 0;
            if (!tb_tile_rect(win, s, i, &tx, &ty, &tw, &th)) continue;
            tx += win->LeftEdge;
            ty += win->TopEdge;
            const tb_tile_entry_t *te = &s->tiles[i];
            if (te->flags & TBF_SEPARATOR) {
                if (horiz) {
                    LONG mx = tx + tw / 2;
                    gfx_fill_rect_argb(rp, mx - 1, ty + 3, 1, th - 6, sh);
                    gfx_fill_rect_argb(rp, mx,     ty + 3, 1, th - 6, hi);
                } else {
                    LONG my = ty + th / 2;
                    gfx_fill_rect_argb(rp, tx + 3, my - 1, tw - 6, 1, sh);
                    gfx_fill_rect_argb(rp, tx + 3, my,     tw - 6, 1, hi);
                }
                continue;
            }
            BOOL disabled = (te->flags & TBF_DISABLED) != 0;
            BOOL checked  = (te->flags & TBF_CHECKED) != 0;
            BOOL hovered  = (!disabled && g_tb_hover_win == win && g_tb_hover_edge == edge && g_tb_hover_idx == i);
            BOOL pressed  = (!disabled && g_tb_press_win == win && g_tb_press_edge == edge && g_tb_press_idx == i);
            if (hovered && te->tooltip[0]) {
                tip_str = te->tooltip; tip_x = tx; tip_y = ty + th + 2;
            }

            if (pressed || checked) {
                ULONG tbg = checked ? gfx_argb_shade(acc, 56) : gfx_argb_shade(bg, -20);
                gfx_fill_rect_argb(rp, tx, ty, tw, th, tbg);
                gfx_draw_bevel(rp, tx, ty, tw, th, TRUE, hi, sh);
            } else if (hovered) {
                gfx_fill_rect_argb(rp, tx, ty, tw, th, gfx_argb_shade(bg, 22));
                gfx_draw_bevel(rp, tx, ty, tw, th, FALSE, hi, sh);
            } else {
                gfx_fill_rect_argb(rp, tx, ty, tw, th, gfx_argb_shade(bg, 4));
                gfx_draw_bevel(rp, tx, ty, tw, th, FALSE, hi, gfx_argb_shade(sh, 24));
            }

            BOOL show_lbl = ((te->flags & TBF_SHOWLABEL) && te->label[0]);
            LONG tl = show_lbl ? (LONG)wb_strlen(te->label) : 0;
            LONG lw = show_lbl ? (LONG)TextLength(rp, te->label, (ULONG)tl) : 0;
            BOOL horiz_lbl = (show_lbl && th < 30 && tw >= lw + 12);
            LONG gx = tx + 2, gy = ty + 2;
            LONG gw = tw - 4, gh = th - 4;
            LONG lx = tx + 2, ly = ty + th - 3;
            if (horiz_lbl) {
                LONG ic_s = th - 8;
                if (ic_s > 14) ic_s = 14;
                if (ic_s > tw - lw - 6) ic_s = tw - lw - 6;
                if (ic_s < 8) ic_s = 8;
                LONG cw = ic_s + 2 + lw;
                LONG sx0 = tx + (tw - cw) / 2;
                if (sx0 < tx + 2) sx0 = tx + 2;
                gx = sx0;
                gy = ty + (th - ic_s) / 2;
                gw = ic_s;
                gh = ic_s;
                lx = sx0 + ic_s + 2;
                ly = ty + (th + (LONG)(rp->TxBaseline ? rp->TxBaseline : 7)) / 2;
                if (ly > ty + th - 3) ly = ty + th - 3;
            } else if (show_lbl) {
                gh = th - 4 - 10;
                lx = tx + (tw - lw) / 2;
                if (lx < tx + 2) lx = tx + 2;
                ly = ty + th - 3;
            }
            if (pressed) { gx++; gy++; lx++; ly++; }
            if (gw < 4) gw = 4;
            if (gh < 4) gh = 4;

            if (te->gfx_type == TBG_ARGB32 && te->gfx_data && te->gfx_w > 0 && te->gfx_h > 0) {
                LONG dw = te->gfx_w, dh = te->gfx_h;
                if (dw > gw) { dh = (dh * gw) / dw; dw = gw; }
                if (dh > gh) { dw = (dw * gh) / dh; dh = gh; }
                if (dw < 1) dw = 1;
                if (dh < 1) dh = 1;
                LONG ix = gx + (gw - dw) / 2;
                LONG iy = gy + (gh - dh) / 2;
                if (dw == (LONG)te->gfx_w && dh == (LONG)te->gfx_h) {
                    gfx_blit_argb_alpha(rp, ix, iy, dw, dh, (const ULONG *)te->gfx_data, (LONG)te->gfx_w);
                } else {
                    gfx_blit_argb_scaled(rp, ix, iy, dw, dh, (const ULONG *)te->gfx_data,
                                         (LONG)te->gfx_w, (LONG)te->gfx_h);
                }
            } else if (te->gfx_type == TBG_IMAGE && te->gfx_data) {
#ifdef PFS3_FREESTANDING
                extern void DrawImage(struct RastPort *rp, struct Image *img, LONG lo, LONG to);
                DrawImage(rp, (struct Image *)te->gfx_data, gx, gy);
#endif
            } else if (te->gfx_type == TBG_BUILTIN && te->gfx_data) {
                win_tb_draw_builtin_icon(rp, (ULONG)(uintptr_t)te->gfx_data, gx, gy, gw, gh,
                                         te->accent_argb ? te->accent_argb : acc, disabled);
            }

            if (show_lbl) {
                ULONG lcol = disabled ? 0xFF80848CU : fg;
                gfx_draw_text_argb(rp, lx, ly, te->label, tl, lcol, 0, FALSE);
            }
        }
    }

    /* Optional hover tooltip pill inside window bounds */
    if (tip_str && tip_str[0]) {
        rp->ClipBounds.MinX = win->LeftEdge;
        rp->ClipBounds.MinY = win->TopEdge;
        rp->ClipBounds.MaxX = (WORD)(win->LeftEdge + win->Width - 1);
        rp->ClipBounds.MaxY = (WORD)(win->TopEdge + win->Height - 1);
        LONG tl = (LONG)wb_strlen(tip_str);
        WORD tw = TextLength(rp, tip_str, (ULONG)tl);
        LONG px = tip_x, py = tip_y;
        if (px + tw + 10 > win->LeftEdge + win->Width - 4) px = win->LeftEdge + win->Width - tw - 14;
        if (py + 16 > win->TopEdge + win->Height - 4) py = tip_y - 44;
        if (px < win->LeftEdge + 2) px = win->LeftEdge + 2;
        if (py < win->TopEdge + 2) py = win->TopEdge + 2;
        gfx_fill_rect_argb(rp, px, py, tw + 8, 15, 0xFFFFF8D0U);
        gfx_draw_bevel(rp, px, py, tw + 8, 15, FALSE, 0xFF404040U, 0xFF404040U);
        gfx_draw_text_argb(rp, px + 4, py + 11, tip_str, tl, 0xFF141820U, 0, FALSE);
    }

    rp->ClipBounds = old_clip;
    rp->HasClip = old_has_clip;
    rp->OriginX = old_ox;
    rp->OriginY = old_oy;
}

static int tb_hit_tile(struct Window *win, ULONG edge, LONG mx, LONG my) {
    tb_strip_t *s = tb_validate(win->WinToolbars[edge]);
    if (!s || !s->visible) return -1;
    LONG lx = mx - win->LeftEdge;
    LONG ly = my - win->TopEdge;
    for (int i = 0; i < s->tile_cnt; i++) {
        LONG tx = 0, ty = 0, tw = 0, th = 0;
        if (!tb_tile_rect(win, s, i, &tx, &ty, &tw, &th)) continue;
        if (lx >= tx && lx < tx + tw && ly >= ty && ly < ty + th) return i;
    }
    return -1;
}

static BOOL tb_fire_tile(struct Window *win, tb_strip_t *s, int idx, UWORD qual) {
    if (!win || !s || idx < 0 || idx >= s->tile_cnt) return FALSE;
    tb_tile_entry_t *te = &s->tiles[idx];
    if (!te->used || (te->flags & (TBF_SEPARATOR | TBF_DISABLED))) return FALSE;
    if (te->flags & TBF_TOGGLE) te->flags ^= TBF_CHECKED;
    if (te->menu_code != MENUNULL) {
        win_tb_sync_menu_check(win, te->menu_code);
        win_tb_post_event(win, IDCMP_MENUPICK, te->menu_code, qual);
    } else {
        win_tb_post_event(win, IDCMP_GADGETUP, te->tile_id, qual);
    }
    win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
    return TRUE;
}

BOOL win_chrome_handle_click(struct Window *win, LONG mx, LONG my, UWORD qual) {
    if (!win) return FALSE;
    LONG lx = mx - win->LeftEdge;
    LONG ly = my - win->TopEdge;

    /* 1. Window-attached menu bar */
    LONG rx = 0, ry = 0, rw = 0, rh = 0;
    if (win_chrome_get_rect(win, TB_DOCK_MENUBAR, &rx, &ry, &rw, &rh)) {
        if (lx >= rx && lx < rx + rw && ly >= ry && ly < ry + rh) {
            int hit_mi = -1;
            int mi = 0;
            for (struct Menu *m = win->MenuStrip; m; m = m->NextMenu, mi++) {
                if (mx >= m->LeftEdge && mx < m->LeftEdge + m->Width) {
                    hit_mi = (m->Flags & MENUENABLED) ? mi : -1;
                    break;
                }
            }
            if (hit_mi >= 0) {
#ifdef PFS3_FREESTANDING
                intuition_open_win_menu(win, hit_mi);
#else
                if (g_host_menu_sink) g_host_menu_sink(win, hit_mi);
#endif
            }
            return TRUE;
        }
    }

    /* 2. Docked toolbars & ribbons */
    for (ULONG edge = 0; edge < 4U; edge++) {
        if (!win_chrome_get_rect(win, edge, &rx, &ry, &rw, &rh)) continue;
        if (lx >= rx && lx < rx + rw && ly >= ry && ly < ry + rh) {
            if (win_rb_is_ribbon(win->WinToolbars[edge])) {
                return win_rb_handle_click(win, win->WinToolbars[edge], edge, mx, my, qual);
            }
            int idx = tb_hit_tile(win, edge, mx, my);
            if (idx >= 0) {
                tb_strip_t *s = tb_validate(win->WinToolbars[edge]);
                if (s && !(s->tiles[idx].flags & (TBF_SEPARATOR | TBF_DISABLED))) {
                    g_tb_press_win = win;
                    g_tb_press_edge = edge;
                    g_tb_press_idx = idx;
                    win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
                    intuition_redraw_window(win);
#endif
                }
            }
            return TRUE; /* Click consumed by toolbar chrome */
        }
    }
    return FALSE;
}

BOOL win_chrome_handle_release(LONG mx, LONG my, UWORD qual) {
    if (win_rb_handle_release(mx, my, qual)) return TRUE;
    if (!g_tb_press_win) return FALSE;
    struct Window *win = g_tb_press_win;
    ULONG edge = g_tb_press_edge;
    int idx = g_tb_press_idx;
    g_tb_press_win = NULL;
    g_tb_press_idx = -1;
    tb_strip_t *s = tb_validate(win->WinToolbars[edge]);
    if (s && tb_hit_tile(win, edge, mx, my) == idx) {
        (void)tb_fire_tile(win, s, idx, qual);
    } else {
        win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(win);
#endif
    }
    return TRUE;
}

BOOL win_chrome_handle_hover(LONG mx, LONG my) {
    struct Window *nw = NULL;
    ULONG ne = 0;
    int ni = -1;
    BOOL rb_changed = FALSE;
    struct Window *rb_win = NULL;
    APTR rb_ptr = NULL;
    ULONG rb_edge = 0;
#ifdef PFS3_FREESTANDING
    extern struct Screen *intuition_get_wb_screen(void);
    struct Screen *scr = intuition_get_wb_screen();
    if (scr) {
        for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
            if (w->IsIconified) continue;
            if (mx >= w->LeftEdge && mx < w->LeftEdge + w->Width &&
                my >= w->TopEdge  && my < w->TopEdge  + w->Height) {
                for (ULONG e = 0; e < 4U; e++) {
                    if (win_rb_is_ribbon(w->WinToolbars[e])) {
                        if (win_rb_handle_hover(w, w->WinToolbars[e], e, mx, my, &rb_changed)) {
                            rb_win = w; rb_ptr = w->WinToolbars[e]; rb_edge = e;
                            break;
                        }
                        continue;
                    }
                    int idx = tb_hit_tile(w, e, mx, my);
                    if (idx >= 0) { nw = w; ne = e; ni = idx; break; }
                }
                break;
            }
        }
    }
#else
    (void)mx; (void)my;
#endif
    if (!rb_win) {
        BOOL cleared = FALSE;
        (void)win_rb_handle_hover(NULL, NULL, 0, mx, my, &cleared);
        if (cleared) rb_changed = TRUE;
    }
    (void)rb_ptr; (void)rb_edge;
    BOOL tb_changed = FALSE;
    if (nw != g_tb_hover_win || ne != g_tb_hover_edge || ni != g_tb_hover_idx) {
        struct Window *old = g_tb_hover_win;
        g_tb_hover_win = nw; g_tb_hover_edge = ne; g_tb_hover_idx = ni;
#ifdef PFS3_FREESTANDING
        extern void intuition_set_tooltip(LONG x, LONG y, const char *text);
        extern void intuition_clear_tooltip(void);
        if (nw && ni >= 0) {
            tb_strip_t *hs = tb_validate(nw->WinToolbars[ne]);
            if (hs && ni < hs->tile_cnt && !(hs->tiles[ni].flags & TBF_SEPARATOR)) {
                const char *tip = hs->tiles[ni].tooltip[0]
                                ? hs->tiles[ni].tooltip : hs->tiles[ni].label;
                if (tip[0]) intuition_set_tooltip(mx, my, tip);
                else intuition_clear_tooltip();
            } else intuition_clear_tooltip();
        } else if (!rb_win) {
            intuition_clear_tooltip();
        }
        if (old) intuition_redraw_window(old);
        if (nw && nw != old) intuition_redraw_window(nw);
#else
        (void)old;
#endif
        tb_changed = TRUE;
    }
#ifdef PFS3_FREESTANDING
    if (!nw && !rb_win) {
        extern BOOL wb_desktop_hover_tooltip(LONG mx, LONG my);
        if (wb_desktop_hover_tooltip(mx, my)) tb_changed = TRUE;
    }
#endif
    return (tb_changed || rb_changed);
}

void win_chrome_on_window_close(struct Window *win) {
    if (!win) return;
    win_rb_on_window_close(win);
    if (g_tb_press_win == win) { g_tb_press_win = NULL; g_tb_press_idx = -1; }
    if (g_tb_hover_win == win) { g_tb_hover_win = NULL; g_tb_hover_idx = -1; }
    for (int e = 0; e < 4; e++) {
        tb_strip_t *s = tb_validate(win->WinToolbars[e]);
        if (s) s->owner_win = NULL;
        win->WinToolbars[e] = NULL;
    }
}

/* ==================== Public Kernel / toolbar.library Operations ==================== */
APTR win_tb_create(const struct TagItem *tags) {
    tb_strip_t *s = (tb_strip_t *)wb_zalloc(sizeof(tb_strip_t));
    if (!s) return NULL;
    s->magic = TB_STRIP_MAGIC;
    s->dock_edge = tb_tag_get(tags, TBA_DockEdge, TB_DOCK_TOP);
    if (s->dock_edge > TB_DOCK_RIGHT) s->dock_edge = TB_DOCK_TOP;
    s->tile_w = tb_clamp_dim((LONG)tb_tag_get(tags, TBA_TileWidth, TB_DEFAULT_TW), TB_DEFAULT_TW);
    s->tile_h = tb_clamp_dim((LONG)tb_tag_get(tags, TBA_TileHeight, TB_DEFAULT_TH), TB_DEFAULT_TH);
    ULONG p = tb_tag_get(tags, TBA_Padding, TB_DEFAULT_PAD);
    ULONG g = tb_tag_get(tags, TBA_Spacing, TB_DEFAULT_GAP);
    s->pad = (WORD)(p > 16U ? 16U : p);
    s->gap = (WORD)(g > 16U ? 16U : g);
    s->flags = (ULONG)tb_tag_get(tags, TBA_Flags, 0);
    IPTR bg = 0;
    if (tb_tag_has(tags, TBA_BgColor, &bg)) { s->bg_argb = (ULONG)bg; s->has_bg = TRUE; }
    s->visible = TRUE;
    return s;
}

void win_tb_dispose(APTR strip) {
    tb_strip_t *s = tb_validate(strip);
    if (!s) return;
    if (s->owner_win && s->dock_edge < 4U && s->owner_win->WinToolbars[s->dock_edge] == s) {
        win_tb_detach(s->owner_win, s->dock_edge);
    }
    s->magic = 0;
    wb_free(s);
}

BOOL win_tb_add_tile_struct(APTR strip, const struct ToolbarTile *tile) {
    tb_strip_t *s = tb_validate(strip);
    if (!s || !tile || s->tile_cnt >= TB_MAX_TILES) return FALSE;
    tb_tile_entry_t *te = &s->tiles[s->tile_cnt++];
    wb_memset(te, 0, sizeof(*te));
    te->used        = TRUE;
    te->tile_id     = tile->tile_id;
    te->menu_code   = tile->menu_code;
    te->flags       = tile->flags;
    te->gfx_type    = tile->gfx_type;
    te->gfx_data    = tile->gfx_data;
    te->gfx_w       = tile->gfx_w;
    te->gfx_h       = tile->gfx_h;
    te->accent_argb = tile->accent_argb;
    if (tile->label)   wb_strncpy(te->label,   tile->label,   sizeof(te->label) - 1U);
    if (tile->tooltip) wb_strncpy(te->tooltip, tile->tooltip, sizeof(te->tooltip) - 1U);
    if (s->owner_win) s->owner_win->NeedsRedraw = TRUE;
    return TRUE;
}

BOOL win_tb_add_tile_tags(APTR strip, const struct TagItem *tags) {
    if (!tb_validate(strip)) return FALSE;
    struct ToolbarTile t;
    wb_memset(&t, 0, sizeof(t));
    t.tile_id     = (UWORD)tb_tag_get(tags, TBT_ID, 0);
    t.menu_code   = (UWORD)tb_tag_get(tags, TBT_MenuCode, MENUNULL);
    t.flags       = (UWORD)tb_tag_get(tags, TBT_Flags, 0);
    t.gfx_type    = (UWORD)tb_tag_get(tags, TBT_GfxType, TBG_NONE);
    t.gfx_data    = (APTR)(uintptr_t)tb_tag_get(tags, TBT_GfxData, 0);
    t.gfx_w       = (UWORD)tb_tag_get(tags, TBT_GfxWidth, 0);
    t.gfx_h       = (UWORD)tb_tag_get(tags, TBT_GfxHeight, 0);
    t.label       = (const char *)(uintptr_t)tb_tag_get(tags, TBT_Label, 0);
    t.tooltip     = (const char *)(uintptr_t)tb_tag_get(tags, TBT_Tooltip, 0);
    t.accent_argb = (ULONG)tb_tag_get(tags, TBT_AccentColor, 0);
    if (tb_tag_get(tags, TBT_Disabled, 0)) t.flags |= TBF_DISABLED;
    if (tb_tag_get(tags, TBT_Checked, 0))  t.flags |= TBF_CHECKED;
    return win_tb_add_tile_struct(strip, &t);
}

BOOL win_tb_attach(struct Window *win, APTR strip, ULONG dock_edge) {
    tb_strip_t *s = tb_validate(strip);
    if (!win || !s || dock_edge > TB_DOCK_RIGHT) return FALSE;
    if (s->owner_win && s->owner_win != win && s->dock_edge < 4U) {
        win_tb_detach(s->owner_win, s->dock_edge);
    }
    if (win->WinToolbars[dock_edge] && win->WinToolbars[dock_edge] != s) {
        if (win_rb_is_ribbon(win->WinToolbars[dock_edge])) {
            win_rb_detach(win, dock_edge);
        } else {
            tb_strip_t *old = tb_validate(win->WinToolbars[dock_edge]);
            if (old) old->owner_win = NULL;
        }
    }
    s->dock_edge = dock_edge;
    s->owner_win = win;
    win->WinToolbars[dock_edge] = s;
    win_chrome_recalc_borders(win);
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
    return TRUE;
}

BOOL win_tb_detach(struct Window *win, ULONG dock_edge) {
    if (!win || dock_edge > TB_DOCK_RIGHT) return FALSE;
    tb_strip_t *s = tb_validate(win->WinToolbars[dock_edge]);
    if (!s) return FALSE;
    s->owner_win = NULL;
    win->WinToolbars[dock_edge] = NULL;
    if (g_tb_press_win == win && g_tb_press_edge == dock_edge) { g_tb_press_win = NULL; g_tb_press_idx = -1; }
    if (g_tb_hover_win == win && g_tb_hover_edge == dock_edge) { g_tb_hover_win = NULL; g_tb_hover_idx = -1; }
    win_chrome_recalc_borders(win);
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
    return TRUE;
}

static tb_tile_entry_t *tb_find_tile(tb_strip_t *s, UWORD tile_id) {
    if (!s) return NULL;
    for (int i = 0; i < s->tile_cnt; i++) {
        if (s->tiles[i].used && s->tiles[i].tile_id == tile_id) return &s->tiles[i];
    }
    return NULL;
}

ULONG win_tb_set_tile_attrs(APTR strip, UWORD tile_id, const struct TagItem *tags) {
    tb_strip_t *s = tb_validate(strip);
    tb_tile_entry_t *te = tb_find_tile(s, tile_id);
    if (!te || !tags) return 0;
    ULONG cnt = 0;
    const struct TagItem *t = tags;
    int guard = 0;
    while (guard++ < 64 && t->ti_Tag != TAG_DONE) {
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        IPTR v = t->ti_Data;
        switch (t->ti_Tag) {
            case TBT_MenuCode:    te->menu_code = (UWORD)v; cnt++; break;
            case TBT_Flags:       te->flags = (UWORD)v; cnt++; break;
            case TBT_GfxType:     te->gfx_type = (UWORD)v; cnt++; break;
            case TBT_GfxData:     te->gfx_data = (APTR)(uintptr_t)v; cnt++; break;
            case TBT_GfxWidth:    te->gfx_w = (UWORD)v; cnt++; break;
            case TBT_GfxHeight:   te->gfx_h = (UWORD)v; cnt++; break;
            case TBT_AccentColor: te->accent_argb = (ULONG)v; cnt++; break;
            case TBT_Disabled:
                if (v) te->flags |= TBF_DISABLED; else te->flags &= ~TBF_DISABLED;
                cnt++; break;
            case TBT_Checked:
                if (v) te->flags |= TBF_CHECKED; else te->flags &= ~TBF_CHECKED;
                cnt++; break;
            case TBT_Label:
                te->label[0] = '\0';
                if (v) wb_strncpy(te->label, (const char *)(uintptr_t)v, sizeof(te->label) - 1U);
                cnt++; break;
            case TBT_Tooltip:
                te->tooltip[0] = '\0';
                if (v) wb_strncpy(te->tooltip, (const char *)(uintptr_t)v, sizeof(te->tooltip) - 1U);
                cnt++; break;
            default: break;
        }
        t++;
    }
    if (s->owner_win && cnt > 0) {
        s->owner_win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(s->owner_win);
#endif
    }
    return cnt;
}

ULONG win_tb_get_tile_attrs(APTR strip, UWORD tile_id, const struct TagItem *tags) {
    tb_strip_t *s = tb_validate(strip);
    tb_tile_entry_t *te = tb_find_tile(s, tile_id);
    if (!te || !tags) return 0;
    ULONG cnt = 0;
    const struct TagItem *t = tags;
    int guard = 0;
    while (guard++ < 64 && t->ti_Tag != TAG_DONE) {
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        ULONG *out = (ULONG *)(uintptr_t)t->ti_Data;
        if (!out) { t++; continue; }
        switch (t->ti_Tag) {
            case TBT_ID:          *out = (ULONG)te->tile_id; cnt++; break;
            case TBT_MenuCode:    *out = (ULONG)te->menu_code; cnt++; break;
            case TBT_Flags:       *out = (ULONG)te->flags; cnt++; break;
            case TBT_GfxType:     *out = (ULONG)te->gfx_type; cnt++; break;
            case TBT_GfxData:     *out = (ULONG)(uintptr_t)te->gfx_data; cnt++; break;
            case TBT_GfxWidth:    *out = (ULONG)te->gfx_w; cnt++; break;
            case TBT_GfxHeight:   *out = (ULONG)te->gfx_h; cnt++; break;
            case TBT_AccentColor: *out = te->accent_argb; cnt++; break;
            case TBT_Disabled:    *out = (te->flags & TBF_DISABLED) ? 1U : 0U; cnt++; break;
            case TBT_Checked:     *out = (te->flags & TBF_CHECKED) ? 1U : 0U; cnt++; break;
            case TBT_Label:       *out = (ULONG)(uintptr_t)te->label; cnt++; break;
            case TBT_Tooltip:     *out = (ULONG)(uintptr_t)te->tooltip; cnt++; break;
            default: break;
        }
        t++;
    }
    return cnt;
}

BOOL win_tb_set_window_menu(struct Window *win, struct Menu *menu, BOOL attach_to_win) {
    if (!win) return FALSE;
    if (menu) win->MenuStrip = menu;
    win->WinMenuEnabled = attach_to_win ? TRUE : FALSE;
    if (attach_to_win) win->Flags |= WFLG_WINDOWMENU;
    else win->Flags &= ~WFLG_WINDOWMENU;
    win_chrome_recalc_borders(win);
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
    return TRUE;
}

BOOL win_tb_get_window_menu(struct Window *win) {
    return (win && win->WinMenuEnabled) ? TRUE : FALSE;
}

BOOL win_tb_trigger_tile(struct Window *win, ULONG dock_edge, UWORD tile_id) {
    if (!win || dock_edge > TB_DOCK_RIGHT) return FALSE;
    tb_strip_t *s = tb_validate(win->WinToolbars[dock_edge]);
    if (!s) return FALSE;
    for (int i = 0; i < s->tile_cnt; i++) {
        if (s->tiles[i].used && s->tiles[i].tile_id == tile_id) {
            return tb_fire_tile(win, s, i, 0);
        }
    }
    return FALSE;
}

BOOL win_tb_get_strip_rect(struct Window *win, ULONG dock_edge, struct IBox *out_box) {
    if (!win || !out_box) return FALSE;
    LONG rx = 0, ry = 0, rw = 0, rh = 0;
    if (!win_chrome_get_rect(win, dock_edge, &rx, &ry, &rw, &rh)) {
        out_box->Left = out_box->Top = out_box->Width = out_box->Height = 0;
        return FALSE;
    }
    out_box->Left   = (WORD)rx;
    out_box->Top    = (WORD)ry;
    out_box->Width  = (WORD)rw;
    out_box->Height = (WORD)rh;
    return TRUE;
}

BOOL win_tb_set_visible(struct Window *win, ULONG dock_edge, BOOL visible) {
    if (!win || dock_edge > TB_DOCK_RIGHT) return FALSE;
    tb_strip_t *s = tb_validate(win->WinToolbars[dock_edge]);
    if (!s) return FALSE;
    s->visible = visible ? TRUE : FALSE;
    win_chrome_recalc_borders(win);
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
    return TRUE;
}

void win_tb_refresh(struct Window *win) {
    if (!win) return;
    win_chrome_recalc_borders(win);
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
}

ULONG win_tb_ictrl_dispatch(APTR object, const struct TagItem *tags) {
    IPTR op = 0;
    if (!tb_tag_has(tags, TB_ICTRL_OP, &op)) return 0;
    IPTR a0 = tb_tag_get(tags, TB_ICTRL_ARG0, 0);
    IPTR a1 = tb_tag_get(tags, TB_ICTRL_ARG1, 0);
    IPTR a2 = tb_tag_get(tags, TB_ICTRL_ARG2, 0);
    IPTR a3 = tb_tag_get(tags, TB_ICTRL_ARG3, 0);
    ULONG *outp = (ULONG *)(uintptr_t)tb_tag_get(tags, TB_ICTRL_OUT, 0);
    (void)a3;
    IPTR res = 0;
    switch ((ULONG)op) {
        case TB_OP_CREATE:
            res = (IPTR)(uintptr_t)win_tb_create((const struct TagItem *)(uintptr_t)(a0 ? a0 : (IPTR)(uintptr_t)object));
            break;
        case TB_OP_DISPOSE:
            win_tb_dispose((APTR)(uintptr_t)(a0 ? a0 : (IPTR)(uintptr_t)object));
            res = 1U;
            break;
        case TB_OP_ADDTILE_TAGS:
            res = (IPTR)win_tb_add_tile_tags((APTR)(uintptr_t)a0, (const struct TagItem *)(uintptr_t)a1);
            break;
        case TB_OP_ADDTILE_STRUCT:
            res = (IPTR)win_tb_add_tile_struct((APTR)(uintptr_t)a0, (const struct ToolbarTile *)(uintptr_t)a1);
            break;
        case TB_OP_ATTACH:
            res = (IPTR)win_tb_attach((struct Window *)(uintptr_t)a0, (APTR)(uintptr_t)a1, (ULONG)a2);
            break;
        case TB_OP_DETACH:
            res = (IPTR)win_tb_detach((struct Window *)(uintptr_t)a0, (ULONG)a1);
            break;
        case TB_OP_SETATTRS:
            res = (IPTR)win_tb_set_tile_attrs((APTR)(uintptr_t)a0, (UWORD)a1, (const struct TagItem *)(uintptr_t)a2);
            break;
        case TB_OP_GETATTRS:
            res = (IPTR)win_tb_get_tile_attrs((APTR)(uintptr_t)a0, (UWORD)a1, (const struct TagItem *)(uintptr_t)a2);
            break;
        case TB_OP_SETWINMENU:
            res = (IPTR)win_tb_set_window_menu((struct Window *)(uintptr_t)a0,
                                               (struct Menu *)(uintptr_t)a1, (BOOL)(a2 != 0));
            break;
        case TB_OP_GETWINMENU:
            res = (IPTR)win_tb_get_window_menu((struct Window *)(uintptr_t)a0);
            break;
        case TB_OP_TRIGGER:
            res = (IPTR)win_tb_trigger_tile((struct Window *)(uintptr_t)a0, (ULONG)a1, (UWORD)a2);
            break;
        case TB_OP_GETRECT:
            res = (IPTR)win_tb_get_strip_rect((struct Window *)(uintptr_t)a0, (ULONG)a1, (struct IBox *)(uintptr_t)a2);
            break;
        case TB_OP_SETVISIBLE:
            res = (IPTR)win_tb_set_visible((struct Window *)(uintptr_t)a0, (ULONG)a1, (BOOL)(a2 != 0));
            break;
        case TB_OP_REFRESH:
            win_tb_refresh((struct Window *)(uintptr_t)a0);
            res = 1U;
            break;
        case TB_OP_OPENWINMENU:
#ifdef PFS3_FREESTANDING
            intuition_open_win_menu((struct Window *)(uintptr_t)a0, (int)(LONG)a1);
#else
            if (g_host_menu_sink) g_host_menu_sink((struct Window *)(uintptr_t)a0, (int)(LONG)a1);
#endif
            res = 1U;
            break;
        default:
            break;
    }
    if (outp) *outp = (ULONG)res;
    return (ULONG)res;
}
