/* Clean-room Ribbon & Tabbed Icon/Text Toolbar Engine (ribbon.library v47.1).
 * Supports MS Word-style Ribbons (RBM_RIBBON) with App/File tab, contextual tabs,
 * collapsible body, group captions, 4 item layouts (RBL_LARGE, RBL_SMALL_STACK,
 * RBL_SMALL_ICON, RBL_TEXT_ONLY), separators, toggles, radio groups, dropdown
 * indicators, and tooltips; plus Tabbed Icon/Text Toolbars (RBM_TABBED) with
 * 4 display styles (RBS_ICON_TEXT_BELOW/RIGHT, RBS_ICON_ONLY, RBS_TEXT_ONLY).
 *
 * Pure C11: zero __attribute__, zero VLAs, zero 64-bit div/mod, heap-allocated.
 * Reuses struct Window.WinToolbars[0..1] via RB_RIBBON_MAGIC (0 ABI change).
 */
#include "wb_port.h"
#include "intuition/intuition.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "utility/tagitem.h"
#include "libraries/toolbar.h"
#include "libraries/ribbon.h"

#define RB_RIBBON_MAGIC 0x52424E31U /* "RBN1" */
#define RB_SEP_W        7
#define RB_CHEVRON_W    20
#define RB_ITEM_INITCAP 12

typedef struct rb_item_entry {
    BOOL  used;
    UWORD item_id;
    UWORD menu_code;
    UWORD layout;
    UWORD flags;
    UWORD radio_group;
    UWORD gfx_type;
    APTR  gfx_data;
    UWORD gfx_w;
    UWORD gfx_h;
    UWORD min_w;
    ULONG accent_argb;
    char  label[24];
    char  tooltip[64];
} rb_item_entry_t;

typedef struct rb_group_entry {
    BOOL  used;
    UWORD group_id;
    UWORD flags;
    char  label[24];
    int   item_cnt;
    int   item_cap;
    rb_item_entry_t *items;
} rb_group_entry_t;

typedef struct rb_tab_entry {
    BOOL  used;
    UWORD tab_id;
    UWORD flags;
    UWORD gfx_type;
    APTR  gfx_data;
    ULONG accent_argb;
    char  label[24];
    char  tooltip[64];
    int   group_cnt;
    rb_group_entry_t *groups[RB_MAX_GROUPS];
} rb_tab_entry_t;

typedef struct rb_ribbon {
    ULONG magic;
    ULONG mode;
    ULONG dock_edge;
    ULONG display_style;
    WORD  row_h;
    ULONG flags;
    ULONG bg_argb;
    BOOL  has_bg;
    ULONG accent_argb;
    BOOL  has_accent;
    BOOL  visible;
    UWORD active_tab_id;
    struct Window *owner_win;
    int   tab_cnt;
    rb_tab_entry_t *tabs[RB_MAX_TABS];
} rb_ribbon_t;

typedef struct rb_hit {
    int kind;   /* 0=none, 1=tab, 2=chevron, 3=item */
    int tab_idx;
    int grp_idx;
    int item_idx;
} rb_hit_t;

typedef struct rb_rect {
    LONG x, y, w, h;
} rb_rect_t;

/* Active interactive state */
static struct Window *g_rb_press_win = NULL;
static ULONG          g_rb_press_edge = 0;
static rb_hit_t       g_rb_press_hit = { 0, -1, -1, -1 };

static struct Window *g_rb_hover_win = NULL;
static ULONG          g_rb_hover_edge = 0;
static rb_hit_t       g_rb_hover_hit = { 0, -1, -1, -1 };

/* Double-click active tab collapse tracking */
static struct Window *g_rb_last_tab_win = NULL;
static UWORD          g_rb_last_tab_id = 0xFFFFU;
static ULONG          g_rb_last_tab_tick = 0;

static rb_ribbon_t *rb_validate(APTR p) {
    rb_ribbon_t *r = (rb_ribbon_t *)p;
    if (!r || r->magic != RB_RIBBON_MAGIC) return NULL;
    return r;
}

