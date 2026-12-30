/* Clean-room gtlayout.library v47.2 (on-disk Amiga Hunk shared library).
 * Public API per gtlayout_lib.fd (bias 30, 3 reserved slots at -120..-132,
 * resumes at -138 through -294). Backed by intuition.library + gadtools.library.
 * 0 B ROM cost — staged into SYS:Libs/gtlayout.library.
 */
#include "aminet_lib_common.h"

/* Public gtlayout.library tag constants (from gtlayout.h ABI) */
#define LA_Chars         (TAG_USER + 2U)
#define LA_LabelPlace    (TAG_USER + 3U)
#define LA_LabelText     (TAG_USER + 37U)
#define LA_LabelID       (TAG_USER + 38U)
#define LA_ID            (TAG_USER + 39U)
#define LA_Type          (TAG_USER + 40U)
#define LA_Min           (TAG_USER + 23U)
#define LA_Max           (TAG_USER + 24U)
#define LA_BYTE          (TAG_USER + 63U)
#define LA_UBYTE         (TAG_USER + 64U)
#define LA_WORD          (TAG_USER + 65U)
#define LA_UWORD         (TAG_USER + 66U)
#define LA_LONG          (TAG_USER + 67U)
#define LA_ULONG         (TAG_USER + 68U)
#define LA_STRPTR        (TAG_USER + 69U)

#define LAWN_Menu        (TAG_USER + 25U)
#define LAWN_UserPort    (TAG_USER + 47U)
#define LAWN_Left        (TAG_USER + 48U)
#define LAWN_Top         (TAG_USER + 49U)
#define LAWN_Title       (TAG_USER + 92U)
#define LAWN_ExtraWidth  (TAG_USER + 94U)
#define LAWN_ExtraHeight (TAG_USER + 95U)
#define LAWN_IDCMP       (TAG_USER + 96U)
#define LAWN_UserData    (TAG_USER + 169U)
#define LAWN_Show        (TAG_USER + 14002U)
#define LAWN_MenuTemplate (TAG_USER + 14003U)
#define LAWN_MenuTags    (TAG_USER + 14004U)
#define LH_UserData      (TAG_USER + 116U)

/* Gadget kinds */
#define GTL_BUTTON_KIND      1U
#define GTL_CHECKBOX_KIND    2U
#define GTL_INTEGER_KIND     3U
#define GTL_LISTVIEW_KIND    4U
#define GTL_MX_KIND          5U
#define GTL_NUMBER_KIND      6U
#define GTL_CYCLE_KIND       7U
#define GTL_PALETTE_KIND     8U
#define GTL_SCROLLER_KIND    9U
#define GTL_SLIDER_KIND      11U
#define GTL_STRING_KIND      12U
#define GTL_TEXT_KIND        13U
#define GTL_HORIZONTAL_KIND  45U
#define GTL_VERTICAL_KIND    46U
#define GTL_END_KIND         47U
#define GTL_FRAME_KIND       48U
#define GTL_XBAR_KIND        51U
#define GTL_YBAR_KIND        52U
#define GTL_PASSWORD_KIND    53U
#define GTL_GAUGE_KIND       54U
#define GTL_TAPEDECK_KIND    55U
#define GTL_LEVEL_KIND       56U
#define GTL_POPUP_KIND       58U
#define GTL_TAB_KIND         59U

/* Intuition WA_* tags (Amiga NDK intuition/intuition.h: WA_Dummy = TAG_USER + 99) */
#define NDK_WA_DUMMY    (TAG_USER + 99U)
#define WA_Left         (NDK_WA_DUMMY + 0x01U)
#define WA_Top          (NDK_WA_DUMMY + 0x02U)
#define WA_Width        (NDK_WA_DUMMY + 0x03U)
#define WA_Height       (NDK_WA_DUMMY + 0x04U)
#define WA_IDCMP        (NDK_WA_DUMMY + 0x07U)
#define WA_Flags        (NDK_WA_DUMMY + 0x08U)
#define WA_Gadgets      (NDK_WA_DUMMY + 0x09U)
#define WA_Title        (NDK_WA_DUMMY + 0x0BU)
#define WA_ScreenTitle  (NDK_WA_DUMMY + 0x0CU)
#define WA_CustomScreen (NDK_WA_DUMMY + 0x0DU)
#define WA_PubScreen    (NDK_WA_DUMMY + 0x16U)
#define WA_SizeGadget   (NDK_WA_DUMMY + 0x1EU)
#define WA_DragBar      (NDK_WA_DUMMY + 0x1FU)
#define WA_DepthGadget  (NDK_WA_DUMMY + 0x20U)
#define WA_CloseGadget  (NDK_WA_DUMMY + 0x21U)
#define WA_Activate     (NDK_WA_DUMMY + 0x26U)
#define WA_SmartRefresh (NDK_WA_DUMMY + 0x2AU)

#define WFLG_CLOSEGADGET 0x0008U
#define WFLG_DRAGBAR     0x0002U
#define WFLG_DEPTHGADGET 0x0004U
#define WFLG_ACTIVATE    0x1000U
#define WFLG_SMART_REFRESH 0x0000U

#define IDCMP_CLOSEWINDOW 0x00000200UL
#define IDCMP_GADGETUP    0x00000040UL
#define IDCMP_GADGETDOWN  0x00000020UL
#define IDCMP_MENUPICK    0x00000100UL
#define IDCMP_REFRESHWINDOW 0x00000004UL

#define GTL_MAX_ITEMS 64
#define GTL_MAGIC     0x47544C48UL /* 'GTLH' */

typedef struct {
    ULONG  type;
    ULONG  id;
    char   label[64];
    LONG   chars;
    LONG   min_v, max_v;
    LONG   val;
    APTR   gad;
    int    depth;
} gtl_item_t;

