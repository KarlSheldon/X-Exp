#include "wb_port.h"
#include "workbench_apps.h"
#include "libraries/commodities.h"
#include "libraries/gadtools.h"
#include "libraries/keymap.h"
#include "intuition/intuition.h"
#include "graphics/layers.h"
#include "graphics/displayinfo.h"

/* Clean-room Workbench 3.1/3.2 Standard Commodities (v47.2):
 *   Exchange, AutoPoint, ClickToFront, Blanker, MouseBlanker,
 *   NoCapsLock, FKey, CrossDOS, DefIcons, IHelp */

static BOOL g_crossdos_on = TRUE;
static BOOL g_crossdos_crlf = FALSE;
static BOOL g_blanker_enabled = FALSE;
static int  g_blanker_timeout_s = 300; /* Safe default >= 300s so automated screenshots never blank */
static int  g_blanker_mode = 0;        /* 0=Starfield+Boing, 1=Matrix Rain, 2=Plasma Waves, 3=Black DPMS */
static int  g_boing_x = 120, g_boing_y = 100, g_boing_dx = 4, g_boing_dy = 3;
static ULONG g_blanker_frame = 0;

/* ClickToFront configurable state */
static int  g_ctf_qual_idx = 0; /* 0=None, 1=Shift, 2=Alt, 3=Ctrl */
static BOOL g_ctf_single_click = FALSE;
static BOOL g_ctf_shift_back = TRUE;

static void ctf_apply_opts(void) {
    UWORD qm = 0;
    if (g_ctf_qual_idx == 1) qm = IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT;
    else if (g_ctf_qual_idx == 2) qm = IEQUALIFIER_LALT | IEQUALIFIER_RALT;
    else if (g_ctf_qual_idx == 3) qm = IEQUALIFIER_CONTROL;
    intuition_set_clicktofront_opts(qm, g_ctf_single_click, g_ctf_shift_back);
}

/* FKey configurable table (up to 12 bindings, persisted to ENVARC:FKey.prefs) */
#define MAX_FKEYS 12
enum { FK_ACT_RUN = 0, FK_ACT_CYCLE = 1, FK_ACT_TEXT = 2 };

typedef struct fkey_entry {
    char key[28];
    int  action;
    char arg[64];
} fkey_entry_t;

static fkey_entry_t g_fkeys[MAX_FKEYS];
static int g_fkey_count = 0;
static BOOL g_fkeys_loaded = FALSE;

static void fkey_load_defaults(void) {
    g_fkey_count = 0;
    wb_strcpy(g_fkeys[0].key, "shift f1"); g_fkeys[0].action = FK_ACT_RUN;   wb_strcpy(g_fkeys[0].arg, "Shell");
    wb_strcpy(g_fkeys[1].key, "shift f2"); g_fkeys[1].action = FK_ACT_RUN;   wb_strcpy(g_fkeys[1].arg, "Clock");
    wb_strcpy(g_fkeys[2].key, "shift f3"); g_fkeys[2].action = FK_ACT_RUN;   wb_strcpy(g_fkeys[2].arg, "Calculator");
    wb_strcpy(g_fkeys[3].key, "shift f4"); g_fkeys[3].action = FK_ACT_RUN;   wb_strcpy(g_fkeys[3].arg, "ScreenMode");
    wb_strcpy(g_fkeys[4].key, "shift f5"); g_fkeys[4].action = FK_ACT_CYCLE; wb_strcpy(g_fkeys[4].arg, "");
    wb_strcpy(g_fkeys[5].key, "shift f6"); g_fkeys[5].action = FK_ACT_TEXT;  wb_strcpy(g_fkeys[5].arg, "AmigaOS 3.2");
    g_fkey_count = 6;
}

static void fkey_load_prefs(void) {
    if (g_fkeys_loaded) return;
    g_fkeys_loaded = TRUE;
    fkey_load_defaults();
    uint8_t *buf = NULL; uint32_t len = 0;
    if (wb_file_read_all("ENVARC:FKey.prefs", &buf, &len) != 0 || !buf || len == 0) {
        if (buf) wb_free(buf);
        return;
    }
    int cnt = 0;
    const char *p = (const char *)buf;
    const char *end = p + len;
    while (p < end && cnt < MAX_FKEYS) {
        const char *nl = p;
        while (nl < end && *nl != '\n' && *nl != '\r') nl++;
        if (nl > p) {
            char line[128];
            size_t ll = (size_t)(nl - p);
            if (ll >= sizeof(line)) ll = sizeof(line) - 1;
            wb_memcpy(line, p, ll); line[ll] = '\0';
            char *bar1 = NULL, *bar2 = NULL;
            for (char *q = line; *q; q++) {
                if (*q == '|') {
                    if (!bar1) bar1 = q;
                    else if (!bar2) { bar2 = q; break; }
                }
            }
            if (bar1 && bar2) {
                *bar1 = '\0'; *bar2 = '\0';
                wb_strncpy(g_fkeys[cnt].key, line, sizeof(g_fkeys[cnt].key) - 1);
                g_fkeys[cnt].key[sizeof(g_fkeys[cnt].key) - 1] = '\0';
                g_fkeys[cnt].action = wb_atoi(bar1 + 1);
                wb_strncpy(g_fkeys[cnt].arg, bar2 + 1, sizeof(g_fkeys[cnt].arg) - 1);
                g_fkeys[cnt].arg[sizeof(g_fkeys[cnt].arg) - 1] = '\0';
                cnt++;
            }
        }
        p = nl;
        while (p < end && (*p == '\n' || *p == '\r')) p++;
    }
    if (cnt > 0) g_fkey_count = cnt;
    wb_free(buf);
}

