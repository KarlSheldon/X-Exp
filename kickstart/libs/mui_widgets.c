/* Clean-room MUI 3.8 / MUI 5 standard widget classes (part 1):
 * Rectangle, Balance, Text, Fontdisplay, Image, Bitmap, Bodychunk, Pixmap, Dtpic,
 * String (+Argstring, Keyadjust), Gauge, Scale, Prop, Scrollbar, Numeric, Slider,
 * Knob, Levelmeter, Numericbutton, Cycle, Radio, Register, Virtgroup, Scrollgroup,
 * Colorfield, Coloradjust, Penadjust, Palette, Pendisplay, Poppen, Gadget, Boopsi
 * and the remaining Group/Area based aliases.
 * Strictly portable C11 (GCC m68k freestanding + host Clang/GCC + Windows MSVC). */

#include "mui_widget_priv.h"
#include "datatypes/datatypes.h"

#ifndef MUIV_List_Active_Top
#define MUIV_List_Active_Top      (-2)
#define MUIV_List_Active_Bottom   (-3)
#define MUIV_List_Active_Up       (-4)
#define MUIV_List_Active_Down     (-5)
#define MUIV_List_Active_PageUp   (-6)
#define MUIV_List_Active_PageDown (-7)
#endif

/* Private link tags: internal composite objects talk to their owner via OM_SET. */
#define MW_TAG_BASE      0x8049F000UL
#define MW_TAG_CA_R      (MW_TAG_BASE + 1)
#define MW_TAG_CA_G      (MW_TAG_BASE + 2)
#define MW_TAG_CA_B      (MW_TAG_BASE + 3)
#define MW_TAG_PAL_SEL   (MW_TAG_BASE + 4)
#define MW_TAG_PAL_RGB   (MW_TAG_BASE + 5)
#define MW_TAG_PEN_DONE  (MW_TAG_BASE + 6)

static struct IClass *g_cl_rect, *g_cl_text, *g_cl_image, *g_cl_bitmap, *g_cl_string;
static struct IClass *g_cl_prop, *g_cl_numeric, *g_cl_virt, *g_cl_coloradj, *g_cl_pendisp;
static struct IClass *g_cl_gadget, *g_cl_register;

static ULONG mw_shift_qual(const struct IntuiMessage *im) {
    return (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? 1U : 0U;
}

static LONG mw_str_px(struct RastPort *rp, const char *s, LONG n) {
    if (n <= 0 || !s) return 0;
    if (rp) return (LONG)TextLength(rp, s, (ULONG)n);
    return n * 8;
}

/* ======================= Rectangle.mui ======================= */
typedef struct { UBYTE hbar, vbar; char title[64]; } rect_data_t;

static IPTR rect_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        rect_data_t *d = (rect_data_t *)INST_DATA(cl, o);
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Rectangle_HBar) d->hbar = ti->ti_Data ? 1 : 0;
            else if (ti->ti_Tag == MUIA_Rectangle_VBar) d->vbar = ti->ti_Data ? 1 : 0;
            else if (ti->ti_Tag == MUIA_Rectangle_BarTitle && ti->ti_Data)
                wb_strncpy(d->title, (const char *)(uintptr_t)ti->ti_Data, sizeof(d->title) - 1);
        }
        return (IPTR)o;
    }
    rect_data_t *d = (rect_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Rectangle_BarTitle) { *og->opg_Storage = (IPTR)(uintptr_t)d->title; return 1; }
        if (og->opg_AttrID == MUIA_Rectangle_HBar) { *og->opg_Storage = d->hbar; return 1; }
        if (og->opg_AttrID == MUIA_Rectangle_VBar) { *og->opg_Storage = d->vbar; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        struct MUIP_AskMinMax *ma = (struct MUIP_AskMinMax *)msg;
        LONG th = d->title[0] ? mw_font_h(obj) : 2;
        if (d->hbar) mw_minmax(obj, ma, d->title[0] ? mw_text_w(obj, d->title) + 16 : 4, th, 4, th, MUI_MAXMAX, th);
        else if (d->vbar) mw_minmax(obj, ma, 2, 4, 2, 4, 2, MUI_MAXMAX);
        else mw_minmax(obj, ma, 0, 0, 0, 0, MUI_MAXMAX, MUI_MAXMAX);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        ULONG shadow = mui_pen_argb(MPEN_SHADOW), shine = mui_pen_argb(MPEN_SHINE);
        if (d->hbar) {
            LONG my = y + h / 2 - 1;
            gfx_draw_line_argb(rp, x, my, x + w - 1, my, shadow);
            gfx_draw_line_argb(rp, x, my + 1, x + w - 1, my + 1, shine);
            if (d->title[0]) {
                LONG tw = mw_text_w(obj, d->title);
                LONG tx = x + (w - tw) / 2;
                gfx_fill_rect_argb(rp, tx - 4, y, tw + 8, h, mui_pen_argb(MPEN_BACKGROUND));
                mui_text_draw(rp, tx, y, tw + 1, h, d->title, "\33c", 0, 0, mui_pen_argb(MPEN_TEXT));
            }
        } else if (d->vbar) {
            LONG mx = x + w / 2 - 1;
            gfx_draw_line_argb(rp, mx, y, mx, y + h - 1, shadow);
            gfx_draw_line_argb(rp, mx + 1, y, mx + 1, y + h - 1, shine);
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Balance.mui ======================= */
typedef struct { UBYTE dragging; LONG last; UBYTE quiet; } bal_data_t;

static BOOL bal_parent_horiz(APTR obj, APTR *parent) {
    APTR par = (APTR)(uintptr_t)mui_nd(obj)->priv3;
    *parent = par;
    if (!par) return TRUE;
    IPTR hz = 0;
    mui_get(par, MUIA_Group_Horiz, &hz);
    return hz ? TRUE : FALSE;
}

static IPTR bal_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (o) ((bal_data_t *)INST_DATA(cl, o))->quiet = (UBYTE)GetTagData(MUIA_Balance_Quiet, 0, ((struct opSet *)msg)->ops_AttrList);
        return (IPTR)o;
    }
    bal_data_t *d = (bal_data_t *)INST_DATA(cl, obj);
    if (mid == MUIM_AskMinMax) {
        APTR par;
        BOOL hz = bal_parent_horiz(obj, &par);
        if (hz) mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 6, 4, 6, 4, 6, MUI_MAXMAX);
        else mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 4, 6, 4, 6, MUI_MAXMAX, 6);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        APTR par;
        BOOL hz = bal_parent_horiz(obj, &par);
        ULONG c = d->dragging ? mui_pen_argb(MPEN_FILL) : mui_pen_argb(MPEN_SHADOW);
        for (int i = -2; i <= 2; i++) {
            if (hz) gfx_fill_rect_argb(rp, x + w / 2 - 1, y + h / 2 + i * 4, 2, 2, c);
            else gfx_fill_rect_argb(rp, x + w / 2 + i * 4, y + h / 2 - 1, 2, 2, c);
        }
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        if (!im) return 0;
        APTR par;
        BOOL hz = bal_parent_horiz(obj, &par);
        LONG pos = hz ? im->MouseX : im->MouseY;
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN && mw_inside(obj, im->MouseX, im->MouseY)) {
            d->dragging = 1; d->last = pos; mw_redraw(obj); return 1;
        }
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP && d->dragging) {
            d->dragging = 0; mw_redraw(obj); return 1;
        }
        if (im->Class == IDCMP_MOUSEMOVE && d->dragging && par) {
            LONG delta = pos - d->last;
            if (delta == 0) return 1;
            IPTR lp = 0;
            mui_get(par, MUIA_Group_ChildList, &lp);
            struct MinList *ml = (struct MinList *)(uintptr_t)lp;
            APTR prev = NULL, next = NULL, cs, ch;
            if (!ml) return 1;
            cs = ml->mlh_Head;
            BOOL found = FALSE;
            while ((ch = NextObject(&cs)) != NULL) {
                if (ch == obj) { found = TRUE; continue; }
                if (!found) prev = ch;
                else { next = ch; break; }
            }
            if (!prev || !next) return 1;
            struct MUI_AreaData *pa = mui_ad(prev), *na = mui_ad(next);
            LONG ps = hz ? pa->mad_Box.Width : pa->mad_Box.Height;
            LONG ns = hz ? na->mad_Box.Width : na->mad_Box.Height;
            if (ps + delta < 8 || ns - delta < 8) return 1;
            LONG tot = ps + ns;
            mui_area_priv_t *pp = mui_ap(prev), *np = mui_ap(next);
            if (pp && np && tot > 0) {
                LONG pw = ((ps + delta) * 200) / tot, nw = 200 - pw;
                if (hz) { pp->hweight = pw; np->hweight = nw; } else { pp->vweight = pw; np->vweight = nw; }
            }
            d->last = pos;
            struct MUI_AreaData *gad = mui_ad(par);
            MUI_Layout(par, gad->mad_Box.Left, gad->mad_Box.Top, gad->mad_Box.Width, gad->mad_Box.Height, 0);
            mw_redraw(par);
            return 1;
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Text.mui ======================= */
typedef struct {
    char *contents;
    char *preparse;
    char  hichar;
    UBYTE setmin, setmax, setvmax;
    LONG  shorten;
} text_data_t;

static void text_apply(APTR obj, text_data_t *d, struct TagItem *tags, BOOL is_new) {
    struct TagItem *p = tags, *ti;
    BOOL changed = FALSE;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case MUIA_Text_Contents: mw_set_str(&d->contents, (const char *)(uintptr_t)ti->ti_Data); changed = TRUE; break;
            case MUIA_Text_PreParse: mw_set_str(&d->preparse, (const char *)(uintptr_t)ti->ti_Data); changed = TRUE; break;
            case MUIA_Text_HiChar:   d->hichar = (char)ti->ti_Data; break;
            case MUIA_Text_SetMin:   d->setmin = ti->ti_Data ? 1 : 0; break;
            case MUIA_Text_SetMax:   d->setmax = ti->ti_Data ? 1 : 0; break;
            case MUIA_Text_SetVMax:  d->setvmax = ti->ti_Data ? 1 : 0; break;
            case MUIA_Text_Shorten:  d->shorten = (LONG)ti->ti_Data; break;
            default: break;
        }
    }
    if (!is_new && changed) {
        if (!mw_nonotify(tags)) mui_notify_fire(obj, MUIA_Text_Contents, (IPTR)(uintptr_t)d->contents);
        mw_redraw(obj);
    }
}

static IPTR text_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        text_data_t *d = (text_data_t *)INST_DATA(cl, o);
        d->setmin = 1; d->setvmax = 1;
        text_apply(o, d, ((struct opSet *)msg)->ops_AttrList, TRUE);
        return (IPTR)o;
    }
    text_data_t *d = (text_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        mw_set_str(&d->contents, NULL);
        mw_set_str(&d->preparse, NULL);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        text_apply(obj, d, ((struct opSet *)msg)->ops_AttrList, FALSE);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Text_Contents) { *og->opg_Storage = (IPTR)(uintptr_t)(d->contents ? d->contents : ""); return 1; }
        if (og->opg_AttrID == MUIA_Text_PreParse) { *og->opg_Storage = (IPTR)(uintptr_t)(d->preparse ? d->preparse : ""); return 1; }
        if (og->opg_AttrID == MUIA_Text_HiChar)   { *og->opg_Storage = (IPTR)(UBYTE)d->hichar; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        LONG tw = 0, th = 0;
        struct RastPort *rp = mw_rp(obj);
        if (rp) mui_text_measure(rp, d->contents ? d->contents : "", d->preparse, &tw, &th);
        else { tw = (LONG)wb_strlen(d->contents ? d->contents : "") * 8; th = 8; }
        if (th < mw_font_h(obj)) th = mw_font_h(obj);
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, d->setmin ? tw : 0, th, tw, th,
                  d->setmax ? tw : MUI_MAXMAX, d->setvmax ? th : MUI_MAXMAX);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        if (!rp || (ap && !ap->show_me)) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        ULONG col = mui_pen_argb((ap && ap->selected && ap->input_mode != MUIV_InputMode_None) ? MPEN_SHINE : MPEN_TEXT);
        if (ap && ap->disabled) col = mui_pen_argb(MPEN_HALFSHADOW);
        mui_text_draw(rp, x, y, w, h, d->contents ? d->contents : "", d->preparse, d->hichar, d->shorten, col);
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Image.mui ======================= */
typedef struct { LONG spec; LONG state; UBYTE free_h, free_v; } image_data_t;

static LONG image_parse_spec(IPTR v) {
    if (v > 0xFFFFU) {
        const char *s = (const char *)(uintptr_t)v;
        if (s[0] && s[1] == ':') return (LONG)wb_atoi(s + 2);
        return (LONG)wb_atoi(s);
    }
    return (LONG)v;
}

static IPTR image_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW || mid == OM_SET || mid == OM_UPDATE) {
        APTR o = obj;
        if (mid == OM_NEW) { o = (APTR)boopsi_do_super(cl, obj, msg); if (!o) return 0; }
        image_data_t *d = (image_data_t *)INST_DATA(cl, o);
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        BOOL ch = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Image_Spec) { d->spec = image_parse_spec(ti->ti_Data); ch = TRUE; }
            else if (ti->ti_Tag == MUIA_Image_State) { d->state = (LONG)ti->ti_Data; ch = TRUE; }
            else if (ti->ti_Tag == MUIA_Image_FreeHoriz) d->free_h = ti->ti_Data ? 1 : 0;
            else if (ti->ti_Tag == MUIA_Image_FreeVert) d->free_v = ti->ti_Data ? 1 : 0;
        }
        if (mid == OM_NEW) return (IPTR)o;
        if (ch) mw_redraw(obj);
        return boopsi_do_super(cl, obj, msg);
    }
    image_data_t *d = (image_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Image_Spec) { *og->opg_Storage = (IPTR)d->spec; return 1; }
        if (og->opg_AttrID == MUIA_Image_State) { *og->opg_Storage = (IPTR)d->state; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        LONG fh = mw_font_h(obj);
        LONG s = fh + 4 > 14 ? fh + 4 : 14;
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, s, s - 2, s, s - 2,
                  d->free_h ? MUI_MAXMAX : s, d->free_v ? MUI_MAXMAX : s - 2);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        BOOL sel = (ap && (ap->selected || ap->pressed)) || d->state ? TRUE : FALSE;
        mui_draw_mui_image(rp, x, y, w, h, d->spec, sel);
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ============ Shared ARGB picture store (Bitmap/Bodychunk/Pixmap/Dtpic) ============ */
typedef struct {
    ULONG *argb;
    LONG   w, h;
    struct BitMap *bm;
    const ULONG *src_colors;
    LONG   req_w, req_h;
    /* Bodychunk */
    const UBYTE *body;
    LONG   body_comp, body_depth, body_mask;
    /* Pixmap */
    const UBYTE *pix_data;
    LONG   pix_fmt;
    const ULONG *pix_clut;
    char   dt_name[160];
} pic_data_t;

static ULONG pic_default_pen(int idx) {
    static const int map[4] = { MPEN_BACKGROUND, MPEN_SHADOW, MPEN_SHINE, MPEN_FILL };
    return mui_pen_argb(map[idx & 3]);
}

static ULONG pic_color(const pic_data_t *d, int idx) {
    if (d->src_colors) {
        const ULONG *c = d->src_colors + idx * 3;
        return 0xFF000000U | ((c[0] >> 24) << 16) | ((c[1] >> 24) << 8) | (c[2] >> 24);
    }
    return pic_default_pen(idx);
}

static void pic_free(pic_data_t *d) {
    if (d->argb) { wb_free(d->argb); d->argb = NULL; }
    d->w = d->h = 0;
}

static BOOL pic_alloc(pic_data_t *d, LONG w, LONG h) {
    pic_free(d);
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return FALSE;
    d->argb = (ULONG *)wb_zalloc((size_t)w * (size_t)h * sizeof(ULONG));
    if (!d->argb) return FALSE;
    d->w = w; d->h = h;
    return TRUE;
}

