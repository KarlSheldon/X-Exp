#include "wb_port.h"
#include "workbench_apps.h"
#include "libraries/commodities.h"
#include "libraries/gadtools.h"
#include "libraries/keymap.h"
#include "utility/date.h"
#include "intuition/intuition.h"
#include "graphics/displayinfo.h"
#include "devices/amiga_devices.h"

/* Clean-room Aminet-inspired Commodities Suite (v47.2):
 *   EdgeSnap    - window edge-drag snapping & quarter/half tiling (inspired by GoSnap/edgesnap)
 *   WinSwitcher - Alt+Tab / Ctrl+Alt+W window & iconified switcher (inspired by Altabber/SWitch)
 *   ClipHistory - 16-slot Unit-0 clipboard ring buffer & paste (inspired by PowerSnap/ClipHist)
 *   ToolsMenu   - configurable quick-launch tools menu (inspired by ToolsMenu)
 *   TitleClock  - configurable titlebar date/seconds/12h/mem formatter (inspired by DateVar/MCP)
 *   MouseAccel  - neutral-default mouse threshold, multiplier & button swap (inspired by Yak/MCP) */

extern ULONG exec_avail_mem(ULONG attrs);
extern ULONG mmu68_free_frames(void);
extern const char *gfx_active_monitor_name(void);

static const char *cxext_gad_str(struct Gadget *g) {
    return (g && g->SpecialInfo) ? (const char *)((struct StringInfo *)g->SpecialInfo)->Buffer : "";
}

static void cxext_insert_text(const char *txt) {
    if (!txt) return;
    const struct KeyMap *km = AskKeyMapDefault();
    for (const char *p = txt; *p; p++) {
        struct InputEvent ev;
        wb_memset(&ev, 0, sizeof(ev));
        if (InvertKeyMap((ULONG)(UBYTE)*p, &ev, km)) {
            ev.ie_NextEvent = NULL;
            AddIEvents(&ev);
        }
    }
}

/* ==================== 1. EdgeSnap ==================== */
static int  g_snap_margin = 16;
static BOOL g_snap_shift_bypass = TRUE;

enum { SNAP_LEFT = 0, SNAP_RIGHT = 1, SNAP_MAX = 2, SNAP_BOTTOM = 3 };

static void edgesnap_apply(struct Window *w, int mode) {
    if (!w || (w->Flags & WFLG_BACKDROP) || w->IsIconified) return;
    struct Screen *scr = intuition_get_wb_screen();
    if (!scr) return;
    LONG top = (LONG)(scr->BarHeight ? scr->BarHeight + 1 : 20);
    LONG sw = (LONG)(scr->Width > 0 ? scr->Width : 640);
    LONG sh = (LONG)(scr->Height > top + 80 ? scr->Height : 480);
    LONG uh = sh - top;
    LONG nx = w->LeftEdge, ny = top, nw = sw, nh = uh;
    if (mode == SNAP_LEFT) {
        nx = 0; ny = top; nw = sw / 2; nh = uh;
    } else if (mode == SNAP_RIGHT) {
        nx = sw / 2; ny = top; nw = sw - (sw / 2); nh = uh;
    } else if (mode == SNAP_MAX) {
        nx = 0; ny = top; nw = sw; nh = uh;
    } else if (mode == SNAP_BOTTOM) {
        nx = 0; ny = top + uh / 2; nw = sw; nh = uh - (uh / 2);
    }
    MoveWindow(w, nx - w->LeftEdge, ny - w->TopEdge);
    if (w->Flags & WFLG_SIZEGADGET) {
        SizeWindow(w, nw - w->Width, nh - w->Height);
    }
    intuition_redraw_all();
}

static void edgesnap_drag_hook(struct Window *w, UWORD qual) {
    if (!w || !wb_cx_is_active("EdgeSnap") || (w->Flags & WFLG_BACKDROP)) return;
    if (g_snap_shift_bypass && (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT))) return;
    struct Screen *scr = intuition_get_wb_screen();
    if (!scr) return;
    LONG top = (LONG)(scr->BarHeight ? scr->BarHeight + 1 : 20);
    LONG sw = (LONG)(scr->Width > 0 ? scr->Width : 640);
    LONG sh = (LONG)(scr->Height > top + 80 ? scr->Height : 480);
    LONG m = (LONG)g_snap_margin;
    if (w->LeftEdge <= m) {
        edgesnap_apply(w, SNAP_LEFT);
    } else if (w->LeftEdge + w->Width >= sw - m) {
        edgesnap_apply(w, SNAP_RIGHT);
    } else if (w->TopEdge <= top + m / 2 && w->TopEdge >= 0) {
        edgesnap_apply(w, SNAP_MAX);
    } else if (w->TopEdge + w->Height >= sh - m) {
        edgesnap_apply(w, SNAP_BOTTOM);
    }
}

static void edgesnap_key_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)ie;
    if (!wb_cx_is_active("EdgeSnap")) return;
    struct Window *aw = intuition_active_window();
    if (aw && co) edgesnap_apply(aw, (int)co->cx_ID);
    *consumed = TRUE;
}