static void fkey_save_prefs(void) {
    char *out = (char *)wb_zalloc(MAX_FKEYS * 128U);
    if (!out) return;
    int pos = 0;
    for (int i = 0; i < g_fkey_count; i++) {
        int n = wb_snprintf(out + pos, (size_t)(MAX_FKEYS * 128 - pos), "%s|%d|%s\n",
                            g_fkeys[i].key, g_fkeys[i].action, g_fkeys[i].arg);
        if (n > 0) pos += n;
    }
    wb_file_write_all("ENVARC:FKey.prefs", out, (uint32_t)pos);
    wb_free(out);
}

static void cx_insert_text(const char *txt) {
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

static void cx_cycle_windows(void) {
    struct Window *wins[24];
    int n = intuition_get_window_list(wins, 24);
    if (n <= 0) return;
    struct Window *act = intuition_active_window();
    int cur = -1;
    for (int i = 0; i < n; i++) {
        if (wins[i] == act) { cur = i; break; }
    }
    int next = (cur + 1) % n;
    if (wins[next]->IsIconified) UniconifyWindow(wins[next]);
    WindowToFront(wins[next]);
    ActivateWindow(wins[next]);
    intuition_redraw_all();
}

static void fkey_exec_entry(const fkey_entry_t *fe) {
    if (!fe) return;
    if (fe->action == FK_ACT_RUN) {
        if (wb_stricmp(fe->arg, "Shell") == 0) wb_shell_open();
        else wb_launch_named_app(fe->arg, NULL);
    } else if (fe->action == FK_ACT_CYCLE) {
        cx_cycle_windows();
    } else if (fe->action == FK_ACT_TEXT) {
        cx_insert_text(fe->arg);
    }
}

static BOOL cx_is_named_active(const char *name) {
    int n = cx_broker_count();
    for (int i = 0; i < n; i++) {
        struct CxObj *b = cx_broker_get(i);
        if (b && b->cx_Node.ln_Name && wb_stricmp(b->cx_Node.ln_Name, name) == 0) {
            return b->cx_Active;
        }
    }
    return FALSE;
}

void wb_cx_set_broker_opts(const char *name, LONG pri, const char *popkey) {
    if (!name) return;
    int n = cx_broker_count();
    for (int i = 0; i < n; i++) {
        struct CxObj *b = cx_broker_get(i);
        if (b && b->cx_Node.ln_Name && wb_stricmp(b->cx_Node.ln_Name, name) == 0) {
            if (pri >= -128 && pri <= 127) SetCxObjPri(b, pri);
            if (popkey && popkey[0]) cx_set_broker_popkey(b->cx_Node.ln_Name, popkey);
            return;
        }
    }
}

static void nocapslock_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co;
    if (!cx_is_named_active("NoCapsLock")) return;
    if (ie->ie_Class == IECLASS_RAWKEY) {
        ie->ie_Qualifier &= (UWORD)~IEQUALIFIER_CAPSLOCK;
        if ((ie->ie_Code & 0x7FU) == 0x62U) *consumed = TRUE;
    }
}

static void mouseblanker_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co; (void)consumed;
    if (!cx_is_named_active("MouseBlanker")) return;
    if (ie->ie_Class == IECLASS_RAWKEY && !(ie->ie_Code & 0x80U)) {
        UBYTE rk = (UBYTE)(ie->ie_Code & 0x7FU);
        if (rk < 0x60U || rk > 0x67U) intuition_set_pointer_hidden(TRUE);
    }
}

static void autopoint_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co; (void)consumed;
    if (!cx_is_named_active("AutoPoint") || intuition_menu_is_open()) return;
    if (ie->ie_Class == IECLASS_RAWMOUSE && (ie->ie_X || ie->ie_Y)) {
        struct Screen *scr = intuition_get_wb_screen();
        if (!scr || !scr->sc_LayerInfoPtr) return;
        LONG mx = 0, my = 0;
        intuition_get_mouse_pos(&mx, &my);
        struct Layer *ly = WhichLayer(scr->sc_LayerInfoPtr, mx, my);
        if (ly && ly->Window) {
            struct Window *hw = (struct Window *)ly->Window;
            if (!hw->IsIconified && !(hw->Flags & WFLG_BACKDROP) && hw != intuition_active_window()) {
                ActivateWindow(hw);
            }
        }
    }
}

static void fkey_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co;
    if (!cx_is_named_active("FKey")) return;
    if (ie->ie_Class != IECLASS_RAWKEY || (ie->ie_Code & 0x80U)) return;
    for (int i = 0; i < g_fkey_count; i++) {
        struct IX ix;
        if (ParseIX(g_fkeys[i].key, &ix) == 0 && MatchIX(ie, &ix)) {
            fkey_exec_entry(&g_fkeys[i]);
            *consumed = TRUE;
            return;
        }
    }
}

static void ihelp_pop_fn(struct CxObj *co, struct InputEvent *ie, BOOL *consumed) {
    (void)co; (void)ie;
    wb_app_ihelp();
    *consumed = TRUE;
}