/* Public prefix MUST match gtlayout.h LayoutHandle (8 pointers = 32 bytes) */
typedef struct {
    APTR   Screen;          /*  0 */
    APTR   DrawInfo;        /*  4 */
    APTR   Window;          /*  8 */
    APTR   VisualInfo;      /* 12 */
    APTR   AmigaGlyph;      /* 16 */
    APTR   CheckGlyph;      /* 20 */
    APTR   UserData;        /* 24 */
    APTR   Menu;            /* 28 */
    /* Private clean-room fields */
    ULONG  magic;
    int    owns_screen;
    int    owns_window;
    int    group_depth;
    int    item_count;
    APTR   glist;
    APTR   last_gad;
    ULONG  idcmp;
    char   title[96];
    gtl_item_t items[GTL_MAX_ITEMS];
} gtl_handle_t;

static struct Library *g_int_base = NULL;
static struct Library *g_gt_base  = NULL;

struct Library *gtl_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 47;
    lib->lib_Revision = 2;
    g_int_base = am_OpenLibrary("intuition.library", 37);
    g_gt_base  = am_OpenLibrary("gadtools.library", 37);
    return lib;
}

static void gtl_ensure_libs(void) {
    if (!g_int_base) g_int_base = am_OpenLibrary("intuition.library", 37);
    if (!g_gt_base)  g_gt_base  = am_OpenLibrary("gadtools.library", 37);
}

