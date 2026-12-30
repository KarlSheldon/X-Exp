/* Clean-room bgui.library v41.11 (on-disk Amiga Hunk shared library).
 * Exact public bgui_lib.fd ABI (28 LVOs: -30..-192).
 * Backed by intuition.library BOOPSI + graphics.library + utility.library + locale.library.
 * 0 B ROM cost — staged into SYS:Libs/bgui.library.
 */
#include "aminet_lib_common.h"

#define BGUI_BASE_GADGET        11UL
#define BGUI_GROUP_GADGET       12UL
#define BGUI_BUTTON_GADGET      13UL
#define BGUI_CYCLE_GADGET       14UL
#define BGUI_CHECKBOX_GADGET    15UL
#define BGUI_INFO_GADGET        16UL
#define BGUI_STRING_GADGET      17UL
#define BGUI_PROP_GADGET        18UL
#define BGUI_INDICATOR_GADGET   19UL
#define BGUI_VIEW_GADGET        20UL
#define BGUI_PROGRESS_GADGET    21UL
#define BGUI_SLIDER_GADGET      22UL
#define BGUI_LISTVIEW_GADGET    23UL
#define BGUI_MX_GADGET          24UL
#define BGUI_PAGE_GADGET        25UL
#define BGUI_EXTERNAL_GADGET    26UL
#define BGUI_SEPARATOR_GADGET   27UL
#define BGUI_AREA_GADGET        28UL
#define BGUI_RADIOBUTTON_GADGET 29UL
#define BGUI_PALETTE_GADGET     30UL
#define BGUI_POPBUTTON_GADGET   31UL
#define BGUI_TREEVIEW_GADGET    32UL
#define BGUI_BAR_GADGET         33UL
#define BGUI_LAYOUTGROUP_GADGET 34UL
#define BGUI_WINDOW_OBJECT      40UL
#define BGUI_FILEREQ_OBJECT     41UL
#define BGUI_COMMODITY_OBJECT   42UL
#define BGUI_ASLREQ_OBJECT      43UL
#define BGUI_FONTREQ_OBJECT     44UL
#define BGUI_SCREENREQ_OBJECT   45UL
#define BGUI_AREXX_OBJECT       46UL

#define BGUI_MAX_CLASSES 64

static struct Library *g_int  = NULL;
static struct Library *g_gfx  = NULL;
static struct Library *g_util = NULL;
static struct Library *g_loc  = NULL;
static APTR g_classes[BGUI_MAX_CLASSES];

struct bgui_TextExtent {
    UWORD te_Width, te_Height;
    WORD  te_MinX, te_MinY, te_MaxX, te_MaxY;
};

struct Library *bg_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 41;
    lib->lib_Revision = 11;
    g_int  = am_OpenLibrary("intuition.library", 36);
    g_gfx  = am_OpenLibrary("graphics.library", 36);
    g_util = am_OpenLibrary("utility.library", 36);
    g_loc  = am_OpenLibrary("locale.library", 38);
    memset(g_classes, 0, sizeof(g_classes));
    return lib;
}

static APTR bg_make_gadget_class(ULONG num) {
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int) return NULL;
    const char *super = (num == BGUI_WINDOW_OBJECT) ? "rootclass" : "gadgetclass";
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0; /* private class */
    r.a[1] = (ULONG)(uintptr_t)super;
    r.a[2] = 0;
    r.d[0] = 16;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_int, -678 /* MakeClass */, &r);
}

APTR c_BGUI_GetClassPtr(ULONG num) {
    if (num >= BGUI_MAX_CLASSES) return NULL;
    if (!g_classes[num]) g_classes[num] = bg_make_gadget_class(num);
    return g_classes[num];
}

APTR c_BGUI_NewObjectA(ULONG num, const struct TagItem *tags) {
    APTR cl = c_BGUI_GetClassPtr(num);
    if (!cl || !g_int) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)cl;
    r.a[1] = 0;
    r.a[2] = (ULONG)(uintptr_t)tags;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_int, -636 /* NewObjectA */, &r);
}

