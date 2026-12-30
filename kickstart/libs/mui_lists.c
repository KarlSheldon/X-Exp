/* Clean-room MUI 3.8 / MUI 5 list family for muimaster.library v20.68060:
 * List, Listview, Floattext, Dirlist, Volumelist, Scrmodelist, Applist, Cclist,
 * Pubscreenlist, Imagebrowser, Popstring, Popobject, Poplist, Popasl, Popscreen.
 * Written from the public MUI ABI only (attribute/method IDs and documented
 * behaviour). Strictly portable C11: no VLAs, no compiler extensions. */

#include "mui_widget_priv.h"
#include "libraries/asl.h"
#include "utility/hooks.h"
#include "graphics/displayinfo.h"

/* ---- Public special values (exact public ABI) ---- */
#ifndef MUIV_List_Active_Top
#define MUIV_List_Active_Top      (-2)
#define MUIV_List_Active_Bottom   (-3)
#define MUIV_List_Active_Up       (-4)
#define MUIV_List_Active_Down     (-5)
#define MUIV_List_Active_PageUp   (-6)
#define MUIV_List_Active_PageDown (-7)
#endif
#ifndef MUIV_List_Remove_Selected
#define MUIV_List_Remove_Selected (-3)
#endif
#ifndef MUIV_List_Jump_Top
#define MUIV_List_Jump_Top        0
#define MUIV_List_Jump_Active    (-1)
#define MUIV_List_Jump_Bottom    (-2)
#define MUIV_List_Jump_Down      (-3)
#define MUIV_List_Jump_Up        (-4)
#endif
#ifndef MUIV_List_Move_Top
#define MUIV_List_Move_Top        0
#define MUIV_List_Move_Active    (-1)
#define MUIV_List_Move_Bottom    (-2)
#define MUIV_List_Move_Next      (-3)
#define MUIV_List_Move_Previous  (-4)
#endif
#ifndef MUIV_List_Exchange_Top
#define MUIV_List_Exchange_Top       0
#define MUIV_List_Exchange_Active   (-1)
#define MUIV_List_Exchange_Bottom   (-2)
#define MUIV_List_Exchange_Next     (-3)
#define MUIV_List_Exchange_Previous (-4)
#endif
#ifndef MUIV_List_Redraw_Active
#define MUIV_List_Redraw_Active  (-1)
#define MUIV_List_Redraw_All     (-2)
#define MUIV_List_Redraw_Entry   (-3)
#endif
#ifndef MUIV_List_GetEntry_Active
#define MUIV_List_GetEntry_Active (-1)
#endif
#ifndef MUIV_Listview_MultiSelect_None
#define MUIV_Listview_MultiSelect_None    0
#define MUIV_Listview_MultiSelect_Default 1
#define MUIV_Listview_MultiSelect_Shifted 2
#define MUIV_Listview_MultiSelect_Always  3
#endif
#ifndef MUIV_Listview_ScrollerPos_Default
#define MUIV_Listview_ScrollerPos_Default 0
#define MUIV_Listview_ScrollerPos_Left    1
#define MUIV_Listview_ScrollerPos_Right   2
#define MUIV_Listview_ScrollerPos_None    3
#endif
#ifndef MUI_LPR_ABOVE
#define MUI_LPR_ABOVE (1 << 0)
#define MUI_LPR_BELOW (1 << 1)
#define MUI_LPR_LEFT  (1 << 2)
#define MUI_LPR_RIGHT (1 << 3)
#endif
#ifndef MUIA_List_TopPixel
#define MUIA_List_TopPixel        0x80429df3UL
#define MUIA_List_TotalPixel      0x8042a5d4UL
#define MUIA_List_VisiblePixel    0x80429e86UL
#endif
#ifndef MUIA_List_ClickColumn
#define MUIA_List_ClickColumn     0x8042d1b3UL
#endif
#ifndef MUIA_List_SelectChange
#define MUIA_List_SelectChange    0x80422f1aUL
#endif
#ifndef MUIA_Listview_Visible
#define MUIA_Listview_Visible     0x8042191fUL
#endif
#ifndef MUIA_Listview_SelectChange
#define MUIA_Listview_SelectChange 0x8042178fUL
#endif
#ifndef MUIM_List_Clear
#define MUIM_List_Clear 0x8042ad89UL
#endif
#ifndef MUIM_List_CreateImage
#define MUIM_List_CreateImage     0x80429804UL
#define MUIM_List_DeleteImage     0x80420f58UL
#endif
#ifndef MUIA_Floattext_Text
#define MUIA_Floattext_Text 0x8042d16aUL
#endif
#ifndef MUIA_Volumelist_Dummy
#define MUIA_Volumelist_Dummy     0
#endif
#ifndef MUIA_Popstring_Button
#define MUIA_Popstring_Button 0x8042d0b9UL
#endif
#ifndef MUIA_Popasl_Type
#define MUIA_Popasl_Type 0x8042df3dUL
#endif
#ifndef MUIA_Poplist_Array
#define MUIA_Poplist_Array 0x8042084cUL
#endif
#ifndef MUIA_Scrmodelist_Dummy
#define MUIA_Scrmodelist_Dummy 0
#endif

#define LST_MAXCOL     16
#define LST_DBLCLK_US  500000UL

/* A Dirlist entry uses the public dos/dos.h FileInfoBlock binary layout so that
 * applications reading entries through MUIM_List_GetEntry see the fields they
 * expect (fib_DirEntryType, fib_FileName, fib_Size ...). */
typedef struct mw_fib {
    LONG  fib_DiskKey;
    LONG  fib_DirEntryType;
    char  fib_FileName[108];
    LONG  fib_Protection;
    LONG  fib_EntryType;
    LONG  fib_Size;
    LONG  fib_NumBlocks;
    LONG  fib_Days, fib_Minute, fib_Tick;
    char  fib_Comment[80];
    UWORD fib_OwnerUID, fib_OwnerGID;
    char  fib_Reserved[32];
} mw_fib_t;

typedef struct {
    LONG  col;
    UBYTE bar;
    LONG  weight;
    LONG  minw, maxw;
    char  pre[24];
} lst_col_t;

typedef struct {
    APTR  *ents;
    UBYTE *sel;
    LONG   n, cap;
    LONG   active, first, visible;
    struct Hook *cons, *des, *disp, *cmp;
    UBYTE  cons_str, des_str, disp_str, cmp_str;
    APTR   pool;
    lst_col_t cols[LST_MAXCOL];
    LONG   ncols;
    char  *format;
    IPTR   title;
    UBYTE  input, stripes, quiet, quiet_dirty, autovis, adjw, adjh, kbd_active;
    UBYTE  dragging, readonly_frame, nlist;
    LONG   multi;
    LONG   minlineh;
    APTR   vbar, owner;
    ULONG  last_s, last_m;
    LONG   last_row, click_col, def_click_col;
    LONG   colw[LST_MAXCOL];
    LONG   row_h, title_h;
} lst_data_t;

static struct IClass *g_cl_list, *g_cl_listview, *g_cl_popstring, *g_cl_popobject;
typedef struct { APTR list, bar; LONG scrollpos; UBYTE input; } lv_data_t;

static BOOL lst_is_special_hook(IPTR v) {
    return (v == (IPTR)(intptr_t)-1 || v == (IPTR)0xFFFFFFFFUL) ? TRUE : FALSE;
}

/* ======================= entry helpers ======================= */
static BOOL lst_ensure(lst_data_t *d, LONG need) {
    if (need <= d->cap) return TRUE;
    LONG nc = d->cap ? d->cap * 2 : 32;
    while (nc < need) nc *= 2;
    APTR *ne = (APTR *)wb_malloc((size_t)nc * sizeof(APTR));
    UBYTE *ns = (UBYTE *)wb_malloc((size_t)nc);
    if (!ne || !ns) { if (ne) wb_free(ne); if (ns) wb_free(ns); return FALSE; }
    if (d->n > 0) {
        wb_memcpy(ne, d->ents, (size_t)d->n * sizeof(APTR));
        wb_memcpy(ns, d->sel, (size_t)d->n);
    }
    if (d->ents) wb_free(d->ents);
    if (d->sel) wb_free(d->sel);
    d->ents = ne; d->sel = ns; d->cap = nc;
    return TRUE;
}

static APTR lst_construct(lst_data_t *d, APTR e) {
    if (d->cons_str) return (APTR)mw_strdup((const char *)e);
    if (d->cons) return (APTR)(uintptr_t)CallHookPkt(d->cons, d->pool, e);
    return e;
}

static void lst_destruct(lst_data_t *d, APTR e) {
    if (!e) return;
    if (d->des_str) { wb_free(e); return; }
    if (d->des) (void)CallHookPkt(d->des, d->pool, e);
}

/* Fill cols[0..LST_MAXCOL-1] for an entry (NULL entry = title row).
 * arr is a LST_MAXCOL+1 scratch array: arr[0] is the MUI "array[-1]" slot. */
static void lst_columns(lst_data_t *d, APTR e, const char **cols, char **arr, char *buf, size_t bufsz) {
    for (int i = 0; i < LST_MAXCOL; i++) cols[i] = "";
    if (d->disp && !d->disp_str) {
        for (int i = 0; i <= LST_MAXCOL; i++) arr[i] = NULL;
        (void)CallHookPkt(d->disp, (APTR)(arr + 1), e);
        for (int i = 0; i < LST_MAXCOL; i++) cols[i] = arr[i + 1] ? arr[i + 1] : "";
        return;
    }
    const char *s = (const char *)e;
    if (!e) {
        if (d->title && d->title != 1) s = (const char *)(uintptr_t)d->title;
        else s = "";
    }
    if (d->ncols <= 1 || !wb_strchr(s, '\t')) { cols[0] = s; return; }
    wb_strncpy(buf, s, bufsz - 1);
    buf[bufsz - 1] = '\0';
    int c = 0;
    char *p = buf;
    cols[c++] = p;
    while (*p && c < LST_MAXCOL) {
        if (*p == '\t') { *p = '\0'; cols[c++] = p + 1; }
        p++;
    }
}

static LONG lst_compare(lst_data_t *d, APTR a, APTR b) {
    if (d->cmp && !d->cmp_str) return (LONG)CallHookPkt(d->cmp, b, a);
    const char *sa, *sb;
    const char *ca[LST_MAXCOL], *cb[LST_MAXCOL];
    char *arr[LST_MAXCOL + 1];
    char ba[256], bb[256];
    if (d->disp && !d->disp_str) {
        lst_columns(d, a, ca, arr, ba, sizeof(ba));
        wb_strncpy(ba, ca[0], sizeof(ba) - 1); ba[sizeof(ba) - 1] = '\0';
        lst_columns(d, b, cb, arr, bb, sizeof(bb));
        sa = ba; sb = cb[0];
    } else {
        sa = a ? (const char *)a : "";
        sb = b ? (const char *)b : "";
    }
    return (LONG)wb_stricmp(sa, sb);
}

static void lst_parse_format(lst_data_t *d, const char *fmt) {
    wb_memset(d->cols, 0, sizeof(d->cols));
    d->ncols = 1;
    for (int i = 0; i < LST_MAXCOL; i++) { d->cols[i].col = i; d->cols[i].weight = 100; d->cols[i].maxw = -1; }
    if (!fmt || !*fmt) return;
    int ci = 0;
    const char *p = fmt;
    while (*p && ci < LST_MAXCOL) {
        lst_col_t *c = &d->cols[ci];
        while (*p && *p != ',') {
            while (*p == ' ') p++;
            if (wb_strnicmp(p, "BAR", 3) == 0) { c->bar = 1; p += 3; }
            else if (wb_strnicmp(p, "COL=", 4) == 0) { c->col = wb_atoi(p + 4); p += 4; while (*p >= '0' && *p <= '9') p++; }
            else if (wb_strnicmp(p, "W=", 2) == 0) { c->weight = wb_atoi(p + 2); p += 2; while ((*p >= '0' && *p <= '9') || *p == '-') p++; }
            else if (wb_strnicmp(p, "MIW=", 4) == 0) { c->minw = wb_atoi(p + 4); p += 4; while (*p >= '0' && *p <= '9') p++; }
            else if (wb_strnicmp(p, "MAW=", 4) == 0) { c->maxw = wb_atoi(p + 4); p += 4; while (*p >= '0' && *p <= '9') p++; }
            else if (wb_strnicmp(p, "DELTA=", 6) == 0) { p += 6; while (*p >= '0' && *p <= '9') p++; }
            else if (wb_strnicmp(p, "P=", 2) == 0) {
                p += 2;
                size_t k = 0;
                while (*p && *p != ',' && *p != ' ' && k + 1 < sizeof(c->pre)) c->pre[k++] = *p++;
                c->pre[k] = '\0';
            } else if (*p && *p != ',') p++;
        }
        if (c->col < 0 || c->col >= LST_MAXCOL) c->col = ci;
        ci++;
        if (*p == ',') { p++; if (ci < LST_MAXCOL) d->ncols = ci + 1; }
    }
    if (ci > d->ncols) d->ncols = ci;
}

