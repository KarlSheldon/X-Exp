/* Clean-room AmigaOS 3.1/3.2 intuition.library extended LVOs (45 functions)
 * Links into .extrom on m68k. Pure C11, zero VLAs, zero __attribute__.
 */
#include "wb_port.h"
#include "intuition/intuition.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "utility/tagitem.h"

extern struct Screen *intuition_get_wb_screen(void);
extern void intuition_redraw_all(void);
extern void intuition_redraw_window(struct Window *win);
extern void WindowToFront(struct Window *w);
extern void WindowToBack(struct Window *w);
extern void ScreenToFront(struct Screen *s);
extern void ScreenToBack(struct Screen *s);
extern struct BitMap *gfx_screen_alloc_backing(UWORD w, UWORD h, UWORD depth, ULONG mode_flags);
extern void gfx_screen_free_backing(struct BitMap *bm);
extern void DisplayBeep(struct Screen *s);
extern LONG EasyRequestArgs(struct Window *w, const struct EasyStruct *es, ULONG *idcmp, const APTR args);
extern void DrawImage(struct RastPort *rp, struct Image *img, LONG left, LONG top);
extern void RectFill(struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1);
extern void SetAPen(struct RastPort *rp, ULONG pen);
extern void ScrollRaster(struct RastPort *rp, LONG dx, LONG dy, LONG xMin, LONG yMin, LONG xMax, LONG yMax);
extern void SetWindowPointerA(struct Window *w, const struct TagItem *tags);

static UBYTE g_int_prefs[232];
static UWORD g_pubscr_modes = 0;
static APTR  g_edit_hook = NULL;
static APTR  g_wb_port = NULL;
static char  g_def_pubscr_name[64] = "Workbench";

static void int_ensure_def_prefs(void) {
    if (g_int_prefs[0] == 0) {
        g_int_prefs[0] = 8;   /* FontHeight */
        g_int_prefs[1] = 0;   /* PrinterPort */
    }
}

void OpenIntuition(void) {
    int_ensure_def_prefs();
}

void Intuition_Feed(APTR iEvent) {
    (void)iEvent;
}

BOOL ClearDMRequest(struct Window *w) {
    if (!w) return FALSE;
    w->DMRequest = NULL;
    return TRUE;
}

BOOL SetDMRequest(struct Window *w, APTR req) {
    if (!w) return FALSE;
    w->DMRequest = req;
    return TRUE;
}

void InitRequester(APTR req) {
    if (req) wb_memset(req, 0, 112);
}

BOOL DisplayAlert(ULONG alertNumber, const char *string, UWORD height) {
    (void)height;
    DisplayBeep(NULL);
#ifdef PFS3_FREESTANDING
    if (string && string[0] == '\0') {
        /* Standard Amiga DisplayAlert format: UWORD x, UBYTE y, text\0, UBYTE cont ... */
        const unsigned char *p = (const unsigned char *)string;
        kcon_printf("[ALERT 0x%08X]", (unsigned)alertNumber);
        for (int rec = 0; rec < 12; rec++) {
            const char *txt = (const char *)(p + 3);
            if (txt[0]) kcon_printf(" %s", txt);
            while (*txt) txt++;
            unsigned char cont = (unsigned char)txt[1];
            if (!cont) break;
            p = (const unsigned char *)(txt + 2);
            kcon_printf(" |");
        }
        kcon_printf("\n");
    } else {
        kcon_printf("[ALERT 0x%08X] %s\n", (unsigned)alertNumber, string ? string : "");
    }
#else
    (void)string;
#endif
    return TRUE;
}

BOOL TimedDisplayAlert(ULONG alertNumber, const char *string, UWORD height, ULONG time) {
    (void)time;
    return DisplayAlert(alertNumber, string, height);
}

APTR GetDefPrefs(APTR prefs, LONG size) {
    int_ensure_def_prefs();
    if (prefs && size > 0) {
        LONG n = (size < (LONG)sizeof(g_int_prefs)) ? size : (LONG)sizeof(g_int_prefs);
        wb_memcpy(prefs, g_int_prefs, (size_t)n);
    }
    return prefs;
}

APTR GetPrefs(APTR prefs, LONG size) {
    return GetDefPrefs(prefs, size);
}

APTR SetPrefs(const APTR prefs, LONG size, BOOL inform) {
    (void)inform;
    if (prefs && size > 0) {
        LONG n = (size < (LONG)sizeof(g_int_prefs)) ? size : (LONG)sizeof(g_int_prefs);
        wb_memcpy(g_int_prefs, prefs, (size_t)n);
    }
    return (APTR)prefs;
}