ULONG c_BGUI_RequestA(APTR win, APTR estruct, APTR args) {
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int || !estruct) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    r.a[1] = (ULONG)(uintptr_t)estruct;
    r.a[2] = 0;
    r.a[3] = (ULONG)(uintptr_t)args;
    return __amiga_lvo_call(g_int, -588 /* EasyRequestArgs */, &r);
}

ULONG c_BGUI_Help(APTR w, CONST_STRPTR nm, CONST_STRPTR nd, ULONG line) {
    (void)line;
    if (!nm || !nm[0]) return 0;
    struct Library *ag = am_OpenLibrary("amigaguide.library", 34);
    if (!ag) return 0;
    struct {
        APTR   nag_Lock;
        STRPTR nag_Name;
        APTR   nag_Screen;
        STRPTR nag_PubScreen;
        STRPTR nag_HostPort;
        STRPTR nag_ClientPort;
        STRPTR nag_BaseName;
        ULONG  nag_Flags;
        STRPTR nag_Context;
        STRPTR nag_Node;
        LONG   nag_Line;
        APTR   nag_Extens;
        APTR   nag_Client;
    } nag;
    memset(&nag, 0, sizeof(nag));
    nag.nag_Name = (STRPTR)nm;
    nag.nag_Node = (STRPTR)(nd ? nd : "MAIN");
    (void)w;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)&nag;
    r.a[1] = 0;
    APTR h = (APTR)(uintptr_t)__amiga_lvo_call(ag, -54 /* OpenAmigaGuideA */, &r);
    if (h) {
        memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)h;
        (void)__amiga_lvo_call(ag, -66 /* CloseAmigaGuide */, &r);
    }
    am_CloseLibrary(ag);
    return h ? 1UL : 0UL;
}

typedef struct { APTR win; LONG count; } bg_wlock_t;
static bg_wlock_t g_bg_wlocks[16];

static void bg_set_busy(APTR win, BOOL busy) {
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    if (busy) {
        struct TagItem bt[2] = { { TAG_USER + 99U + 0x33U, TRUE }, { TAG_DONE, 0 } };
        r.a[0] = (ULONG)(uintptr_t)win;
        r.a[1] = (ULONG)(uintptr_t)bt;
        (void)__amiga_lvo_call(g_int, -816 /* SetWindowPointerA */, &r);
    } else {
        r.a[0] = (ULONG)(uintptr_t)win;
        (void)__amiga_lvo_call(g_int, -60 /* ClearPointer */, &r);
    }
}

APTR c_BGUI_LockWindow(APTR win) {
    if (!win) return NULL;
    int free_i = -1;
    for (int i = 0; i < 16; i++) {
        if (g_bg_wlocks[i].win == win) { g_bg_wlocks[i].count++; return win; }
        if (!g_bg_wlocks[i].win && free_i < 0) free_i = i;
    }
    if (free_i >= 0) {
        g_bg_wlocks[free_i].win = win;
        g_bg_wlocks[free_i].count = 1;
        bg_set_busy(win, TRUE);
    }
    return win;
}
void c_BGUI_UnlockWindow(APTR lock) {
    if (!lock) return;
    for (int i = 0; i < 16; i++) {
        if (g_bg_wlocks[i].win == lock) {
            g_bg_wlocks[i].count--;
            if (g_bg_wlocks[i].count <= 0) {
                g_bg_wlocks[i].win = NULL;
                g_bg_wlocks[i].count = 0;
                bg_set_busy(lock, FALSE);
            }
            return;
        }
    }
}

ULONG c_BGUI_DoGadgetMethodA(APTR obj, APTR win, APTR req, APTR msg) {
    if (!g_int || !obj || !msg) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)obj;
    r.a[1] = (ULONG)(uintptr_t)win;
    r.a[2] = (ULONG)(uintptr_t)req;
    r.a[3] = (ULONG)(uintptr_t)msg;
    return __amiga_lvo_call(g_int, -810 /* DoGadgetMethodA */, &r);
}