static void pic_from_bitmap(pic_data_t *d) {
    struct BitMap *bm = d->bm;
    if (!bm) return;
    LONG w = d->req_w > 0 ? d->req_w : (LONG)bm->BytesPerRow * 8;
    LONG h = d->req_h > 0 ? d->req_h : (LONG)bm->Rows;
    if (!pic_alloc(d, w, h)) return;
    for (LONG yy = 0; yy < h && yy < (LONG)bm->Rows; yy++) {
        for (LONG xx = 0; xx < w; xx++) {
            int idx = 0;
            for (int pl = 0; pl < bm->Depth && pl < 8; pl++) {
                const UBYTE *row = (const UBYTE *)bm->Planes[pl];
                if (row && (row[yy * bm->BytesPerRow + (xx >> 3)] & (0x80 >> (xx & 7)))) idx |= 1 << pl;
            }
            d->argb[yy * w + xx] = pic_color(d, idx);
        }
    }
}

static void pic_from_body(pic_data_t *d) {
    LONG w = d->req_w, h = d->req_h, depth = d->body_depth;
    if (!d->body || w <= 0 || h <= 0 || depth <= 0 || depth > 8) return;
    LONG bpr = ((w + 15) >> 4) << 1;
    LONG planes = depth + (d->body_mask == 1 ? 1 : 0);
    size_t rowbytes = (size_t)bpr * (size_t)planes;
    UBYTE *raw = (UBYTE *)wb_zalloc(rowbytes * (size_t)h);
    if (!raw) return;
    const UBYTE *s = d->body;
    size_t total = rowbytes * (size_t)h, o = 0;
    if (d->body_comp == 1) {
        size_t guard = total * 4 + 1024;
        while (o < total && guard--) {
            signed char n = (signed char)*s++;
            if (n >= 0) { for (int i = 0; i <= n && o < total; i++) raw[o++] = *s++; }
            else if (n != -128) { UBYTE b = *s++; for (int i = 0; i < 1 - n && o < total; i++) raw[o++] = b; }
        }
    } else {
        wb_memcpy(raw, s, total);
    }
    if (pic_alloc(d, w, h)) {
        for (LONG yy = 0; yy < h; yy++) {
            for (LONG xx = 0; xx < w; xx++) {
                int idx = 0;
                for (int pl = 0; pl < depth; pl++) {
                    const UBYTE *row = raw + (size_t)yy * rowbytes + (size_t)pl * (size_t)bpr;
                    if (row[xx >> 3] & (0x80 >> (xx & 7))) idx |= 1 << pl;
                }
                d->argb[yy * w + xx] = pic_color(d, idx);
            }
        }
    }
    wb_free(raw);
}

static void pic_from_pixmap(pic_data_t *d) {
    LONG w = d->req_w, h = d->req_h;
    if (!d->pix_data || !pic_alloc(d, w, h)) return;
    const UBYTE *s = d->pix_data;
    for (LONG i = 0; i < w * h; i++) {
        if (d->pix_fmt == MUIV_Pixmap_Format_ARGB32) {
            d->argb[i] = ((ULONG)s[0] << 24) | ((ULONG)s[1] << 16) | ((ULONG)s[2] << 8) | s[3];
            s += 4;
        } else if (d->pix_fmt == MUIV_Pixmap_Format_RGB24) {
            d->argb[i] = 0xFF000000U | ((ULONG)s[0] << 16) | ((ULONG)s[1] << 8) | s[2];
            s += 3;
        } else {
            UBYTE ix = *s++;
            d->argb[i] = d->pix_clut ? (0xFF000000U | d->pix_clut[ix]) : (0xFF000000U | ((ULONG)ix * 0x010101U));
        }
    }
}

static void pic_from_file(pic_data_t *d) {
    if (!d->dt_name[0]) return;
    dt_object_t *dto = NewDTObjectA(d->dt_name, NULL);
    if (!dto) return;
    if (dto->pic_argb && dto->pic_w > 0 && dto->pic_h > 0) {
        LONG w = (LONG)dto->pic_w, h = (LONG)dto->pic_h;
        if (w > 1024 || h > 768) {
            ULONG ow = 0, oh = 0;
            ULONG *tmp = NULL;
            dt_scale_argb_fit(dto->pic_argb, dto->pic_w, dto->pic_h, 1024, 768, &tmp, &ow, &oh);
            if (tmp) {
                if (pic_alloc(d, (LONG)ow, (LONG)oh)) wb_memcpy(d->argb, tmp, (size_t)ow * oh * sizeof(ULONG));
                wb_free(tmp);
            }
        } else if (pic_alloc(d, w, h)) {
            wb_memcpy(d->argb, dto->pic_argb, (size_t)w * (size_t)h * sizeof(ULONG));
        }
    }
    DisposeDTObject(dto);
}

static void pic_draw(APTR obj, pic_data_t *d) {
    struct RastPort *rp = mw_rp(obj);
    if (!rp || !d->argb) return;
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    LONG dw = d->w < w ? d->w : w, dh = d->h < h ? d->h : h;
    gfx_blit_argb_alpha(rp, x + (w - dw) / 2, y + (h - dh) / 2, dw, dh, d->argb, d->w);
}

enum { PIC_BITMAP = 0, PIC_BODY = 1, PIC_PIXMAP = 2, PIC_DTPIC = 3 };

static void pic_rebuild(pic_data_t *d, int kind) {
    if (kind == PIC_BODY) pic_from_body(d);
    else if (kind == PIC_PIXMAP) pic_from_pixmap(d);
    else if (kind == PIC_DTPIC) pic_from_file(d);
    else pic_from_bitmap(d);
}

static IPTR pic_common(struct IClass *cl, APTR obj, Msg msg, int kind) {
    ULONG mid = msg[0];
    if (mid == OM_NEW || mid == OM_SET || mid == OM_UPDATE) {
        APTR o = obj;
        if (mid == OM_NEW) { o = (APTR)boopsi_do_super(cl, obj, msg); if (!o) return 0; }
        pic_data_t *d = (pic_data_t *)INST_DATA(cl, o);
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        BOOL ch = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Bitmap_Bitmap:       d->bm = (struct BitMap *)(uintptr_t)v; ch = TRUE; break;
                case MUIA_Bitmap_Width:        d->req_w = (LONG)v; ch = TRUE; break;
                case MUIA_Bitmap_Height:       d->req_h = (LONG)v; ch = TRUE; break;
                case MUIA_Bitmap_SourceColors: d->src_colors = (const ULONG *)(uintptr_t)v; ch = TRUE; break;
                case MUIA_Bodychunk_Body:      d->body = (const UBYTE *)(uintptr_t)v; ch = TRUE; break;
                case MUIA_Bodychunk_Compression: d->body_comp = (LONG)v; ch = TRUE; break;
                case MUIA_Bodychunk_Depth:     d->body_depth = (LONG)v; ch = TRUE; break;
                case MUIA_Bodychunk_Masking:   d->body_mask = (LONG)v; ch = TRUE; break;
                case MUIA_Pixmap_Data:         d->pix_data = (const UBYTE *)(uintptr_t)v; ch = TRUE; break;
                case MUIA_Pixmap_Format:       d->pix_fmt = (LONG)v; ch = TRUE; break;
                case MUIA_Pixmap_Width:        d->req_w = (LONG)v; ch = TRUE; break;
                case MUIA_Pixmap_Height:       d->req_h = (LONG)v; ch = TRUE; break;
                case MUIA_Pixmap_CLUT:         d->pix_clut = (const ULONG *)(uintptr_t)v; ch = TRUE; break;
                case MUIA_Dtpic_Name:
                    if (v) wb_strncpy(d->dt_name, (const char *)(uintptr_t)v, sizeof(d->dt_name) - 1);
                    else d->dt_name[0] = '\0';
                    ch = TRUE;
                    break;
                default: break;
            }
        }
        if (ch) pic_rebuild(d, kind);
        if (mid == OM_NEW) return (IPTR)o;
        if (ch) mw_redraw(obj);
        return boopsi_do_super(cl, obj, msg);
    }
    pic_data_t *d = (pic_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) { pic_free(d); return boopsi_do_super(cl, obj, msg); }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        switch (og->opg_AttrID) {
            case MUIA_Bitmap_Bitmap: *og->opg_Storage = (IPTR)(uintptr_t)d->bm; return 1;
            case MUIA_Bitmap_Width: case MUIA_Pixmap_Width: *og->opg_Storage = (IPTR)d->w; return 1;
            case MUIA_Bitmap_Height: case MUIA_Pixmap_Height: *og->opg_Storage = (IPTR)d->h; return 1;
            case MUIA_Dtpic_Name: *og->opg_Storage = (IPTR)(uintptr_t)d->dt_name; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        LONG w = d->w > 0 ? d->w : 16, h = d->h > 0 ? d->h : 16;
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, w, h, w, h, w, h);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        pic_draw(obj, d);
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

static IPTR bitmap_dispatch(struct IClass *cl, APTR obj, Msg msg) { return pic_common(cl, obj, msg, PIC_BITMAP); }
static IPTR body_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    /* Bodychunk shares the Bitmap instance store; its own data is empty. */
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (o) {
            pic_data_t *d = (pic_data_t *)INST_DATA(g_cl_bitmap, o);
            struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
            while ((ti = NextTagItem(&p)) != NULL) {
                if (ti->ti_Tag == MUIA_Bodychunk_Body) d->body = (const UBYTE *)(uintptr_t)ti->ti_Data;
                else if (ti->ti_Tag == MUIA_Bodychunk_Compression) d->body_comp = (LONG)ti->ti_Data;
                else if (ti->ti_Tag == MUIA_Bodychunk_Depth) d->body_depth = (LONG)ti->ti_Data;
                else if (ti->ti_Tag == MUIA_Bodychunk_Masking) d->body_mask = (LONG)ti->ti_Data;
            }
            if (d->body) pic_from_body(d);
        }
        return (IPTR)o;
    }
    return boopsi_do_super(cl, obj, msg);
}
static IPTR pixmap_dispatch(struct IClass *cl, APTR obj, Msg msg) { return pic_common(cl, obj, msg, PIC_PIXMAP); }
static IPTR dtpic_dispatch(struct IClass *cl, APTR obj, Msg msg) { return pic_common(cl, obj, msg, PIC_DTPIC); }

/* ======================= String.mui ======================= */
typedef struct {
    char *buf;
    LONG  maxlen;
    LONG  pos;
    LONG  disp;
    char  accept[64];
    char  reject[64];
    char  placeholder[64];
    UBYTE secret, integer, adv_cr, active, keyadjust;
    LONG  format;
    APTR  attached_list;
    struct Hook *edit_hook;
} string_data_t;

int mui_string_get_contents(APTR obj, char *out, size_t cap) {
    if (!out || cap == 0) return -1;
    out[0] = '\0';
    IPTR v = 0;
    if (!obj || !mui_get(obj, MUIA_String_Contents, &v) || !v) return -1;
    wb_strncpy(out, (const char *)(uintptr_t)v, cap - 1);
    out[cap - 1] = '\0';
    return 0;
}

static void string_set_contents(APTR obj, string_data_t *d, const char *s, BOOL notify) {
    if (!s) s = "";
    LONG n = (LONG)wb_strlen(s);
    if (n > d->maxlen - 1) n = d->maxlen - 1;
    wb_memcpy(d->buf, s, (size_t)n);
    d->buf[n] = '\0';
    d->pos = n;
    if (d->disp > n) d->disp = 0;
    if (notify) {
        mui_notify_fire(obj, MUIA_String_Contents, (IPTR)(uintptr_t)d->buf);
        if (d->integer) mui_notify_fire(obj, MUIA_String_Integer, (IPTR)(LONG)wb_atoi(d->buf));
    }
    mw_redraw(obj);
}

static BOOL string_char_ok(const string_data_t *d, char c) {
    if ((UBYTE)c < 32) return FALSE;
    if (d->integer && !((c >= '0' && c <= '9') || c == '-' || c == '+')) return FALSE;
    if (d->accept[0] && !wb_strchr(d->accept, c)) return FALSE;
    if (d->reject[0] && wb_strchr(d->reject, c)) return FALSE;
    return TRUE;
}

static const char *string_key_name(UWORD code) {
    static const char *const names[] = {
        "`","1","2","3","4","5","6","7","8","9","0","-","=","\\","","num0",
        "q","w","e","r","t","y","u","i","o","p","[","]","","num1","num2","num3",
        "a","s","d","f","g","h","j","k","l",";","'","","","num4","num5","num6",
        "<","z","x","c","v","b","n","m",",",".","/","","num.","num7","num8","num9",
        "space","backspace","tab","enter","return","esc","del","","","","num-","","up","down","right","left",
        "f1","f2","f3","f4","f5","f6","f7","f8","f9","f10","num(","num)","num/","num*","num+","help"
    };
    if (code < sizeof(names) / sizeof(names[0])) return names[code];
    return "";
}