void MoveScreen(struct Screen *scr, LONG dx, LONG dy) {
    if (!scr) return;
    scr->LeftEdge = (WORD)(scr->LeftEdge + dx);
    scr->TopEdge  = (WORD)(scr->TopEdge + dy);
    if (scr->TopEdge < 0) scr->TopEdge = 0;
    scr->ViewPort.DxOffset = scr->LeftEdge;
    scr->ViewPort.DyOffset = scr->TopEdge;
    intuition_redraw_all();
}

struct Window *BuildSysRequest(struct Window *win, APTR body, APTR posText, APTR negText,
                               ULONG flags, LONG width, LONG height) {
    (void)body; (void)posText; (void)negText; (void)flags; (void)width; (void)height;
    return win;
}

extern void intuition_free_easy_req(struct Window *win);

void FreeSysRequest(struct Window *win) {
    intuition_free_easy_req(win);
}

LONG MakeScreen(struct Screen *scr) {
    if (!scr) return 0;
    scr->ViewPort.DxOffset = scr->LeftEdge;
    scr->ViewPort.DyOffset = scr->TopEdge;
    scr->ViewPort.DWidth   = scr->Width;
    scr->ViewPort.DHeight  = scr->Height;
    if (scr->ViewPort.RasInfo) {
        ((struct RasInfo *)scr->ViewPort.RasInfo)->BitMap = scr->sc_BitMapPtr;
    }
    return 0;
}

LONG RemakeDisplay(void) {
    intuition_redraw_all();
    return 0;
}

LONG RethinkDisplay(void) {
    intuition_redraw_all();
    return 0;
}

ULONG AlohaWorkbench(APTR wbport) {
    g_wb_port = wbport;
    return (ULONG)(uintptr_t)g_wb_port;
}

BOOL QueryOverscan(ULONG displayID, struct Rectangle *rect, WORD oScanType) {
    (void)displayID; (void)oScanType;
    if (!rect) return FALSE;
    struct Screen *wb = intuition_get_wb_screen();
    rect->MinX = 0;
    rect->MinY = 0;
    rect->MaxX = wb ? (WORD)(wb->Width - 1) : 1023;
    rect->MaxY = wb ? (WORD)(wb->Height - 1) : 767;
    return TRUE;
}

APTR SetEditHook(APTR hook) {
    APTR old = g_edit_hook;
    g_edit_hook = hook;
    return old;
}

LONG SetMouseQueue(struct Window *win, ULONG queueLength) {
    (void)win;
    return (LONG)queueLength;
}

static struct List g_pubscr_list;
typedef struct {
    struct Node psn_Node;
    struct Screen *psn_Screen;
    UWORD psn_Flags;
    WORD psn_VisitorCount;
    struct Task *psn_SigTask;
    UBYTE psn_SigBit;
    UBYTE psn_Pad;
} wb_pubscr_node_t;
#define MAX_PSN_NODES 8
static wb_pubscr_node_t g_psn_nodes[MAX_PSN_NODES];
static char g_psn_names[MAX_PSN_NODES][48];

struct List *LockPubScreenList(void) {
    struct Screen *wb = intuition_get_wb_screen();
    wb_memset(&g_pubscr_list, 0, sizeof(g_pubscr_list));
    g_pubscr_list.lh_Head = (struct Node *)&g_pubscr_list.lh_Tail;
    g_pubscr_list.lh_TailPred = (struct Node *)&g_pubscr_list.lh_Head;
    int idx = 0;
    for (struct Screen *sc = wb; sc && idx < MAX_PSN_NODES; sc = sc->NextScreen) {
        wb_pubscr_node_t *pn = &g_psn_nodes[idx];
        wb_memset(pn, 0, sizeof(*pn));
        const char *nm = (sc == wb) ? g_def_pubscr_name : (sc->Title ? (const char *)sc->Title : "Screen");
        wb_strncpy(g_psn_names[idx], nm, sizeof(g_psn_names[idx]) - 1);
        g_psn_names[idx][sizeof(g_psn_names[idx]) - 1] = '\0';
        pn->psn_Node.ln_Name = g_psn_names[idx];
        pn->psn_Screen = sc;
        struct Node *tail = (struct Node *)&g_pubscr_list.lh_Tail;
        pn->psn_Node.ln_Succ = tail;
        pn->psn_Node.ln_Pred = g_pubscr_list.lh_TailPred;
        g_pubscr_list.lh_TailPred->ln_Succ = &pn->psn_Node;
        g_pubscr_list.lh_TailPred = &pn->psn_Node;
        idx++;
    }
    return &g_pubscr_list;
}

void UnlockPubScreenList(void) { }

struct Screen *NextPubScreen(struct Screen *scr, STRPTR namebuf) {
    struct Screen *wb = intuition_get_wb_screen();
    struct Screen *next = NULL;
    if (!scr) {
        next = wb;
    } else {
        for (struct Screen *sc = wb; sc; sc = sc->NextScreen) {
            if (sc == scr) { next = sc->NextScreen; break; }
        }
    }
    if (next && namebuf) {
        const char *nm = (next == wb) ? g_def_pubscr_name : (next->Title ? (const char *)next->Title : "Screen");
        wb_strcpy(namebuf, nm);
    }
    return next;
}