APTR c_BGUI_AllocPoolMem(ULONG sz) {
    if (!sz) sz = 1;
    ULONG *p = (ULONG *)am_AllocMem(sz + 8, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p[0] = sz + 8;
    return p + 2;
}
void c_BGUI_FreePoolMem(APTR mem) {
    if (!mem) return;
    ULONG *p = ((ULONG *)mem) - 2;
    if (p[0] >= 8) am_FreeMem(p, p[0]);
}

APTR c_BGUI_AllocBitMap(ULONG w, ULONG h, ULONG d, ULONG flags, APTR friend_bm) {
    if (!g_gfx) g_gfx = am_OpenLibrary("graphics.library", 39);
    if (!g_gfx) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = w; r.d[1] = h; r.d[2] = d; r.d[3] = flags;
    r.a[0] = (ULONG)(uintptr_t)friend_bm;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_gfx, -918 /* AllocBitMap */, &r);
}
void c_BGUI_FreeBitMap(APTR bm) {
    if (!g_gfx || !bm) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)bm;
    (void)__amiga_lvo_call(g_gfx, -924 /* FreeBitMap */, &r);
}
APTR c_BGUI_CreateRPortBitMap(APTR rp_unused, ULONG w, ULONG h, ULONG d) {
    (void)rp_unused;
    if (!g_gfx) g_gfx = am_OpenLibrary("graphics.library", 39);
    if (!g_gfx) return NULL;
    APTR bm = c_BGUI_AllocBitMap(w, h, d, 0, NULL);
    if (!bm) return NULL;
    UBYTE *rp = (UBYTE *)am_AllocMem(100, MEMF_PUBLIC | MEMF_CLEAR);
    if (!rp) { c_BGUI_FreeBitMap(bm); return NULL; }
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp;
    (void)__amiga_lvo_call(g_gfx, -198 /* InitRastPort */, &r);
    *(APTR *)(rp + 4) = bm; /* RastPort->BitMap */
    return rp;
}
void c_BGUI_FreeRPortBitMap(APTR rp) {
    if (!rp) return;
    APTR bm = *(APTR *)((UBYTE *)rp + 4);
    if (bm) c_BGUI_FreeBitMap(bm);
    am_FreeMem(rp, 100);
}