static void wb_blanker_render(struct Screen *scr, struct RastPort *rp, BOOL active) {
    if (!scr || !rp || !active) return;
    LONG w = scr->Width ? scr->Width : 640;
    LONG h = scr->Height ? scr->Height : 480;
    g_blanker_frame++;

    if (g_blanker_mode == 3) {
        /* Black DPMS */
        gfx_fill_rect_argb(rp, 0, 0, w, h, 0xFF000000U);
        return;
    }

    if (g_blanker_mode == 1) {
        /* Matrix Rain (clean integer columns) */
        gfx_fill_rect_argb(rp, 0, 0, w, h, 0xFF020A04U);
        int cols = (int)(w / 16);
        if (cols > 64) cols = 64;
        for (int c = 0; c < cols; c++) {
            LONG speed = (LONG)((c % 5) + 2);
            LONG head = (LONG)(((ULONG)(g_blanker_frame * 8U * (ULONG)speed) + (ULONG)(c * 73)) % (ULONG)(h + 120)) - 60;
            for (int t = 0; t < 12; t++) {
                LONG py = head - t * 12;
                if (py < 0 || py >= h) continue;
                ULONG gval = (ULONG)(240 - t * 18);
                ULONG col = (t == 0) ? 0xFFCCFFCCU : (0xFF000000U | (gval << 8) | ((gval >> 2) << 16));
                char ch[2]; ch[0] = (char)(33 + ((c * 13 + t * 7 + (int)g_blanker_frame) % 60)); ch[1] = '\0';
                gfx_draw_text_argb(rp, c * 16 + 2, py, ch, 1, col, 0, FALSE);
            }
        }
        return;
    }

    if (g_blanker_mode == 2) {
        /* Plasma Waves (pure integer triangle-wave palette bands) */
        int step = 8;
        for (LONG y = 0; y < h; y += step) {
            for (LONG x = 0; x < w; x += step) {
                LONG f = (LONG)g_blanker_frame;
                LONG v1 = (x / 6 + f * 3) & 127;
                LONG v2 = (y / 5 - f * 2) & 127;
                LONG v3 = ((x + y) / 8 + f) & 127;
                if (v1 > 63) v1 = 127 - v1;
                if (v2 > 63) v2 = 127 - v2;
                if (v3 > 63) v3 = 127 - v3;
                ULONG r = (ULONG)((v1 + v3) * 2) & 0xFFU;
                ULONG g = (ULONG)((v2 + v1) * 2) & 0xFFU;
                ULONG b = (ULONG)((v2 + v3 + 30) * 2) & 0xFFU;
                gfx_fill_rect_argb(rp, x, y, step, step, 0xFF000000U | (r << 16) | (g << 8) | b);
            }
        }
        return;
    }

    /* Mode 0: Starfield + Boing ball */
    gfx_fill_rect_argb(rp, 0, 0, w, h, 0xFF060912U);
    for (int i = 0; i < 48; i++) {
        LONG sx = ((i * 197 + g_boing_x * ((i & 3) + 1)) % w);
        LONG sy = ((i * 113 + (i & 7) * 19) % h);
        ULONG c = (i & 1) ? 0xFFCCDDEEU : 0xFF7788AAU;
        gfx_fill_rect_argb(rp, sx, sy, 2, 2, c);
    }
    g_boing_x += g_boing_dx; g_boing_y += g_boing_dy;
    if (g_boing_x < 24 || g_boing_x > w - 24) g_boing_dx = -g_boing_dx;
    if (g_boing_y < 24 || g_boing_y > h - 24) g_boing_dy = -g_boing_dy;
    for (int dy = -20; dy <= 20; dy++) {
        for (int dx = -20; dx <= 20; dx++) {
            if (dx * dx + dy * dy <= 400) {
                int chk = (((dx + 20) / 8) + ((dy + 20) / 8)) & 1;
                gfx_fill_rect_argb(rp, g_boing_x + dx, g_boing_y + dy, 1, 1, chk ? 0xFFEE2222U : 0xFFFFFFFFU);
            }
        }
    }
}

static void autopoint_cmd(LONG cmd)    { if (cmd == CXCMD_APPEAR) wb_app_autopoint_prefs(); }
static void clicktofront_cmd(LONG cmd) { if (cmd == CXCMD_APPEAR) wb_app_clicktofront_prefs(); }
static void blanker_cmd(LONG cmd)      { if (cmd == CXCMD_APPEAR) wb_app_blanker_prefs(); }
static void fkey_cmd(LONG cmd)         { if (cmd == CXCMD_APPEAR) wb_app_fkey_prefs(); }
static void crossdos_cmd(LONG cmd)     { if (cmd == CXCMD_APPEAR) wb_app_crossdos_prefs(); }
static void deficons_cmd(LONG cmd)     { if (cmd == CXCMD_APPEAR) wb_app_deficons_prefs(); }
static void ihelp_cmd(LONG cmd)        { if (cmd == CXCMD_APPEAR) wb_app_ihelp(); }