/* Intuition / GadTools LVO wrappers */
static APTR gtl_LockPubScreen(CONST_STRPTR name) {
    gtl_ensure_libs();
    if (!g_int_base) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    return (APTR)__amiga_lvo_call(g_int_base, -510, &r);
}
static void gtl_UnlockPubScreen(CONST_STRPTR name, APTR scr) {
    if (!g_int_base || !scr) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.a[1] = (ULONG)(uintptr_t)scr;
    (void)__amiga_lvo_call(g_int_base, -516, &r);
}
static APTR gtl_GetScreenDrawInfo(APTR scr) {
    if (!g_int_base || !scr) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)scr;
    return (APTR)__amiga_lvo_call(g_int_base, -690, &r);
}
static void gtl_FreeScreenDrawInfo(APTR scr, APTR dri) {
    if (!g_int_base || !scr || !dri) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)scr;
    r.a[1] = (ULONG)(uintptr_t)dri;
    (void)__amiga_lvo_call(g_int_base, -696, &r);
}
static APTR gtl_OpenWindowTagList(APTR nw, const struct TagItem *tags) {
    gtl_ensure_libs();
    if (!g_int_base) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)nw;
    r.a[1] = (ULONG)(uintptr_t)tags;
    return (APTR)__amiga_lvo_call(g_int_base, -606, &r);
}
static void gtl_CloseWindow(APTR win) {
    if (!g_int_base || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    (void)__amiga_lvo_call(g_int_base, -72, &r);
}
static void gtl_SetMenuStrip(APTR win, APTR menu) {
    if (!g_int_base || !win || !menu) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    r.a[1] = (ULONG)(uintptr_t)menu;
    (void)__amiga_lvo_call(g_int_base, -264, &r);
}
static void gtl_ClearMenuStrip(APTR win) {
    if (!g_int_base || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    (void)__amiga_lvo_call(g_int_base, -54, &r);
}
static APTR gtl_GetVisualInfoA(APTR scr, const struct TagItem *tags) {
    gtl_ensure_libs();
    if (!g_gt_base || !scr) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)scr;
    r.a[1] = (ULONG)(uintptr_t)tags;
    return (APTR)__amiga_lvo_call(g_gt_base, -126, &r);
}
static void gtl_FreeVisualInfo(APTR vi) {
    if (!g_gt_base || !vi) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)vi;
    (void)__amiga_lvo_call(g_gt_base, -132, &r);
}
static APTR gtl_CreateContext(APTR *glistptr) {
    gtl_ensure_libs();
    if (!g_gt_base) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)glistptr;
    return (APTR)__amiga_lvo_call(g_gt_base, -114, &r);
}
static void gtl_FreeGadgets(APTR glist) {
    if (!g_gt_base || !glist) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)glist;
    (void)__amiga_lvo_call(g_gt_base, -36, &r);
}
static APTR gtl_CreateGadgetA(ULONG kind, APTR prev, APTR ng, const struct TagItem *tags) {
    if (!g_gt_base || !prev || !ng) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = kind;
    r.a[0] = (ULONG)(uintptr_t)prev;
    r.a[1] = (ULONG)(uintptr_t)ng;
    r.a[2] = (ULONG)(uintptr_t)tags;
    return (APTR)__amiga_lvo_call(g_gt_base, -30, &r);
}
static APTR gtl_CreateMenusA(APTR nm, const struct TagItem *tags) {
    gtl_ensure_libs();
    if (!g_gt_base || !nm) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)nm;
    r.a[1] = (ULONG)(uintptr_t)tags;
    return (APTR)__amiga_lvo_call(g_gt_base, -48, &r);
}
static LONG gtl_LayoutMenusA(APTR menu, APTR vi, const struct TagItem *tags) {
    if (!g_gt_base || !menu || !vi) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)menu;
    r.a[1] = (ULONG)(uintptr_t)vi;
    r.a[2] = (ULONG)(uintptr_t)tags;
    return (LONG)__amiga_lvo_call(g_gt_base, -66, &r);
}
static void gtl_FreeMenus(APTR menu) {
    if (!g_gt_base || !menu) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)menu;
    (void)__amiga_lvo_call(g_gt_base, -54, &r);
}
static APTR gtl_GT_GetIMsg(APTR port) {
    if (!g_gt_base || !port) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)port;
    return (APTR)__amiga_lvo_call(g_gt_base, -72, &r);
}
static void gtl_GT_ReplyIMsg(APTR msg) {
    if (!g_gt_base || !msg) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)msg;
    (void)__amiga_lvo_call(g_gt_base, -78, &r);
}
static void gtl_GT_RefreshWindow(APTR win, APTR req) {
    if (!g_gt_base || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    r.a[1] = (ULONG)(uintptr_t)req;
    (void)__amiga_lvo_call(g_gt_base, -84, &r);
}
static void gtl_GT_BeginRefresh(APTR win) {
    if (!g_gt_base || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    (void)__amiga_lvo_call(g_gt_base, -90, &r);
}
static void gtl_GT_EndRefresh(APTR win, LONG complete) {
    if (!g_gt_base || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    r.d[0] = (ULONG)complete;
    (void)__amiga_lvo_call(g_gt_base, -96, &r);
}

/* ==================== Core Clean-Room gtlayout Implementation ==================== */

static gtl_handle_t *gtl_alloc_handle(APTR scr, const struct TagItem *tags) {
    gtl_handle_t *h = (gtl_handle_t *)am_AllocMem(sizeof(gtl_handle_t), MEMF_PUBLIC | MEMF_CLEAR);
    if (!h) return NULL;
    h->magic = GTL_MAGIC;
    if (scr) {
        h->Screen = scr;
        h->owns_screen = 0;
    } else {
        h->Screen = gtl_LockPubScreen(NULL);
        h->owns_screen = (h->Screen != NULL);
    }
    if (h->Screen) {
        h->DrawInfo = gtl_GetScreenDrawInfo(h->Screen);
        h->VisualInfo = gtl_GetVisualInfoA(h->Screen, NULL);
    }
    h->UserData = (APTR)(uintptr_t)am_tag_get(tags, LH_UserData, 0);
    h->idcmp = IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MENUPICK | IDCMP_REFRESHWINDOW;
    return h;
}

void c_LT_DeleteHandle(gtl_handle_t *h) {
    if (!h || h->magic != GTL_MAGIC) return;
    if (h->Window && h->owns_window) {
        if (h->Menu) gtl_ClearMenuStrip(h->Window);
        gtl_CloseWindow(h->Window);
        h->Window = NULL;
    }
    if (h->Menu) { gtl_FreeMenus(h->Menu); h->Menu = NULL; }
    if (h->glist) { gtl_FreeGadgets(h->glist); h->glist = NULL; }
    if (h->VisualInfo) { gtl_FreeVisualInfo(h->VisualInfo); h->VisualInfo = NULL; }
    if (h->Screen && h->DrawInfo) { gtl_FreeScreenDrawInfo(h->Screen, h->DrawInfo); h->DrawInfo = NULL; }
    if (h->Screen && h->owns_screen) { gtl_UnlockPubScreen(NULL, h->Screen); h->Screen = NULL; }
    h->magic = 0;
    am_FreeMem(h, sizeof(gtl_handle_t));
}

APTR c_LT_CreateHandle(APTR scr, APTR font) {
    (void)font;
    return gtl_alloc_handle(scr, NULL);
}

APTR c_LT_CreateHandleTagList(APTR scr, const struct TagItem *tags) {
    return gtl_alloc_handle(scr, tags);
}

LONG c_LT_LevelWidth(gtl_handle_t *h, CONST_STRPTR fmt, APTR disp, LONG mn, LONG mx, LONG *maxW, LONG *maxL, LONG full) {
    (void)h; (void)fmt; (void)disp; (void)mn; (void)mx; (void)full;
    if (maxW) *maxW = 48;
    if (maxL) *maxL = 6;
    return 48;
}

LONG c_LT_NewLevelWidth(gtl_handle_t *h, CONST_STRPTR fmt, APTR disp, LONG mn, LONG mx, LONG *maxW, LONG *maxL, LONG full) {
    return c_LT_LevelWidth(h, fmt, disp, mn, mx, maxW, maxL, full);
}

void c_LT_BeginRefresh(gtl_handle_t *h) {
    if (h && h->Window) gtl_GT_BeginRefresh(h->Window);
}

void c_LT_EndRefresh(gtl_handle_t *h, LONG complete) {
    if (h && h->Window) gtl_GT_EndRefresh(h->Window, complete);
}

void c_LT_AddA(gtl_handle_t *h, ULONG type, ULONG label, ULONG id, const struct TagItem *tags) {
    if (!h || h->magic != GTL_MAGIC) return;
    if (type == GTL_END_KIND) {
        if (h->group_depth > 0) h->group_depth--;
        return;
    }
    if (type == GTL_HORIZONTAL_KIND || type == GTL_VERTICAL_KIND) {
        h->group_depth++;
        return;
    }
    if (h->item_count >= GTL_MAX_ITEMS) return;
    gtl_item_t *it = &h->items[h->item_count++];
    memset(it, 0, sizeof(*it));
    it->type = type;
    it->id = id ? id : am_tag_get(tags, LA_ID, (ULONG)h->item_count);
    const char *lbl = label ? (const char *)(uintptr_t)label : (const char *)(uintptr_t)am_tag_get(tags, LA_LabelText, 0);
    if (lbl) am_strncpy(it->label, lbl, sizeof(it->label) - 1);
    it->chars = (LONG)am_tag_get(tags, LA_Chars, 12);
    it->min_v = (LONG)am_tag_get(tags, LA_Min, 0);
    it->max_v = (LONG)am_tag_get(tags, LA_Max, 100);
    it->depth = h->group_depth;
}

void c_LT_NewA(gtl_handle_t *h, const struct TagItem *tags) {
    if (!h || !tags) return;
    ULONG type = am_tag_get(tags, LA_Type, 0);
    ULONG lbl  = am_tag_get(tags, LA_LabelText, 0);
    ULONG id   = am_tag_get(tags, LA_ID, 0);
    c_LT_AddA(h, type, lbl, id, tags);
}

void c_LT_EndGroup(gtl_handle_t *h) {
    if (h && h->group_depth > 0) h->group_depth--;
}

LONG c_LT_GetAttributesA(gtl_handle_t *h, LONG id, const struct TagItem *tags) {
    (void)tags;
    if (!h || h->magic != GTL_MAGIC) return 0;
    for (int i = 0; i < h->item_count; i++) {
        if ((LONG)h->items[i].id == id) return h->items[i].val;
    }
    return 0;
}

void c_LT_SetAttributesA(gtl_handle_t *h, LONG id, const struct TagItem *tags) {
    (void)tags;
    if (!h || h->magic != GTL_MAGIC) return;
    for (int i = 0; i < h->item_count; i++) {
        if ((LONG)h->items[i].id == id) {
            if (tags) {
                const struct TagItem *t = tags;
                while (t->ti_Tag != TAG_DONE) {
                    if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
                    if (t->ti_Tag == TAG_SKIP) { t += (1 + t->ti_Data); continue; }
                    if (t->ti_Tag != TAG_IGNORE && t->ti_Tag >= TAG_USER) {
                        h->items[i].val = (LONG)t->ti_Data;
                    }
                    t++;
                }
            }
            return;
        }
    }
}

/* Minimal NDK struct NewGadget (30 bytes on m68k) */
struct gtl_NewGadget {
    WORD  ng_LeftEdge, ng_TopEdge, ng_Width, ng_Height;
    UBYTE *ng_GadgetText;
    APTR  ng_TextAttr;
    UWORD ng_GadgetID;
    ULONG ng_Flags;
    APTR  ng_VisualInfo;
    APTR  ng_UserData;
};

static APTR gtl_build_window(gtl_handle_t *h, CONST_STRPTR title, LONG extraW, LONG extraH, ULONG idcmp, const struct TagItem *tags) {
    if (!h || h->magic != GTL_MAGIC) return NULL;
    if (h->Window) return h->Window;
    if (title && title[0]) am_strncpy(h->title, title, sizeof(h->title) - 1);
    const char *tt = (const char *)(uintptr_t)am_tag_get(tags, LAWN_Title, 0);
    if (tt && tt[0]) am_strncpy(h->title, tt, sizeof(h->title) - 1);
    if (idcmp) h->idcmp |= idcmp;
    ULONG tag_idcmp = am_tag_get(tags, LAWN_IDCMP, 0);
    if (tag_idcmp) h->idcmp |= tag_idcmp;
    APTR ud = (APTR)(uintptr_t)am_tag_get(tags, LAWN_UserData, 0);
    if (ud) h->UserData = ud;

    /* Create simple vertical stack of GadTools gadgets for declared items */
    WORD y = 26;
    WORD win_w = (WORD)(320 + extraW);
    if (win_w < 260) win_w = 260;
    if (win_w > 640) win_w = 640;

    APTR prev = gtl_CreateContext(&h->glist);
    struct TagItem empty_tag = { TAG_DONE, 0 };
    for (int i = 0; i < h->item_count && prev; i++) {
        gtl_item_t *it = &h->items[i];
        if (it->type == GTL_BUTTON_KIND || it->type == GTL_CHECKBOX_KIND ||
            it->type == GTL_INTEGER_KIND || it->type == GTL_STRING_KIND ||
            it->type == GTL_CYCLE_KIND || it->type == GTL_SLIDER_KIND ||
            it->type == GTL_TEXT_KIND || it->type == GTL_NUMBER_KIND) {
            struct gtl_NewGadget ng;
            memset(&ng, 0, sizeof(ng));
            ng.ng_LeftEdge = 16;
            ng.ng_TopEdge = y;
            ng.ng_Width = (WORD)(it->type == GTL_CHECKBOX_KIND ? 26 : (win_w - 32));
            ng.ng_Height = 18;
            ng.ng_GadgetText = (UBYTE *)(it->label[0] ? it->label : NULL);
            ng.ng_GadgetID = (UWORD)it->id;
            ng.ng_VisualInfo = h->VisualInfo;
            APTR g = gtl_CreateGadgetA(it->type, prev, &ng, &empty_tag);
            if (g) { it->gad = g; prev = g; y = (WORD)(y + 24); }
        }
    }
    h->last_gad = prev;
    WORD win_h = (WORD)(y + 20 + extraH);
    if (win_h < 120) win_h = 120;
    if (win_h > 480) win_h = 480;

    LONG wx = (LONG)am_tag_get(tags, LAWN_Left, 64);
    LONG wy = (LONG)am_tag_get(tags, LAWN_Top, 40);
    struct TagItem wtags[14];
    int ti = 0;
    wtags[ti].ti_Tag = WA_Left;        wtags[ti++].ti_Data = (ULONG)wx;
    wtags[ti].ti_Tag = WA_Top;         wtags[ti++].ti_Data = (ULONG)wy;
    wtags[ti].ti_Tag = WA_Width;       wtags[ti++].ti_Data = (ULONG)win_w;
    wtags[ti].ti_Tag = WA_Height;      wtags[ti++].ti_Data = (ULONG)win_h;
    wtags[ti].ti_Tag = WA_IDCMP;       wtags[ti++].ti_Data = h->idcmp;
    wtags[ti].ti_Tag = WA_Title;       wtags[ti++].ti_Data = (ULONG)(uintptr_t)(h->title[0] ? h->title : "GTLayout");
    wtags[ti].ti_Tag = WA_CloseGadget; wtags[ti++].ti_Data = TRUE;
    wtags[ti].ti_Tag = WA_DragBar;     wtags[ti++].ti_Data = TRUE;
    wtags[ti].ti_Tag = WA_DepthGadget; wtags[ti++].ti_Data = TRUE;
    wtags[ti].ti_Tag = WA_Activate;    wtags[ti++].ti_Data = TRUE;
    if (h->glist) {
        wtags[ti].ti_Tag = WA_Gadgets; wtags[ti++].ti_Data = (ULONG)(uintptr_t)h->glist;
    }
    if (h->Screen) {
        wtags[ti].ti_Tag = WA_PubScreen; wtags[ti++].ti_Data = (ULONG)(uintptr_t)h->Screen;
    }
    wtags[ti].ti_Tag = TAG_DONE; wtags[ti++].ti_Data = 0;

    h->Window = gtl_OpenWindowTagList(NULL, wtags);
    if (h->Window) {
        h->owns_window = 1;
        /* Window->UserData is at offset 120 on m68k */
        *(APTR *)((UBYTE *)h->Window + 120) = h->UserData;
        APTR menu = (APTR)(uintptr_t)am_tag_get(tags, LAWN_Menu, 0);
        if (!menu) menu = h->Menu;
        if (menu) gtl_SetMenuStrip(h->Window, menu);
        if (h->glist) gtl_GT_RefreshWindow(h->Window, NULL);
    }
    return h->Window;
}

APTR c_LT_LayoutA(gtl_handle_t *h, CONST_STRPTR title, APTR bounds, LONG exW, LONG exH, ULONG idcmp, LONG align, const struct TagItem *tags) {
    (void)bounds; (void)align;
    return gtl_build_window(h, title, exW, exH, idcmp, tags);
}

APTR c_LT_BuildA(gtl_handle_t *h, const struct TagItem *tags) {
    LONG ew = (LONG)am_tag_get(tags, LAWN_ExtraWidth, 0);
    LONG eh = (LONG)am_tag_get(tags, LAWN_ExtraHeight, 0);
    return gtl_build_window(h, NULL, ew, eh, 0, tags);
}

LONG c_LT_Rebuild(gtl_handle_t *h, APTR bounds, LONG exW, LONG exH, LONG clear) {
    (void)bounds; (void)exW; (void)exH; (void)clear;
    if (h && h->Window) { gtl_GT_RefreshWindow(h->Window, NULL); return 1; }
    return 0;
}

LONG c_LT_RebuildTagList(gtl_handle_t *h, LONG clear, const struct TagItem *tags) {
    (void)clear; (void)tags;
    if (h && h->Window) { gtl_GT_RefreshWindow(h->Window, NULL); return 1; }
    return 0;
}

APTR c_LT_LayoutMenusA(gtl_handle_t *h, APTR nm, const struct TagItem *tags) {
    if (!h || !nm) return NULL;
    APTR menu = gtl_CreateMenusA(nm, tags);
    if (menu && h->VisualInfo) {
        (void)gtl_LayoutMenusA(menu, h->VisualInfo, tags);
    }
    h->Menu = menu;
    return menu;
}

void c_LT_HandleInput(gtl_handle_t *h, ULONG qual, ULONG *mclass, UWORD *mcode, APTR *mgad) {
    (void)qual;
    if (!h || h->magic != GTL_MAGIC || !mclass || !mgad || !*mgad) return;
    ULONG cls = *mclass;
    if (cls != IDCMP_GADGETUP && cls != IDCMP_GADGETDOWN) return;
    UWORD gid = *(UWORD *)((UBYTE *)(*mgad) + 38); /* Gadget.GadgetID */
    for (int i = 0; i < h->item_count; i++) {
        gtl_item_t *it = &h->items[i];
        if (it->gad == *mgad || (it->id && it->id == gid)) {
            if (it->type == GTL_CHECKBOX_KIND) {
                it->val = it->val ? 0 : 1;
            } else if (mcode) {
                it->val = (LONG)*mcode;
            }
            break;
        }
    }
}

LONG c_LT_LabelWidth(gtl_handle_t *h, CONST_STRPTR label) {
    (void)h;
    if (!label) return 0;
    return (LONG)(am_strlen(label) * 8);
}

LONG c_LT_LabelChars(gtl_handle_t *h, CONST_STRPTR label) {
    (void)h;
    if (!label) return 0;
    return (LONG)am_strlen(label);
}

/* Window busy-lock registry */
#define GTL_MAX_WLOCKS 16
typedef struct { APTR win; LONG count; } gtl_wlock_t;
static gtl_wlock_t g_gtl_wlocks[GTL_MAX_WLOCKS];

static void gtl_set_busy(APTR win, BOOL busy) {
    gtl_ensure_libs();
    if (!g_int_base || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    if (busy) {
        struct TagItem btags[2] = { { NDK_WA_DUMMY + 0x33U /* WA_BusyPointer */, TRUE }, { TAG_DONE, 0 } };
        r.a[0] = (ULONG)(uintptr_t)win;
        r.a[1] = (ULONG)(uintptr_t)btags;
        (void)__amiga_lvo_call(g_int_base, -816 /* SetWindowPointerA */, &r);
    } else {
        r.a[0] = (ULONG)(uintptr_t)win;
        (void)__amiga_lvo_call(g_int_base, -60 /* ClearPointer */, &r);
    }
}

void c_LT_LockWindow(APTR win) {
    if (!win) return;
    int free_i = -1;
    for (int i = 0; i < GTL_MAX_WLOCKS; i++) {
        if (g_gtl_wlocks[i].win == win) { g_gtl_wlocks[i].count++; return; }
        if (!g_gtl_wlocks[i].win && free_i < 0) free_i = i;
    }
    if (free_i >= 0) {
        g_gtl_wlocks[free_i].win = win;
        g_gtl_wlocks[free_i].count = 1;
        gtl_set_busy(win, TRUE);
    }
}

void c_LT_UnlockWindow(APTR win) {
    if (!win) return;
    for (int i = 0; i < GTL_MAX_WLOCKS; i++) {
        if (g_gtl_wlocks[i].win == win) {
            g_gtl_wlocks[i].count--;
            if (g_gtl_wlocks[i].count <= 0) {
                g_gtl_wlocks[i].win = NULL;
                g_gtl_wlocks[i].count = 0;
                gtl_set_busy(win, FALSE);
            }
            return;
        }
    }
}

void c_LT_DeleteWindowLock(APTR win) {
    if (!win) return;
    for (int i = 0; i < GTL_MAX_WLOCKS; i++) {
        if (g_gtl_wlocks[i].win == win) {
            g_gtl_wlocks[i].win = NULL;
            g_gtl_wlocks[i].count = 0;
            gtl_set_busy(win, FALSE);
            return;
        }
    }
}

void c_LT_ShowWindow(gtl_handle_t *h, APTR active_ptr) {
    gtl_ensure_libs();
    if (!h || h->magic != GTL_MAGIC || !h->Window || !g_int_base) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)h->Window;
    (void)__amiga_lvo_call(g_int_base, -312 /* WindowToFront */, &r);
    if (active_ptr) {
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)h->Window;
        (void)__amiga_lvo_call(g_int_base, -450 /* ActivateWindow */, &r);
    }
}

void c_LT_Activate(gtl_handle_t *h, LONG id) {
    gtl_ensure_libs();
    if (!h || h->magic != GTL_MAGIC || !h->Window || !g_int_base) return;
    for (int i = 0; i < h->item_count; i++) {
        if ((LONG)h->items[i].id == id && h->items[i].gad) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)h->items[i].gad;
            r.a[1] = (ULONG)(uintptr_t)h->Window;
            r.a[2] = 0;
            (void)__amiga_lvo_call(g_int_base, -462 /* ActivateGadget */, &r);
            return;
        }
    }
}