static void edgesnap_pop_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co; (void)ie;
    wb_app_edgesnap_prefs();
    *consumed = TRUE;
}

static void edgesnap_cmd(LONG cmd) {
    if (cmd == CXCMD_APPEAR) wb_app_edgesnap_prefs();
}

typedef struct es_st { struct Gadget *glist; int margin; BOOL on, bypass; } es_st_t;
static void es_close(struct Window *w) {
    es_st_t *st = (es_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void es_draw(struct Window *w, struct RastPort *rp) {
    es_st_t *st = (es_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char buf[64];
    wb_snprintf(buf, sizeof(buf), "Drag edge (%dpx) or Ctrl+Alt+Arrows", st->margin);
    gfx_draw_text_argb(rp, 14, 80, buf, -1, 0xFF002255U, 0, FALSE);
}
static void es_ev(struct Window *w, struct IntuiMessage *m) {
    es_st_t *st = (es_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { es_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) st->on = (gt_get_val(g) != 0);
        else if (g->GadgetID == 2) st->bypass = (gt_get_val(g) != 0);
        else if (g->GadgetID == 3) { st->margin = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 4) {
            g_snap_margin = st->margin;
            g_snap_shift_bypass = st->bypass;
            BrokerCommand("EdgeSnap", st->on ? CXCMD_ENABLE : CXCMD_DISABLE);
            es_close(w);
        } else if (g->GadgetID >= 10 && g->GadgetID <= 13) {
            edgesnap_apply(w, g->GadgetID - 10);
        }
    }
}
void wb_app_edgesnap_prefs(void) {
    es_st_t *st = (es_st_t *)wb_zalloc(sizeof(es_st_t));
    if (!st) return;
    st->on = wb_cx_is_active("EdgeSnap");
    st->bypass = g_snap_shift_bypass;
    st->margin = g_snap_margin;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 14, 24, 18, 18, (STRPTR)"Enable EdgeSnap", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, st->on ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 14, 48, 18, 18, (STRPTR)"Hold Shift to bypass snap", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, st->bypass ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 112, 74, 224, 18, (STRPTR)"Margin (px)", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTSL_Min, 4 }, { GTSL_Max, 48 }, { GTSL_Level, (IPTR)st->margin }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n3, t3);
    struct NewGadget bl = { 14, 120, 78, 22, (STRPTR)"Left Half", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bl, NULL);
    struct NewGadget br = { 98, 120, 78, 22, (STRPTR)"Right Half", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &br, NULL);
    struct NewGadget bm = { 182, 120, 78, 22, (STRPTR)"Maximize", NULL, 12, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bm, NULL);
    struct NewGadget bb = { 266, 120, 78, 22, (STRPTR)"Bottom", NULL, 13, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bb, NULL);
    struct NewGadget bu = { 132, 150, 96, 22, (STRPTR)"Use", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bu, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 48 }, { WA_Top, 56 }, { WA_Width, 368 }, { WA_Height, 200 },
        { WA_Title, (IPTR)"EdgeSnap Prefs" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = es_draw; w->OnEvent = es_ev; w->OnClose = es_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== 2. WinSwitcher ==================== */
static void winsw_pop_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co; (void)ie;
    wb_app_winswitcher();
    *consumed = TRUE;
}
static void winsw_cmd(LONG cmd) {
    if (cmd == CXCMD_APPEAR) wb_app_winswitcher();
}

#define WS_MAX_WINS 24
typedef struct ws_st {
    struct Window *self_win;
    struct Window *wins[WS_MAX_WINS];
    char labels[WS_MAX_WINS + 1][72];
    const char *ptrs[WS_MAX_WINS + 1];
    int count, sel;
    struct Gadget *glist, *g_list;
} ws_st_t;

static struct Window *g_winsw_win = NULL;

static BOOL ws_win_is_live(struct Window *target) {
    if (!target) return FALSE;
    struct Window *all[64];
    int n = intuition_get_window_list(all, 64);
    for (int i = 0; i < n; i++) {
        if (all[i] == target) return TRUE;
    }
    return FALSE;
}

static void ws_refresh(ws_st_t *ws) {
    struct Window *all[WS_MAX_WINS + 1];
    int total = intuition_get_window_list(all, WS_MAX_WINS + 1);
    ws->count = 0;
    for (int i = 0; i < total && ws->count < WS_MAX_WINS; i++) {
        struct Window *tw = all[i];
        if (!tw || tw == ws->self_win) continue;
        ws->wins[ws->count] = tw;
        const char *ttl = (tw->Title) ? tw->Title : "(untitled)";
        wb_snprintf(ws->labels[ws->count], sizeof(ws->labels[ws->count]), "%s%s (%dx%d)",
                    tw->IsIconified ? "[Icon] " : "", ttl,
                    (int)tw->Width, (int)tw->Height);
        ws->ptrs[ws->count] = ws->labels[ws->count];
        ws->count++;
    }
    ws->ptrs[ws->count] = NULL;
    if (ws->sel < 0) ws->sel = 0;
    if (ws->sel >= ws->count) ws->sel = (ws->count > 0) ? ws->count - 1 : 0;
    gt_gadget_ext_t *lex = gt_ensure_ext(ws->g_list);
    if (lex) {
        lex->gt_ListData = ws->ptrs;
        lex->gt_ListCount = ws->count;
        lex->gt_Value = ws->sel;
    }
}
static void ws_close(struct Window *w) {
    if (!w) return;
    ws_st_t *ws = (ws_st_t *)w->UserData;
    struct Gadget *gl = ws ? ws->glist : NULL;
    w->UserData = NULL;
    w->OnClose = NULL;
    w->OnEvent = NULL;
    if (g_winsw_win == w) g_winsw_win = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (ws) wb_free(ws);
}
static void ws_ev(struct Window *w, struct IntuiMessage *m) {
    ws_st_t *ws = (ws_st_t *)w->UserData;
    if (!ws) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ws_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { ws->sel = (int)gt_get_val(g); }
        else if (g->GadgetID == 6) { ws_refresh(ws); }
        else if (ws->sel >= 0 && ws->sel < ws->count) {
            struct Window *tw = ws->wins[ws->sel];
            if (!ws_win_is_live(tw)) { ws_refresh(ws); intuition_redraw_window(w); return; }
            if (g->GadgetID == 2) {
                if (tw->IsIconified) UniconifyWindow(tw);
                WindowToFront(tw);
                ActivateWindow(tw);
                intuition_redraw_all();
                return;
            } else if (g->GadgetID == 3) {
                if (tw->IsIconified) UniconifyWindow(tw);
                ws_refresh(ws);
            } else if (g->GadgetID == 4) {
                if (!tw->IsIconified) IconifyWindow(tw);
                ws_refresh(ws);
            } else if (g->GadgetID == 5 && tw != w) {
                if (tw->OnClose) tw->OnClose(tw);
                else if (tw->OnEvent || tw->UserPort) intuition_post_msg(tw, IDCMP_CLOSEWINDOW, 0, 0, NULL);
                else CloseWindow(tw);
                ws_refresh(ws);
            }
        }
        intuition_redraw_window(w);
    }
}
void wb_app_winswitcher(void) {
    if (g_winsw_win && ws_win_is_live(g_winsw_win)) {
        ws_st_t *ws = (ws_st_t *)g_winsw_win->UserData;
        if (g_winsw_win->IsIconified) UniconifyWindow(g_winsw_win);
        WindowToFront(g_winsw_win);
        ActivateWindow(g_winsw_win);
        if (ws) ws_refresh(ws);
        intuition_redraw_all();
        return;
    }
    ws_st_t *ws = (ws_st_t *)wb_zalloc(sizeof(ws_st_t));
    if (!ws) return;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget nl = { 14, 24, 344, 134, NULL, NULL, 1, 0, NULL, NULL };
    g = ws->g_list = CreateGadgetA(LISTVIEW_KIND, g, &nl, NULL);
    struct NewGadget b1 = { 14, 166, 64, 22, (STRPTR)"Switch", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b1, NULL);
    struct NewGadget b2 = { 82, 166, 72, 22, (STRPTR)"Unicon", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b2, NULL);
    struct NewGadget b3 = { 158, 166, 66, 22, (STRPTR)"Iconify", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b3, NULL);
    struct NewGadget b4 = { 228, 166, 60, 22, (STRPTR)"Close", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b4, NULL);
    struct NewGadget b5 = { 292, 166, 66, 22, (STRPTR)"Refresh", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &b5, NULL);
    ws->glist = glist;
    ws_refresh(ws);
    struct TagItem wt[] = {
        { WA_Left, 434 }, { WA_Top, 56 }, { WA_Width, 382 }, { WA_Height, 214 },
        { WA_Title, (IPTR)"WinSwitcher (Alt+Tab)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)ws }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->OnEvent = ws_ev;
        w->OnClose = ws_close;
        ws->self_win = w;
        g_winsw_win = w;
        ws_refresh(ws);
    } else {
        FreeGadgets(glist);
        wb_free(ws);
    }
    intuition_redraw_all();
}

/* ==================== 3. ClipHistory ==================== */
void wb_clip_inject_text(const char *txt) {
    if (txt && txt[0]) cxext_insert_text(txt);
}

static void clip_capture_hook(int unit, const void *data, ULONG len) {
    (void)unit; (void)data; (void)len;
    /* Kernel clipboard engine now records full 64-entry history directly */
}

static void clip_pop_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co; (void)ie;
    wb_app_clipmanager("");
    *consumed = TRUE;
}

static void clip_cmd(LONG cmd) {
    if (cmd == CXCMD_APPEAR) {
        wb_app_clipmanager("");
    } else if (cmd == CXCMD_DISABLE) {
        struct SysClipPrefs p;
        sys_clip_get_prefs(&p);
        p.paused = 1U;
        (void)sys_clip_set_prefs(&p, FALSE);
    } else if (cmd == CXCMD_ENABLE) {
        struct SysClipPrefs p;
        sys_clip_get_prefs(&p);
        p.paused = 0U;
        (void)sys_clip_set_prefs(&p, FALSE);
    }
}

void wb_app_cliphistory(void) {
    wb_app_clipmanager("");
}

/* ==================== 4. ToolsMenu ==================== */
#define TM_MAX_ITEMS 12
typedef struct tm_item { char label[32]; char cmd[48]; } tm_item_t;
static tm_item_t g_tm_items[TM_MAX_ITEMS];
static int g_tm_count = 0;
static BOOL g_tm_loaded = FALSE;

static void tm_load_defaults(void) {
    static const char *const defs[][2] = {
        { "AmigaShell", "Shell" },
        { "Exchange",   "Exchange" },
        { "MultiView",  "MultiView" },
        { "TextEdit",   "TextEdit" },
        { "Calculator", "Calculator" },
        { "AmigaWeb",   "AmigaWeb" },
        { "Clock",      "Clock" },
        { "ScreenMode", "ScreenMode" },
    };
    g_tm_count = 0;
    for (int i = 0; i < 8; i++) {
        wb_strcpy(g_tm_items[i].label, defs[i][0]);
        wb_strcpy(g_tm_items[i].cmd, defs[i][1]);
        g_tm_count++;
    }
}
static void tm_load(void) {
    if (g_tm_loaded) return;
    g_tm_loaded = TRUE;
    tm_load_defaults();
    uint8_t *buf = NULL; uint32_t len = 0;
    if (wb_file_read_all("ENVARC:ToolsMenu.cfg", &buf, &len) != 0 || !buf || len == 0) {
        if (buf) wb_free(buf);
        return;
    }
    int cnt = 0;
    const char *p = (const char *)buf, *end = p + len;
    while (p < end && cnt < TM_MAX_ITEMS) {
        const char *nl = p;
        while (nl < end && *nl != '\n' && *nl != '\r') nl++;
        if (nl > p) {
            char line[96];
            size_t ll = (size_t)(nl - p);
            if (ll >= sizeof(line)) ll = sizeof(line) - 1;
            wb_memcpy(line, p, ll); line[ll] = '\0';
            char *bar = NULL;
            for (char *q = line; *q; q++) { if (*q == '|') { bar = q; break; } }
            if (bar) {
                *bar = '\0';
                wb_strncpy(g_tm_items[cnt].label, line, sizeof(g_tm_items[0].label) - 1);
                wb_strncpy(g_tm_items[cnt].cmd, bar + 1, sizeof(g_tm_items[0].cmd) - 1);
                cnt++;
            }
        }
        p = nl;
        while (p < end && (*p == '\n' || *p == '\r')) p++;
    }
    if (cnt > 0) g_tm_count = cnt;
    wb_free(buf);
}
static void tm_save(void) {
    char *out = (char *)wb_zalloc(TM_MAX_ITEMS * 96U);
    if (!out) return;
    int pos = 0;
    for (int i = 0; i < g_tm_count; i++) {
        int n = wb_snprintf(out + pos, (size_t)(TM_MAX_ITEMS * 96 - pos), "%s|%s\n",
                            g_tm_items[i].label, g_tm_items[i].cmd);
        if (n > 0) pos += n;
    }
    wb_file_write_all("ENVARC:ToolsMenu.cfg", out, (uint32_t)pos);
    wb_free(out);
}
static void tm_pop_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co; (void)ie;
    wb_app_toolsmenu();
    *consumed = TRUE;
}
static void tm_cmd(LONG cmd) {
    if (cmd == CXCMD_APPEAR) wb_app_toolsmenu();
}