void wb_commodities_register_defaults(void) {
    if (cx_broker_count() > 0) return;
    fkey_load_prefs();
    ctf_apply_opts();
    intuition_set_blanker_hook(wb_blanker_render);

    static const struct {
        const char *name, *title, *descr, *popkey;
        WORD flags;
        BYTE pri;
        BOOL def_on;
        void (*cmd)(LONG);
    } defs[] = {
        { "AutoPoint",    "AutoPoint v47",    "Auto-activate window under pointer",     "",           COF_SHOW_HIDE,  0, FALSE, autopoint_cmd },
        { "ClickToFront", "ClickToFront v47", "Click/qual brings window to front",      "",           COF_SHOW_HIDE,  0, TRUE,  clicktofront_cmd },
        { "Blanker",      "Blanker v47",      "4-mode screen blanker & DPMS",           "ctrl alt b", COF_SHOW_HIDE,  0, FALSE, blanker_cmd },
        { "MouseBlanker", "MouseBlanker v47", "Hide pointer while typing",              "",           0,              0, FALSE, NULL },
        { "NoCapsLock",   "NoCapsLock v47",   "Disable Caps Lock key",                  "",           0,              1, FALSE, NULL },
        { "FKey",         "FKey v47",         "Configurable hotkey actions",            "ctrl alt f", COF_SHOW_HIDE,  0, TRUE,  fkey_cmd },
        { "CrossDOS",     "CrossDOS v47",     "PC/FAT volume & CR/LF toggle",           "",           COF_SHOW_HIDE,  0, TRUE,  crossdos_cmd },
        { "DefIcons",     "DefIcons v47",     "Default file-type icon associations",    "",           COF_SHOW_HIDE,  0, TRUE,  deficons_cmd },
        { "IHelp",        "IHelp v47",        "Workbench & commodities hotkey help",    "ctrl alt h", COF_SHOW_HIDE,  0, TRUE,  ihelp_cmd },
    };
    LONG err = 0;
    for (int i = 0; i < 9; i++) {
        struct NewBroker nb;
        wb_memset(&nb, 0, sizeof(nb));
        nb.nb_Version = NB_VERSION;
        nb.nb_Name = defs[i].name;
        nb.nb_Title = defs[i].title;
        nb.nb_Descr = defs[i].descr;
        nb.nb_Flags = defs[i].flags;
        nb.nb_Pri = defs[i].pri;
        struct CxObj *b = CxBroker(&nb, &err);
        if (!b) continue;
        b->cx_OnCommand = defs[i].cmd;
        if (defs[i].popkey && defs[i].popkey[0]) cx_set_broker_popkey(defs[i].name, defs[i].popkey);
        if (i == 0) AttachCxObj(b, cx_create_internal_custom(autopoint_fn, 0));
        else if (i == 3) AttachCxObj(b, cx_create_internal_custom(mouseblanker_fn, 0));
        else if (i == 4) AttachCxObj(b, cx_create_internal_custom(nocapslock_fn, 0));
        else if (i == 5) AttachCxObj(b, cx_create_internal_custom(fkey_fn, 0));
        else if (i == 8) {
            struct CxObj *flt = CxFilter("ctrl alt h");
            if (flt) {
                AttachCxObj(flt, cx_create_internal_custom(ihelp_pop_fn, 1));
                AttachCxObj(b, flt);
            }
        }
        ActivateCxObj(b, defs[i].def_on ? 1 : 0);
    }
}

BOOL wb_cx_is_active(const char *name) { return cx_is_named_active(name); }
BOOL wb_blanker_should_blank(ULONG idle_ms) {
    return (g_blanker_enabled && cx_is_named_active("Blanker") && g_blanker_timeout_s > 0 &&
            idle_ms >= (ULONG)g_blanker_timeout_s * 1000U);
}

/* ==================== Exchange (Commodities Manager v47.2) ==================== */
#define EX_MAX_BROKERS 48
typedef struct ex_st {
    const char *names[EX_MAX_BROKERS + 1];
    int sel;
    struct Gadget *glist, *g_list, *g_status, *g_show, *g_hide;
} ex_st_t;

static void ex_refresh_list(ex_st_t *es) {
    int n = cx_broker_count();
    if (n > EX_MAX_BROKERS) n = EX_MAX_BROKERS;
    for (int i = 0; i < n; i++) {
        struct CxObj *b = cx_broker_get(i);
        es->names[i] = b ? b->cx_Title : "";
    }
    es->names[n] = NULL;
    if (es->sel >= n) es->sel = (n > 0) ? (n - 1) : 0;
    gt_gadget_ext_t *lex = gt_ensure_ext(es->g_list);
    if (lex) {
        lex->gt_ListData = es->names;
        lex->gt_ListCount = n;
        lex->gt_Value = es->sel;
    }
    struct CxObj *cur = cx_broker_get(es->sel);
    if (es->g_status && cur) {
        gt_gadget_ext_t *sex = gt_ensure_ext(es->g_status);
        if (sex) sex->gt_Value = cur->cx_Active ? 0 : 1;
    }
    BOOL has_ui = (cur && cur->cx_HasInterface);
    if (es->g_show) {
        if (has_ui) es->g_show->Flags &= (UWORD)~GFLG_DISABLED;
        else es->g_show->Flags |= GFLG_DISABLED;
    }
    if (es->g_hide) {
        if (has_ui) es->g_hide->Flags &= (UWORD)~GFLG_DISABLED;
        else es->g_hide->Flags |= GFLG_DISABLED;
    }
}