static IPTR string_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        string_data_t *d = (string_data_t *)INST_DATA(cl, o);
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList;
        d->maxlen = (LONG)GetTagData(MUIA_String_MaxLen, 80, tags);
        if (d->maxlen < 2) d->maxlen = 2;
        if (d->maxlen > 65536) d->maxlen = 65536;
        d->buf = (char *)wb_zalloc((size_t)d->maxlen + 1);
        if (!d->buf) { DisposeObject(o); return 0; }
        mui_area_priv_t *ap = mui_ap(o);
        if (ap && !GetTagData(MUIA_Background, 0, tags)) ap->bg = MUII_StringBack;
        if (ap && !GetTagData(MUIA_InputMode, 0, tags)) ap->input_mode = MUIV_InputMode_None;
        struct TagItem *p = tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_String_Contents: string_set_contents(o, d, (const char *)(uintptr_t)v, FALSE); break;
                case MUIA_String_Integer: { char t[16]; wb_snprintf(t, sizeof(t), "%ld", (long)(LONG)v); string_set_contents(o, d, t, FALSE); d->integer = 1; break; }
                case MUIA_String_Accept: if (v) wb_strncpy(d->accept, (const char *)(uintptr_t)v, sizeof(d->accept) - 1); break;
                case MUIA_String_Reject: if (v) wb_strncpy(d->reject, (const char *)(uintptr_t)v, sizeof(d->reject) - 1); break;
                case MUIA_String_Placeholder: if (v) wb_strncpy(d->placeholder, (const char *)(uintptr_t)v, sizeof(d->placeholder) - 1); break;
                case MUIA_String_Secret: d->secret = v ? 1 : 0; break;
                case MUIA_String_AdvanceOnCR: d->adv_cr = v ? 1 : 0; break;
                case MUIA_String_Format: d->format = (LONG)v; break;
                case MUIA_String_AttachedList: d->attached_list = (APTR)(uintptr_t)v; break;
                case MUIA_String_EditHook: d->edit_hook = (struct Hook *)(uintptr_t)v; break;
                default: break;
            }
        }
        if (ap) ap->cycle_chain = 1;
        return (IPTR)o;
    }
    string_data_t *d = (string_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        if (d->buf) { wb_free(d->buf); d->buf = NULL; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL nn = mw_nonotify(tags);
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_String_Contents: string_set_contents(obj, d, (const char *)(uintptr_t)v, !nn); break;
                case MUIA_String_Integer: { char t[16]; wb_snprintf(t, sizeof(t), "%ld", (long)(LONG)v); string_set_contents(obj, d, t, !nn); break; }
                case MUIA_String_BufferPos: d->pos = (LONG)v; if (d->pos > (LONG)wb_strlen(d->buf)) d->pos = (LONG)wb_strlen(d->buf); mw_redraw(obj); break;
                case MUIA_String_DisplayPos: d->disp = (LONG)v; mw_redraw(obj); break;
                case MUIA_String_Accept: if (v) wb_strncpy(d->accept, (const char *)(uintptr_t)v, sizeof(d->accept) - 1); else d->accept[0] = '\0'; break;
                case MUIA_String_Reject: if (v) wb_strncpy(d->reject, (const char *)(uintptr_t)v, sizeof(d->reject) - 1); else d->reject[0] = '\0'; break;
                case MUIA_String_Placeholder: if (v) wb_strncpy(d->placeholder, (const char *)(uintptr_t)v, sizeof(d->placeholder) - 1); else d->placeholder[0] = '\0'; mw_redraw(obj); break;
                case MUIA_String_Secret: d->secret = v ? 1 : 0; mw_redraw(obj); break;
                case MUIA_String_AdvanceOnCR: d->adv_cr = v ? 1 : 0; break;
                case MUIA_String_AttachedList: d->attached_list = (APTR)(uintptr_t)v; break;
                default: break;
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        switch (og->opg_AttrID) {
            case MUIA_String_Contents:   *og->opg_Storage = (IPTR)(uintptr_t)d->buf; return 1;
            case MUIA_String_Integer:    *og->opg_Storage = (IPTR)(LONG)wb_atoi(d->buf); return 1;
            case MUIA_String_BufferPos:  *og->opg_Storage = (IPTR)d->pos; return 1;
            case MUIA_String_DisplayPos: *og->opg_Storage = (IPTR)d->disp; return 1;
            case MUIA_String_MaxLen:     *og->opg_Storage = (IPTR)d->maxlen; return 1;
            case MUIA_String_Secret:     *og->opg_Storage = (IPTR)d->secret; return 1;
            case MUIA_String_Acknowledge:*og->opg_Storage = (IPTR)(uintptr_t)d->buf; return 1;
            case MUIA_String_Placeholder:*og->opg_Storage = (IPTR)(uintptr_t)d->placeholder; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_GoActive)   { d->active = 1; mw_redraw(obj); return 1; }
    if (mid == MUIM_GoInactive) { d->active = 0; mw_redraw(obj); return 1; }
    if (mid == MUIM_AskMinMax) {
        LONG fh = mw_font_h(obj);
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 40, fh + 2, 120, fh + 2, MUI_MAXMAX, fh + 2);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        LONG len = (LONG)wb_strlen(d->buf);
        char vis[256];
        LONG vn = len < 255 ? len : 255;
        for (LONG i = 0; i < vn; i++) vis[i] = d->secret ? '*' : d->buf[i];
        vis[vn] = '\0';
        if (d->pos > vn) d->pos = vn;
        if (d->pos < d->disp) d->disp = d->pos;
        while (d->disp < d->pos && mw_str_px(rp, vis + d->disp, d->pos - d->disp) > w - 6) d->disp++;
        LONG fh = mw_font_h(obj);
        LONG ty = y + (h - fh) / 2;
        if (len == 0 && !d->active && d->placeholder[0]) {
            gfx_draw_text_argb(rp, x + 2, ty + (rp->TxBaseline ? rp->TxBaseline : fh - 2), d->placeholder,
                               (int)wb_strlen(d->placeholder), mui_pen_argb(MPEN_HALFSHADOW), 0, FALSE);
        }
        LONG fit = vn - d->disp, maxw = w - 4;
        while (fit > 0 && mw_str_px(rp, vis + d->disp, fit) > maxw) fit--;
        LONG baseline = ty + (rp->TxBaseline ? rp->TxBaseline : fh - 2);
        if (fit > 0) gfx_draw_text_argb(rp, x + 2, baseline, vis + d->disp, (int)fit, mui_pen_argb(MPEN_TEXT), 0, FALSE);
        if (d->active) {
            LONG cx = x + 2 + mw_str_px(rp, vis + d->disp, d->pos - d->disp);
            LONG cw = d->pos < vn ? mw_str_px(rp, vis + d->pos, 1) : 6;
            gfx_fill_rect_argb(rp, cx, ty, cw > 1 ? cw : 6, fh, mui_pen_argb(MPEN_FILL));
            if (d->pos < vn) gfx_draw_text_argb(rp, cx, baseline, vis + d->pos, 1, mui_pen_argb(MPEN_SHINE), 0, FALSE);
        }
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        mui_area_priv_t *ap = mui_ap(obj);
        if (!im || (ap && ap->disabled)) return 0;
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
            if (!mw_inside(obj, im->MouseX, im->MouseY)) return 0;
            APTR wo = mw_winobj(obj);
            struct RastPort *rp = mw_rp(obj);
            LONG x, y, w, h;
            mw_inner(obj, &x, &y, &w, &h);
            LONG len = (LONG)wb_strlen(d->buf), np = d->disp;
            while (np < len && x + 2 + mw_str_px(rp, d->buf + d->disp, np - d->disp + 1) <= im->MouseX) np++;
            d->pos = np;
            if (wo) mui_win_set_active_obj(wo, obj); else d->active = 1;
            mw_redraw(obj);
            return 1;
        }
        if (!d->active) return 0;
        LONG len = (LONG)wb_strlen(d->buf);
        if (d->keyadjust && im->Class == IDCMP_RAWKEY && !(im->Code & 0x80)) {
            char t[64];
            t[0] = '\0';
            if (im->Qualifier & IEQUALIFIER_CONTROL) wb_strcat(t, "ctrl ");
            if (im->Qualifier & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) wb_strcat(t, "alt ");
            if (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) wb_strcat(t, "shift ");
            if (im->Qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) wb_strcat(t, "amiga ");
            wb_strcat(t, string_key_name(im->Code));
            string_set_contents(obj, d, t, TRUE);
            return 1;
        }
        if (im->Class == IDCMP_RAWKEY) {
            switch (im->Code) {
                case MW_RAW_LEFT:  d->pos = mw_shift_qual(im) ? 0 : (d->pos > 0 ? d->pos - 1 : 0); break;
                case MW_RAW_RIGHT: d->pos = mw_shift_qual(im) ? len : (d->pos < len ? d->pos + 1 : len); break;
                case MW_RAW_HOME:  d->pos = 0; break;
                case MW_RAW_END:   d->pos = len; break;
                case MW_RAW_UP: case MW_RAW_DOWN:
                    if (d->attached_list) {
                        mui_set(d->attached_list, MUIA_List_Active, (IPTR)(LONG)(im->Code == MW_RAW_UP ? MUIV_List_Active_Up : MUIV_List_Active_Down));
                        return 1;
                    }
                    return 0;
                default: return 0;
            }
            mw_redraw(obj);
            return 1;
        }
        if (im->Class == IDCMP_VANILLAKEY) {
            UWORD c = im->Code;
            if (c == 13 || c == 10) {
                mui_notify_fire(obj, MUIA_String_Acknowledge, (IPTR)(uintptr_t)d->buf);
                if (d->integer) mui_notify_fire(obj, MUIA_String_Integer, (IPTR)(LONG)wb_atoi(d->buf));
                if (d->adv_cr && mw_winobj(obj)) mui_set(mw_winobj(obj), MUIA_Window_ActiveObject, (IPTR)(LONG)MUIV_Window_ActiveObject_Next);
                return 1;
            }
            if (c == 27) { if (mw_winobj(obj)) mui_win_set_active_obj(mw_winobj(obj), NULL); return 1; }
            if (c == 8) {
                if (d->pos > 0) { wb_memmove(d->buf + d->pos - 1, d->buf + d->pos, (size_t)(len - d->pos + 1)); d->pos--; }
            } else if (c == 127) {
                if (d->pos < len) wb_memmove(d->buf + d->pos, d->buf + d->pos + 1, (size_t)(len - d->pos));
            } else if (c == 9) {
                return 0;
            } else if ((im->Qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) && (c == 'x' || c == 'X')) {
                d->buf[0] = '\0'; d->pos = 0; d->disp = 0;
            } else {
                if (!string_char_ok(d, (char)c) || len >= d->maxlen - 1) { return 1; }
                wb_memmove(d->buf + d->pos + 1, d->buf + d->pos, (size_t)(len - d->pos + 1));
                d->buf[d->pos++] = (char)c;
            }
            mui_notify_fire(obj, MUIA_String_Contents, (IPTR)(uintptr_t)d->buf);
            mw_redraw(obj);
            return 1;
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

static IPTR keyadjust_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (o) ((string_data_t *)INST_DATA(g_cl_string, o))->keyadjust = 1;
        return (IPTR)o;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Gauge.mui / Scale.mui ======================= */
typedef struct { LONG cur, max, divide; UBYTE horiz; char info[96]; } gauge_data_t;

static IPTR gauge_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW || mid == OM_SET || mid == OM_UPDATE) {
        APTR o = obj;
        if (mid == OM_NEW) { o = (APTR)boopsi_do_super(cl, obj, msg); if (!o) return 0; }
        gauge_data_t *d = (gauge_data_t *)INST_DATA(cl, o);
        if (mid == OM_NEW) { d->max = 100; d->divide = 1; }
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL ch = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Gauge_Current: if (d->cur != (LONG)v) { d->cur = (LONG)v; ch = TRUE; } break;
                case MUIA_Gauge_Max:     d->max = (LONG)v > 0 ? (LONG)v : 1; ch = TRUE; break;
                case MUIA_Gauge_Divide:  d->divide = (LONG)v > 0 ? (LONG)v : 1; ch = TRUE; break;
                case MUIA_Gauge_Horiz:   d->horiz = v ? 1 : 0; break;
                case MUIA_Gauge_InfoText:
                    if (v) wb_strncpy(d->info, (const char *)(uintptr_t)v, sizeof(d->info) - 1); else d->info[0] = '\0';
                    ch = TRUE;
                    break;
                default: break;
            }
        }
        if (mid == OM_NEW) return (IPTR)o;
        if (ch) {
            if (!mw_nonotify(tags)) mui_notify_fire(obj, MUIA_Gauge_Current, (IPTR)d->cur);
            mw_redraw(obj);
        }
        return boopsi_do_super(cl, obj, msg);
    }
    gauge_data_t *d = (gauge_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Gauge_Current) { *og->opg_Storage = (IPTR)d->cur; return 1; }
        if (og->opg_AttrID == MUIA_Gauge_Max) { *og->opg_Storage = (IPTR)d->max; return 1; }
        if (og->opg_AttrID == MUIA_Gauge_InfoText) { *og->opg_Storage = (IPTR)(uintptr_t)d->info; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        LONG fh = mw_font_h(obj);
        if (d->horiz) mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 32, fh + 2, 120, fh + 2, MUI_MAXMAX, d->info[0] ? fh + 2 : MUI_MAXMAX);
        else mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 12, 32, 16, 80, 24, MUI_MAXMAX);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        LONG cur = d->cur < 0 ? 0 : (d->cur > d->max ? d->max : d->cur);
        if (d->horiz) {
            LONG fw = (LONG)(((long long)w * cur) / d->max);
            gfx_fill_rect_argb(rp, x, y, fw, h, mui_pen_argb(MPEN_FILL));
        } else {
            LONG fh2 = (LONG)(((long long)h * cur) / d->max);
            gfx_fill_rect_argb(rp, x, y + h - fh2, w, fh2, mui_pen_argb(MPEN_FILL));
        }
        if (d->info[0]) {
            char t[128];
            wb_snprintf(t, sizeof(t), d->info, (long)(d->cur / d->divide));
            mui_text_draw(rp, x, y, w, h, t, "\33c", 0, 0, mui_pen_argb(MPEN_TEXT));
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

typedef struct { UBYTE horiz; } scale_data_t;
static IPTR scale_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (o) ((scale_data_t *)INST_DATA(cl, o))->horiz = (UBYTE)(GetTagData(MUIA_Scale_Horiz, 1, ((struct opSet *)msg)->ops_AttrList) ? 1 : 0);
        return (IPTR)o;
    }
    if (mid == MUIM_AskMinMax) {
        LONG fh = mw_font_h(obj);
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 60, fh + 6, 120, fh + 6, MUI_MAXMAX, fh + 6);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        ULONG c = mui_pen_argb(MPEN_TEXT);
        gfx_draw_line_argb(rp, x, y, x + w - 1, y, c);
        for (int i = 0; i <= 10; i++) {
            LONG tx = x + (LONG)(((long long)(w - 1) * i) / 10);
            gfx_draw_line_argb(rp, tx, y, tx, y + ((i % 5) == 0 ? 5 : 2), c);
        }
        LONG ty = y + 6, th = h - 6;
        mui_text_draw(rp, x, ty, w, th, "0%", "\33l", 0, 0, c);
        mui_text_draw(rp, x, ty, w, th, "50%", "\33c", 0, 0, c);
        mui_text_draw(rp, x, ty, w, th, "100%", "\33r", 0, 0, c);
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Prop.mui / Scrollbar.mui ======================= */
typedef struct {
    LONG entries, first, visible, delta;
    UBYTE horiz, arrows, dragging;
    LONG drag_off;
    APTR link_obj;
    Tag  link_attr;
} prop_data_t;

static void prop_clamp(prop_data_t *d) {
    if (d->visible < 1) d->visible = 1;
    if (d->entries < 0) d->entries = 0;
    LONG maxf = d->entries - d->visible;
    if (maxf < 0) maxf = 0;
    if (d->first > maxf) d->first = maxf;
    if (d->first < 0) d->first = 0;
}

static LONG prop_arrow_sz(const prop_data_t *d, LONG w, LONG h) {
    LONG a = d->horiz ? h : w;
    LONG lim = (d->horiz ? w : h) / 4;
    if (a > 16) a = 16;
    if (a > lim) a = lim;
    if (a < 0) a = 0;
    return a;
}

static void prop_track(APTR obj, prop_data_t *d, LONG *tx, LONG *ty, LONG *tw, LONG *th) {
    mw_inner(obj, tx, ty, tw, th);
    if (d->arrows) {
        LONG a = prop_arrow_sz(d, *tw, *th);
        if (a >= 6) {
            if (d->horiz) { *tw -= a * 2; } else { *th -= a * 2; }
        }
    }
}

static void prop_knob(APTR obj, prop_data_t *d, LONG *kx, LONG *ky, LONG *kw, LONG *kh) {
    LONG tx, ty, tw, th;
    prop_track(obj, d, &tx, &ty, &tw, &th);
    LONG len = d->horiz ? tw : th;
    LONG kl = len, kp = 0;
    if (d->entries > d->visible && d->entries > 0) {
        kl = (LONG)(((long long)len * d->visible) / d->entries);
        if (kl < 8) kl = 8;
        LONG range = d->entries - d->visible;
        kp = (LONG)(((long long)(len - kl) * d->first) / (range > 0 ? range : 1));
    }
    if (d->horiz) { *kx = tx + kp; *ky = ty; *kw = kl; *kh = th; }
    else { *kx = tx; *ky = ty + kp; *kw = tw; *kh = kl; }
}

static void prop_set_first(APTR obj, prop_data_t *d, LONG nf, BOOL notify) {
    LONG old = d->first;
    d->first = nf;
    prop_clamp(d);
    if (d->first == old) return;
    if (notify) mui_notify_fire(obj, MUIA_Prop_First, (IPTR)d->first);
    if (d->link_obj) mui_set(d->link_obj, d->link_attr, (IPTR)d->first);
    mw_redraw(obj);
}

