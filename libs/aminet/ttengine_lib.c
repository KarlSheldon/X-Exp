/* Clean-room ttengine.library v7.2 (on-disk Amiga Hunk shared library).
 * Exact public ttengine_lib.fd ABI (17 LVOs: -30..-126).
 * Backed by diskfont.library / graphics.library with scalable glyph fallback.
 * 0 B ROM cost — staged into SYS:Libs/ttengine.library.
 */
#include "aminet_lib_common.h"

#define TT_FontFile        0x6EDA0000UL
#define TT_FontStyle       0x6EDA0001UL
#define TT_FamilyTable     0x6EDA0002UL
#define TT_FontSize        0x6EDA0003UL
#define TT_FontWeight      0x6EDA0004UL
#define TT_FontAscender    0x6EDA0008UL
#define TT_FontDescender   0x6EDA0009UL
#define TT_Antialias       0x6EDA000FUL
#define TT_Encoding        0x6EDA0010UL
#define TT_FontName        0x6EDA0011UL
#define TT_FamilyName      0x6EDA0012UL
#define TT_SubfamilyName   0x6EDA0013UL
#define TT_Transparency    0x6EDA0014UL
#define TT_Foreground      0x6EDA0018UL
#define TT_Background      0x6EDA0019UL
#define TT_FontMaxTop      0x6EDA001EUL
#define TT_FontMaxBottom   0x6EDA001FUL
#define TT_FontDesignHeight 0x6EDA0020UL
#define TT_FontRealAscender 0x6EDA0021UL
#define TT_FontRealDescender 0x6EDA0022UL
#define TT_FontFixedWidth  0x6EDA0026UL
#define TT_FontHeight      0x6EDA0027UL
#define TT_FontWidth       0x6EDA0028UL

struct TT_Pixmap {
    ULONG  ttp_Size;
    ULONG  ttp_Width;
    ULONG  ttp_Height;
    UBYTE *ttp_Data;
};

struct tt_TextExtent {
    UWORD te_Width;
    UWORD te_Height;
    WORD  te_MinX;
    WORD  te_MinY;
    WORD  te_MaxX;
    WORD  te_MaxY;
};

typedef struct {
    char  name[64];
    char  family[48];
    ULONG size;
    ULONG style;
    ULONG weight;
    ULONG antialias;
    ULONG encoding;
    ULONG fg;
    ULONG bg;
    APTR  disk_font;
} tt_font_t;

typedef struct {
    APTR  rp;
    tt_font_t *font;
} tt_rp_state_t;

struct tt_TextAttr {
    STRPTR ta_Name;
    UWORD  ta_YSize;
    UBYTE  ta_Style;
    UBYTE  ta_Flags;
};

static struct Library *g_gfx = NULL;
static struct Library *g_df  = NULL;
static tt_rp_state_t g_rp_states[8];
static char *g_families[4] = { "topaz", "DejaVu Sans", "Liberation Mono", NULL };

struct Library *tte_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 7;
    lib->lib_Revision = 2;
    g_gfx = am_OpenLibrary("graphics.library", 36);
    g_df  = am_OpenLibrary("diskfont.library", 36);
    memset(g_rp_states, 0, sizeof(g_rp_states));
    return lib;
}

static tt_font_t *tte_get_rp_font(APTR rp) {
    for (int i = 0; i < 8; i++) if (g_rp_states[i].rp == rp) return g_rp_states[i].font;
    return NULL;
}

APTR c_TT_OpenFontA(const struct TagItem *tags) {
    tt_font_t *f = (tt_font_t *)am_AllocMem(sizeof(*f), MEMF_PUBLIC | MEMF_CLEAR);
    if (!f) return NULL;
    CONST_STRPTR fn = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, TT_FontFile, 0);
    CONST_STRPTR *ft = (CONST_STRPTR *)(uintptr_t)am_tag_get(tags, TT_FamilyTable, 0);
    f->size = am_tag_get(tags, TT_FontSize, 12);
    if (f->size < 4) f->size = 4;
    if (f->size > 128) f->size = 128;
    f->style = am_tag_get(tags, TT_FontStyle, 0);
    f->weight = am_tag_get(tags, TT_FontWeight, 400);
    f->antialias = am_tag_get(tags, TT_Antialias, 0);
    f->encoding = am_tag_get(tags, TT_Encoding, 4);
    f->fg = 0xFFFFFFFFUL;
    f->bg = 0xFFFFFFFFUL;
    if (fn && fn[0]) am_strncpy(f->name, fn, sizeof(f->name));
    else if (ft && ft[0]) am_strncpy(f->name, ft[0], sizeof(f->name));
    else am_strcpy(f->name, "topaz.font");
    am_strncpy(f->family, f->name, sizeof(f->family));
    if (g_df) {
        struct tt_TextAttr ta;
        ta.ta_Name = "topaz.font";
        ta.ta_YSize = 8;
        ta.ta_Style = (UBYTE)(f->style ? 1 : 0);
        ta.ta_Flags = 0;
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)&ta;
        f->disk_font = (APTR)(uintptr_t)__amiga_lvo_call(g_df, -30 /* OpenDiskFont */, &r);
    }
    return f;
}

