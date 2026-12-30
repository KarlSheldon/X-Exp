/* Clean-room ClassAct 2.0/3.3 & ReAction OS 3.2 Extended Engine
 * Linked into .text (m68k_kernel/gui/) so .extrom stays well under budget.
 * Pure C11: zero GNU extensions, zero VLAs, zero 64-bit div/mod.
 */
#include "wb_port.h"
#include "intuition/intuition.h"
#include "intuition/classusr.h"
#include "utility/tagitem.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"

/* Authentic NDK 3.2 ClassAct / ReAction Tag Constants */
#define CA_REACTION_DUMMY      (TAG_USER + 0x05000000U)
#define CA_LBNA_DUMMY          (TAG_USER + 0x05003500U)
#define CA_LBNA_SELECTED       (CA_LBNA_DUMMY + 1U)
#define CA_LBNA_FLAGS          (CA_LBNA_DUMMY + 2U)
#define CA_LBNA_GENERATION     (CA_LBNA_DUMMY + 5U)
#define CA_LBNA_COLUMN         (CA_LBNA_DUMMY + 6U)
#define CA_LBNCA_TEXT          (CA_LBNA_DUMMY + 7U)

#define CA_LBFLG_HASCHILDREN   0x0010U
#define CA_LBFLG_SHOWCHILDREN  0x0020U
#define CA_LBFLG_HIDDEN        0x0040U

#define CA_LBCIA_DUMMY         (CA_REACTION_DUMMY + 0x0003000U)
#define CA_LBCIA_COLUMN        (CA_LBCIA_DUMMY + 100U)
#define CA_LBCIA_TITLE         (CA_LBCIA_DUMMY + 101U)
#define CA_LBCIA_WEIGHT        (CA_LBCIA_DUMMY + 102U)
#define CA_LBCIA_WIDTH         (CA_LBCIA_DUMMY + 103U)
#define CA_LBCIA_FLAGS         (CA_LBCIA_DUMMY + 104U)

#define CA_CNA_DUMMY           (TAG_USER + 0x05001500U)
#define CA_CNA_TEXT            (CA_CNA_DUMMY + 1U)

#define CA_TNA_DUMMY           (TAG_USER + 0x00010000U)
#define CA_TNA_TEXT            (CA_TNA_DUMMY + 1U)

#define CA_RBNA_DUMMY          (TAG_USER + 0x00020000U)
#define CA_RBNA_LABEL          (CA_RBNA_DUMMY + 1U)

#define CA_SBNA_DUMMY          (TAG_USER + 0x00010000U)
#define CA_SBNA_TEXT           (CA_SBNA_DUMMY + 7U)
#define CA_SBNA_BUTTONID       (CA_SBNA_DUMMY + 1U)
#define CA_SBNA_SPACER         (CA_SBNA_DUMMY + 4U)
#define CA_SBNA_SELECTED       (CA_SBNA_DUMMY + 6U)
#define CA_SBNA_DISABLED       (CA_SBNA_DUMMY + 5U)

/* Mirrors rx_generic_node_t layout in kickstart/libs/reaction_classes.c */
typedef struct ca_gen_node {
    struct Node node;
    ULONG       magic;
    ULONG       cols;
    Tag         tags[12];
    IPTR        vals[12];
    int         cnt;
    char        text[96];
} ca_gen_node_t;

/* Mirrors ColumnInfo slot layout allocated by AllocLBColumnInfoA (cols * 32B) */
typedef struct ca_col_info {
    ULONG       width;
    ULONG       weight;
    ULONG       flags;
    const char *title;
    ULONG       reserved[4];
} ca_col_info_t;

extern void SetListBrowserNodeAttrsA(struct Node *n, const struct TagItem *t);
extern void GetListBrowserNodeAttrsA(struct Node *n, const struct TagItem *t);
extern UWORD JulianMonthDays(UWORD month, LONG year);
extern UWORD JulianWeekDay(UWORD day, UWORD month, LONG year);

static IPTR ca_node_get(const ca_gen_node_t *gn, Tag tag, IPTR def_val) {
    if (!gn) return def_val;
    for (int i = 0; i < gn->cnt; i++) {
        if (gn->tags[i] == tag) return gn->vals[i];
    }
    return def_val;
}