typedef struct tm_st {
    char labels[TM_MAX_ITEMS + 1][64];
    const char *ptrs[TM_MAX_ITEMS + 1];
    int sel;
    struct Gadget *glist, *g_list, *g_lbl, *g_cmd;
} tm_st_t;

static void tm_refresh(tm_st_t *ts) {
    for (int i = 0; i < g_tm_count && i < TM_MAX_ITEMS; i++) {
        wb_snprintf(ts->labels[i], sizeof(ts->labels[i]), "%-14s -> %s", g_tm_items[i].label, g_tm_items[i].cmd);
        ts->ptrs[i] = ts->labels[i];
    }
    ts->ptrs[g_tm_count] = NULL;
    if (ts->sel >= g_tm_count) ts->sel = (g_tm_count > 0) ? g_tm_count - 1 : 0;
    gt_gadget_ext_t *lex = gt_ensure_ext(ts->g_list);
    if (lex) {
        lex->gt_ListData = ts->ptrs;
        lex->gt_ListCount = g_tm_count;
        lex->gt_Value = ts->sel;
    }
}
static void tm_close(struct Window *w) {
    tm_st_t *ts = (tm_st_t *)w->UserData; struct Gadget *gl = ts ? ts->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (ts) wb_free(ts);
}
static void tm_ev(struct Window *w, struct IntuiMessage *m) {
    tm_st_t *ts = (tm_st_t *)w->UserData;
    if (!ts) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { tm_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { ts->sel = (int)gt_get_val(g); }
        else if (g->GadgetID == 2 && ts->sel >= 0 && ts->sel < g_tm_count) {
            if (wb_stricmp(g_tm_items[ts->sel].cmd, "Shell") == 0) wb_shell_open();
            else wb_launch_named_app(g_tm_items[ts->sel].cmd, NULL);
        } else if (g->GadgetID == 3 && g_tm_count < TM_MAX_ITEMS) {
            const char *lbl = cxext_gad_str(ts->g_lbl);
            const char *cmd = cxext_gad_str(ts->g_cmd);
            if (lbl[0] && cmd[0]) {
                wb_strncpy(g_tm_items[g_tm_count].label, lbl, sizeof(g_tm_items[0].label) - 1);
                wb_strncpy(g_tm_items[g_tm_count].cmd, cmd, sizeof(g_tm_items[0].cmd) - 1);
                g_tm_count++;
                tm_refresh(ts);
            }
        } else if (g->GadgetID == 4 && g_tm_count > 0 && ts->sel >= 0 && ts->sel < g_tm_count) {
            for (int i = ts->sel; i < g_tm_count - 1; i++) g_tm_items[i] = g_tm_items[i + 1];
            g_tm_count--;
            tm_refresh(ts);
        } else if (g->GadgetID == 5) {
            tm_save();
        }
        intuition_redraw_window(w);
    }
}
void wb_app_toolsmenu(void) {
    tm_load();
    tm_st_t *ts = (tm_st_t *)wb_zalloc(sizeof(tm_st_t));
    if (!ts) return;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget nl = { 14, 24, 344, 112, NULL, NULL, 1, 0, NULL, NULL };
    g = ts->g_list = CreateGadgetA(LISTVIEW_KIND, g, &nl, NULL);
    struct NewGadget nlb = { 62, 144, 116, 22, (STRPTR)"Label", NULL, 10, 0, NULL, NULL };
    struct TagItem tlb[] = { { GTST_String, (IPTR)"Notepad" }, { GTST_MaxChars, 31 }, { TAG_DONE, 0 } };
    g = ts->g_lbl = CreateGadgetA(STRING_KIND, g, &nlb, tlb);
    struct NewGadget ncm = { 230, 144, 128, 22, (STRPTR)"Cmd", NULL, 11, 0, NULL, NULL };
    struct TagItem tcm[] = { { GTST_String, (IPTR)"TextEdit" }, { GTST_MaxChars, 47 }, { TAG_DONE, 0 } };
    g = ts->g_cmd = CreateGadgetA(STRING_KIND, g, &ncm, tcm);
    struct NewGadget b1 = { 14, 174, 80, 22, (STRPTR)"Launch", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b1, NULL);
    struct NewGadget b2 = { 102, 174, 80, 22, (STRPTR)"Add", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b2, NULL);
    struct NewGadget b3 = { 190, 174, 80, 22, (STRPTR)"Remove", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b3, NULL);
    struct NewGadget b4 = { 278, 174, 80, 22, (STRPTR)"Save", NULL, 5, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &b4, NULL);
    ts->glist = glist;
    tm_refresh(ts);
    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 180 }, { WA_Width, 382 }, { WA_Height, 224 },
        { WA_Title, (IPTR)"ToolsMenu (Ctrl+Alt+T)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)ts }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnEvent = tm_ev; w->OnClose = tm_close; }
    else { FreeGadgets(glist); wb_free(ts); }
    intuition_redraw_all();
}