LONG c_LT_PressButton(gtl_handle_t *h, LONG id) {
    if (!h || h->magic != GTL_MAGIC) return 0;
    for (int i = 0; i < h->item_count; i++) {
        if ((LONG)h->items[i].id == id && h->items[i].type == GTL_BUTTON_KIND) {
            if (h->Window) gtl_GT_RefreshWindow(h->Window, NULL);
            return 1;
        }
    }
    return 0;
}

void c_LT_UpdateStrings(gtl_handle_t *h) {
    if (h && h->magic == GTL_MAGIC && h->Window) gtl_GT_RefreshWindow(h->Window, NULL);
}

ULONG c_LT_GetCode(ULONG qual, ULONG mclass, ULONG mcode, APTR mgad) {
    (void)qual; (void)mclass; (void)mgad;
    return mcode;
}
APTR c_LT_GetIMsg(gtl_handle_t *h) {
    if (!h || !h->Window) return NULL;
    /* Window->UserPort is at offset 86 on m68k */
    APTR port = *(APTR *)((UBYTE *)h->Window + 86);
    return gtl_GT_GetIMsg(port);
}
void c_LT_ReplyIMsg(APTR msg) { gtl_GT_ReplyIMsg(msg); }

/* TagList-based menu descriptor chain (distinguished by GTL_MENU_MAGIC) */
#define GTL_MENU_MAGIC  0x47544D4EUL /* 'GTMN' */
#define GTL_MN_CHECKED  0x01U
#define GTL_MN_DISABLED 0x02U
#define GTL_MN_CHECKIT  0x04U
#define GTL_MN_TITLE    0x08U