LONG c_TT_SetFont(APTR rp, tt_font_t *font) {
    if (!rp) return FALSE;
    int free_i = -1;
    for (int i = 0; i < 8; i++) {
        if (g_rp_states[i].rp == rp) { g_rp_states[i].font = font; free_i = i; break; }
        if (!g_rp_states[i].rp && free_i < 0) free_i = i;
    }
    if (free_i >= 0) { g_rp_states[free_i].rp = rp; g_rp_states[free_i].font = font; }
    if (g_gfx && font && font->disk_font) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)rp;
        r.a[0] = (ULONG)(uintptr_t)font->disk_font;
        (void)__amiga_lvo_call(g_gfx, -66 /* SetFont */, &r);
    }
    return TRUE;
}

void c_TT_CloseFont(tt_font_t *font) {
    if (!font) return;
    for (int i = 0; i < 8; i++) if (g_rp_states[i].font == font) g_rp_states[i].font = NULL;
    if (g_gfx && font->disk_font) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)font->disk_font;
        (void)__amiga_lvo_call(g_gfx, -78 /* CloseFont */, &r);
    }
    am_FreeMem(font, sizeof(*font));
}

void c_TT_Text(APTR rp, CONST_STRPTR str, ULONG count) {
    if (!g_gfx || !rp || !str) return;
    if (count == 0xFFFFFFFFUL) count = am_strlen(str);
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp;
    r.a[0] = (ULONG)(uintptr_t)str;
    r.d[0] = count;
    (void)__amiga_lvo_call(g_gfx, -60 /* Text */, &r);
}

ULONG c_TT_SetAttrsA(APTR rp, const struct TagItem *tags) {
    tt_font_t *f = tte_get_rp_font(rp);
    if (!f || !tags) return 0;
    ULONG n = 0;
    int guard = 0;
    const struct TagItem *t = tags;
    while (t && guard++ < 256) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += (LONG)t->ti_Data + 1; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == TT_Antialias) { f->antialias = t->ti_Data; n++; }
        else if (t->ti_Tag == TT_Encoding) { f->encoding = t->ti_Data; n++; }
        else if (t->ti_Tag == TT_Foreground) { f->fg = t->ti_Data; n++; }
        else if (t->ti_Tag == TT_Background) { f->bg = t->ti_Data; n++; }
        t++;
    }
    return n;
}

ULONG c_TT_GetAttrsA(APTR rp, const struct TagItem *tags) {
    tt_font_t *f = tte_get_rp_font(rp);
    if (!tags) return 0;
    ULONG sz = f ? f->size : 12;
    ULONG asc = (sz * 3) / 4;
    ULONG desc = sz - asc;
    ULONG n = 0;
    int guard = 0;
    const struct TagItem *t = tags;
    while (t && guard++ < 256) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += (LONG)t->ti_Data + 1; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        ULONG *out = (ULONG *)(uintptr_t)t->ti_Data;
        if (out) {
            switch (t->ti_Tag) {
                case TT_FontSize: *out = sz; n++; break;
                case TT_FontAscender:
                case TT_FontRealAscender:
                case TT_FontMaxTop: *out = asc; n++; break;
                case TT_FontDescender:
                case TT_FontRealDescender:
                case TT_FontMaxBottom: *out = desc; n++; break;
                case TT_FontDesignHeight:
                case TT_FontHeight: *out = sz; n++; break;
                case TT_FontWidth: *out = (sz * 6) / 10; n++; break;
                case TT_FontName: *out = (ULONG)(uintptr_t)(f ? f->name : "topaz.font"); n++; break;
                case TT_FamilyName: *out = (ULONG)(uintptr_t)(f ? f->family : "topaz"); n++; break;
                case TT_SubfamilyName: *out = (ULONG)(uintptr_t)"Regular"; n++; break;
                case TT_FontFixedWidth: *out = 1; n++; break;
                case TT_Antialias: *out = f ? f->antialias : 0; n++; break;
                case TT_Encoding: *out = f ? f->encoding : 4; n++; break;
                default: break;
            }
        }
        t++;
    }
    return n;
}