static IPTR rb_tag_get(const struct TagItem *tags, Tag id, IPTR def_val) {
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

static BOOL rb_tag_has(const struct TagItem *tags, Tag id, IPTR *out_val) {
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

static WORD rb_clamp_row_h(LONG v) {
    if (v <= 0) return RB_TABBED_DEF_ROW;
    if (v < 24) return 24;
    if (v > 48) return 48;
    return (WORD)v;
}

static void rb_bevel_cols(ULONG bg, ULONG *out_hi, ULONG *out_sh) {
#ifdef PFS3_FREESTANDING
    intuition_theme_bevel_colors(bg, out_hi, out_sh);
#else
    if (out_hi) *out_hi = gfx_argb_shade(bg, 48);
    if (out_sh) *out_sh = gfx_argb_shade(bg, -64);
#endif
}

static ULONG rb_contrast_fg(ULONG bg) {
    return (gfx_argb_luma(bg) < 128) ? 0xFFFFFFFFU : 0xFF141820U;
}

static LONG rb_text_w(struct RastPort *rp, const char *s) {
    if (!s || !s[0]) return 0;
    LONG len = (LONG)wb_strlen(s);
    if (!rp) return len * 8;
    WORD w = TextLength(rp, s, (ULONG)len);
    return (w > 0) ? (LONG)w : (len * 8);
}

static void rb_draw_chevron_down(struct RastPort *rp, LONG cx, LONG cy, ULONG col) {
    gfx_draw_line_argb(rp, cx - 3, cy - 1, cx, cy + 2, col);
    gfx_draw_line_argb(rp, cx, cy + 2, cx + 3, cy - 1, col);
    gfx_draw_line_argb(rp, cx - 2, cy - 1, cx, cy + 1, col);
    gfx_draw_line_argb(rp, cx, cy + 1, cx + 2, cy - 1, col);
}

static void rb_draw_chevron_up(struct RastPort *rp, LONG cx, LONG cy, ULONG col) {
    gfx_draw_line_argb(rp, cx - 3, cy + 2, cx, cy - 1, col);
    gfx_draw_line_argb(rp, cx, cy - 1, cx + 3, cy + 2, col);
    gfx_draw_line_argb(rp, cx - 2, cy + 2, cx, cy, col);
    gfx_draw_line_argb(rp, cx, cy, cx + 2, cy + 2, col);
}

static void rb_free_group(rb_group_entry_t *g) {
    if (!g) return;
    if (g->items) {
        wb_free(g->items);
        g->items = NULL;
    }
    wb_free(g);
}

static void rb_free_tab(rb_tab_entry_t *t) {
    if (!t) return;
    for (int i = 0; i < t->group_cnt; i++) {
        rb_free_group(t->groups[i]);
        t->groups[i] = NULL;
    }
    wb_free(t);
}

static int rb_find_tab_idx(const rb_ribbon_t *r, UWORD tab_id) {
    if (!r) return -1;
    for (int i = 0; i < r->tab_cnt; i++) {
        if (r->tabs[i] && r->tabs[i]->used && r->tabs[i]->tab_id == tab_id) return i;
    }
    return -1;
}

static rb_group_entry_t *rb_find_group(const rb_tab_entry_t *t, UWORD group_id) {
    if (!t) return NULL;
    for (int i = 0; i < t->group_cnt; i++) {
        if (t->groups[i] && t->groups[i]->used && t->groups[i]->group_id == group_id) {
            return t->groups[i];
        }
    }
    return NULL;
}

static rb_item_entry_t *rb_find_item_in_ribbon(const rb_ribbon_t *r, UWORD item_id,
                                                rb_tab_entry_t **out_tab,
                                                rb_group_entry_t **out_grp) {
    if (!r) return NULL;
    for (int ti = 0; ti < r->tab_cnt; ti++) {
        rb_tab_entry_t *t = r->tabs[ti];
        if (!t || !t->used) continue;
        for (int gi = 0; gi < t->group_cnt; gi++) {
            rb_group_entry_t *g = t->groups[gi];
            if (!g || !g->used) continue;
            for (int ii = 0; ii < g->item_cnt; ii++) {
                if (g->items[ii].used && g->items[ii].item_id == item_id) {
                    if (out_tab) *out_tab = t;
                    if (out_grp) *out_grp = g;
                    return &g->items[ii];
                }
            }
        }
    }
    return NULL;
}

static void rb_ensure_active_tab(rb_ribbon_t *r) {
    if (!r || r->tab_cnt <= 0) {
        if (r) r->active_tab_id = 0;
        return;
    }
    int cur = rb_find_tab_idx(r, r->active_tab_id);
    if (cur >= 0 && r->tabs[cur] && r->tabs[cur]->used &&
        !(r->tabs[cur]->flags & (RBTF_APPBUTTON | RBTF_DISABLED))) {
        return;
    }
    /* Prefer first non-app, non-disabled tab, else keep valid fallback or first enabled tab */
    for (int i = 0; i < r->tab_cnt; i++) {
        rb_tab_entry_t *t = r->tabs[i];
        if (t && t->used && !(t->flags & (RBTF_APPBUTTON | RBTF_DISABLED))) {
            r->active_tab_id = t->tab_id;
            return;
        }
    }
    if (cur >= 0) return;
    for (int i = 0; i < r->tab_cnt; i++) {
        rb_tab_entry_t *t = r->tabs[i];
        if (t && t->used && !(t->flags & RBTF_DISABLED)) {
            r->active_tab_id = t->tab_id;
            return;
        }
    }
    if (r->tabs[0]) r->active_tab_id = r->tabs[0]->tab_id;
}

static BOOL rb_is_small_layout(ULONG layout) {
    return (layout == RBL_SMALL_STACK || layout == RBL_SMALL_ICON || layout == RBL_TEXT_ONLY);
}

static LONG rb_tab_width(struct RastPort *rp, const rb_tab_entry_t *t) {
    LONG tw = rb_text_w(rp, t->label);
    LONG extra = (t->gfx_type != RBG_NONE) ? 16 : 0;
    LONG dot = (t->flags & RBTF_NOTIFY) ? 8 : 0;
    LONG w = tw + 18 + extra + dot;
    if (t->flags & RBTF_APPBUTTON) {
        if (w < 46) w = 46;
    } else {
        if (w < 42) w = 42;
    }
    return w;
}

static LONG rb_item_width_ribbon(struct RastPort *rp, const rb_item_entry_t *it, BOOL three_row) {
    if (it->flags & RBF_SEPARATOR) return RB_SEP_W;
    LONG dd = (it->flags & RBF_DROPDOWN) ? 10 : 0;
    LONG lw = rb_text_w(rp, it->label);
    LONG w = 0;
    switch (it->layout) {
        case RBL_LARGE:
            w = (lw + 10 > 38) ? (lw + 10) : 38;
            if (it->flags & RBF_DROPDOWN) w += 4;
            break;
        case RBL_SMALL_STACK: {
            LONG ic = three_row ? 12 : 14;
            w = 4 + ic + (lw ? (4 + lw) : 0) + dd + 4;
            if (w < 24) w = 24;
            break;
        }
        case RBL_SMALL_ICON:
            w = 22 + dd;
            break;
        case RBL_TEXT_ONLY:
            w = lw + 12 + dd;
            if (w < 26) w = 26;
            break;
        default:
            w = 38;
            break;
    }
    if ((LONG)it->min_w > w) w = (LONG)it->min_w;
    return w;
}

static LONG rb_item_width_tabbed(struct RastPort *rp, const rb_ribbon_t *r,
                                 const rb_item_entry_t *it) {
    if (it->flags & RBF_SEPARATOR) return RB_SEP_W;
    LONG dd = (it->flags & RBF_DROPDOWN) ? 10 : 0;
    LONG lw = rb_text_w(rp, it->label);
    LONG rh = r->row_h - 4;
    LONG w = 0;
    switch (r->display_style) {
        case RBS_ICON_TEXT_BELOW:
            w = (lw + 10 > 36) ? (lw + 10) : 36;
            w += dd;
            break;
        case RBS_ICON_TEXT_RIGHT:
            w = 4 + 16 + (lw ? (4 + lw) : 0) + dd + 4;
            if (w < 28) w = 28;
            break;
        case RBS_ICON_ONLY:
            w = rh + dd;
            if (w < 24) w = 24;
            break;
        case RBS_TEXT_ONLY:
            w = lw + 14 + dd;
            if (w < 30) w = 30;
            break;
        default:
            w = 36;
            break;
    }
    if ((LONG)it->min_w > w) w = (LONG)it->min_w;
    return w;
}

static void rb_draw_item_gfx(struct RastPort *rp, const rb_item_entry_t *it,
                             LONG gx, LONG gy, LONG gw, LONG gh,
                             ULONG acc, BOOL disabled) {
    if (gw < 4 || gh < 4) return;
    if (it->gfx_type == RBG_ARGB32 && it->gfx_data && it->gfx_w > 0 && it->gfx_h > 0) {
        LONG dw = it->gfx_w, dh = it->gfx_h;
        if (dw > gw) { dh = (dh * gw) / dw; dw = gw; }
        if (dh > gh) { dw = (dw * gh) / dh; dh = gh; }
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        LONG ix = gx + (gw - dw) / 2;
        LONG iy = gy + (gh - dh) / 2;
        if (dw == (LONG)it->gfx_w && dh == (LONG)it->gfx_h) {
            gfx_blit_argb_alpha(rp, ix, iy, dw, dh, (const ULONG *)it->gfx_data, (LONG)it->gfx_w);
        } else {
            gfx_blit_argb_scaled(rp, ix, iy, dw, dh, (const ULONG *)it->gfx_data,
                                 (LONG)it->gfx_w, (LONG)it->gfx_h);
        }
    } else if (it->gfx_type == RBG_IMAGE && it->gfx_data) {
#ifdef PFS3_FREESTANDING
        extern void DrawImage(struct RastPort *rp, struct Image *img, LONG lo, LONG to);
        DrawImage(rp, (struct Image *)it->gfx_data, gx, gy);
#endif
    } else if (it->gfx_type == RBG_BUILTIN && it->gfx_data) {
        win_tb_draw_builtin_icon(rp, (ULONG)(uintptr_t)it->gfx_data, gx, gy, gw, gh,
                                 it->accent_argb ? it->accent_argb : acc, disabled);
    }
}

/* Unified layout + draw / hit-test engine so hit rects always match pixels exactly. */
static void rb_layout_and_exec(struct Window *win, rb_ribbon_t *r, struct RastPort *rp,
                               LONG sx, LONG sy, LONG rw, LONG rh,
                               BOOL do_draw, LONG test_x, LONG test_y,
                               rb_hit_t *out_hit,
                               const char **out_tip, LONG *out_tip_x, LONG *out_tip_y) {
    if (!r || rw <= 0 || rh <= 0) return;
    if (out_hit) { out_hit->kind = 0; out_hit->tab_idx = -1; out_hit->grp_idx = -1; out_hit->item_idx = -1; }

    rx_theme_t th;
    rx_get_theme(&th);
    ULONG def_bg = rp ? gfx_pen_to_argb(rp, 0) : 0xFFE2E6ECU;
    ULONG bg = r->has_bg ? r->bg_argb : gfx_argb_shade(def_bg, 10);
    ULONG tab_bar_bg = gfx_argb_shade(bg, -12);
    ULONG acc = r->has_accent ? r->accent_argb : (th.has_ext_colors ? th.menu_hi_bg : 0xFF2B579AU);
    ULONG hi = 0, sh = 0;
    rb_bevel_cols(bg, &hi, &sh);
    ULONG fg = rb_contrast_fg(bg);
    ULONG muted_fg = gfx_argb_shade(bg, (gfx_argb_luma(bg) < 128) ? 80 : -92);
    ULONG dis_fg = gfx_argb_shade(bg, (gfx_argb_luma(bg) < 128) ? 50 : -60);
    BOOL collapsed = (r->flags & RBAF_COLLAPSED) != 0;
    LONG base_y_off = (rp && rp->TxBaseline) ? (LONG)rp->TxBaseline : 7;

    if (do_draw && rp) {
        gfx_fill_gradient_v_argb(rp, sx, sy, rw, RB_TAB_BAR_H,
                                 gfx_argb_shade(tab_bar_bg, 8), tab_bar_bg);
        if (!collapsed) {
            gfx_fill_gradient_v_argb(rp, sx, sy + RB_TAB_BAR_H, rw, rh - RB_TAB_BAR_H,
                                     gfx_argb_shade(bg, 10), gfx_argb_shade(bg, -6));
        }
        /* Separator line along bottom of tab bar (active tab will overdraw its own segment) */
        gfx_fill_rect_argb(rp, sx, sy + RB_TAB_BAR_H - 1, rw, 1, sh);
        if (r->dock_edge == RB_DOCK_TOP) {
            gfx_fill_rect_argb(rp, sx, sy + rh - 1, rw, 1, sh);
        } else {
            gfx_fill_rect_argb(rp, sx, sy, rw, 1, hi);
        }
    }

    /* Collapse / expand chevron on the right of the tab bar */
    LONG chev_x = sx + rw - RB_CHEVRON_W - 2;
    LONG max_tab_x = (r->flags & RBAF_COLLAPSIBLE) ? (chev_x - 2) : (sx + rw - 2);
    if (r->flags & RBAF_COLLAPSIBLE) {
        LONG cy = sy + 2, ch = RB_TAB_BAR_H - 4;
        if (!do_draw) {
            if (test_x >= chev_x && test_x < chev_x + RB_CHEVRON_W &&
                test_y >= cy && test_y < cy + ch) {
                if (out_hit) { out_hit->kind = 2; out_hit->tab_idx = -1; }
                return;
            }
        } else if (rp) {
            BOOL hov = (g_rb_hover_win == win && g_rb_hover_edge == r->dock_edge &&
                        g_rb_hover_hit.kind == 2);
            BOOL prs = (g_rb_press_win == win && g_rb_press_edge == r->dock_edge &&
                        g_rb_press_hit.kind == 2);
            if (prs) {
                gfx_fill_rect_argb(rp, chev_x, cy, RB_CHEVRON_W, ch, gfx_argb_shade(bg, -18));
                gfx_draw_bevel(rp, chev_x, cy, RB_CHEVRON_W, ch, TRUE, hi, sh);
            } else if (hov) {
                gfx_fill_rect_argb(rp, chev_x, cy, RB_CHEVRON_W, ch, gfx_argb_shade(bg, 18));
                gfx_draw_bevel(rp, chev_x, cy, RB_CHEVRON_W, ch, FALSE, hi, sh);
                if (out_tip && (r->flags & RBAF_SHOWTOOLTIPS)) {
                    *out_tip = collapsed ? "Expand Ribbon" : "Collapse Ribbon";
                    if (out_tip_x) *out_tip_x = chev_x - 60;
                    if (out_tip_y) *out_tip_y = sy + RB_TAB_BAR_H + 2;
                }
            }
            if (collapsed) rb_draw_chevron_down(rp, chev_x + RB_CHEVRON_W / 2, sy + RB_TAB_BAR_H / 2, fg);
            else           rb_draw_chevron_up(rp, chev_x + RB_CHEVRON_W / 2, sy + RB_TAB_BAR_H / 2, fg);
        }
    }

    /* 1. Tab bar */
    LONG tx = sx + 4;
    int active_idx = -1;
    for (int ti = 0; ti < r->tab_cnt; ti++) {
        rb_tab_entry_t *t = r->tabs[ti];
        if (!t || !t->used) continue;
        LONG tw = rb_tab_width(rp, t);
        if (tx + tw > max_tab_x) break;
        BOOL is_act = (t->tab_id == r->active_tab_id);
        if (is_act) active_idx = ti;
        BOOL is_app = (t->flags & RBTF_APPBUTTON) != 0;
        BOOL is_ctx = (t->flags & RBTF_CONTEXTUAL) != 0;
        BOOL is_dis = (t->flags & RBTF_DISABLED) != 0;
        LONG ty = sy + 2;
        LONG th_h = RB_TAB_BAR_H - 2;

        if (!do_draw) {
            if (test_x >= tx && test_x < tx + tw && test_y >= ty && test_y < sy + RB_TAB_BAR_H) {
                if (out_hit) { out_hit->kind = 1; out_hit->tab_idx = ti; }
                return;
            }
        } else if (rp) {
            BOOL hov = (!is_dis && g_rb_hover_win == win && g_rb_hover_edge == r->dock_edge &&
                        g_rb_hover_hit.kind == 1 && g_rb_hover_hit.tab_idx == ti);
            ULONG t_acc = t->accent_argb ? t->accent_argb : (is_ctx ? 0xFFC86420U : acc);
            if (is_app) {
                ULONG abg = hov ? gfx_argb_shade(t_acc, 24) : t_acc;
                gfx_fill_gradient_v_argb(rp, tx, ty, tw, th_h - 1,
                                         gfx_argb_shade(abg, 20), gfx_argb_shade(abg, -14));
                gfx_draw_bevel(rp, tx, ty, tw, th_h - 1, is_act && !collapsed,
                               gfx_argb_shade(abg, 50), gfx_argb_shade(abg, -40));
            } else if (is_act && !collapsed) {
                /* Seamless merge into command band */
                gfx_fill_rect_argb(rp, tx, ty, tw, th_h + 1, gfx_argb_shade(bg, 10));
                gfx_fill_rect_argb(rp, tx, ty, tw, 1, hi);
                gfx_fill_rect_argb(rp, tx, ty, 1, th_h, hi);
                gfx_fill_rect_argb(rp, tx + tw - 1, ty, 1, th_h, sh);
                if (is_ctx) gfx_fill_rect_argb(rp, tx, ty, tw, 3, t_acc);
            } else if (is_act && collapsed) {
                gfx_fill_rect_argb(rp, tx, ty, tw, th_h - 1, gfx_argb_shade(bg, 10));
                gfx_draw_bevel(rp, tx, ty, tw, th_h - 1, FALSE, hi, sh);
                if (is_ctx) gfx_fill_rect_argb(rp, tx, ty, tw, 3, t_acc);
            } else {
                if (is_ctx) {
                    gfx_fill_rect_argb(rp, tx, ty, tw, th_h - 1,
                                       gfx_argb_shade(tab_bar_bg, hov ? 18 : 6));
                    gfx_fill_rect_argb(rp, tx, ty, tw, 3, t_acc);
                } else if (hov) {
                    gfx_fill_rect_argb(rp, tx, ty, tw, th_h - 1, gfx_argb_shade(bg, 14));
                    gfx_fill_rect_argb(rp, tx, ty, tw, 1, hi);
                    gfx_fill_rect_argb(rp, tx, ty, 1, th_h - 1, hi);
                    gfx_fill_rect_argb(rp, tx + tw - 1, ty, 1, th_h - 1, sh);
                }
            }
            if (hov && t->tooltip[0] && out_tip && (r->flags & RBAF_SHOWTOOLTIPS)) {
                *out_tip = t->tooltip;
                if (out_tip_x) *out_tip_x = tx;
                if (out_tip_y) *out_tip_y = sy + RB_TAB_BAR_H + 2;
            }
            LONG lx = tx + 9;
            if (t->gfx_type == RBG_BUILTIN && t->gfx_data) {
                win_tb_draw_builtin_icon(rp, (ULONG)(uintptr_t)t->gfx_data,
                                         tx + 5, ty + 3, 12, 12, t_acc, is_dis);
                lx = tx + 20;
            }
            ULONG tcol = is_dis ? dis_fg : (is_app ? rb_contrast_fg(t_acc) : fg);
            LONG ly = ty + (th_h + base_y_off) / 2;
            if (ly > sy + RB_TAB_BAR_H - 4) ly = sy + RB_TAB_BAR_H - 4;
            gfx_draw_text_argb(rp, lx, ly, t->label, -1, tcol, 0, FALSE);
            if (t->flags & RBTF_NOTIFY) {
                gfx_fill_rect_argb(rp, tx + tw - 8, ty + 5, 4, 4, 0xFFE84838U);
            }
        }
        tx += tw + 2;
    }

    if (collapsed || active_idx < 0) return;
    rb_tab_entry_t *atab = r->tabs[active_idx];
    if (!atab) return;

    LONG band_y = sy + RB_TAB_BAR_H;
    LONG band_h = rh - RB_TAB_BAR_H;
    if (band_h <= 4) return;

    /* Helper lambda-style loop over groups and items */
    LONG gx = sx + 6;
    for (int gi = 0; gi < atab->group_cnt; gi++) {
        rb_group_entry_t *g = atab->groups[gi];
        if (!g || !g->used) continue;
        if (gx >= sx + rw - 4) break;
        LONG grp_x0 = gx;

        if (r->mode == RBM_TABBED) {
            /* Single horizontal row adapting to display_style */
            LONG iy = band_y + 2;
            LONG ih = band_h - 4;
            for (int ii = 0; ii < g->item_cnt; ii++) {
                rb_item_entry_t *it = &g->items[ii];
                if (!it->used) continue;
                LONG iw = rb_item_width_tabbed(rp, r, it);
                if (gx + iw > sx + rw - 4) break;
                if (it->flags & RBF_SEPARATOR) {
                    if (do_draw && rp) {
                        gfx_fill_rect_argb(rp, gx + iw / 2 - 1, iy + 3, 1, ih - 6, sh);
                        gfx_fill_rect_argb(rp, gx + iw / 2,     iy + 3, 1, ih - 6, hi);
                    }
                    gx += iw + 2;
                    continue;
                }
                if (!do_draw) {
                    if (test_x >= gx && test_x < gx + iw && test_y >= iy && test_y < iy + ih) {
                        if (out_hit) { out_hit->kind = 3; out_hit->tab_idx = active_idx; out_hit->grp_idx = gi; out_hit->item_idx = ii; }
                        return;
                    }
                } else if (rp) {
                    BOOL dis = (it->flags & RBF_DISABLED) != 0;
                    BOOL chk = (it->flags & RBF_CHECKED) != 0;
                    BOOL hov = (!dis && g_rb_hover_win == win && g_rb_hover_edge == r->dock_edge &&
                                g_rb_hover_hit.kind == 3 && g_rb_hover_hit.tab_idx == active_idx &&
                                g_rb_hover_hit.grp_idx == gi && g_rb_hover_hit.item_idx == ii);
                    BOOL prs = (!dis && g_rb_press_win == win && g_rb_press_edge == r->dock_edge &&
                                g_rb_press_hit.kind == 3 && g_rb_press_hit.tab_idx == active_idx &&
                                g_rb_press_hit.grp_idx == gi && g_rb_press_hit.item_idx == ii);
                    if (prs || chk) {
                        gfx_fill_rect_argb(rp, gx, iy, iw, ih,
                                           chk ? gfx_argb_shade(acc, 64) : gfx_argb_shade(bg, -20));
                        gfx_draw_bevel(rp, gx, iy, iw, ih, TRUE, hi, sh);
                    } else if (hov) {
                        gfx_fill_rect_argb(rp, gx, iy, iw, ih, gfx_argb_shade(bg, 22));
                        gfx_draw_bevel(rp, gx, iy, iw, ih, FALSE, hi, sh);
                    }
                    if (hov && it->tooltip[0] && out_tip && (r->flags & RBAF_SHOWTOOLTIPS)) {
                        *out_tip = it->tooltip;
                        if (out_tip_x) *out_tip_x = gx;
                        if (out_tip_y) *out_tip_y = iy + ih + 2;
                    }
                    LONG po = prs ? 1 : 0;
                    LONG dd_w = (it->flags & RBF_DROPDOWN) ? 9 : 0;
                    ULONG tc = dis ? dis_fg : fg;
                    if (r->display_style == RBS_ICON_TEXT_BELOW) {
                        LONG isz = (ih - 14 > 18) ? 18 : ((ih - 14 < 10) ? 10 : (ih - 14));
                        rb_draw_item_gfx(rp, it, gx + (iw - dd_w - isz) / 2 + po, iy + 2 + po,
                                         isz, isz, acc, dis);
                        if (it->label[0]) {
                            LONG lw = rb_text_w(rp, it->label);
                            gfx_draw_text_argb(rp, gx + (iw - dd_w - lw) / 2 + po,
                                               iy + ih - 3 + po, it->label, -1, tc, 0, FALSE);
                        }
                    } else if (r->display_style == RBS_ICON_TEXT_RIGHT) {
                        LONG isz = 16;
                        LONG lw = rb_text_w(rp, it->label);
                        LONG cw = isz + (lw ? (4 + lw) : 0);
                        LONG ix = gx + (iw - dd_w - cw) / 2 + po;
                        rb_draw_item_gfx(rp, it, ix, iy + (ih - isz) / 2 + po, isz, isz, acc, dis);
                        if (lw) {
                            gfx_draw_text_argb(rp, ix + isz + 4,
                                               iy + (ih + base_y_off) / 2 + po,
                                               it->label, -1, tc, 0, FALSE);
                        }
                    } else if (r->display_style == RBS_ICON_ONLY) {
                        LONG isz = (ih - 6 > 24) ? 24 : (ih - 6);
                        rb_draw_item_gfx(rp, it, gx + (iw - dd_w - isz) / 2 + po,
                                         iy + (ih - isz) / 2 + po, isz, isz, acc, dis);
                    } else { /* RBS_TEXT_ONLY */
                        LONG lw = rb_text_w(rp, it->label);
                        gfx_draw_text_argb(rp, gx + (iw - dd_w - lw) / 2 + po,
                                           iy + (ih + base_y_off) / 2 + po,
                                           it->label, -1, tc, 0, FALSE);
                    }
                    if (it->flags & RBF_DROPDOWN) {
                        rb_draw_chevron_down(rp, gx + iw - 5 + po, iy + ih / 2 + po, tc);
                    }
                }
                gx += iw + 2;
            }
        } else {
            /* RBM_RIBBON: 50px body + 14px group footer */
            LONG body_h = RB_RIBBON_BODY_H;
            int ii = 0;
            while (ii < g->item_cnt) {
                rb_item_entry_t *it = &g->items[ii];
                if (!it->used) { ii++; continue; }
                if (gx >= sx + rw - 6) break;

                if (it->flags & RBF_SEPARATOR) {
                    if (do_draw && rp) {
                        gfx_fill_rect_argb(rp, gx + RB_SEP_W / 2 - 1, band_y + 4, 1, body_h - 8, sh);
                        gfx_fill_rect_argb(rp, gx + RB_SEP_W / 2,     band_y + 4, 1, body_h - 8, hi);
                    }
                    gx += RB_SEP_W + 2;
                    ii++;
                    continue;
                }

                if (it->layout == RBL_LARGE) {
                    LONG iw = rb_item_width_ribbon(rp, it, FALSE);
                    LONG iy = band_y + 2;
                    LONG ih = body_h - 4; /* 46px */
                    if (gx + iw > sx + rw - 4) break;
                    if (!do_draw) {
                        if (test_x >= gx && test_x < gx + iw && test_y >= iy && test_y < iy + ih) {
                            if (out_hit) { out_hit->kind = 3; out_hit->tab_idx = active_idx; out_hit->grp_idx = gi; out_hit->item_idx = ii; }
                            return;
                        }
                    } else if (rp) {
                        BOOL dis = (it->flags & RBF_DISABLED) != 0;
                        BOOL chk = (it->flags & RBF_CHECKED) != 0;
                        BOOL hov = (!dis && g_rb_hover_win == win && g_rb_hover_edge == r->dock_edge &&
                                    g_rb_hover_hit.kind == 3 && g_rb_hover_hit.tab_idx == active_idx &&
                                    g_rb_hover_hit.grp_idx == gi && g_rb_hover_hit.item_idx == ii);
                        BOOL prs = (!dis && g_rb_press_win == win && g_rb_press_edge == r->dock_edge &&
                                    g_rb_press_hit.kind == 3 && g_rb_press_hit.tab_idx == active_idx &&
                                    g_rb_press_hit.grp_idx == gi && g_rb_press_hit.item_idx == ii);
                        if (prs || chk) {
                            gfx_fill_rect_argb(rp, gx, iy, iw, ih,
                                               chk ? gfx_argb_shade(acc, 64) : gfx_argb_shade(bg, -20));
                            gfx_draw_bevel(rp, gx, iy, iw, ih, TRUE, hi, sh);
                        } else if (hov) {
                            gfx_fill_rect_argb(rp, gx, iy, iw, ih, gfx_argb_shade(bg, 22));
                            gfx_draw_bevel(rp, gx, iy, iw, ih, FALSE, hi, sh);
                        }
                        if (hov && it->tooltip[0] && out_tip && (r->flags & RBAF_SHOWTOOLTIPS)) {
                            *out_tip = it->tooltip;
                            if (out_tip_x) *out_tip_x = gx;
                            if (out_tip_y) *out_tip_y = band_y + body_h + 2;
                        }
                        LONG po = prs ? 1 : 0;
                        ULONG tc = dis ? dis_fg : fg;
                        BOOL has_dd = (it->flags & RBF_DROPDOWN) != 0;
                        LONG isz = has_dd ? 22 : 24;
                        rb_draw_item_gfx(rp, it, gx + (iw - isz) / 2 + po,
                                         iy + (has_dd ? 1 : 3) + po, isz, isz, acc, dis);
                        if (it->label[0]) {
                            LONG lw = rb_text_w(rp, it->label);
                            LONG lcx = gx + (iw - lw) / 2 + po;
                            if (lcx < gx + 2) lcx = gx + 2;
                            gfx_draw_text_argb(rp, lcx, iy + ih - (has_dd ? 9 : 6) + po,
                                               it->label, -1, tc, 0, FALSE);
                        }
                        if (has_dd) {
                            rb_draw_chevron_down(rp, gx + iw / 2 + po, iy + ih - 3 + po, tc);
                        }
                    }
                    gx += iw + 2;
                    ii++;
                } else {
                    /* Pack consecutive small items into a 2-row or 3-row column */
                    int run = 0;
                    int all_stack = 1;
                    for (int k = ii; k < g->item_cnt && run < 3; k++) {
                        rb_item_entry_t *kt = &g->items[k];
                        if (!kt->used) continue;
                        if ((kt->flags & RBF_SEPARATOR) || !rb_is_small_layout(kt->layout)) break;
                        if (kt->layout != RBL_SMALL_STACK) all_stack = 0;
                        run++;
                    }
                    BOOL three_row = (run >= 3 && all_stack);
                    int take = three_row ? 3 : ((run >= 2) ? 2 : 1);
                    LONG row_step = three_row ? 15 : 22;
                    LONG row_gap  = three_row ? 1 : 2;
                    LONG col_w = 0;
                    int taken_idx[3];
                    int tcnt = 0;
                    for (int k = ii; k < g->item_cnt && tcnt < take; k++) {
                        if (!g->items[k].used) continue;
                        LONG iw = rb_item_width_ribbon(rp, &g->items[k], three_row);
                        if (iw > col_w) col_w = iw;
                        taken_idx[tcnt++] = k;
                    }
                    if (gx + col_w > sx + rw - 4) break;

                    for (int row = 0; row < tcnt; row++) {
                        int idx = taken_idx[row];
                        rb_item_entry_t *sit = &g->items[idx];
                        LONG iy = band_y + 2 + row * (row_step + row_gap);
                        LONG ih = row_step;
                        LONG iw = col_w;
                        if (sit->layout == RBL_SMALL_ICON && iw > 26 && !(sit->flags & RBF_DROPDOWN)) {
                            /* keep compact centered width for single small icon */
                            iw = col_w;
                        }
                        if (!do_draw) {
                            if (test_x >= gx && test_x < gx + iw && test_y >= iy && test_y < iy + ih) {
                                if (out_hit) { out_hit->kind = 3; out_hit->tab_idx = active_idx; out_hit->grp_idx = gi; out_hit->item_idx = idx; }
                                return;
                            }
                        } else if (rp) {
                            BOOL dis = (sit->flags & RBF_DISABLED) != 0;
                            BOOL chk = (sit->flags & RBF_CHECKED) != 0;
                            BOOL hov = (!dis && g_rb_hover_win == win && g_rb_hover_edge == r->dock_edge &&
                                        g_rb_hover_hit.kind == 3 && g_rb_hover_hit.tab_idx == active_idx &&
                                        g_rb_hover_hit.grp_idx == gi && g_rb_hover_hit.item_idx == idx);
                            BOOL prs = (!dis && g_rb_press_win == win && g_rb_press_edge == r->dock_edge &&
                                        g_rb_press_hit.kind == 3 && g_rb_press_hit.tab_idx == active_idx &&
                                        g_rb_press_hit.grp_idx == gi && g_rb_press_hit.item_idx == idx);
                            if (prs || chk) {
                                gfx_fill_rect_argb(rp, gx, iy, iw, ih,
                                                   chk ? gfx_argb_shade(acc, 64) : gfx_argb_shade(bg, -20));
                                gfx_draw_bevel(rp, gx, iy, iw, ih, TRUE, hi, sh);
                            } else if (hov) {
                                gfx_fill_rect_argb(rp, gx, iy, iw, ih, gfx_argb_shade(bg, 22));
                                gfx_draw_bevel(rp, gx, iy, iw, ih, FALSE, hi, sh);
                            }
                            if (hov && sit->tooltip[0] && out_tip && (r->flags & RBAF_SHOWTOOLTIPS)) {
                                *out_tip = sit->tooltip;
                                if (out_tip_x) *out_tip_x = gx;
                                if (out_tip_y) *out_tip_y = iy + ih + 2;
                            }
                            LONG po = prs ? 1 : 0;
                            LONG dd_w = (sit->flags & RBF_DROPDOWN) ? 9 : 0;
                            ULONG tc = dis ? dis_fg : fg;
                            if (sit->layout == RBL_SMALL_ICON) {
                                LONG isz = three_row ? 12 : 16;
                                rb_draw_item_gfx(rp, sit, gx + (iw - dd_w - isz) / 2 + po,
                                                 iy + (ih - isz) / 2 + po, isz, isz, acc, dis);
                            } else if (sit->layout == RBL_TEXT_ONLY) {
                                LONG lw = rb_text_w(rp, sit->label);
                                gfx_draw_text_argb(rp, gx + (iw - dd_w - lw) / 2 + po,
                                                   iy + (ih + base_y_off) / 2 + po,
                                                   sit->label, -1, tc, 0, FALSE);
                            } else { /* RBL_SMALL_STACK */
                                LONG isz = three_row ? 12 : 14;
                                rb_draw_item_gfx(rp, sit, gx + 4 + po, iy + (ih - isz) / 2 + po,
                                                 isz, isz, acc, dis);
                                if (sit->label[0]) {
                                    gfx_draw_text_argb(rp, gx + 4 + isz + 4 + po,
                                                       iy + (ih + base_y_off) / 2 + po,
                                                       sit->label, -1, tc, 0, FALSE);
                                }
                            }
                            if (sit->flags & RBF_DROPDOWN) {
                                rb_draw_chevron_down(rp, gx + iw - 5 + po, iy + ih / 2 + po, tc);
                            }
                        }
                    }
                    gx += col_w + 3;
                    ii = (tcnt > 0) ? (taken_idx[tcnt - 1] + 1) : (ii + 1);
                }
            }
        }

        /* Group caption footer (RBM_RIBBON) + vertical separator between groups */
        LONG grp_w = gx - grp_x0;
        if (grp_w < 36 && g->label[0]) {
            LONG lw = rb_text_w(rp, g->label) + 10;
            if (lw > grp_w) { gx = grp_x0 + lw; grp_w = lw; }
        }
        if (do_draw && rp) {
            if (r->mode == RBM_RIBBON && (r->flags & RBAF_SHOWGROUPCAPS) && g->label[0]) {
                LONG lw = rb_text_w(rp, g->label);
                LONG cap_y = band_y + RB_RIBBON_BODY_H + (RB_GROUP_FOOTER_H + base_y_off) / 2 - 2;
                if (cap_y > sy + rh - 3) cap_y = sy + rh - 3;
                LONG cap_x = grp_x0 + (grp_w - lw) / 2;
                if (cap_x < grp_x0 + 2) cap_x = grp_x0 + 2;
                gfx_draw_text_argb(rp, cap_x, cap_y, g->label, -1, muted_fg, 0, FALSE);
            }
            if (gi + 1 < atab->group_cnt) {
                gfx_fill_rect_argb(rp, gx + 1, band_y + 4, 1, band_h - 8, sh);
                gfx_fill_rect_argb(rp, gx + 2, band_y + 4, 1, band_h - 8, hi);
            }
        }
        gx += 6;
    }
}

/* ==================== Chrome Hooks (called by win_toolbar_core.c) ==================== */
BOOL win_rb_is_ribbon(APTR p) {
    return rb_validate(p) != NULL;
}

WORD win_rb_thickness(APTR p) {
    rb_ribbon_t *r = rb_validate(p);
    if (!r || !r->visible) return 0;
    if (r->flags & RBAF_COLLAPSED) return (WORD)RB_TAB_BAR_H;
    if (r->mode == RBM_TABBED) return (WORD)(RB_TAB_BAR_H + r->row_h);
    return (WORD)RB_RIBBON_TOTAL_H;
}

void win_rb_draw(struct Window *win, APTR p, struct RastPort *rp,
                 LONG sx, LONG sy, LONG rw, LONG rh,
                 const char **out_tip, LONG *out_tip_x, LONG *out_tip_y) {
    rb_ribbon_t *r = rb_validate(p);
    if (!r || !r->visible || !rp) return;
    rb_layout_and_exec(win, r, rp, sx, sy, rw, rh, TRUE, 0, 0, NULL,
                       out_tip, out_tip_x, out_tip_y);
}

static BOOL rb_hit_test(struct Window *win, rb_ribbon_t *r, LONG mx, LONG my, rb_hit_t *out_hit) {
    if (!win || !r || !r->visible) return FALSE;
    LONG rx = 0, ry = 0, rw = 0, rh = 0;
    if (!win_chrome_get_rect(win, r->dock_edge, &rx, &ry, &rw, &rh)) return FALSE;
    LONG sx = win->LeftEdge + rx;
    LONG sy = win->TopEdge + ry;
    if (mx < sx || mx >= sx + rw || my < sy || my >= sy + rh) return FALSE;
    struct RastPort *rp = win->RPort;
    rb_layout_and_exec(win, r, rp, sx, sy, rw, rh, FALSE, mx, my, out_hit, NULL, NULL, NULL);
    return TRUE;
}

static void rb_radio_select(rb_tab_entry_t *tab, UWORD radio_group, rb_item_entry_t *target) {
    if (!tab || radio_group == 0) return;
    for (int gi = 0; gi < tab->group_cnt; gi++) {
        rb_group_entry_t *g = tab->groups[gi];
        if (!g || !g->used) continue;
        for (int ii = 0; ii < g->item_cnt; ii++) {
            rb_item_entry_t *it = &g->items[ii];
            if (it->used && it->radio_group == radio_group) {
                it->flags &= ~RBF_CHECKED;
            }
        }
    }
    if (target) target->flags |= RBF_CHECKED;
}

static BOOL rb_fire_item_ptr(struct Window *win, rb_tab_entry_t *tab,
                             rb_item_entry_t *it, UWORD qual) {
    if (!win || !it || !it->used || (it->flags & (RBF_SEPARATOR | RBF_DISABLED))) return FALSE;
    if (it->radio_group != 0) {
        rb_radio_select(tab, it->radio_group, it);
    } else if (it->flags & RBF_TOGGLE) {
        it->flags ^= RBF_CHECKED;
    }
    if (it->menu_code != MENUNULL) {
        win_tb_sync_menu_check(win, it->menu_code);
        win_tb_post_event(win, IDCMP_MENUPICK, it->menu_code, qual);
    } else {
        win_tb_post_event(win, IDCMP_GADGETUP, it->item_id, qual);
    }
    win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
    return TRUE;
}

static ULONG rb_get_tick_now(void) {
#ifdef PFS3_FREESTANDING
    ULONG secs = 0, mics = 0;
    CurrentTime(&secs, &mics);
    return secs * 50U + (mics / 20000U);
#else
    static ULONG s_tick = 100;
    s_tick += 100;
    return s_tick;
#endif
}

BOOL win_rb_handle_click(struct Window *win, APTR p, ULONG edge, LONG mx, LONG my, UWORD qual) {
    rb_ribbon_t *r = rb_validate(p);
    if (!win || !r || !r->visible) return FALSE;
    rb_hit_t hit;
    if (!rb_hit_test(win, r, mx, my, &hit)) return FALSE;

    if (hit.kind == 1 && hit.tab_idx >= 0 && hit.tab_idx < r->tab_cnt) {
        rb_tab_entry_t *t = r->tabs[hit.tab_idx];
        if (t && !(t->flags & RBTF_DISABLED)) {
            ULONG now = rb_get_tick_now();
            if (r->mode == RBM_RIBBON && (r->flags & RBAF_COLLAPSIBLE) &&
                t->tab_id == r->active_tab_id && !(t->flags & RBTF_APPBUTTON) &&
                g_rb_last_tab_win == win && g_rb_last_tab_id == t->tab_id &&
                (now - g_rb_last_tab_tick) < 30U) {
                (void)win_rb_set_collapsed(r, (r->flags & RBAF_COLLAPSED) ? FALSE : TRUE);
                g_rb_last_tab_id = 0xFFFFU;
            } else {
                g_rb_last_tab_win = win;
                g_rb_last_tab_id = t->tab_id;
                g_rb_last_tab_tick = now;
                if (t->flags & RBTF_APPBUTTON) {
                    win_tb_post_event(win, IDCMP_GADGETUP, t->tab_id, qual);
                } else {
                    (void)win_rb_set_active_tab(r, t->tab_id);
                    if (r->flags & RBAF_COLLAPSED) {
                        (void)win_rb_set_collapsed(r, FALSE);
                    }
                    win_tb_post_event(win, IDCMP_GADGETUP, t->tab_id, qual);
                }
            }
        }
        return TRUE;
    }

    if (hit.kind == 2 || hit.kind == 3) {
        g_rb_press_win = win;
        g_rb_press_edge = edge;
        g_rb_press_hit = hit;
        win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(win);
#endif
        return TRUE;
    }
    return TRUE; /* Click landed inside ribbon chrome background */
}

BOOL win_rb_handle_release(LONG mx, LONG my, UWORD qual) {
    if (!g_rb_press_win) return FALSE;
    struct Window *win = g_rb_press_win;
    ULONG edge = g_rb_press_edge;
    rb_hit_t ph = g_rb_press_hit;
    g_rb_press_win = NULL;
    g_rb_press_hit.kind = 0;

    rb_ribbon_t *r = (edge < 4U) ? rb_validate(win->WinToolbars[edge]) : NULL;
    if (!r) return TRUE;
    rb_hit_t rh;
    if (rb_hit_test(win, r, mx, my, &rh) && rh.kind == ph.kind &&
        rh.tab_idx == ph.tab_idx && rh.grp_idx == ph.grp_idx && rh.item_idx == ph.item_idx) {
        if (ph.kind == 2) {
            (void)win_rb_set_collapsed(r, (r->flags & RBAF_COLLAPSED) ? FALSE : TRUE);
        } else if (ph.kind == 3 && ph.tab_idx >= 0 && ph.tab_idx < r->tab_cnt) {
            rb_tab_entry_t *t = r->tabs[ph.tab_idx];
            if (t && ph.grp_idx >= 0 && ph.grp_idx < t->group_cnt) {
                rb_group_entry_t *g = t->groups[ph.grp_idx];
                if (g && ph.item_idx >= 0 && ph.item_idx < g->item_cnt) {
                    (void)rb_fire_item_ptr(win, t, &g->items[ph.item_idx], qual);
                }
            }
        }
    } else {
        win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(win);
#endif
    }
    return TRUE;
}

BOOL win_rb_handle_hover(struct Window *win, APTR p, ULONG edge, LONG mx, LONG my, BOOL *out_changed) {
    if (out_changed) *out_changed = FALSE;
    rb_ribbon_t *r = rb_validate(p);
    rb_hit_t nh = { 0, -1, -1, -1 };
    BOOL inside = FALSE;
    if (win && r && r->visible) {
        inside = rb_hit_test(win, r, mx, my, &nh);
    }
    struct Window *nw = inside ? win : NULL;
    ULONG ne = inside ? edge : 0;
    if (nw != g_rb_hover_win || ne != g_rb_hover_edge ||
        nh.kind != g_rb_hover_hit.kind || nh.tab_idx != g_rb_hover_hit.tab_idx ||
        nh.grp_idx != g_rb_hover_hit.grp_idx || nh.item_idx != g_rb_hover_hit.item_idx) {
        struct Window *old = g_rb_hover_win;
        g_rb_hover_win = nw;
        g_rb_hover_edge = ne;
        g_rb_hover_hit = nh;
        if (out_changed) *out_changed = TRUE;
#ifdef PFS3_FREESTANDING
        extern void intuition_set_tooltip(LONG x, LONG y, const char *text);
        extern void intuition_clear_tooltip(void);
        if (nw && r && (r->flags & RBAF_SHOWTOOLTIPS) && nh.kind != 0) {
            const char *tip = NULL;
            if (nh.kind == 2) {
                tip = (r->flags & RBAF_COLLAPSED) ? "Expand Ribbon" : "Collapse Ribbon";
            } else if (nh.kind == 1 && nh.tab_idx >= 0 && nh.tab_idx < r->tab_cnt && r->tabs[nh.tab_idx]) {
                rb_tab_entry_t *t = r->tabs[nh.tab_idx];
                tip = t->tooltip[0] ? t->tooltip : t->label;
            } else if (nh.kind == 3 && nh.tab_idx >= 0 && nh.tab_idx < r->tab_cnt && r->tabs[nh.tab_idx]) {
                rb_tab_entry_t *t = r->tabs[nh.tab_idx];
                if (nh.grp_idx >= 0 && nh.grp_idx < t->group_cnt && t->groups[nh.grp_idx]) {
                    rb_group_entry_t *g = t->groups[nh.grp_idx];
                    if (nh.item_idx >= 0 && nh.item_idx < g->item_cnt) {
                        rb_item_entry_t *it = &g->items[nh.item_idx];
                        tip = it->tooltip[0] ? it->tooltip : it->label;
                    }
                }
            }
            if (tip && tip[0]) intuition_set_tooltip(mx, my, tip);
            else intuition_clear_tooltip();
        } else if (old && !nw) {
            intuition_clear_tooltip();
        }
        if (old) intuition_redraw_window(old);
        if (nw && nw != old) intuition_redraw_window(nw);
#else
        (void)old;
#endif
    }
    return inside;
}

void win_rb_on_window_close(struct Window *win) {
    if (!win) return;
    if (g_rb_press_win == win) { g_rb_press_win = NULL; g_rb_press_hit.kind = 0; }
    if (g_rb_hover_win == win) { g_rb_hover_win = NULL; g_rb_hover_hit.kind = 0; }
    if (g_rb_last_tab_win == win) { g_rb_last_tab_win = NULL; g_rb_last_tab_id = 0xFFFFU; }
    for (int e = 0; e < 4; e++) {
        rb_ribbon_t *r = rb_validate(win->WinToolbars[e]);
        if (r) { r->owner_win = NULL; win->WinToolbars[e] = NULL; }
    }
}

/* ==================== Public Kernel / ribbon.library API ==================== */
APTR win_rb_create(const struct TagItem *tags) {
    rb_ribbon_t *r = (rb_ribbon_t *)wb_zalloc(sizeof(rb_ribbon_t));
    if (!r) return NULL;
    r->magic = RB_RIBBON_MAGIC;
    r->mode = (ULONG)rb_tag_get(tags, RBA_Mode, RBM_RIBBON);
    if (r->mode > RBM_TABBED) r->mode = RBM_RIBBON;
    r->dock_edge = (ULONG)rb_tag_get(tags, RBA_DockEdge, RB_DOCK_TOP);
    if (r->dock_edge > RB_DOCK_BOTTOM) r->dock_edge = RB_DOCK_TOP;
    r->display_style = (ULONG)rb_tag_get(tags, RBA_DisplayStyle, RBS_ICON_TEXT_BELOW);
    if (r->display_style > RBS_TEXT_ONLY) r->display_style = RBS_ICON_TEXT_BELOW;
    r->row_h = rb_clamp_row_h((LONG)rb_tag_get(tags, RBA_Height, RB_TABBED_DEF_ROW));
    r->flags = (ULONG)rb_tag_get(tags, RBA_Flags, RBAF_SHOWTOOLTIPS | RBAF_SHOWGROUPCAPS | RBAF_COLLAPSIBLE);
    IPTR v = 0;
    if (rb_tag_has(tags, RBA_Collapsible, &v)) {
        if (v) r->flags |= RBAF_COLLAPSIBLE; else r->flags &= ~RBAF_COLLAPSIBLE;
    }
    if (rb_tag_has(tags, RBA_Collapsed, &v)) {
        if (v) r->flags |= RBAF_COLLAPSED; else r->flags &= ~RBAF_COLLAPSED;
    }
    if (rb_tag_has(tags, RBA_ShowTooltips, &v)) {
        if (v) r->flags |= RBAF_SHOWTOOLTIPS; else r->flags &= ~RBAF_SHOWTOOLTIPS;
    }
    if (rb_tag_has(tags, RBA_BgColor, &v)) { r->bg_argb = (ULONG)v; r->has_bg = TRUE; }
    if (rb_tag_has(tags, RBA_AccentColor, &v)) { r->accent_argb = (ULONG)v; r->has_accent = TRUE; }
    r->visible = rb_tag_has(tags, RBA_Visible, &v) ? (v != 0) : TRUE;
    return r;
}

void win_rb_dispose(APTR rb) {
    rb_ribbon_t *r = rb_validate(rb);
    if (!r) return;
    if (r->owner_win && r->dock_edge < 4U && r->owner_win->WinToolbars[r->dock_edge] == r) {
        win_rb_detach(r->owner_win, r->dock_edge);
    }
    for (int i = 0; i < r->tab_cnt; i++) {
        rb_free_tab(r->tabs[i]);
        r->tabs[i] = NULL;
    }
    r->tab_cnt = 0;
    r->magic = 0;
    wb_free(r);
}

LONG win_rb_add_tab(APTR rb, const struct TagItem *tags) {
    rb_ribbon_t *r = rb_validate(rb);
    if (!r || r->tab_cnt >= RB_MAX_TABS) return -1;
    rb_tab_entry_t *t = (rb_tab_entry_t *)wb_zalloc(sizeof(rb_tab_entry_t));
    if (!t) return -1;
    t->used = TRUE;
    t->tab_id = (UWORD)rb_tag_get(tags, RBT_ID, (IPTR)(r->tab_cnt + 1));
    t->flags = (UWORD)rb_tag_get(tags, RBT_Flags, 0);
    t->gfx_type = (UWORD)rb_tag_get(tags, RBT_GfxType, RBG_NONE);
    t->gfx_data = (APTR)(uintptr_t)rb_tag_get(tags, RBT_GfxData, 0);
    t->accent_argb = (ULONG)rb_tag_get(tags, RBT_AccentColor, 0);
    const char *lbl = (const char *)(uintptr_t)rb_tag_get(tags, RBT_Label, 0);
    const char *tip = (const char *)(uintptr_t)rb_tag_get(tags, RBT_Tooltip, 0);
    if (lbl) wb_strncpy(t->label, lbl, sizeof(t->label) - 1U);
    if (tip) wb_strncpy(t->tooltip, tip, sizeof(t->tooltip) - 1U);
    r->tabs[r->tab_cnt++] = t;
    rb_ensure_active_tab(r);
    if (r->owner_win) r->owner_win->NeedsRedraw = TRUE;
    return (LONG)t->tab_id;
}

BOOL win_rb_remove_tab(APTR rb, UWORD tab_id) {
    rb_ribbon_t *r = rb_validate(rb);
    int idx = rb_find_tab_idx(r, tab_id);
    if (idx < 0) return FALSE;
    rb_free_tab(r->tabs[idx]);
    for (int i = idx; i + 1 < r->tab_cnt; i++) {
        r->tabs[i] = r->tabs[i + 1];
    }
    r->tabs[--r->tab_cnt] = NULL;
    if (r->active_tab_id == tab_id) {
        r->active_tab_id = 0;
        rb_ensure_active_tab(r);
    }
    if (r->owner_win) {
        r->owner_win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(r->owner_win);
#endif
    }
    return TRUE;
}

LONG win_rb_add_group(APTR rb, UWORD tab_id, const struct TagItem *tags) {
    rb_ribbon_t *r = rb_validate(rb);
    int ti = rb_find_tab_idx(r, tab_id);
    if (ti < 0) return -1;
    rb_tab_entry_t *t = r->tabs[ti];
    if (!t || t->group_cnt >= RB_MAX_GROUPS) return -1;
    rb_group_entry_t *g = (rb_group_entry_t *)wb_zalloc(sizeof(rb_group_entry_t));
    if (!g) return -1;
    g->used = TRUE;
    g->group_id = (UWORD)rb_tag_get(tags, RBG_ID, (IPTR)(t->group_cnt + 1));
    g->flags = (UWORD)rb_tag_get(tags, RBG_Flags, 0);
    const char *lbl = (const char *)(uintptr_t)rb_tag_get(tags, RBG_Label, 0);
    if (lbl) wb_strncpy(g->label, lbl, sizeof(g->label) - 1U);
    t->groups[t->group_cnt++] = g;
    if (r->owner_win) r->owner_win->NeedsRedraw = TRUE;
    return (LONG)g->group_id;
}

BOOL win_rb_add_item_struct(APTR rb, UWORD tab_id, UWORD group_id, const struct RibbonItem *item) {
    rb_ribbon_t *r = rb_validate(rb);
    if (!r || !item) return FALSE;
    int ti = rb_find_tab_idx(r, tab_id);
    if (ti < 0) return FALSE;
    rb_tab_entry_t *t = r->tabs[ti];
    rb_group_entry_t *g = rb_find_group(t, group_id);
    if (!g || g->item_cnt >= RB_MAX_ITEMS) return FALSE;
    if (g->item_cnt >= g->item_cap) {
        int new_cap = (g->item_cap == 0) ? RB_ITEM_INITCAP : (g->item_cap * 2);
        if (new_cap > RB_MAX_ITEMS) new_cap = RB_MAX_ITEMS;
        rb_item_entry_t *nitems = (rb_item_entry_t *)wb_zalloc((ULONG)new_cap * sizeof(rb_item_entry_t));
        if (!nitems) return FALSE;
        if (g->items && g->item_cnt > 0) {
            wb_memcpy(nitems, g->items, (ULONG)g->item_cnt * sizeof(rb_item_entry_t));
            wb_free(g->items);
        }
        g->items = nitems;
        g->item_cap = new_cap;
    }
    rb_item_entry_t *ie = &g->items[g->item_cnt++];
    wb_memset(ie, 0, sizeof(*ie));
    ie->used = TRUE;
    ie->item_id = item->item_id;
    ie->menu_code = item->menu_code;
    ie->layout = item->layout;
    ie->flags = item->flags;
    ie->radio_group = item->radio_group;
    ie->gfx_type = item->gfx_type;
    ie->gfx_data = item->gfx_data;
    ie->gfx_w = item->gfx_w;
    ie->gfx_h = item->gfx_h;
    ie->min_w = item->min_w;
    ie->accent_argb = item->accent_argb;
    if (item->label) wb_strncpy(ie->label, item->label, sizeof(ie->label) - 1U);
    if (item->tooltip) wb_strncpy(ie->tooltip, item->tooltip, sizeof(ie->tooltip) - 1U);
    if (r->owner_win) r->owner_win->NeedsRedraw = TRUE;
    return TRUE;
}

BOOL win_rb_add_item_tags(APTR rb, UWORD tab_id, UWORD group_id, const struct TagItem *tags) {
    if (!rb_validate(rb)) return FALSE;
    struct RibbonItem it;
    wb_memset(&it, 0, sizeof(it));
    it.item_id = (UWORD)rb_tag_get(tags, RBI_ID, 0);
    it.menu_code = (UWORD)rb_tag_get(tags, RBI_MenuCode, MENUNULL);
    it.layout = (UWORD)rb_tag_get(tags, RBI_Layout, RBL_LARGE);
    it.flags = (UWORD)rb_tag_get(tags, RBI_Flags, 0);
    it.radio_group = (UWORD)rb_tag_get(tags, RBI_RadioGroup, 0);
    it.gfx_type = (UWORD)rb_tag_get(tags, RBI_GfxType, RBG_NONE);
    it.gfx_data = (APTR)(uintptr_t)rb_tag_get(tags, RBI_GfxData, 0);
    it.gfx_w = (UWORD)rb_tag_get(tags, RBI_GfxWidth, 0);
    it.gfx_h = (UWORD)rb_tag_get(tags, RBI_GfxHeight, 0);
    it.min_w = (UWORD)rb_tag_get(tags, RBI_MinWidth, 0);
    it.label = (const char *)(uintptr_t)rb_tag_get(tags, RBI_Label, 0);
    it.tooltip = (const char *)(uintptr_t)rb_tag_get(tags, RBI_Tooltip, 0);
    it.accent_argb = (ULONG)rb_tag_get(tags, RBI_AccentColor, 0);
    if (rb_tag_get(tags, RBI_Disabled, 0)) it.flags |= RBF_DISABLED;
    if (rb_tag_get(tags, RBI_Checked, 0))  it.flags |= RBF_CHECKED;
    return win_rb_add_item_struct(rb, tab_id, group_id, &it);
}

BOOL win_rb_attach(struct Window *win, APTR rb, ULONG dock_edge) {
    rb_ribbon_t *r = rb_validate(rb);
    if (!win || !r || dock_edge > RB_DOCK_BOTTOM) return FALSE;
    if (r->owner_win && r->owner_win != win && r->dock_edge < 4U) {
        win_rb_detach(r->owner_win, r->dock_edge);
    }
    if (win->WinToolbars[dock_edge] && win->WinToolbars[dock_edge] != r) {
        if (win_rb_is_ribbon(win->WinToolbars[dock_edge])) {
            rb_ribbon_t *old = rb_validate(win->WinToolbars[dock_edge]);
            if (old) old->owner_win = NULL;
        } else {
            win_tb_detach(win, dock_edge);
        }
    }
    r->dock_edge = dock_edge;
    r->owner_win = win;
    win->WinToolbars[dock_edge] = r;
    win_chrome_recalc_borders(win);
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
    return TRUE;
}

BOOL win_rb_detach(struct Window *win, ULONG dock_edge) {
    if (!win || dock_edge > RB_DOCK_BOTTOM) return FALSE;
    rb_ribbon_t *r = rb_validate(win->WinToolbars[dock_edge]);
    if (!r) return FALSE;
    r->owner_win = NULL;
    win->WinToolbars[dock_edge] = NULL;
    if (g_rb_press_win == win && g_rb_press_edge == dock_edge) { g_rb_press_win = NULL; g_rb_press_hit.kind = 0; }
    if (g_rb_hover_win == win && g_rb_hover_edge == dock_edge) { g_rb_hover_win = NULL; g_rb_hover_hit.kind = 0; }
    win_chrome_recalc_borders(win);
#ifdef PFS3_FREESTANDING
    intuition_redraw_window(win);
#endif
    return TRUE;
}

BOOL win_rb_set_active_tab(APTR rb, UWORD tab_id) {
    rb_ribbon_t *r = rb_validate(rb);
    int idx = rb_find_tab_idx(r, tab_id);
    if (idx < 0 || !r->tabs[idx] || (r->tabs[idx]->flags & RBTF_DISABLED)) return FALSE;
    r->active_tab_id = tab_id;
    if (r->owner_win) {
        r->owner_win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(r->owner_win);
#endif
    }
    return TRUE;
}

UWORD win_rb_get_active_tab(APTR rb) {
    rb_ribbon_t *r = rb_validate(rb);
    if (!r) return 0;
    return r->active_tab_id;
}

BOOL win_rb_set_collapsed(APTR rb, BOOL collapsed) {
    rb_ribbon_t *r = rb_validate(rb);
    if (!r) return FALSE;
    if (collapsed) r->flags |= RBAF_COLLAPSED;
    else r->flags &= ~RBAF_COLLAPSED;
    if (r->owner_win) {
        win_chrome_recalc_borders(r->owner_win);
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(r->owner_win);
#endif
    }
    return TRUE;
}

BOOL win_rb_is_collapsed(APTR rb) {
    rb_ribbon_t *r = rb_validate(rb);
    return (r && (r->flags & RBAF_COLLAPSED)) ? TRUE : FALSE;
}

ULONG win_rb_set_item_attrs(APTR rb, UWORD item_id, const struct TagItem *tags) {
    rb_ribbon_t *r = rb_validate(rb);
    rb_tab_entry_t *tab = NULL;
    rb_item_entry_t *ie = rb_find_item_in_ribbon(r, item_id, &tab, NULL);
    if (!ie || !tags) return 0;
    ULONG cnt = 0;
    const struct TagItem *t = tags;
    int guard = 0;
    while (guard++ < 64 && t->ti_Tag != TAG_DONE) {
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        IPTR v = t->ti_Data;
        switch (t->ti_Tag) {
            case RBI_MenuCode:    ie->menu_code = (UWORD)v; cnt++; break;
            case RBI_Layout:      ie->layout = (UWORD)v; cnt++; break;
            case RBI_Flags:       ie->flags = (UWORD)v; cnt++; break;
            case RBI_RadioGroup:  ie->radio_group = (UWORD)v; cnt++; break;
            case RBI_GfxType:     ie->gfx_type = (UWORD)v; cnt++; break;
            case RBI_GfxData:     ie->gfx_data = (APTR)(uintptr_t)v; cnt++; break;
            case RBI_GfxWidth:    ie->gfx_w = (UWORD)v; cnt++; break;
            case RBI_GfxHeight:   ie->gfx_h = (UWORD)v; cnt++; break;
            case RBI_MinWidth:    ie->min_w = (UWORD)v; cnt++; break;
            case RBI_AccentColor: ie->accent_argb = (ULONG)v; cnt++; break;
            case RBI_Disabled:
                if (v) ie->flags |= RBF_DISABLED; else ie->flags &= ~RBF_DISABLED;
                cnt++; break;
            case RBI_Checked:
                if (v && ie->radio_group != 0) rb_radio_select(tab, ie->radio_group, ie);
                else if (v) ie->flags |= RBF_CHECKED;
                else ie->flags &= ~RBF_CHECKED;
                cnt++; break;
            case RBI_Label:
                ie->label[0] = '\0';
                if (v) wb_strncpy(ie->label, (const char *)(uintptr_t)v, sizeof(ie->label) - 1U);
                cnt++; break;
            case RBI_Tooltip:
                ie->tooltip[0] = '\0';
                if (v) wb_strncpy(ie->tooltip, (const char *)(uintptr_t)v, sizeof(ie->tooltip) - 1U);
                cnt++; break;
            default: break;
        }
        t++;
    }
    if (r->owner_win && cnt > 0) {
        r->owner_win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(r->owner_win);
#endif
    }
    return cnt;
}

ULONG win_rb_get_item_attrs(APTR rb, UWORD item_id, const struct TagItem *tags) {
    rb_ribbon_t *r = rb_validate(rb);
    rb_item_entry_t *ie = rb_find_item_in_ribbon(r, item_id, NULL, NULL);
    if (!ie || !tags) return 0;
    ULONG cnt = 0;
    const struct TagItem *t = tags;
    int guard = 0;
    while (guard++ < 64 && t->ti_Tag != TAG_DONE) {
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        ULONG *out = (ULONG *)(uintptr_t)t->ti_Data;
        if (!out) { t++; continue; }
        switch (t->ti_Tag) {
            case RBI_ID:          *out = (ULONG)ie->item_id; cnt++; break;
            case RBI_MenuCode:    *out = (ULONG)ie->menu_code; cnt++; break;
            case RBI_Layout:      *out = (ULONG)ie->layout; cnt++; break;
            case RBI_Flags:       *out = (ULONG)ie->flags; cnt++; break;
            case RBI_RadioGroup:  *out = (ULONG)ie->radio_group; cnt++; break;
            case RBI_GfxType:     *out = (ULONG)ie->gfx_type; cnt++; break;
            case RBI_GfxData:     *(IPTR *)out = (IPTR)(uintptr_t)ie->gfx_data; cnt++; break;
            case RBI_GfxWidth:    *out = (ULONG)ie->gfx_w; cnt++; break;
            case RBI_GfxHeight:   *out = (ULONG)ie->gfx_h; cnt++; break;
            case RBI_MinWidth:    *out = (ULONG)ie->min_w; cnt++; break;
            case RBI_AccentColor: *out = ie->accent_argb; cnt++; break;
            case RBI_Disabled:    *out = (ie->flags & RBF_DISABLED) ? 1U : 0U; cnt++; break;
            case RBI_Checked:     *out = (ie->flags & RBF_CHECKED) ? 1U : 0U; cnt++; break;
            case RBI_Label:       *(IPTR *)out = (IPTR)(uintptr_t)ie->label; cnt++; break;
            case RBI_Tooltip:     *(IPTR *)out = (IPTR)(uintptr_t)ie->tooltip; cnt++; break;
            default: break;
        }
        t++;
    }
    return cnt;
}

ULONG win_rb_set_attrs(APTR rb, const struct TagItem *tags) {
    rb_ribbon_t *r = rb_validate(rb);
    if (!r || !tags) return 0;
    ULONG cnt = 0;
    BOOL relayout = FALSE;
    const struct TagItem *t = tags;
    int guard = 0;
    while (guard++ < 64 && t->ti_Tag != TAG_DONE) {
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        IPTR v = t->ti_Data;
        switch (t->ti_Tag) {
            case RBA_Mode:
                r->mode = (v > RBM_TABBED) ? RBM_TABBED : (ULONG)v;
                relayout = TRUE; cnt++; break;
            case RBA_DisplayStyle:
                r->display_style = (v > RBS_TEXT_ONLY) ? RBS_TEXT_ONLY : (ULONG)v;
                cnt++; break;
            case RBA_Height:
                r->row_h = rb_clamp_row_h((LONG)v);
                relayout = TRUE; cnt++; break;
            case RBA_BgColor:
                r->bg_argb = (ULONG)v; r->has_bg = TRUE; cnt++; break;
            case RBA_AccentColor:
                r->accent_argb = (ULONG)v; r->has_accent = TRUE; cnt++; break;
            case RBA_Collapsed:
                if (v) r->flags |= RBAF_COLLAPSED; else r->flags &= ~RBAF_COLLAPSED;
                relayout = TRUE; cnt++; break;
            case RBA_Collapsible:
                if (v) r->flags |= RBAF_COLLAPSIBLE; else r->flags &= ~RBAF_COLLAPSIBLE;
                cnt++; break;
            case RBA_ShowTooltips:
                if (v) r->flags |= RBAF_SHOWTOOLTIPS; else r->flags &= ~RBAF_SHOWTOOLTIPS;
                cnt++; break;
            case RBA_Visible:
                r->visible = (v != 0);
                relayout = TRUE; cnt++; break;
            case RBA_ActiveTab:
                (void)win_rb_set_active_tab(r, (UWORD)v);
                cnt++; break;
            case RBA_Flags:
                r->flags = (ULONG)v;
                relayout = TRUE; cnt++; break;
            default: break;
        }
        t++;
    }
    if (r->owner_win && cnt > 0) {
        if (relayout) win_chrome_recalc_borders(r->owner_win);
        else r->owner_win->NeedsRedraw = TRUE;
#ifdef PFS3_FREESTANDING
        intuition_redraw_window(r->owner_win);
#endif
    }
    return cnt;
}

ULONG win_rb_get_attrs(APTR rb, const struct TagItem *tags) {
    rb_ribbon_t *r = rb_validate(rb);
    if (!r || !tags) return 0;
    ULONG cnt = 0;
    const struct TagItem *t = tags;
    int guard = 0;
    while (guard++ < 64 && t->ti_Tag != TAG_DONE) {
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        ULONG *out = (ULONG *)(uintptr_t)t->ti_Data;
        if (!out) { t++; continue; }
        switch (t->ti_Tag) {
            case RBA_Mode:         *out = r->mode; cnt++; break;
            case RBA_DockEdge:     *out = r->dock_edge; cnt++; break;
            case RBA_DisplayStyle: *out = r->display_style; cnt++; break;
            case RBA_Height:       *out = (ULONG)r->row_h; cnt++; break;
            case RBA_BgColor:      *out = r->bg_argb; cnt++; break;
            case RBA_AccentColor:  *out = r->accent_argb; cnt++; break;
            case RBA_Collapsed:    *out = (r->flags & RBAF_COLLAPSED) ? 1U : 0U; cnt++; break;
            case RBA_Collapsible:  *out = (r->flags & RBAF_COLLAPSIBLE) ? 1U : 0U; cnt++; break;
            case RBA_ShowTooltips: *out = (r->flags & RBAF_SHOWTOOLTIPS) ? 1U : 0U; cnt++; break;
            case RBA_Visible:      *out = r->visible ? 1U : 0U; cnt++; break;
            case RBA_ActiveTab:    *out = (ULONG)r->active_tab_id; cnt++; break;
            case RBA_TabCount:     *out = (ULONG)r->tab_cnt; cnt++; break;
            case RBA_Flags:        *out = r->flags; cnt++; break;
            default: break;
        }
        t++;
    }
    return cnt;
}

BOOL win_rb_trigger_item(struct Window *win, ULONG dock_edge, UWORD item_id) {
    if (!win || dock_edge > RB_DOCK_BOTTOM) return FALSE;
    rb_ribbon_t *r = rb_validate(win->WinToolbars[dock_edge]);
    if (!r) return FALSE;
    rb_tab_entry_t *tab = NULL;
    rb_item_entry_t *ie = rb_find_item_in_ribbon(r, item_id, &tab, NULL);
    if (!ie) return FALSE;
    return rb_fire_item_ptr(win, tab, ie, 0);
}

BOOL win_rb_get_rect(struct Window *win, ULONG dock_edge, struct IBox *out_box) {
    return win_tb_get_strip_rect(win, dock_edge, out_box);
}

void win_rb_refresh(struct Window *win) {
    win_tb_refresh(win);
}

ULONG win_rb_ictrl_dispatch(APTR object, const struct TagItem *tags) {
    IPTR op = 0;
    if (!rb_tag_has(tags, RB_ICTRL_OP, &op)) return 0;
    IPTR a0 = rb_tag_get(tags, RB_ICTRL_ARG0, 0);
    IPTR a1 = rb_tag_get(tags, RB_ICTRL_ARG1, 0);
    IPTR a2 = rb_tag_get(tags, RB_ICTRL_ARG2, 0);
    IPTR a3 = rb_tag_get(tags, RB_ICTRL_ARG3, 0);
    ULONG *outp = (ULONG *)(uintptr_t)rb_tag_get(tags, RB_ICTRL_OUT, 0);
    IPTR res = 0;
    switch ((ULONG)op) {
        case RB_OP_CREATE:
            res = (IPTR)(uintptr_t)win_rb_create((const struct TagItem *)(uintptr_t)(a0 ? a0 : (IPTR)(uintptr_t)object));
            break;
        case RB_OP_DISPOSE:
            win_rb_dispose((APTR)(uintptr_t)(a0 ? a0 : (IPTR)(uintptr_t)object));
            res = 1U;
            break;
        case RB_OP_ADDTAB:
            res = (IPTR)win_rb_add_tab((APTR)(uintptr_t)a0, (const struct TagItem *)(uintptr_t)a1);
            break;
        case RB_OP_REMOVETAB:
            res = (IPTR)win_rb_remove_tab((APTR)(uintptr_t)a0, (UWORD)a1);
            break;
        case RB_OP_ADDGROUP:
            res = (IPTR)win_rb_add_group((APTR)(uintptr_t)a0, (UWORD)a1, (const struct TagItem *)(uintptr_t)a2);
            break;
        case RB_OP_ADDITEM_TAGS:
            res = (IPTR)win_rb_add_item_tags((APTR)(uintptr_t)a0, (UWORD)a1, (UWORD)a2,
                                             (const struct TagItem *)(uintptr_t)a3);
            break;
        case RB_OP_ADDITEM_STRUCT:
            res = (IPTR)win_rb_add_item_struct((APTR)(uintptr_t)a0, (UWORD)a1, (UWORD)a2,
                                               (const struct RibbonItem *)(uintptr_t)a3);
            break;
        case RB_OP_ATTACH:
            res = (IPTR)win_rb_attach((struct Window *)(uintptr_t)a0, (APTR)(uintptr_t)a1, (ULONG)a2);
            break;
        case RB_OP_DETACH:
            res = (IPTR)win_rb_detach((struct Window *)(uintptr_t)a0, (ULONG)a1);
            break;
        case RB_OP_SETACTIVETAB:
            res = (IPTR)win_rb_set_active_tab((APTR)(uintptr_t)a0, (UWORD)a1);
            break;
        case RB_OP_GETACTIVETAB:
            res = (IPTR)win_rb_get_active_tab((APTR)(uintptr_t)a0);
            break;
        case RB_OP_SETCOLLAPSED:
            res = (IPTR)win_rb_set_collapsed((APTR)(uintptr_t)a0, (BOOL)(a1 != 0));
            break;
        case RB_OP_ISCOLLAPSED:
            res = (IPTR)win_rb_is_collapsed((APTR)(uintptr_t)a0);
            break;
        case RB_OP_SETITEMATTRS:
            res = (IPTR)win_rb_set_item_attrs((APTR)(uintptr_t)a0, (UWORD)a1, (const struct TagItem *)(uintptr_t)a2);
            break;
        case RB_OP_GETITEMATTRS:
            res = (IPTR)win_rb_get_item_attrs((APTR)(uintptr_t)a0, (UWORD)a1, (const struct TagItem *)(uintptr_t)a2);
            break;
        case RB_OP_SETATTRS:
            res = (IPTR)win_rb_set_attrs((APTR)(uintptr_t)a0, (const struct TagItem *)(uintptr_t)a1);
            break;
        case RB_OP_GETATTRS:
            res = (IPTR)win_rb_get_attrs((APTR)(uintptr_t)a0, (const struct TagItem *)(uintptr_t)a1);
            break;
        case RB_OP_TRIGGER:
            res = (IPTR)win_rb_trigger_item((struct Window *)(uintptr_t)a0, (ULONG)a1, (UWORD)a2);
            break;
        case RB_OP_GETRECT:
            res = (IPTR)win_rb_get_rect((struct Window *)(uintptr_t)a0, (ULONG)a1, (struct IBox *)(uintptr_t)a2);
            break;
        case RB_OP_REFRESH:
            win_rb_refresh((struct Window *)(uintptr_t)a0);
            res = 1U;
            break;
        default:
            break;
    }
    if (outp) *outp = (ULONG)res;
    return (ULONG)res;
}