static IPTR prop_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW || mid == OM_SET || mid == OM_UPDATE) {
        APTR o = obj;
        if (mid == OM_NEW) { o = (APTR)boopsi_do_super(cl, obj, msg); if (!o) return 0; }
        prop_data_t *d = (prop_data_t *)INST_DATA(cl, o);
        if (mid == OM_NEW) {
            d->visible = 1; d->delta = 1;
            mui_area_priv_t *ap = mui_ap(o);
            if (ap && !GetTagData(MUIA_Background, 0, ((struct opSet *)msg)->ops_AttrList)) ap->bg = MUII_PropBack;
        }
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL nn = mw_nonotify(tags) || mid == OM_NEW;
        LONG nf = d->first;
        BOOL ch = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Prop_Entries: d->entries = (LONG)v; ch = TRUE; break;
                case MUIA_Prop_Visible: d->visible = (LONG)v; ch = TRUE; break;
                case MUIA_Prop_First:   nf = (LONG)v; break;
                case MUIA_Prop_Horiz:   d->horiz = v ? 1 : 0; break;
                case MUIA_Prop_DeltaFactor: d->delta = (LONG)v > 0 ? (LONG)v : 1; break;
                default: break;
            }
        }
        prop_clamp(d);
        if (mid == OM_NEW) { d->first = nf; prop_clamp(d); return (IPTR)o; }
        prop_set_first(obj, d, nf, !nn);
        if (ch) mw_redraw(obj);
        return boopsi_do_super(cl, obj, msg);
    }
    prop_data_t *d = (prop_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        switch (og->opg_AttrID) {
            case MUIA_Prop_Entries: *og->opg_Storage = (IPTR)d->entries; return 1;
            case MUIA_Prop_First:   *og->opg_Storage = (IPTR)d->first; return 1;
            case MUIA_Prop_Visible: *og->opg_Storage = (IPTR)d->visible; return 1;
            case MUIA_Prop_Horiz:   *og->opg_Storage = (IPTR)d->horiz; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Prop_Increase || mid == MUIM_Prop_Decrease) {
        LONG amt = (LONG)msg[1];
        if (amt <= 0) amt = 1;
        amt *= d->delta;
        prop_set_first(obj, d, d->first + (mid == MUIM_Prop_Increase ? amt : -amt), TRUE);
        return 1;
    }
    if (mid == MUIM_AskMinMax) {
        LONG a = d->arrows ? 24 : 0;
        if (d->horiz) mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 16 + a, 8, 64 + a, 10, MUI_MAXMAX, 12);
        else mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 8, 16 + a, 10, 64 + a, 12, MUI_MAXMAX);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG kx, ky, kw, kh;
        prop_knob(obj, d, &kx, &ky, &kw, &kh);
        gfx_fill_rect_argb(rp, kx, ky, kw, kh, mui_pen_argb(d->dragging ? MPEN_FILL : MPEN_BACKGROUND));
        gfx_draw_bevel(rp, kx, ky, kw, kh, FALSE, mui_pen_argb(MPEN_SHINE), mui_pen_argb(MPEN_SHADOW));
        if (d->arrows) {
            LONG x, y, w, h;
            mw_inner(obj, &x, &y, &w, &h);
            LONG a = prop_arrow_sz(d, w, h);
            if (a >= 6) {
                if (d->horiz) {
                    mui_draw_mui_image(rp, x + w - a * 2, y, a, h, MUII_ArrowLeft, FALSE);
                    mui_draw_mui_image(rp, x + w - a, y, a, h, MUII_ArrowRight, FALSE);
                } else {
                    mui_draw_mui_image(rp, x, y + h - a * 2, w, a, MUII_ArrowUp, FALSE);
                    mui_draw_mui_image(rp, x, y + h - a, w, a, MUII_ArrowDown, FALSE);
                }
            }
        }
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        mui_area_priv_t *ap = mui_ap(obj);
        if (!im || (ap && ap->disabled)) return 0;
        LONG mpos = d->horiz ? im->MouseX : im->MouseY;
        if (im->Class == IDCMP_RAWKEY && (im->Code == MW_RAW_WHEEL_UP || im->Code == MW_RAW_WHEEL_DOWN) && mw_inside(obj, im->MouseX, im->MouseY)) {
            prop_set_first(obj, d, d->first + (im->Code == MW_RAW_WHEEL_UP ? -3 : 3), TRUE);
            return 1;
        }
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN && mw_inside(obj, im->MouseX, im->MouseY)) {
            LONG kx, ky, kw, kh, tx, ty, tw, th, ix, iy, iw, ih;
            prop_knob(obj, d, &kx, &ky, &kw, &kh);
            prop_track(obj, d, &tx, &ty, &tw, &th);
            mw_inner(obj, &ix, &iy, &iw, &ih);
            LONG tend = d->horiz ? tx + tw : ty + th;
            LONG a = prop_arrow_sz(d, iw, ih);
            if (d->arrows && a >= 6 && mpos >= tend) {
                prop_set_first(obj, d, d->first + (mpos < tend + a ? -d->delta : d->delta), TRUE);
                return 1;
            }
            LONG kpos = d->horiz ? kx : ky, klen = d->horiz ? kw : kh;
            if (mpos >= kpos && mpos < kpos + klen) {
                d->dragging = 1; d->drag_off = mpos - kpos; mw_redraw(obj);
            } else {
                prop_set_first(obj, d, d->first + (mpos < kpos ? -d->visible : d->visible), TRUE);
            }
            return 1;
        }
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP && d->dragging) {
            d->dragging = 0; mw_redraw(obj); return 1;
        }
        if (im->Class == IDCMP_MOUSEMOVE && d->dragging) {
            LONG kx, ky, kw, kh, tx, ty, tw, th;
            prop_knob(obj, d, &kx, &ky, &kw, &kh);
            prop_track(obj, d, &tx, &ty, &tw, &th);
            LONG len = d->horiz ? tw : th, klen = d->horiz ? kw : kh, start = d->horiz ? tx : ty;
            LONG range = d->entries - d->visible;
            if (len - klen > 0 && range > 0) {
                LONG np = mpos - d->drag_off - start;
                prop_set_first(obj, d, (LONG)(((long long)np * range + (len - klen) / 2) / (len - klen)), TRUE);
            }
            return 1;
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

static IPTR scrollbar_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (o) {
            prop_data_t *d = (prop_data_t *)INST_DATA(g_cl_prop, o);
            d->arrows = 1;
            if (GetTagData(MUIA_Group_Horiz, 0, ((struct opSet *)msg)->ops_AttrList)) d->horiz = 1;
        }
        return (IPTR)o;
    }
    return boopsi_do_super(cl, obj, msg);
}

void mw_prop_link(APTR prop, APTR target, Tag attr) {
    if (!prop || !g_cl_prop) return;
    prop_data_t *d = (prop_data_t *)INST_DATA(g_cl_prop, prop);
    d->link_obj = target;
    d->link_attr = attr;
}

void mw_prop_update_quiet(APTR prop, LONG entries, LONG visible, LONG first) {
    if (!prop || !g_cl_prop) return;
    prop_data_t *d = (prop_data_t *)INST_DATA(g_cl_prop, prop);
    if (d->entries == entries && d->visible == visible && d->first == first) return;
    d->entries = entries; d->visible = visible; d->first = first;
    prop_clamp(d);
    mw_redraw(prop);
}

/* ======================= Numeric.mui and subclasses ======================= */
typedef struct {
    LONG min, max, value, def;
    char format[32];
    UBYTE reverse, rev_lr, rev_ud, horiz, dragging, kind;
    LONG drag_start, drag_val;
    char label[48];
    char strbuf[64];
    APTR link_obj;
    Tag  link_attr;
} numeric_data_t;

enum { NUM_PLAIN = 0, NUM_SLIDER, NUM_KNOB, NUM_LEVEL, NUM_BUTTON };

static void numeric_set_value(APTR obj, numeric_data_t *d, LONG v, BOOL notify) {
    if (v < d->min) v = d->min;
    if (v > d->max) v = d->max;
    if (v == d->value) return;
    d->value = v;
    if (notify) mui_notify_fire(obj, MUIA_Numeric_Value, (IPTR)v);
    if (d->link_obj) mui_set(d->link_obj, d->link_attr, (IPTR)v);
    mw_redraw(obj);
}

static const char *numeric_stringify(APTR obj, numeric_data_t *d, LONG v) {
    struct { ULONG MethodID; LONG value; } sm = { MUIM_Numeric_Stringify, v };
    IPTR r = boopsi_do_method(obj, (Msg)&sm);
    if (r) return (const char *)(uintptr_t)r;
    wb_snprintf(d->strbuf, sizeof(d->strbuf), "%ld", (long)v);
    return d->strbuf;
}

static void numeric_value_rect(APTR obj, numeric_data_t *d, LONG *x, LONG *y, LONG *w, LONG *h, LONG *knobw) {
    mw_inner(obj, x, y, w, h);
    LONG a = mw_text_w(obj, numeric_stringify(obj, d, d->min));
    LONG b = mw_text_w(obj, numeric_stringify(obj, d, d->max));
    *knobw = (a > b ? a : b) + 10;
    if (*knobw < 16) *knobw = 16;
}

static LONG numeric_pos_to_value(numeric_data_t *d, LONG pos, LONG len) {
    if (len <= 0) return d->value;
    if (pos < 0) pos = 0;
    if (pos > len) pos = len;
    LONG v = d->min + (LONG)(((long long)(d->max - d->min) * pos + len / 2) / len);
    if (d->reverse) v = d->max - (v - d->min);
    return v;
}

static void numeric_draw_knob(struct RastPort *rp, LONG cx, LONG cy, LONG r, double frac, ULONG fill, ULONG edge, ULONG mark) {
    for (LONG yy = -r; yy <= r; yy++) {
        LONG span = 0;
        while ((span + 1) * (span + 1) + yy * yy <= r * r) span++;
        gfx_fill_rect_argb(rp, cx - span, cy + yy, span * 2 + 1, 1, fill);
        gfx_fill_rect_argb(rp, cx - span, cy + yy, 1, 1, edge);
        gfx_fill_rect_argb(rp, cx + span, cy + yy, 1, 1, edge);
    }
    /* pointer: sweep 270 degrees from 225 (min) to -45 (max), integer polygon approx */
    static const signed char cs[17][2] = {
        {-70,70},{-85,49},{-96,25},{-100,0},{-96,-25},{-85,-49},{-70,-70},{-49,-85},{-25,-96},
        {0,-100},{25,-96},{49,-85},{70,-70},{85,-49},{96,-25},{100,0},{70,70} };
    int idx = (int)(frac * 15.0 + 0.5);
    if (idx < 0) idx = 0;
    if (idx > 15) idx = 15;
    LONG px = cx + (cs[idx][0] * (r - 2)) / 100, py = cy + (cs[idx][1] * (r - 2)) / 100;
    gfx_draw_line_argb(rp, cx, cy, px, py, mark);
}

static IPTR numeric_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW || mid == OM_SET || mid == OM_UPDATE) {
        APTR o = obj;
        if (mid == OM_NEW) { o = (APTR)boopsi_do_super(cl, obj, msg); if (!o) return 0; }
        numeric_data_t *d = (numeric_data_t *)INST_DATA(cl, o);
        if (mid == OM_NEW) { d->max = 100; wb_strcpy(d->format, "%ld"); d->horiz = 1; }
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL nn = mw_nonotify(tags) || mid == OM_NEW, have_val = FALSE, rng = FALSE;
        LONG nv = d->value;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Numeric_Min:     d->min = (LONG)v; rng = TRUE; break;
                case MUIA_Numeric_Max:     d->max = (LONG)v; rng = TRUE; break;
                case MUIA_Numeric_Value:   nv = (LONG)v; have_val = TRUE; break;
                case MUIA_Numeric_Default: d->def = (LONG)v; break;
                case MUIA_Numeric_Format:  if (v) wb_strncpy(d->format, (const char *)(uintptr_t)v, sizeof(d->format) - 1); break;
                case MUIA_Numeric_Reverse: d->reverse = v ? 1 : 0; break;
                case MUIA_Numeric_RevLeftRight: d->rev_lr = v ? 1 : 0; break;
                case MUIA_Numeric_RevUpDown: d->rev_ud = v ? 1 : 0; break;
                case MUIA_Slider_Horiz:    d->horiz = v ? 1 : 0; break;
                case MUIA_Levelmeter_Label: if (v) wb_strncpy(d->label, (const char *)(uintptr_t)v, sizeof(d->label) - 1); break;
                default: break;
            }
        }
        if (d->max < d->min) { LONG t = d->max; d->max = d->min; d->min = t; }
        if (mid == OM_NEW) {
            d->value = have_val ? nv : d->min;
            if (d->value < d->min) d->value = d->min;
            if (d->value > d->max) d->value = d->max;
            return (IPTR)o;
        }
        numeric_set_value(obj, d, nv, !nn);
        if (rng) mw_redraw(obj);
        return boopsi_do_super(cl, obj, msg);
    }
    numeric_data_t *d = (numeric_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        switch (og->opg_AttrID) {
            case MUIA_Numeric_Value:   *og->opg_Storage = (IPTR)d->value; return 1;
            case MUIA_Numeric_Min:     *og->opg_Storage = (IPTR)d->min; return 1;
            case MUIA_Numeric_Max:     *og->opg_Storage = (IPTR)d->max; return 1;
            case MUIA_Numeric_Default: *og->opg_Storage = (IPTR)d->def; return 1;
            case MUIA_Numeric_Format:  *og->opg_Storage = (IPTR)(uintptr_t)d->format; return 1;
            case MUIA_Numeric_Reverse: *og->opg_Storage = (IPTR)d->reverse; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Numeric_Increase || mid == MUIM_Numeric_Decrease) {
        LONG amt = (LONG)msg[1];
        if (amt <= 0) amt = 1;
        numeric_set_value(obj, d, d->value + (mid == MUIM_Numeric_Increase ? amt : -amt), TRUE);
        return 1;
    }
    if (mid == MUIM_Numeric_SetDefault) { numeric_set_value(obj, d, d->def, TRUE); return 1; }
    if (mid == MUIM_Numeric_Stringify) {
        LONG v = (LONG)msg[1];
        wb_snprintf(d->strbuf, sizeof(d->strbuf), d->format[0] ? d->format : "%ld", (long)v);
        return (IPTR)(uintptr_t)d->strbuf;
    }
    if (mid == MUIM_AskMinMax) {
        LONG fh = mw_font_h(obj);
        LONG x, y, w, h, kw;
        numeric_value_rect(obj, d, &x, &y, &w, &h, &kw);
        switch (d->kind) {
            case NUM_SLIDER:
                if (d->horiz) mw_minmax(obj, (struct MUIP_AskMinMax *)msg, kw * 2, fh + 2, kw * 4, fh + 2, MUI_MAXMAX, fh + 2);
                else mw_minmax(obj, (struct MUIP_AskMinMax *)msg, kw, fh * 3, kw, fh * 6, kw, MUI_MAXMAX);
                break;
            case NUM_KNOB:  mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 32, 32 + fh, 40, 40 + fh, 64, 64 + fh); break;
            case NUM_LEVEL: mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 64, 40 + fh, 80, 48 + fh, 160, 96 + fh); break;
            case NUM_BUTTON: mw_minmax(obj, (struct MUIP_AskMinMax *)msg, kw, fh + 2, kw, fh + 2, kw, fh + 2); break;
            default: mw_minmax(obj, (struct MUIP_AskMinMax *)msg, kw, fh, kw, fh, MUI_MAXMAX, fh); break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h, kw;
        numeric_value_rect(obj, d, &x, &y, &w, &h, &kw);
        const char *txt = numeric_stringify(obj, d, d->value);
        ULONG tc = mui_pen_argb(MPEN_TEXT);
        LONG range = d->max - d->min;
        LONG rel = d->reverse ? d->max - d->value : d->value - d->min;
        double frac = range > 0 ? (double)rel / (double)range : 0.0;
        if (d->kind == NUM_SLIDER) {
            if (d->horiz) {
                LONG kx = x + (LONG)(frac * (double)(w - kw));
                gfx_fill_rect_argb(rp, kx, y, kw, h, mui_pen_argb(d->dragging ? MPEN_FILL : MPEN_BACKGROUND));
                gfx_draw_bevel(rp, kx, y, kw, h, FALSE, mui_pen_argb(MPEN_SHINE), mui_pen_argb(MPEN_SHADOW));
                mui_text_draw(rp, kx, y, kw, h, txt, "\33c", 0, 0, tc);
            } else {
                LONG kh = mw_font_h(obj) + 4;
                LONG ky = y + h - kh - (LONG)(frac * (double)(h - kh));
                gfx_fill_rect_argb(rp, x, ky, w, kh, mui_pen_argb(d->dragging ? MPEN_FILL : MPEN_BACKGROUND));
                gfx_draw_bevel(rp, x, ky, w, kh, FALSE, mui_pen_argb(MPEN_SHINE), mui_pen_argb(MPEN_SHADOW));
                mui_text_draw(rp, x, ky, w, kh, txt, "\33c", 0, 0, tc);
            }
        } else if (d->kind == NUM_KNOB) {
            LONG fh = mw_font_h(obj);
            LONG r = (w < h - fh ? w : h - fh) / 2 - 2;
            if (r < 6) r = 6;
            numeric_draw_knob(rp, x + w / 2, y + r + 2, r, frac, mui_pen_argb(MPEN_BACKGROUND), mui_pen_argb(MPEN_SHADOW), mui_pen_argb(MPEN_FILL));
            mui_text_draw(rp, x, y + h - fh, w, fh, txt, "\33c", 0, 0, tc);
        } else if (d->kind == NUM_LEVEL) {
            LONG fh = mw_font_h(obj);
            gfx_fill_rect_argb(rp, x + 2, y + 2, w - 4, h - fh - 4, 0xFFF8F0D0U);
            gfx_draw_bevel(rp, x + 2, y + 2, w - 4, h - fh - 4, TRUE, mui_pen_argb(MPEN_SHINE), mui_pen_argb(MPEN_SHADOW));
            LONG cx = x + w / 2, cy = y + h - fh - 4, r = (w / 2 < h - fh ? w / 2 : h - fh) - 8;
            for (int i = 0; i <= 10; i++) {
                static const signed char tk[11][2] = {{-87,-50},{-80,-60},{-71,-71},{-60,-80},{-50,-87},{0,-100},{50,-87},{60,-80},{71,-71},{80,-60},{87,-50}};
                (void)tk;
            }
            static const signed char arc[11][2] = {{-87,-50},{-77,-64},{-64,-77},{-50,-87},{-26,-97},{0,-100},{26,-97},{50,-87},{64,-77},{77,-64},{87,-50}};
            for (int i = 0; i < 11; i++) {
                LONG ox = cx + arc[i][0] * r / 100, oy = cy + arc[i][1] * r / 100;
                LONG ix = cx + arc[i][0] * (r - 4) / 100, iy = cy + arc[i][1] * (r - 4) / 100;
                gfx_draw_line_argb(rp, ix, iy, ox, oy, i >= 8 ? 0xFFD02020U : 0xFF202020U);
            }
            int ni = (int)(frac * 10.0 + 0.5);
            if (ni < 0) ni = 0;
            if (ni > 10) ni = 10;
            gfx_draw_line_argb(rp, cx, cy, cx + arc[ni][0] * (r - 2) / 100, cy + arc[ni][1] * (r - 2) / 100, 0xFFC00000U);
            mui_text_draw(rp, x, y + h - fh, w, fh, d->label[0] ? d->label : txt, "\33c", 0, 0, tc);
        } else {
            mui_text_draw(rp, x, y, w, h, txt, "\33c", 0, 0, tc);
        }
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        mui_area_priv_t *ap = mui_ap(obj);
        if (!im || (ap && ap->disabled)) return 0;
        LONG x, y, w, h, kw;
        numeric_value_rect(obj, d, &x, &y, &w, &h, &kw);
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN && mw_inside(obj, im->MouseX, im->MouseY)) {
            APTR wo = mw_winobj(obj);
            if (wo && ap && ap->cycle_chain) mui_win_set_active_obj(wo, obj);
            d->dragging = 1;
            d->drag_start = d->horiz ? im->MouseX : im->MouseY;
            d->drag_val = d->value;
            if (d->kind == NUM_SLIDER) {
                if (d->horiz) numeric_set_value(obj, d, numeric_pos_to_value(d, im->MouseX - x - kw / 2, w - kw), TRUE);
                else {
                    LONG kh = mw_font_h(obj) + 4;
                    numeric_set_value(obj, d, numeric_pos_to_value(d, (y + h - kh / 2) - im->MouseY, h - kh), TRUE);
                }
            } else if (d->kind == NUM_BUTTON) {
                numeric_set_value(obj, d, d->value + (im->MouseX < x + w / 2 ? -1 : 1), TRUE);
            }
            mw_redraw(obj);
            return 1;
        }
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP && d->dragging) {
            d->dragging = 0; mw_redraw(obj); return 1;
        }
        if (im->Class == IDCMP_MOUSEMOVE && d->dragging) {
            if (d->kind == NUM_SLIDER) {
                if (d->horiz) numeric_set_value(obj, d, numeric_pos_to_value(d, im->MouseX - x - kw / 2, w - kw), TRUE);
                else {
                    LONG kh = mw_font_h(obj) + 4;
                    numeric_set_value(obj, d, numeric_pos_to_value(d, (y + h - kh / 2) - im->MouseY, h - kh), TRUE);
                }
            } else if (d->kind == NUM_KNOB || d->kind == NUM_BUTTON || d->kind == NUM_LEVEL) {
                LONG delta = (d->kind == NUM_BUTTON) ? (im->MouseX - d->drag_start) / 4 : (d->drag_start - im->MouseY);
                LONG span = d->max - d->min;
                LONG step = (d->kind == NUM_BUTTON) ? delta : (LONG)(((long long)span * delta) / 100);
                numeric_set_value(obj, d, d->drag_val + step, TRUE);
            }
            return 1;
        }
        if (im->Class == IDCMP_RAWKEY && (im->Code == MW_RAW_WHEEL_UP || im->Code == MW_RAW_WHEEL_DOWN) && mw_inside(obj, im->MouseX, im->MouseY)) {
            numeric_set_value(obj, d, d->value + (im->Code == MW_RAW_WHEEL_UP ? 1 : -1), TRUE);
            return 1;
        }
        if (im->Class == IDCMP_RAWKEY && mw_winobj(obj)) {
            IPTR act = 0;
            mui_get(mw_winobj(obj), MUIA_Window_ActiveObject, &act);
            if ((APTR)(uintptr_t)act != obj) return 0;
            LONG big = (d->max - d->min) / 10;
            if (big < 1) big = 1;
            LONG step = mw_shift_qual(im) ? big : 1;
            if (im->Code == MW_RAW_LEFT || im->Code == MW_RAW_DOWN) { numeric_set_value(obj, d, d->value + (d->rev_lr ? step : -step), TRUE); return 1; }
            if (im->Code == MW_RAW_RIGHT || im->Code == MW_RAW_UP) { numeric_set_value(obj, d, d->value + (d->rev_lr ? -step : step), TRUE); return 1; }
            if (im->Code == MW_RAW_HOME) { numeric_set_value(obj, d, d->min, TRUE); return 1; }
            if (im->Code == MW_RAW_END) { numeric_set_value(obj, d, d->max, TRUE); return 1; }
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

static IPTR numeric_kind_new(struct IClass *cl, APTR obj, Msg msg, int kind, LONG frame, LONG bg) {
    APTR o = (APTR)boopsi_do_super(cl, obj, msg);
    if (!o) return 0;
    numeric_data_t *d = (numeric_data_t *)INST_DATA(g_cl_numeric, o);
    d->kind = (UBYTE)kind;
    struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList;
    mui_area_priv_t *ap = mui_ap(o);
    struct MUI_AreaData *ad = mui_ad(o);
    if (ap) {
        if (!GetTagData(MUIA_Frame, 0, tags) && frame != MUIV_Frame_None) {
            ap->frame = frame;
            mui_frame_insets(ap->frame, ap->frame_title, &ad->mad_addleft, &ad->mad_addtop, &ad->mad_subwidth, &ad->mad_subheight);
        }
        if (!GetTagData(MUIA_Background, 0, tags) && bg) ap->bg = bg;
        ap->cycle_chain = 1;
    }
    return (IPTR)o;
}

static IPTR slider_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return numeric_kind_new(cl, obj, msg, NUM_SLIDER, MUIV_Frame_Slider, MUII_SliderBack);
    return boopsi_do_super(cl, obj, msg);
}
static IPTR knob_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return numeric_kind_new(cl, obj, msg, NUM_KNOB, MUIV_Frame_None, 0);
    return boopsi_do_super(cl, obj, msg);
}
static IPTR level_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return numeric_kind_new(cl, obj, msg, NUM_LEVEL, MUIV_Frame_Text, 0);
    return boopsi_do_super(cl, obj, msg);
}
static IPTR numbutton_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) return numeric_kind_new(cl, obj, msg, NUM_BUTTON, MUIV_Frame_Button, MUII_ButtonBack);
    return boopsi_do_super(cl, obj, msg);
}