/* ==================== 5. TitleClock ==================== */
static BOOL g_tc_show_date = TRUE;
static BOOL g_tc_show_seconds = TRUE;
static BOOL g_tc_use_12h = FALSE;
static BOOL g_tc_show_mem = TRUE;

void wb_titleclock_format(char *buf, int cap) {
    if (!buf || cap < 16) return;
    struct ClockData cd;
    ULONG ep = wb_unix_time();
    ULONG am = (ep > 252460800U) ? (ep - 252460800U) : 0;
    Amiga2Date(am, &cd);
    ULONG mid = 0, mw = 0, mh = 0, mf = 0; UBYTE md = 32; WORD ox = 0, oy = 0;
    gfx_get_active_mode(&mid, &mw, &mh, &md, &mf, &ox, &oy);
    const char *mname = gfx_active_monitor_name();
    char mshort[16];
    wb_strncpy(mshort, mname ? mname : "RTG", 15); mshort[15] = '\0';
    if (wb_strcmp(mshort, "RTG_GOP") == 0) wb_strcpy(mshort, "RTG");

    char mem_part[32] = "";
    if (g_tc_show_mem) {
        ULONG exec_mb = exec_avail_mem(MEMF_ANY) / (1024U * 1024U);
        ULONG posix_mb = (mmu68_free_frames() * 4096U) / (1024U * 1024U);
        wb_snprintf(mem_part, sizeof(mem_part), " E:%uM P:%uM", (unsigned)exec_mb, (unsigned)posix_mb);
    }
    char date_part[24] = "";
    if (g_tc_show_date) {
        wb_snprintf(date_part, sizeof(date_part), " %02u-%02u", (unsigned)cd.month, (unsigned)cd.mday);
    }
    char time_part[24];
    if (g_tc_use_12h) {
        unsigned hr = cd.hour % 12U;
        if (hr == 0) hr = 12U;
        const char *ap = (cd.hour >= 12U) ? "PM" : "AM";
        if (g_tc_show_seconds) wb_snprintf(time_part, sizeof(time_part), " %u:%02u:%02u%s", hr, (unsigned)cd.min, (unsigned)cd.sec, ap);
        else wb_snprintf(time_part, sizeof(time_part), " %u:%02u%s", hr, (unsigned)cd.min, ap);
    } else {
        if (g_tc_show_seconds) wb_snprintf(time_part, sizeof(time_part), " %02u:%02u:%02u", (unsigned)cd.hour, (unsigned)cd.min, (unsigned)cd.sec);
        else wb_snprintf(time_part, sizeof(time_part), " %02u:%02u", (unsigned)cd.hour, (unsigned)cd.min);
    }
    wb_snprintf(buf, (size_t)cap, "[%s %ux%u]%s%s%s", mshort, (unsigned)mw, (unsigned)mh, mem_part, date_part, time_part);
}