#define LAMN_TitleText_A   (TAG_USER + 100U)
#define LAMN_ItemText_A    (TAG_USER + 101U)
#define LAMN_KeyText_A     (TAG_USER + 102U)
#define LAMN_ItemID_A      (TAG_USER + 103U)
#define LAMN_Checked_A     (TAG_USER + 104U)
#define LAMN_Disabled_A    (TAG_USER + 105U)
#define LAMN_CheckIt_A     (TAG_USER + 106U)
#define LAMN_TitleText_B   (TAG_USER + 17000U)
#define LAMN_ItemText_B    (TAG_USER + 17003U)
#define LAMN_CommandText_B (TAG_USER + 17004U)
#define LAMN_ItemID_B      (TAG_USER + 17009U)

typedef struct gtl_menu_entry {
    ULONG magic;
    ULONG id;
    ULONG flags;
    UBYTE key;
    UBYTE pad[3];
    char  label[48];
    struct gtl_menu_entry *next;
} gtl_menu_entry_t;

void c_LT_DisposeMenu(APTR menu) {
    if (!menu) return;
    gtl_menu_entry_t *e = (gtl_menu_entry_t *)menu;
    if (e->magic == GTL_MENU_MAGIC) {
        while (e) {
            gtl_menu_entry_t *nx = e->next;
            am_FreeMem(e, sizeof(*e));
            e = nx;
        }
        return;
    }
    gtl_FreeMenus(menu);
}
APTR c_LT_NewMenuTemplate(APTR scr, APTR ta, APTR ag, APTR cg, ULONG err, APTR nm) {
    (void)scr; (void)ta; (void)ag; (void)cg; (void)err;
    return gtl_CreateMenusA(nm, NULL);
}
APTR c_LT_NewMenuTagList(const struct TagItem *tags) {
    if (!tags) return NULL;
    gtl_menu_entry_t *head = NULL, *tail = NULL, *cur = NULL;
    const struct TagItem *t = tags;
    int guard = 0;
    while (t && guard++ < 256) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += (LONG)t->ti_Data + 1; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == LAMN_TitleText_A || t->ti_Tag == LAMN_TitleText_B ||
            t->ti_Tag == LAMN_ItemText_A || t->ti_Tag == LAMN_ItemText_B) {
            gtl_menu_entry_t *ne = (gtl_menu_entry_t *)am_AllocMem(sizeof(*ne), MEMF_PUBLIC | MEMF_CLEAR);
            if (!ne) break;
            ne->magic = GTL_MENU_MAGIC;
            if (t->ti_Tag == LAMN_TitleText_A || t->ti_Tag == LAMN_TitleText_B) ne->flags |= GTL_MN_TITLE;
            const char *txt = (const char *)(uintptr_t)t->ti_Data;
            if (txt) am_strncpy(ne->label, txt, sizeof(ne->label) - 1);
            if (!head) head = ne;
            else tail->next = ne;
            tail = cur = ne;
        } else if (cur) {
            if (t->ti_Tag == LAMN_ItemID_A || t->ti_Tag == LAMN_ItemID_B) cur->id = t->ti_Data;
            else if (t->ti_Tag == LAMN_KeyText_A || t->ti_Tag == LAMN_CommandText_B) {
                const char *ks = (const char *)(uintptr_t)t->ti_Data;
                if (ks && ks[0]) cur->key = (UBYTE)ks[0];
            } else if (t->ti_Tag == LAMN_CheckIt_A) {
                if (t->ti_Data) cur->flags |= GTL_MN_CHECKIT;
                else cur->flags &= ~GTL_MN_CHECKIT;
            } else if (t->ti_Tag == LAMN_Checked_A) {
                if (t->ti_Data) cur->flags |= GTL_MN_CHECKED;
                else cur->flags &= ~GTL_MN_CHECKED;
            } else if (t->ti_Tag == LAMN_Disabled_A) {
                if (t->ti_Data) cur->flags |= GTL_MN_DISABLED;
                else cur->flags &= ~GTL_MN_DISABLED;
            }
        }
        t++;
    }
    return head;
}
APTR c_LT_GetMenuItem(APTR menu, ULONG id) {
    if (!menu) return NULL;
    gtl_menu_entry_t *e = (gtl_menu_entry_t *)menu;
    if (e->magic != GTL_MENU_MAGIC) return NULL;
    for (; e; e = e->next) {
        if (e->id == id) return e;
    }
    return NULL;
}
void c_LT_MenuControlTagList(APTR win, APTR menu, const struct TagItem *tags) {
    (void)win;
    if (!menu || !tags) return;
    gtl_menu_entry_t *e = (gtl_menu_entry_t *)menu;
    if (e->magic != GTL_MENU_MAGIC) return;
    ULONG target_id = am_tag_get(tags, LAMN_ItemID_A, am_tag_get(tags, LAMN_ItemID_B, 0));
    gtl_menu_entry_t *it = target_id ? (gtl_menu_entry_t *)c_LT_GetMenuItem(menu, target_id) : NULL;
    if (!it) return;
    const struct TagItem *t = tags;
    int guard = 0;
    while (t && guard++ < 64) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += (LONG)t->ti_Data + 1; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == LAMN_Checked_A) {
            if (t->ti_Data) it->flags |= GTL_MN_CHECKED;
            else it->flags &= ~GTL_MN_CHECKED;
        } else if (t->ti_Tag == LAMN_Disabled_A) {
            if (t->ti_Data) it->flags |= GTL_MN_DISABLED;
            else it->flags &= ~GTL_MN_DISABLED;
        }
        t++;
    }
}
static UBYTE gtl_upper(UBYTE c) { return (c >= 'a' && c <= 'z') ? (UBYTE)(c - 32) : c; }
APTR c_LT_FindMenuCommand(APTR menu, ULONG code, ULONG qual, APTR gad) {
    (void)qual; (void)gad;
    if (!menu || !code) return NULL;
    gtl_menu_entry_t *e = (gtl_menu_entry_t *)menu;
    if (e->magic != GTL_MENU_MAGIC) return NULL;
    UBYTE want = gtl_upper((UBYTE)(code & 0xFFU));
    for (; e; e = e->next) {
        if (e->key && gtl_upper(e->key) == want) return e;
    }
    return NULL;
}
void c_LT_Refresh(gtl_handle_t *h) { if (h && h->Window) gtl_GT_RefreshWindow(h->Window, NULL); }
APTR c_LT_GetWindowUserData(APTR win, APTR defval) {
    if (!win) return defval;
    APTR ud = *(APTR *)((UBYTE *)win + 120);
    return ud ? ud : defval;
}
void c_LT_Redraw(gtl_handle_t *h, LONG id) { (void)id; if (h && h->Window) gtl_GT_RefreshWindow(h->Window, NULL); }
void c_LT_Reserved(void) {}