static LONG lst_row_h(APTR obj, lst_data_t *d) {
    LONG h = mw_font_h(obj) + 2;
    if (d->minlineh > h) h = d->minlineh;
    return h;
}

static void lst_calc_visible(APTR obj, lst_data_t *d) {
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    d->row_h = lst_row_h(obj, d);
    d->title_h = d->title ? d->row_h + 2 : 0;
    LONG v = (h - d->title_h) / (d->row_h > 0 ? d->row_h : 1);
    if (v < 1) v = 1;
    d->visible = v;
    (void)x; (void)y; (void)w;
}

static void lst_clamp_first(lst_data_t *d) {
    LONG maxf = d->n - d->visible;
    if (maxf < 0) maxf = 0;
    if (d->first > maxf) d->first = maxf;
    if (d->first < 0) d->first = 0;
}

static void lst_sync_bar(APTR obj, lst_data_t *d) {
    (void)obj;
    if (d->vbar) mw_prop_update_quiet(d->vbar, d->n, d->visible, d->first);
}

static void lst_refresh(APTR obj, lst_data_t *d) {
    lst_clamp_first(d);
    lst_sync_bar(obj, d);
    if (d->quiet) { d->quiet_dirty = 1; return; }
    mw_redraw(obj);
}

/* NList.mcc public attribute IDs mirrored when a List runs in NList mode. */
static Tag lst_nlist_alias(Tag attr) {
    switch (attr) {
        case MUIA_List_Active:       return 0x9d51004cUL;
        case MUIA_List_Entries:      return 0x9d510056UL;
        case MUIA_List_First:        return 0x9d510057UL;
        case MUIA_List_DoubleClick:  return 0x9d510047UL;
        case MUIA_List_SelectChange: return 0x9d51004bUL;
        default: return 0;
    }
}

static void lst_fire(APTR obj, lst_data_t *d, Tag attr, IPTR val) {
    mui_notify_fire(obj, attr, val);
    if (d->owner) mui_notify_fire(d->owner, attr, val);
    if (d->nlist) {
        Tag na = lst_nlist_alias(attr);
        if (na) {
            IPTR nv = (attr == MUIA_List_DoubleClick) ? (IPTR)(LONG)d->active : val;
            mui_notify_fire(obj, na, nv);
            if (d->owner) mui_notify_fire(d->owner, na, nv);
        }
    }
}

static void lst_make_visible(lst_data_t *d, LONG pos) {
    if (pos < 0 || pos >= d->n) return;
    if (pos < d->first) d->first = pos;
    else if (pos >= d->first + d->visible) d->first = pos - d->visible + 1;
    lst_clamp_first(d);
}

static void lst_set_first(APTR obj, lst_data_t *d, LONG f, BOOL notify) {
    LONG old = d->first;
    d->first = f;
    lst_clamp_first(d);
    if (d->first == old) return;
    if (notify) lst_fire(obj, d, MUIA_List_First, (IPTR)d->first);
    lst_refresh(obj, d);
}

static void lst_set_active(APTR obj, lst_data_t *d, LONG a, BOOL notify) {
    LONG cur = d->active;
    switch (a) {
        case MUIV_List_Active_Top:      a = 0; break;
        case MUIV_List_Active_Bottom:   a = d->n - 1; break;
        case MUIV_List_Active_Up:       a = cur < 0 ? d->n - 1 : cur - 1; if (a < 0) a = 0; break;
        case MUIV_List_Active_Down:     a = cur < 0 ? 0 : cur + 1; if (a >= d->n) a = d->n - 1; break;
        case MUIV_List_Active_PageUp:   a = cur < 0 ? 0 : cur - (d->visible > 1 ? d->visible - 1 : 1); if (a < 0) a = 0; break;
        case MUIV_List_Active_PageDown: a = cur < 0 ? 0 : cur + (d->visible > 1 ? d->visible - 1 : 1); if (a >= d->n) a = d->n - 1; break;
        default: break;
    }
    if (a < 0 || a >= d->n) a = MUIV_List_Active_Off;
    if (a == cur) return;
    d->active = a;
    if (a >= 0) lst_make_visible(d, a);
    if (notify) lst_fire(obj, d, MUIA_List_Active, (IPTR)(LONG)a);
    lst_refresh(obj, d);
}

static LONG lst_insert_raw(lst_data_t *d, APTR e, LONG pos) {
    if (!lst_ensure(d, d->n + 1)) return -1;
    if (pos == MUIV_List_Insert_Sorted) {
        LONG lo = 0, hi = d->n;
        while (lo < hi) {
            LONG mid = (lo + hi) / 2;
            if (lst_compare(d, d->ents[mid], e) <= 0) lo = mid + 1; else hi = mid;
        }
        pos = lo;
    } else if (pos == MUIV_List_Insert_Active) pos = d->active >= 0 ? d->active : 0;
    else if (pos == MUIV_List_Insert_Bottom || pos < 0 || pos > d->n) pos = d->n;
    if (pos < d->n) {
        wb_memmove(&d->ents[pos + 1], &d->ents[pos], (size_t)(d->n - pos) * sizeof(APTR));
        wb_memmove(&d->sel[pos + 1], &d->sel[pos], (size_t)(d->n - pos));
    }
    d->ents[pos] = e;
    d->sel[pos] = 0;
    d->n++;
    if (d->active >= pos) d->active++;
    return pos;
}

static LONG lst_insert(APTR obj, lst_data_t *d, APTR *ents, LONG count, LONG pos) {
    LONG last = -1;
    if (!ents) return -1;
    LONG oldn = d->n;
    for (LONG i = 0; count < 0 ? ents[i] != NULL : i < count; i++) {
        APTR c = lst_construct(d, ents[i]);
        if (!c) continue;
        last = lst_insert_raw(d, c, pos);
        if (last < 0) break;
        if (pos >= 0 && pos != MUIV_List_Insert_Bottom) pos = last + 1;
    }
    if (d->n != oldn) {
        lst_fire(obj, d, MUIA_List_Entries, (IPTR)d->n);
        lst_refresh(obj, d);
    }
    return last;
}

static void lst_remove_at(lst_data_t *d, LONG pos) {
    if (pos < 0 || pos >= d->n) return;
    lst_destruct(d, d->ents[pos]);
    if (pos < d->n - 1) {
        wb_memmove(&d->ents[pos], &d->ents[pos + 1], (size_t)(d->n - pos - 1) * sizeof(APTR));
        wb_memmove(&d->sel[pos], &d->sel[pos + 1], (size_t)(d->n - pos - 1));
    }
    d->n--;
    if (d->active == pos) { if (d->active >= d->n) d->active = d->n - 1; }
    else if (d->active > pos) d->active--;
}

static void lst_clear(APTR obj, lst_data_t *d, BOOL notify) {
    for (LONG i = 0; i < d->n; i++) lst_destruct(d, d->ents[i]);
    BOOL had = d->n > 0;
    d->n = 0; d->first = 0;
    LONG olda = d->active;
    d->active = MUIV_List_Active_Off;
    if (notify && had) lst_fire(obj, d, MUIA_List_Entries, 0);
    if (notify && olda != MUIV_List_Active_Off) lst_fire(obj, d, MUIA_List_Active, (IPTR)(LONG)MUIV_List_Active_Off);
    lst_refresh(obj, d);
}

static LONG lst_resolve_pos(lst_data_t *d, LONG pos, LONG ref, BOOL allow_next) {
    if (pos == -1) return d->active;
    if (pos == -2) return d->n - 1;
    if (allow_next && pos == -3) return ref + 1;
    if (allow_next && pos == -4) return ref - 1;
    return pos;
}

static void lst_sort(APTR obj, lst_data_t *d) {
    APTR act = d->active >= 0 && d->active < d->n ? d->ents[d->active] : NULL;
    for (LONG i = 1; i < d->n; i++) {
        APTR e = d->ents[i];
        UBYTE s = d->sel[i];
        LONG j = i - 1;
        while (j >= 0 && lst_compare(d, d->ents[j], e) > 0) {
            d->ents[j + 1] = d->ents[j]; d->sel[j + 1] = d->sel[j]; j--;
        }
        d->ents[j + 1] = e; d->sel[j + 1] = s;
    }
    if (act) for (LONG i = 0; i < d->n; i++) if (d->ents[i] == act) { d->active = i; break; }
    lst_refresh(obj, d);
}

static LONG lst_selected_count(lst_data_t *d) {
    LONG c = 0;
    for (LONG i = 0; i < d->n; i++) if (d->sel[i]) c++;
    return c;
}

/* Column pixel widths for the current inner width. */
static void lst_layout_columns(APTR obj, lst_data_t *d, LONG w) {
    if (d->ncols <= 1) { d->colw[0] = w; return; }
    LONG want[LST_MAXCOL], total = 0, wsum = 0;
    const char *cols[LST_MAXCOL];
    char *arr[LST_MAXCOL + 1];
    char buf[512];
    for (LONG c = 0; c < d->ncols; c++) want[c] = 8;
    LONG lim = d->n < 256 ? d->n : 256;
    for (LONG r = -1; r < lim; r++) {
        if (r < 0 && !d->title) continue;
        lst_columns(d, r < 0 ? NULL : d->ents[r], cols, arr, buf, sizeof(buf));
        for (LONG c = 0; c < d->ncols; c++) {
            LONG tw = mw_text_w(obj, cols[d->cols[c].col]) + 8;
            if (tw > want[c]) want[c] = tw;
        }
    }
    for (LONG c = 0; c < d->ncols; c++) {
        if (d->cols[c].minw > 0) { LONG mn = w * d->cols[c].minw / 100; if (want[c] < mn) want[c] = mn; }
        if (d->cols[c].maxw > 0) { LONG mx = w * d->cols[c].maxw / 100; if (want[c] > mx) want[c] = mx; }
        total += want[c];
        wsum += d->cols[c].weight > 0 ? d->cols[c].weight : 0;
    }
    if (total > w && total > 0) {
        LONG acc = 0;
        for (LONG c = 0; c < d->ncols; c++) { d->colw[c] = want[c] * w / total; acc += d->colw[c]; }
        d->colw[d->ncols - 1] += w - acc;
    } else {
        LONG extra = w - total, acc = 0;
        for (LONG c = 0; c < d->ncols; c++) {
            LONG add = wsum > 0 ? extra * (d->cols[c].weight > 0 ? d->cols[c].weight : 0) / wsum : 0;
            d->colw[c] = want[c] + add; acc += d->colw[c];
        }
        d->colw[d->ncols - 1] += w - acc;
    }
}

static void lst_draw_row(APTR obj, lst_data_t *d, struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, APTR e, BOOL title, BOOL hilite) {
    const char *cols[LST_MAXCOL];
    char *arr[LST_MAXCOL + 1];
    char buf[512];
    lst_columns(d, title ? NULL : e, cols, arr, buf, sizeof(buf));
    LONG cx = x;
    ULONG fg = mui_pen_argb(hilite ? MPEN_MARKTEXT : MPEN_TEXT);
    for (LONG c = 0; c < d->ncols; c++) {
        LONG cw = d->colw[c];
        const char *pre = d->cols[c].pre[0] ? d->cols[c].pre : NULL;
        if (cw > 4) mui_text_draw(rp, cx + 2, y, cw - 4, h, cols[d->cols[c].col], pre, 0, 1, fg);
        cx += cw;
        if (d->cols[c].bar && c < d->ncols - 1)
            gfx_draw_line_argb(rp, cx - 1, y, cx - 1, y + h - 1, mui_pen_argb(MPEN_SHADOW));
    }
    (void)obj; (void)w;
}