static void ex_draw(struct Window *w, struct RastPort *rp) {
    ex_st_t *es = (ex_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    int total = cx_broker_count();
    int active = 0;
    for (int i = 0; i < total; i++) {
        struct CxObj *b = cx_broker_get(i);
        if (b && b->cx_Active) active++;
    }
    char hdr[64];
    wb_snprintf(hdr, sizeof(hdr), "Brokers (%d/%d active)", active, total);
    gfx_draw_text_argb(rp, 14, 11, hdr, -1, 0xFF002255U, 0, FALSE);

    struct CxObj *cur = es ? cx_broker_get(es->sel) : NULL;
    gfx_fill_rect_argb(rp, 208, 14, 260, 74, 0xFFCCCCCDU);
    gfx_draw_bevel(rp, 208, 14, 260, 74, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    if (cur) {
        char info1[80], info2[80];
        const char *pk = cur->cx_PopKey[0] ? cur->cx_PopKey : "(none)";
        gfx_draw_text_argb(rp, 214, 24, cur->cx_Title, -1, 0xFF003388U, 0, FALSE);
        gfx_draw_text_argb(rp, 214, 40, cur->cx_Descr, -1, 0xFF000000U, 0, FALSE);
        wb_snprintf(info1, sizeof(info1), "Pri: %d   UI: %s   State: %s",
                    (int)cur->cx_Node.ln_Pri,
                    cur->cx_HasInterface ? "Yes" : "No",
                    cur->cx_Active ? "Active" : "Inactive");
        gfx_draw_text_argb(rp, 214, 57, info1, -1, cur->cx_Active ? 0xFF006622U : 0xFF882222U, 0, FALSE);
        wb_snprintf(info2, sizeof(info2), "PopKey: %s", pk);
        gfx_draw_text_argb(rp, 214, 73, info2, -1, 0xFF222244U, 0, FALSE);
    }
}

static void ex_close(struct Window *w) {
    ex_st_t *es = (ex_st_t *)w->UserData;
    struct Gadget *gl = es ? es->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (es) wb_free(es);
}

static const char *const g_ex_stat[3] = { "Active", "Inactive", NULL };

static void ex_ev(struct Window *w, struct IntuiMessage *m) {
    ex_st_t *es = (ex_st_t *)w->UserData;
    if (!es) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ex_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        struct CxObj *cur = cx_broker_get(es->sel);
        if (!g) return;
        if (g->GadgetID == 1) { es->sel = (int)gt_get_val(g); ex_refresh_list(es); }
        else if (g->GadgetID == 2 && cur) {
            BrokerCommand(cur->cx_Node.ln_Name, gt_get_val(g) == 0 ? CXCMD_ENABLE : CXCMD_DISABLE);
            ex_refresh_list(es);
        } else if (g->GadgetID == 3 && cur && cur->cx_HasInterface) {
            BrokerCommand(cur->cx_Node.ln_Name, CXCMD_APPEAR);
        } else if (g->GadgetID == 5 && cur && cur->cx_HasInterface) {
            BrokerCommand(cur->cx_Node.ln_Name, CXCMD_DISAPPEAR);
        } else if (g->GadgetID == 6 && cur) {
            BrokerCommand(cur->cx_Node.ln_Name, CXCMD_ENABLE); ex_refresh_list(es);
        } else if (g->GadgetID == 7 && cur) {
            BrokerCommand(cur->cx_Node.ln_Name, CXCMD_DISABLE); ex_refresh_list(es);
        } else if (g->GadgetID == 4 && cur) {
            BrokerCommand(cur->cx_Node.ln_Name, CXCMD_KILL); ex_refresh_list(es);
        } else if (g->GadgetID == 8) {
            int n = cx_broker_count();
            for (int i = 0; i < n; i++) {
                struct CxObj *b = cx_broker_get(i);
                if (b && b->cx_Node.ln_Name) BrokerCommand(b->cx_Node.ln_Name, CXCMD_ENABLE);
            }
            ex_refresh_list(es);
        } else if (g->GadgetID == 9) {
            int n = cx_broker_count();
            for (int i = 0; i < n; i++) {
                struct CxObj *b = cx_broker_get(i);
                if (b && b->cx_Node.ln_Name) BrokerCommand(b->cx_Node.ln_Name, CXCMD_DISABLE);
            }
            ex_refresh_list(es);
        } else if (g->GadgetID == 10) {
            ex_refresh_list(es);
        }
        intuition_redraw_window(w);
    }
}

void wb_app_exchange(void) {
    ex_st_t *es = (ex_st_t *)wb_zalloc(sizeof(ex_st_t));
    if (!es) return;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngl = { 14, 34, 188, 178, NULL, NULL, 1, 0, NULL, NULL };
    g = es->g_list = CreateGadgetA(LISTVIEW_KIND, g, &ngl, NULL);
    struct NewGadget ngc = { 208, 112, 260, 22, NULL, NULL, 2, 0, NULL, NULL };
    struct TagItem ct[] = { { GTCY_Labels, (IPTR)g_ex_stat }, { GTCY_Active, 0 }, { TAG_DONE, 0 } };
    g = es->g_status = CreateGadgetA(CYCLE_KIND, g, &ngc, ct);
    struct NewGadget ngs = { 208, 138, 127, 22, (STRPTR)"Show UI", NULL, 3, 0, NULL, NULL };
    g = es->g_show = CreateGadgetA(BUTTON_KIND, g, &ngs, NULL);
    struct NewGadget ngh = { 341, 138, 127, 22, (STRPTR)"Hide UI", NULL, 5, 0, NULL, NULL };
    g = es->g_hide = CreateGadgetA(BUTTON_KIND, g, &ngh, NULL);
    struct NewGadget nge = { 208, 164, 83, 22, (STRPTR)"Enable", NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nge, NULL);
    struct NewGadget ngd = { 296, 164, 83, 22, (STRPTR)"Disable", NULL, 7, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngd, NULL);
    struct NewGadget ngr = { 384, 164, 84, 22, (STRPTR)"Remove", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngr, NULL);
    struct NewGadget ngea = { 208, 190, 83, 22, (STRPTR)"Enable All", NULL, 8, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngea, NULL);
    struct NewGadget ngda = { 296, 190, 83, 22, (STRPTR)"Disable All", NULL, 9, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngda, NULL);
    struct NewGadget ngrf = { 384, 190, 84, 22, (STRPTR)"Refresh", NULL, 10, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngrf, NULL);
    es->glist = glist;
    ex_refresh_list(es);

    struct TagItem wt[] = {
        { WA_Left, 360 }, { WA_Top, 300 }, { WA_Width, 492 }, { WA_Height, 240 },
        { WA_Title, (IPTR)"Commodities Exchange v47.2" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)es }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ex_draw; w->OnEvent = ex_ev; w->OnClose = ex_close; }
    else { FreeGadgets(glist); wb_free(es); }
    intuition_redraw_all();
}