ULONG c_TT_TextLength(APTR rp, CONST_STRPTR str, ULONG count) {
    if (!str) return 0;
    if (count == 0xFFFFFFFFUL) count = am_strlen(str);
    tt_font_t *f = tte_get_rp_font(rp);
    ULONG cw = f ? ((f->size * 6U + 5U) / 10U) : 8U;
    if (cw < 4) cw = 4;
    return count * cw;
}

void c_TT_TextExtent(APTR rp, CONST_STRPTR str, LONG count, struct tt_TextExtent *te) {
    if (!te) return;
    if (count < 0 && str) count = (LONG)am_strlen(str);
    if (count < 0) count = 0;
    tt_font_t *f = tte_get_rp_font(rp);
    ULONG sz = f ? f->size : 12U;
    ULONG w = c_TT_TextLength(rp, str, (ULONG)count);
    te->te_Width = (UWORD)w;
    te->te_Height = (UWORD)sz;
    te->te_MinX = 0;
    te->te_MinY = (WORD)-((LONG)(sz * 3) / 4);
    te->te_MaxX = (WORD)(w ? (w - 1) : 0);
    te->te_MaxY = (WORD)(sz - ((sz * 3) / 4));
}

ULONG c_TT_TextFit(APTR rp, CONST_STRPTR str, ULONG count, struct tt_TextExtent *te,
                   struct tt_TextExtent *tec, LONG dir, ULONG cwidth, ULONG cheight) {
    (void)tec; (void)dir; (void)cheight;
    if (!str) return 0;
    if (count == 0xFFFFFFFFUL) count = am_strlen(str);
    tt_font_t *f = tte_get_rp_font(rp);
    ULONG cw = f ? ((f->size * 6U + 5U) / 10U) : 8U;
    if (cw < 4) cw = 4;
    ULONG fit = cwidth / cw;
    if (fit > count) fit = count;
    if (te) c_TT_TextExtent(rp, str, (LONG)fit, te);
    return fit;
}

struct TT_Pixmap *c_TT_GetPixmapA(tt_font_t *font, CONST_STRPTR str, ULONG count, const struct TagItem *tags) {
    (void)tags;
    if (!str) return NULL;
    if (count == 0xFFFFFFFFUL) count = am_strlen(str);
    ULONG h = font ? font->size : 12U;
    ULONG cw = (h * 6U + 5U) / 10U;
    if (cw < 4) cw = 4;
    ULONG w = count ? (count * cw) : 1U;
    ULONG dsz = w * h;
    struct TT_Pixmap *pm = (struct TT_Pixmap *)am_AllocMem(sizeof(*pm), MEMF_PUBLIC | MEMF_CLEAR);
    UBYTE *data = (UBYTE *)am_AllocMem(dsz, MEMF_PUBLIC | MEMF_CLEAR);
    if (!pm || !data) {
        if (pm) am_FreeMem(pm, sizeof(*pm));
        if (data) am_FreeMem(data, dsz);
        return NULL;
    }
    for (ULONG i = 0; i < count; i++) {
        if (str[i] == ' ') continue;
        ULONG ox = i * cw;
        for (ULONG y = 1; y + 1 < h; y++) {
            for (ULONG x = 1; x + 1 < cw; x++) {
                if (x == 1 || y == 1 || y + 2 == h) data[y * w + ox + x] = 220;
            }
        }
    }
    pm->ttp_Size = sizeof(*pm);
    pm->ttp_Width = w;
    pm->ttp_Height = h;
    pm->ttp_Data = data;
    return pm;
}

void c_TT_FreePixmap(struct TT_Pixmap *pm) {
    if (!pm) return;
    if (pm->ttp_Data && pm->ttp_Width && pm->ttp_Height) {
        am_FreeMem(pm->ttp_Data, pm->ttp_Width * pm->ttp_Height);
    }
    am_FreeMem(pm, sizeof(*pm));
}

void c_TT_DoneRastPort(APTR rp) {
    for (int i = 0; i < 8; i++) if (g_rp_states[i].rp == rp) { g_rp_states[i].rp = NULL; g_rp_states[i].font = NULL; }
}

typedef struct {
    struct TagItem tags[3];
    ULONG font_size;
    ULONG font_style;
} tt_req_t;