static void lst_draw(APTR obj, lst_data_t *d) {
    struct RastPort *rp = mw_rp(obj);
    if (!rp) return;
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    lst_calc_visible(obj, d);
    lst_clamp_first(d);
    lst_layout_columns(obj, d, w);
    LONG ry = y;
    if (d->title) {
        gfx_fill_rect_argb(rp, x, ry, w, d->row_h, mui_pen_argb(MPEN_HALFSHINE));
        lst_draw_row(obj, d, rp, x, ry, w, d->row_h, NULL, TRUE, FALSE);
        gfx_draw_line_argb(rp, x, ry + d->row_h, x + w - 1, ry + d->row_h, mui_pen_argb(MPEN_SHADOW));
        ry += d->title_h;
    }
    for (LONG i = 0; i < d->visible + 1; i++) {
        LONG idx = d->first + i;
        LONG yy = ry + i * d->row_h;
        if (yy >= y + h) break;
        LONG rh = d->row_h;
        if (yy + rh > y + h) rh = y + h - yy;
        if (idx >= d->n) break;
        BOOL is_sel = d->multi ? (d->sel[idx] != 0) : (idx == d->active);
        if (d->multi && idx == d->active && !d->sel[idx] && lst_selected_count(d) == 0) is_sel = TRUE;
        if (is_sel) gfx_fill_rect_argb(rp, x, yy, w, rh, mui_pen_argb(d->kbd_active || !d->multi ? MPEN_MARK : MPEN_FILL));
        else if (d->stripes && (idx & 1)) gfx_fill_rect_argb(rp, x, yy, w, rh, mui_pen_argb(MPEN_HALFSHINE));
        lst_draw_row(obj, d, rp, x, yy, w, rh, d->ents[idx], FALSE, is_sel);
        if (idx == d->active && d->multi && d->kbd_active) {
            ULONG cc = mui_pen_argb(MPEN_SHADOW);
            gfx_draw_line_argb(rp, x, yy, x + w - 1, yy, cc);
            gfx_draw_line_argb(rp, x, yy + rh - 1, x + w - 1, yy + rh - 1, cc);
            gfx_draw_line_argb(rp, x, yy, x, yy + rh - 1, cc);
            gfx_draw_line_argb(rp, x + w - 1, yy, x + w - 1, yy + rh - 1, cc);
        }
    }
    lst_sync_bar(obj, d);
}

static LONG lst_row_at(APTR obj, lst_data_t *d, LONG mx, LONG my, LONG *col, WORD *flags) {
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    lst_calc_visible(obj, d);
    WORD fl = 0;
    if (my < y + d->title_h) fl |= MUI_LPR_ABOVE;
    if (my >= y + h) fl |= MUI_LPR_BELOW;
    if (mx < x) fl |= MUI_LPR_LEFT;
    if (mx >= x + w) fl |= MUI_LPR_RIGHT;
    if (flags) *flags = fl;
    if (col) {
        LONG cx = x, c = 0;
        if (d->ncols > 1) lst_layout_columns(obj, d, w);
        for (c = 0; c < d->ncols - 1; c++) { if (mx < cx + d->colw[c]) break; cx += d->colw[c]; }
        *col = c;
    }
    if (fl) return -1;
    LONG r = d->first + (my - y - d->title_h) / (d->row_h > 0 ? d->row_h : 1);
    return (r >= 0 && r < d->n) ? r : -1;
}

static BOOL lst_is_dblclick(lst_data_t *d, const struct IntuiMessage *im, LONG row) {
    BOOL dbl = FALSE;
    if (row == d->last_row) {
        ULONG ds = im->Seconds - d->last_s;
        if (ds <= 1) {
            LONG us = (LONG)(ds * 1000000UL) + (LONG)im->Micros - (LONG)d->last_m;
            if (us >= 0 && (ULONG)us < LST_DBLCLK_US) dbl = TRUE;
        }
    }
    d->last_s = im->Seconds; d->last_m = im->Micros; d->last_row = dbl ? -1 : row;
    return dbl;
}

static void lst_apply(APTR obj, lst_data_t *d, struct TagItem *tags, BOOL is_new) {
    struct TagItem *p = tags, *ti;
    BOOL nn = is_new || mw_nonotify(tags);
    LONG want_active = -100;
    while ((ti = NextTagItem(&p)) != NULL) {
        IPTR v = ti->ti_Data;
        switch (ti->ti_Tag) {
            case MUIA_List_ConstructHook:
                d->cons_str = lst_is_special_hook(v) ? 1 : 0;
                d->cons = d->cons_str ? NULL : (struct Hook *)(uintptr_t)v; break;
            case MUIA_List_DestructHook:
                d->des_str = lst_is_special_hook(v) ? 1 : 0;
                d->des = d->des_str ? NULL : (struct Hook *)(uintptr_t)v; break;
            case MUIA_List_DisplayHook:
                d->disp_str = lst_is_special_hook(v) ? 1 : 0;
                d->disp = d->disp_str ? NULL : (struct Hook *)(uintptr_t)v; break;
            case MUIA_List_CompareHook:
                d->cmp_str = lst_is_special_hook(v) ? 1 : 0;
                d->cmp = d->cmp_str ? NULL : (struct Hook *)(uintptr_t)v; break;
            case MUIA_List_Pool: d->pool = (APTR)(uintptr_t)v; break;
            case MUIA_List_Format:
                mw_set_str(&d->format, (const char *)(uintptr_t)v);
                lst_parse_format(d, d->format);
                if (!is_new) lst_refresh(obj, d);
                break;
            case MUIA_List_Title: d->title = v; if (!is_new) lst_refresh(obj, d); break;
            case MUIA_List_Input: d->input = v ? 1 : 0; break;
            case MUIA_List_MultiSelect: d->multi = (LONG)v; break;
            case MUIA_List_Stripes: d->stripes = v ? 1 : 0; if (!is_new) lst_refresh(obj, d); break;
            case MUIA_List_AutoVisible: d->autovis = v ? 1 : 0; break;
            case MUIA_List_AdjustWidth: d->adjw = v ? 1 : 0; break;
            case MUIA_List_AdjustHeight: d->adjh = v ? 1 : 0; break;
            case MUIA_List_MinLineHeight: d->minlineh = (LONG)v; break;
            case MUIA_List_Quiet:
                d->quiet = v ? 1 : 0;
                if (!d->quiet && d->quiet_dirty) { d->quiet_dirty = 0; lst_refresh(obj, d); }
                break;
            case MUIA_List_First: lst_set_first(obj, d, (LONG)v, !nn); break;
            case MUIA_List_Active: want_active = (LONG)v; break;
            case MUIA_Listview_DefClickColumn: d->def_click_col = (LONG)v; break;
            case MW_TAG_LIST_VBAR: d->vbar = (APTR)(uintptr_t)v; lst_sync_bar(obj, d); break;
            case MW_TAG_LIST_OWNER: d->owner = (APTR)(uintptr_t)v; break;
            case MUIA_List_SourceArray:
                if (v) lst_insert(obj, d, (APTR *)(uintptr_t)v, -1, MUIV_List_Insert_Bottom);
                break;
            default: break;
        }
    }
    if (want_active != -100) {
        if (is_new) { d->active = (want_active >= 0 && want_active < d->n) ? want_active : MUIV_List_Active_Off; if (want_active == MUIV_List_Active_Top && d->n) d->active = 0; }
        else lst_set_active(obj, d, want_active, !nn);
    }
}

static IPTR lst_method(APTR obj, lst_data_t *d, Msg msg, BOOL *handled) {
    ULONG mid = msg[0];
    *handled = TRUE;
    switch (mid) {
        case MUIM_List_Insert: {
            struct MUIP_List_Insert *m = (struct MUIP_List_Insert *)msg;
            return (IPTR)(LONG)lst_insert(obj, d, m->entries, m->count, m->pos);
        }
        case MUIM_List_InsertSingle: {
            struct MUIP_List_InsertSingle *m = (struct MUIP_List_InsertSingle *)msg;
            APTR one[2];
            one[0] = m->entry; one[1] = NULL;
            if (!m->entry) return (IPTR)(LONG)-1;
            return (IPTR)(LONG)lst_insert(obj, d, one, 1, m->pos);
        }
        case MUIM_List_Remove: {
            LONG pos = ((struct MUIP_List_Remove *)msg)->pos;
            LONG olda = d->active, oldn = d->n;
            if (pos == MUIV_List_Remove_Selected) {
                BOOL any = FALSE;
                for (LONG i = d->n - 1; i >= 0; i--) if (d->sel[i]) { lst_remove_at(d, i); any = TRUE; }
                if (!any && d->active >= 0) lst_remove_at(d, d->active);
            } else {
                if (pos == MUIV_List_Remove_First) pos = 0;
                else if (pos == MUIV_List_Remove_Active) pos = d->active;
                else if (pos == MUIV_List_Remove_Last) pos = d->n - 1;
                lst_remove_at(d, pos);
            }
            if (d->n != oldn) lst_fire(obj, d, MUIA_List_Entries, (IPTR)d->n);
            if (d->active != olda) lst_fire(obj, d, MUIA_List_Active, (IPTR)(LONG)d->active);
            lst_refresh(obj, d);
            return 0;
        }
        case MUIM_List_Clear: lst_clear(obj, d, TRUE); return 0;
        case MUIM_List_GetEntry: {
            struct MUIP_List_GetEntry *m = (struct MUIP_List_GetEntry *)msg;
            LONG pos = m->pos == MUIV_List_GetEntry_Active ? d->active : m->pos;
            APTR e = (pos >= 0 && pos < d->n) ? d->ents[pos] : NULL;
            if (m->entry) *m->entry = e;
            return (IPTR)(uintptr_t)e;
        }
        case MUIM_List_Jump: {
            LONG pos = ((struct MUIP_List_Jump *)msg)->pos;
            if (pos == MUIV_List_Jump_Active) pos = d->active;
            else if (pos == MUIV_List_Jump_Bottom) pos = d->n - 1;
            else if (pos == MUIV_List_Jump_Down) pos = d->first + d->visible;
            else if (pos == MUIV_List_Jump_Up) pos = d->first - 1;
            if (pos >= 0 && pos < d->n) {
                LONG of = d->first;
                lst_make_visible(d, pos);
                if (d->first != of) { lst_fire(obj, d, MUIA_List_First, (IPTR)d->first); lst_refresh(obj, d); }
            }
            return 0;
        }
        case MUIM_List_Move: {
            struct MUIP_List_Move *m = (struct MUIP_List_Move *)msg;
            LONG from = lst_resolve_pos(d, m->from, 0, FALSE);
            LONG to = lst_resolve_pos(d, m->to, from, TRUE);
            if (from < 0 || from >= d->n || to < 0 || to >= d->n || from == to) return 0;
            APTR e = d->ents[from]; UBYTE s = d->sel[from];
            if (from < to) {
                wb_memmove(&d->ents[from], &d->ents[from + 1], (size_t)(to - from) * sizeof(APTR));
                wb_memmove(&d->sel[from], &d->sel[from + 1], (size_t)(to - from));
            } else {
                wb_memmove(&d->ents[to + 1], &d->ents[to], (size_t)(from - to) * sizeof(APTR));
                wb_memmove(&d->sel[to + 1], &d->sel[to], (size_t)(from - to));
            }
            d->ents[to] = e; d->sel[to] = s;
            if (d->active == from) d->active = to;
            else if (from < to && d->active > from && d->active <= to) d->active--;
            else if (from > to && d->active >= to && d->active < from) d->active++;
            lst_refresh(obj, d);
            return 0;
        }
        case MUIM_List_Exchange: {
            struct MUIP_List_Exchange *m = (struct MUIP_List_Exchange *)msg;
            LONG a = lst_resolve_pos(d, m->pos1, 0, FALSE);
            LONG b = lst_resolve_pos(d, m->pos2, a, TRUE);
            if (a < 0 || a >= d->n || b < 0 || b >= d->n || a == b) return 0;
            APTR e = d->ents[a]; d->ents[a] = d->ents[b]; d->ents[b] = e;
            UBYTE s = d->sel[a]; d->sel[a] = d->sel[b]; d->sel[b] = s;
            if (d->active == a) d->active = b; else if (d->active == b) d->active = a;
            lst_refresh(obj, d);
            return 0;
        }
        case MUIM_List_Select: {
            struct MUIP_List_Select *m = (struct MUIP_List_Select *)msg;
            LONG lo, hi;
            if (m->pos == MUIV_List_Select_All) { lo = 0; hi = d->n - 1; }
            else { LONG p0 = m->pos == MUIV_List_Select_Active ? d->active : m->pos; lo = hi = p0; }
            if (lo < 0 || hi >= d->n) { if (m->state) *m->state = 0; return 0; }
            LONG cnt = 0;
            BOOL changed = FALSE;
            for (LONG i = lo; i <= hi; i++) {
                UBYTE old = d->sel[i];
                switch (m->seltype) {
                    case MUIV_List_Select_Off:    d->sel[i] = 0; break;
                    case MUIV_List_Select_On:     d->sel[i] = 1; break;
                    case MUIV_List_Select_Toggle: d->sel[i] = d->sel[i] ? 0 : 1; break;
                    default: break;
                }
                if (d->sel[i]) cnt++;
                if (old != d->sel[i]) changed = TRUE;
            }
            if (m->state) *m->state = (m->pos == MUIV_List_Select_All) ? cnt : (LONG)d->sel[lo];
            if (changed) { lst_fire(obj, d, MUIA_List_SelectChange, 1); lst_refresh(obj, d); }
            return 0;
        }
        case MUIM_List_NextSelected: {
            LONG *pp = ((struct MUIP_List_NextSelected *)msg)->pos;
            if (!pp) return 0;
            LONG start = *pp == MUIV_List_NextSelected_Start ? 0 : *pp + 1;
            if (*pp == MUIV_List_NextSelected_Start && lst_selected_count(d) == 0) {
                *pp = d->active >= 0 ? d->active : MUIV_List_NextSelected_End;
                return 0;
            }
            if (*pp != MUIV_List_NextSelected_Start && lst_selected_count(d) == 0) { *pp = MUIV_List_NextSelected_End; return 0; }
            for (LONG i = start; i < d->n; i++) if (d->sel[i]) { *pp = i; return 0; }
            *pp = MUIV_List_NextSelected_End;
            return 0;
        }
        case MUIM_List_Redraw: lst_refresh(obj, d); return 0;
        case MUIM_List_Sort: lst_sort(obj, d); return 0;
        case MUIM_List_TestPos: {
            struct MUIP_List_TestPos *m = (struct MUIP_List_TestPos *)msg;
            if (!m->res) return 0;
            LONG col = 0; WORD fl = 0;
            LONG r = lst_row_at(obj, d, m->x, m->y, &col, &fl);
            LONG x, y, w, h;
            mw_inner(obj, &x, &y, &w, &h);
            m->res->entry = r;
            m->res->column = (WORD)col;
            m->res->flags = fl;
            m->res->xoffset = (WORD)(m->x - x);
            m->res->yoffset = (WORD)(r >= 0 ? (m->y - y - d->title_h) % (d->row_h > 0 ? d->row_h : 1) : 0);
            return 0;
        }
        case MUIM_List_CreateImage: return 0;
        case MUIM_List_DeleteImage: return 0;
        default: break;
    }
    *handled = FALSE;
    return 0;
}