static void ca_node_set(ca_gen_node_t *gn, Tag tag, IPTR val) {
    if (!gn) return;
    for (int i = 0; i < gn->cnt; i++) {
        if (gn->tags[i] == tag) { gn->vals[i] = val; return; }
    }
    if (gn->cnt < 12) {
        gn->tags[gn->cnt] = tag;
        gn->vals[gn->cnt] = val;
        gn->cnt++;
    }
}

const char *ca_node_label(const struct Node *n) {
    if (!n) return "";
    const ca_gen_node_t *gn = (const ca_gen_node_t *)n;
    if (gn->magic == 0x4C424E44U) {
        const char *s = (const char *)(uintptr_t)ca_node_get(gn, CA_LBNCA_TEXT, 0U);
        if (s && s[0]) return s;
    } else if (gn->magic == 0x43484F4EU) {
        const char *s = (const char *)(uintptr_t)ca_node_get(gn, CA_CNA_TEXT, 0U);
        if (s && s[0]) return s;
    } else if (gn->magic == 0x43544142U) {
        const char *s = (const char *)(uintptr_t)ca_node_get(gn, CA_TNA_TEXT, 0U);
        if (s && s[0]) return s;
    } else if (gn->magic == 0x52424E44U) {
        const char *s = (const char *)(uintptr_t)ca_node_get(gn, CA_RBNA_LABEL, 0U);
        if (s && s[0]) return s;
    } else if (gn->magic == 0x53424E44U) {
        const char *s = (const char *)(uintptr_t)ca_node_get(gn, CA_SBNA_TEXT, 0U);
        if (s && s[0]) return s;
    }
    if (gn->text[0]) return gn->text;
    if (n->ln_Name && n->ln_Name[0]) return n->ln_Name;
    return "";
}

/* ==================== ListBrowser Extended Operations ==================== */
void ca_lb_select_all(struct List *l) {
    if (!l || !l->lh_Head) return;
    for (struct Node *n = l->lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
        ca_gen_node_t *gn = (ca_gen_node_t *)n;
        if (gn->magic == 0x4C424E44U) ca_node_set(gn, CA_LBNA_SELECTED, 1U);
    }
}

void ca_lb_clear_all(struct List *l) {
    if (!l || !l->lh_Head) return;
    for (struct Node *n = l->lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
        ca_gen_node_t *gn = (ca_gen_node_t *)n;
        if (gn->magic == 0x4C424E44U) ca_node_set(gn, CA_LBNA_SELECTED, 0U);
    }
}

void ca_lb_show_children(struct Node *parent, LONG depth) {
    if (!parent) return;
    ca_gen_node_t *pg = (ca_gen_node_t *)parent;
    if (pg->magic != 0x4C424E44U) return;
    ULONG pgen = (ULONG)ca_node_get(pg, CA_LBNA_GENERATION, 0U);
    ULONG pflg = (ULONG)ca_node_get(pg, CA_LBNA_FLAGS, 0U);
    ca_node_set(pg, CA_LBNA_FLAGS, pflg | CA_LBFLG_SHOWCHILDREN);
    for (struct Node *n = parent->ln_Succ; n && n->ln_Succ; n = n->ln_Succ) {
        ca_gen_node_t *gn = (ca_gen_node_t *)n;
        if (gn->magic != 0x4C424E44U) break;
        ULONG g = (ULONG)ca_node_get(gn, CA_LBNA_GENERATION, 0U);
        if (g <= pgen) break;
        if (depth <= 0 || g <= pgen + (ULONG)depth) {
            ULONG f = (ULONG)ca_node_get(gn, CA_LBNA_FLAGS, 0U);
            ca_node_set(gn, CA_LBNA_FLAGS, f & ~CA_LBFLG_HIDDEN);
        }
    }
}