static void numeric_link(APTR num, APTR target, Tag attr) {
    if (!num || !g_cl_numeric) return;
    numeric_data_t *d = (numeric_data_t *)INST_DATA(g_cl_numeric, num);
    d->link_obj = target;
    d->link_attr = attr;
}

/* ======================= Cycle.mui ======================= */
typedef struct { const char *const *entries; LONG count, active; } cycle_data_t;

static LONG strarray_count(const char *const *a) {
    LONG n = 0;
    if (a) while (a[n] && n < 256) n++;
    return n;
}

static void cycle_set_active(APTR obj, cycle_data_t *d, LONG a, BOOL notify) {
    if (d->count <= 0) return;
    if (a == MUIV_Cycle_Active_Next) a = (d->active + 1) % d->count;
    else if (a == MUIV_Cycle_Active_Prev) a = d->active > 0 ? d->active - 1 : d->count - 1;
    if (a < 0) a = 0;
    if (a >= d->count) a = d->count - 1;
    if (a == d->active) return;
    d->active = a;
    if (notify) mui_notify_fire(obj, MUIA_Cycle_Active, (IPTR)a);
    mw_redraw(obj);
}

static IPTR cycle_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        cycle_data_t *d = (cycle_data_t *)INST_DATA(cl, o);
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList;
        d->entries = (const char *const *)(uintptr_t)GetTagData(MUIA_Cycle_Entries, 0, tags);
        d->count = strarray_count(d->entries);
        d->active = (LONG)GetTagData(MUIA_Cycle_Active, 0, tags);
        if (d->active >= d->count) d->active = 0;
        mui_area_priv_t *ap = mui_ap(o);
        struct MUI_AreaData *ad = mui_ad(o);
        if (ap) {
            if (!GetTagData(MUIA_Frame, 0, tags)) {
                ap->frame = MUIV_Frame_Button;
                mui_frame_insets(ap->frame, ap->frame_title, &ad->mad_addleft, &ad->mad_addtop, &ad->mad_subwidth, &ad->mad_subheight);
            }
            if (!GetTagData(MUIA_Background, 0, tags)) ap->bg = MUII_ButtonBack;
            ap->cycle_chain = 1;
        }
        return (IPTR)o;
    }
    cycle_data_t *d = (cycle_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Cycle_Active) cycle_set_active(obj, d, (LONG)ti->ti_Data, !mw_nonotify(tags));
            else if (ti->ti_Tag == MUIA_Cycle_Entries) {
                d->entries = (const char *const *)(uintptr_t)ti->ti_Data;
                d->count = strarray_count(d->entries);
                if (d->active >= d->count) d->active = 0;
                mw_redraw(obj);
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Cycle_Active) { *og->opg_Storage = (IPTR)d->active; return 1; }
        if (og->opg_AttrID == MUIA_Cycle_Entries) { *og->opg_Storage = (IPTR)(uintptr_t)d->entries; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        LONG mw = 0, fh = mw_font_h(obj);
        for (LONG i = 0; i < d->count; i++) { LONG t = mw_text_w(obj, d->entries[i]); if (t > mw) mw = t; }
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, mw + 28, fh + 2, mw + 32, fh + 2, MUI_MAXMAX, fh + 2);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        mui_draw_mui_image(rp, x + 2, y, 16, h, MUII_Cycle, FALSE);
        gfx_draw_line_argb(rp, x + 20, y + 1, x + 20, y + h - 2, mui_pen_argb(MPEN_SHADOW));
        gfx_draw_line_argb(rp, x + 21, y + 1, x + 21, y + h - 2, mui_pen_argb(MPEN_SHINE));
        if (d->count > 0) mui_text_draw(rp, x + 24, y, w - 26, h, d->entries[d->active], "\33c", 0, 0, mui_pen_argb(MPEN_TEXT));
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        mui_area_priv_t *ap = mui_ap(obj);
        if (!im || (ap && ap->disabled)) return 0;
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN && mw_inside(obj, im->MouseX, im->MouseY)) {
            if (ap) ap->pressed = 1;
            mw_redraw(obj);
            return 1;
        }
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP && ap && ap->pressed) {
            ap->pressed = 0;
            if (mw_inside(obj, im->MouseX, im->MouseY))
                cycle_set_active(obj, d, mw_shift_qual(im) ? MUIV_Cycle_Active_Prev : MUIV_Cycle_Active_Next, TRUE);
            mw_redraw(obj);
            return 1;
        }
        if (im->Class == IDCMP_RAWKEY && (im->Code == MW_RAW_WHEEL_UP || im->Code == MW_RAW_WHEEL_DOWN) && mw_inside(obj, im->MouseX, im->MouseY)) {
            cycle_set_active(obj, d, im->Code == MW_RAW_WHEEL_UP ? MUIV_Cycle_Active_Prev : MUIV_Cycle_Active_Next, TRUE);
            return 1;
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Radio.mui ======================= */
typedef struct { const char *const *entries; LONG count, active; UBYTE horiz; } radio_data_t;

static void radio_item_rect(APTR obj, radio_data_t *d, LONG i, LONG *ix, LONG *iy, LONG *iw, LONG *ih) {
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    LONG fh = mw_font_h(obj) + 4;
    if (d->horiz) {
        LONG cw = d->count > 0 ? w / d->count : w;
        *ix = x + i * cw; *iy = y; *iw = cw; *ih = h;
    } else {
        *ix = x; *iy = y + i * (fh + 2); *iw = w; *ih = fh;
    }
}

static IPTR radio_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        radio_data_t *d = (radio_data_t *)INST_DATA(cl, o);
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList;
        d->entries = (const char *const *)(uintptr_t)GetTagData(MUIA_Radio_Entries, 0, tags);
        d->count = strarray_count(d->entries);
        d->active = (LONG)GetTagData(MUIA_Radio_Active, 0, tags);
        d->horiz = (UBYTE)(GetTagData(MUIA_Group_Horiz, 0, tags) ? 1 : 0);
        if (d->active >= d->count) d->active = 0;
        mui_area_priv_t *ap = mui_ap(o);
        if (ap) ap->cycle_chain = 1;
        return (IPTR)o;
    }
    radio_data_t *d = (radio_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Radio_Active) {
                LONG a = (LONG)ti->ti_Data;
                if (a >= 0 && a < d->count && a != d->active) {
                    d->active = a;
                    if (!mw_nonotify(tags)) mui_notify_fire(obj, MUIA_Radio_Active, (IPTR)a);
                    mw_redraw(obj);
                }
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Radio_Active) { *og->opg_Storage = (IPTR)d->active; return 1; }
        if (og->opg_AttrID == MUIA_Radio_Entries) { *og->opg_Storage = (IPTR)(uintptr_t)d->entries; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        LONG mw = 0, fh = mw_font_h(obj) + 4;
        for (LONG i = 0; i < d->count; i++) { LONG t = mw_text_w(obj, d->entries[i]); if (t > mw) mw = t; }
        LONG n = d->count > 0 ? d->count : 1;
        if (d->horiz) mw_minmax(obj, (struct MUIP_AskMinMax *)msg, (mw + 24) * n, fh, (mw + 28) * n, fh, MUI_MAXMAX, fh);
        else mw_minmax(obj, (struct MUIP_AskMinMax *)msg, mw + 24, n * (fh + 2), mw + 24, n * (fh + 2), MUI_MAXMAX, n * (fh + 2));
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        for (LONG i = 0; i < d->count; i++) {
            LONG ix, iy, iw, ih;
            radio_item_rect(obj, d, i, &ix, &iy, &iw, &ih);
            mui_draw_mui_image(rp, ix, iy + (ih - 14) / 2, 16, 14, MUII_RadioButton, i == d->active);
            mui_text_draw(rp, ix + 20, iy, iw - 20, ih, d->entries[i], "\33l", 0, 0, mui_pen_argb(MPEN_TEXT));
        }
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        mui_area_priv_t *ap = mui_ap(obj);
        if (!im || (ap && ap->disabled)) return 0;
        if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN && mw_inside(obj, im->MouseX, im->MouseY)) {
            for (LONG i = 0; i < d->count; i++) {
                LONG ix, iy, iw, ih;
                radio_item_rect(obj, d, i, &ix, &iy, &iw, &ih);
                if (im->MouseX >= ix && im->MouseX < ix + iw && im->MouseY >= iy && im->MouseY < iy + ih) {
                    mui_set(obj, MUIA_Radio_Active, (IPTR)i);
                    return 1;
                }
            }
            return 1;
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Register.mui (Group subclass) ======================= */
typedef struct { const char *const *titles; LONG count; LONG tab_h; UBYTE framed; } reg_data_t;

static LONG reg_active(APTR obj) {
    IPTR a = 0;
    mui_get(obj, MUIA_Group_ActivePage, &a);
    return (LONG)a;
}

static void reg_tab_rect(APTR obj, reg_data_t *d, LONG i, LONG *tx, LONG *ty, LONG *tw, LONG *th) {
    struct MUI_AreaData *ad = mui_ad(obj);
    LONG n = d->count > 0 ? d->count : 1;
    LONG w = ad->mad_Box.Width;
    LONG each = w / n;
    if (each > 140) each = 140;
    *tx = ad->mad_Box.Left + i * each;
    *ty = ad->mad_Box.Top;
    *tw = each;
    *th = d->tab_h;
}

static IPTR register_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem extra[3];
        extra[0].ti_Tag = MUIA_Group_PageMode; extra[0].ti_Data = 1;
        extra[1].ti_Tag = TAG_MORE;            extra[1].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        extra[2].ti_Tag = TAG_DONE;            extra[2].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = extra;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        reg_data_t *d = (reg_data_t *)INST_DATA(cl, o);
        d->titles = (const char *const *)(uintptr_t)GetTagData(MUIA_Register_Titles, 0, os->ops_AttrList);
        d->count = strarray_count(d->titles);
        d->framed = (UBYTE)(GetTagData(MUIA_Register_Frame, 1, os->ops_AttrList) ? 1 : 0);
        d->tab_h = 14;
        mui_area_priv_t *ap = mui_ap(o);
        struct MUI_AreaData *ad = mui_ad(o);
        if (ap) {
            ap->frame = MUIV_Frame_None;
            ap->inner_l = 6; ap->inner_r = 6; ap->inner_t = d->tab_h + 6; ap->inner_b = 6;
            ad->mad_addleft = 6; ad->mad_addtop = (BYTE)(d->tab_h + 6);
            ad->mad_subwidth = 12; ad->mad_subheight = (BYTE)(d->tab_h + 12);
        }
        return (IPTR)o;
    }
    reg_data_t *d = (reg_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Register_Titles) { *og->opg_Storage = (IPTR)(uintptr_t)d->titles; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Setup) {
        IPTR r = boopsi_do_super(cl, obj, msg);
        LONG th = mw_font_h(obj) + 6;
        if (th != d->tab_h) {
            d->tab_h = th;
            mui_area_priv_t *ap = mui_ap(obj);
            struct MUI_AreaData *ad = mui_ad(obj);
            if (ap) { ap->inner_t = th + 6; ad->mad_addtop = (BYTE)(th + 6); ad->mad_subheight = (BYTE)(th + 12); }
        }
        return r;
    }
    if (mid == MUIM_AskMinMax) {
        IPTR r = boopsi_do_super(cl, obj, msg);
        struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *)msg)->MinMaxInfo;
        LONG tw = 0;
        for (LONG i = 0; i < d->count; i++) tw += mw_text_w(obj, d->titles[i]) + 16;
        if (mm && mm->MinWidth < tw) mm->MinWidth = (WORD)tw;
        if (mm && mm->DefWidth < tw) mm->DefWidth = (WORD)tw;
        return r;
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        struct MUI_AreaData *ad = mui_ad(obj);
        LONG act = reg_active(obj);
        ULONG shine = mui_pen_argb(MPEN_SHINE), shadow = mui_pen_argb(MPEN_SHADOW);
        LONG px = ad->mad_Box.Left, py = ad->mad_Box.Top + d->tab_h, pw = ad->mad_Box.Width, ph = ad->mad_Box.Height - d->tab_h;
        if (d->framed) gfx_draw_bevel(rp, px, py, pw, ph, FALSE, shine, shadow);
        for (LONG i = 0; i < d->count; i++) {
            LONG tx, ty, tw, th;
            reg_tab_rect(obj, d, i, &tx, &ty, &tw, &th);
            BOOL a = (i == act);
            LONG yo = a ? 0 : 2;
            gfx_fill_rect_argb(rp, tx + 1, ty + yo + 1, tw - 2, th - yo + (a ? 1 : -1), mui_pen_argb(a ? MPEN_BACKGROUND : MPEN_HALFSHADOW));
            gfx_draw_line_argb(rp, tx, ty + yo + 2, tx, ty + th, shine);
            gfx_draw_line_argb(rp, tx + 2, ty + yo, tx + tw - 3, ty + yo, shine);
            gfx_fill_rect_argb(rp, tx + 1, ty + yo + 1, 1, 1, shine);
            gfx_draw_line_argb(rp, tx + tw - 1, ty + yo + 2, tx + tw - 1, ty + th, shadow);
            gfx_fill_rect_argb(rp, tx + tw - 2, ty + yo + 1, 1, 1, shadow);
            if (a) gfx_draw_line_argb(rp, tx + 1, py, tx + tw - 2, py, mui_pen_argb(MPEN_BACKGROUND));
            mui_text_draw(rp, tx + 2, ty + yo, tw - 4, th - yo, d->titles[i], a ? "\33c\33b" : "\33c", 0, 1, mui_pen_argb(MPEN_TEXT));
        }
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        if (im && im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
            for (LONG i = 0; i < d->count; i++) {
                LONG tx, ty, tw, th;
                reg_tab_rect(obj, d, i, &tx, &ty, &tw, &th);
                if (im->MouseX >= tx && im->MouseX < tx + tw && im->MouseY >= ty && im->MouseY < ty + th) {
                    mui_set(obj, MUIA_Group_ActivePage, (IPTR)i);
                    return 1;
                }
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Virtgroup.mui / Scrollgroup.mui ======================= */
typedef struct { LONG vl, vt, vw, vh; APTR vbar, hbar; UBYTE in_layout; } virt_data_t;

static void virt_sync_bars(APTR obj, virt_data_t *d) {
    struct MUI_AreaData *ad = mui_ad(obj);
    if (d->vbar) mw_prop_update_quiet(d->vbar, d->vh, ad->mad_Box.Height, d->vt);
    if (d->hbar) mw_prop_update_quiet(d->hbar, d->vw, ad->mad_Box.Width, d->vl);
}

static void virt_relayout(APTR obj) {
    struct MUI_AreaData *ad = mui_ad(obj);
    MUI_Layout(obj, ad->mad_Box.Left, ad->mad_Box.Top, ad->mad_Box.Width, ad->mad_Box.Height, 0);
}

static IPTR virt_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) return boopsi_do_super(cl, obj, msg);
    virt_data_t *d = (virt_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL ch = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Virtgroup_Left && (LONG)ti->ti_Data != d->vl) { d->vl = (LONG)ti->ti_Data; ch = TRUE; }
            else if (ti->ti_Tag == MUIA_Virtgroup_Top && (LONG)ti->ti_Data != d->vt) { d->vt = (LONG)ti->ti_Data; ch = TRUE; }
        }
        IPTR r = boopsi_do_super(cl, obj, msg);
        if (ch && !d->in_layout) {
            virt_relayout(obj);
            if (!mw_nonotify(tags)) {
                mui_notify_fire(obj, MUIA_Virtgroup_Left, (IPTR)d->vl);
                mui_notify_fire(obj, MUIA_Virtgroup_Top, (IPTR)d->vt);
            }
            virt_sync_bars(obj, d);
            mw_redraw(obj);
        }
        return r;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        switch (og->opg_AttrID) {
            case MUIA_Virtgroup_Left:   *og->opg_Storage = (IPTR)d->vl; return 1;
            case MUIA_Virtgroup_Top:    *og->opg_Storage = (IPTR)d->vt; return 1;
            case MUIA_Virtgroup_Width:  *og->opg_Storage = (IPTR)d->vw; return 1;
            case MUIA_Virtgroup_Height: *og->opg_Storage = (IPTR)d->vh; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        IPTR r = boopsi_do_super(cl, obj, msg);
        struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *)msg)->MinMaxInfo;
        if (mm) {
            d->vw = mm->DefWidth > mm->MinWidth ? mm->DefWidth : mm->MinWidth;
            d->vh = mm->DefHeight > mm->MinHeight ? mm->DefHeight : mm->MinHeight;
            mm->MinWidth = 24; mm->MinHeight = 24;
            mm->MaxWidth = MUI_MAXMAX; mm->MaxHeight = MUI_MAXMAX;
        }
        return r;
    }
    if (mid == MUIM_Layout) {
        struct MUIP_Layout *ml = (struct MUIP_Layout *)msg;
        LONG vw = d->vw > ml->width ? d->vw : ml->width;
        LONG vh = d->vh > ml->height ? d->vh : ml->height;
        if (d->vl > vw - ml->width) d->vl = vw - ml->width;
        if (d->vt > vh - ml->height) d->vt = vh - ml->height;
        if (d->vl < 0) d->vl = 0;
        if (d->vt < 0) d->vt = 0;
        struct MUIP_Layout vl = { MUIM_Layout, ml->left - d->vl, ml->top - d->vt, vw, vh, ml->flags };
        d->in_layout = 1;
        IPTR r = boopsi_do_super(cl, obj, (Msg)&vl);
        d->in_layout = 0;
        struct MUI_AreaData *ad = mui_ad(obj);
        ad->mad_Box.Left = (WORD)ml->left; ad->mad_Box.Top = (WORD)ml->top;
        ad->mad_Box.Width = (WORD)ml->width; ad->mad_Box.Height = (WORD)ml->height;
        virt_sync_bars(obj, d);
        return r;
    }
    if (mid == MUIM_Draw) {
        struct MUI_AreaData *ad = mui_ad(obj);
        APTR clip = ad->mad_RenderInfo ? MUI_AddClipping(ad->mad_RenderInfo, ad->mad_Box.Left, ad->mad_Box.Top, ad->mad_Box.Width, ad->mad_Box.Height) : NULL;
        IPTR r = boopsi_do_super(cl, obj, msg);
        if (clip) MUI_RemoveClipping(ad->mad_RenderInfo, clip);
        return r;
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        if (!im) return 0;
        if ((im->Class == IDCMP_MOUSEBUTTONS || im->Class == IDCMP_RAWKEY) && !mw_inside(obj, im->MouseX, im->MouseY) && im->Code != SELECTUP)
            return 0;
        if (im->Class == IDCMP_RAWKEY && (im->Code == MW_RAW_WHEEL_UP || im->Code == MW_RAW_WHEEL_DOWN)) {
            mui_set(obj, MUIA_Virtgroup_Top, (IPTR)(d->vt + (im->Code == MW_RAW_WHEEL_UP ? -24 : 24)));
            return 1;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

typedef struct { APTR contents, vbar, hbar; } sgrp_data_t;

static IPTR scrollgroup_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        APTR contents = (APTR)(uintptr_t)GetTagData(MUIA_Scrollgroup_Contents, 0, os->ops_AttrList);
        BOOL fh = GetTagData(MUIA_Scrollgroup_FreeHoriz, 1, os->ops_AttrList) ? TRUE : FALSE;
        BOOL fv = GetTagData(MUIA_Scrollgroup_FreeVert, 1, os->ops_AttrList) ? TRUE : FALSE;
        if (!contents) return 0;
        APTR vbar = fv ? mui_new_obj(MUIC_Scrollbar, TAG_DONE) : NULL;
        APTR hbar = fh ? mui_new_obj(MUIC_Scrollbar, MUIA_Group_Horiz, (IPTR)1, TAG_DONE) : NULL;
        APTR row = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, MUIA_Group_Spacing, (IPTR)0,
                               MUIA_Group_Child, (IPTR)(uintptr_t)contents,
                               vbar ? MUIA_Group_Child : TAG_IGNORE, (IPTR)(uintptr_t)vbar, TAG_DONE);
        if (!row) return 0;
        struct TagItem t[5];
        t[0].ti_Tag = MUIA_Group_Spacing; t[0].ti_Data = 0;
        t[1].ti_Tag = MUIA_Group_Child;   t[1].ti_Data = (IPTR)(uintptr_t)row;
        t[2].ti_Tag = hbar ? MUIA_Group_Child : TAG_IGNORE; t[2].ti_Data = (IPTR)(uintptr_t)hbar;
        t[3].ti_Tag = TAG_MORE;           t[3].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        t[4].ti_Tag = TAG_DONE;           t[4].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        sgrp_data_t *d = (sgrp_data_t *)INST_DATA(cl, o);
        d->contents = contents; d->vbar = vbar; d->hbar = hbar;
        if (g_cl_virt && boopsi_is_subclass(OCLASS(contents), MUIC_Virtgroup)) {
            virt_data_t *vd = (virt_data_t *)INST_DATA(g_cl_virt, contents);
            vd->vbar = vbar; vd->hbar = hbar;
            if (vbar) mw_prop_link(vbar, contents, MUIA_Virtgroup_Top);
            if (hbar) mw_prop_link(hbar, contents, MUIA_Virtgroup_Left);
        } else if (boopsi_is_subclass(OCLASS(contents), MUIC_List)) {
            if (vbar) { mw_prop_link(vbar, contents, MUIA_List_First); mui_set(contents, MW_TAG_LIST_VBAR, (IPTR)(uintptr_t)vbar); }
        }
        return (IPTR)o;
    }
    sgrp_data_t *d = (sgrp_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Scrollgroup_Contents) { *og->opg_Storage = (IPTR)(uintptr_t)d->contents; return 1; }
        if (og->opg_AttrID == MUIA_Scrollgroup_VertBar) { *og->opg_Storage = (IPTR)(uintptr_t)d->vbar; return 1; }
        if (og->opg_AttrID == MUIA_Scrollgroup_HorizBar) { *og->opg_Storage = (IPTR)(uintptr_t)d->hbar; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Colorfield / Coloradjust / Palette ======================= */
typedef struct { ULONG r, g, b; LONG pen; ULONG rgb[3]; } cfield_data_t;

static ULONG cfield_argb(const cfield_data_t *d) {
    return 0xFF000000U | ((d->r >> 24) << 16) | ((d->g >> 24) << 8) | (d->b >> 24);
}

static IPTR colorfield_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW || mid == OM_SET || mid == OM_UPDATE) {
        APTR o = obj;
        if (mid == OM_NEW) { o = (APTR)boopsi_do_super(cl, obj, msg); if (!o) return 0; }
        cfield_data_t *d = (cfield_data_t *)INST_DATA(cl, o);
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL ch = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Colorfield_Red:   d->r = (ULONG)v; ch = TRUE; break;
                case MUIA_Colorfield_Green: d->g = (ULONG)v; ch = TRUE; break;
                case MUIA_Colorfield_Blue:  d->b = (ULONG)v; ch = TRUE; break;
                case MUIA_Colorfield_Pen:   d->pen = (LONG)v; break;
                case MUIA_Colorfield_RGB:
                    if (v) { const ULONG *c = (const ULONG *)(uintptr_t)v; d->r = c[0]; d->g = c[1]; d->b = c[2]; ch = TRUE; }
                    break;
                default: break;
            }
        }
        if (mid == OM_NEW) return (IPTR)o;
        if (ch) {
            if (!mw_nonotify(tags)) {
                mui_notify_fire(obj, MUIA_Colorfield_Red, d->r);
                mui_notify_fire(obj, MUIA_Colorfield_Green, d->g);
                mui_notify_fire(obj, MUIA_Colorfield_Blue, d->b);
            }
            mw_redraw(obj);
        }
        return boopsi_do_super(cl, obj, msg);
    }
    cfield_data_t *d = (cfield_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        switch (og->opg_AttrID) {
            case MUIA_Colorfield_Red:   *og->opg_Storage = d->r; return 1;
            case MUIA_Colorfield_Green: *og->opg_Storage = d->g; return 1;
            case MUIA_Colorfield_Blue:  *og->opg_Storage = d->b; return 1;
            case MUIA_Colorfield_Pen:   *og->opg_Storage = (IPTR)d->pen; return 1;
            case MUIA_Colorfield_RGB:   d->rgb[0] = d->r; d->rgb[1] = d->g; d->rgb[2] = d->b; *og->opg_Storage = (IPTR)(uintptr_t)d->rgb; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 16, 12, 40, 24, MUI_MAXMAX, MUI_MAXMAX);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        gfx_fill_rect_argb(rp, x, y, w, h, cfield_argb(d));
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

typedef struct { APTR sl[3]; APTR field; ULONG c[3]; ULONG rgb[3]; } cadj_data_t;

static ULONG cadj_expand8(LONG v) { ULONG b = (ULONG)(v & 0xFF); return b * 0x01010101U; }

static void cadj_push(APTR obj, cadj_data_t *d, BOOL notify) {
    struct TagItem t[5];
    t[0].ti_Tag = MUIA_NoNotify; t[0].ti_Data = 1;
    t[1].ti_Tag = MUIA_Colorfield_Red; t[1].ti_Data = d->c[0];
    t[2].ti_Tag = MUIA_Colorfield_Green; t[2].ti_Data = d->c[1];
    t[3].ti_Tag = MUIA_Colorfield_Blue; t[3].ti_Data = d->c[2];
    t[4].ti_Tag = TAG_DONE; t[4].ti_Data = 0;
    if (d->field) SetAttrsA(d->field, t);
    for (int i = 0; i < 3; i++) {
        if (d->sl[i]) {
            numeric_data_t *nd = (numeric_data_t *)INST_DATA(g_cl_numeric, d->sl[i]);
            LONG v = (LONG)(d->c[i] >> 24);
            if (nd->value != v) { nd->value = v; mw_redraw(d->sl[i]); }
        }
    }
    if (notify) {
        mui_notify_fire(obj, MUIA_Coloradjust_Red, d->c[0]);
        mui_notify_fire(obj, MUIA_Coloradjust_Green, d->c[1]);
        mui_notify_fire(obj, MUIA_Coloradjust_Blue, d->c[2]);
        d->rgb[0] = d->c[0]; d->rgb[1] = d->c[1]; d->rgb[2] = d->c[2];
        mui_notify_fire(obj, MUIA_Coloradjust_RGB, (IPTR)(uintptr_t)d->rgb);
    }
}

static IPTR coloradjust_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        static const char *const lbl[3] = { "Red", "Green", "Blue" };
        APTR sl[3], rows[3];
        for (int i = 0; i < 3; i++) {
            sl[i] = mui_new_obj(MUIC_Slider, MUIA_Numeric_Min, (IPTR)0, MUIA_Numeric_Max, (IPTR)255, TAG_DONE);
            APTR l = mui_new_obj(MUIC_Text, MUIA_Text_Contents, (IPTR)(uintptr_t)lbl[i], MUIA_Text_PreParse, (IPTR)(uintptr_t)"\33r",
                                 MUIA_FixWidth, (IPTR)44, TAG_DONE);
            rows[i] = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1,
                                  MUIA_Group_Child, (IPTR)(uintptr_t)l, MUIA_Group_Child, (IPTR)(uintptr_t)sl[i], TAG_DONE);
        }
        APTR field = mui_new_obj(MUIC_Colorfield, MUIA_Frame, (IPTR)MUIV_Frame_Text, MUIA_FixHeight, (IPTR)20, TAG_DONE);
        struct TagItem t[6];
        t[0].ti_Tag = MUIA_Group_Child; t[0].ti_Data = (IPTR)(uintptr_t)rows[0];
        t[1].ti_Tag = MUIA_Group_Child; t[1].ti_Data = (IPTR)(uintptr_t)rows[1];
        t[2].ti_Tag = MUIA_Group_Child; t[2].ti_Data = (IPTR)(uintptr_t)rows[2];
        t[3].ti_Tag = MUIA_Group_Child; t[3].ti_Data = (IPTR)(uintptr_t)field;
        t[4].ti_Tag = TAG_MORE;         t[4].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        t[5].ti_Tag = TAG_DONE;         t[5].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        cadj_data_t *d = (cadj_data_t *)INST_DATA(cl, o);
        for (int i = 0; i < 3; i++) { d->sl[i] = sl[i]; numeric_link(sl[i], o, MW_TAG_CA_R + (ULONG)i); }
        d->field = field;
        d->c[0] = (ULONG)GetTagData(MUIA_Coloradjust_Red, 0, os->ops_AttrList);
        d->c[1] = (ULONG)GetTagData(MUIA_Coloradjust_Green, 0, os->ops_AttrList);
        d->c[2] = (ULONG)GetTagData(MUIA_Coloradjust_Blue, 0, os->ops_AttrList);
        const ULONG *rgb = (const ULONG *)(uintptr_t)GetTagData(MUIA_Coloradjust_RGB, 0, os->ops_AttrList);
        if (rgb) { d->c[0] = rgb[0]; d->c[1] = rgb[1]; d->c[2] = rgb[2]; }
        cadj_push(o, d, FALSE);
        return (IPTR)o;
    }
    cadj_data_t *d = (cadj_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL ch = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Coloradjust_Red:   d->c[0] = (ULONG)v; ch = TRUE; break;
                case MUIA_Coloradjust_Green: d->c[1] = (ULONG)v; ch = TRUE; break;
                case MUIA_Coloradjust_Blue:  d->c[2] = (ULONG)v; ch = TRUE; break;
                case MUIA_Coloradjust_RGB:
                    if (v) { const ULONG *c = (const ULONG *)(uintptr_t)v; d->c[0] = c[0]; d->c[1] = c[1]; d->c[2] = c[2]; ch = TRUE; }
                    break;
                case MW_TAG_CA_R: d->c[0] = cadj_expand8((LONG)v); ch = TRUE; break;
                case MW_TAG_CA_G: d->c[1] = cadj_expand8((LONG)v); ch = TRUE; break;
                case MW_TAG_CA_B: d->c[2] = cadj_expand8((LONG)v); ch = TRUE; break;
                default: break;
            }
        }
        if (ch) cadj_push(obj, d, !mw_nonotify(tags));
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        switch (og->opg_AttrID) {
            case MUIA_Coloradjust_Red:   *og->opg_Storage = d->c[0]; return 1;
            case MUIA_Coloradjust_Green: *og->opg_Storage = d->c[1]; return 1;
            case MUIA_Coloradjust_Blue:  *og->opg_Storage = d->c[2]; return 1;
            case MUIA_Coloradjust_RGB:   d->rgb[0] = d->c[0]; d->rgb[1] = d->c[1]; d->rgb[2] = d->c[2]; *og->opg_Storage = (IPTR)(uintptr_t)d->rgb; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

typedef struct { struct MUI_Palette_Entry *ent; const char *const *names; APTR cyc, adj; LONG count, cur; const char *labels[65]; char lbuf[64][12]; } pal_data_t;

static void pal_select(pal_data_t *d, LONG i) {
    if (!d->ent || i < 0 || i >= d->count) return;
    d->cur = i;
    struct TagItem t[5];
    t[0].ti_Tag = MUIA_NoNotify; t[0].ti_Data = 1;
    t[1].ti_Tag = MUIA_Coloradjust_Red; t[1].ti_Data = d->ent[i].mpe_Red;
    t[2].ti_Tag = MUIA_Coloradjust_Green; t[2].ti_Data = d->ent[i].mpe_Green;
    t[3].ti_Tag = MUIA_Coloradjust_Blue; t[3].ti_Data = d->ent[i].mpe_Blue;
    t[4].ti_Tag = TAG_DONE; t[4].ti_Data = 0;
    if (d->adj) SetAttrsA(d->adj, t);
}

static IPTR palette_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct MUI_Palette_Entry *ent = (struct MUI_Palette_Entry *)(uintptr_t)GetTagData(MUIA_Palette_Entries, 0, os->ops_AttrList);
        const char *const *names = (const char *const *)(uintptr_t)GetTagData(MUIA_Palette_Names, 0, os->ops_AttrList);
        pal_data_t tmp;
        wb_memset(&tmp, 0, sizeof(tmp));
        while (ent && tmp.count < 64 && ent[tmp.count].mpe_ID != (-1)) {
            if (names && names[tmp.count]) tmp.labels[tmp.count] = names[tmp.count];
            else { wb_snprintf(tmp.lbuf[tmp.count], sizeof(tmp.lbuf[0]), "Color %u", (unsigned)(tmp.count & 63)); tmp.labels[tmp.count] = tmp.lbuf[tmp.count]; }
            tmp.count++;
        }
        if (tmp.count == 0) { wb_strcpy(tmp.lbuf[0], "Color 0"); tmp.labels[0] = tmp.lbuf[0]; }
        tmp.labels[tmp.count > 0 ? tmp.count : 1] = NULL;
        /* Cycle entries must outlive this stack frame: build the object after the
         * instance exists, then attach as children. */
        APTR adj = mui_new_obj(MUIC_Coloradjust, TAG_DONE);
        struct TagItem t[3];
        t[0].ti_Tag = MUIA_Group_Child; t[0].ti_Data = (IPTR)(uintptr_t)adj;
        t[1].ti_Tag = TAG_MORE;         t[1].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        t[2].ti_Tag = TAG_DONE;         t[2].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = t;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        pal_data_t *d = (pal_data_t *)INST_DATA(cl, o);
        wb_memcpy(d, &tmp, sizeof(*d));
        for (LONG i = 0; i < 64; i++) if (d->labels[i] == tmp.lbuf[i]) d->labels[i] = d->lbuf[i];
        d->ent = ent; d->names = names; d->adj = adj;
        d->cyc = mui_new_obj(MUIC_Cycle, MUIA_Cycle_Entries, (IPTR)(uintptr_t)d->labels, TAG_DONE);
        if (d->cyc) {
            struct MUIP_Family_Obj fa = { MUIM_Group_AddHead, d->cyc };
            boopsi_do_method(o, (Msg)&fa);
            struct MUIP_Notify n = { MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, o, 3, MUIM_Set, MW_TAG_PAL_SEL, MUIV_TriggerValue, 0 };
            boopsi_do_method(d->cyc, (Msg)&n);
        }
        if (adj) {
            struct MUIP_Notify n2 = { MUIM_Notify, MUIA_Coloradjust_Red, MUIV_EveryTime, o, 3, MUIM_Set, MW_TAG_PAL_RGB, 0, 0 };
            boopsi_do_method(adj, (Msg)&n2);
            n2.TrigAttr = MUIA_Coloradjust_Green; boopsi_do_method(adj, (Msg)&n2);
            n2.TrigAttr = MUIA_Coloradjust_Blue;  boopsi_do_method(adj, (Msg)&n2);
        }
        pal_select(d, 0);
        return (IPTR)o;
    }
    pal_data_t *d = (pal_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MW_TAG_PAL_SEL) pal_select(d, (LONG)ti->ti_Data);
            else if (ti->ti_Tag == MW_TAG_PAL_RGB && d->ent && d->cur < d->count && d->adj) {
                IPTR r = 0, g = 0, b = 0;
                mui_get(d->adj, MUIA_Coloradjust_Red, &r);
                mui_get(d->adj, MUIA_Coloradjust_Green, &g);
                mui_get(d->adj, MUIA_Coloradjust_Blue, &b);
                d->ent[d->cur].mpe_Red = (ULONG)r; d->ent[d->cur].mpe_Green = (ULONG)g; d->ent[d->cur].mpe_Blue = (ULONG)b;
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Palette_Entries) { *og->opg_Storage = (IPTR)(uintptr_t)d->ent; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Pendisplay / Poppen ======================= */
typedef struct { struct MUI_PenSpec spec; struct MUI_RGBcolor rgb; LONG pen; APTR popwin, popadj; } pend_data_t;

static ULONG pend_argb(pend_data_t *d) {
    if (d->spec.buf[0]) return mui_parse_penspec(d->spec.buf, mui_pen_argb(MPEN_TEXT));
    return 0xFF000000U | ((d->rgb.red >> 24) << 16) | ((d->rgb.green >> 24) << 8) | (d->rgb.blue >> 24);
}

static IPTR pendisplay_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW || mid == OM_SET || mid == OM_UPDATE) {
        APTR o = obj;
        if (mid == OM_NEW) { o = (APTR)boopsi_do_super(cl, obj, msg); if (!o) return 0; }
        pend_data_t *d = (pend_data_t *)INST_DATA(cl, o);
        if (mid == OM_NEW) wb_strcpy(d->spec.buf, "m5");
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *p = tags, *ti;
        BOOL ch = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            if (ti->ti_Tag == MUIA_Pendisplay_Spec && v) { wb_strncpy(d->spec.buf, ((const struct MUI_PenSpec *)(uintptr_t)v)->buf, 31); ch = TRUE; }
            else if (ti->ti_Tag == MUIA_Pendisplay_RGBcolor && v) {
                d->rgb = *(const struct MUI_RGBcolor *)(uintptr_t)v;
                wb_snprintf(d->spec.buf, sizeof(d->spec.buf), "r%08lx,%08lx,%08lx", (unsigned long)d->rgb.red, (unsigned long)d->rgb.green, (unsigned long)d->rgb.blue);
                ch = TRUE;
            } else if (ti->ti_Tag == MUIA_Pendisplay_Pen) { d->pen = (LONG)v; wb_snprintf(d->spec.buf, sizeof(d->spec.buf), "p%ld", (long)d->pen); ch = TRUE; }
        }
        if (mid == OM_NEW) return (IPTR)o;
        if (ch) {
            if (!mw_nonotify(tags)) mui_notify_fire(obj, MUIA_Pendisplay_Spec, (IPTR)(uintptr_t)&d->spec);
            mw_redraw(obj);
        }
        return boopsi_do_super(cl, obj, msg);
    }
    pend_data_t *d = (pend_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Pendisplay_Spec) { *og->opg_Storage = (IPTR)(uintptr_t)&d->spec; return 1; }
        if (og->opg_AttrID == MUIA_Pendisplay_Pen) { *og->opg_Storage = (IPTR)d->pen; return 1; }
        if (og->opg_AttrID == MUIA_Pendisplay_RGBcolor) {
            ULONG c = pend_argb(d);
            d->rgb.red = ((c >> 16) & 0xFF) * 0x01010101U;
            d->rgb.green = ((c >> 8) & 0xFF) * 0x01010101U;
            d->rgb.blue = (c & 0xFF) * 0x01010101U;
            *og->opg_Storage = (IPTR)(uintptr_t)&d->rgb;
            return 1;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 16, 10, 24, 14, MUI_MAXMAX, MUI_MAXMAX);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        gfx_fill_rect_argb(rp, x + 1, y + 1, w - 2, h - 2, pend_argb(d));
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