void c_BGUI_InfoTextSize(APTR rp, CONST_STRPTR txt, ULONG *wp, ULONG *hp) {
    (void)rp;
    ULONG w = txt ? (am_strlen(txt) * 8U) : 0;
    if (wp) *wp = w;
    if (hp) *hp = 10;
}
void c_BGUI_InfoText(APTR rp, CONST_STRPTR txt, APTR bounds, APTR dri) {
    (void)bounds; (void)dri;
    if (!g_gfx || !rp || !txt) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.a[0] = (ULONG)(uintptr_t)txt; r.d[0] = am_strlen(txt);
    (void)__amiga_lvo_call(g_gfx, -60 /* Text */, &r);
}
CONST_STRPTR c_BGUI_GetLocaleStr(APTR bl, ULONG id) {
    if (!g_loc) g_loc = am_OpenLibrary("locale.library", 38);
    if (!g_loc) return "";
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)bl; r.d[0] = id;
    return (CONST_STRPTR)(uintptr_t)__amiga_lvo_call(g_loc, -78 /* GetLocaleStr */, &r);
}
CONST_STRPTR c_BGUI_GetCatalogStr(APTR bl, ULONG id, CONST_STRPTR def) {
    if (bl) {
        if (!g_loc) g_loc = am_OpenLibrary("locale.library", 38);
        if (g_loc) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)bl;
            r.d[0] = id;
            r.a[1] = (ULONG)(uintptr_t)def;
            return (CONST_STRPTR)(uintptr_t)__amiga_lvo_call(g_loc, -72 /* GetCatalogStr */, &r);
        }
    }
    return def ? def : "";
}
void c_BGUI_FillRectPattern(APTR rp, APTR pat, LONG x1, LONG y1, LONG x2, LONG y2) {
    (void)pat;
    if (!g_gfx || !rp) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)x1; r.d[1] = (ULONG)y1; r.d[2] = (ULONG)x2; r.d[3] = (ULONG)y2;
    (void)__amiga_lvo_call(g_gfx, -306 /* RectFill */, &r);
}
void c_BGUI_PostRender(APTR cl, APTR obj, APTR gpr) {
    (void)cl;
    if (!obj || !gpr || !g_gfx) return;
    APTR rp = *(APTR *)((UBYTE *)gpr + 8); /* gpRender.gpr_RPort */
    if (!rp) return;
    WORD l = *(WORD *)((UBYTE *)obj + 4);
    WORD t = *(WORD *)((UBYTE *)obj + 6);
    WORD w = *(WORD *)((UBYTE *)obj + 8);
    WORD h = *(WORD *)((UBYTE *)obj + 10);
    if (w < 2 || h < 2) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = 2;
    (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)l; r.d[1] = (ULONG)(t + h - 1);
    (void)__amiga_lvo_call(g_gfx, -240 /* Move */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)l; r.d[1] = (ULONG)t;
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)(l + w - 1); r.d[1] = (ULONG)t;
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
}
APTR c_BGUI_MakeClassA(const struct TagItem *tags) {
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int) return NULL;
    CONST_STRPTR name = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, TAG_USER + 0x20001U, 0);
    CONST_STRPTR super = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, TAG_USER + 0x20002U, (ULONG)(uintptr_t)"gadgetclass");
    ULONG inst_sz = am_tag_get(tags, TAG_USER + 0x20003U, 16);
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.a[1] = (ULONG)(uintptr_t)super;
    r.a[2] = 0;
    r.d[0] = inst_sz;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_int, -678 /* MakeClass */, &r);
}
BOOL c_BGUI_FreeClass(APTR cl) {
    if (!g_int || !cl) return FALSE;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)cl;
    return (BOOL)__amiga_lvo_call(g_int, -714 /* FreeClass */, &r);
}
ULONG c_BGUI_PackStructureTags(APTR pack, ULONG *tab, const struct TagItem *tags) {
    if (!g_util) g_util = am_OpenLibrary("utility.library", 36);
    if (!g_util) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)pack; r.a[1] = (ULONG)(uintptr_t)tab; r.a[2] = (ULONG)(uintptr_t)tags;
    return __amiga_lvo_call(g_util, -210 /* PackStructureTags */, &r);
}
ULONG c_BGUI_UnpackStructureTags(APTR pack, ULONG *tab, const struct TagItem *tags) {
    if (!g_util) g_util = am_OpenLibrary("utility.library", 36);
    if (!g_util) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)pack; r.a[1] = (ULONG)(uintptr_t)tab; r.a[2] = (ULONG)(uintptr_t)tags;
    return __amiga_lvo_call(g_util, -216 /* UnpackStructureTags */, &r);
}
typedef struct {
    ULONG bp_Version;
    ULONG bp_Spacing;
    ULONG bp_BevelStyle;
    ULONG bp_FontFlags;
    ULONG bp_BgPen;
    ULONG bp_FgPen;
    ULONG bp_HiPen;
    ULONG bp_ShPen;
} bgui_prefs_t;

static bgui_prefs_t g_bg_prefs = {
    41, 4, 1, 0, 0, 1, 2, 1
};