void ca_lb_hide_children(struct Node *parent) {
    if (!parent) return;
    ca_gen_node_t *pg = (ca_gen_node_t *)parent;
    if (pg->magic != 0x4C424E44U) return;
    ULONG pgen = (ULONG)ca_node_get(pg, CA_LBNA_GENERATION, 0U);
    ULONG pflg = (ULONG)ca_node_get(pg, CA_LBNA_FLAGS, 0U);
    ca_node_set(pg, CA_LBNA_FLAGS, pflg & ~CA_LBFLG_SHOWCHILDREN);
    for (struct Node *n = parent->ln_Succ; n && n->ln_Succ; n = n->ln_Succ) {
        ca_gen_node_t *gn = (ca_gen_node_t *)n;
        if (gn->magic != 0x4C424E44U) break;
        ULONG g = (ULONG)ca_node_get(gn, CA_LBNA_GENERATION, 0U);
        if (g <= pgen) break;
        ULONG f = (ULONG)ca_node_get(gn, CA_LBNA_FLAGS, 0U);
        ca_node_set(gn, CA_LBNA_FLAGS, f | CA_LBFLG_HIDDEN);
    }
}

void ca_lb_show_all_children(struct List *l) {
    if (!l || !l->lh_Head) return;
    for (struct Node *n = l->lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
        ca_gen_node_t *gn = (ca_gen_node_t *)n;
        if (gn->magic != 0x4C424E44U) continue;
        ULONG f = (ULONG)ca_node_get(gn, CA_LBNA_FLAGS, 0U);
        f &= ~CA_LBFLG_HIDDEN;
        if (f & CA_LBFLG_HASCHILDREN) f |= CA_LBFLG_SHOWCHILDREN;
        ca_node_set(gn, CA_LBNA_FLAGS, f);
    }
}

void ca_lb_hide_all_children(struct List *l) {
    if (!l || !l->lh_Head) return;
    for (struct Node *n = l->lh_Head; n && n->ln_Succ; n = n->ln_Succ) {
        ca_gen_node_t *gn = (ca_gen_node_t *)n;
        if (gn->magic != 0x4C424E44U) continue;
        ULONG g = (ULONG)ca_node_get(gn, CA_LBNA_GENERATION, 0U);
        ULONG f = (ULONG)ca_node_get(gn, CA_LBNA_FLAGS, 0U);
        f &= ~CA_LBFLG_SHOWCHILDREN;
        if (g > 0U) f |= CA_LBFLG_HIDDEN;
        ca_node_set(gn, CA_LBNA_FLAGS, f);
    }
}

LONG ca_lb_set_col_attrs(APTR ci, const struct TagItem *tags) {
    if (!ci || !tags) return 0;
    ca_col_info_t *cols = (ca_col_info_t *)ci;
    ULONG cur = 0U;
    LONG applied = 0;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == CA_LBCIA_COLUMN) cur = (ULONG)ti->ti_Data;
        else if (ti->ti_Tag == CA_LBCIA_TITLE)  { cols[cur].title  = (const char *)(uintptr_t)ti->ti_Data; applied++; }
        else if (ti->ti_Tag == CA_LBCIA_WEIGHT) { cols[cur].weight = (ULONG)ti->ti_Data; applied++; }
        else if (ti->ti_Tag == CA_LBCIA_WIDTH)  { cols[cur].width  = (ULONG)ti->ti_Data; applied++; }
        else if (ti->ti_Tag == CA_LBCIA_FLAGS)  { cols[cur].flags  = (ULONG)ti->ti_Data; applied++; }
    }
    return applied;
}

LONG ca_lb_get_col_attrs(APTR ci, const struct TagItem *tags) {
    if (!ci || !tags) return 0;
    ca_col_info_t *cols = (ca_col_info_t *)ci;
    ULONG cur = 0U;
    LONG read_cnt = 0;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == CA_LBCIA_COLUMN) cur = (ULONG)ti->ti_Data;
        else if (!ti->ti_Data) continue;
        else if (ti->ti_Tag == CA_LBCIA_TITLE)  { *(const char **)(uintptr_t)ti->ti_Data = cols[cur].title; read_cnt++; }
        else if (ti->ti_Tag == CA_LBCIA_WEIGHT) { *(ULONG *)(uintptr_t)ti->ti_Data = cols[cur].weight; read_cnt++; }
        else if (ti->ti_Tag == CA_LBCIA_WIDTH)  { *(ULONG *)(uintptr_t)ti->ti_Data = cols[cur].width; read_cnt++; }
        else if (ti->ti_Tag == CA_LBCIA_FLAGS)  { *(ULONG *)(uintptr_t)ti->ti_Data = cols[cur].flags; read_cnt++; }
    }
    return read_cnt;
}