static void tc_cmd(LONG cmd) {
    if (cmd == CXCMD_APPEAR) wb_app_titleclock_prefs();
}

typedef struct tc_st { struct Gadget *glist; BOOL dt, sec, h12, mem; } tc_st_t;
static void tc_close(struct Window *w) {
    tc_st_t *st = (tc_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void tc_ev(struct Window *w, struct IntuiMessage *m) {
    tc_st_t *st = (tc_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { tc_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) st->dt = (gt_get_val(g) != 0);
        else if (g->GadgetID == 2) st->sec = (gt_get_val(g) != 0);
        else if (g->GadgetID == 3) st->h12 = (gt_get_val(g) != 0);
        else if (g->GadgetID == 4) st->mem = (gt_get_val(g) != 0);
        else if (g->GadgetID == 5) {
            g_tc_show_date = st->dt;
            g_tc_show_seconds = st->sec;
            g_tc_use_12h = st->h12;
            g_tc_show_mem = st->mem;
            char preview[96];
            wb_titleclock_format(preview, (int)sizeof(preview));
            intuition_set_screen_bar_info(preview);
            wb_desktop_redraw_all();
            tc_close(w);
        }
    }
}
void wb_app_titleclock_prefs(void) {
    tc_st_t *st = (tc_st_t *)wb_zalloc(sizeof(tc_st_t));
    if (!st) return;
    st->dt = g_tc_show_date; st->sec = g_tc_show_seconds; st->h12 = g_tc_use_12h; st->mem = g_tc_show_mem;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 26, 18, 18, (STRPTR)"Show Date (MM-DD)", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, st->dt ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 52, 18, 18, (STRPTR)"Show Seconds", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, st->sec ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 78, 18, 18, (STRPTR)"12-Hour Clock (AM/PM)", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->h12 ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget n4 = { 16, 104, 18, 18, (STRPTR)"Show Free Memory", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, st->mem ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);
    struct NewGadget n5 = { 100, 138, 92, 22, (STRPTR)"Use", NULL, 5, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 444 }, { WA_Top, 286 }, { WA_Width, 310 }, { WA_Height, 192 },
        { WA_Title, (IPTR)"TitleClock Prefs" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnEvent = tc_ev; w->OnClose = tc_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== 6. MouseAccel ==================== */
static int  g_ma_thresh = 0;   /* Neutral default: 0 */
static int  g_ma_mult = 1;     /* Neutral default: 1x */
static BOOL g_ma_swap = FALSE; /* Neutral default: normal L/R buttons */
static const char *const g_ma_mults[5] = { "1x", "2x", "3x", "4x", NULL };

static void ma_apply(void) {
    intuition_set_mouse_accel(g_ma_thresh, g_ma_mult);
    intuition_set_button_swap(g_ma_swap);
}
static void ma_cmd(LONG cmd) {
    if (cmd == CXCMD_APPEAR) wb_app_mouseaccel_prefs();
}

typedef struct ma_st { struct Gadget *glist; int thresh, mult_idx; BOOL swap; } ma_st_t;
static void ma_close(struct Window *w) {
    ma_st_t *st = (ma_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void ma_draw(struct Window *w, struct RastPort *rp) {
    ma_st_t *st = (ma_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[64];
    wb_snprintf(b, sizeof(b), "Threshold: %d px   Multiplier: %dx", st->thresh, st->mult_idx + 1);
    gfx_draw_text_argb(rp, 14, 90, b, -1, 0xFF002255U, 0, FALSE);
}
static void ma_ev(struct Window *w, struct IntuiMessage *m) {
    ma_st_t *st = (ma_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ma_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { st->thresh = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 2) { st->mult_idx = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 3) { st->swap = (gt_get_val(g) != 0); }
        else if (g->GadgetID == 4) {
            g_ma_thresh = st->thresh;
            g_ma_mult = st->mult_idx + 1;
            g_ma_swap = st->swap;
            ma_apply();
            ma_close(w);
        } else if (g->GadgetID == 5) {
            g_ma_thresh = 0; g_ma_mult = 1; g_ma_swap = FALSE;
            ma_apply();
            ma_close(w);
        }
    }
}
void wb_app_mouseaccel_prefs(void) {
    ma_st_t *st = (ma_st_t *)wb_zalloc(sizeof(ma_st_t));
    if (!st) return;
    st->thresh = g_ma_thresh; st->mult_idx = g_ma_mult - 1; st->swap = g_ma_swap;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 108, 28, 190, 18, (STRPTR)"Threshold", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTSL_Min, 0 }, { GTSL_Max, 16 }, { GTSL_Level, (IPTR)st->thresh }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n1, t1);
    struct NewGadget n2 = { 108, 56, 190, 22, (STRPTR)"Multiplier", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (IPTR)g_ma_mults }, { GTCY_Active, (IPTR)st->mult_idx }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 86, 18, 18, (STRPTR)"Swap Left/Right Buttons", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->swap ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget n4 = { 16, 128, 100, 22, (STRPTR)"Use", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 198, 128, 100, 22, (STRPTR)"Reset", NULL, 5, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 196 }, { WA_Width, 326 }, { WA_Height, 184 },
        { WA_Title, (IPTR)"MouseAccel Prefs" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ma_draw; w->OnEvent = ma_ev; w->OnClose = ma_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Registration ==================== */
static void attach_hotkey(struct CxObj *broker, const char *desc,
                          void (*fn)(struct CxObj *, struct InputEvent *, BOOL *), LONG id) {
    if (!broker || !desc || !desc[0]) return;
    struct CxObj *flt = CxFilter(desc);
    if (!flt) return;
    AttachCxObj(flt, cx_create_internal_custom(fn, id));
    AttachCxObj(broker, flt);
}

static void mm_cmd(LONG cmd) {
    if (cmd == CXCMD_APPEAR) wb_app_prefs_menu();
    else if (cmd == CXCMD_ENABLE) intuition_set_magicmenu_active(TRUE);
    else if (cmd == CXCMD_DISABLE) intuition_set_magicmenu_active(FALSE);
}

static void mm_pop_fn(struct CxObj *o, struct InputEvent *ie, BOOL *sw) {
    (void)o; (void)ie;
    wb_app_prefs_menu();
    if (sw) *sw = TRUE;
}

/* ==================== 8. MailtoHandler ==================== */
#ifdef PFS3_FREESTANDING
extern int dos_mailto_get_status(char *out, size_t cap);
extern int dos_mailto_dispatch(const char *uri, const char *body, uint32_t body_len);
#endif

typedef struct mh_st {
    struct Gadget *glist;
    struct Gadget *g_list;
    struct List    labels;
    char           lines[8][96];
    struct Node    nodes[8];
} mh_st_t;

static void mh_refresh(mh_st_t *ms) {
    if (!ms) return;
    wb_memset(&ms->labels, 0, sizeof(ms->labels));
    ms->labels.lh_Head = (struct Node *)&ms->labels.lh_Tail;
    ms->labels.lh_Tail = NULL;
    ms->labels.lh_TailPred = (struct Node *)&ms->labels.lh_Head;

    char raw[768];
    raw[0] = '\0';
#ifdef PFS3_FREESTANDING
    (void)dos_mailto_get_status(raw, sizeof(raw));
#else
    wb_strcpy(raw, "Handler:    MAILTO: v47.1\nCommodity:  MailtoHandler (Active)\nClient:     Aerion (Standby)\n");
#endif
    int li = 0;
    const char *p = raw;
    while (*p && li < 8) {
        size_t ci = 0;
        while (*p && *p != '\n' && ci + 1 < sizeof(ms->lines[0])) ms->lines[li][ci++] = *p++;
        ms->lines[li][ci] = '\0';
        if (*p == '\n') p++;
        ms->nodes[li].ln_Name = ms->lines[li];
        ms->nodes[li].ln_Succ = (struct Node *)&ms->labels.lh_Tail;
        ms->nodes[li].ln_Pred = ms->labels.lh_TailPred;
        ms->labels.lh_TailPred->ln_Succ = &ms->nodes[li];
        ms->labels.lh_TailPred = &ms->nodes[li];
        li++;
    }
    if (ms->g_list) {
        struct TagItem t[2] = { { GTLV_Labels, (IPTR)&ms->labels }, { TAG_DONE, 0 } };
        GT_SetGadgetAttrsA(ms->g_list, NULL, NULL, t);
    }
}

static void mh_close(struct Window *w) {
    mh_st_t *ms = w ? (mh_st_t *)w->UserData : NULL;
    if (ms) {
        if (ms->glist) FreeGadgets(ms->glist);
        wb_free(ms);
    }
}

static void mh_ev(struct Window *w, struct IntuiMessage *m) {
    mh_st_t *ms = w ? (mh_st_t *)w->UserData : NULL;
    if (!ms || !m) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { CloseWindow(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        if (gid == 2) {
            wb_app_aerion("");
        } else if (gid == 3) {
#ifdef PFS3_FREESTANDING
            (void)dos_mailto_dispatch("mailto:dev@amiga.org?subject=MailtoHandler%20Test", "Dispatched via MailtoHandler commodity.\n", 40U);
#endif
            mh_refresh(ms);
        } else if (gid == 4) {
            mh_refresh(ms);
        }
        intuition_redraw_window(w);
    }
}

void wb_app_mailtohandler(void) {
    mh_st_t *ms = (mh_st_t *)wb_zalloc(sizeof(mh_st_t));
    if (!ms) return;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget nl = { 14, 24, 384, 128, NULL, NULL, 1, 0, NULL, NULL };
    g = ms->g_list = CreateGadgetA(LISTVIEW_KIND, g, &nl, NULL);
    struct NewGadget b1 = { 14, 160, 122, 22, (STRPTR)"Launch Aerion", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b1, NULL);
    struct NewGadget b2 = { 144, 160, 134, 22, (STRPTR)"Test MAILTO:", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b2, NULL);
    struct NewGadget b3 = { 286, 160, 112, 22, (STRPTR)"Refresh", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &b3, NULL);
    ms->glist = glist;
    mh_refresh(ms);
    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 140 }, { WA_Width, 412 }, { WA_Height, 198 },
        { WA_Title, (IPTR)"MailtoHandler (Ctrl+Alt+E)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)ms }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnEvent = mh_ev; w->OnClose = mh_close; }
    else { FreeGadgets(glist); wb_free(ms); }
    intuition_redraw_all();
}

static void mailto_cmd(LONG cmd) {
    if (cmd == CXCMD_APPEAR) wb_app_mailtohandler();
}

static void mailto_pop_fn(struct CxObj *o, struct InputEvent *ie, BOOL *sw) {
    (void)o; (void)ie;
    wb_app_mailtohandler();
    if (sw) *sw = TRUE;
}

void wb_commodities_ext_register(void) {
    tm_load();
    ma_apply();
    sys_clip_set_hook(clip_capture_hook);
    intuition_set_win_snap_hook(edgesnap_drag_hook);

    static const struct {
        const char *name, *title, *descr, *popkey;
        BYTE pri;
        void (*cmd)(LONG);
    } exts[] = {
        { "EdgeSnap",      "EdgeSnap v47",      "Window edge snapping & tiling",            "ctrl alt s",  2, edgesnap_cmd },
        { "WinSwitcher",   "WinSwitcher v47",   "Alt+Tab window & icon switcher",           "lalt tab",    2, winsw_cmd },
        { "ClipHistory",   "ClipHistory v47",   "16-slot clipboard ring & paste",           "ctrl alt v",  1, clip_cmd },
        { "ToolsMenu",     "ToolsMenu v47",     "Custom quick-launch tools menu",           "ctrl alt t",  1, tm_cmd },
        { "TitleClock",    "TitleClock v47",    "Titlebar date/sec/12h/mem format",         "",            0, tc_cmd },
        { "MouseAccel",    "MouseAccel v47",    "Threshold, accel & button swap",           "",            0, ma_cmd },
        { "MagicMenu",     "MagicMenu v47",     "Pop-up 3D sticky menus at pointer",        "ctrl alt m",  3, mm_cmd },
        { "MailtoHandler", "MailtoHandler v47", "Routes mailto: & MAILTO: to Aerion",       "ctrl alt e",  1, mailto_cmd },
    };
    LONG err = 0;
    for (int i = 0; i < 8; i++) {
        struct NewBroker nb;
        wb_memset(&nb, 0, sizeof(nb));
        nb.nb_Version = NB_VERSION;
        nb.nb_Name = exts[i].name;
        nb.nb_Title = exts[i].title;
        nb.nb_Descr = exts[i].descr;
        nb.nb_Flags = COF_SHOW_HIDE;
        nb.nb_Pri = exts[i].pri;
        struct CxObj *b = CxBroker(&nb, &err);
        if (!b) continue;
        b->cx_OnCommand = exts[i].cmd;
        if (exts[i].popkey && exts[i].popkey[0]) cx_set_broker_popkey(exts[i].name, exts[i].popkey);

        if (i == 0) {
            attach_hotkey(b, "ctrl alt s", edgesnap_pop_fn, 9);
            attach_hotkey(b, "ctrl alt left", edgesnap_key_fn, SNAP_LEFT);
            attach_hotkey(b, "ctrl alt right", edgesnap_key_fn, SNAP_RIGHT);
            attach_hotkey(b, "ctrl alt up", edgesnap_key_fn, SNAP_MAX);
            attach_hotkey(b, "ctrl alt down", edgesnap_key_fn, SNAP_BOTTOM);
        } else if (i == 1) {
            attach_hotkey(b, "lalt tab", winsw_pop_fn, 1);
            attach_hotkey(b, "ctrl alt w", winsw_pop_fn, 2);
        } else if (i == 2) {
            attach_hotkey(b, "ctrl alt v", clip_pop_fn, 1);
        } else if (i == 3) {
            attach_hotkey(b, "ctrl alt t", tm_pop_fn, 1);
        } else if (i == 6) {
            attach_hotkey(b, "ctrl alt m", mm_pop_fn, 1);
        } else if (i == 7) {
            attach_hotkey(b, "ctrl alt e", mailto_pop_fn, 1);
        }
        ActivateCxObj(b, 1);
    }
}