static BOOL lst_get(lst_data_t *d, struct opGet *og) {
    IPTR *s = og->opg_Storage;
    switch (og->opg_AttrID) {
        case MUIA_List_Active:      *s = (IPTR)(LONG)d->active; return TRUE;
        case MUIA_List_Entries:     *s = (IPTR)d->n; return TRUE;
        case MUIA_List_First:       *s = (IPTR)d->first; return TRUE;
        case MUIA_List_Visible:     *s = (IPTR)d->visible; return TRUE;
        case MUIA_List_Format:      *s = (IPTR)(uintptr_t)d->format; return TRUE;
        case MUIA_List_Title:       *s = d->title; return TRUE;
        case MUIA_List_Input:       *s = (IPTR)d->input; return TRUE;
        case MUIA_List_MultiSelect: *s = (IPTR)d->multi; return TRUE;
        case MUIA_List_Quiet:       *s = (IPTR)d->quiet; return TRUE;
        case MUIA_List_Stripes:     *s = (IPTR)d->stripes; return TRUE;
        case MUIA_List_Pool:        *s = (IPTR)(uintptr_t)d->pool; return TRUE;
        case MUIA_List_DoubleClick: *s = 0; return TRUE;
        case MUIA_List_ClickColumn: *s = (IPTR)d->click_col; return TRUE;
        case MUIA_List_TopPixel:    *s = (IPTR)(d->first * (d->row_h ? d->row_h : 10)); return TRUE;
        case MUIA_List_TotalPixel:  *s = (IPTR)(d->n * (d->row_h ? d->row_h : 10)); return TRUE;
        case MUIA_List_VisiblePixel:*s = (IPTR)(d->visible * (d->row_h ? d->row_h : 10)); return TRUE;
        default: return FALSE;
    }
}

static BOOL lst_handle_input(APTR obj, lst_data_t *d, struct IntuiMessage *im) {
    mui_area_priv_t *ap = mui_ap(obj);
    if (!im || (ap && ap->disabled)) return FALSE;
    if (im->Class == IDCMP_RAWKEY && (im->Code == MW_RAW_WHEEL_UP || im->Code == MW_RAW_WHEEL_DOWN) && mw_inside(obj, im->MouseX, im->MouseY)) {
        lst_set_first(obj, d, d->first + (im->Code == MW_RAW_WHEEL_UP ? -3 : 3), TRUE);
        return TRUE;
    }
    if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
        if (!mw_inside(obj, im->MouseX, im->MouseY)) return FALSE;
        APTR wo = mw_winobj(obj);
        if (wo && d->input) mui_win_set_active_obj(wo, obj);
        if (!d->input) return TRUE;
        LONG col = 0;
        LONG row = lst_row_at(obj, d, im->MouseX, im->MouseY, &col, NULL);
        if (row < 0) return TRUE;
        d->click_col = col;
        BOOL shift = (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? TRUE : FALSE;
        if (d->multi) {
            BOOL toggle = (d->multi == MUIV_Listview_MultiSelect_Always) || shift;
            if (toggle) d->sel[row] = d->sel[row] ? 0 : 1;
            else { for (LONG i = 0; i < d->n; i++) d->sel[i] = 0; d->sel[row] = 1; }
            lst_fire(obj, d, MUIA_List_SelectChange, 1);
        }
        lst_set_active(obj, d, row, TRUE);
        d->dragging = 1;
        if (lst_is_dblclick(d, im, row)) {
            lst_fire(obj, d, MUIA_List_DoubleClick, 1);
            d->dragging = 0;
        }
        mw_redraw(obj);
        return TRUE;
    }
    if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP && d->dragging) { d->dragging = 0; return TRUE; }
    if (im->Class == IDCMP_MOUSEMOVE && d->dragging) {
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        LONG my = im->MouseY;
        LONG row;
        if (my < y + d->title_h) row = d->first > 0 ? d->first - 1 : 0;
        else if (my >= y + h) row = d->first + d->visible < d->n ? d->first + d->visible : d->n - 1;
        else row = lst_row_at(obj, d, x + 1, my, NULL, NULL);
        if (row >= 0 && row != d->active) {
            if (d->multi && d->multi != MUIV_Listview_MultiSelect_Shifted) d->sel[row] = 1;
            lst_set_active(obj, d, row, TRUE);
        }
        return TRUE;
    }
    if (!d->kbd_active) return FALSE;
    if (im->Class == IDCMP_RAWKEY && !(im->Code & 0x80)) {
        LONG a = 0;
        switch (im->Code) {
            case MW_RAW_UP:   a = (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? MUIV_List_Active_PageUp : MUIV_List_Active_Up; break;
            case MW_RAW_DOWN: a = (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? MUIV_List_Active_PageDown : MUIV_List_Active_Down; break;
            case MW_RAW_PGUP: a = MUIV_List_Active_PageUp; break;
            case MW_RAW_PGDN: a = MUIV_List_Active_PageDown; break;
            case MW_RAW_HOME: a = MUIV_List_Active_Top; break;
            case MW_RAW_END:  a = MUIV_List_Active_Bottom; break;
            default: return FALSE;
        }
        if (d->input) lst_set_active(obj, d, a, TRUE);
        else {
            LONG nf = d->first;
            if (a == MUIV_List_Active_Up) nf--; else if (a == MUIV_List_Active_Down) nf++;
            else if (a == MUIV_List_Active_PageUp) nf -= d->visible; else if (a == MUIV_List_Active_PageDown) nf += d->visible;
            else if (a == MUIV_List_Active_Top) nf = 0; else nf = d->n;
            lst_set_first(obj, d, nf, TRUE);
        }
        return TRUE;
    }
    if (im->Class == IDCMP_VANILLAKEY) {
        if ((im->Code == 13 || im->Code == 10) && d->active >= 0) { lst_fire(obj, d, MUIA_List_DoubleClick, 1); return TRUE; }
        if (im->Code == ' ' && d->multi && d->active >= 0) {
            d->sel[d->active] = d->sel[d->active] ? 0 : 1;
            lst_fire(obj, d, MUIA_List_SelectChange, 1);
            lst_refresh(obj, d);
            return TRUE;
        }
    }
    return FALSE;
}

/* ======================= List.mui ======================= */
static IPTR list_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        lst_data_t *d = (lst_data_t *)INST_DATA(cl, o);
        d->active = MUIV_List_Active_Off;
        d->input = 1;
        d->visible = 1;
        d->last_row = -1;
        lst_parse_format(d, NULL);
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList;
        mui_area_priv_t *ap = mui_ap(o);
        if (ap && !GetTagData(MUIA_Background, 0, tags)) ap->bg = MUII_ListBack;
        lst_apply(o, d, tags, TRUE);
        if (ap) ap->cycle_chain = d->input ? 1 : ap->cycle_chain;
        return (IPTR)o;
    }
    lst_data_t *d = (lst_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        lst_clear(obj, d, FALSE);
        if (d->ents) wb_free(d->ents);
        if (d->sel) wb_free(d->sel);
        if (d->format) wb_free(d->format);
        d->ents = NULL; d->sel = NULL; d->format = NULL; d->cap = 0;
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        lst_apply(obj, d, ((struct opSet *)msg)->ops_AttrList, FALSE);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        if (lst_get(d, (struct opGet *)msg)) return 1;
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_GoActive)   { d->kbd_active = 1; mw_redraw(obj); return 1; }
    if (mid == MUIM_GoInactive) { d->kbd_active = 0; mw_redraw(obj); return 1; }
    if (mid == MUIM_AskMinMax) {
        LONG rh = lst_row_h(obj, d);
        LONG th = d->title ? rh + 2 : 0;
        LONG minw = 40, defw = 160, defh = th + rh * 6, maxh = MUI_MAXMAX, maxw = MUI_MAXMAX;
        if (d->adjw || d->adjh) {
            LONG cw = 0;
            LONG lim = d->n < 256 ? d->n : 256;
            const char *cols[LST_MAXCOL];
            char *arr[LST_MAXCOL + 1];
            char buf[512];
            for (LONG r = 0; r < lim; r++) {
                lst_columns(d, d->ents[r], cols, arr, buf, sizeof(buf));
                LONG tw = 0;
                for (LONG c = 0; c < d->ncols; c++) tw += mw_text_w(obj, cols[d->cols[c].col]) + 8;
                if (tw > cw) cw = tw;
            }
            if (d->adjw) { minw = defw = maxw = cw > 40 ? cw : 40; }
            if (d->adjh) { defh = maxh = th + rh * (d->n > 0 ? d->n : 1); }
        }
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, minw, th + rh, defw, defh, maxw, maxh);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        lst_draw(obj, d);
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        if (lst_handle_input(obj, d, ((struct MUIP_HandleInput *)msg)->imsg)) return 1;
        return boopsi_do_super(cl, obj, msg);
    }
    BOOL handled = FALSE;
    IPTR r = lst_method(obj, d, msg, &handled);
    if (handled) return r;
    return boopsi_do_super(cl, obj, msg);
}

static lst_data_t *lst_of(APTR o) {
    if (!o || !g_cl_list) return NULL;
    return (lst_data_t *)INST_DATA(g_cl_list, o);
}

void mui_list_set_nlist_mode(APTR list, BOOL on) {
    lst_data_t *d = lst_of(list);
    if (d) d->nlist = on ? 1 : 0;
}

APTR mui_list_inner(APTR obj) {
    if (!obj) return NULL;
    if (g_cl_listview && boopsi_is_subclass(OCLASS(obj), MUIC_Listview)) {
        lv_data_t *d = (lv_data_t *)INST_DATA(g_cl_listview, obj);
        return d->list;
    }
    return obj;
}