AMINET_LIB_BASE_STUBS(gtl, gtl_init)

LVO_FN8(_gtl_lvlw,          c_LT_LevelWidth,          "%a0","%a1","%a2","%d0","%d1","%a3","%a5","%d2")
LVO_FN1(_gtl_delh,          c_LT_DeleteHandle,        "%a0")
LVO_FN2(_gtl_crh,           c_LT_CreateHandle,        "%a0","%a1")
LVO_FN2(_gtl_crht,          c_LT_CreateHandleTagList, "%a0","%a1")
LVO_FN5(_gtl_rebuild,       c_LT_Rebuild,             "%a0","%a1","%a2","%d0","%d1")
LVO_FN5(_gtl_hinput,        c_LT_HandleInput,         "%a0","%d0","%a1","%a2","%a3")
LVO_FN1(_gtl_begref,        c_LT_BeginRefresh,        "%a0")
LVO_FN2(_gtl_endref,        c_LT_EndRefresh,          "%a0","%d0")
LVO_FN3(_gtl_getattrs,      c_LT_GetAttributesA,      "%a0","%d0","%a1")
LVO_FN3(_gtl_setattrs,      c_LT_SetAttributesA,      "%a0","%d0","%a1")
LVO_FN5(_gtl_adda,          c_LT_AddA,                "%a0","%d0","%d1","%d2","%a1")
LVO_FN2(_gtl_newa,          c_LT_NewA,                "%a0","%a1")
LVO_FN1(_gtl_endgrp,        c_LT_EndGroup,            "%a0")
LVO_FN8(_gtl_layouta,       c_LT_LayoutA,             "%a0","%a1","%a2","%d0","%d1","%d2","%d3","%a3")
LVO_FN3(_gtl_laymenus,      c_LT_LayoutMenusA,        "%a0","%a1","%a2")
LVO_FN0(_gtl_resv,          c_LT_Reserved)
LVO_FN2(_gtl_lblw,          c_LT_LabelWidth,          "%a0","%a1")
LVO_FN2(_gtl_lblc,          c_LT_LabelChars,          "%a0","%a1")
LVO_FN1(_gtl_lockw,         c_LT_LockWindow,          "%a0")
LVO_FN1(_gtl_unlockw,       c_LT_UnlockWindow,        "%a0")
LVO_FN1(_gtl_dellock,       c_LT_DeleteWindowLock,    "%a0")
LVO_FN2(_gtl_showw,         c_LT_ShowWindow,          "%a0","%a1")
LVO_FN2(_gtl_activate,      c_LT_Activate,            "%a0","%d0")
LVO_FN2(_gtl_pressbtn,      c_LT_PressButton,         "%a0","%d0")
LVO_FN4(_gtl_getcode,       c_LT_GetCode,             "%d0","%d1","%d2","%a0")
LVO_FN1(_gtl_getimsg,       c_LT_GetIMsg,             "%a0")
LVO_FN1(_gtl_repimsg,       c_LT_ReplyIMsg,           "%a0")
LVO_FN2(_gtl_builda,        c_LT_BuildA,              "%a0","%a1")
LVO_FN3(_gtl_rebuildt,      c_LT_RebuildTagList,      "%a0","%d0","%a1")
LVO_FN1(_gtl_updstr,        c_LT_UpdateStrings,       "%a0")
LVO_FN1(_gtl_dispmenu,      c_LT_DisposeMenu,         "%a0")
LVO_FN6(_gtl_newmenut,      c_LT_NewMenuTemplate,     "%a0","%a1","%a2","%a3","%d0","%d1")
LVO_FN1(_gtl_newmenutags,   c_LT_NewMenuTagList,      "%a0")
LVO_FN3(_gtl_menuctrl,      c_LT_MenuControlTagList,  "%a0","%a1","%a2")
LVO_FN2(_gtl_getmitem,      c_LT_GetMenuItem,         "%a0","%d0")
LVO_FN4(_gtl_findmcmd,      c_LT_FindMenuCommand,     "%a0","%d0","%d1","%a1")
LVO_FN8(_gtl_newlvlw,       c_LT_NewLevelWidth,       "%a0","%a1","%a2","%d0","%d1","%a3","%d3","%d2")
LVO_FN1(_gtl_refresh,       c_LT_Refresh,             "%a0")
LVO_FN1(_gtl_catchup,       c_LT_Refresh,             "%a0")
LVO_FN2(_gtl_getwud,        c_LT_GetWindowUserData,   "%a0","%a1")
LVO_FN2(_gtl_redraw,        c_LT_Redraw,              "%a0","%d0")