/* ==================== ClassAct Rich Widget Renderers ==================== */
#ifdef PFS3_FREESTANDING
void ca_draw_listbrowser(struct RastPort *rp, WORD x, WORD y, WORD w, WORD h,
                         APTR list_ptr, LONG active_idx, const char *fallback,
                         ULONG field_bg, ULONG field_tx, ULONG col_acc, ULONG col_hi, ULONG col_sh) {
    gfx_fill_rect_argb(rp, x, y, w, h, field_bg);
    gfx_draw_bevel(rp, x, y, w, h, TRUE, col_hi, col_sh);
    struct List *l = (struct List *)list_ptr;
    if (!l || !l->lh_Head) {
        if (fallback && fallback[0]) {
            gfx_draw_text_argb(rp, x + 6, y + 16, fallback, (LONG)wb_strlen(fallback), field_tx, 0, FALSE);
        }
        return;
    }
    LONG ry = y + 14;
    LONG idx = 0;
    for (struct Node *n = l->lh_Head; n && n->ln_Succ && ry < y + h - 4; n = n->ln_Succ) {
        ca_gen_node_t *gn = (ca_gen_node_t *)n;
        ULONG flg = (gn->magic == 0x4C424E44U) ? (ULONG)ca_node_get(gn, CA_LBNA_FLAGS, 0U) : 0U;
        if (flg & CA_LBFLG_HIDDEN) { idx++; continue; }
        BOOL sel = (idx == active_idx) ||
                   ((gn->magic == 0x4C424E44U) && ca_node_get(gn, CA_LBNA_SELECTED, 0U) != 0U);
        if (sel) {
            gfx_fill_rect_argb(rp, x + 2, ry - 11, (w > 4 ? w - 4 : 1), 15, col_acc);
        }
        ULONG gen = (gn->magic == 0x4C424E44U) ? (ULONG)ca_node_get(gn, CA_LBNA_GENERATION, 0U) : 0U;
        WORD indent = (WORD)(gen * 12U);
        if (flg & CA_LBFLG_HASCHILDREN) {
            const char *tw = (flg & CA_LBFLG_SHOWCHILDREN) ? "-" : "+";
            gfx_draw_text_argb(rp, x + 6 + indent, ry, tw, 1, sel ? 0xFFFFFFFFU : field_tx, 0, FALSE);
            indent = (WORD)(indent + 10);
        }
        const char *txt = ca_node_label(n);
        if (txt && txt[0]) {
            gfx_draw_text_argb(rp, x + 6 + indent, ry, txt, (LONG)wb_strlen(txt),
                               sel ? 0xFFFFFFFFU : field_tx, 0, FALSE);
        }
        ry += 15;
        idx++;
    }
}

void ca_draw_clicktab(struct RastPort *rp, WORD x, WORD y, WORD w, WORD h,
                      APTR list_ptr, const char **arr, LONG active_idx, const char *fallback,
                      ULONG col_bg, ULONG col_tx, ULONG col_acc, ULONG col_hi, ULONG col_sh) {
    const char *labels[12];
    int cnt = 0;
    if (list_ptr) {
        struct List *l = (struct List *)list_ptr;
        for (struct Node *n = l->lh_Head; n && n->ln_Succ && cnt < 12; n = n->ln_Succ) {
            labels[cnt++] = ca_node_label(n);
        }
    } else if (arr) {
        while (arr[cnt] && cnt < 12) { labels[cnt] = arr[cnt]; cnt++; }
    }
    if (cnt == 0) { labels[0] = (fallback && fallback[0]) ? fallback : "Tab 1"; cnt = 1; }
    WORD tw = (WORD)(w / cnt);
    if (tw < 24) tw = 24;
    for (int i = 0; i < cnt; i++) {
        WORD tx = (WORD)(x + i * tw);
        WORD bw = (i == cnt - 1) ? (WORD)(x + w - tx) : tw;
        BOOL act = (i == active_idx);
        ULONG bg = act ? col_bg : gfx_argb_shade(col_bg, -20);
        gfx_fill_rect_argb(rp, tx, y + (act ? 0 : 2), bw - 1, h - (act ? 0 : 2), bg);
        gfx_draw_bevel(rp, tx, y + (act ? 0 : 2), bw - 1, h - (act ? 0 : 2), FALSE, col_hi, col_sh);
        if (act) gfx_fill_rect_argb(rp, tx + 2, y + 1, bw - 5, 2, col_acc);
        const char *s = labels[i] ? labels[i] : "";
        gfx_draw_text_argb(rp, tx + 6, y + h / 2 + 4, s, (LONG)wb_strlen(s), col_tx, 0, FALSE);
    }
}