void SetDefaultPubScreen(const char *name) {
    if (name && name[0]) {
        size_t l = wb_strlen(name);
        if (l > 63) l = 63;
        wb_memcpy(g_def_pubscr_name, name, l);
        g_def_pubscr_name[l] = '\0';
    }
}

UWORD SetPubScreenModes(UWORD modes) {
    UWORD old = g_pubscr_modes;
    g_pubscr_modes = modes;
    return old;
}

UWORD PubScreenStatus(struct Screen *scr, UWORD statusFlags) {
    (void)scr; (void)statusFlags;
    return 1; /* success */
}

struct RastPort *ObtainGIRPort(APTR gInfo) {
    if (!gInfo) return NULL;
    struct gi_min {
        struct Screen *gi_Screen;
        struct Window *gi_Window;
        APTR           gi_Requester;
        struct RastPort *gi_RastPort;
    } *gi = (struct gi_min *)gInfo;
    if (gi->gi_RastPort) return gi->gi_RastPort;
    if (gi->gi_Window && gi->gi_Window->RPort) return gi->gi_Window->RPort;
    if (gi->gi_Screen) return &gi->gi_Screen->RastPort;
    struct Screen *wb = intuition_get_wb_screen();
    return wb ? &wb->RastPort : NULL;
}

void ReleaseGIRPort(struct RastPort *rp) {
    (void)rp;
}

void GadgetMouse(struct Gadget *gad, APTR gInfo, WORD *mousePoint) {
    (void)gInfo;
    if (!mousePoint) return;
    mousePoint[0] = gad ? gad->LeftEdge : 0;
    mousePoint[1] = gad ? gad->TopEdge : 0;
}

BOOL PointInImage(ULONG point, const struct Image *image) {
    if (!image) return FALSE;
    WORD px = (WORD)((point >> 16) & 0xFFFFU);
    WORD py = (WORD)(point & 0xFFFFU);
    return (px >= image->LeftEdge && py >= image->TopEdge &&
            px < image->LeftEdge + image->Width &&
            py < image->TopEdge + image->Height);
}

void EraseImage(struct RastPort *rp, const struct Image *image, LONG leftOffset, LONG topOffset) {
    if (!rp || !image) return;
    UBYTE old_fg = rp->FgPen;
    SetAPen(rp, rp->BgPen);
    RectFill(rp,
             leftOffset + image->LeftEdge,
             topOffset + image->TopEdge,
             leftOffset + image->LeftEdge + image->Width - 1,
             topOffset + image->TopEdge + image->Height - 1);
    SetAPen(rp, old_fg);
}

APTR AllocScreenBuffer(struct Screen *sc, struct BitMap *bm, ULONG flags) {
    if (!sc) return NULL;
    APTR *sb = (APTR *)wb_zalloc(sizeof(APTR) * 4);
    if (!sb) return NULL;
    if (bm) {
        sb[0] = (APTR)bm;
        sb[1] = NULL;
    } else if (flags & SB_SCREEN_BITMAP) {
        sb[0] = (APTR)sc->sc_BitMapPtr;
        sb[1] = NULL;
    } else {
        struct BitMap *own = gfx_screen_alloc_backing((UWORD)sc->Width, (UWORD)sc->Height,
                                                      (UWORD)(sc->BitMap[5] ? sc->BitMap[5] : 4U),
                                                      sc->sc_ModeFlags);
        if (!own) { wb_free(sb); return NULL; }
        sb[0] = (APTR)own;
        sb[1] = (APTR)1; /* owned by ScreenBuffer */
    }
    sb[2] = (APTR)(uintptr_t)(sc->sc_BitMapPtr ? 1U : 0U);
    return sb;
}

void FreeScreenBuffer(struct Screen *sc, APTR sb) {
    if (!sb) return;
    APTR *arr = (APTR *)sb;
    if (arr[1] && arr[0] && (!sc || sc->sc_BitMapPtr != (struct BitMap *)arr[0])) {
        gfx_screen_free_backing((struct BitMap *)arr[0]);
    }
    wb_free(sb);
}

ULONG ChangeScreenBuffer(struct Screen *sc, APTR sb) {
    if (!sc || !sb) return 0;
    APTR *arr = (APTR *)sb;
    struct BitMap *nbm = (struct BitMap *)arr[0];
    if (!nbm) return 0;
    sc->sc_BitMapPtr = nbm;
    sc->RastPort.BitMap = nbm;
    if (sc->ViewPort.RasInfo) {
        ((struct RasInfo *)sc->ViewPort.RasInfo)->BitMap = nbm;
    }
    intuition_redraw_all();
    return 1;
}