static IPTR poppen_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (o) {
            mui_area_priv_t *ap = mui_ap(o);
            struct MUI_AreaData *ad = mui_ad(o);
            if (ap && !GetTagData(MUIA_Frame, 0, ((struct opSet *)msg)->ops_AttrList)) {
                ap->frame = MUIV_Frame_ImageButton;
                mui_frame_insets(ap->frame, ap->frame_title, &ad->mad_addleft, &ad->mad_addtop, &ad->mad_subwidth, &ad->mad_subheight);
            }
            if (ap) { ap->input_mode = MUIV_InputMode_RelVerify; ap->cycle_chain = 1; }
        }
        return (IPTR)o;
    }
    pend_data_t *d = (pend_data_t *)INST_DATA(g_cl_pendisp, obj);
    if (mid == OM_DISPOSE) {
        if (d->popwin) { mui_popup_window_close(obj, d->popwin, TRUE); d->popwin = NULL; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MW_TAG_PEN_DONE && d->popwin) {
                IPTR rgbp = 0;
                if (ti->ti_Data && d->popadj) {
                    mui_get(d->popadj, MUIA_Coloradjust_RGB, &rgbp);
                    if (rgbp) {
                        const ULONG *c = (const ULONG *)(uintptr_t)rgbp;
                        struct MUI_RGBcolor rc = { c[0], c[1], c[2] };
                        mui_set(obj, MUIA_Pendisplay_RGBcolor, (IPTR)(uintptr_t)&rc);
                    }
                }
                APTR w = d->popwin;
                d->popwin = NULL; d->popadj = NULL;
                mui_popup_window_close(obj, w, TRUE);
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_HandleInput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        if (im && im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP && mui_ap(obj) && mui_ap(obj)->pressed &&
            mw_inside(obj, im->MouseX, im->MouseY) && !d->popwin) {
            boopsi_do_super(cl, obj, msg);
            ULONG c = pend_argb(d);
            ULONG rgb[3] = { ((c >> 16) & 0xFF) * 0x01010101U, ((c >> 8) & 0xFF) * 0x01010101U, (c & 0xFF) * 0x01010101U };
            APTR adj = mui_new_obj(MUIC_Penadjust, MUIA_Coloradjust_RGB, (IPTR)(uintptr_t)rgb, TAG_DONE);
            IPTR okp[2], cap[2];
            okp[0] = (IPTR)(uintptr_t)"_Use"; okp[1] = 0;
            cap[0] = (IPTR)(uintptr_t)"_Cancel"; cap[1] = 0;
            APTR ok = MUI_MakeObjectA(MUIO_Button, okp);
            APTR cancel = MUI_MakeObjectA(MUIO_Button, cap);
            APTR btns = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, MUIA_Group_Child, (IPTR)(uintptr_t)ok,
                                    MUIA_Group_Child, (IPTR)(uintptr_t)cancel, TAG_DONE);
            APTR root = mui_new_obj(MUIC_Group, MUIA_Group_Child, (IPTR)(uintptr_t)adj, MUIA_Group_Child, (IPTR)(uintptr_t)btns, TAG_DONE);
            if (root) {
                d->popadj = adj;
                d->popwin = mui_popup_window_open(obj, root, "Adjust Pen");
                struct MUIP_Notify n = { MUIM_Notify, MUIA_Pressed, FALSE, obj, 3, MUIM_Set, MW_TAG_PEN_DONE, 1, 0 };
                if (ok) boopsi_do_method(ok, (Msg)&n);
                n.p2 = 0;
                if (cancel) boopsi_do_method(cancel, (Msg)&n);
                if (!d->popwin) { DisposeObject(root); d->popadj = NULL; }
            }
            return 1;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Gadget.mui / Boopsi.mui ======================= */
typedef struct {
    struct Gadget *gad;
    struct IClass *bclass;
    char   classid[48];
    struct TagItem tags[33];
    LONG   ntags;
    LONG   minw, minh, maxw, maxh;
    Tag    tag_drawinfo, tag_screen, tag_window;
    UBYTE  added, smart;
} gadget_data_t;

static IPTR gadget_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        gadget_data_t *d = (gadget_data_t *)INST_DATA(cl, o);
        d->minw = 16; d->minh = 10; d->maxw = MUI_MAXMAX; d->maxh = MUI_MAXMAX;
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Gadget_Gadget:     d->gad = (struct Gadget *)(uintptr_t)v; break;
                case MUIA_Boopsi_ClassID:    if (v) wb_strncpy(d->classid, (const char *)(uintptr_t)v, sizeof(d->classid) - 1); break;
                case MUIA_Boopsi_Class:      d->bclass = (struct IClass *)(uintptr_t)v; break;
                case MUIA_Boopsi_MinWidth:   d->minw = (LONG)v; break;
                case MUIA_Boopsi_MinHeight:  d->minh = (LONG)v; break;
                case MUIA_Boopsi_MaxWidth:   d->maxw = (LONG)v; break;
                case MUIA_Boopsi_MaxHeight:  d->maxh = (LONG)v; break;
                case MUIA_Boopsi_TagDrawInfo: d->tag_drawinfo = (Tag)v; break;
                case MUIA_Boopsi_TagScreen:  d->tag_screen = (Tag)v; break;
                case MUIA_Boopsi_TagWindow:  d->tag_window = (Tag)v; break;
                case MUIA_Boopsi_Smart:      d->smart = v ? 1 : 0; break;
                default:
                    if ((ti->ti_Tag & 0xFFF00000UL) != 0x80400000UL && d->ntags < 28) {
                        d->tags[d->ntags].ti_Tag = ti->ti_Tag;
                        d->tags[d->ntags].ti_Data = v;
                        d->ntags++;
                    }
                    break;
            }
        }
        d->tags[d->ntags].ti_Tag = TAG_DONE;
        return (IPTR)o;
    }
    gadget_data_t *d = (gadget_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        if (d->gad && (d->bclass || d->classid[0])) { DisposeObject(d->gad); d->gad = NULL; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Setup) {
        IPTR r = boopsi_do_super(cl, obj, msg);
        if (!d->gad && (d->bclass || d->classid[0])) {
            struct TagItem t[36];
            LONG n = 0;
            struct MUI_AreaData *ad = mui_ad(obj);
            struct MUI_RenderInfo *mri = ad->mad_RenderInfo;
            for (LONG i = 0; i < d->ntags; i++) t[n++] = d->tags[i];
            if (d->tag_drawinfo && mri) { t[n].ti_Tag = d->tag_drawinfo; t[n].ti_Data = (IPTR)(uintptr_t)mri->mri_DrawInfo; n++; }
            if (d->tag_screen && mri)   { t[n].ti_Tag = d->tag_screen;   t[n].ti_Data = (IPTR)(uintptr_t)mri->mri_Screen; n++; }
            if (d->tag_window && mri)   { t[n].ti_Tag = d->tag_window;   t[n].ti_Data = (IPTR)(uintptr_t)mri->mri_Window; n++; }
            t[n].ti_Tag = TAG_DONE; t[n].ti_Data = 0;
            d->gad = (struct Gadget *)NewObjectA(d->bclass, d->bclass ? NULL : (ClassID)d->classid, t);
        }
        return r;
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        IPTR r = boopsi_do_super(cl, obj, msg);
        if (d->gad && boopsi_is_object(d->gad)) {
            struct TagItem fw[17];
            LONG n = 0;
            struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
            while ((ti = NextTagItem(&p)) != NULL && n < 16) {
                if ((ti->ti_Tag & 0xFFF00000UL) != 0x80400000UL) fw[n++] = *ti;
            }
            fw[n].ti_Tag = TAG_DONE; fw[n].ti_Data = 0;
            if (n) { SetAttrsA(d->gad, fw); mw_redraw(obj); }
        }
        return r;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Gadget_Gadget || og->opg_AttrID == MUIA_Boopsi_Object) { *og->opg_Storage = (IPTR)(uintptr_t)d->gad; return 1; }
        if (boopsi_do_super(cl, obj, msg)) return 1;
        if (d->gad && boopsi_is_object(d->gad)) return boopsi_do_method(d->gad, msg);
        return 0;
    }
    if (mid == MUIM_AskMinMax) {
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, d->minw, d->minh, d->minw, d->minh, d->maxw, d->maxh);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Layout) {
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        if (d->gad) { d->gad->LeftEdge = (WORD)x; d->gad->TopEdge = (WORD)y; d->gad->Width = (WORD)w; d->gad->Height = (WORD)h; }
        return 1;
    }