static const ULONG g_gtl_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_gtl_open_entry, (ULONG)_gtl_close_entry, (ULONG)_gtl_expunge_entry, (ULONG)_gtl_extfunc_entry,
    (ULONG)_gtl_lvlw,        /*  -30 LT_LevelWidth */
    (ULONG)_gtl_delh,        /*  -36 LT_DeleteHandle */
    (ULONG)_gtl_crh,         /*  -42 LT_CreateHandle */
    (ULONG)_gtl_crht,        /*  -48 LT_CreateHandleTagList */
    (ULONG)_gtl_rebuild,     /*  -54 LT_Rebuild */
    (ULONG)_gtl_hinput,      /*  -60 LT_HandleInput */
    (ULONG)_gtl_begref,      /*  -66 LT_BeginRefresh */
    (ULONG)_gtl_endref,      /*  -72 LT_EndRefresh */
    (ULONG)_gtl_getattrs,    /*  -78 LT_GetAttributesA */
    (ULONG)_gtl_setattrs,    /*  -84 LT_SetAttributesA */
    (ULONG)_gtl_adda,        /*  -90 LT_AddA */
    (ULONG)_gtl_newa,        /*  -96 LT_NewA */
    (ULONG)_gtl_endgrp,      /* -102 LT_EndGroup */
    (ULONG)_gtl_layouta,     /* -108 LT_LayoutA */
    (ULONG)_gtl_laymenus,    /* -114 LT_LayoutMenusA */
    (ULONG)_gtl_resv,        /* -120 reserved */
    (ULONG)_gtl_resv,        /* -126 reserved */
    (ULONG)_gtl_resv,        /* -132 reserved */
    (ULONG)_gtl_lblw,        /* -138 LT_LabelWidth */
    (ULONG)_gtl_lblc,        /* -144 LT_LabelChars */
    (ULONG)_gtl_lockw,       /* -150 LT_LockWindow */
    (ULONG)_gtl_unlockw,     /* -156 LT_UnlockWindow */
    (ULONG)_gtl_dellock,     /* -162 LT_DeleteWindowLock */
    (ULONG)_gtl_showw,       /* -168 LT_ShowWindow */
    (ULONG)_gtl_activate,    /* -174 LT_Activate */
    (ULONG)_gtl_pressbtn,    /* -180 LT_PressButton */
    (ULONG)_gtl_getcode,     /* -186 LT_GetCode */
    (ULONG)_gtl_getimsg,     /* -192 LT_GetIMsg */
    (ULONG)_gtl_repimsg,     /* -198 LT_ReplyIMsg */
    (ULONG)_gtl_builda,      /* -204 LT_BuildA */
    (ULONG)_gtl_rebuildt,    /* -210 LT_RebuildTagList */
    (ULONG)_gtl_updstr,      /* -216 LT_UpdateStrings */
    (ULONG)_gtl_dispmenu,    /* -222 LT_DisposeMenu */
    (ULONG)_gtl_newmenut,    /* -228 LT_NewMenuTemplate */
    (ULONG)_gtl_newmenutags, /* -234 LT_NewMenuTagList */
    (ULONG)_gtl_menuctrl,    /* -240 LT_MenuControlTagList */
    (ULONG)_gtl_getmitem,    /* -246 LT_GetMenuItem */
    (ULONG)_gtl_findmcmd,    /* -252 LT_FindMenuCommand */
    (ULONG)_gtl_newlvlw,     /* -258 LT_NewLevelWidth */
    (ULONG)_gtl_refresh,     /* -264 LT_Refresh */
    (ULONG)_gtl_catchup,     /* -270 LT_CatchUpRefresh */
    (ULONG)_gtl_getwud,      /* -276 LT_GetWindowUserData */
    (ULONG)_gtl_redraw,      /* -282 LT_Redraw */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(gtl, "gtlayout.library", "gtlayout 47.2 (Clean-Room)", 47)