void ca_draw_radiobutton(struct RastPort *rp, WORD x, WORD y, WORD w, WORD h,
                         APTR list_ptr, const char **arr, LONG active_idx, const char *fallback,
                         ULONG col_bg, ULONG col_tx, ULONG col_acc, ULONG col_hi, ULONG col_sh) {
    (void)col_bg;
    const char *labels[12];
    int cnt = 0;
    if (list_ptr) {
        struct List *l = (struct List *)list_ptr;
        for (struct Node *n = l->lh_Head; n && n->ln_Succ && cnt < 12; n = n->ln_Succ) {
            labels[cnt++] = ca_node_label(n);
        }
    } else if (arr) {
        while (arr[cnt] && cnt < 12) { labels[cnt] = arr[cnt]; cnt++; }
    }
    if (cnt == 0) { labels[0] = (fallback && fallback[0]) ? fallback : "Option"; cnt = 1; }
    LONG row_h = (h >= cnt * 16) ? (h / cnt) : 16;
    for (int i = 0; i < cnt; i++) {
        WORD ry = (WORD)(y + i * row_h);
        if (ry + 12 > y + h) break;
        gfx_fill_rect_argb(rp, x + 2, ry + 2, 12, 12, 0xFFFFFFFFU);
        gfx_draw_bevel(rp, x + 2, ry + 2, 12, 12, TRUE, col_hi, col_sh);
        if (i == active_idx) gfx_fill_rect_argb(rp, x + 5, ry + 5, 6, 6, col_acc);
        const char *s = labels[i] ? labels[i] : "";
        gfx_draw_text_argb(rp, x + 20, ry + 12, s, (LONG)wb_strlen(s), col_tx, 0, FALSE);
    }
}

void ca_draw_speedbar(struct RastPort *rp, WORD x, WORD y, WORD w, WORD h,
                      APTR list_ptr, const char *fallback,
                      ULONG col_bg, ULONG col_tx, ULONG col_acc, ULONG col_hi, ULONG col_sh) {
    struct List *l = (struct List *)list_ptr;
    if (!l || !l->lh_Head) {
        gfx_fill_rect_argb(rp, x, y, w, h, gfx_argb_shade(col_bg, 14));
        gfx_draw_bevel(rp, x, y, w, h, FALSE, col_hi, col_sh);
        const char *s = (fallback && fallback[0]) ? fallback : "Tool";
        gfx_draw_text_argb(rp, x + 6, y + h / 2 + 4, s, (LONG)wb_strlen(s), col_tx, 0, FALSE);
        return;
    }
    int cnt = 0;
    for (struct Node *n = l->lh_Head; n && n->ln_Succ && cnt < 16; n = n->ln_Succ) cnt++;
    if (cnt <= 0) return;
    WORD bx = x;
    WORD bw = (WORD)(w / cnt);
    if (bw < 24) bw = 24;
    for (struct Node *n = l->lh_Head; n && n->ln_Succ && bx < x + w - 8; n = n->ln_Succ) {
        ca_gen_node_t *gn = (ca_gen_node_t *)n;
        BOOL is_sp = (gn->magic == 0x53424E44U) && ca_node_get(gn, CA_SBNA_SPACER, 0U) != 0U;
        if (is_sp) { bx = (WORD)(bx + 8); continue; }
        BOOL sel = (gn->magic == 0x53424E44U) && ca_node_get(gn, CA_SBNA_SELECTED, 0U) != 0U;
        gfx_fill_rect_argb(rp, bx, y, bw - 2, h, sel ? col_acc : gfx_argb_shade(col_bg, 14));
        gfx_draw_bevel(rp, bx, y, bw - 2, h, sel, col_hi, col_sh);
        const char *s = ca_node_label(n);
        if (s && s[0]) gfx_draw_text_argb(rp, bx + 4, y + h / 2 + 4, s, (LONG)wb_strlen(s), sel ? 0xFFFFFFFFU : col_tx, 0, FALSE);
        bx = (WORD)(bx + bw);
    }
}