static void lst_add_string(APTR o, const char *s) {
    struct MUIP_List_InsertSingle m;
    m.MethodID = MUIM_List_InsertSingle;
    m.entry = (APTR)(uintptr_t)s;
    m.pos = MUIV_List_Insert_Bottom;
    boopsi_do_method(o, (Msg)&m);
}

/* ======================= Listview.mui ======================= */

static BOOL lv_is_list_tag(Tag t) {
    return ((t & 0xFFFF0000UL) == 0x80420000UL) && t != MUIA_Listview_List && t != MUIA_Listview_ScrollerPos &&
           (t == MUIA_List_Active || t == MUIA_List_Entries || t == MUIA_List_First || t == MUIA_List_Format ||
            t == MUIA_List_Title || t == MUIA_List_Quiet || t == MUIA_List_Visible || t == MUIA_List_MultiSelect ||
            t == MUIA_List_Input || t == MUIA_List_Stripes || t == MUIA_List_ConstructHook || t == MUIA_List_DestructHook ||
            t == MUIA_List_DisplayHook || t == MUIA_List_CompareHook || t == MUIA_List_SourceArray ||
            t == MUIA_List_AdjustWidth || t == MUIA_List_AdjustHeight || t == MUIA_List_AutoVisible ||
            t == MUIA_List_Pool || t == MUIA_List_MinLineHeight || t == MUIA_List_ClickColumn ||
            t == MUIA_Listview_DefClickColumn || t == MUIA_List_TopPixel || t == MUIA_List_TotalPixel ||
            t == MUIA_List_VisiblePixel);
}