#ifdef PFS3_FREESTANDING
    if (mid == MUIM_Show) {
        IPTR r = boopsi_do_super(cl, obj, msg);
        struct MUI_AreaData *ad = mui_ad(obj);
        if (d->gad && !d->added && ad->mad_RenderInfo && ad->mad_RenderInfo->mri_Window) {
            AddGadget(ad->mad_RenderInfo->mri_Window, d->gad, (ULONG)-1);
            d->added = 1;
        }
        return r;
    }
    if (mid == MUIM_Hide) {
        struct MUI_AreaData *ad = mui_ad(obj);
        if (d->gad && d->added && ad->mad_RenderInfo && ad->mad_RenderInfo->mri_Window) {
            RemoveGadget(ad->mad_RenderInfo->mri_Window, d->gad);
            d->added = 0;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct MUI_AreaData *ad = mui_ad(obj);
        if (d->gad && d->added && ad->mad_RenderInfo && ad->mad_RenderInfo->mri_Window)
            RefreshGList(d->gad, ad->mad_RenderInfo->mri_Window, NULL, 1);
        return 0;
    }
#endif
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Imagedisplay / Framedisplay ======================= */
typedef struct { LONG spec; } imgdisp_data_t;

static IPTR imagedisplay_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW || mid == OM_SET) {
        APTR o = obj;
        if (mid == OM_NEW) { o = (APTR)boopsi_do_super(cl, obj, msg); if (!o) return 0; }
        imgdisp_data_t *d = (imgdisp_data_t *)INST_DATA(cl, o);
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MW_MUIA_Imagedisplay_Spec || ti->ti_Tag == MUIA_Image_Spec) { d->spec = image_parse_spec(ti->ti_Data); if (mid == OM_SET) mw_redraw(obj); }
        }
        if (mid == OM_NEW) return (IPTR)o;
        return boopsi_do_super(cl, obj, msg);
    }
    imgdisp_data_t *d = (imgdisp_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET && (((struct opGet *)msg)->opg_AttrID == MW_MUIA_Imagedisplay_Spec)) {
        *((struct opGet *)msg)->opg_Storage = (IPTR)d->spec;
        return 1;
    }
    if (mid == MUIM_AskMinMax) {
        mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 16, 14, 24, 18, MUI_MAXMAX, MUI_MAXMAX);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        struct RastPort *rp = mw_rp(obj);
        if (!rp) return 0;
        LONG x, y, w, h;
        mw_inner(obj, &x, &y, &w, &h);
        mui_draw_mui_image(rp, x, y, w, h, d->spec, FALSE);
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Pass-through classes ======================= */
static IPTR passthru_dispatch(struct IClass *cl, APTR obj, Msg msg) { return boopsi_do_super(cl, obj, msg); }