void ca_draw_palette(struct RastPort *rp, WORD x, WORD y, WORD w, WORD h,
                     LONG selected_pen, ULONG col_hi, ULONG col_sh) {
    static const ULONG pal[8] = {
        0xFFB4B6BAU, 0xFF10141AU, 0xFFFFFFFFU, 0xFF2E69B5U,
        0xFFD9413BU, 0xFF3AA65DU, 0xFFF0B429U, 0xFF6E737BU
    };
    WORD cw = (WORD)(w / 4);
    WORD ch = (WORD)(h / 2);
    if (cw < 8) cw = 8;
    if (ch < 8) ch = 8;
    for (int i = 0; i < 8; i++) {
        WORD px = (WORD)(x + (i % 4) * cw);
        WORD py = (WORD)(y + (i / 4) * ch);
        gfx_fill_rect_argb(rp, px + 1, py + 1, cw - 2, ch - 2, pal[i]);
        gfx_draw_bevel(rp, px, py, cw, ch, (i == selected_pen), col_hi, col_sh);
    }
}

void ca_draw_datebrowser(struct RastPort *rp, WORD x, WORD y, WORD w, WORD h,
                         LONG day, LONG month, LONG year,
                         ULONG field_bg, ULONG field_tx, ULONG col_acc, ULONG col_hi, ULONG col_sh) {
    if (month < 1 || month > 12) month = 12;
    if (year < 1978 || year > 2200) year = 2026;
    if (day < 1 || day > 31) day = 26;
    gfx_fill_rect_argb(rp, x, y, w, h, field_bg);
    gfx_draw_bevel(rp, x, y, w, h, TRUE, col_hi, col_sh);
    char hdr[32];
    wb_snprintf(hdr, sizeof(hdr), "%04ld-%02ld", (long)year, (long)month);
    gfx_fill_rect_argb(rp, x + 2, y + 2, w - 4, 14, col_acc);
    gfx_draw_text_argb(rp, x + 6, y + 12, hdr, (LONG)wb_strlen(hdr), 0xFFFFFFFFU, 0, FALSE);
    UWORD mdays = JulianMonthDays((UWORD)month, year);
    UWORD wd0 = JulianWeekDay(1U, (UWORD)month, year);
    WORD cw = (WORD)((w - 4) / 7);
    WORD ch = (WORD)((h - 18) / 6);
    if (cw < 10 || ch < 10) return;
    for (UWORD d = 1; d <= mdays; d++) {
        int slot = (int)wd0 + (int)(d - 1U);
        WORD cx = (WORD)(x + 2 + (slot % 7) * cw);
        WORD cy = (WORD)(y + 18 + (slot / 7) * ch);
        if ((LONG)d == day) gfx_fill_rect_argb(rp, cx, cy, cw - 1, ch - 1, col_acc);
        char ds[4];
        wb_snprintf(ds, sizeof(ds), "%u", (unsigned)d);
        gfx_draw_text_argb(rp, cx + 2, cy + ch - 2, ds, (LONG)wb_strlen(ds),
                           ((LONG)d == day) ? 0xFFFFFFFFU : field_tx, 0, FALSE);
    }
}
#endif /* PFS3_FREESTANDING */

/* ==================== resource.library v47 Real IFF (.rct) Parser ==================== */
#define CA_RCT_MAGIC 0x52435444U /* 'RCTD' */
#define CA_MAX_RCT_OBJS 32