static const struct TagItem g_bg_default_tags[] = {
    { TAG_USER + 0x20101U, 4 },  /* spacing */
    { TAG_USER + 0x20102U, 1 },  /* bevel style */
    { TAG_USER + 0x20103U, 0 },  /* font flags */
    { TAG_USER + 0x20104U, 2 },  /* highlight pen */
    { TAG_USER + 0x20105U, 1 },  /* shadow pen */
    { TAG_DONE, 0 }
};

const struct TagItem *c_BGUI_GetDefaultTags(void) {
    return g_bg_default_tags;
}

void c_BGUI_DefaultPrefs(APTR prefs) {
    g_bg_prefs.bp_Version    = 41;
    g_bg_prefs.bp_Spacing    = 4;
    g_bg_prefs.bp_BevelStyle = 1;
    g_bg_prefs.bp_FontFlags  = 0;
    g_bg_prefs.bp_BgPen      = 0;
    g_bg_prefs.bp_FgPen      = 1;
    g_bg_prefs.bp_HiPen      = 2;
    g_bg_prefs.bp_ShPen      = 1;
    if (prefs) memcpy(prefs, &g_bg_prefs, sizeof(g_bg_prefs));
}

ULONG c_BGUI_LoadPrefs(CONST_STRPTR path) {
    struct Library *dos = am_OpenLibrary("dos.library", 36);
    if (dos) {
        CONST_STRPTR fn = (path && path[0]) ? path : "ENV:bgui.prefs";
        BPTR fh = am_dos_Open(dos, fn, 1005);
        if (fh) {
            bgui_prefs_t tmp;
            LONG got = am_dos_Read(dos, fh, &tmp, (LONG)sizeof(tmp));
            am_dos_Close(dos, fh);
            if (got == (LONG)sizeof(tmp) && tmp.bp_Version >= 36) {
                g_bg_prefs = tmp;
            }
        }
        am_CloseLibrary(dos);
    }
    return TRUE;
}

APTR c_BGUI_AllocPoolMemDbg(ULONG sz, APTR f, ULONG l) { (void)f; (void)l; return c_BGUI_AllocPoolMem(sz); }
void c_BGUI_FreePoolMemDbg(APTR m, APTR f, ULONG l) { (void)f; (void)l; c_BGUI_FreePoolMem(m); }

AMINET_LIB_BASE_STUBS(bg, bg_init)
LVO_FN1(lvo_bg_gcls,   c_BGUI_GetClassPtr,         "%d0")
LVO_FN2(lvo_bg_newobj, c_BGUI_NewObjectA,          "%d0", "%a0")
LVO_FN3(lvo_bg_req,    c_BGUI_RequestA,            "%a0", "%a1", "%a2")
LVO_FN4(lvo_bg_help,   c_BGUI_Help,                "%a0", "%a1", "%a2", "%d0")
LVO_FN1(lvo_bg_lockw,  c_BGUI_LockWindow,          "%a0")
LVO_FN1(lvo_bg_unlockw,c_BGUI_UnlockWindow,        "%a0")
LVO_FN4(lvo_bg_dogm,   c_BGUI_DoGadgetMethodA,     "%a0", "%a1", "%a2", "%a3")
LVO_FN1(lvo_bg_apool,  c_BGUI_AllocPoolMem,        "%d0")
LVO_FN1(lvo_bg_fpool,  c_BGUI_FreePoolMem,         "%a0")
LVO_FN5(lvo_bg_abm,    c_BGUI_AllocBitMap,         "%d0", "%d1", "%d2", "%d3", "%a0")
LVO_FN1(lvo_bg_fbm,    c_BGUI_FreeBitMap,          "%a0")
LVO_FN4(lvo_bg_crpbm,  c_BGUI_CreateRPortBitMap,   "%a0", "%d0", "%d1", "%d2")
LVO_FN1(lvo_bg_frpbm,  c_BGUI_FreeRPortBitMap,     "%a0")
LVO_FN4(lvo_bg_itsz,   c_BGUI_InfoTextSize,        "%a0", "%a1", "%a2", "%a3")
LVO_FN4(lvo_bg_itxt,   c_BGUI_InfoText,            "%a0", "%a1", "%a2", "%a3")
LVO_FN2(lvo_bg_gloc,   c_BGUI_GetLocaleStr,        "%a0", "%d0")
LVO_FN3(lvo_bg_gcat,   c_BGUI_GetCatalogStr,       "%a0", "%d0", "%a1")
LVO_FN6(lvo_bg_frect,  c_BGUI_FillRectPattern,     "%a1", "%a0", "%d0", "%d1", "%d2", "%d3")
LVO_FN3(lvo_bg_post,   c_BGUI_PostRender,          "%a0", "%a2", "%a1")
LVO_FN1(lvo_bg_mkcls,  c_BGUI_MakeClassA,          "%a0")
LVO_FN1(lvo_bg_fcls,   c_BGUI_FreeClass,           "%a0")
LVO_FN3(lvo_bg_pack,   c_BGUI_PackStructureTags,   "%a0", "%a1", "%a2")
LVO_FN3(lvo_bg_unpack, c_BGUI_UnpackStructureTags, "%a0", "%a1", "%a2")
LVO_FN0(lvo_bg_deftag, c_BGUI_GetDefaultTags)
LVO_FN1(lvo_bg_defprf, c_BGUI_DefaultPrefs,        "%a0")
LVO_FN1(lvo_bg_ldprf,  c_BGUI_LoadPrefs,           "%a0")
LVO_FN3(lvo_bg_apoold, c_BGUI_AllocPoolMemDbg,     "%d0", "%a0", "%d1")
LVO_FN3(lvo_bg_fpoold, c_BGUI_FreePoolMemDbg,      "%a0", "%a1", "%d0")