static IPTR fontdisplay_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (o) {
            text_data_t *d = (text_data_t *)INST_DATA(g_cl_text, o);
            if (!d->contents) mw_set_str(&d->contents, "AaBbCcDd 0123");
            if (!d->preparse) mw_set_str(&d->preparse, "\33c");
        }
        return (IPTR)o;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ======================= Pop-up window helper ======================= */
APTR mui_popup_window_open(APTR owner, APTR content, const char *title) {
    APTR app = mw_appobj(owner);
    if (!app || !content) return NULL;
    struct MUI_AreaData *ad = mui_ad(owner);
    LONG lx = MUIV_Window_LeftEdge_Centered, ty = MUIV_Window_TopEdge_Centered;
    APTR pw = mw_winobj(owner);
    if (pw) {
        IPTR wl = 0, wt = 0;
        mui_get(pw, MUIA_Window_LeftEdge, &wl);
        mui_get(pw, MUIA_Window_TopEdge, &wt);
        lx = (LONG)wl + ad->mad_Box.Left;
        ty = (LONG)wt + ad->mad_Box.Top + ad->mad_Box.Height;
    }
    APTR win = mui_new_obj(MUIC_Window,
                           MUIA_Window_Title, (IPTR)(uintptr_t)(title ? title : "MUI"),
                           MUIA_Window_LeftEdge, (IPTR)lx,
                           MUIA_Window_TopEdge, (IPTR)ty,
                           MUIA_Window_RootObject, (IPTR)(uintptr_t)content,
                           TAG_DONE);
    if (!win) return NULL;
    struct MUIP_Family_Obj fa = { OM_ADDMEMBER, win };
    boopsi_do_method(app, (Msg)&fa);
    mui_set(win, MUIA_Window_Open, 1);
    return win;
}

void mui_popup_window_close(APTR owner, APTR win, BOOL dispose_content) {
    APTR app = mw_appobj(owner);
    if (!win) return;
    mui_set(win, MUIA_Window_Open, 0);
    if (!dispose_content) mui_set(win, MUIA_Window_RootObject, 0);
    if (app) {
        struct MUIP_Family_Obj fa = { OM_REMMEMBER, win };
        boopsi_do_method(app, (Msg)&fa);
    }
    DisposeObject(win);
}

/* ======================= Registration ======================= */
void mui_register_widget_classes(void) {
    if (g_cl_text) return;
    g_cl_rect   = mw_make(MUIC_Rectangle, MUIC_Area, sizeof(rect_data_t), rect_dispatch);
    mw_make(MUIC_Balance, MUIC_Area, sizeof(bal_data_t), bal_dispatch);
    g_cl_text   = mw_make(MUIC_Text, MUIC_Area, sizeof(text_data_t), text_dispatch);
    mw_make(MUIC_Fontdisplay, MUIC_Text, 0, fontdisplay_dispatch);
    g_cl_image  = mw_make(MUIC_Image, MUIC_Area, sizeof(image_data_t), image_dispatch);
    g_cl_bitmap = mw_make(MUIC_Bitmap, MUIC_Area, sizeof(pic_data_t), bitmap_dispatch);
    mw_make(MUIC_Bodychunk, MUIC_Bitmap, 0, body_dispatch);
    mw_make(MUIC_Pixmap, MUIC_Area, sizeof(pic_data_t), pixmap_dispatch);
    mw_make(MUIC_Dtpic, MUIC_Area, sizeof(pic_data_t), dtpic_dispatch);
    g_cl_string = mw_make(MUIC_String, MUIC_Area, sizeof(string_data_t), string_dispatch);
    mw_make(MUIC_Argstring, MUIC_String, 0, passthru_dispatch);
    mw_make(MUIC_Keyadjust, MUIC_String, 0, keyadjust_dispatch);
    mw_make(MUIC_Gauge, MUIC_Area, sizeof(gauge_data_t), gauge_dispatch);
    mw_make(MUIC_Scale, MUIC_Area, sizeof(scale_data_t), scale_dispatch);
    g_cl_prop   = mw_make(MUIC_Prop, MUIC_Area, sizeof(prop_data_t), prop_dispatch);
    mw_make(MUIC_Scrollbar, MUIC_Prop, 0, scrollbar_dispatch);
    g_cl_numeric = mw_make(MUIC_Numeric, MUIC_Area, sizeof(numeric_data_t), numeric_dispatch);
    mw_make(MUIC_Slider, MUIC_Numeric, 0, slider_dispatch);
    mw_make(MUIC_Knob, MUIC_Numeric, 0, knob_dispatch);
    mw_make(MUIC_Levelmeter, MUIC_Numeric, 0, level_dispatch);
    mw_make(MUIC_Numericbutton, MUIC_Numeric, 0, numbutton_dispatch);
    mw_make(MUIC_Cycle, MUIC_Area, sizeof(cycle_data_t), cycle_dispatch);
    mw_make(MUIC_Radio, MUIC_Area, sizeof(radio_data_t), radio_dispatch);
    g_cl_register = mw_make(MUIC_Register, MUIC_Group, sizeof(reg_data_t), register_dispatch);
    mw_make(MUIC_Title, MUIC_Group, 0, passthru_dispatch);
    g_cl_virt   = mw_make(MUIC_Virtgroup, MUIC_Group, sizeof(virt_data_t), virt_dispatch);
    mw_make(MUIC_Scrollgroup, MUIC_Group, sizeof(sgrp_data_t), scrollgroup_dispatch);
    mw_make(MUIC_Colorfield, MUIC_Area, sizeof(cfield_data_t), colorfield_dispatch);
    g_cl_coloradj = mw_make(MUIC_Coloradjust, MUIC_Group, sizeof(cadj_data_t), coloradjust_dispatch);
    mw_make(MUIC_Penadjust, MUIC_Coloradjust, 0, passthru_dispatch);
    mw_make(MUIC_Colorring, MUIC_Coloradjust, 0, passthru_dispatch);
    mw_make(MUIC_Palette, MUIC_Group, sizeof(pal_data_t), palette_dispatch);
    g_cl_pendisp = mw_make(MUIC_Pendisplay, MUIC_Area, sizeof(pend_data_t), pendisplay_dispatch);
    mw_make(MUIC_Poppen, MUIC_Pendisplay, 0, poppen_dispatch);
    g_cl_gadget = mw_make(MUIC_Gadget, MUIC_Area, sizeof(gadget_data_t), gadget_dispatch);
    mw_make(MUIC_Boopsi, MUIC_Gadget, 0, passthru_dispatch);
    mw_make(MUIC_Imagedisplay, MUIC_Area, sizeof(imgdisp_data_t), imagedisplay_dispatch);
    mw_make(MUIC_Framedisplay, MUIC_Imagedisplay, 0, passthru_dispatch);
    mw_make(MUIC_Frimagedisplay, MUIC_Imagedisplay, 0, passthru_dispatch);
    mw_make(MUIC_Popimage, MUIC_Imagedisplay, 0, passthru_dispatch);
    mw_make(MUIC_Popframe, MUIC_Imagedisplay, 0, passthru_dispatch);
    mw_make(MUIC_Popfrimage, MUIC_Imagedisplay, 0, passthru_dispatch);
    mw_make(MUIC_Menudisplay, MUIC_Text, 0, passthru_dispatch);
    mw_make(MUIC_Menubar, MUIC_Rectangle, 0, passthru_dispatch);
    mw_make(MUIC_Winborder, MUIC_Area, 0, passthru_dispatch);
    mw_make(MUIC_Screenspace, MUIC_Rectangle, 0, passthru_dispatch);
    mw_make(MUIC_Imagespace, MUIC_Rectangle, 0, passthru_dispatch);
    /* Group based settings/panel classes */
    static const char *const grp_aliases[] = {
        MUIC_Mccprefs, MUIC_Settingsgroup, MUIC_Settings, MUIC_Panel, MUIC_Filepanel, MUIC_Fontpanel,
        MUIC_Screenmodepanel, MUIC_Selectgroup, MUIC_Rootgrp, MUIC_Aboutpage, MUIC_Pubscreen,
        MUIC_Pubscreenpanel, MUIC_Pubscreenadjust, MUIC_Frameadjust, MUIC_Imageadjust,
        MUIC_Backgroundadjust, MUIC_Audiocontrols, MUIC_Audiomixer, NULL
    };
    for (int i = 0; grp_aliases[i]; i++) mw_make(grp_aliases[i], MUIC_Group, 0, passthru_dispatch);
    mui_register_list_classes();
}