void ScreenDepth(struct Screen *scr, ULONG flags, APTR reserved) {
    (void)reserved;
    if (!scr) return;
    if ((flags & 1U) == SDEPTH_TOFRONT) ScreenToFront(scr);
    else ScreenToBack(scr);
}

void ScreenPosition(struct Screen *scr, ULONG flags, LONG x1, LONG y1, LONG x2, LONG y2) {
    (void)x2; (void)y2;
    if (!scr) return;
    ULONG mode = flags & 3U;
    if (mode == SPOS_ABSOLUTE) {
        scr->LeftEdge = (WORD)x1;
        scr->TopEdge  = (WORD)y1;
    } else if (mode == SPOS_RELATIVE) {
        scr->LeftEdge = (WORD)(scr->LeftEdge + x1);
        scr->TopEdge  = (WORD)(scr->TopEdge + y1);
    } else if (mode == SPOS_MAKEVISIBLE) {
        struct Screen *wb = intuition_get_wb_screen();
        LONG dw = wb ? (LONG)wb->Width : 1024;
        LONG dh = wb ? (LONG)wb->Height : 768;
        if (scr->LeftEdge < 0) scr->LeftEdge = 0;
        if (scr->TopEdge  < 0) scr->TopEdge  = 0;
        if (scr->LeftEdge >= dw) scr->LeftEdge = (WORD)(dw - 1);
        if (scr->TopEdge  >= dh) scr->TopEdge  = (WORD)(dh - 1);
    }
    if (scr->TopEdge < 0 && !(flags & SPOS_FORCEDRAG)) scr->TopEdge = 0;
    scr->ViewPort.DxOffset = scr->LeftEdge;
    scr->ViewPort.DyOffset = scr->TopEdge;
    intuition_redraw_all();
}

void ScrollWindowRaster(struct Window *win, LONG dx, LONG dy,
                        LONG xMin, LONG yMin, LONG xMax, LONG yMax) {
    if (!win || !win->RPort) return;
    ScrollRaster(win->RPort, dx, dy, xMin, yMin, xMax, yMax);
    intuition_redraw_window(win);
}

static struct Window *g_lent_from[8];
static struct Window *g_lent_to[8];
static struct Window *g_help_win[8];
static ULONG g_help_flags[8];

void LendMenus(struct Window *fromwindow, struct Window *towindow) {
    if (!fromwindow) return;
    for (int i = 0; i < 8; i++) {
        if (g_lent_from[i] == fromwindow) {
            g_lent_to[i] = towindow;
            if (!towindow) g_lent_from[i] = NULL;
            return;
        }
    }
    if (!towindow) return;
    for (int i = 0; i < 8; i++) {
        if (!g_lent_from[i]) { g_lent_from[i] = fromwindow; g_lent_to[i] = towindow; return; }
    }
}

struct Window *intuition_get_lent_menus(struct Window *w) {
    for (int i = 0; i < 8; i++) {
        if (g_lent_from[i] == w && g_lent_to[i]) return g_lent_to[i];
    }
    return NULL;
}

void HelpControl(struct Window *win, ULONG flags) {
    if (!win) return;
    for (int i = 0; i < 8; i++) {
        if (g_help_win[i] == win || !g_help_win[i]) {
            g_help_win[i] = win;
            g_help_flags[i] = flags;
            return;
        }
    }
}

ULONG intuition_get_help_flags(struct Window *win) {
    for (int i = 0; i < 8; i++) {
        if (g_help_win[i] == win) return g_help_flags[i];
    }
    return 0U;
}

void ShowWindow_v46(struct Window *win, struct Window *other) {
    (void)other;
    if (!win) return;
    extern void ShowWindow(struct Window *w);
    ShowWindow(win);
    WindowToFront(win);
    intuition_redraw_window(win);
}

ULONG IntuitionControlA(APTR object, const struct TagItem *tags) {
    extern ULONG win_tb_ictrl_dispatch(APTR obj, const struct TagItem *tg);
    extern ULONG win_rb_ictrl_dispatch(APTR obj, const struct TagItem *tg);
    if (tags) {
        const struct TagItem *t = tags;
        int guard = 0;
        while (guard++ < 32 && t->ti_Tag != TAG_DONE) {
            if (t->ti_Tag == TAG_MORE) {
                t = (const struct TagItem *)(uintptr_t)t->ti_Data;
                if (!t) break;
                continue;
            }
            if (t->ti_Tag == TAG_SKIP) { t += (1 + (int)t->ti_Data); continue; }
            if (t->ti_Tag == (0x8007C000UL + 1UL)) {
                return win_rb_ictrl_dispatch(object, tags);
            }
            t++;
        }
    }
    return win_tb_ictrl_dispatch(object, tags);
}