APTR c_TT_AllocRequest(void) { return am_AllocMem(sizeof(tt_req_t), MEMF_PUBLIC | MEMF_CLEAR); }
APTR c_TT_RequestA(APTR req_ptr, const struct TagItem *tags) {
    tt_req_t *req = (tt_req_t *)req_ptr;
    if (!req) return NULL;
    req->font_size  = am_tag_get(tags, TT_FontSize, 12);
    req->font_style = am_tag_get(tags, TT_FontStyle, 0);
    req->tags[0].ti_Tag = TT_FontSize;  req->tags[0].ti_Data = req->font_size;
    req->tags[1].ti_Tag = TT_FontStyle; req->tags[1].ti_Data = req->font_style;
    req->tags[2].ti_Tag = TAG_DONE;     req->tags[2].ti_Data = 0;
    return req->tags;
}
void c_TT_FreeRequest(APTR req) { if (req) am_FreeMem(req, sizeof(tt_req_t)); }
STRPTR *c_TT_ObtainFamilyListA(const struct TagItem *tags) { (void)tags; return g_families; }
void c_TT_FreeFamilyList(STRPTR *list) {
    if (!list || list == g_families) return;
    ULONG count = 0;
    while (list[count] && count < 1024U) count++;
    am_FreeMem(list, (count + 1U) * sizeof(STRPTR));
}

AMINET_LIB_BASE_STUBS(tte, tte_init)
LVO_FN1(lvo_tte_open,    c_TT_OpenFontA,        "%a0")
LVO_FN2(lvo_tte_setfont, c_TT_SetFont,          "%a1", "%a0")
LVO_FN1(lvo_tte_close,   c_TT_CloseFont,        "%a0")
LVO_FN3(lvo_tte_text,    c_TT_Text,             "%a1", "%a0", "%d0")
LVO_FN2(lvo_tte_setatt,  c_TT_SetAttrsA,        "%a1", "%a0")
LVO_FN2(lvo_tte_getatt,  c_TT_GetAttrsA,        "%a1", "%a0")
LVO_FN3(lvo_tte_tlen,    c_TT_TextLength,       "%a1", "%a0", "%d0")
LVO_FN4(lvo_tte_textent, c_TT_TextExtent,       "%a1", "%a0", "%d0", "%a2")
LVO_FN8(lvo_tte_tfit,    c_TT_TextFit,          "%a1", "%a0", "%d0", "%a2", "%a3", "%d1", "%d2", "%d3")
LVO_FN4(lvo_tte_getpm,   c_TT_GetPixmapA,       "%a1", "%a2", "%d0", "%a0")
LVO_FN1(lvo_tte_freepm,  c_TT_FreePixmap,       "%a0")
LVO_FN1(lvo_tte_donerp,  c_TT_DoneRastPort,     "%a1")
LVO_FN0(lvo_tte_areq,    c_TT_AllocRequest)
LVO_FN2(lvo_tte_req,     c_TT_RequestA,         "%a0", "%a1")
LVO_FN1(lvo_tte_freq,    c_TT_FreeRequest,      "%a0")
LVO_FN1(lvo_tte_oflist,  c_TT_ObtainFamilyListA,"%a0")
LVO_FN1(lvo_tte_fflist,  c_TT_FreeFamilyList,   "%a0")

static const APTR g_tte_functable[] = {
    (APTR)_tte_open_entry,
    (APTR)_tte_close_entry,
    (APTR)_tte_expunge_entry,
    (APTR)_tte_extfunc_entry,
    (APTR)lvo_tte_open,    /* -30 */
    (APTR)lvo_tte_setfont, /* -36 */
    (APTR)lvo_tte_close,   /* -42 */
    (APTR)lvo_tte_text,    /* -48 */
    (APTR)lvo_tte_setatt,  /* -54 */
    (APTR)lvo_tte_getatt,  /* -60 */
    (APTR)lvo_tte_tlen,    /* -66 */
    (APTR)lvo_tte_textent, /* -72 */
    (APTR)lvo_tte_tfit,    /* -78 */
    (APTR)lvo_tte_getpm,   /* -84 */
    (APTR)lvo_tte_freepm,  /* -90 */
    (APTR)lvo_tte_donerp,  /* -96 */
    (APTR)lvo_tte_areq,    /* -102 */
    (APTR)lvo_tte_req,     /* -108 */
    (APTR)lvo_tte_freq,    /* -114 */
    (APTR)lvo_tte_oflist,  /* -120 */
    (APTR)lvo_tte_fflist,  /* -126 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(tte, "ttengine.library", "ttengine 7.2 (Clean-Room)", 7)