/* ==================== Blanker (4 modes) ==================== */
static const char *const g_blk_modes[5] = { "Starfield + Boing", "Matrix Rain", "Plasma Waves", "Black DPMS", NULL };
typedef struct blk_st { struct Gadget *glist; int sec, mode; BOOL on; } blk_st_t;
static void blk_close(struct Window *w) {
    blk_st_t *st = (blk_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void blk_draw(struct Window *w, struct RastPort *rp) {
    blk_st_t *st = (blk_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[64]; wb_snprintf(b, sizeof(b), "Idle timeout: %d seconds", st->sec);
    gfx_draw_text_argb(rp, 16, 94, b, -1, 0xFF002255U, 0, FALSE);
}
static void blk_ev(struct Window *w, struct IntuiMessage *m) {
    blk_st_t *st = (blk_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { blk_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) st->on = (gt_get_val(g) != 0);
        else if (g->GadgetID == 2) { st->sec = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 5) { st->mode = (int)gt_get_val(g); }
        else if (g->GadgetID == 3) {
            g_blanker_enabled = st->on;
            g_blanker_timeout_s = st->sec;
            g_blanker_mode = st->mode;
            BrokerCommand("Blanker", st->on ? CXCMD_ENABLE : CXCMD_DISABLE);
            blk_close(w);
        } else if (g->GadgetID == 4) {
            g_blanker_mode = st->mode;
            intuition_set_screen_blanked(TRUE);
            intuition_redraw_all();
        }
    }
}
void wb_app_blanker_prefs(void) {
    blk_st_t *st = (blk_st_t *)wb_zalloc(sizeof(blk_st_t));
    if (!st) return;
    st->on = g_blanker_enabled; st->sec = g_blanker_timeout_s; st->mode = g_blanker_mode;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 30, 18, 18, (STRPTR)"Enable Blanker", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, st->on ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n5 = { 108, 56, 180, 22, (STRPTR)"Mode", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTCY_Labels, (IPTR)g_blk_modes }, { GTCY_Active, (IPTR)st->mode }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n5, t5);
    struct NewGadget n2 = { 108, 86, 180, 18, (STRPTR)"Seconds", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTSL_Min, 15 }, { GTSL_Max, 600 }, { GTSL_Level, (IPTR)st->sec }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 138, 88, 22, (STRPTR)"Use", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 200, 138, 88, 22, (STRPTR)"Test", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 180 }, { WA_Width, 326 }, { WA_Height, 196 },
        { WA_Title, (IPTR)"Blanker Prefs v47" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = blk_draw; w->OnEvent = blk_ev; w->OnClose = blk_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== ClickToFront / AutoPoint Prefs ==================== */
static const char *const g_ctf_quals[5] = { "None", "Shift", "Alt", "Ctrl", NULL };
typedef struct ctf_st { struct Gadget *glist; int qidx; BOOL sgl, sback; } ctf_st_t;
static void ctf_close(struct Window *w) {
    ctf_st_t *st = (ctf_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void ctf_ev(struct Window *w, struct IntuiMessage *m) {
    ctf_st_t *st = (ctf_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ctf_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) st->qidx = (int)gt_get_val(g);
        else if (g->GadgetID == 2) st->sgl = (gt_get_val(g) != 0);
        else if (g->GadgetID == 3) st->sback = (gt_get_val(g) != 0);
        else if (g->GadgetID == 4) {
            g_ctf_qual_idx = st->qidx;
            g_ctf_single_click = st->sgl;
            g_ctf_shift_back = st->sback;
            ctf_apply_opts();
            ctf_close(w);
        }
    }
}
void wb_app_clicktofront_prefs(void) {
    ctf_st_t *st = (ctf_st_t *)wb_zalloc(sizeof(ctf_st_t));
    if (!st) return;
    st->qidx = g_ctf_qual_idx; st->sgl = g_ctf_single_click; st->sback = g_ctf_shift_back;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 112, 28, 160, 22, (STRPTR)"Qualifier", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_ctf_quals }, { GTCY_Active, (IPTR)st->qidx }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 60, 18, 18, (STRPTR)"Single-click brings front", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, st->sgl ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 86, 18, 18, (STRPTR)"Shift+dbl-click send back", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->sback ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget n4 = { 104, 118, 90, 22, (STRPTR)"Use", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 200 }, { WA_Width, 310 }, { WA_Height, 174 },
        { WA_Title, (IPTR)"ClickToFront Prefs" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnEvent = ctf_ev; w->OnClose = ctf_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

static void ap_ev(struct Window *w, struct IntuiMessage *m) {
    if (m->Class == IDCMP_CLOSEWINDOW) { CloseWindow(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) BrokerCommand("AutoPoint", gt_get_val(g) ? CXCMD_ENABLE : CXCMD_DISABLE);
        else if (g->GadgetID == 2) CloseWindow(w);
    }
}
void wb_app_autopoint_prefs(void) {
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    BOOL on = cx_is_named_active("AutoPoint");
    struct NewGadget n1 = { 16, 32, 18, 18, (STRPTR)"Activate window under pointer", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, on ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 100, 68, 90, 22, (STRPTR)"Close", NULL, 2, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 210 }, { WA_Width, 306 }, { WA_Height, 124 },
        { WA_Title, (IPTR)"AutoPoint Prefs" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) w->OnEvent = ap_ev; else FreeGadgets(glist);
    intuition_redraw_all();
}

/* ==================== FKey (12 configurable bindings) ==================== */
static const char *const g_fk_acts[4] = { "Run Program", "Cycle Windows", "Insert Text", NULL };
typedef struct fk_st {
    char labels[MAX_FKEYS + 1][72];
    const char *ptrs[MAX_FKEYS + 1];
    int sel;
    struct Gadget *glist, *g_list, *g_key, *g_act, *g_arg;
} fk_st_t;

static void fk_refresh(fk_st_t *fs) {
    static const char *const actn[] = { "Run", "Cycle", "Text" };
    for (int i = 0; i < g_fkey_count && i < MAX_FKEYS; i++) {
        int a = (g_fkeys[i].action >= 0 && g_fkeys[i].action <= 2) ? g_fkeys[i].action : 0;
        wb_snprintf(fs->labels[i], sizeof(fs->labels[i]), "%-10s [%s] %s",
                    g_fkeys[i].key, actn[a], g_fkeys[i].arg);
        fs->ptrs[i] = fs->labels[i];
    }
    fs->ptrs[g_fkey_count] = NULL;
    if (fs->sel >= g_fkey_count) fs->sel = (g_fkey_count > 0) ? g_fkey_count - 1 : 0;
    gt_gadget_ext_t *lex = gt_ensure_ext(fs->g_list);
    if (lex) {
        lex->gt_ListData = fs->ptrs;
        lex->gt_ListCount = g_fkey_count;
        lex->gt_Value = fs->sel;
    }
}
static void fk_close(struct Window *w) {
    fk_st_t *fs = (fk_st_t *)w->UserData; struct Gadget *gl = fs ? fs->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (fs) wb_free(fs);
}
static const char *cx_gad_str(struct Gadget *g) {
    return (g && g->SpecialInfo) ? (const char *)((struct StringInfo *)g->SpecialInfo)->Buffer : "";
}
static void fk_ev(struct Window *w, struct IntuiMessage *m) {
    fk_st_t *fs = (fk_st_t *)w->UserData;
    if (!fs) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { fk_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { fs->sel = (int)gt_get_val(g); }
        else if (g->GadgetID == 2 && g_fkey_count < MAX_FKEYS) {
            const char *k = cx_gad_str(fs->g_key);
            const char *a = cx_gad_str(fs->g_arg);
            if (k && k[0]) {
                wb_strncpy(g_fkeys[g_fkey_count].key, k, sizeof(g_fkeys[0].key) - 1);
                g_fkeys[g_fkey_count].action = (int)gt_get_val(fs->g_act);
                wb_strncpy(g_fkeys[g_fkey_count].arg, a ? a : "", sizeof(g_fkeys[0].arg) - 1);
                g_fkey_count++;
                fk_refresh(fs);
            }
        } else if (g->GadgetID == 3 && g_fkey_count > 0 && fs->sel >= 0 && fs->sel < g_fkey_count) {
            for (int i = fs->sel; i < g_fkey_count - 1; i++) g_fkeys[i] = g_fkeys[i + 1];
            g_fkey_count--;
            fk_refresh(fs);
        } else if (g->GadgetID == 4 && g_fkey_count > 0 && fs->sel >= 0 && fs->sel < g_fkey_count) {
            fkey_exec_entry(&g_fkeys[fs->sel]);
        } else if (g->GadgetID == 5) {
            fkey_save_prefs();
        }
        intuition_redraw_window(w);
    }
}
void wb_app_fkey_prefs(void) {
    fkey_load_prefs();
    fk_st_t *fs = (fk_st_t *)wb_zalloc(sizeof(fk_st_t));
    if (!fs) return;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget nl = { 14, 24, 388, 108, NULL, NULL, 1, 0, NULL, NULL };
    g = fs->g_list = CreateGadgetA(LISTVIEW_KIND, g, &nl, NULL);
    struct NewGadget nk = { 54, 140, 118, 22, (STRPTR)"Key", NULL, 10, 0, NULL, NULL };
    struct TagItem tk[] = { { GTST_String, (IPTR)"shift f7" }, { GTST_MaxChars, 27 }, { TAG_DONE, 0 } };
    g = fs->g_key = CreateGadgetA(STRING_KIND, g, &nk, tk);
    struct NewGadget na = { 230, 140, 172, 22, (STRPTR)"Action", NULL, 11, 0, NULL, NULL };
    struct TagItem ta[] = { { GTCY_Labels, (IPTR)g_fk_acts }, { GTCY_Active, 0 }, { TAG_DONE, 0 } };
    g = fs->g_act = CreateGadgetA(CYCLE_KIND, g, &na, ta);
    struct NewGadget nr = { 54, 168, 348, 22, (STRPTR)"Arg", NULL, 12, 0, NULL, NULL };
    struct TagItem tr[] = { { GTST_String, (IPTR)"Notepad" }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    g = fs->g_arg = CreateGadgetA(STRING_KIND, g, &nr, tr);
    struct NewGadget b1 = { 14, 198, 90, 22, (STRPTR)"Add", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b1, NULL);
    struct NewGadget b2 = { 112, 198, 90, 22, (STRPTR)"Delete", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b2, NULL);
    struct NewGadget b3 = { 210, 198, 90, 22, (STRPTR)"Test", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b3, NULL);
    struct NewGadget b4 = { 308, 198, 94, 22, (STRPTR)"Save", NULL, 5, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &b4, NULL);
    fs->glist = glist;
    fk_refresh(fs);
    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 160 }, { WA_Width, 424 }, { WA_Height, 246 },
        { WA_Title, (IPTR)"FKey Hotkeys v47" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)fs }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnEvent = fk_ev; w->OnClose = fk_close; }
    else { FreeGadgets(glist); wb_free(fs); }
    intuition_redraw_all();
}

/* ==================== CrossDOS / DefIcons ==================== */
static void cdos_ev(struct Window *w, struct IntuiMessage *m) {
    if (m->Class == IDCMP_CLOSEWINDOW) { CloseWindow(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { g_crossdos_on = (gt_get_val(g) != 0); wb_desktop_set_show_pc_vols(g_crossdos_on); }
        else if (g->GadgetID == 2) { g_crossdos_crlf = (gt_get_val(g) != 0); }
        else if (g->GadgetID == 3) { CloseWindow(w); }
    }
}
void wb_app_crossdos_prefs(void) {
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 32, 18, 18, (STRPTR)"Show PC/FAT volumes on WB", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, g_crossdos_on ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 58, 18, 18, (STRPTR)"Translate CR/LF text files", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, g_crossdos_crlf ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 100, 92, 90, 22, (STRPTR)"Close", NULL, 3, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 210 }, { WA_Width, 314 }, { WA_Height, 146 },
        { WA_Title, (IPTR)"CrossDOS Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) w->OnEvent = cdos_ev; else FreeGadgets(glist);
    intuition_redraw_all();
}

static void deficons_draw(struct Window *w, struct RastPort *rp) {
    intuition_draw_window_bg(w, rp);
    gfx_draw_text_argb(rp, 12, 18, "Default Icon Associations (ENVARC:Sys/):", -1, 0xFF002255U, 0, FALSE);
    wb_dirent_t *ents = (wb_dirent_t *)wb_zalloc(sizeof(wb_dirent_t) * 96U);
    if (!ents) return;
    int n = wb_dir_list("ENVARC:Sys", ents, 96);
    int count = 0;
    for (int i = 0; i < n; i++) {
        if (wb_strnicmp(ents[i].name, "def_", 4) == 0) count++;
    }
    LONG total_h = (LONG)(count * 15 + 48);
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    if (total_h < ih) total_h = ih;
    intuition_set_scroll(w, 320, total_h, w->ScrollX, w->ScrollY);
    LONG y = 38 - w->ScrollY;
    for (int i = 0; i < n; i++) {
        if (wb_strnicmp(ents[i].name, "def_", 4) == 0) {
            if (y >= 28 && y < w->Height - 18) {
                gfx_draw_text_argb(rp, 18 - w->ScrollX, y, ents[i].name, -1, 0xFF000000U, 0, FALSE);
            }
            y += 15;
        }
    }
    wb_free(ents);
}
void wb_app_deficons_prefs(void) {
    struct TagItem wt[] = {
        { WA_Left, 280 }, { WA_Top, 160 }, { WA_Width, 354 }, { WA_Height, 252 },
        { WA_Title, (IPTR)"DefIcons" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->CustomScroll = TRUE;
        w->OnRedraw = deficons_draw;
        intuition_set_scroll(w, 320, 900, 0, 0);
    }
    intuition_redraw_all();
}

/* ==================== IHelp (All 16 Commodities) ==================== */
static const char *const g_ihelp_lines[] = {
    "AmI x64 v0.7 Hotkey Reference (IHelp v47.2)",
    "------------------------------------------------------",
    "Workbench & Menus:",
    "  Right-Mouse Button       Open / select screen menu bar",
    "  Amiga + N / O / I        Shell / Open / Information",
    "  Amiga + A / E / R / W    Select All / Execute / Redraw / Close",
    "",
    "Standard Commodities (SYS:Tools/Commodities/):",
    "  Exchange                 Manage all 16 brokers & states",
    "  AutoPoint                Focus window under pointer",
    "  ClickToFront             Click/qual front, Shift+dbl back",
    "  Blanker   (Ctrl+Alt+B)   Starfield/Matrix/Plasma/DPMS",
    "  MouseBlanker             Hide pointer while typing",
    "  NoCapsLock               Disable Caps Lock key",
    "  FKey      (Ctrl+Alt+F)   Configurable hotkey bindings",
    "  CrossDOS                 PC/FAT volumes & CR/LF toggle",
    "  DefIcons                 Default file-type icon table",
    "  IHelp     (Ctrl+Alt+H)   This hotkey help window",
    "",
    "Aminet-Inspired Additions (SYS:Tools/Commodities/):",
    "  EdgeSnap  (Ctrl+Alt+Arr) Snap/tile window left/right/max/bot",
    "  WinSwitcher (Alt+Tab)    Switch/iconify/close windows",
    "  ClipHistory (Ctrl+Alt+V) 16-slot clipboard ring & paste",
    "  ToolsMenu (Ctrl+Alt+T)   Custom quick-launch menu",
    "  TitleClock               Date/secs/12h/24h/mem in titlebar",
    "  MouseAccel               Threshold, multiplier & button swap",
    "",
    "FKey Defaults:",
    "  Shift+F1..F4             AmI x64 Shell / Clock / Calc / ScreenMode",
    "  Shift+F5 / Shift+F6      Cycle Windows / Insert 'AmI x64 v0.7'",
    NULL
};

static void ihelp_draw(struct Window *w, struct RastPort *rp) {
    gfx_fill_rect_argb(rp, 0, 0, w->Width, w->Height, 0xFFFFFFFFU);
    int cnt = 0;
    while (g_ihelp_lines[cnt]) cnt++;
    LONG total_h = (LONG)(cnt * 15 + 32);
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    if (total_h < ih) total_h = ih;
    intuition_set_scroll(w, 460, total_h, w->ScrollX, w->ScrollY);
    LONG y = 18 - w->ScrollY;
    for (int i = 0; i < cnt; i++) {
        if (y >= 6 && y < w->Height - 16) {
            ULONG col = (i == 0) ? 0xFF003388U :
                        (g_ihelp_lines[i][0] != ' ' && g_ihelp_lines[i][0] != '\0' && i > 1) ? 0xFF114488U : 0xFF000000U;
            gfx_draw_text_argb(rp, 12 - w->ScrollX, y, g_ihelp_lines[i], -1, col, 0, FALSE);
        }
        y += 15;
    }
}

void wb_app_ihelp(void) {
    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 110 }, { WA_Width, 480 }, { WA_Height, 300 },
        { WA_Title, (IPTR)"IHelp - AmI x64 v0.7 Hotkeys v47.2" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->CustomScroll = TRUE;
        w->OnRedraw = ihelp_draw;
        intuition_set_scroll(w, 460, 560, 0, 0);
    }
    intuition_redraw_all();
}