typedef struct ca_rct_handle {
    ULONG magic;
    ULONG open_cnt;
    ULONG obj_count;
    char  class_names[CA_MAX_RCT_OBJS][40];
    ULONG obj_ids[CA_MAX_RCT_OBJS];
    APTR  objs[CA_MAX_RCT_OBJS];
} ca_rct_handle_t;

static ULONG ca_rd32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}

APTR ca_rct_open(APTR res, struct Screen *scr, APTR cat) {
    (void)scr; (void)cat;
    ca_rct_handle_t *h = (ca_rct_handle_t *)wb_zalloc(sizeof(*h));
    if (!h) return NULL;
    h->magic = CA_RCT_MAGIC;
    h->open_cnt = 1U;
    /* Parse minimal IFF FORM .... RCTD / OBJD chunks if a valid memory pointer is given */
    if (res) {
        const UBYTE *b = (const UBYTE *)res;
        if (b[0] == 'F' && b[1] == 'O' && b[2] == 'R' && b[3] == 'M' &&
            b[8] == 'R' && b[9] == 'C' && b[10] == 'T' && b[11] == 'D') {
            ULONG fsize = ca_rd32be(b + 4);
            ULONG pos = 12U;
            while (pos + 8U <= fsize + 8U && h->obj_count < CA_MAX_RCT_OBJS) {
                ULONG cid = ca_rd32be(b + pos);
                ULONG clen = ca_rd32be(b + pos + 4U);
                pos += 8U;
                if (cid == 0x4F424A44U /* 'OBJD' */ && clen >= 8U) {
                    ULONG oid = ca_rd32be(b + pos);
                    const char *cname = (const char *)(b + pos + 4U);
                    ULONG idx = h->obj_count++;
                    h->obj_ids[idx] = oid;
                    wb_strncpy(h->class_names[idx], cname, sizeof(h->class_names[idx]) - 1);
                }
                pos += clen + (clen & 1U);
            }
        }
    }
    return h;
}

void ca_rct_close(APTR res) {
    ca_rct_handle_t *h = (ca_rct_handle_t *)res;
    if (!h || h->magic != CA_RCT_MAGIC) return;
    h->magic = 0;
    wb_free(h);
}

APTR ca_rct_new_obj(APTR res, ULONG id, const struct TagItem *tags) {
    ca_rct_handle_t *h = (ca_rct_handle_t *)res;
    const char *cname = "rootclass";
    ULONG slot = CA_MAX_RCT_OBJS;
    if (h && h->magic == CA_RCT_MAGIC) {
        for (ULONG i = 0; i < h->obj_count; i++) {
            if (h->obj_ids[i] == id) { cname = h->class_names[i]; slot = i; break; }
        }
    }
    APTR obj = NewObjectA(NULL, cname, tags);
    if (obj && slot < CA_MAX_RCT_OBJS) h->objs[slot] = obj;
    return obj;
}

APTR *ca_rct_new_group(APTR res, ULONG id, const struct TagItem *tags) {
    (void)id; (void)tags;
    ca_rct_handle_t *h = (ca_rct_handle_t *)res;
    ULONG n = (h && h->magic == CA_RCT_MAGIC && h->obj_count > 0U) ? h->obj_count : 1U;
    APTR *arr = (APTR *)wb_zalloc((size_t)(n + 1U) * sizeof(APTR));
    if (!arr) return NULL;
    if (h && h->magic == CA_RCT_MAGIC) {
        for (ULONG i = 0; i < h->obj_count; i++) {
            if (!h->objs[i]) h->objs[i] = NewObjectA(NULL, h->class_names[i], tags);
            arr[i] = h->objs[i];
        }
    }
    return arr;
}

APTR *ca_rct_get_array(APTR res, APTR obj, ULONG id) {
    (void)obj;
    ca_rct_handle_t *h = (ca_rct_handle_t *)res;
    if (!h || h->magic != CA_RCT_MAGIC) return NULL;
    for (ULONG i = 0; i < h->obj_count; i++) {
        if (h->obj_ids[i] == id && h->objs[i]) return &h->objs[i];
    }
    return NULL;
}