static IPTR listview_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem *tags = os->ops_AttrList;
        APTR list = (APTR)(uintptr_t)GetTagData(MUIA_Listview_List, 0, tags);
        LONG input = (LONG)GetTagData(MUIA_Listview_Input, 1, tags);
        LONG multi = (LONG)GetTagData(MUIA_Listview_MultiSelect, 0, tags);
        LONG spos = (LONG)GetTagData(MUIA_Listview_ScrollerPos, MUIV_Listview_ScrollerPos_Default, tags);
        if (!list) list = mui_new_obj(MUIC_List, TAG_DONE);
        if (!list) return 0;
        mui_set(list, MUIA_List_Input, (IPTR)(input ? 1 : 0));
        if (multi) mui_set(list, MUIA_List_MultiSelect, (IPTR)multi);
        {
            mui_area_priv_t *lap = mui_ap(list);
            if (lap && lap->frame == MUIV_Frame_None)
                mui_set(list, MUIA_Frame, (IPTR)(input ? MUIV_Frame_InputList : MUIV_Frame_ReadList));
            if (lap && !input) lap->bg = MUII_ReadListBack;
        }
        APTR bar = (spos == MUIV_Listview_ScrollerPos_None) ? NULL : mui_new_obj(MUIC_Scrollbar, TAG_DONE);
        BOOL left = (spos == MUIV_Listview_ScrollerPos_Left);
        struct TagItem t[7];
        int k = 0;
        t[k].ti_Tag = MUIA_Group_Horiz;   t[k].ti_Data = 1; k++;
        t[k].ti_Tag = MUIA_Group_Spacing; t[k].ti_Data = 0; k++;
        if (bar && left) { t[k].ti_Tag = MUIA_Group_Child; t[k].ti_Data = (IPTR)(uintptr_t)bar; k++; }
        t[k].ti_Tag = MUIA_Group_Child;   t[k].ti_Data = (IPTR)(uintptr_t)list; k++;
        if (bar && !left) { t[k].ti_Tag = MUIA_Group_Child; t[k].ti_Data = (IPTR)(uintptr_t)bar; k++; }
        t[k].ti_Tag = TAG_MORE;           t[k].ti_Data = (IPTR)(uintptr_t)tags; k++;
        t[k].ti_Tag = TAG_DONE;           t[k].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        lv_data_t *d = (lv_data_t *)INST_DATA(cl, o);
        d->list = list; d->bar = bar; d->scrollpos = spos; d->input = input ? 1 : 0;
        lst_data_t *ld = lst_of(list);
        if (ld) { ld->owner = o; ld->vbar = bar; }
        if (bar) mw_prop_link(bar, list, MUIA_List_First);
        /* Forward List attributes given to the Listview. */
        struct TagItem *p = tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL)
            if (lv_is_list_tag(ti->ti_Tag) && ti->ti_Tag != MUIA_List_Input && ti->ti_Tag != MUIA_List_MultiSelect)
                mui_set(list, ti->ti_Tag, ti->ti_Data);
        return (IPTR)o;
    }
    lv_data_t *d = (lv_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL nn = mw_nonotify(tags);
        while ((ti = NextTagItem(&p)) != NULL) {
            if (lv_is_list_tag(ti->ti_Tag) && d->list) {
                struct TagItem ft[3];
                ft[0].ti_Tag = nn ? MUIA_NoNotify : TAG_IGNORE; ft[0].ti_Data = 1;
                ft[1].ti_Tag = ti->ti_Tag; ft[1].ti_Data = ti->ti_Data;
                ft[2].ti_Tag = TAG_DONE; ft[2].ti_Data = 0;
                boopsi_set_attrs_ex(d->list, ft, NULL, 0);
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Listview_List) { *og->opg_Storage = (IPTR)(uintptr_t)d->list; return 1; }
        if (og->opg_AttrID == MUIA_Listview_ScrollerPos) { *og->opg_Storage = (IPTR)d->scrollpos; return 1; }
        if (og->opg_AttrID == MUIA_Listview_ClickColumn) { lst_data_t *ld = lst_of(d->list); *og->opg_Storage = ld ? (IPTR)ld->click_col : 0; return 1; }
        if (og->opg_AttrID == MUIA_Listview_DoubleClick) { *og->opg_Storage = 0; return 1; }
        if (lv_is_list_tag(og->opg_AttrID) && d->list) return boopsi_do_method(d->list, msg);
        return boopsi_do_super(cl, obj, msg);
    }
    if ((mid & 0xFFFF0000UL) == 0x80420000UL && d->list) {
        switch (mid) {
            case MUIM_List_Insert: case MUIM_List_InsertSingle: case MUIM_List_Remove: case MUIM_List_Clear:
            case MUIM_List_GetEntry: case MUIM_List_Jump: case MUIM_List_Move: case MUIM_List_Exchange:
            case MUIM_List_Select: case MUIM_List_NextSelected: case MUIM_List_Redraw: case MUIM_List_Sort:
            case MUIM_List_TestPos: case MUIM_List_CreateImage: case MUIM_List_DeleteImage:
                return boopsi_do_method(d->list, msg);
            default: break;
        }
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Floattext.mui ======================= */
typedef struct { char *text; LONG wrapw, tabsize; UBYTE justify; char skip[16]; } ft_data_t;

static void ft_rewrap(APTR obj, ft_data_t *f, LONG w) {
    lst_data_t *d = lst_of(obj);
    if (!d) return;
    lst_clear(obj, d, FALSE);
    f->wrapw = w;
    if (!f->text) { lst_refresh(obj, d); return; }
    struct RastPort *rp = mw_rp(obj);
    LONG maxw = w > 16 ? w - 6 : 200;
    char line[512];
    const char *p = f->text;
    LONG ts = f->tabsize > 0 ? f->tabsize : 8;
    while (*p) {
        LONG n = 0, lastsp = -1;
        const char *ls = p;
        (void)ls;
        while (*p && *p != '\n' && n < (LONG)sizeof(line) - 1) {
            char c = *p;
            if (f->skip[0] && wb_strchr(f->skip, c)) { p++; continue; }
            if (c == '\t') {
                LONG sp = ts - (n % ts);
                while (sp-- > 0 && n < (LONG)sizeof(line) - 1) line[n++] = ' ';
                lastsp = n - 1;
                p++;
                continue;
            }
            line[n] = c;
            if (c == ' ') lastsp = n;
            n++;
            p++;
            line[n] = '\0';
            if (rp && (LONG)TextLength(rp, line, (ULONG)n) > maxw && n > 1) {
                if (lastsp > 0) {
                    LONG back = n - lastsp - 1;
                    p -= back;
                    n = lastsp;
                } else { p--; n--; }
                break;
            }
        }
        line[n] = '\0';
        while (n > 0 && line[n - 1] == ' ') line[--n] = '\0';
        APTR e = (APTR)mw_strdup(line);
        if (e) lst_insert_raw(d, e, MUIV_List_Insert_Bottom);
        if (*p == '\n') p++;
        else while (*p == ' ') p++;
    }
    lst_refresh(obj, d);
}

static IPTR floattext_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem t[5];
        t[0].ti_Tag = MUIA_List_Input;   t[0].ti_Data = 0;
        t[1].ti_Tag = MUIA_List_ConstructHook; t[1].ti_Data = 0;
        t[2].ti_Tag = MUIA_List_DestructHook;  t[2].ti_Data = (IPTR)(intptr_t)-1;
        t[3].ti_Tag = TAG_MORE;          t[3].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        t[4].ti_Tag = TAG_DONE;          t[4].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        ft_data_t *f = (ft_data_t *)INST_DATA(cl, o);
        f->tabsize = (LONG)GetTagData(MUIA_Floattext_TabSize, 8, os->ops_AttrList);
        f->justify = GetTagData(MUIA_Floattext_Justify, 0, os->ops_AttrList) ? 1 : 0;
        const char *sk = (const char *)(uintptr_t)GetTagData(MUIA_Floattext_SkipChars, 0, os->ops_AttrList);
        if (sk) wb_strncpy(f->skip, sk, sizeof(f->skip) - 1);
        const char *tx = (const char *)(uintptr_t)GetTagData(MUIA_Floattext_Text, 0, os->ops_AttrList);
        if (tx) mw_set_str(&f->text, tx);
        f->wrapw = -1;
        mui_area_priv_t *ap = mui_ap(o);
        if (ap && !GetTagData(MUIA_Background, 0, os->ops_AttrList)) ap->bg = MUII_ReadListBack;
        if (f->text) ft_rewrap(o, f, 300);
        return (IPTR)o;
    }
    ft_data_t *f = (ft_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        if (f->text) wb_free(f->text);
        f->text = NULL;
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        BOOL re = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Floattext_Text) { mw_set_str(&f->text, (const char *)(uintptr_t)ti->ti_Data); re = TRUE; }
            else if (ti->ti_Tag == MUIA_Floattext_Justify) { f->justify = ti->ti_Data ? 1 : 0; re = TRUE; }
            else if (ti->ti_Tag == MUIA_Floattext_TabSize) { f->tabsize = (LONG)ti->ti_Data; re = TRUE; }
            else if (ti->ti_Tag == MUIA_Floattext_SkipChars) {
                f->skip[0] = '\0';
                if (ti->ti_Data) wb_strncpy(f->skip, (const char *)(uintptr_t)ti->ti_Data, sizeof(f->skip) - 1);
                re = TRUE;
            }
        }
        if (re) { LONG x, y, w, h; mw_inner(obj, &x, &y, &w, &h); ft_rewrap(obj, f, w > 0 ? w : 300); }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Floattext_Text) { *og->opg_Storage = (IPTR)(uintptr_t)f->text; return 1; }
        if (og->opg_AttrID == MUIA_Floattext_Justify) { *og->opg_Storage = (IPTR)f->justify; return 1; }
        if (og->opg_AttrID == MUIA_Floattext_TabSize) { *og->opg_Storage = (IPTR)f->tabsize; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Floattext_Append) {
        const char *add = ((struct MUIP_Floattext_Append *)msg)->Text;
        if (add) {
            size_t a = f->text ? wb_strlen(f->text) : 0, b = wb_strlen(add);
            char *nt = (char *)wb_malloc(a + b + 1);
            if (nt) {
                if (a) wb_memcpy(nt, f->text, a);
                wb_memcpy(nt + a, add, b);
                nt[a + b] = '\0';
                if (f->text) wb_free(f->text);
                f->text = nt;
                LONG x, y, w, h;
                mw_inner(obj, &x, &y, &w, &h);
                ft_rewrap(obj, f, w > 0 ? w : 300);
            }
        }
        return 0;
    }
    if (mid == MUIM_Draw) {
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        if (w > 0 && w != f->wrapw) {
            lst_data_t *d = lst_of(obj);
            UBYTE q = d ? d->quiet : 0;
            if (d) d->quiet = 1;
            ft_rewrap(obj, f, w);
            if (d) { d->quiet = q; d->quiet_dirty = 0; }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Dirlist.mui (+ Imagebrowser) ======================= */
typedef struct {
    char *dir, *accept, *reject, *path;
    LONG nfiles, ndrawers, status, sorttype;
    UBYTE files_only, drawers_only, sort_dirs, sort_hl, reject_icons, multi_dirs;
    struct Hook disp_hook;
    char  sizebuf[24];
} dl_data_t;

static struct IClass *g_cl_dirlist;

/* Small AmigaDOS-style pattern matcher supporting #?, ?, * and (a|b). */
static BOOL dl_match(const char *pat, const char *s) {
    if (!pat || !*pat) return TRUE;
    while (*pat) {
        if (pat[0] == '#' && pat[1] == '?') {
            pat += 2;
            if (!*pat) return TRUE;
            for (; *s; s++) if (dl_match(pat, s)) return TRUE;
            return dl_match(pat, s);
        }
        if (*pat == '*') {
            pat++;
            if (!*pat) return TRUE;
            for (; *s; s++) if (dl_match(pat, s)) return TRUE;
            return dl_match(pat, s);
        }
        if (*pat == '(') {
            const char *end = wb_strchr(pat, ')');
            if (!end) return FALSE;
            const char *alt = pat + 1;
            while (alt < end) {
                const char *bar = alt;
                while (bar < end && *bar != '|') bar++;
                char sub[128];
                size_t al = (size_t)(bar - alt);
                size_t rl = wb_strlen(end + 1);
                if (al + rl < sizeof(sub)) {
                    wb_memcpy(sub, alt, al);
                    wb_memcpy(sub + al, end + 1, rl + 1);
                    if (dl_match(sub, s)) return TRUE;
                }
                alt = bar + 1;
            }
            return FALSE;
        }
        if (!*s) return FALSE;
        if (*pat != '?') {
            char a = *pat, b = *s;
            if (a >= 'a' && a <= 'z') a = (char)(a - 32);
            if (b >= 'a' && b <= 'z') b = (char)(b - 32);
            if (a != b) return FALSE;
        }
        pat++; s++;
    }
    return *s == '\0';
}

static ULONG dl_display(struct Hook *h, APTR arr_obj, APTR entry) {
    char **arr = (char **)arr_obj;
    mw_fib_t *fib = (mw_fib_t *)entry;
    dl_data_t *dd = (dl_data_t *)h->h_Data;
    if (!fib) { arr[0] = (char *)"Name"; arr[1] = (char *)"Size"; return 0; }
    arr[0] = fib->fib_FileName;
    if (fib->fib_DirEntryType > 0) arr[1] = (char *)"\33r\33bDrawer";
    else { wb_snprintf(dd->sizebuf, sizeof(dd->sizebuf), "\33r%ld", (long)fib->fib_Size); arr[1] = dd->sizebuf; }
    return 0;
}

static void dl_reread(APTR obj, dl_data_t *dd) {
    lst_data_t *d = lst_of(obj);
    if (!d) return;
    lst_clear(obj, d, FALSE);
    dd->nfiles = dd->ndrawers = 0;
    dd->status = 0;
    if (!dd->dir || !dd->dir[0]) { lst_refresh(obj, d); return; }
    dd->status = 1;
    enum { DL_MAX = 512 };
    wb_dirent_t *ents = (wb_dirent_t *)wb_malloc(sizeof(wb_dirent_t) * DL_MAX);
    if (!ents) { dd->status = 0; return; }
    int got = wb_dir_list(dd->dir, ents, DL_MAX);
    for (int i = 0; i < got; i++) {
        BOOL isdir = ents[i].is_dir ? TRUE : FALSE;
        if (isdir && dd->files_only) continue;
        if (!isdir && dd->drawers_only) continue;
        if (!isdir) {
            if (dd->reject_icons) {
                size_t nl = wb_strlen(ents[i].name);
                if (nl > 5 && wb_stricmp(ents[i].name + nl - 5, ".info") == 0) continue;
            }
            if (dd->accept && dd->accept[0] && !dl_match(dd->accept, ents[i].name)) continue;
            if (dd->reject && dd->reject[0] && dl_match(dd->reject, ents[i].name)) continue;
        }
        mw_fib_t *fib = (mw_fib_t *)wb_zalloc(sizeof(mw_fib_t));
        if (!fib) break;
        wb_strncpy(fib->fib_FileName, ents[i].name, sizeof(fib->fib_FileName) - 1);
        fib->fib_DirEntryType = isdir ? 2 : -3;
        fib->fib_EntryType = fib->fib_DirEntryType;
        fib->fib_Size = (LONG)ents[i].size;
        fib->fib_NumBlocks = (LONG)((ents[i].size + 511) / 512);
        if (isdir) dd->ndrawers++; else dd->nfiles++;
        lst_insert_raw(d, fib, MUIV_List_Insert_Bottom);
    }
    wb_free(ents);
    /* Sort: drawers first (SortDirs 0), by name (0), date (1, n/a) or size (2). */
    for (LONG i = 1; i < d->n; i++) {
        mw_fib_t *e = (mw_fib_t *)d->ents[i];
        LONG j = i - 1;
        for (; j >= 0; j--) {
            mw_fib_t *p = (mw_fib_t *)d->ents[j];
            LONG c = 0;
            BOOL pd = p->fib_DirEntryType > 0, ed = e->fib_DirEntryType > 0;
            if (pd != ed && dd->sort_dirs != 2) c = (dd->sort_dirs == 0) ? (pd ? -1 : 1) : (pd ? 1 : -1);
            else if (dd->sorttype == 2) c = p->fib_Size < e->fib_Size ? -1 : (p->fib_Size > e->fib_Size ? 1 : 0);
            else c = (LONG)wb_stricmp(p->fib_FileName, e->fib_FileName);
            if (dd->sort_hl && pd == ed) c = -c;
            if (c <= 0) break;
            d->ents[j + 1] = d->ents[j];
        }
        d->ents[j + 1] = e;
    }
    dd->status = MUIV_Dirlist_Status_Valid;
    lst_fire(obj, d, MUIA_List_Entries, (IPTR)d->n);
    mui_notify_fire(obj, MUIA_Dirlist_Status, (IPTR)dd->status);
    lst_refresh(obj, d);
}

static IPTR dirlist_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem t[3];
        t[0].ti_Tag = MUIA_List_Format; t[0].ti_Data = (IPTR)(uintptr_t)"BAR,P=\33r";
        t[1].ti_Tag = TAG_MORE;         t[1].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        t[2].ti_Tag = TAG_DONE;         t[2].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        dl_data_t *dd = (dl_data_t *)INST_DATA(cl, o);
        dd->disp_hook.h_Entry = dl_display;
        dd->disp_hook.h_Data = dd;
        lst_data_t *d = lst_of(o);
        if (d) { d->disp = &dd->disp_hook; d->disp_str = 0; d->des_str = 0; d->des = NULL; d->cons = NULL; d->cons_str = 0; }
        struct TagItem *p = os->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Dirlist_Directory:     mw_set_str(&dd->dir, (const char *)(uintptr_t)v); break;
                case MUIA_Dirlist_AcceptPattern: mw_set_str(&dd->accept, (const char *)(uintptr_t)v); break;
                case MUIA_Dirlist_RejectPattern: mw_set_str(&dd->reject, (const char *)(uintptr_t)v); break;
                case MUIA_Dirlist_FilesOnly:     dd->files_only = v ? 1 : 0; break;
                case MUIA_Dirlist_DrawersOnly:   dd->drawers_only = v ? 1 : 0; break;
                case MUIA_Dirlist_SortDirs:      dd->sort_dirs = (UBYTE)v; break;
                case MUIA_Dirlist_SortType:      dd->sorttype = (LONG)v; break;
                case MUIA_Dirlist_SortHighLow:   dd->sort_hl = v ? 1 : 0; break;
                case MUIA_Dirlist_RejectIcons:   dd->reject_icons = v ? 1 : 0; break;
                case MUIA_Dirlist_MultiSelDirs:  dd->multi_dirs = v ? 1 : 0; break;
                default: break;
            }
        }
        if (dd->dir) dl_reread(o, dd);
        return (IPTR)o;
    }
    dl_data_t *dd = (dl_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        lst_data_t *d = lst_of(obj);
        if (d) { for (LONG i = 0; i < d->n; i++) wb_free(d->ents[i]); d->n = 0; }
        if (dd->dir) wb_free(dd->dir);
        if (dd->accept) wb_free(dd->accept);
        if (dd->reject) wb_free(dd->reject);
        if (dd->path) wb_free(dd->path);
        dd->dir = dd->accept = dd->reject = dd->path = NULL;
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        BOOL re = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Dirlist_Directory:     mw_set_str(&dd->dir, (const char *)(uintptr_t)v); re = TRUE; break;
                case MUIA_Dirlist_AcceptPattern: mw_set_str(&dd->accept, (const char *)(uintptr_t)v); re = TRUE; break;
                case MUIA_Dirlist_RejectPattern: mw_set_str(&dd->reject, (const char *)(uintptr_t)v); re = TRUE; break;
                case MUIA_Dirlist_FilesOnly:     dd->files_only = v ? 1 : 0; re = TRUE; break;
                case MUIA_Dirlist_DrawersOnly:   dd->drawers_only = v ? 1 : 0; re = TRUE; break;
                case MUIA_Dirlist_SortDirs:      dd->sort_dirs = (UBYTE)v; re = TRUE; break;
                case MUIA_Dirlist_SortType:      dd->sorttype = (LONG)v; re = TRUE; break;
                case MUIA_Dirlist_SortHighLow:   dd->sort_hl = v ? 1 : 0; re = TRUE; break;
                case MUIA_Dirlist_RejectIcons:   dd->reject_icons = v ? 1 : 0; re = TRUE; break;
                default: break;
            }
        }
        IPTR r = boopsi_do_super(cl, obj, msg);
        if (re) {
            lst_data_t *d = lst_of(obj);
            if (d) { for (LONG i = 0; i < d->n; i++) wb_free(d->ents[i]); d->n = 0; d->active = MUIV_List_Active_Off; }
            dl_reread(obj, dd);
        }
        return r;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        lst_data_t *d = lst_of(obj);
        switch (og->opg_AttrID) {
            case MUIA_Dirlist_Directory:  *og->opg_Storage = (IPTR)(uintptr_t)dd->dir; return 1;
            case MUIA_Dirlist_NumFiles:   *og->opg_Storage = (IPTR)dd->nfiles; return 1;
            case MUIA_Dirlist_NumDrawers: *og->opg_Storage = (IPTR)dd->ndrawers; return 1;
            case MUIA_Dirlist_Status:     *og->opg_Storage = (IPTR)dd->status; return 1;
            case MUIA_Dirlist_NumBytes: {
                LONG tot = 0;
                if (d) for (LONG i = 0; i < d->n; i++) tot += ((mw_fib_t *)d->ents[i])->fib_Size;
                *og->opg_Storage = (IPTR)tot; return 1;
            }
            case MUIA_Dirlist_Path: {
                if (!d || d->active < 0 || d->active >= d->n || !dd->dir) { *og->opg_Storage = 0; return 1; }
                mw_fib_t *fib = (mw_fib_t *)d->ents[d->active];
                size_t dl = wb_strlen(dd->dir), fl = wb_strlen(fib->fib_FileName);
                if (dd->path) wb_free(dd->path);
                dd->path = (char *)wb_malloc(dl + fl + 2);
                if (dd->path) {
                    wb_memcpy(dd->path, dd->dir, dl);
                    size_t o = dl;
                    if (dl && dd->dir[dl - 1] != ':' && dd->dir[dl - 1] != '/') dd->path[o++] = '/';
                    wb_memcpy(dd->path + o, fib->fib_FileName, fl + 1);
                }
                *og->opg_Storage = (IPTR)(uintptr_t)dd->path;
                return 1;
            }
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Dirlist_ReRead) {
        lst_data_t *d = lst_of(obj);
        if (d) { for (LONG i = 0; i < d->n; i++) wb_free(d->ents[i]); d->n = 0; d->active = MUIV_List_Active_Off; }
        dl_reread(obj, dd);
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Volumelist / Scrmodelist / Applist / Cclist / Pubscreenlist ======================= */
static void vol_fill(APTR obj) {
    lst_data_t *d = lst_of(obj);
    if (!d) return;
    lst_clear(obj, d, FALSE);
    char line[96];
#ifdef PFS3_FREESTANDING
    int n = vfs_mount_count();
    for (int i = 0; i < n; i++) {
        k68_mount_t *m = vfs_get_mount(i);
        if (!m || !m->dev_name[0]) continue;
        wb_snprintf(line, sizeof(line), "\33b%s:\t%s", m->dev_name, m->is_sys ? "System" : (m->disk_name[0] ? m->disk_name : "Volume"));
        lst_add_string(obj, line);
    }
#else
    static const char *const vols[] = { "SYS:\tSystem", "RAM:\tRAM Disk", "DH0:\tWork", NULL };
    for (int i = 0; vols[i]; i++) { wb_snprintf(line, sizeof(line), "\33b%s", vols[i]); lst_add_string(obj, line); }
#endif
}

static void scrmode_fill(APTR obj) {
    lst_data_t *d = lst_of(obj);
    if (!d) return;
    lst_clear(obj, d, FALSE);
#ifdef PFS3_FREESTANDING
    int n = gfx_mode_count();
    for (int i = 0; i < n && i < 256; i++) {
        ULONG id = 0, pf = 0, ef = 0; char name[64]; char mon[48]; UWORD w = 0, h = 0; UBYTE dep = 0, pix = 0;
        name[0] = mon[0] = '\0';
        if (!gfx_mode_get_by_index(i, &id, name, &w, &h, &dep, &pix, &pf, &ef, mon)) continue;
        char line[128];
        wb_snprintf(line, sizeof(line), "%s\t%ux%u", name, (unsigned)w, (unsigned)h);
        lst_add_string(obj, line);
    }
#else
    static const char *const modes[] = { "PAL:High Res Laced\t640x512", "NTSC:High Res\t640x200", "RTG:1024x768 32bit\t1024x768", NULL };
    for (int i = 0; modes[i]; i++) lst_add_string(obj, modes[i]);
#endif
}

static void applist_fill(APTR obj) {
    lst_data_t *d = lst_of(obj);
    if (!d) return;
    lst_clear(obj, d, FALSE);
    int n = mui_active_app_count();
    for (int i = 0; i < n; i++) { const char *s = mui_active_app_name(i); if (s) lst_add_string(obj, s); }
}

enum { SL_VOLUME = 1, SL_SCRMODE, SL_APPLIST, SL_CCLIST, SL_PUBSCREEN };

static IPTR special_list_new(struct IClass *cl, APTR obj, Msg msg, int kind) {
    struct opSet *os = (struct opSet *)msg;
    struct TagItem t[5];
    t[0].ti_Tag = MUIA_List_ConstructHook; t[0].ti_Data = (IPTR)(intptr_t)-1;
    t[1].ti_Tag = MUIA_List_DestructHook;  t[1].ti_Data = (IPTR)(intptr_t)-1;
    t[2].ti_Tag = MUIA_List_Format;        t[2].ti_Data = (IPTR)(uintptr_t)(kind == SL_VOLUME || kind == SL_SCRMODE ? "BAR," : "");
    t[3].ti_Tag = TAG_MORE;                t[3].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
    t[4].ti_Tag = TAG_DONE;                t[4].ti_Data = 0;
    struct opSet ns = *os;
    ns.ops_AttrList = t;
    APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
    if (!o) return 0;
    switch (kind) {
        case SL_VOLUME:    vol_fill(o); break;
        case SL_SCRMODE:   scrmode_fill(o); break;
        case SL_APPLIST:   applist_fill(o); break;
        case SL_CCLIST:    lst_add_string(o, "Exchange"); lst_add_string(o, "MUI"); break;
        case SL_PUBSCREEN: lst_add_string(o, "Workbench"); break;
        default: break;
    }
    return (IPTR)o;
}

static IPTR volumelist_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return special_list_new(cl, obj, msg, SL_VOLUME);
    return boopsi_do_super(cl, obj, msg);
}
static IPTR scrmodelist_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return special_list_new(cl, obj, msg, SL_SCRMODE);
    return boopsi_do_super(cl, obj, msg);
}
static IPTR applist_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return special_list_new(cl, obj, msg, SL_APPLIST);
    return boopsi_do_super(cl, obj, msg);
}
static IPTR cclist_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return special_list_new(cl, obj, msg, SL_CCLIST);
    return boopsi_do_super(cl, obj, msg);
}
static IPTR pubscreenlist_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return special_list_new(cl, obj, msg, SL_PUBSCREEN);
    return boopsi_do_super(cl, obj, msg);
}
static IPTR imagebrowser_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Popstring.mui ======================= */
typedef struct {
    APTR str, button;
    struct Hook *open_hook, *close_hook;
    UBYTE toggle, is_open;
} ps_data_t;