static const APTR g_bg_functable[] = {
    (APTR)_bg_open_entry,
    (APTR)_bg_close_entry,
    (APTR)_bg_expunge_entry,
    (APTR)_bg_extfunc_entry,
    (APTR)lvo_bg_gcls,    /* -30 */
    (APTR)lvo_bg_newobj,  /* -36 */
    (APTR)lvo_bg_req,     /* -42 */
    (APTR)lvo_bg_help,    /* -48 */
    (APTR)lvo_bg_lockw,   /* -54 */
    (APTR)lvo_bg_unlockw, /* -60 */
    (APTR)lvo_bg_dogm,    /* -66 */
    (APTR)lvo_bg_apool,   /* -72 private */
    (APTR)lvo_bg_fpool,   /* -78 private */
    (APTR)lvo_bg_abm,     /* -84 */
    (APTR)lvo_bg_fbm,     /* -90 */
    (APTR)lvo_bg_crpbm,   /* -96 */
    (APTR)lvo_bg_frpbm,   /* -102 */
    (APTR)lvo_bg_itsz,    /* -108 */
    (APTR)lvo_bg_itxt,    /* -114 */
    (APTR)lvo_bg_gloc,    /* -120 */
    (APTR)lvo_bg_gcat,    /* -126 */
    (APTR)lvo_bg_frect,   /* -132 */
    (APTR)lvo_bg_post,    /* -138 */
    (APTR)lvo_bg_mkcls,   /* -144 */
    (APTR)lvo_bg_fcls,    /* -150 */
    (APTR)lvo_bg_pack,    /* -156 */
    (APTR)lvo_bg_unpack,  /* -162 */
    (APTR)lvo_bg_deftag,  /* -168 GetDefaultTags */
    (APTR)lvo_bg_defprf,  /* -174 DefaultPrefs */
    (APTR)lvo_bg_ldprf,   /* -180 LoadPrefs */
    (APTR)lvo_bg_apoold,  /* -186 private AllocPoolMemDebug */
    (APTR)lvo_bg_fpoold,  /* -192 private FreePoolMemDebug */
    (APTR)-1
};

AMINET_LIB_ROMTAG(bg, "bgui.library", "bgui 41.11 (Clean-Room)", 41)