static IPTR popstring_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem *tags = os->ops_AttrList;
        APTR str = (APTR)(uintptr_t)GetTagData(MUIA_Popstring_String, 0, tags);
        APTR btn = (APTR)(uintptr_t)GetTagData(MUIA_Popstring_Button, 0, tags);
        if (!btn) {
            IPTR mp[2];
            mp[0] = (IPTR)MUII_PopUp; mp[1] = 0;
            btn = MUI_MakeObjectA(MUIO_PopButton, mp);
        }
        struct TagItem t[7];
        int k = 0;
        t[k].ti_Tag = MUIA_Group_Horiz;   t[k].ti_Data = 1; k++;
        t[k].ti_Tag = MUIA_Group_Spacing; t[k].ti_Data = 1; k++;
        if (str) { t[k].ti_Tag = MUIA_Group_Child; t[k].ti_Data = (IPTR)(uintptr_t)str; k++; }
        if (btn) { t[k].ti_Tag = MUIA_Group_Child; t[k].ti_Data = (IPTR)(uintptr_t)btn; k++; }
        t[k].ti_Tag = TAG_MORE;           t[k].ti_Data = (IPTR)(uintptr_t)tags; k++;
        t[k].ti_Tag = TAG_DONE;           t[k].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        ps_data_t *d = (ps_data_t *)INST_DATA(cl, o);
        d->str = str; d->button = btn;
        d->open_hook = (struct Hook *)(uintptr_t)GetTagData(MUIA_Popstring_OpenHook, 0, tags);
        d->close_hook = (struct Hook *)(uintptr_t)GetTagData(MUIA_Popstring_CloseHook, 0, tags);
        d->toggle = GetTagData(MUIA_Popstring_Toggle, 0, tags) ? 1 : 0;
        if (btn) {
            struct MUIP_Notify n;
            wb_memset(&n, 0, sizeof(n));
            n.MethodID = MUIM_Notify; n.TrigAttr = MUIA_Pressed; n.TrigVal = 0;
            n.DestObj = o; n.FollowParams = 1; n.p0 = MUIM_Popstring_Open;
            boopsi_do_method(btn, (Msg)&n);
        }
        if (str && d->toggle == 0) {
            lst_data_t *unused = NULL; (void)unused;
        }
        return (IPTR)o;
    }
    ps_data_t *d = (ps_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Popstring_OpenHook) d->open_hook = (struct Hook *)(uintptr_t)ti->ti_Data;
            else if (ti->ti_Tag == MUIA_Popstring_CloseHook) d->close_hook = (struct Hook *)(uintptr_t)ti->ti_Data;
            else if (ti->ti_Tag == MUIA_Popstring_Toggle) d->toggle = ti->ti_Data ? 1 : 0;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Popstring_String) { *og->opg_Storage = (IPTR)(uintptr_t)d->str; return 1; }
        if (og->opg_AttrID == MUIA_Popstring_Button) { *og->opg_Storage = (IPTR)(uintptr_t)d->button; return 1; }
        if (og->opg_AttrID == MUIA_Popstring_Toggle) { *og->opg_Storage = (IPTR)d->toggle; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Popstring_Open) {
        if (d->is_open) {
            if (d->toggle) {
                ULONG cm[2]; cm[0] = MUIM_Popstring_Close; cm[1] = 0;
                return boopsi_do_method(obj, (Msg)cm);
            }
            return 0;
        }
        BOOL ok = TRUE;
        if (d->open_hook) ok = CallHookPkt(d->open_hook, obj, d->str) ? TRUE : FALSE;
        if (ok) {
            d->is_open = 1;
            if (d->button) mui_set(d->button, MUIA_Disabled, (IPTR)(d->toggle ? 0 : 1));
        }
        return ok ? 1 : 0;
    }
    if (mid == MUIM_Popstring_Close) {
        if (!d->is_open) return 0;
        LONG result = (LONG)msg[1];
        if (d->close_hook && result) (void)CallHookPkt(d->close_hook, obj, d->str);
        d->is_open = 0;
        if (d->button) mui_set(d->button, MUIA_Disabled, 0);
        return 1;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        /* Ctrl+Return / Help key in the string opens the popup (MUIKEY_POPUP). */
        if (im && ((struct MUIP_HandleInput *)msg)->muikey == MUIKEY_POPUP && !d->is_open) {
            ULONG om[1]; om[0] = MUIM_Popstring_Open;
            boopsi_do_method(obj, (Msg)om);
            return 1;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

static ps_data_t *ps_of(APTR o) { return (o && g_cl_popstring) ? (ps_data_t *)INST_DATA(g_cl_popstring, o) : NULL; }

/* ======================= Popobject.mui ======================= */
typedef struct {
    APTR content, win;
    struct Hook *strobj, *objstr, *winhook;
    UBYTE follow, light, volatile_;
} po_data_t;

static IPTR popobject_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        po_data_t *d = (po_data_t *)INST_DATA(cl, o);
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList;
        d->content = (APTR)(uintptr_t)GetTagData(MUIA_Popobject_Object, 0, tags);
        d->strobj = (struct Hook *)(uintptr_t)GetTagData(MUIA_Popobject_StrObjHook, 0, tags);
        d->objstr = (struct Hook *)(uintptr_t)GetTagData(MUIA_Popobject_ObjStrHook, 0, tags);
        d->winhook = (struct Hook *)(uintptr_t)GetTagData(MUIA_Popobject_WindowHook, 0, tags);
        d->follow = GetTagData(MUIA_Popobject_Follow, 1, tags) ? 1 : 0;
        d->light = GetTagData(MUIA_Popobject_Light, 1, tags) ? 1 : 0;
        d->volatile_ = GetTagData(MUIA_Popobject_Volatile, 1, tags) ? 1 : 0;
        return (IPTR)o;
    }
    po_data_t *d = (po_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        if (d->win) { mui_popup_window_close(obj, d->win, FALSE); d->win = NULL; }
        if (d->content) { DisposeObject(d->content); d->content = NULL; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            switch (ti->ti_Tag) {
                case MUIA_Popobject_StrObjHook: d->strobj = (struct Hook *)(uintptr_t)ti->ti_Data; break;
                case MUIA_Popobject_ObjStrHook: d->objstr = (struct Hook *)(uintptr_t)ti->ti_Data; break;
                case MUIA_Popobject_WindowHook: d->winhook = (struct Hook *)(uintptr_t)ti->ti_Data; break;
                case MUIA_Popobject_Follow:     d->follow = ti->ti_Data ? 1 : 0; break;
                case MUIA_Popobject_Light:      d->light = ti->ti_Data ? 1 : 0; break;
                case MUIA_Popobject_Volatile:   d->volatile_ = ti->ti_Data ? 1 : 0; break;
                default: break;
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Popobject_Object) { *og->opg_Storage = (IPTR)(uintptr_t)d->content; return 1; }
        if (og->opg_AttrID == MUIA_Popobject_StrObjHook) { *og->opg_Storage = (IPTR)(uintptr_t)d->strobj; return 1; }
        if (og->opg_AttrID == MUIA_Popobject_ObjStrHook) { *og->opg_Storage = (IPTR)(uintptr_t)d->objstr; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Popstring_Open) {
        ps_data_t *ps = ps_of(obj);
        if (ps && ps->is_open) {
            if (ps->toggle) { ULONG cm[2]; cm[0] = MUIM_Popstring_Close; cm[1] = 0; return boopsi_do_method(obj, (Msg)cm); }
            return 0;
        }
        if (!d->content) return 0;
        BOOL ok = TRUE;
        if (d->strobj) ok = CallHookPkt(d->strobj, d->content, ps ? ps->str : NULL) ? TRUE : FALSE;
        if (!ok) return 0;
        d->win = mui_popup_window_open(obj, d->content, "Select");
        if (!d->win) return 0;
        if (d->winhook) (void)CallHookPkt(d->winhook, d->content, d->win);
        if (ps) { ps->is_open = 1; if (ps->button && !ps->toggle) mui_set(ps->button, MUIA_Disabled, 1); }
        return 1;
    }
    if (mid == MUIM_Popstring_Close) {
        ps_data_t *ps = ps_of(obj);
        if (!d->win) return 0;
        LONG result = (LONG)msg[1];
        if (result && d->objstr) (void)CallHookPkt(d->objstr, d->content, ps ? ps->str : NULL);
        mui_popup_window_close(obj, d->win, FALSE);
        d->win = NULL;
        if (ps) { ps->is_open = 0; if (ps->button) mui_set(ps->button, MUIA_Disabled, 0); }
        return 1;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Poplist.mui ======================= */
typedef struct { const char *const *array; struct Hook objstr; } pl_data_t;

static ULONG poplist_objstr(struct Hook *h, APTR listobj, APTR strobj) {
    (void)h;
    APTR lst = listobj;
    IPTR inner = 0;
    if (mui_get(listobj, MUIA_Listview_List, &inner) && inner) lst = (APTR)(uintptr_t)inner;
    struct MUIP_List_GetEntry m;
    APTR e = NULL;
    m.MethodID = MUIM_List_GetEntry; m.pos = MUIV_List_GetEntry_Active; m.entry = &e;
    boopsi_do_method(lst, (Msg)&m);
    if (e && strobj) mui_set(strobj, MUIA_String_Contents, (IPTR)(uintptr_t)e);
    return 0;
}

static IPTR poplist_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        const char *const *arr = (const char *const *)(uintptr_t)GetTagData(MUIA_Poplist_Array, 0, os->ops_AttrList);
        APTR list = mui_new_obj(MUIC_List, MUIA_List_ConstructHook, (IPTR)(intptr_t)-1,
                                MUIA_List_DestructHook, (IPTR)(intptr_t)-1,
                                MUIA_List_SourceArray, (IPTR)(uintptr_t)arr, TAG_DONE);
        APTR lv = list ? mui_new_obj(MUIC_Listview, MUIA_Listview_List, (IPTR)(uintptr_t)list, TAG_DONE) : NULL;
        if (!lv) { if (list) DisposeObject(list); return 0; }
        struct TagItem t[3];
        t[0].ti_Tag = MUIA_Popobject_Object; t[0].ti_Data = (IPTR)(uintptr_t)lv;
        t[1].ti_Tag = TAG_MORE;              t[1].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        t[2].ti_Tag = TAG_DONE;              t[2].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) { DisposeObject(lv); return 0; }
        pl_data_t *d = (pl_data_t *)INST_DATA(cl, o);
        d->array = arr;
        d->objstr.h_Entry = poplist_objstr;
        po_data_t *po = (po_data_t *)INST_DATA(g_cl_popobject, o);
        if (!po->objstr) po->objstr = &d->objstr;
        struct MUIP_Notify n;
        wb_memset(&n, 0, sizeof(n));
        n.MethodID = MUIM_Notify; n.TrigAttr = MUIA_Listview_DoubleClick; n.TrigVal = 1;
        n.DestObj = o; n.FollowParams = 2; n.p0 = MUIM_Popstring_Close; n.p1 = 1;
        boopsi_do_method(lv, (Msg)&n);
        return (IPTR)o;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        pl_data_t *d = (pl_data_t *)INST_DATA(cl, obj);
        if (og->opg_AttrID == MUIA_Poplist_Array) { *og->opg_Storage = (IPTR)(uintptr_t)d->array; return 1; }
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Popscreen.mui ======================= */
static IPTR popscreen_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        APTR list = mui_new_obj(MUIC_Pubscreenlist, TAG_DONE);
        APTR lv = list ? mui_new_obj(MUIC_Listview, MUIA_Listview_List, (IPTR)(uintptr_t)list, TAG_DONE) : NULL;
        if (!lv) { if (list) DisposeObject(list); return 0; }
        struct TagItem t[3];
        t[0].ti_Tag = MUIA_Popobject_Object; t[0].ti_Data = (IPTR)(uintptr_t)lv;
        t[1].ti_Tag = TAG_MORE;              t[1].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        t[2].ti_Tag = TAG_DONE;              t[2].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) { DisposeObject(lv); return 0; }
        pl_data_t *d = (pl_data_t *)INST_DATA(cl, o);
        d->objstr.h_Entry = poplist_objstr;
        po_data_t *po = (po_data_t *)INST_DATA(g_cl_popobject, o);
        if (!po->objstr) po->objstr = &d->objstr;
        struct MUIP_Notify n;
        wb_memset(&n, 0, sizeof(n));
        n.MethodID = MUIM_Notify; n.TrigAttr = MUIA_Listview_DoubleClick; n.TrigVal = 1;
        n.DestObj = o; n.FollowParams = 2; n.p0 = MUIM_Popstring_Close; n.p1 = 1;
        boopsi_do_method(lv, (Msg)&n);
        return (IPTR)o;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Popasl.mui ======================= */
typedef struct { ULONG type; struct Hook *start, *stop; UBYTE active; struct TagItem *asl_tags; } pa_data_t;

static IPTR popasl_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem *tags = os->ops_AttrList;
        ULONG type = (ULONG)GetTagData(MUIA_Popasl_Type, ASL_FileRequest, tags);
        APTR btn = (APTR)(uintptr_t)GetTagData(MUIA_Popstring_Button, 0, tags);
        struct TagItem t[3];
        IPTR mp[2];
        if (!btn) {
            mp[0] = (IPTR)(type == ASL_FileRequest ? MUII_PopFile : MUII_PopUp); mp[1] = 0;
            btn = MUI_MakeObjectA(MUIO_PopButton, mp);
        }
        t[0].ti_Tag = MUIA_Popstring_Button; t[0].ti_Data = (IPTR)(uintptr_t)btn;
        t[1].ti_Tag = TAG_MORE;              t[1].ti_Data = (IPTR)(uintptr_t)tags;
        t[2].ti_Tag = TAG_DONE;              t[2].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        pa_data_t *d = (pa_data_t *)INST_DATA(cl, o);
        d->type = type;
        d->start = (struct Hook *)(uintptr_t)GetTagData(MUIA_Popasl_StartHook, 0, tags);
        d->stop = (struct Hook *)(uintptr_t)GetTagData(MUIA_Popasl_StopHook, 0, tags);
        d->asl_tags = tags;
        return (IPTR)o;
    }
    pa_data_t *d = (pa_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Popasl_Active) { *og->opg_Storage = (IPTR)d->active; return 1; }
        if (og->opg_AttrID == MUIA_Popasl_Type) { *og->opg_Storage = (IPTR)d->type; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Popasl_StartHook) d->start = (struct Hook *)(uintptr_t)ti->ti_Data;
            else if (ti->ti_Tag == MUIA_Popasl_StopHook) d->stop = (struct Hook *)(uintptr_t)ti->ti_Data;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Popstring_Open) {
        ps_data_t *ps = ps_of(obj);
        if (d->active) return 0;
        char cur[256];
        cur[0] = '\0';
        if (ps && ps->str) mui_string_get_contents(ps->str, cur, sizeof(cur));
        struct TagItem at[6];
        char drawer[192], file[108];
        drawer[0] = file[0] = '\0';
        if (d->type == ASL_FileRequest) {
            const char *sl = NULL;
            for (const char *q = cur; *q; q++) if (*q == '/' || *q == ':') sl = q;
            if (sl) {
                size_t dl = (size_t)(sl - cur) + (*sl == ':' ? 1 : 0);
                if (dl >= sizeof(drawer)) dl = sizeof(drawer) - 1;
                wb_memcpy(drawer, cur, dl); drawer[dl] = '\0';
                wb_strncpy(file, sl + 1, sizeof(file) - 1);
            } else wb_strncpy(file, cur, sizeof(file) - 1);
        }
        at[0].ti_Tag = ASLFR_InitialDrawer; at[0].ti_Data = (IPTR)(uintptr_t)drawer;
        at[1].ti_Tag = ASLFR_InitialFile;   at[1].ti_Data = (IPTR)(uintptr_t)file;
        at[2].ti_Tag = d->start ? TAG_IGNORE : TAG_IGNORE; at[2].ti_Data = 0;
        at[3].ti_Tag = TAG_MORE;            at[3].ti_Data = (IPTR)(uintptr_t)d->asl_tags;
        at[4].ti_Tag = TAG_DONE;            at[4].ti_Data = 0;
        if (d->type != ASL_FileRequest) { at[0].ti_Tag = TAG_IGNORE; at[1].ti_Tag = TAG_IGNORE; }
        if (d->start && !CallHookPkt(d->start, obj, (APTR)at)) return 0;
        APTR req = MUI_AllocAslRequest(d->type, at);
        if (!req) return 0;
        d->active = 1;
        mui_notify_fire(obj, MUIA_Popasl_Active, 1);
        BOOL ok = MUI_AslRequest(req, NULL);
        if (ok) {
            if (d->stop) (void)CallHookPkt(d->stop, obj, req);
            else if (ps && ps->str) {
                char out[320];
                out[0] = '\0';
                if (d->type == ASL_FileRequest) {
                    struct FileRequester *fr = (struct FileRequester *)req;
                    size_t dl = wb_strlen(fr->fr_Drawer);
                    wb_strncpy(out, fr->fr_Drawer, sizeof(out) - 1);
                    if (dl && fr->fr_Drawer[dl - 1] != ':' && fr->fr_Drawer[dl - 1] != '/' && fr->fr_File[0]) wb_strcat(out, "/");
                    {
                        size_t ol = wb_strlen(out);
                        wb_strncpy(out + ol, fr->fr_File, sizeof(out) - ol - 1);
                        out[sizeof(out) - 1] = '\0';
                    }
                } else if (d->type == ASL_FontRequest) {
                    struct FontRequester *fo = (struct FontRequester *)req;
                    wb_snprintf(out, sizeof(out), "%s/%u", fo->fo_Name, (unsigned)fo->fo_Attr.ta_YSize);
                } else {
                    struct ScreenModeRequester *sm = (struct ScreenModeRequester *)req;
                    wb_snprintf(out, sizeof(out), "0x%08lx", (unsigned long)sm->sm_DisplayID);
                }
                mui_set(ps->str, MUIA_String_Contents, (IPTR)(uintptr_t)out);
            }
        }
        MUI_FreeAslRequest(req);
        d->active = 0;
        mui_notify_fire(obj, MUIA_Popasl_Active, 0);
        return ok ? 1 : 0;
    }
    if (mid == MUIM_Popstring_Close) return 0;
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Registration ======================= */
void mui_register_list_classes(void) {
    if (g_cl_list) return;
    g_cl_list = mw_make(MUIC_List, MUIC_Area, sizeof(lst_data_t), list_dispatch);
    g_cl_listview = mw_make(MUIC_Listview, MUIC_Group, sizeof(lv_data_t), listview_dispatch);
    mw_make(MUIC_Floattext, MUIC_List, sizeof(ft_data_t), floattext_dispatch);
    g_cl_dirlist = mw_make(MUIC_Dirlist, MUIC_List, sizeof(dl_data_t), dirlist_dispatch);
    mw_make(MUIC_Imagebrowser, MUIC_Dirlist, 0, imagebrowser_dispatch);
    mw_make(MUIC_Volumelist, MUIC_List, 0, volumelist_dispatch);
    mw_make(MUIC_Scrmodelist, MUIC_List, 0, scrmodelist_dispatch);
    mw_make(MUIC_Applist, MUIC_List, 0, applist_dispatch);
    mw_make(MUIC_Cclist, MUIC_List, 0, cclist_dispatch);
    mw_make(MUIC_Pubscreenlist, MUIC_List, 0, pubscreenlist_dispatch);
    g_cl_popstring = mw_make(MUIC_Popstring, MUIC_Group, sizeof(ps_data_t), popstring_dispatch);
    g_cl_popobject = mw_make(MUIC_Popobject, MUIC_Popstring, sizeof(po_data_t), popobject_dispatch);
    mw_make(MUIC_Poplist, MUIC_Popobject, sizeof(pl_data_t), poplist_dispatch);
    mw_make(MUIC_Popscreen, MUIC_Popobject, sizeof(pl_data_t), popscreen_dispatch);
    mw_make(MUIC_Popasl, MUIC_Popstring, sizeof(pa_data_t), popasl_dispatch);
    (void)g_cl_listview; (void)g_cl_dirlist;
}
