#include "wb_port.h"
#include "k68_kernel.h"
#include "workbench_apps.h"
#include "workbench/workbench.h"
#include "intuition/intuition.h"
#include "libraries/gadtools.h"
#include "libraries/diskfont.h"
#include "libraries/commodities.h"
#include "datatypes/datatypes.h"
#include "utility/date.h"
#include "graphics/displayinfo.h"
#include "k68_net.h"
#include "xexp_guest.h"

/* Clean-room Amiga Workbench 3.1 / 3.2 Desktop Environment */

wb_prefs_state_t g_wb_prefs = {
    "DejaVuSans.ttf", 12, 0,
    "topaz.font", 8,
    "DejaVuSans.ttf", 12,
    0,
    { 0xFFAAAAAAU, 0xFF000000U, 0xFFFFFFFFU, 0xFF6688BBU, 0xFFEE4444U, 0xFF44AA44U, 0xFFEEAA22U, 0xFF777777U },
    1, 0xFFAAAAAAU, 0xFF989898U,
    0, 0, 1, 400, TRUE, TRUE, "english_USA",
    RTG_DEFAULT_MODE_ID, 1024, 768, 32, GFX_MF_VESA_NATIVE, 0, 0, 0xFF0A0C10U,
    TRUE, 880, 120, 115200, 1, TRUE, 0, TRUE, FALSE, 300, 0, 100, 36,
    /* IControl */
    50, 0x0040, 0x0000004DU, 'N', 'M', 'V', 'B',
    /* Workbench */
    8192, 2000, 0, 30, FALSE, TRUE, TRUE, FALSE, TRUE, 1, 16, "%v% (%e %p%)",
    /* PrinterGfx */
    0, 2, 0, 8, 0, 0, 0, 0, 4, 0, 0, 0, 0,
    /* Sound */
    FALSE, TRUE, 0, 48, "",
    /* Serial */
    8, 0, 1, 1, 4096,
    /* Input */
    "usa1", 500, 40, TRUE,
    /* Locale */
    "United States", "english", 0, 1, 0,
    /* ASL */
    0, 1,
    /* PrinterPS */
    0, 0, 0, 2, 3, 1,
    /* ReAction */
    1, 0, 2, TRUE, TRUE, FALSE, TRUE,
    /* Pointer */
    1, 0, 0,
    /* ScreenMode */
    1,
    /* WBPattern */
    0,
    /* Font pens */
    1, 0, 1, 0, 1, 0,
    /* PrinterTxt/Unit/DeviceUnit */
    "generic", 0, 0, "parallel.device",
    /* Theme & IconSet */
    2, 3, "os32", TRUE,
    /* Font AA / Shadow (Icon, Sys/WB, Menu) */
    TRUE, TRUE, TRUE, FALSE, TRUE, FALSE,
    /* MagicMenu (enabled, sticky, style=3D, shadow, remember, kbd, hi=Accent, opacity=96) */
    TRUE, TRUE, 1, TRUE, TRUE, TRUE, 0, 96
};

static BOOL g_wb_running = FALSE;
static BOOL g_wb_quit_req = FALSE;
static BOOL g_show_pc_vols = TRUE;
static struct Screen *g_wb_scr = NULL;
static struct Menu *g_wb_menu = NULL;
static struct TextFont *g_icon_tf = NULL;
static struct TextFont *g_scr_tf = NULL;
static char g_last_msg[96] = "AmI x64 v0.7 ready.";

/* Desktop volume/left-out icons */
#define MAX_DESK_ICONS 24
typedef struct desk_icon {
    char label[32];
    char path[128];
    int  wb_type;
    WORD x, y;
    BOOL selected;
    struct DiskObject *dob;
} desk_icon_t;
static desk_icon_t g_desk_icons[MAX_DESK_ICONS];
static int g_desk_cnt = 0;
static int g_drag_desk_idx = -1;
static WORD g_drag_desk_ox = 0, g_drag_desk_oy = 0;

/* Drawer Windows */
#define MAX_DRAWER_ITEMS 128
typedef struct drawer_item {
    char name[48];
    char fullpath[160];
    BOOL is_dir;
    ULONG size;
    ULONG mtime;
    ULONG mode;
    int wb_type;
    WORD x, y;
    BOOL selected;
    struct DiskObject *dob;
} drawer_item_t;

typedef struct drawer_win {
    struct Window *win;
    char path[128];
    BOOL show_all;
    int  view_mode; /* 0=Icon, 1=Name, 2=Date, 3=Size */
    drawer_item_t items[MAX_DRAWER_ITEMS];
    int item_cnt;
    int scroll_x, scroll_y;
    int content_w, content_h;
    volatile BOOL scanning;
    uint32_t gen;
} drawer_win_t;

#define MAX_DRAWERS 8
static drawer_win_t *g_drawers[MAX_DRAWERS];
static uint32_t g_drawer_gen_seq = 1U;

/* Built-in Graphical AmigaShell Window */
#define SHELL_COLS 80
#define SHELL_HIST 60
static struct Window *g_shell_win = NULL;
static char g_shell_buf[SHELL_HIST][SHELL_COLS + 2];
static int  g_shell_line = 0;
static int  g_shell_col = 0;
static int  g_shell_scroll = 0;
static char g_shell_input[256];
static int  g_shell_in_len = 0;
static int  g_shell_rx_q[512];
static int  g_shell_rx_h = 0, g_shell_rx_t = 0;
static ULONG g_shell_last_flush_ms = 0;
static BOOL g_shell_dirty = FALSE;
static BOOL g_shell_in_cmd = FALSE;

/* ==================== Multi-Threaded Workbench State ==================== */
#define WB_SCAN_Q_SZ 16
typedef struct {
    drawer_win_t *dw;
    uint32_t      gen;
    int           slot;
} wb_scan_req_t;

static volatile BOOL     g_wb_mt_active = FALSE;
static volatile BOOL     g_wb_mt_stop = FALSE;
static volatile BOOL     g_wb_hotplug_dirty = FALSE;
static volatile uint32_t g_wb_mt_jobs = 0U;
static volatile uint32_t g_wb_mt_scans = 0U;
static volatile uint32_t g_wb_mt_cmds = 0U;

static wb_scan_req_t     g_wb_scan_q[WB_SCAN_Q_SZ];
static volatile int      g_wb_scan_h = 0, g_wb_scan_t = 0;

static volatile BOOL     g_wb_cmd_pending = FALSE;
static volatile BOOL     g_wb_cmd_busy = FALSE;
static volatile BOOL     g_wb_cmd_done = FALSE;
static volatile BOOL     g_wb_cmd_from_ser = FALSE;
static volatile BOOL     g_wb_cmd_need_prompt = FALSE;
static char              g_wb_cmd_line[384];

static BOOL wb_mt_submit_cmd(const char *cmd, BOOL from_ser);
static void wb_mt_enqueue_drawer_scan(drawer_win_t *dw);

void wb_mt_get_stats(uint32_t *out_active, uint32_t *out_jobs,
                     uint32_t *out_scans, uint32_t *out_cmds) {
    if (out_active) *out_active = g_wb_mt_active ? 1U : 0U;
    if (out_jobs)   *out_jobs   = g_wb_mt_jobs;
    if (out_scans)  *out_scans  = g_wb_mt_scans;
    if (out_cmds)   *out_cmds   = g_wb_mt_cmds;
}

static struct TextFont *g_shell_tf = NULL;
static void shell_update_scroll(void) {
    if (!g_shell_win) return;
    LONG ih = g_shell_win->Height - g_shell_win->BorderTop - g_shell_win->BorderBottom;
    int f_h = (g_shell_tf && g_shell_tf->tf_YSize) ? (int)g_shell_tf->tf_YSize : 8;
    int lh = f_h + 3;
    if (lh < 10) lh = 10;
    int vis = ih / lh;
    if (vis < 1) vis = 1;
    int total = g_shell_line + 1;
    int maxs = (total > vis) ? (total - vis) : 0;
    if (g_shell_scroll < 0) g_shell_scroll = 0;
    if (g_shell_scroll > maxs) g_shell_scroll = maxs;
    LONG content_h = (LONG)(total * lh + 8);
    LONG scroll_y = (LONG)((maxs - g_shell_scroll) * lh);
    LONG content_w = (LONG)(SHELL_COLS * 8 + 16);
    intuition_set_scroll(g_shell_win, content_w, content_h, g_shell_win->ScrollX, scroll_y);
}
static int shell_rx_pop(void) {
    if (g_shell_rx_t == g_shell_rx_h) return -1;
    int c = g_shell_rx_q[g_shell_rx_t];
    g_shell_rx_t = (g_shell_rx_t + 1) & 511;
    return c;
}

static void shell_newline(void) {
    g_shell_col = 0;
    if (g_shell_line + 1 < SHELL_HIST) {
        g_shell_line++;
    } else {
        for (int i = 0; i < SHELL_HIST - 1; i++) wb_memcpy(g_shell_buf[i], g_shell_buf[i + 1], SHELL_COLS + 2);
        g_shell_line = SHELL_HIST - 1;
    }
    g_shell_buf[g_shell_line][0] = 0;
    g_shell_scroll = 0;
    shell_update_scroll();
}

void wb_shell_clear(void) {
    wb_memset(g_shell_buf, 0, sizeof(g_shell_buf));
    g_shell_line = 0; g_shell_col = 0; g_shell_scroll = 0;
    g_shell_dirty = TRUE;
    shell_update_scroll();
}

static void shell_flush_if_due(BOOL force) {
    if (!g_shell_win || g_shell_win->IsIconified || !g_shell_dirty) return;
    ULONG now = wb_millis();
    if (!force && (now - g_shell_last_flush_ms) < 1500U) return;
    g_shell_dirty = FALSE;
    intuition_redraw_window(g_shell_win);
    gfx_present();
    g_shell_last_flush_ms = wb_millis();
}

void wb_shell_putc(char c) {
    if (c == '\r') { g_shell_col = 0; return; }
    if (c == '\n') {
        shell_newline();
        g_shell_dirty = TRUE;
#ifdef PFS3_FREESTANDING
        exec_coop_yield_if_due(10U);
#endif
        return;
    }
    if (c == '\b' || c == 127) {
        if (g_shell_col > 0) {
            g_shell_col--;
            g_shell_buf[g_shell_line][g_shell_col] = 0;
            g_shell_dirty = TRUE;
        }
        return;
    }
    if (c == '\t') {
        int next = (g_shell_col + 8) & ~7;
        while (g_shell_col < next && g_shell_col < SHELL_COLS) {
            g_shell_buf[g_shell_line][g_shell_col++] = ' ';
        }
        g_shell_buf[g_shell_line][g_shell_col] = 0;
        g_shell_dirty = TRUE;
        return;
    }
    if ((UBYTE)c >= 32 && (UBYTE)c < 127) {
        if (g_shell_col >= SHELL_COLS) shell_newline();
        g_shell_buf[g_shell_line][g_shell_col++] = c;
        g_shell_buf[g_shell_line][g_shell_col] = 0;
        g_shell_dirty = TRUE;
    }
}

static int shell_try_getc(void) {
    int sc = kcon_serial_try_getc();
    if (sc >= 0) return sc;
    return shell_rx_pop();
}

static void shell_print_prompt(void) {
    char p[96];
    k68_snprintf(p, sizeof(p), "1.%s> ", g_cwd);
    for (int i = 0; p[i]; i++) kcon_putc(p[i]);
    shell_flush_if_due(TRUE);
}

void wb_desktop_spawn_app(const char *bin, const char *arg) {
    if (!bin || !bin[0]) return;
#ifdef PFS3_FREESTANDING
    int pid = posix_spawn_async(bin, (arg && arg[0]) ? arg : "");
    if (pid > 0) {
        char msg[128];
        const char *bn = bin;
        for (const char *s = bin; *s; s++) if (*s == '/') bn = s + 1;
        wb_snprintf(msg, sizeof(msg), "Started %s (PID %d)", bn, pid);
        wb_desktop_set_status(msg);
        return;
    }
#endif
    char cmd[320];
    if (arg && arg[0]) wb_snprintf(cmd, sizeof(cmd), "%s %s", bin, arg);
    else wb_strcpy(cmd, bin);
    wb_desktop_run_command(cmd);
}

void wb_desktop_run_command(const char *cmd) {
    if (!cmd || !cmd[0]) return;
#ifdef PFS3_FREESTANDING
    if (g_wb_running && cmd[0] == '/') {
        char bin[192];
        const char *s = cmd;
        size_t i = 0;
        while (*s && *s != ' ' && *s != '\t' && i + 1 < sizeof(bin)) bin[i++] = *s++;
        bin[i] = '\0';
        while (*s == ' ' || *s == '\t') s++;
        if (posix_spawn_async(bin, s) > 0) return;
    }
#endif
    if (!g_shell_win) wb_shell_open();
    if (g_shell_win) {
        if (g_shell_win->IsIconified) UniconifyWindow(g_shell_win);
        ActivateWindow(g_shell_win);
    }
    kcon_puts(cmd); kcon_putc('\n');
    if (wb_mt_submit_cmd(cmd, FALSE)) {
        g_shell_in_cmd = TRUE;
        shell_flush_if_due(TRUE);
        return;
    }
    g_shell_in_cmd = TRUE;
    shell_flush_if_due(TRUE);
    g_last_rc = dos_run_command_line(cmd);
    g_shell_in_cmd = FALSE;
    shell_print_prompt();
    if (g_wb_running) intuition_request_redraw();
}

static void shell_redraw(struct Window *w, struct RastPort *rp) {
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    gfx_fill_rect_argb(rp, 0, 0, iw, ih, 0xFF002D5CU); /* Deep classic Amiga Shell blue! */
    if (!g_shell_tf) {
        struct TextAttr syta = { g_wb_prefs.sys_font_name, g_wb_prefs.sys_font_size, 0, 0 };
        g_shell_tf = OpenDiskFont(&syta);
        if (!g_shell_tf) g_shell_tf = font_builtin_topaz(8);
    }
    SetFont(rp, g_shell_tf);
    int f_h = (int)(g_shell_tf->tf_YSize ? g_shell_tf->tf_YSize : 8);
    int f_bl = (int)(g_shell_tf->tf_Baseline ? g_shell_tf->tf_Baseline : (f_h * 3) / 4);
    int f_cw = (int)(g_shell_tf->tf_XSize ? g_shell_tf->tf_XSize : 7);
    int lh = f_h + 3;
    if (lh < 10) lh = 10;
    int vis = ih / lh;
    if (vis < 1) vis = 1;
    int end = g_shell_line - g_shell_scroll;
    int start = end - vis + 1;
    if (start < 0) start = 0;
    LONG y = f_bl + 3;
    LONG sx = w->ScrollX;
    for (int i = start; i <= end && i <= g_shell_line; i++) {
        gfx_draw_text_argb(rp, 6 - sx, y, g_shell_buf[i], -1, 0xFFF4F6F8U, 0, FALSE);
        if (i == g_shell_line && !g_shell_in_cmd) {
            WORD cw = TextLength(rp, g_shell_buf[i], (ULONG)wb_strlen(g_shell_buf[i]));
            gfx_fill_rect_argb(rp, 6 + cw - sx, y - f_bl, f_cw, f_h + 1, 0xFFEEAA22U); /* Orange cursor block! */
        }
        y += lh;
    }
}

static void shell_event(struct Window *w, struct IntuiMessage *m) {
    if (m->Class == IDCMP_CLOSEWINDOW) { CloseWindow(w); g_shell_win = NULL; return; }
    if (m->Class == IDCMP_MENUPICK) {
        extern void wb_handle_menu_pick(UWORD code);
        wb_handle_menu_pick(m->Code);
        return;
    }
    if (m->Class == IDCMP_NEWSIZE) {
        shell_update_scroll();
        intuition_redraw_window(w);
        return;
    }
    if (m->Class == IDCMP_VANILLAKEY) {
        char ch = (char)m->Code;
        if (ch == '\r' || ch == '\n') {
            kcon_putc('\n');
            g_shell_input[g_shell_in_len] = 0;
            g_shell_in_len = 0;
            if (g_shell_input[0]) {
                extern void dos_history_record(const char *line);
                dos_history_record(g_shell_input);
                if (wb_mt_submit_cmd(g_shell_input, FALSE)) {
                    g_shell_in_cmd = TRUE;
                    shell_flush_if_due(TRUE);
                    return;
                }
                g_shell_in_cmd = TRUE;
                shell_flush_if_due(TRUE);
                g_last_rc = dos_run_command_line(g_shell_input);
                g_shell_in_cmd = FALSE;
            }
            shell_print_prompt();
            intuition_request_redraw();
        } else if (ch == '\b' || ch == 127) {
            if (g_shell_in_len > 0) { g_shell_in_len--; kcon_putc('\b'); intuition_redraw_window(w); gfx_present(); }
        } else if (ch >= 32 && ch < 127 && g_shell_in_len < (int)sizeof(g_shell_input) - 1) {
            g_shell_input[g_shell_in_len++] = ch;
            kcon_putc(ch);
            intuition_redraw_window(w); gfx_present();
        }
    } else if (m->Class == IDCMP_MOUSEMOVE) {
        LONG iw = w->Width - w->BorderLeft - w->BorderRight;
        LONG ih = w->Height - w->BorderTop - w->BorderBottom;
        int f_h = (g_shell_tf && g_shell_tf->tf_YSize) ? (int)g_shell_tf->tf_YSize : 8;
        int lh = f_h + 3; if (lh < 10) lh = 10;
        int vis = ih / lh; if (vis < 1) vis = 1;
        int total = g_shell_line + 1;
        int maxs = (total > vis) ? (total - vis) : 0;
        g_shell_scroll = (maxs > 0) ? (int)(((ULONG)(MAXPOT - w->VScrollInfo.VertPot) * (ULONG)maxs) / MAXPOT) : 0;
        LONG content_w = (LONG)(SHELL_COLS * 8 + 16);
        LONG max_x = (content_w > iw) ? (content_w - iw) : 0;
        w->ScrollX = (max_x > 0) ? (LONG)(((ULONG)w->HScrollInfo.HorizPot * (ULONG)max_x) / MAXPOT) : 0;
        intuition_redraw_window(w);
    }
}

static void shell_on_close(struct Window *w) { CloseWindow(w); g_shell_win = NULL; }

void wb_shell_open(void) {
    if (g_shell_win) {
        if (g_shell_win->IsIconified) UniconifyWindow(g_shell_win);
        ActivateWindow(g_shell_win);
        intuition_redraw_all();
        return;
    }
    struct TagItem tags[] = {
        { WA_Left, 150 }, { WA_Top, 38 }, { WA_Width, 680 }, { WA_Height, 330 },
        { WA_MinWidth, 240 }, { WA_MinHeight, 120 },
        { WA_Title, (ULONG)(uintptr_t)"AmI x64 Shell (MC68060 / POSIX glibc 2.39)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_HASZOOM | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { TAG_DONE, 0 }
    };
    g_shell_win = OpenWindowTagList(NULL, tags);
    if (g_shell_win) {
        g_shell_win->CustomScroll = TRUE;
        g_shell_win->OnRedraw = shell_redraw;
        g_shell_win->OnEvent = shell_event;
        g_shell_win->OnClose = shell_on_close;
        SetMenuStrip(g_shell_win, g_wb_menu);
        shell_update_scroll();
    }
}

/* ==================== Fonts & Prefs Application ==================== */
static void populate_desktop_icons(void);
static void update_bar_info(void);
void wb_desktop_apply_prefs(void) {
    if (!g_wb_scr) return;
    gfx_set_palette_preset(g_wb_prefs.palette_preset);
    for (int i = 0; i < 8; i++) g_wb_scr->RastPort.ColorMap->ColorTable[i] = g_wb_prefs.palette[i];
    ULONG pat_c0 = g_wb_prefs.wb_pat_c0 ? g_wb_prefs.wb_pat_c0 : g_wb_prefs.palette[0];
    ULONG pat_c1 = gfx_argb_shade(pat_c0, gfx_argb_luma(pat_c0) < 110 ? 22 : -18);
    g_wb_scr->WBPatternID = g_wb_prefs.wb_pattern;
    g_wb_scr->WBPatternC0 = pat_c0;
    g_wb_scr->WBPatternC1 = pat_c1;
    g_wb_scr->WinPatternID = g_wb_prefs.win_pattern;
    g_wb_scr->OpaqueDrag = g_wb_prefs.opaque_drag;
    intuition_set_pointer_preset(g_wb_prefs.pointer_preset);
    intuition_set_mouse_speed(g_wb_prefs.mouse_speed);
    intuition_set_dblclick_ms(g_wb_prefs.dblclick_ms);

    /* Push unified live theme to Intuition & ReAction */
    {
        rx_theme_t th;
        rx_get_theme(&th);
        if (!th.has_ext_colors) {
            th.style = g_wb_prefs.reaction_style;
            th.bevel = g_wb_prefs.reac_bevel;
            th.glyph = g_wb_prefs.reac_glyph;
            th.spacing = g_wb_prefs.reac_spacing;
            th.title_gradient = g_wb_prefs.title_gradient;
            th.prop_3d = g_wb_prefs.reac_3d_prop;
            th.label_3d = g_wb_prefs.reac_3d_label;
            th.look_3d = g_wb_prefs.reac_3d_look;
            th.simple_refresh = g_wb_prefs.reac_simple_refresh;
            th.wb_borderless = g_wb_prefs.wb_borderless;
            th.win_pattern = g_wb_prefs.win_pattern;
            th.pat_c0 = g_wb_prefs.palette[0];
            th.pat_c1 = gfx_argb_shade(th.pat_c0, gfx_argb_luma(th.pat_c0) < 110 ? 22 : -18);
            for (int i = 0; i < 8; i++) th.palette[i] = g_wb_prefs.palette[i];
            rx_set_theme(&th);
        } else {
            g_wb_scr->WBPatternID = th.desktop_pattern;
            g_wb_scr->WBPatternC0 = th.desktop_bg;
            g_wb_scr->WBPatternC1 = th.desktop_pat_c1;
            for (int i = 0; i < 8; i++) g_wb_scr->RastPort.ColorMap->ColorTable[i] = th.palette[i];
            rx_set_theme(&th);
        }
    }

    if (g_icon_tf) CloseFont(g_icon_tf);
    struct TextAttr ita = { g_wb_prefs.icon_font_name, g_wb_prefs.icon_font_size, g_wb_prefs.icon_font_style, 0 };
    g_icon_tf = OpenDiskFont(&ita);
    if (!g_icon_tf) g_icon_tf = font_builtin_topaz(8);

    struct TextFont *prev_scr_tf = g_scr_tf;
    if (g_scr_tf) CloseFont(g_scr_tf);
    struct TextAttr sta = { g_wb_prefs.scr_font_name, g_wb_prefs.scr_font_size, 0, 0 };
    g_scr_tf = OpenDiskFont(&sta);
    if (!g_scr_tf) g_scr_tf = font_builtin_topaz(8);
    g_wb_scr->sc_TextFont = g_scr_tf;
    if (g_scr_tf) {
        g_wb_scr->sc_TextAttr.ta_YSize = g_scr_tf->tf_YSize;
        g_wb_scr->Font = &g_wb_scr->sc_TextAttr;
        SetFont(&g_wb_scr->RastPort, g_scr_tf);
    }

    if (g_shell_tf) CloseFont(g_shell_tf);
    struct TextAttr syta = { g_wb_prefs.sys_font_name, g_wb_prefs.sys_font_size, 0, 0 };
    g_shell_tf = OpenDiskFont(&syta);
    if (!g_shell_tf) g_shell_tf = font_builtin_topaz(8);

    gfx_set_default_text_fx(g_wb_prefs.sys_font_aa, g_wb_prefs.sys_font_shadow);
    intuition_set_font_fx(g_wb_prefs.icon_font_aa, g_wb_prefs.icon_font_shadow,
                          g_wb_prefs.sys_font_aa, g_wb_prefs.sys_font_shadow,
                          g_wb_prefs.menu_font_aa, g_wb_prefs.menu_font_shadow);
    intuition_set_magicmenu_opts(g_wb_prefs.mm_enabled, g_wb_prefs.mm_sticky,
                                 g_wb_prefs.mm_style, g_wb_prefs.mm_drop_shadow,
                                 g_wb_prefs.mm_remember_last, g_wb_prefs.mm_keyboard_nav,
                                 g_wb_prefs.mm_highlight_style, g_wb_prefs.mm_opacity_pct);

    /* Propagate live screen font to open standard windows */
    if (g_scr_tf) {
        struct Window *wins[64];
        int nw = intuition_get_window_list(wins, 64);
        for (int i = 0; i < nw; i++) {
            struct Window *w = wins[i];
            if (!w) continue;
            if (w->IFont == NULL || w->IFont == prev_scr_tf) {
                w->IFont = g_scr_tf;
                if (w->RPort) SetFont(w->RPort, g_scr_tf);
            }
        }
    }

    ULONG mid = 0, mw = 0, mh = 0, mf = 0; UBYTE md = 32; WORD ox = 0, oy = 0;
    gfx_get_active_mode(&mid, &mw, &mh, &md, &mf, &ox, &oy);
    if (mw >= 320 && mh >= 200 && (g_wb_scr->Width != (WORD)mw || g_wb_scr->Height != (WORD)mh)) {
        g_wb_prefs.mode_id = mid;
        g_wb_prefs.scr_w = mw;
        g_wb_prefs.scr_h = mh;
        g_wb_prefs.scr_depth = md;
        g_wb_prefs.scr_flags = mf;
        g_wb_prefs.oscan_x = ox;
        g_wb_prefs.oscan_y = oy;
        intuition_resize_screen(mw, mh, mid);
        populate_desktop_icons();
        update_bar_info();
        gfx_present_full();
    }
}

void wb_reconfigure_screen(ULONG mode_id, ULONG w, ULONG h, UBYTE depth, ULONG flags, WORD ox, WORD oy) {
    gfx_set_border_color(g_wb_prefs.border_color);
    gfx_set_display_mode(mode_id, w, h, depth, flags, ox, oy);
    ULONG mid = 0, mw = 0, mh = 0, mf = 0; UBYTE md = 32; WORD gx = 0, gy = 0;
    gfx_get_active_mode(&mid, &mw, &mh, &md, &mf, &gx, &gy);
    g_wb_prefs.mode_id = mid;
    g_wb_prefs.scr_w = mw;
    g_wb_prefs.scr_h = mh;
    g_wb_prefs.scr_depth = md;
    g_wb_prefs.scr_flags = mf;
    g_wb_prefs.oscan_x = gx;
    g_wb_prefs.oscan_y = gy;
    if (g_wb_scr) {
        intuition_resize_screen(mw, mh, mid);
        populate_desktop_icons();
        update_bar_info();
        wb_desktop_redraw_all();
        gfx_present_full();
    }
}

void wb_desktop_set_status(const char *msg) {
    if (msg) wb_strncpy(g_last_msg, msg, sizeof(g_last_msg) - 1);
}
void wb_desktop_set_show_pc_vols(BOOL show) { g_show_pc_vols = show; wb_desktop_redraw_all(); }
BOOL wb_desktop_get_show_pc_vols(void) { return g_show_pc_vols; }
void wb_desktop_redraw_all(void) { if (g_wb_running) intuition_redraw_all(); }
void wb_desktop_request_quit(void) { g_wb_quit_req = TRUE; }
BOOL wb_desktop_is_running(void) { return g_wb_running; }

static void update_bar_info_force(BOOL force) {
    static ULONG last_ep = 0;
    static ULONG last_mid = 0;
    static ULONG last_w = 0, last_h = 0;
    struct ClockData cd;
    ULONG ep = wb_unix_time();
    ULONG mid = 0, mw = 0, mh = 0, mf = 0; UBYTE md = 32; WORD ox = 0, oy = 0;
    gfx_get_active_mode(&mid, &mw, &mh, &md, &mf, &ox, &oy);
    if (!force && ep == last_ep && mid == last_mid && mw == last_w && mh == last_h) return;
    last_ep = ep; last_mid = mid; last_w = mw; last_h = mh;
    /* Unix 1970 -> Amiga 1978 offset = 252460800 */
    ULONG am = (ep > 252460800U) ? (ep - 252460800U) : 0;
    Amiga2Date(am, &cd);
    ULONG exec_mb = exec_avail_mem(MEMF_ANY) / (1024U * 1024U);
    ULONG posix_mb = (mmu68_free_frames() * 4096U) / (1024U * 1024U);
    const char *mname = gfx_active_monitor_name();
    char mshort[16];
    wb_strncpy(mshort, mname ? mname : "RTG", 15); mshort[15] = 0;
    if (wb_strcmp(mshort, "RTG_GOP") == 0) wb_strcpy(mshort, "RTG");
    char info[96];
    if (g_wb_prefs.show_clock_in_bar && mw >= 600) {
        if (wb_cx_is_active("TitleClock")) {
            wb_titleclock_format(info, (int)sizeof(info));
        } else {
            wb_snprintf(info, sizeof(info), "[%s %ux%u]  E:%uM P:%uM  %02u:%02u",
                        mshort, (unsigned)mw, (unsigned)mh, (unsigned)exec_mb, (unsigned)posix_mb, cd.hour, cd.min);
        }
    } else if (mw >= 600) {
        wb_snprintf(info, sizeof(info), "[%s %ux%u]  E:%uM P:%uM",
                    mshort, (unsigned)mw, (unsigned)mh, (unsigned)exec_mb, (unsigned)posix_mb);
    } else {
        wb_snprintf(info, sizeof(info), "[%s %ux%u]", mshort, (unsigned)mw, (unsigned)mh);
    }
    intuition_set_screen_bar_info(info);
}

static void update_bar_info(void) { update_bar_info_force(FALSE); }

void wb_desktop_tick_bar(void) {
    if (g_wb_running) update_bar_info();
}

/* ==================== Interactive Screen Bar Tray Indicators ==================== */
static LONG g_tray_mem_x = 0, g_tray_mem_w = 0;
static LONG g_tray_net_x = 0, g_tray_net_w = 0;
static LONG g_tray_spk_x = 0, g_tray_spk_w = 0;
static LONG g_tray_tm_x  = 0, g_tray_tm_w  = 0;
static BOOL g_tray_muted = FALSE;

static int wb_sys_health_level(void) {
    ULONG free_b = exec_avail_mem(MEMF_FAST);
    ULONG tot_b  = exec_avail_mem(MEMF_FAST | MEMF_TOTAL);
    if (tot_b == 0) { free_b = exec_avail_mem(MEMF_ANY); tot_b = exec_avail_mem(MEMF_TOTAL); }
    int pct_used = (tot_b > 0) ? (int)((uint64_t)(tot_b > free_b ? tot_b - free_b : 0) * 100ULL / tot_b) : 0;
    int np = 0;
#ifdef PFS3_FREESTANDING
    np = posix_proc_count();
#endif
    if (pct_used >= 88 || np >= 20) return 2; /* Red: critical */
    if (pct_used >= 70 || np >= 10) return 1; /* Yellow: elevated */
    return 0;                                 /* Green: healthy */
}

static LONG wb_tray_draw(struct Screen *scr, struct RastPort *rp, LONG bh) {
    if (!scr || !rp || scr->Width < 500) {
        g_tray_mem_w = g_tray_net_w = g_tray_spk_w = g_tray_tm_w = 0;
        return 0;
    }
    LONG right = scr->Width - 26;
    LONG y0 = 2;
    LONG ih = (bh > 6) ? (bh - 4) : 14;
    LONG cy = bh / 2;

    /* 1. Speaker Mute / Unmute (22px) */
    g_tray_spk_w = 22;
    g_tray_spk_x = right - g_tray_spk_w;
    right = g_tray_spk_x - 4;
    BOOL spk_on = (!g_tray_muted && g_wb_prefs.snd_audio_beep);
    gfx_fill_rect_argb(rp, g_tray_spk_x, y0, g_tray_spk_w, ih, spk_on ? 0xFF20384CU : 0xFF552222U);
    gfx_draw_bevel(rp, g_tray_spk_x, y0, g_tray_spk_w, ih, TRUE, 0xFFFFFFFFU, 0xFF111111U);
    /* Speaker cone */
    gfx_fill_rect_argb(rp, g_tray_spk_x + 4, cy - 2, 3, 5, 0xFFFFFFFFU);
    gfx_draw_line_argb(rp, g_tray_spk_x + 7, cy - 2, g_tray_spk_x + 10, cy - 5, 0xFFFFFFFFU);
    gfx_draw_line_argb(rp, g_tray_spk_x + 7, cy + 2, g_tray_spk_x + 10, cy + 5, 0xFFFFFFFFU);
    gfx_draw_line_argb(rp, g_tray_spk_x + 10, cy - 5, g_tray_spk_x + 10, cy + 5, 0xFFFFFFFFU);
    if (spk_on) {
        gfx_draw_line_argb(rp, g_tray_spk_x + 13, cy - 2, g_tray_spk_x + 13, cy + 2, 0xFF66EE88U);
        gfx_draw_line_argb(rp, g_tray_spk_x + 16, cy - 4, g_tray_spk_x + 16, cy + 4, 0xFF66EE88U);
    } else {
        gfx_draw_line_argb(rp, g_tray_spk_x + 12, cy - 4, g_tray_spk_x + 18, cy + 4, 0xFFFF5555U);
        gfx_draw_line_argb(rp, g_tray_spk_x + 18, cy - 4, g_tray_spk_x + 12, cy + 4, 0xFFFF5555U);
    }

    /* 2. Network / WiFi Signal Indicator (24px) */
    g_tray_net_w = 24;
    g_tray_net_x = right - g_tray_net_w;
    right = g_tray_net_x - 4;
    k68_net_info_t ni;
    wb_memset(&ni, 0, sizeof(ni));
#ifdef PFS3_FREESTANDING
    net_get_info(&ni);
#endif
    ULONG net_col = ni.link_up ? 0xFF44DD66U : (ni.present ? 0xFFEEAA22U : 0xFF888888U);
    gfx_fill_rect_argb(rp, g_tray_net_x, y0, g_tray_net_w, ih, 0xFF1D2C3DU);
    gfx_draw_bevel(rp, g_tray_net_x, y0, g_tray_net_w, ih, TRUE, 0xFFFFFFFFU, 0xFF111111U);
    gfx_fill_rect_argb(rp, g_tray_net_x + 5,  y0 + ih - 5,  3, 3, net_col);
    gfx_fill_rect_argb(rp, g_tray_net_x + 10, y0 + ih - 8,  3, 6, ni.present ? net_col : 0xFF555555U);
    gfx_fill_rect_argb(rp, g_tray_net_x + 15, y0 + ih - 12, 3, 10, ni.link_up ? net_col : 0xFF555555U);

    /* 3. Free / Total Fast Memory Indicator */
    ULONG free_fast_b = exec_avail_mem(MEMF_FAST);
    ULONG tot_fast_b = exec_avail_mem(MEMF_FAST | MEMF_TOTAL);
    if (tot_fast_b == 0) {
        free_fast_b = exec_avail_mem(MEMF_ANY);
        tot_fast_b = exec_avail_mem(MEMF_TOTAL);
    }
    ULONG free_mb = free_fast_b / (1024U * 1024U);
    ULONG tot_mb  = tot_fast_b  / (1024U * 1024U);
    char mbuf[32];
    wb_snprintf(mbuf, sizeof(mbuf), "F:%u/%uM", (unsigned)free_mb, (unsigned)tot_mb);
    WORD mtw = TextLength(rp, mbuf, (ULONG)wb_strlen(mbuf));
    g_tray_mem_w = mtw + 14;
    if (g_tray_mem_w < 78) g_tray_mem_w = 78;
    g_tray_mem_x = right - g_tray_mem_w;
    right = g_tray_mem_x - 4;
    gfx_fill_rect_argb(rp, g_tray_mem_x, y0, g_tray_mem_w, ih, 0xFF1D2C3DU);
    if (tot_fast_b > 0) {
        ULONG used_b = (tot_fast_b > free_fast_b) ? (tot_fast_b - free_fast_b) : 0;
        LONG gw = (LONG)((uint64_t)(g_tray_mem_w - 4) * used_b / tot_fast_b);
        if (gw > 0) {
            ULONG gcol = (gw * 10 > (g_tray_mem_w - 4) * 8) ? 0xFFCC4433U : 0xFF3377BBU;
            gfx_fill_rect_argb(rp, g_tray_mem_x + 2, y0 + 2, gw, ih - 4, gcol);
        }
    }
    gfx_draw_bevel(rp, g_tray_mem_x, y0, g_tray_mem_w, ih, TRUE, 0xFFFFFFFFU, 0xFF111111U);
    LONG mty = (bh + (LONG)rp->TxBaseline) / 2;
    if (mty > bh - 3) mty = bh - 3;
    gfx_draw_text_argb(rp, g_tray_mem_x + (g_tray_mem_w - mtw) / 2, mty, mbuf, -1, 0xFFFFFFFFU, 0, FALSE);

    /* 4. Task Manager Red / Yellow / Green Health Indicator */
    int lvl = wb_sys_health_level();
    ULONG dot_col = (lvl == 2) ? 0xFFEE3333U : ((lvl == 1) ? 0xFFEEEE22U : 0xFF33DD55U);
    g_tray_tm_w = 34;
    g_tray_tm_x = right - g_tray_tm_w;
    right = g_tray_tm_x - 4;
    gfx_fill_rect_argb(rp, g_tray_tm_x, y0, g_tray_tm_w, ih, 0xFF1D2C3DU);
    gfx_draw_bevel(rp, g_tray_tm_x, y0, g_tray_tm_w, ih, TRUE, 0xFFFFFFFFU, 0xFF111111U);
    gfx_fill_rect_argb(rp, g_tray_tm_x + 4, cy - 3, 7, 7, dot_col);
    gfx_draw_text_argb(rp, g_tray_tm_x + 14, mty, "TM", -1, 0xFFFFFFFFU, 0, FALSE);

    return (scr->Width - 26) - right;
}

static BOOL wb_tray_click(LONG mx, LONG my, BOOL dbl) {
    (void)my;
    if (g_tray_spk_w > 0 && mx >= g_tray_spk_x && mx < g_tray_spk_x + g_tray_spk_w) {
        if (dbl) {
            wb_app_prefs_sound();
        } else {
            g_tray_muted = !g_tray_muted;
            g_wb_prefs.snd_audio_beep = !g_tray_muted;
            intuition_redraw_all();
        }
        return TRUE;
    }
    if (g_tray_net_w > 0 && mx >= g_tray_net_x && mx < g_tray_net_x + g_tray_net_w) {
        if (dbl) wb_app_prefs_network();
        return TRUE;
    }
    if (g_tray_mem_w > 0 && mx >= g_tray_mem_x && mx < g_tray_mem_x + g_tray_mem_w) {
        if (dbl) wb_app_prefs_memory();
        return TRUE;
    }
    if (g_tray_tm_w > 0 && mx >= g_tray_tm_x && mx < g_tray_tm_x + g_tray_tm_w) {
        if (dbl) wb_app_taskmanager();
        return TRUE;
    }
    return FALSE;
}

/* ==================== Priority Task Manager Window ==================== */
#define TM_MAX_ROWS 64
typedef struct tm_row {
    BOOL     is_proc;
    uint32_t pid;
    uint32_t mem_kb;
    int      state;
    struct Window *win;
    char     name[48];
    char     path[128];
} tm_row_t;

typedef struct tm_st {
    struct Gadget *glist;
    struct Window *win;
    tm_row_t       rows[TM_MAX_ROWS];
    int            count;
    int            sel;
    ULONG          last_tick_ms;
    BOOL           topmost;
    char           status[112];
} tm_st_t;

static struct Window *g_tm_win = NULL;

static void tm_refresh_rows(tm_st_t *st) {
    if (!st) return;
    int n = 0;
#ifdef PFS3_FREESTANDING
    k68_proc_info_t plist[40];
    int np = posix_list_procs(plist, 40);
    for (int i = 0; i < np && n < TM_MAX_ROWS; i++) {
        tm_row_t *r = &st->rows[n++];
        wb_memset(r, 0, sizeof(*r));
        r->is_proc = TRUE;
        r->pid = plist[i].pid;
        r->mem_kb = plist[i].mem_kb;
        r->state = plist[i].state;
        wb_strncpy(r->name, plist[i].comm, sizeof(r->name) - 1);
        wb_strncpy(r->path, plist[i].exe_path, sizeof(r->path) - 1);
    }
#endif
    struct Window *wins[40];
    int nw = intuition_get_window_list(wins, 40);
    for (int i = 0; i < nw && n < TM_MAX_ROWS; i++) {
        struct Window *w = wins[i];
        if (!w || w == st->win) continue;
        tm_row_t *r = &st->rows[n++];
        wb_memset(r, 0, sizeof(*r));
        r->is_proc = FALSE;
        r->win = w;
        r->mem_kb = (uint32_t)((ULONG)w->Width * (ULONG)w->Height * 4U / 1024U);
        wb_strncpy(r->name, (w->Title && w->Title[0]) ? w->Title : "(Window)", sizeof(r->name) - 1);
        wb_strcpy(r->path, "SYS:");
    }
    st->count = n;
    if (st->sel >= n) st->sel = (n > 0) ? (n - 1) : 0;
}

static void tm_draw(struct Window *w, struct RastPort *rp) {
    tm_st_t *st = (tm_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    int lvl = wb_sys_health_level();
    ULONG hdr_bg = (lvl == 2) ? 0xFF7A1F1FU : ((lvl == 1) ? 0xFF6B5A12U : 0xFF1F5E38U);
    const char *lbl = (lvl == 2) ? "CRITICAL" : ((lvl == 1) ? "ELEVATED" : "HEALTHY");
    ULONG free_b = exec_avail_mem(MEMF_FAST);
    ULONG tot_b  = exec_avail_mem(MEMF_FAST | MEMF_TOTAL);
    if (tot_b == 0) { free_b = exec_avail_mem(MEMF_ANY); tot_b = exec_avail_mem(MEMF_TOTAL); }
    char hbuf[140];
    uint32_t smp_c = 1U, smp_w = 0U, smp_p = 0U, smp_afb = 0U;
    if (xexp_r32(KPV_XEXP_MAGIC) == KPV_XEXP_MAGIC_VAL) {
        smp_c   = xexp_r32(KPV_XEXP_SMP_CORES);
        smp_w   = xexp_r32(KPV_XEXP_SMP_WORKERS);
        smp_p   = xexp_r32(KPV_XEXP_SMP_PAR_JOBS);
        smp_afb = xexp_r32(KPV_XEXP_SMP_ASYNC_FB);
    }
    wb_snprintf(hbuf, sizeof(hbuf), "RAM:%u/%uM  SMP:%uC(%uAP) Par:%u AFB:%u  MT:%s J:%u C:%u",
                (unsigned)(free_b >> 20), (unsigned)(tot_b >> 20),
                (unsigned)smp_c, (unsigned)smp_w, (unsigned)smp_p, (unsigned)smp_afb,
                g_wb_mt_active ? "ON" : "OFF", (unsigned)g_wb_mt_jobs,
                (unsigned)intuition_coalesced_count());
    (void)lbl;
    gfx_fill_rect_argb(rp, 8, 6, 540, 26, hdr_bg);
    gfx_draw_text_argb(rp, 14, 23, hbuf, -1, 0xFFFFFFFFU, 0, FALSE);

    /* List box */
    gfx_fill_rect_argb(rp, 8, 38, 540, 196, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 8, 38, 540, 196, TRUE, 0xFFFFFFFFU, 0xFF333333U);
    gfx_fill_rect_argb(rp, 10, 40, 536, 18, 0xFF2B4C7EU);
    gfx_draw_text_argb(rp, 16, 53, "Type   PID   Name                         Mem(KB)  Location", -1, 0xFFFFFFFFU, 0, FALSE);
    LONG y = 60;
    for (int i = 0; i < st->count && i < 10; i++) {
        const tm_row_t *r = &st->rows[i];
        BOOL hi = (i == st->sel);
        if (hi) gfx_fill_rect_argb(rp, 10, y, 536, 17, intuition_theme_accent_argb(rp));
        ULONG tc = hi ? 0xFFFFFFFFU : 0xFF111111U;
        char line[128];
        if (r->is_proc) {
            wb_snprintf(line, sizeof(line), "PROC   %-5u %-26.26s  %6u   %.28s",
                        (unsigned)r->pid, r->name, (unsigned)r->mem_kb, r->path[0] ? r->path : "-");
        } else {
            wb_snprintf(line, sizeof(line), "WIN    -     %-26.26s  %6u   Workbench",
                        r->name, (unsigned)r->mem_kb);
        }
        gfx_draw_text_argb(rp, 16, y + 12, line, -1, tc, 0, FALSE);
        y += 17;
    }

    gfx_fill_rect_argb(rp, 8, 272, 540, 18, 0xFF222832U);
    gfx_draw_text_argb(rp, 14, 285, st->status, -1, 0xFFDCEBFFU, 0, FALSE);
}

static void tm_close(struct Window *w) {
    tm_st_t *st = (tm_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    if (g_tm_win == w) g_tm_win = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void tm_tick(struct Window *w) {
    tm_st_t *st = (tm_st_t *)w->UserData;
    if (!st) return;
    ULONG now = wb_millis();
    if (now - st->last_tick_ms >= 1000U) {
        st->last_tick_ms = now;
        tm_refresh_rows(st);
        intuition_redraw_window(w);
    }
}

static void tm_locate_path(const char *path, char *status, size_t cap) {
    if (!path || !path[0]) { wb_strcpy(status, "No disk path recorded for this item."); return; }
    char dir[128];
    wb_strncpy(dir, path, sizeof(dir) - 1);
    dir[sizeof(dir) - 1] = 0;
    char *slash = NULL;
    for (char *p = dir; *p; p++) if (*p == '/' || *p == ':') slash = p;
    if (slash) { if (*slash == ':') slash[1] = 0; else *slash = 0; }
    if (!dir[0]) wb_strcpy(dir, "SYS:");
    wb_desktop_open_drawer(dir);
    wb_snprintf(status, cap, "Opened drawer: %s", dir);
}

static void tm_ev(struct Window *w, struct IntuiMessage *m) {
    tm_st_t *st = (tm_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { tm_close(w); return; }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG ly = m->MouseY - w->BorderTop;
        if (ly >= 60 && ly < 230) {
            int idx = (int)((ly - 60) / 17);
            if (idx >= 0 && idx < st->count) {
                st->sel = idx;
                intuition_redraw_window(w);
            }
        }
        return;
    }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        UWORD gid = g->GadgetID;
        tm_row_t *r = (st->sel >= 0 && st->sel < st->count) ? &st->rows[st->sel] : NULL;
        if (gid == 1) { /* Refresh */
            tm_refresh_rows(st);
            wb_strcpy(st->status, "Refreshed task and window list.");
        } else if (gid == 2 && r) { /* Kill */
            if (r->is_proc) {
#ifdef PFS3_FREESTANDING
                int rc = posix_kill_pid(r->pid, 9);
                wb_snprintf(st->status, sizeof(st->status), rc == 0 ? "Killed PID %u (%s)." : "Failed to kill PID %u.",
                            (unsigned)r->pid, r->name);
#endif
            } else if (r->win) {
                if (r->win->OnClose) r->win->OnClose(r->win);
                else CloseWindow(r->win);
                wb_snprintf(st->status, sizeof(st->status), "Closed window: %s", r->name);
            }
            tm_refresh_rows(st);
        } else if (gid == 3 && r) { /* Restart */
            if (r->is_proc && r->path[0]) {
                char spath[128];
                wb_strncpy(spath, r->path, sizeof(spath) - 1);
                spath[sizeof(spath) - 1] = 0;
#ifdef PFS3_FREESTANDING
                (void)posix_kill_pid(r->pid, 9);
#endif
                wb_desktop_spawn_app(spath, NULL);
                wb_snprintf(st->status, sizeof(st->status), "Restarted: %s", spath);
                tm_refresh_rows(st);
            } else {
                wb_strcpy(st->status, "Restart applies to running POSIX applications.");
            }
        } else if (gid == 4 && r) { /* Locate on Disk */
            tm_locate_path(r->path, st->status, sizeof(st->status));
        } else if (gid == 5 && r) { /* To Front */
            if (!r->is_proc && r->win) {
                WindowToFront(r->win);
                ActivateWindow(r->win);
                wb_snprintf(st->status, sizeof(st->status), "Brought window to front: %s", r->name);
            } else {
                wb_strcpy(st->status, "Select a WIN row to bring its window to front.");
            }
        } else if (gid == 6) { /* Always On Top */
            st->topmost = gt_get_val(g) ? TRUE : FALSE;
            w->AlwaysOnTop = st->topmost;
            if (st->topmost) WindowToFront(w);
            wb_strcpy(st->status, st->topmost ? "Task Manager pinned on top." : "Task Manager normal z-order.");
        }
        intuition_redraw_all();
    }
}

void wb_app_taskmanager(void) {
    if (g_tm_win) {
        WindowToFront(g_tm_win);
        ActivateWindow(g_tm_win);
        intuition_redraw_all();
        return;
    }
    tm_st_t *st = (tm_st_t *)wb_zalloc(sizeof(tm_st_t));
    if (!st) return;
    st->topmost = TRUE;
    st->last_tick_ms = wb_millis();
    wb_strcpy(st->status, "Select a process or window, then choose Kill / Restart / Locate.");

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget b1 = { 8,   242, 74, 22, (STRPTR)"Refresh", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b1, NULL);
    struct NewGadget b2 = { 88,  242, 66, 22, (STRPTR)"Kill",    NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b2, NULL);
    struct NewGadget b3 = { 160, 242, 74, 22, (STRPTR)"Restart", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b3, NULL);
    struct NewGadget b4 = { 240, 242, 92, 22, (STRPTR)"Locate",  NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b4, NULL);
    struct NewGadget b5 = { 338, 242, 82, 22, (STRPTR)"To Front",NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b5, NULL);
    struct NewGadget b6 = { 430, 245, 18, 16, (STRPTR)"Topmost", NULL, 6, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t6[] = { { GTCB_Checked, 1U }, { TAG_DONE, 0 } };
    CreateGadgetA(CHECKBOX_KIND, g, &b6, t6);
    st->glist = glist;

    struct Screen *scr = intuition_get_wb_screen();
    WORD wx = (scr && scr->Width > 576) ? (WORD)((scr->Width - 568) / 2) : 16;
    WORD wy = (scr && scr->Height > 340) ? (WORD)((scr->Height - 324) / 2) : 32;
    struct TagItem wt[] = {
        { WA_Left, (IPTR)wx }, { WA_Top, (IPTR)wy }, { WA_Width, 568 }, { WA_Height, 326 },
        { WA_Title, (IPTR)"AmI x64 Task Manager (Priority)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->AlwaysOnTop = TRUE;
        w->OnRedraw = tm_draw;
        w->OnEvent = tm_ev;
        w->OnClose = tm_close;
        w->OnTick = tm_tick;
        st->win = w;
        g_tm_win = w;
        tm_refresh_rows(st);
    } else {
        FreeGadgets(glist);
        wb_free(st);
    }
    intuition_redraw_all();
}

/* ==================== Desktop Icons & Iconified AppIcons ==================== */
static void add_desk_icon(const char *label, const char *path, int wb_type, WORD x, WORD y) {
    if (g_desk_cnt >= MAX_DESK_ICONS) return;
    desk_icon_t *di = &g_desk_icons[g_desk_cnt++];
    wb_strncpy(di->label, label, 31);
    wb_strncpy(di->path, path, 127);
    di->wb_type = wb_type;
    di->x = x; di->y = y;
    di->dob = GetDiskObject(path);
    if (!di->dob) di->dob = icon_make_deficon_for_path(path, TRUE, wb_type);
}

static void populate_desktop_icons(void) {
    for (int i = 0; i < g_desk_cnt; i++) if (g_desk_icons[i].dob) FreeDiskObject(g_desk_icons[i].dob);
    g_desk_cnt = 0;
    WORD sw = g_wb_scr ? g_wb_scr->Width : 1024;
    WORD sh = g_wb_scr ? g_wb_scr->Height : 768;
    WORD rx = (WORD)(sw - 86);
    if (rx < 120) rx = 120;
    WORD trash_y = (WORD)(sh - 88);
    if (trash_y < 180) trash_y = 180;
    WORD step = (sh < 520) ? 62 : 76;

    add_desk_icon("AmigaSys", "SYS:", WBDISK, 24, 34);
    add_desk_icon("RAM Disk", "RAM:", WBDISK, 24, (WORD)(34 + step));
    {
        WORD vx = 24;
        WORD vy = (WORD)(34 + step * 2);
        for (int i = 0; i < vfs_mount_count(); i++) {
            k68_mount_t *mt = vfs_get_mount(i);
            if (!mt || !mt->mnt || mt->is_sys) continue;
            if (!mt->is_virtual && !g_show_pc_vols) continue;
            if (vy + 64 > trash_y) {
                vx = (WORD)(vx + 86);
                vy = 34;
                if (vx > rx - 96) break;
            }
            char vp[24]; wb_snprintf(vp, sizeof(vp), "%s:", mt->dev_name);
            add_desk_icon(mt->mnt->label[0] ? mt->mnt->label : mt->dev_name, vp, WBDISK, vx, vy);
            vy = (WORD)(vy + step);
        }
    }
    {
        const char *dl_path = wb_downloads_get_dir();
        add_desk_icon("Downloads", dl_path, WBDRAWER, 24, (WORD)(trash_y - step));
        if (g_desk_cnt > 0 && wb_stricmp(dl_path, "SYS:Downloads") != 0) {
            struct DiskObject *dd = GetDiskObject("SYS:Downloads");
            if (dd) {
                if (g_desk_icons[g_desk_cnt - 1].dob) FreeDiskObject(g_desk_icons[g_desk_cnt - 1].dob);
                g_desk_icons[g_desk_cnt - 1].dob = dd;
            }
        }
    }
    add_desk_icon("Trashcan", "SYS:Trashcan", WBGARBAGE, 24, trash_y);

    WORD ry = 34;
    static const struct { const char *lbl; const char *path; int wt; } right_icons[9] = {
        { "Shell",      "SYS:System/Shell",                WBTOOL },
        { "AmigaWeb",   "SYS:Tools/AmigaWeb",              WBTOOL },
        { "FontViewer", "SYS:Tools/FontViewer",            WBTOOL },
        { "MultiView",  "SYS:Utilities/MultiView",         WBTOOL },
        { "Clock",      "SYS:Utilities/Clock",             WBTOOL },
        { "Calculator", "SYS:Tools/Calculator",            WBTOOL },
        { "Exchange",   "SYS:Tools/Commodities/Exchange",  WBTOOL },
        { "Welcome",    "SYS:Samples/welcome.guide",       WBPROJECT },
        { "Demos",      "SYS:Demos",                       WBDRAWER },
    };
    for (int i = 0; i < 9; i++) {
        if (ry + 56 > sh && i > 0) {
            ry = 34;
            rx = (WORD)(rx - 86);
            if (rx < 120) break;
        }
        add_desk_icon(right_icons[i].lbl, right_icons[i].path, right_icons[i].wt, rx, ry);
        ry = (WORD)(ry + step);
    }
    /* Load user Leave-Out icons persisted in SYS:.backdrop */
    {
        UBYTE *bd = NULL; ULONG bd_len = 0;
        if (wb_file_read_all("SYS:.backdrop", &bd, &bd_len) == 0 && bd && bd_len > 0) {
            WORD bx = 116, by = 34;
            char *s = (char *)bd;
            while (*s && g_desk_cnt < MAX_DESK_ICONS) {
                while (*s == '\r' || *s == '\n' || *s == ' ' || *s == '\t') s++;
                if (!*s) break;
                char line[128]; size_t k = 0;
                while (*s && *s != '\r' && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
                line[k] = '\0';
                if (!line[0]) continue;
                BOOL dup = FALSE;
                for (int i = 0; i < g_desk_cnt; i++) {
                    if (wb_stricmp(g_desk_icons[i].path, line) == 0) { dup = TRUE; break; }
                }
                if (dup) continue;
                const char *lbl = line;
                for (const char *p = line; *p; p++) if (*p == '/' || *p == ':') lbl = p + 1;
                fs_stat_t st;
                int wbt = WBPROJECT;
                if (vfs_stat(line, &st) == 0 && (st.mode & FS_MODE_IFDIR)) wbt = WBDRAWER;
                add_desk_icon(lbl[0] ? lbl : line, line, wbt, bx, by);
                by = (WORD)(by + step);
                if (by + 64 > sh) { by = 34; bx = (WORD)(bx + 86); }
            }
        }
        if (bd) wb_free(bd);
    }
}

static void drawer_on_close(struct Window *w);

static k68_mount_t *find_mount_for_path(const char *path) {
    if (!path || !path[0]) return NULL;
    char dev[24];
    int n = 0;
    while (path[n] && path[n] != ':' && n < (int)sizeof(dev) - 1) {
        dev[n] = path[n];
        n++;
    }
    dev[n] = '\0';
    if (!dev[0]) return NULL;
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        if (!mt || !mt->mnt) continue;
        if (wb_stricmp(mt->dev_name, dev) == 0) return mt;
        if (mt->mnt->label[0] && wb_stricmp(mt->mnt->label, dev) == 0) return mt;
    }
    return NULL;
}

static BOOL desk_path_is_protected_vol(const char *path) {
    if (!path || !path[0]) return TRUE;
    if (wb_strnicmp(path, "SYS:", 4) == 0 || wb_strnicmp(path, "RAM:", 4) == 0) return TRUE;
    k68_mount_t *mt = find_mount_for_path(path);
    if (!mt) return TRUE;
    if (mt->is_sys) return TRUE;
    return FALSE;
}

static BOOL vol_prefix_mounted(const char *path) {
    if (!path || !path[0]) return TRUE;
    if (wb_strnicmp(path, "SYS:", 4) == 0 || wb_strnicmp(path, "RAM:", 4) == 0 ||
        wb_strnicmp(path, "ENV:", 4) == 0 || wb_strnicmp(path, "ENVARC:", 7) == 0 ||
        wb_strnicmp(path, "T:", 2) == 0 || wb_strnicmp(path, "C:", 2) == 0 ||
        wb_strnicmp(path, "S:", 2) == 0 || wb_strnicmp(path, "LIBS:", 5) == 0 ||
        wb_strnicmp(path, "DEVS:", 5) == 0 || wb_strnicmp(path, "FONTS:", 6) == 0 ||
        wb_strnicmp(path, "L:", 2) == 0 || wb_strnicmp(path, "REXX:", 5) == 0 ||
        wb_strnicmp(path, "GDRIVE:", 7) == 0 || wb_strnicmp(path, "GD0:", 4) == 0 ||
        wb_strnicmp(path, "GoogleDrive:", 12) == 0) return TRUE;
    if (!wb_strchr(path, ':')) return TRUE;
    return find_mount_for_path(path) != NULL;
}

void wb_desktop_refresh_volumes(void) {
    if (!g_wb_running) return;
    for (int i = 0; i < MAX_DRAWERS; i++) {
        drawer_win_t *dw = g_drawers[i];
        if (dw && dw->win && !vol_prefix_mounted(dw->path)) {
            drawer_on_close(dw->win);
        }
    }
    populate_desktop_icons();
    wb_desktop_redraw_all();
}

static void drawer_scan(drawer_win_t *dw);
void wb_desktop_reload_icons(void) {
    if (!g_wb_running) return;
    populate_desktop_icons();
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i]) drawer_scan(g_drawers[i]);
    }
    intuition_redraw_all();
}

static void draw_icon_with_label(struct RastPort *rp, const struct DiskObject *dob,
                                 const char *label, LONG x, LONG y, BOOL selected) {
    if (!dob) return;
    ULONG *px = selected ? (dob->do_ARGBSelected ? dob->do_ARGBSelected : dob->do_ARGBNormal) : dob->do_ARGBNormal;
    int iw = dob->do_ImgW ? dob->do_ImgW : 40;
    int ih = dob->do_ImgH ? dob->do_ImgH : 36;
    ULONG bg = gfx_pen_to_argb(rp, 0);
    ULONG acc = gfx_pen_to_argb(rp, 3);
    int bg_luma = gfx_argb_luma(bg);
    if (!g_wb_prefs.wb_borderless) {
        ULONG shine = 0, shadow = 0;
        intuition_theme_bevel_colors(bg, &shine, &shadow);
        gfx_fill_rect_argb(rp, x - 3, y - 3, iw + 6, ih + 6, gfx_argb_shade(bg, bg_luma < 110 ? 18 : 10));
        gfx_draw_bevel(rp, x - 3, y - 3, iw + 6, ih + 6, selected, shine, shadow);
    }
    if (px) gfx_blit_argb_alpha(rp, x, y, iw, ih, px, iw);
    if (label && label[0]) {
        struct TextFont *old = rp->Font;
        SetFont(rp, g_icon_tf ? g_icon_tf : old);
        WORD lw = TextLength(rp, label, (ULONG)wb_strlen(label));
        LONG lx = x + (iw - lw) / 2;
        LONG ly = y + ih + (rp->TxBaseline ? rp->TxBaseline : 9) + (g_wb_prefs.wb_borderless ? 2 : 6);
        ULONG sel_fg = (gfx_argb_luma(acc) < 140) ? 0xFFFFFFFFU : 0xFF000000U;
        ULONG lbl_fg = (bg_luma < 115) ? 0xFFFFFFFFU : 0xFF000000U;
        ULONG sh_col = (bg_luma < 115) ? 0x88000000U : 0x55FFFFFFU;
        BOOL old_aa = TRUE, old_sh = FALSE; ULONG old_sc = 0;
        gfx_get_text_fx(&old_aa, &old_sh, &old_sc);
        if (selected) {
            gfx_fill_rect_argb(rp, lx - 2, ly - rp->TxBaseline - 1, lw + 4, rp->TxHeight + 2, acc);
            gfx_set_text_fx(g_wb_prefs.icon_font_aa, FALSE, 0);
        } else {
            gfx_set_text_fx(g_wb_prefs.icon_font_aa, g_wb_prefs.icon_font_shadow, sh_col);
        }
        gfx_draw_text_argb(rp, lx, ly, label, -1, selected ? sel_fg : lbl_fg, 0, FALSE);
        gfx_set_text_fx(old_aa, old_sh, old_sc);
        SetFont(rp, old);
    }
}

static void desktop_redraw(struct Screen *scr, struct RastPort *rp) {
    rp->Layer = NULL; rp->HasClip = FALSE; rp->OriginX = 0; rp->OriginY = 0;
    gfx_draw_pattern_rect(rp, 0, scr->BarHeight, scr->Width, scr->Height - scr->BarHeight,
                          scr->WBPatternID, scr->WBPatternC0, scr->WBPatternC1);
    for (int i = 0; i < g_desk_cnt; i++) {
        draw_icon_with_label(rp, g_desk_icons[i].dob, g_desk_icons[i].label,
                             g_desk_icons[i].x, g_desk_icons[i].y, g_desk_icons[i].selected);
    }
    /* Draw AppIcons (including OS 3.2 Iconified Windows!) */
    int ac = wb_appicon_count();
    for (int i = 0; i < ac; i++) {
        struct AppIcon *ai = wb_appicon_get(i);
        if (ai && ai->ai_DiskObj) {
            draw_icon_with_label(rp, ai->ai_DiskObj, ai->ai_Node.ln_Name, ai->ai_X, ai->ai_Y, FALSE);
        }
    }
}

static void on_win_iconified(struct Window *win) {
    struct DiskObject *dob = GetDefDiskObject(WBAPPICON);
    AddAppIconA((ULONG)(uintptr_t)win, (ULONG)(uintptr_t)win, win->Title ? win->Title : "App", NULL, NULL, dob, NULL);
    struct AppIcon *ai = wb_appicon_get(wb_appicon_count() - 1);
    if (ai) ai->ai_IsIconifiedWin = TRUE;
}
static void on_win_uniconified(struct Window *win) {
    int ac = wb_appicon_count();
    for (int i = 0; i < ac; i++) {
        struct AppIcon *ai = wb_appicon_get(i);
        if (ai && ai->ai_IsIconifiedWin && ai->ai_UserData == (ULONG)(uintptr_t)win) {
            if (ai->ai_DiskObj) FreeDiskObject(ai->ai_DiskObj);
            RemoveAppIcon(ai);
            return;
        }
    }
}

/* ==================== Drawer Windows ==================== */
static drawer_win_t *find_drawer_by_win(struct Window *w) {
    for (int i = 0; i < MAX_DRAWERS; i++) if (g_drawers[i] && g_drawers[i]->win == w) return g_drawers[i];
    return NULL;
}

static void drawer_sort_items(drawer_win_t *dw) {
    if (!dw || dw->view_mode == 0 || dw->item_cnt < 2) return;
    for (int i = 0; i < dw->item_cnt - 1; i++) {
        for (int j = i + 1; j < dw->item_cnt; j++) {
            BOOL swap = FALSE;
            if (dw->view_mode == 1) {
                if (wb_stricmp(dw->items[j].name, dw->items[i].name) < 0) swap = TRUE;
            } else if (dw->view_mode == 2) {
                if (dw->items[j].mtime > dw->items[i].mtime) swap = TRUE;
            } else if (dw->view_mode == 3) {
                if (dw->items[j].size > dw->items[i].size) swap = TRUE;
            }
            if (swap) {
                drawer_item_t tmp = dw->items[i];
                dw->items[i] = dw->items[j];
                dw->items[j] = tmp;
            }
        }
    }
}

static BOOL drawer_is_alive(const drawer_win_t *dw, uint32_t gen) {
    if (!dw) return FALSE;
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i] == dw && dw->gen == gen) return TRUE;
    }
    return FALSE;
}

static void drawer_scan(drawer_win_t *dw) {
    uint32_t my_gen = dw->gen;
    for (int i = 0; i < dw->item_cnt; i++) if (dw->items[i].dob) FreeDiskObject(dw->items[i].dob);
    dw->item_cnt = 0;
    fs_dirent_t *ents = (fs_dirent_t *)wb_zalloc(sizeof(fs_dirent_t) * 160U);
    if (!ents) { dw->scanning = FALSE; return; }
    int n = vfs_readdir(dw->path, ents, 160);
    int gx = 16, gy = 14;
    int col_w = 88, row_h = 68;
    int max_w = dw->win ? (dw->win->Width - 40) : 420;
    if (max_w < 120) max_w = 120;

    for (int i = 0; i < n && dw->item_cnt < MAX_DRAWER_ITEMS; i++) {
        if (g_wb_mt_stop || !drawer_is_alive(dw, my_gen)) { wb_free(ents); return; }
        if (wb_strcmp(ents[i].name, ".") == 0 || wb_strcmp(ents[i].name, "..") == 0) continue;
        size_t nl = wb_strlen(ents[i].name);
        if (nl > 5 && wb_stricmp(ents[i].name + nl - 5, ".info") == 0) continue;
        char fp[160];
        size_t dl = wb_strlen(dw->path);
        if (dl > 0 && (dw->path[dl - 1] == ':' || dw->path[dl - 1] == '/'))
            wb_snprintf(fp, sizeof(fp), "%s%s", dw->path, ents[i].name);
        else wb_snprintf(fp, sizeof(fp), "%s/%s", dw->path, ents[i].name);
        if (!dw->show_all) {
            char ip[168]; wb_snprintf(ip, sizeof(ip), "%s.info", fp);
            if (!wb_file_exists(ip)) continue;
        }
        drawer_item_t *it = &dw->items[dw->item_cnt++];
        wb_memset(it, 0, sizeof(*it));
        wb_strncpy(it->name, ents[i].name, 47);
        wb_strncpy(it->fullpath, fp, 159);
        it->is_dir = ents[i].is_dir != 0;
        it->size = (ULONG)ents[i].size;
        it->mode = ents[i].is_dir ? FS_MODE_IFDIR : FS_MODE_IFREG;
#ifdef PFS3_FREESTANDING
        { fs_stat_t st; if (vfs_stat(fp, &st) == 0) it->mtime = (ULONG)st.mtime; }
#endif
        it->dob = GetDiskObject(fp);
        if (!it->dob) {
            int wt = it->is_dir ? WBDRAWER : ((wb_strstr(dw->path, "Tools") || wb_strstr(dw->path, "Utilities") ||
                     wb_strstr(dw->path, "Prefs") || wb_strstr(dw->path, "System")) ? WBTOOL : WBPROJECT);
            it->dob = icon_make_deficon_for_path(fp, it->is_dir, wt);
        }
        it->wb_type = it->dob->do_Type;
        it->x = (WORD)gx; it->y = (WORD)gy;
        int iw = it->dob->do_ImgW ? it->dob->do_ImgW : 40;
        int ih = it->dob->do_ImgH ? it->dob->do_ImgH : 36;
        int cw_step = (iw + 32 > col_w) ? (iw + 32) : col_w;
        if (ih + 30 > row_h) row_h = ih + 30;
        gx += cw_step;
        if (gx + col_w > max_w) { gx = 16; gy += row_h; }
#ifdef PFS3_FREESTANDING
        if (dw->scanning && (dw->item_cnt & 3) == 0) {
            if (dw->win) dw->win->NeedsRedraw = TRUE;
            exec_yield();
            if (g_wb_mt_stop || !drawer_is_alive(dw, my_gen)) { wb_free(ents); return; }
        }
#endif
    }
    wb_free(ents);
    drawer_sort_items(dw);
    dw->scanning = FALSE;
    if (dw->win) {
        int cw = 0, ch = 0;
        if (dw->view_mode == 0) {
            for (int i = 0; i < dw->item_cnt; i++) {
                int iw = (dw->items[i].dob && dw->items[i].dob->do_ImgW) ? dw->items[i].dob->do_ImgW : 40;
                int ih = (dw->items[i].dob && dw->items[i].dob->do_ImgH) ? dw->items[i].dob->do_ImgH : 36;
                int rx = dw->items[i].x + iw + 40;
                int ry = dw->items[i].y + ih + 30;
                if (rx > cw) cw = rx;
                if (ry > ch) ch = ry;
            }
        } else {
            cw = 420;
            ch = dw->item_cnt * 16 + 24;
        }
        dw->content_w = cw;
        dw->content_h = ch;
        intuition_set_scroll(dw->win, cw, ch, dw->scroll_x, dw->scroll_y);
        dw->scroll_x = (int)dw->win->ScrollX;
        dw->scroll_y = (int)dw->win->ScrollY;
        dw->win->NeedsRedraw = TRUE;
    }
}

static void drawer_update_scroll(drawer_win_t *dw) {
    if (!dw || !dw->win) return;
    int cw = 0, ch = 0;
    if (dw->view_mode == 0) {
        for (int i = 0; i < dw->item_cnt; i++) {
            int iw = (dw->items[i].dob && dw->items[i].dob->do_ImgW) ? dw->items[i].dob->do_ImgW : 40;
            int ih = (dw->items[i].dob && dw->items[i].dob->do_ImgH) ? dw->items[i].dob->do_ImgH : 36;
            int rx = dw->items[i].x + iw + 40;
            int ry = dw->items[i].y + ih + 30;
            if (rx > cw) cw = rx;
            if (ry > ch) ch = ry;
        }
    } else {
        cw = 420;
        ch = dw->item_cnt * 16 + 24;
    }
    dw->content_w = cw;
    dw->content_h = ch;
    intuition_set_scroll(dw->win, cw, ch, dw->scroll_x, dw->scroll_y);
    dw->scroll_x = (int)dw->win->ScrollX;
    dw->scroll_y = (int)dw->win->ScrollY;
}

static void drawer_redraw(struct Window *w, struct RastPort *rp) {
    drawer_win_t *dw = find_drawer_by_win(w);
    if (!dw) return;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    intuition_draw_window_bg(w, rp);
    if (dw->view_mode == 0) {
        for (int i = 0; i < dw->item_cnt; i++) {
            drawer_item_t *it = &dw->items[i];
            draw_icon_with_label(rp, it->dob, it->name, it->x - dw->scroll_x, it->y - dw->scroll_y, it->selected);
        }
    } else {
        LONG y = 14 - dw->scroll_y;
        ULONG acc = gfx_pen_to_argb(rp, 3);
        ULONG sel_fg = (gfx_argb_luma(acc) < 140) ? 0xFFFFFFFFU : 0xFF000000U;
        ULONG row_fg = intuition_theme_text_argb(rp);
        SetFont(rp, g_icon_tf ? g_icon_tf : g_wb_scr->sc_TextFont);
        for (int i = 0; i < dw->item_cnt; i++) {
            drawer_item_t *it = &dw->items[i];
            if (it->selected) gfx_fill_rect_argb(rp, 2, y - 11, iw - 4, 15, acc);
            char row[128];
            if (dw->view_mode == 3) {
                wb_snprintf(row, sizeof(row), "%-26s %8u  %s", it->name, (unsigned)it->size, it->is_dir ? "Dir" : "File");
            } else if (dw->view_mode == 2) {
                struct ClockData cd;
                ULONG am = (it->mtime > 252460800U) ? (it->mtime - 252460800U) : 0U;
                Amiga2Date(am, &cd);
                wb_snprintf(row, sizeof(row), "%-24s %04u-%02u-%02u %02u:%02u", it->name, cd.year, cd.month, cd.mday, cd.hour, cd.min);
            } else {
                wb_snprintf(row, sizeof(row), "%-28s %s", it->name, it->is_dir ? "[Drawer]" : "[File]");
            }
            gfx_draw_text_argb(rp, 8 - dw->scroll_x, y, row, -1, it->selected ? sel_fg : row_fg, 0, FALSE);
            y += 16;
        }
    }
}

void wb_desktop_open_file(const char *path) {
    if (!path || !path[0]) return;
    const char *base = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == ':') base = p + 1;

    /* Monitor drivers: double-clicking loads them into DisplayInfo DB immediately */
    if (wb_strstr(path, "Monitors/") || wb_strstr(path, "Monitors:")) {
        if (gfx_load_monitor_file(path) == 0) {
            char msg[96];
            wb_snprintf(msg, sizeof(msg), "Loaded monitor driver '%s'.", base);
            wb_desktop_set_status(msg);
            update_bar_info_force(TRUE);
            wb_desktop_redraw_all();
            return;
        }
    }

    /* Direct Workbench built-in apps & prefs */
    if (wb_stricmp(base, "Shell") == 0 || wb_stricmp(base, "CLI") == 0) { wb_shell_open(); return; }
    if (wb_stricmp(base, "MultiView") == 0) { wb_app_multiview(NULL); return; }
    if (wb_stricmp(base, "Clock") == 0) { wb_app_clock(); return; }
    if (wb_stricmp(base, "More") == 0) { wb_app_more("SYS:Samples/readme.txt"); return; }
    if (wb_stricmp(base, "Say") == 0) { wb_app_say(NULL); return; }
    if (wb_stricmp(base, "AmigaGuide") == 0) { wb_app_amigaguide("SYS:Samples/welcome.guide"); return; }
    if (wb_stricmp(base, "Format") == 0) { wb_app_format(); return; }
    if (wb_stricmp(base, "HDToolBox") == 0) { wb_app_hdtoolbox(); return; }
    if (wb_stricmp(base, "FixFonts") == 0) { wb_app_fixfonts(); return; }
    if (wb_stricmp(base, "Intellifont") == 0) { wb_app_intellifont(); return; }
    if (wb_stricmp(base, "DiskCopy") == 0) { wb_app_diskcopy(); return; }
    if (wb_stricmp(base, "NoFastMem") == 0) { wb_app_nofastmem(); return; }
    if (wb_stricmp(base, "FastMemFirst") == 0) { wb_app_fastmemfirst(); return; }
    if (wb_stricmp(base, "DiskDoctor") == 0) { wb_app_diskdoctor(NULL); return; }
    if (wb_stricmp(base, "Find") == 0) { wb_app_find(); return; }
    if (wb_stricmp(base, "Help") == 0) { wb_app_help(NULL); return; }
    if (wb_stricmp(base, "UnArc") == 0) { wb_app_unarc(NULL); return; }
    if (wb_stricmp(base, "Installer") == 0) { wb_app_installer(NULL); return; }
    if (wb_stricmp(base, "RexxMast") == 0) { wb_app_rexxmast(); return; }
    if (wb_stricmp(base, "Calculator") == 0) { wb_app_calculator(); return; }
    if (wb_stricmp(base, "IconEdit") == 0) { wb_app_iconedit(NULL); return; }
    if (wb_stricmp(base, "MEmacs") == 0 || wb_stricmp(base, "MicroEmacs") == 0 || wb_stricmp(base, "Emacs") == 0) {
        wb_app_memacs("SYS:Samples/readme.txt"); return;
    }
    if (wb_stricmp(base, "TextEdit") == 0 || wb_stricmp(base, "EditPad") == 0) {
        wb_app_textedit("SYS:Samples/readme.txt"); return;
    }
    if (wb_stricmp(base, "Colors") == 0) { wb_app_colors(); return; }
    if (wb_stricmp(base, "ShowConfig") == 0) { wb_app_showconfig(); return; }
    if (wb_stricmp(base, "KeyShow") == 0) { wb_app_keyshow(); return; }
    if (wb_stricmp(base, "FontViewer") == 0) { wb_app_fontviewer(); return; }
    if (wb_stricmp(base, "PrintFiles") == 0) { wb_app_printfiles(NULL); return; }
    if (wb_stricmp(base, "CMD") == 0) { wb_app_cmd(); return; }
    if (wb_stricmp(base, "GraphicDump") == 0) { wb_app_graphicdump(); return; }
    if (wb_stricmp(base, "InitPrinter") == 0) { wb_app_initprinter(); return; }
    if (wb_stricmp(base, "PrepCard") == 0) { wb_app_prepcard(); return; }
    if (wb_stricmp(base, "Lacer") == 0) { wb_app_lacer(); return; }
    if (wb_stricmp(base, "HDBackup") == 0) { wb_app_hdbackup(); return; }
    if (wb_stricmp(base, "DiskImage") == 0) { wb_app_diskimage(); return; }
    if (wb_stricmp(base, "Exchange") == 0) { wb_app_exchange(); return; }
    if (wb_stricmp(base, "AutoPoint") == 0) { wb_app_autopoint_prefs(); return; }
    if (wb_stricmp(base, "ClickToFront") == 0) { wb_app_clicktofront_prefs(); return; }
    if (wb_stricmp(base, "Blanker") == 0) { wb_app_blanker_prefs(); return; }
    if (wb_stricmp(base, "FKey") == 0) { wb_app_fkey_prefs(); return; }
    if (wb_stricmp(base, "CrossDOS") == 0) { wb_app_crossdos_prefs(); return; }
    if (wb_stricmp(base, "DefIcons") == 0) { wb_app_deficons_prefs(); return; }
    if (wb_stricmp(base, "IHelp") == 0) { wb_app_ihelp(); return; }
    if (wb_stricmp(base, "EdgeSnap") == 0) { wb_app_edgesnap_prefs(); return; }
    if (wb_stricmp(base, "WinSwitcher") == 0) { wb_app_winswitcher(); return; }
    if (wb_stricmp(base, "ClipHistory") == 0) { wb_app_cliphistory(); return; }
    if (wb_stricmp(base, "ToolsMenu") == 0) { wb_app_toolsmenu(); return; }
    if (wb_stricmp(base, "TitleClock") == 0) { wb_app_titleclock_prefs(); return; }
    if (wb_stricmp(base, "MouseAccel") == 0) { wb_app_mouseaccel_prefs(); return; }
    if (wb_stricmp(base, "MailtoHandler") == 0) { wb_app_mailtohandler(); return; }
    if (wb_stricmp(base, "Font") == 0) { wb_app_prefs_font(); return; }
    if (wb_stricmp(base, "Palette") == 0) { wb_app_prefs_palette(); return; }
    if (wb_stricmp(base, "ScreenMode") == 0) { wb_app_prefs_screenmode(); return; }
    if (wb_stricmp(base, "WBPattern") == 0) { wb_app_prefs_wbpattern(); return; }
    if (wb_stricmp(base, "Pointer") == 0) { wb_app_prefs_pointer(); return; }
    if (wb_stricmp(base, "Time") == 0) { wb_app_prefs_time(); return; }
    if (wb_stricmp(base, "Input") == 0) { wb_app_prefs_input(); return; }
    if (wb_stricmp(base, "Locale") == 0) { wb_app_prefs_locale(); return; }
    if (wb_stricmp(base, "IControl") == 0) { wb_app_prefs_icontrol(); return; }
    if (wb_stricmp(base, "Printer") == 0 || wb_stricmp(base, "PrinterPrefs") == 0) {
        wb_app_prefs_printer(); return;
    }
    if (wb_stricmp(base, "PrinterGfx") == 0) { wb_app_prefs_printer_gfx(); return; }
    if (wb_stricmp(base, "PrinterPS") == 0) { wb_app_prefs_printer_ps(); return; }
    if (wb_stricmp(base, "ASL") == 0) { wb_app_prefs_asl(); return; }
    if (wb_stricmp(base, "Workbench") == 0) { wb_app_prefs_workbench(); return; }
    if (wb_stricmp(base, "ReAction") == 0) { wb_app_prefs_reaction(); return; }
    if (wb_stricmp(base, "Themes") == 0 || wb_stricmp(base, "Theme") == 0) { wb_app_prefs_themes(); return; }
    if (wb_stricmp(base, "IconSets") == 0 || wb_stricmp(base, "IconSet") == 0) { wb_app_prefs_iconsets(); return; }
    if (wb_stricmp(base, "Menu") == 0 || wb_stricmp(base, "MenuPrefs") == 0 || wb_stricmp(base, "MagicMenu") == 0) { wb_app_prefs_menu(); return; }
    if (wb_stricmp(base, "WBMenuPrefs") == 0 || wb_stricmp(base, "MenuEditor") == 0 || wb_stricmp(base, "WBMenuEdit") == 0) { wb_app_wbmenuprefs(NULL); return; }
    if (wb_stricmp(base, "USB") == 0 || wb_stricmp(base, "USBPrefs") == 0) { wb_app_prefs_usb(); return; }
    if (wb_stricmp(base, "Network") == 0 || wb_stricmp(base, "NetPrefs") == 0 || wb_stricmp(base, "WiFi") == 0 || wb_stricmp(base, "WiFiPrefs") == 0) { wb_app_prefs_network(); return; }
    if (wb_stricmp(base, "TaskManager") == 0 || wb_stricmp(base, "TaskMan") == 0) { wb_app_taskmanager(); return; }
    if (wb_stricmp(base, "Bluetooth") == 0 || wb_stricmp(base, "BTPrefs") == 0) { wb_app_prefs_bluetooth(); return; }
    if (wb_stricmp(base, "Joypad") == 0 || wb_stricmp(base, "Controller") == 0 || wb_stricmp(base, "JoypadPrefs") == 0) { wb_app_prefs_joypad(); return; }
    if (wb_stricmp(base, "Shares") == 0 || wb_stricmp(base, "SharePrefs") == 0 || wb_stricmp(base, "NetAnnounce") == 0) { wb_app_prefs_shares(); return; }
    if (wb_stricmp(base, "DeviceSetup") == 0 || wb_stricmp(base, "SetupDevices") == 0) { wb_app_prefs_devicesetup(); return; }
    if (wb_stricmp(base, "x86Apps") == 0 || wb_stricmp(base, "x64Apps") == 0) { wb_app_prefs_x86apps(); return; }
    if (wb_stricmp(base, "Mesa3D") == 0 || wb_stricmp(base, "Mesa") == 0 || wb_stricmp(base, "Warp3D") == 0 || wb_stricmp(base, "Vulkan") == 0 ||
        wb_stricmp(base, "X11Wayland") == 0 || wb_stricmp(base, "DisplayGfx") == 0 || wb_stricmp(base, "X11") == 0 || wb_stricmp(base, "Wayland") == 0) { wb_app_prefs_mesa3d(); return; }
    if (wb_stricmp(base, "Internet") == 0 || wb_stricmp(base, "InternetPrefs") == 0 || wb_stricmp(base, "Browser") == 0) { wb_app_prefs_internet(); return; }
    if (wb_stricmp(base, "Mesa3DDemo") == 0) { wb_app_mesa3ddemo(NULL); return; }
    if (wb_stricmp(base, "KModCtl") == 0) { wb_app_kmodctl(); return; }
    if (wb_stricmp(base, "HDInstall") == 0) { wb_app_hdinstall(); return; }
    if (wb_stricmp(base, "AminetSearch") == 0) { wb_app_aminetsearch(NULL); return; }
    if (wb_stricmp(base, "AiXDev") == 0) { wb_app_aixdev(NULL); return; }
    if (wb_stricmp(base, "AiXAsm") == 0) { wb_app_aixasm(NULL); return; }
    if (wb_stricmp(base, "PyIDE") == 0 || wb_stricmp(base, "AiPyIDE") == 0 || wb_stricmp(base, "PythonIDE") == 0) { wb_app_aipyide(NULL); return; }
    if (wb_stricmp(base, "RustIDE") == 0 || wb_stricmp(base, "AiRustIDE") == 0) { wb_app_airustide(NULL); return; }
    if (wb_stricmp(base, "AiXHelp") == 0) { wb_app_aixhelp(NULL); return; }
    if (wb_stricmp(base, "BoingBall") == 0) { wb_app_boingball(NULL); return; }
    if (wb_stricmp(base, "BobsDemo") == 0) { wb_app_bobsdemo(NULL); return; }
    if (wb_stricmp(base, "PascalSprites") == 0) { wb_app_pascalsprites(NULL); return; }
    if (wb_stricmp(base, "PrintPreview") == 0) { wb_app_print_preview(NULL, NULL, NULL, 0, 0); return; }
    if (wb_stricmp(base, "Overscan") == 0) { wb_app_prefs_overscan(); return; }
    if (wb_stricmp(base, "Sound") == 0) { wb_app_prefs_sound(); return; }
    if (wb_stricmp(base, "AHI") == 0) { wb_app_prefs_ahi(); return; }
    if (wb_stricmp(base, "MIDI") == 0 || wb_stricmp(base, "MidiPrefs") == 0) { wb_app_prefs_midi(); return; }
    if (wb_stricmp(base, "Scanner") == 0) {
        if (wb_strstr(path, "Prefs/") || wb_strstr(path, "prefs/") ||
            wb_strstr(path, "Prefs:") || wb_strstr(path, "prefs:")) {
            wb_app_prefs_scanner();
        } else {
            wb_app_scanner();
        }
        return;
    }
    if (wb_stricmp(base, "Downloads") == 0) {
        if (wb_strstr(path, "Prefs/") || wb_strstr(path, "prefs/") ||
            wb_strstr(path, "Prefs:") || wb_strstr(path, "prefs:")) {
            wb_app_prefs_downloads();
        } else {
            wb_desktop_open_drawer(wb_downloads_get_dir());
        }
        return;
    }
    if (wb_stricmp(base, "DownloadsPrefs") == 0) { wb_app_prefs_downloads(); return; }
    if (wb_stricmp(base, "GDrive") == 0 || wb_stricmp(base, "GDrivePrefs") == 0) { wb_app_prefs_gdrive(); return; }
    if (wb_stricmp(base, "AmigaWeb") == 0) { wb_app_amigaweb(NULL); return; }
    if (wb_stricmp(base, "AmigaWebIRC") == 0) { wb_app_amigawebirc(NULL); return; }
    if (wb_stricmp(base, "AmiTelnet") == 0) { wb_app_amitelnet(NULL); return; }
    if (wb_stricmp(base, "AmigaFTP60") == 0) { wb_app_amigaftp60(NULL); return; }
    if (wb_stricmp(base, "AmiJS") == 0) { wb_app_amijs(NULL); return; }
    if (wb_stricmp(base, "AmiWork") == 0) { wb_app_amiwork(NULL); return; }
    if (wb_stricmp(base, "AmigaMarkdown") == 0) { wb_app_amigamarkdown(NULL); return; }
    if (wb_stricmp(base, "AmigaJSON") == 0) { wb_app_amigajson(NULL); return; }
    if (wb_stricmp(base, "AmigaPDF") == 0) { wb_app_amigapdf(NULL); return; }
    if (wb_stricmp(base, "AmiDock") == 0) { wb_app_amidock(NULL); return; }
    if (wb_stricmp(base, "SysSpeed") == 0) { wb_app_sysspeed(NULL); return; }
    if (wb_stricmp(base, "BP7IDE") == 0 || wb_stricmp(base, "BP") == 0) { wb_app_bp7ide(NULL); return; }
    if (wb_stricmp(base, "ScannerPrefs") == 0) { wb_app_prefs_scanner(); return; }
    if (wb_stricmp(base, "MUI") == 0 || wb_stricmp(base, "MUIPrefs") == 0) { wb_app_prefs_mui(); return; }
    if (wb_stricmp(base, "PSI") == 0) { wb_app_mui_psi(); return; }
    if (wb_stricmp(base, "Memory") == 0 || wb_stricmp(base, "MemPrefs") == 0) { wb_app_prefs_memory(); return; }
    if (wb_stricmp(base, "Picasso96Mode") == 0 || wb_stricmp(base, "Picasso96") == 0) { wb_app_prefs_picasso96mode(); return; }
    if (wb_stricmp(base, "Serial") == 0) { wb_app_prefs_serial(); return; }

    /* Inspect file header for #!AMIGACMD, WBAPP=, MONITOR_NAME=, ELF, or Amiga Hunk */
    UBYTE *hdr = NULL; ULONG hlen = 0;
    if (wb_file_read_all(path, &hdr, &hlen) == 0 && hdr && hlen >= 4) {
        if (hlen >= 4 && hdr[0] == 0x7F && hdr[1] == 'E' && hdr[2] == 'L' && hdr[3] == 'F') {
            wb_free(hdr); wb_desktop_spawn_app(path, NULL); return;
        }
        if (hlen >= 4 && hdr[0] == 0 && hdr[1] == 0 && hdr[2] == 0x03 && hdr[3] == 0xF3) {
            wb_free(hdr);
            extern int hunk_amiga_exec_wb(const char *path, const char *arg_path_opt);
            (void)hunk_amiga_exec_wb(path, NULL);
            return;
        }
        if (wb_strncmp((const char *)hdr, "#!AMIGACMD ", 11) == 0) {
            char cmd[128]; size_t k = 0;
            const char *s = (const char *)hdr + 11;
            while (s[k] && s[k] != '\n' && s[k] != '\r' && k + 1 < sizeof(cmd)) { cmd[k] = s[k]; k++; }
            cmd[k] = 0;
            wb_free(hdr);
            wb_desktop_run_command(cmd);
            return;
        }
        if (wb_strstr((const char *)hdr, "WBAPP=")) {
            const char *s = wb_strstr((const char *)hdr, "WBAPP=") + 6;
            char app[64]; size_t k = 0;
            while (s[k] && s[k] != '\n' && s[k] != '\r' && k + 1 < sizeof(app)) { app[k] = s[k]; k++; }
            app[k] = 0;
            wb_free(hdr);
            if (app[0]) { wb_launch_named_app(app, NULL); return; }
        }
        if (wb_strstr((const char *)hdr, "MONITOR_NAME=")) {
            wb_free(hdr);
            if (gfx_load_monitor_file(path) == 0) {
                char msg[96]; wb_snprintf(msg, sizeof(msg), "Loaded monitor driver '%s'.", base);
                wb_desktop_set_status(msg); update_bar_info_force(TRUE); wb_desktop_redraw_all();
                return;
            }
        }
        if (hdr) wb_free(hdr);
    } else if (hdr) {
        wb_free(hdr);
    }

    /* Check .info DefaultTool */
    struct DiskObject *dob = GetDiskObject(path);
    if (dob && dob->do_DefaultTool && dob->do_DefaultTool[0]) {
        const char *dt = dob->do_DefaultTool;
        const char *dtb = dt;
        for (const char *p = dt; *p; p++) if (*p == '/' || *p == ':') dtb = p + 1;
        if (wb_stricmp(dtb, "Mount") == 0) {
            char cmd[192]; wb_snprintf(cmd, sizeof(cmd), "Mount %s", path);
            FreeDiskObject(dob); wb_desktop_run_command(cmd); return;
        }
        if (wb_stricmp(dtb, "IconX") == 0) {
            char cmd[192]; wb_snprintf(cmd, sizeof(cmd), "IconX %s", path);
            FreeDiskObject(dob); wb_desktop_run_command(cmd); return;
        }
        if (wb_stricmp(dtb, "RX") == 0) {
            char cmd[192]; wb_snprintf(cmd, sizeof(cmd), "RX %s", path);
            FreeDiskObject(dob); wb_desktop_run_command(cmd); return;
        }
        if (wb_stricmp(dtb, "MultiView") != 0) {
            char cands[5][160];
            wb_snprintf(cands[0], sizeof(cands[0]), "%s", dt);
            wb_snprintf(cands[1], sizeof(cands[1]), "C:%s", dtb);
            wb_snprintf(cands[2], sizeof(cands[2]), "SYS:Utilities/%s", dtb);
            wb_snprintf(cands[3], sizeof(cands[3]), "SYS:Tools/%s", dtb);
            wb_snprintf(cands[4], sizeof(cands[4]), "SYS:Development/%s", dtb);
            for (int ci = 0; ci < 5; ci++) {
                UBYTE magic[4]; uint32_t got = 0;
                if (vfs_read_at(cands[ci], 0, magic, 4, &got) == 0 && got == 4 &&
                    magic[0] == 0 && magic[1] == 0 && magic[2] == 0x03 && magic[3] == 0xF3) {
                    extern int hunk_amiga_exec_wb(const char *path, const char *arg_path_opt);
                    FreeDiskObject(dob);
                    (void)hunk_amiga_exec_wb(cands[ci], path);
                    return;
                }
            }
            char dname[64]; wb_strncpy(dname, dtb, 63); dname[63] = 0;
            FreeDiskObject(dob);
            wb_launch_named_app(dname, path);
            return;
        }
    }
    if (dob) FreeDiskObject(dob);

    {
        size_t bl = wb_strlen(base);
        const char *ext = NULL;
        for (size_t i = bl; i > 0; i--) { if (base[i - 1] == '.') { ext = base + i - 1; break; } }
        if (ext && wb_stricmp(ext, ".guide") == 0) wb_app_amigaguide(path);
        else if (ext && (wb_stricmp(ext, ".lha") == 0 || wb_stricmp(ext, ".lzh") == 0 ||
                         wb_stricmp(ext, ".lhz") == 0 || wb_stricmp(ext, ".rar") == 0 ||
                         wb_stricmp(ext, ".tar") == 0 || wb_stricmp(ext, ".zip") == 0 ||
                         wb_stricmp(ext, ".7z") == 0  || wb_stricmp(ext, ".7zip") == 0 ||
                         wb_stricmp(ext, ".gz") == 0  || wb_stricmp(ext, ".tgz") == 0 ||
                         wb_stricmp(ext, ".bz2") == 0 || wb_stricmp(ext, ".tbz2") == 0 ||
                         wb_stricmp(ext, ".xz") == 0  || wb_stricmp(ext, ".txz") == 0 ||
                         wb_stricmp(ext, ".adf") == 0 || wb_stricmp(ext, ".adz") == 0 ||
                         wb_stricmp(ext, ".hdf") == 0 || wb_stricmp(ext, ".iso") == 0 ||
                         wb_stricmp(ext, ".bin") == 0 || wb_stricmp(ext, ".cue") == 0 ||
                         wb_stricmp(ext, ".img") == 0 || wb_stricmp(ext, ".ima") == 0)) wb_app_unarc(path);
        else if (ext && (wb_stricmp(ext, ".rexx") == 0 || wb_stricmp(ext, ".rx") == 0)) {
            char cmd[192];
            wb_snprintf(cmd, sizeof(cmd), "RX %s", path);
            wb_desktop_run_command(cmd);
        }
        else if (ext && wb_stricmp(ext, ".pdf") == 0) wb_app_amigapdf(path);
        else wb_app_multiview(path);
    }
}

void wb_launch_named_app(const char *app_name, const char *arg) {
    if (!app_name) return;
    if (arg && arg[0]) {
        if (wb_stricmp(app_name, "MultiView") == 0) { wb_app_multiview(arg); return; }
        if (wb_stricmp(app_name, "More") == 0) { wb_app_more(arg); return; }
        if (wb_stricmp(app_name, "AmigaGuide") == 0) { wb_app_amigaguide(arg); return; }
        if (wb_stricmp(app_name, "TextEdit") == 0 || wb_stricmp(app_name, "EditPad") == 0) {
            wb_app_textedit(arg); return;
        }
        if (wb_stricmp(app_name, "IconEdit") == 0) { wb_app_iconedit(arg); return; }
        if (wb_stricmp(app_name, "Say") == 0) { wb_app_say(arg); return; }
        if (wb_stricmp(app_name, "Help") == 0) { wb_app_help(arg); return; }
        if (wb_stricmp(app_name, "UnArc") == 0) { wb_app_unarc(arg); return; }
        if (wb_stricmp(app_name, "Installer") == 0) { wb_app_installer(arg); return; }
        if (wb_stricmp(app_name, "PrintPreview") == 0) { wb_app_print_preview(arg, NULL, NULL, 0, 0); return; }
        if (wb_stricmp(app_name, "PrintFiles") == 0) { wb_app_printfiles(arg); return; }
    }
    if (wb_stricmp(app_name, "MEmacs") == 0 || wb_stricmp(app_name, "MicroEmacs") == 0 || wb_stricmp(app_name, "Emacs") == 0) { wb_app_memacs(arg); return; }
    if (wb_stricmp(app_name, "WBMenuPrefs") == 0 || wb_stricmp(app_name, "MenuEditor") == 0 || wb_stricmp(app_name, "WBMenuEdit") == 0) { wb_app_wbmenuprefs(arg); return; }
    if (wb_stricmp(app_name, "GitHub") == 0 || wb_stricmp(app_name, "AiXGitHub") == 0 || wb_stricmp(app_name, "AmiGitHub") == 0) { wb_app_github(arg); return; }
    if (wb_stricmp(app_name, "AiXOpus") == 0 || wb_stricmp(app_name, "DOpus") == 0 || wb_stricmp(app_name, "Opus") == 0 || wb_stricmp(app_name, "FileManager") == 0) { wb_app_aixopus(arg); return; }
    if (wb_stricmp(app_name, "Aerion") == 0 || wb_stricmp(app_name, "Email") == 0 || wb_stricmp(app_name, "Mail") == 0) { wb_app_aerion(arg); return; }
    if (wb_stricmp(app_name, "ClipManager") == 0 || wb_stricmp(app_name, "ClipboardManager") == 0 || wb_stricmp(app_name, "ClipMan") == 0) { wb_app_clipmanager(arg); return; }
    if (wb_stricmp(app_name, "Clipboard") == 0 || wb_stricmp(app_name, "ClipboardPrefs") == 0 || wb_stricmp(app_name, "ClipPrefs") == 0) { wb_app_clipprefs(arg); return; }
    if (wb_stricmp(app_name, "AiWriter") == 0 || wb_stricmp(app_name, "AiWiter") == 0) { wb_app_aiwriter(arg); return; }
    if (wb_stricmp(app_name, "AmigaBasic") == 0) { wb_app_amigabasic(arg); return; }
    if (wb_stricmp(app_name, "AiSheet") == 0) { wb_app_aisheet(arg); return; }
    if (wb_stricmp(app_name, "AiPage") == 0) { wb_app_aipage(arg); return; }
    if (wb_stricmp(app_name, "ABasiC") == 0 || wb_stricmp(app_name, "Ai-Basic") == 0 || wb_stricmp(app_name, "AiBasic") == 0) { wb_app_abasic(arg); return; }
    if (wb_stricmp(app_name, "AmiGimp") == 0) { wb_app_amigimp(arg); return; }
    if (wb_stricmp(app_name, "Scanner") == 0) { wb_app_scanner(); return; }
    if (wb_stricmp(app_name, "ScannerPrefs") == 0) { wb_app_prefs_scanner(); return; }
    if (wb_stricmp(app_name, "DownloadsPrefs") == 0) { wb_app_prefs_downloads(); return; }
    if (wb_stricmp(app_name, "GDrive") == 0 || wb_stricmp(app_name, "GDrivePrefs") == 0) { wb_app_prefs_gdrive(); return; }
    if (wb_stricmp(app_name, "MUI") == 0 || wb_stricmp(app_name, "MUIPrefs") == 0) { wb_app_prefs_mui(); return; }
    if (wb_stricmp(app_name, "PSI") == 0) { wb_app_mui_psi(); return; }
    if (wb_stricmp(app_name, "Memory") == 0 || wb_stricmp(app_name, "MemPrefs") == 0) { wb_app_prefs_memory(); return; }
    if (wb_stricmp(app_name, "AmigaWeb") == 0) { wb_app_amigaweb(arg); return; }
    if (wb_stricmp(app_name, "AmigaWebIRC") == 0) { wb_app_amigawebirc(arg); return; }
    if (wb_stricmp(app_name, "AmiTelnet") == 0) { wb_app_amitelnet(arg); return; }
    if (wb_stricmp(app_name, "AmigaFTP60") == 0) { wb_app_amigaftp60(arg); return; }
    if (wb_stricmp(app_name, "AmiJS") == 0) { wb_app_amijs(arg); return; }
    if (wb_stricmp(app_name, "AmiWork") == 0) { wb_app_amiwork(arg); return; }
    if (wb_stricmp(app_name, "AmigaMarkdown") == 0) { wb_app_amigamarkdown(arg); return; }
    if (wb_stricmp(app_name, "AmigaJSON") == 0) { wb_app_amigajson(arg); return; }
    if (wb_stricmp(app_name, "AmigaPDF") == 0) { wb_app_amigapdf(arg); return; }
    if (wb_stricmp(app_name, "AiXHelp") == 0) { wb_app_aixhelp(arg); return; }
    if (wb_stricmp(app_name, "AmiDock") == 0) { wb_app_amidock(arg); return; }
    if (wb_stricmp(app_name, "SysSpeed") == 0) { wb_app_sysspeed(arg); return; }
    if (wb_stricmp(app_name, "BoingBall") == 0) { wb_app_boingball(arg); return; }
    if (wb_stricmp(app_name, "BobsDemo") == 0) { wb_app_bobsdemo(arg); return; }
    if (wb_stricmp(app_name, "PascalSprites") == 0) { wb_app_pascalsprites(arg); return; }
    if (wb_stricmp(app_name, "BP7IDE") == 0 || wb_stricmp(app_name, "BP") == 0) { wb_app_bp7ide(arg); return; }
    if (wb_stricmp(app_name, "DiskDoctor") == 0) { wb_app_diskdoctor(arg); return; }
    if (wb_stricmp(app_name, "FastMemFirst") == 0) { wb_app_fastmemfirst(); return; }
    if (wb_stricmp(app_name, "HDBackup") == 0) { wb_app_hdbackup(); return; }
    if (wb_stricmp(app_name, "DiskImage") == 0) { wb_app_diskimage(); return; }
    if (wb_stricmp(app_name, "Exchange") == 0) { wb_app_exchange(); return; }
    if (wb_stricmp(app_name, "AutoPoint") == 0) { wb_app_autopoint_prefs(); return; }
    if (wb_stricmp(app_name, "ClickToFront") == 0) { wb_app_clicktofront_prefs(); return; }
    if (wb_stricmp(app_name, "Blanker") == 0) { wb_app_blanker_prefs(); return; }
    if (wb_stricmp(app_name, "FKey") == 0) { wb_app_fkey_prefs(); return; }
    if (wb_stricmp(app_name, "CrossDOS") == 0) { wb_app_crossdos_prefs(); return; }
    if (wb_stricmp(app_name, "DefIcons") == 0) { wb_app_deficons_prefs(); return; }
    if (wb_stricmp(app_name, "IHelp") == 0) { wb_app_ihelp(); return; }
    if (wb_stricmp(app_name, "EdgeSnap") == 0) { wb_app_edgesnap_prefs(); return; }
    if (wb_stricmp(app_name, "WinSwitcher") == 0) { wb_app_winswitcher(); return; }
    if (wb_stricmp(app_name, "ClipHistory") == 0) { wb_app_cliphistory(); return; }
    if (wb_stricmp(app_name, "ToolsMenu") == 0) { wb_app_toolsmenu(); return; }
    if (wb_stricmp(app_name, "TitleClock") == 0) { wb_app_titleclock_prefs(); return; }
    if (wb_stricmp(app_name, "MouseAccel") == 0) { wb_app_mouseaccel_prefs(); return; }
    if (wb_stricmp(app_name, "MailtoHandler") == 0) { wb_app_mailtohandler(); return; }
    wb_desktop_open_file(app_name);
}

/* ==================== Icon Information Editor ==================== */
typedef struct info_state {
    char path[160];
    struct DiskObject *dob;
    BOOL sel_preview;
    struct Gadget *g_stack, *g_tool;
    BOOL done;
} info_state_t;

static void info_draw(struct Window *w, struct RastPort *rp) {
    info_state_t *is = (info_state_t *)w->UserData;
    if (!is || !is->dob) return;
    gfx_fill_rect_argb(rp, 14, 10, 56, 52, 0xFF999999U);
    gfx_draw_bevel(rp, 14, 10, 56, 52, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    ULONG *px = is->sel_preview ? is->dob->do_ARGBSelected : is->dob->do_ARGBNormal;
    int iw = is->dob->do_ImgW ? is->dob->do_ImgW : 40;
    int ih = is->dob->do_ImgH ? is->dob->do_ImgH : 36;
    if (px) {
        if (iw > 48 || ih > 44) {
            int dw = 48, dh = (ih * 48) / iw;
            if (dh > 44) { dh = 44; dw = (iw * 44) / ih; }
            if (dw < 1) dw = 1;
            if (dh < 1) dh = 1;
            gfx_blit_argb_scaled(rp, 18 + (48 - dw) / 2, 14 + (44 - dh) / 2, dw, dh, px, iw, ih);
        } else {
            gfx_blit_argb_alpha(rp, 18 + (48 - iw) / 2, 14 + (44 - ih) / 2, iw, ih, px, iw);
        }
    }
    char b[112];
    const char *tn = (is->dob->do_Type == WBDISK) ? "Disk" : (is->dob->do_Type == WBDRAWER) ? "Drawer" :
                     (is->dob->do_Type == WBTOOL) ? "Tool" : (is->dob->do_Type == WBGARBAGE) ? "Trashcan" : "Project";
    int bpp = is->dob->do_ColorDepth ? (int)is->dob->do_ColorDepth : (is->dob->do_HasGlow ? 32 : 3);
    wb_snprintf(b, sizeof(b), "Type: %s (%s, %db, %dx%d)", tn, icon_format_name(is->dob->do_IconFormat), bpp, iw, ih);
    gfx_draw_text_argb(rp, 80, 24, b, -1, 0xFF000000U, 0, FALSE);
    wb_snprintf(b, sizeof(b), "Path: %s", is->path);
    gfx_draw_text_argb(rp, 80, 42, b, -1, 0xFF000000U, 0, FALSE);
    gfx_draw_text_argb(rp, 14, 148, "Tool Types:", -1, 0xFF000000U, 0, FALSE);
    gfx_fill_rect_argb(rp, 14, 154, 348, 56, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 14, 154, 348, 56, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    LONG ty = 168;
    for (int i = 0; i < is->dob->do_ToolTypeCount && i < 3; i++) {
        gfx_draw_text_argb(rp, 20, ty, is->dob->do_ToolTypes[i], -1, 0xFF000000U, 0, FALSE);
        ty += 15;
    }
}
static void info_ev(struct Window *w, struct IntuiMessage *m) {
    info_state_t *is = (info_state_t *)w->UserData;
    if (!is) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { is->done = TRUE; return; }
    if (m->Class == IDCMP_MOUSEBUTTONS && m->Code == SELECTDOWN) {
        if (m->MouseX >= 14 && m->MouseX < 74 && m->MouseY >= 24 && m->MouseY < 86) {
            is->sel_preview = !is->sel_preview;
            intuition_redraw_window(w);
        }
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) {
            struct StringInfo *ss = (struct StringInfo *)is->g_stack->SpecialInfo;
            struct StringInfo *ts = (struct StringInfo *)is->g_tool->SpecialInfo;
            if (ss && ss->Buffer) is->dob->do_StackSize = wb_atoi(ss->Buffer);
            if (ts && ts->Buffer && ts->Buffer[0]) {
                if (is->dob->do_DefaultTool) wb_free(is->dob->do_DefaultTool);
                is->dob->do_DefaultTool = (STRPTR)wb_malloc(wb_strlen(ts->Buffer) + 1);
                wb_strcpy(is->dob->do_DefaultTool, ts->Buffer);
            }
            PutDiskObject(is->path, is->dob);
            wb_desktop_set_status("Saved icon information (.info).");
            is->done = TRUE;
        } else if (g->GadgetID == 2) is->done = TRUE;
        else if (g->GadgetID == 3) {
            wb_app_iconedit(is->path);
            is->done = TRUE;
        }
    }
}
static void open_icon_info_dialog(const char *path) {
    struct DiskObject *dob = GetDiskObjectNew(path);
    if (!dob) return;
    info_state_t is; wb_memset(&is, 0, sizeof(is));
    wb_strncpy(is.path, path, 159); is.dob = dob;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngst = { 112, 92, 120, 22, (STRPTR)"Stack", NULL, 10, 0, NULL, NULL };
    struct TagItem stt[] = { { GTIN_Number, (ULONG)dob->do_StackSize }, { GTIN_MaxChars, 12 }, { TAG_DONE, 0 } };
    g = is.g_stack = CreateGadgetA(INTEGER_KIND, g, &ngst, stt);
    struct NewGadget ngdt = { 112, 122, 250, 22, (STRPTR)"Default Tool", NULL, 11, 0, NULL, NULL };
    struct TagItem dtt[] = { { GTST_String, (ULONG)(uintptr_t)(dob->do_DefaultTool ? dob->do_DefaultTool : "") }, { GTST_MaxChars, 96 }, { TAG_DONE, 0 } };
    g = is.g_tool = CreateGadgetA(STRING_KIND, g, &ngdt, dtt);
    struct NewGadget ngsv = { 16, 240, 90, 22, (STRPTR)"Save", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngsv, NULL);
    struct NewGadget nged = { 134, 240, 112, 22, (STRPTR)"Edit Icon...", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nged, NULL);
    struct NewGadget ngcn = { 274, 240, 90, 22, (STRPTR)"Cancel", NULL, 2, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngcn, NULL);
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 180 }, { WA_Width, 398 }, { WA_Height, 286 },
        { WA_Title, (ULONG)(uintptr_t)"Information" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (ULONG)(uintptr_t)glist }, { WA_UserData, (ULONG)(uintptr_t)&is }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    w->OnRedraw = info_draw; w->OnEvent = info_ev;
    intuition_redraw_all();
    while (!is.done) intuition_poll_input();
    CloseWindow(w);
    FreeGadgets(glist);
    FreeDiskObject(dob);
}

/* ==================== Drawer Events & Menu Handling ==================== */
static void drawer_on_close(struct Window *w) {
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i] && g_drawers[i]->win == w) {
            drawer_win_t *dw = g_drawers[i];
            dw->gen++;
            dw->scanning = FALSE;
            g_drawers[i] = NULL;
            for (int k = 0; k < dw->item_cnt; k++) if (dw->items[k].dob) FreeDiskObject(dw->items[k].dob);
            wb_free(dw);
            break;
        }
    }
    CloseWindow(w);
}

static void drawer_event(struct Window *w, struct IntuiMessage *m) {
    drawer_win_t *dw = find_drawer_by_win(w);
    if (!dw) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { drawer_on_close(w); return; }
    if (m->Class == IDCMP_NEWSIZE) { drawer_scan(dw); drawer_update_scroll(dw); intuition_redraw_window(w); return; }
    if (m->Class == IDCMP_MENUPICK) { extern void wb_handle_menu_pick(UWORD code); wb_handle_menu_pick(m->Code); return; }
    if (m->Class == IDCMP_MOUSEMOVE) {
        LONG iw = w->Width - w->BorderLeft - w->BorderRight;
        LONG ih = w->Height - w->BorderTop - w->BorderBottom;
        LONG max_x = (dw->content_w > iw) ? (dw->content_w - iw) : 0;
        LONG max_y = (dw->content_h > ih) ? (dw->content_h - ih) : 0;
        dw->scroll_x = (max_x > 0) ? (int)(((ULONG)w->HScrollInfo.HorizPot * (ULONG)max_x) / MAXPOT) : 0;
        dw->scroll_y = (max_y > 0) ? (int)(((ULONG)w->VScrollInfo.VertPot * (ULONG)max_y) / MAXPOT) : 0;
        intuition_redraw_window(w);
        return;
    }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        BOOL dbl = (m->Code & 0x8000U) != 0;
        LONG lx = m->MouseX - w->BorderLeft + dw->scroll_x;
        LONG ly = m->MouseY - w->BorderTop + dw->scroll_y;
        int hit = -1;
        for (int i = 0; i < dw->item_cnt; i++) {
            drawer_item_t *it = &dw->items[i];
            if (dw->view_mode == 0) {
                int iw = (it->dob && it->dob->do_ImgW) ? it->dob->do_ImgW : 40;
                int ih = (it->dob && it->dob->do_ImgH) ? it->dob->do_ImgH : 36;
                if (lx >= it->x - 8 && lx < it->x + iw + 12 && ly >= it->y - 4 && ly < it->y + ih + 20) { hit = i; break; }
            } else {
                LONG iy = 4 + i * 16;
                if (ly >= iy && ly < iy + 16) { hit = i; break; }
            }
        }
        for (int i = 0; i < dw->item_cnt; i++) dw->items[i].selected = (i == hit);
        intuition_redraw_window(w);
        gfx_present();
        if (hit >= 0 && dbl) {
            if (dw->items[hit].is_dir) wb_desktop_open_drawer(dw->items[hit].fullpath);
            else wb_desktop_open_file(dw->items[hit].fullpath);
        }
    }
}

BOOL wb_desktop_is_drawer_open(const char *path) {
    if (!path || !path[0]) return FALSE;
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i] && wb_stricmp(g_drawers[i]->path, path) == 0) return TRUE;
    }
    return FALSE;
}

BOOL wb_desktop_close_drawer(const char *path) {
    if (!path || !path[0]) return FALSE;
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i] && wb_stricmp(g_drawers[i]->path, path) == 0) {
            drawer_on_close(g_drawers[i]->win);
            return TRUE;
        }
    }
    return FALSE;
}

int wb_desktop_get_open_drawers(char out[][160], int max_cnt) {
    int n = 0;
    for (int i = 0; i < MAX_DRAWERS && n < max_cnt; i++) {
        if (g_drawers[i] && g_drawers[i]->path[0]) {
            wb_strncpy(out[n], g_drawers[i]->path, 159);
            out[n][159] = '\0';
            n++;
        }
    }
    return n;
}

void wb_desktop_open_drawer(const char *path) {
    if (!path || !path[0]) return;
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i] && wb_stricmp(g_drawers[i]->path, path) == 0) {
            if (g_drawers[i]->win->IsIconified) UniconifyWindow(g_drawers[i]->win);
            ActivateWindow(g_drawers[i]->win);
            intuition_redraw_all();
            return;
        }
    }
    int slot = -1;
    for (int i = 0; i < MAX_DRAWERS; i++) if (!g_drawers[i]) { slot = i; break; }
    if (slot < 0) return;

    drawer_win_t *dw = (drawer_win_t *)wb_zalloc(sizeof(drawer_win_t));
    wb_strncpy(dw->path, path, 127);
    dw->show_all = FALSE;
    if (wb_stricmp(path, wb_downloads_get_dir()) == 0 || wb_stricmp(path, "SYS:Downloads") == 0 ||
        wb_strnicmp(path, "GDRIVE:", 7) == 0 || wb_strnicmp(path, "GD0:", 4) == 0 ||
        wb_strnicmp(path, "GoogleDrive:", 12) == 0 || wb_strnicmp(path, "/mnt/gdrive", 11) == 0) {
        dw->show_all = TRUE;
    }
    dw->view_mode = 0;
    WORD wx = (WORD)(110 + slot * 28), wy = (WORD)(80 + slot * 26), ww = 460, wh = 290;
    struct DiskObject *dd = GetDiskObject(path);
    if (dd && dd->do_DrawerData) {
        if (dd->do_DrawerData->dd_NewWindow.Width >= 180) {
            wx = dd->do_DrawerData->dd_NewWindow.LeftEdge;
            wy = dd->do_DrawerData->dd_NewWindow.TopEdge;
            ww = dd->do_DrawerData->dd_NewWindow.Width;
            wh = dd->do_DrawerData->dd_NewWindow.Height;
        }
        if (dd->do_DrawerData->dd_Flags == DDFLAGS_SHOWALL) dw->show_all = TRUE;
        FreeDiskObject(dd);
    }
    for (int tries = 0; tries < 6; tries++) {
        BOOL clash = FALSE;
        for (int i = 0; i < MAX_DRAWERS; i++) {
            if (g_drawers[i] && g_drawers[i]->win) {
                WORD dx = (WORD)(g_drawers[i]->win->LeftEdge - wx);
                WORD dy = (WORD)(g_drawers[i]->win->TopEdge - wy);
                if (dx < 0) dx = (WORD)(-dx);
                if (dy < 0) dy = (WORD)(-dy);
                if (dx < 20 && dy < 20) { clash = TRUE; break; }
            }
        }
        if (!clash) break;
        wx = (WORD)(wx + 48);
        wy = (WORD)(wy + 40);
        if (g_wb_scr && wx + ww > g_wb_scr->Width - 20) wx = 40;
        if (g_wb_scr && wy + wh > g_wb_scr->Height - 20) wy = 40;
    }
    struct TagItem wt[] = {
        { WA_Left, (ULONG)wx }, { WA_Top, (ULONG)wy }, { WA_Width, (ULONG)ww }, { WA_Height, (ULONG)wh },
        { WA_MinWidth, 200 }, { WA_MinHeight, 120 },
        { WA_Title, (ULONG)(uintptr_t)dw->path },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_HASZOOM | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { TAG_DONE, 0 }
    };
    dw->win = OpenWindowTagList(NULL, wt);
    if (!dw->win) { wb_free(dw); return; }
    dw->win->CustomScroll = TRUE;
    dw->win->OnRedraw = drawer_redraw;
    dw->win->OnEvent = drawer_event;
    dw->win->OnClose = drawer_on_close;
    SetMenuStrip(dw->win, g_wb_menu);
    dw->gen = g_drawer_gen_seq++;
    g_drawers[slot] = dw;
    wb_mt_enqueue_drawer_scan(dw);
    intuition_request_redraw();
}

static void desktop_click(LONG mx, LONG my, UWORD btn, BOOL dbl, UWORD qual) {
    (void)btn; (void)qual;
    /* Check AppIcons first */
    int ac = wb_appicon_count();
    for (int i = 0; i < ac; i++) {
        struct AppIcon *ai = wb_appicon_get(i);
        if (ai && mx >= ai->ai_X - 8 && mx < ai->ai_X + 52 && my >= ai->ai_Y && my < ai->ai_Y + 54) {
            if (dbl) {
                if (ai->ai_IsIconifiedWin) {
                    UniconifyWindow((struct Window *)(uintptr_t)ai->ai_UserData);
                } else {
                    extern void wb_notify_appicon_click(struct AppIcon *ai);
                    wb_notify_appicon_click(ai);
                }
            }
            return;
        }
    }
    int hit = -1;
    for (int i = 0; i < g_desk_cnt; i++) {
        desk_icon_t *di = &g_desk_icons[i];
        int iw = (di->dob && di->dob->do_ImgW) ? di->dob->do_ImgW : 40;
        int ih = (di->dob && di->dob->do_ImgH) ? di->dob->do_ImgH : 36;
        if (mx >= di->x - 8 && mx < di->x + iw + 12 && my >= di->y - 4 && my < di->y + ih + 20) { hit = i; break; }
    }
    for (int i = 0; i < g_desk_cnt; i++) g_desk_icons[i].selected = (i == hit);
    if (hit >= 0) {
        g_drag_desk_idx = hit;
        g_drag_desk_ox = (WORD)(mx - g_desk_icons[hit].x);
        g_drag_desk_oy = (WORD)(my - g_desk_icons[hit].y);
        intuition_redraw_all();
        if (dbl) {
            desk_icon_t *di = &g_desk_icons[hit];
            if (di->wb_type == WBDISK || di->wb_type == WBDRAWER || di->wb_type == WBGARBAGE)
                wb_desktop_open_drawer(di->path);
            else wb_desktop_open_file(di->path);
        }
    } else {
        g_drag_desk_idx = -1;
        intuition_redraw_all();
    }
}

static void desktop_drag_move(LONG mx, LONG my) {
    if (g_drag_desk_idx >= 0 && g_drag_desk_idx < g_desk_cnt) {
        g_desk_icons[g_drag_desk_idx].x = (WORD)(mx - g_drag_desk_ox);
        g_desk_icons[g_drag_desk_idx].y = (WORD)(my - g_drag_desk_oy);
        intuition_redraw_all();
    }
}
static void desktop_drag_up(LONG mx, LONG my) { (void)mx; (void)my; g_drag_desk_idx = -1; }

/* ==================== Drive Right-Click Context Menu & Safe Eject ==================== */
void wb_desktop_eject_drive(const char *path) {
    if (!path || !path[0]) return;
    char msg[160];
    msg[0] = '\0';
    int rc = vfs_eject(path, msg, sizeof(msg));
    if (rc == 0) {
        wb_desktop_set_status(msg[0] ? msg : "Drive safely ejected.");
        wb_desktop_refresh_volumes();
    } else {
        const char *err = msg[0] ? msg : "Cannot eject drive.";
        wb_desktop_set_status(err);
        struct EasyStruct es = { sizeof(es), 0, "Eject Drive", (STRPTR)err, "OK" };
        EasyRequestArgs(NULL, &es, NULL, NULL);
    }
}

typedef struct drive_ctx_st {
    struct Window *win;
    char path[128];
    char label[48];
    char info[64];
    BOOL can_flush;
    BOOL can_eject;
    int  hover;
    int  action; /* 0=none, 1=open, 2=info, 3=flush, 4=eject */
} drive_ctx_st;

static drive_ctx_st g_drive_ctx;

#define DCTX_W      216
#define DCTX_HDR_H  20
#define DCTX_ROW_H  20
#define DCTX_ROWS   4
#define DCTX_H      (DCTX_HDR_H + 4 + DCTX_ROWS * DCTX_ROW_H + 6)

static void drive_ctx_close(void) {
    if (g_drive_ctx.win) {
        struct Window *w = g_drive_ctx.win;
        g_drive_ctx.win = NULL;
        w->OnRedraw = NULL;
        w->OnEvent = NULL;
        w->OnClose = NULL;
        CloseWindow(w);
    }
}

static void drive_ctx_redraw(struct Window *w, struct RastPort *rp) {
    (void)w;
    ULONG bg = gfx_pen_to_argb(rp, 0);
    ULONG fg = gfx_pen_to_argb(rp, 1);
    ULONG acc = gfx_pen_to_argb(rp, 3);
    ULONG shine = 0, shadow = 0;
    intuition_theme_bevel_colors(bg, &shine, &shadow);
    ULONG hdr_bg = gfx_argb_shade(bg, gfx_argb_luma(bg) < 110 ? 18 : -16);
    ULONG dim_fg = gfx_argb_shade(fg, gfx_argb_luma(bg) < 110 ? -70 : 110);
    ULONG hi_fg  = (gfx_argb_luma(acc) < 140) ? 0xFFFFFFFFU : 0xFF000000U;

    gfx_fill_rect_argb(rp, 0, 0, DCTX_W, DCTX_H, bg);
    gfx_draw_bevel(rp, 0, 0, DCTX_W, DCTX_H, FALSE, shine, shadow);
    gfx_fill_rect_argb(rp, 2, 2, DCTX_W - 4, DCTX_HDR_H, hdr_bg);
    gfx_fill_rect_argb(rp, 2, DCTX_HDR_H + 2, DCTX_W - 4, 1, shadow);

    struct TextFont *old = rp->Font;
    if (g_scr_tf) SetFont(rp, g_scr_tf);
    LONG base = rp->TxBaseline ? rp->TxBaseline : 10;
    SetDrMd(rp, JAM1);

    char hdr[64];
    wb_snprintf(hdr, sizeof(hdr), "%s", g_drive_ctx.info[0] ? g_drive_ctx.info : g_drive_ctx.label);
    gfx_draw_text_argb(rp, 8, 2 + (DCTX_HDR_H - (rp->TxHeight ? rp->TxHeight : 12)) / 2 + base, hdr, -1, fg, 0, FALSE);

    const char *items[DCTX_ROWS];
    BOOL enabled[DCTX_ROWS];
    items[0] = "Open";
    enabled[0] = TRUE;
    items[1] = "Information...";
    enabled[1] = TRUE;
    items[2] = g_drive_ctx.can_flush ? "Flush Cache" : "Flush Cache (Read-Only)";
    enabled[2] = g_drive_ctx.can_flush;
    items[3] = g_drive_ctx.can_eject ? "Eject (Flush & Safe Remove)" : "Eject (Protected)";
    enabled[3] = g_drive_ctx.can_eject;

    for (int i = 0; i < DCTX_ROWS; i++) {
        LONG ry = DCTX_HDR_H + 4 + i * DCTX_ROW_H;
        BOOL hi = (g_drive_ctx.hover == i && enabled[i]);
        if (hi) gfx_fill_rect_argb(rp, 3, ry, DCTX_W - 6, DCTX_ROW_H, acc);
        LONG ty = ry + (DCTX_ROW_H - (rp->TxHeight ? rp->TxHeight : 12)) / 2 + base;
        ULONG col = hi ? hi_fg : (!enabled[i] ? dim_fg : (i == 3 ? acc : fg));
        gfx_draw_text_argb(rp, 10, ty, items[i], -1, col, 0, FALSE);
        if (i == 1) {
            gfx_fill_rect_argb(rp, 6, ry + DCTX_ROW_H - 1, DCTX_W - 12, 1, shadow);
        }
    }
    SetFont(rp, old);
}

static void drive_ctx_ev(struct Window *w, struct IntuiMessage *m) {
    (void)w;
    if (m->Class == IDCMP_INACTIVEWINDOW || m->Class == IDCMP_CLOSEWINDOW) {
        drive_ctx_close();
        intuition_redraw_all();
        return;
    }
    if (m->Class == IDCMP_RAWKEY && m->Code == 0x45) { /* Escape */
        drive_ctx_close();
        intuition_redraw_all();
        return;
    }
    if (m->Class == IDCMP_MOUSEMOVE) {
        LONG ly = m->MouseY;
        int nh = -1;
        if (ly >= DCTX_HDR_H + 4 && ly < DCTX_HDR_H + 4 + DCTX_ROWS * DCTX_ROW_H) {
            nh = (int)((ly - (DCTX_HDR_H + 4)) / DCTX_ROW_H);
        }
        if (nh != g_drive_ctx.hover) {
            g_drive_ctx.hover = nh;
            intuition_redraw_all();
        }
        return;
    }
    if (m->Class == IDCMP_MOUSEBUTTONS && m->Code == SELECTDOWN) {
        LONG lx = m->MouseX, ly = m->MouseY;
        if (lx < 0 || lx >= DCTX_W || ly < 0 || ly >= DCTX_H) {
            drive_ctx_close();
            intuition_redraw_all();
            return;
        }
        int pick = -1;
        if (ly >= DCTX_HDR_H + 4 && ly < DCTX_HDR_H + 4 + DCTX_ROWS * DCTX_ROW_H) {
            pick = (int)((ly - (DCTX_HDR_H + 4)) / DCTX_ROW_H);
        }
        char target[128];
        wb_strncpy(target, g_drive_ctx.path, sizeof(target) - 1);
        target[sizeof(target) - 1] = '\0';
        BOOL can_flush = g_drive_ctx.can_flush;
        BOOL can_eject = g_drive_ctx.can_eject;
        drive_ctx_close();
        intuition_redraw_all();
        if (pick == 0) {
            wb_desktop_open_drawer(target);
        } else if (pick == 1) {
            open_icon_info_dialog(target);
        } else if (pick == 2 && can_flush) {
            int frc = vfs_flush_volume(target);
            char sm[96];
            wb_snprintf(sm, sizeof(sm), frc == 0 ? "Flushed cache for %s." : "Flush failed for %s.", target);
            wb_desktop_set_status(sm);
        } else if (pick == 3 && can_eject) {
            wb_desktop_eject_drive(target);
        }
    }
}

static BOOL desktop_rmb(LONG mx, LONG my, UWORD qual) {
    (void)qual;
    drive_ctx_close();
    int hit = -1;
    for (int i = 0; i < g_desk_cnt; i++) {
        desk_icon_t *di = &g_desk_icons[i];
        if (di->wb_type != WBDISK) continue;
        int iw = (di->dob && di->dob->do_ImgW) ? di->dob->do_ImgW : 40;
        int ih = (di->dob && di->dob->do_ImgH) ? di->dob->do_ImgH : 36;
        if (mx >= di->x - 8 && mx < di->x + iw + 12 && my >= di->y - 4 && my < di->y + ih + 22) {
            hit = i;
            break;
        }
    }
    if (hit < 0) return FALSE;
    for (int i = 0; i < g_desk_cnt; i++) g_desk_icons[i].selected = (i == hit);

    desk_icon_t *di = &g_desk_icons[hit];
    wb_memset(&g_drive_ctx, 0, sizeof(g_drive_ctx));
    wb_strncpy(g_drive_ctx.path, di->path, sizeof(g_drive_ctx.path) - 1);
    wb_strncpy(g_drive_ctx.label, di->label, sizeof(g_drive_ctx.label) - 1);
    g_drive_ctx.hover = -1;

    k68_mount_t *mt = find_mount_for_path(di->path);
    if (mt && mt->mnt) {
        const char *tn = vfs_dev_type_name(mt->dev_type);
        const char *fsn = (mt->mnt->drv && mt->mnt->drv->name) ? mt->mnt->drv->name : "FS";
        BOOL ro = mt->write_locked || (mt->mnt->drv && mt->mnt->drv->read_only) || (mt->dev_type == K68_DEV_OPTICAL);
        g_drive_ctx.can_flush = !ro;
        g_drive_ctx.can_eject = !desk_path_is_protected_vol(di->path);
        wb_snprintf(g_drive_ctx.info, sizeof(g_drive_ctx.info), "%s  %s %s (%s)",
                    di->path, tn, fsn, ro ? "RO" : "RW");
    } else {
        g_drive_ctx.can_flush = FALSE;
        g_drive_ctx.can_eject = FALSE;
        wb_snprintf(g_drive_ctx.info, sizeof(g_drive_ctx.info), "%s  (System)", di->path);
    }

    WORD sw = g_wb_scr ? g_wb_scr->Width : 1024;
    WORD sh = g_wb_scr ? g_wb_scr->Height : 768;
    LONG px = mx + 2, py = my + 2;
    if (px + DCTX_W > sw - 4) px = sw - DCTX_W - 4;
    if (py + DCTX_H > sh - 4) py = sh - DCTX_H - 4;
    if (px < 2) px = 2;
    if (py < (g_wb_scr ? g_wb_scr->BarHeight + 2 : 22)) py = (g_wb_scr ? g_wb_scr->BarHeight + 2 : 22);

    struct TagItem wt[] = {
        { WA_Left, (ULONG)px }, { WA_Top, (ULONG)py },
        { WA_Width, DCTX_W }, { WA_Height, DCTX_H },
        { WA_Borderless, TRUE },
        { WA_Flags, WFLG_BORDERLESS | WFLG_RMBTRAP | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY | IDCMP_INACTIVEWINDOW },
        { TAG_DONE, 0 }
    };
    g_drive_ctx.win = OpenWindowTagList(NULL, wt);
    if (!g_drive_ctx.win) return FALSE;
    g_drive_ctx.win->OnRedraw = drive_ctx_redraw;
    g_drive_ctx.win->OnEvent = drive_ctx_ev;
    g_drive_ctx.win->OnClose = NULL;
    {
        extern void intuition_clear_tooltip(void);
        intuition_clear_tooltip();
    }
    intuition_redraw_all();
    return TRUE;
}

static int            g_hover_tip_kind = 0; /* 0=none, 1=desk, 2=appicon, 3=drawer */
static int            g_hover_tip_idx  = -1;
static struct Window *g_hover_tip_win  = NULL;

BOOL wb_desktop_hover_tooltip(LONG mx, LONG my) {
    extern void intuition_set_tooltip(LONG x, LONG y, const char *text);
    extern void intuition_clear_tooltip(void);
    extern struct Screen *intuition_get_wb_screen(void);
    struct Screen *scr = intuition_get_wb_screen();
    int nkind = 0, nidx = -1;
    struct Window *nwin = NULL;
    char tip[96]; tip[0] = '\0';

    /* Find topmost window under pointer */
    struct Window *top_w = NULL;
    if (scr) {
        for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
            if (w->IsIconified) continue;
            if (mx >= w->LeftEdge && mx < w->LeftEdge + w->Width &&
                my >= w->TopEdge  && my < w->TopEdge  + w->Height) {
                top_w = w;
                break;
            }
        }
    }

    if (top_w) {
        drawer_win_t *dw = find_drawer_by_win(top_w);
        if (dw && mx >= top_w->LeftEdge + top_w->BorderLeft &&
            mx < top_w->LeftEdge + top_w->Width - top_w->BorderRight &&
            my >= top_w->TopEdge + top_w->BorderTop &&
            my < top_w->TopEdge + top_w->Height - top_w->BorderBottom) {
            LONG lx = (mx - top_w->LeftEdge) - top_w->BorderLeft + dw->scroll_x;
            LONG ly = (my - top_w->TopEdge) - top_w->BorderTop + dw->scroll_y;
            for (int i = 0; i < dw->item_cnt; i++) {
                drawer_item_t *it = &dw->items[i];
                BOOL hit = (dw->view_mode == 0)
                    ? (lx >= it->x - 8 && lx < it->x + 56 && ly >= it->y - 2 && ly < it->y + 54)
                    : (ly >= 4 + i * 16 && ly < 4 + i * 16 + 16);
                if (hit) {
                    nkind = 3; nidx = i; nwin = top_w;
                    if (it->is_dir) wb_snprintf(tip, sizeof(tip), "%s (Drawer)", it->name);
                    else if (it->size >= 1024U * 1024U) wb_snprintf(tip, sizeof(tip), "%s (%lu MB)", it->name, (unsigned long)(it->size / (1024U * 1024U)));
                    else if (it->size >= 1024U) wb_snprintf(tip, sizeof(tip), "%s (%lu KB)", it->name, (unsigned long)(it->size / 1024U));
                    else wb_snprintf(tip, sizeof(tip), "%s (%lu B)", it->name, (unsigned long)it->size);
                    break;
                }
            }
        }
    } else if (my > 18) {
        int ac = wb_appicon_count();
        for (int i = 0; i < ac; i++) {
            struct AppIcon *ai = wb_appicon_get(i);
            if (ai && mx >= ai->ai_X - 8 && mx < ai->ai_X + 52 && my >= ai->ai_Y && my < ai->ai_Y + 54) {
                nkind = 2; nidx = i;
                const char *nm = (ai->ai_Node.ln_Name && ai->ai_Node.ln_Name[0]) ? ai->ai_Node.ln_Name : "AppIcon";
                wb_snprintf(tip, sizeof(tip), "%s%s", nm, ai->ai_IsIconifiedWin ? " (Iconified)" : " (AppIcon)");
                break;
            }
        }
        if (nkind == 0) {
            for (int i = 0; i < g_desk_cnt; i++) {
                desk_icon_t *di = &g_desk_icons[i];
                if (mx >= di->x - 8 && mx < di->x + 52 && my >= di->y && my < di->y + 54) {
                    nkind = 1; nidx = i;
                    if (di->wb_type == WBDISK) {
                        k68_mount_t *mt = find_mount_for_path(di->path);
                        if (mt && mt->mnt) {
                            const char *tn = vfs_dev_type_name(mt->dev_type);
                            const char *fsn = (mt->mnt->drv && mt->mnt->drv->name) ? mt->mnt->drv->name : "FS";
                            BOOL ro = mt->write_locked || (mt->mnt->drv && mt->mnt->drv->read_only) || (mt->dev_type == K68_DEV_OPTICAL);
                            BOOL prot = desk_path_is_protected_vol(di->path);
                            if (prot) {
                                wb_snprintf(tip, sizeof(tip), "%s (%s %s %s)", di->path, tn, fsn, ro ? "RO" : "RW");
                            } else {
                                wb_snprintf(tip, sizeof(tip), "%s (%s %s %s) - Right-click to Eject", di->path, tn, fsn, ro ? "RO" : "RW");
                            }
                        } else if (wb_strnicmp(di->path, "RAM:", 4) == 0) {
                            wb_snprintf(tip, sizeof(tip), "RAM: (RAM Disk RW)");
                        } else {
                            wb_snprintf(tip, sizeof(tip), "%s - %s", di->label, di->path);
                        }
                    } else if (di->path[0]) {
                        wb_snprintf(tip, sizeof(tip), "%s - %s", di->label, di->path);
                    } else {
                        wb_snprintf(tip, sizeof(tip), "%s", di->label);
                    }
                    break;
                }
            }
        }
    }

    if (nkind != g_hover_tip_kind || nidx != g_hover_tip_idx || nwin != g_hover_tip_win) {
        g_hover_tip_kind = nkind;
        g_hover_tip_idx  = nidx;
        g_hover_tip_win  = nwin;
        if (nkind != 0 && tip[0]) intuition_set_tooltip(mx, my, tip);
        else intuition_clear_tooltip();
        intuition_redraw_all();
        return TRUE;
    }
    return FALSE;
}

/* ==================== Execute Command & About Dialogs ==================== */
typedef struct exec_dlg_st { struct Gadget *g_cmd; BOOL done; char cmd[160]; } exec_dlg_st;
static void exec_dlg_ev(struct Window *w, struct IntuiMessage *m) {
    exec_dlg_st *es = (exec_dlg_st *)w->UserData;
    if (m->Class == IDCMP_CLOSEWINDOW) es->done = TRUE;
    else if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (g && g->GadgetID == 1) {
            struct StringInfo *si = (struct StringInfo *)es->g_cmd->SpecialInfo;
            wb_strncpy(es->cmd, si->Buffer, 159); es->done = TRUE;
        } else if (g && g->GadgetID == 2) es->done = TRUE;
    }
}
static void open_execute_dialog(void) {
    exec_dlg_st es; wb_memset(&es, 0, sizeof(es));
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngs = { 90, 32, 260, 22, (STRPTR)"Command", NULL, 10, 0, NULL, NULL };
    struct TagItem st[] = { { GTST_String, (ULONG)(uintptr_t)"Version" }, { GTST_MaxChars, 150 }, { TAG_DONE, 0 } };
    g = es.g_cmd = CreateGadgetA(STRING_KIND, g, &ngs, st);
    struct NewGadget ngo = { 16, 68, 90, 22, (STRPTR)"OK", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngo, NULL);
    struct NewGadget ngc = { 260, 68, 90, 22, (STRPTR)"Cancel", NULL, 2, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngc, NULL);
    struct TagItem wt[] = {
        { WA_Left, 330 }, { WA_Top, 250 }, { WA_Width, 382 }, { WA_Height, 116 },
        { WA_Title, (ULONG)(uintptr_t)"Execute a File" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (ULONG)(uintptr_t)glist }, { WA_UserData, (ULONG)(uintptr_t)&es }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    w->ActiveStrGadget = es.g_cmd; w->OnEvent = exec_dlg_ev;
    intuition_redraw_all();
    while (!es.done) intuition_poll_input();
    CloseWindow(w);
    FreeGadgets(glist);
    if (es.cmd[0]) wb_desktop_run_command(es.cmd);
}

static void open_arexx_dialog(void) {
    exec_dlg_st es; wb_memset(&es, 0, sizeof(es));
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngs = { 90, 32, 260, 22, (STRPTR)"Script", NULL, 10, 0, NULL, NULL };
    struct TagItem st[] = { { GTST_String, (ULONG)(uintptr_t)"REXX:sysinfo.rexx" }, { GTST_MaxChars, 150 }, { TAG_DONE, 0 } };
    g = es.g_cmd = CreateGadgetA(STRING_KIND, g, &ngs, st);
    struct NewGadget ngo = { 16, 68, 90, 22, (STRPTR)"OK", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngo, NULL);
    struct NewGadget ngc = { 260, 68, 90, 22, (STRPTR)"Cancel", NULL, 2, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngc, NULL);
    struct TagItem wt[] = {
        { WA_Left, 330 }, { WA_Top, 250 }, { WA_Width, 382 }, { WA_Height, 116 },
        { WA_Title, (ULONG)(uintptr_t)"Execute ARexx Script" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (ULONG)(uintptr_t)glist }, { WA_UserData, (ULONG)(uintptr_t)&es }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    w->ActiveStrGadget = es.g_cmd; w->OnEvent = exec_dlg_ev;
    intuition_redraw_all();
    while (!es.done) intuition_poll_input();
    CloseWindow(w);
    FreeGadgets(glist);
    if (es.cmd[0]) {
        if (wb_strnicmp(es.cmd, "RX ", 3) == 0) {
            wb_desktop_run_command(es.cmd);
        } else {
            char cmd[192];
            wb_snprintf(cmd, sizeof(cmd), "RX %s", es.cmd);
            wb_desktop_run_command(cmd);
        }
    }
}

static void open_about_dialog(void) {
    struct EasyStruct es = {
        sizeof(struct EasyStruct), 0, "About AmI x64 v0.7",
        "AmI x64 v0.7 (compat. Workbench 3.1/3.2 v47.10)\n"
        "AmI x64 Rom v.07 (compat. Kickstart 40.68) | MC68060+FPU+MMU\n"
        "AmI x64 Shell | POSIX + glibc 2.39 | Native GCC 13.3.0\n"
        "Fonts: Amiga Bitmap, Intellifont, TTF, OTF",
        "OK"
    };
    EasyRequestArgs(NULL, &es, NULL, NULL);
}

/* ==================== Dynamic Workbench Menu Engine ==================== */
#define WB_MENU_ENV_CFG     "ENV:Sys/wbmenus.cfg"
#define WB_MENU_ENVARC_CFG  "ENVARC:Sys/wbmenus.cfg"
#define WB_MAX_MENUS        20
#define WB_MAX_ENTRIES      220

#define WBM_KIND_ACTION     0
#define WBM_KIND_TOGGLE     1
#define WBM_KIND_SELECTOR   2
#define WBM_KIND_SEP        3

#define WBM_ACT_NONE        0
#define WBM_ACT_BUILTIN     1
#define WBM_ACT_SYSOPT      2
#define WBM_ACT_APP         3
#define WBM_ACT_CMD         4
#define WBM_ACT_REXX        5

typedef struct wb_menu_hdr {
    char title[28];
} wb_menu_hdr_t;

typedef struct wb_menu_ent {
    UBYTE menu_idx;
    UBYTE is_sub;
    UBYTE kind;
    UBYTE checked;
    UBYTE act_type;
    char  shortcut;
    UBYTE pad[2];
    char  label[40];
    char  target[96];
} wb_menu_ent_t;

static wb_menu_hdr_t g_wb_menus[WB_MAX_MENUS];
static int           g_wb_menu_cnt = 0;
static wb_menu_ent_t g_wb_entries[WB_MAX_ENTRIES];
static int           g_wb_ent_cnt = 0;
static struct NewMenu g_wb_nm[WB_MAX_MENUS + WB_MAX_ENTRIES + 2];
static char          g_wb_nm_sc[WB_MAX_MENUS + WB_MAX_ENTRIES + 2][2];
static BOOL          g_wb_menus_loaded = FALSE;

static void wbm_add_menu(const char *title) {
    if (g_wb_menu_cnt >= WB_MAX_MENUS) return;
    wb_menu_hdr_t *mh = &g_wb_menus[g_wb_menu_cnt++];
    wb_memset(mh, 0, sizeof(*mh));
    wb_strncpy(mh->title, title ? title : "Menu", sizeof(mh->title) - 1);
}

static void wbm_add_ent(UBYTE is_sub, const char *label, char sc, UBYTE kind, UBYTE checked, UBYTE act, const char *target) {
    if (g_wb_menu_cnt <= 0 || g_wb_ent_cnt >= WB_MAX_ENTRIES) return;
    wb_menu_ent_t *e = &g_wb_entries[g_wb_ent_cnt++];
    wb_memset(e, 0, sizeof(*e));
    e->menu_idx = (UBYTE)(g_wb_menu_cnt - 1);
    e->is_sub = is_sub;
    e->kind = kind;
    e->checked = checked ? 1U : 0U;
    e->act_type = act;
    e->shortcut = sc;
    wb_strncpy(e->label, label ? label : "", sizeof(e->label) - 1);
    wb_strncpy(e->target, target ? target : "", sizeof(e->target) - 1);
}

static void wb_menu_populate_defaults(void) {
    g_wb_menu_cnt = 0;
    g_wb_ent_cnt = 0;

    /* 0: Workbench */
    wbm_add_menu("Workbench");
    wbm_add_ent(0, "Backdrop", 'B', WBM_KIND_TOGGLE, g_wb_prefs.backdrop ? 1 : 0, WBM_ACT_SYSOPT, "backdrop");
    wbm_add_ent(0, "Execute Command...", 'E', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "execute");
    wbm_add_ent(0, "Redraw All", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "redraw_all");
    wbm_add_ent(0, "Update All", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "update_all");
    wbm_add_ent(0, "Last Message", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "last_msg");
    wbm_add_ent(0, "About...", '?', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "about");
    wbm_add_ent(0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    wbm_add_ent(0, "Quit...", 'Q', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "quit");

    /* 1: Window */
    wbm_add_menu("Window");
    wbm_add_ent(0, "New Drawer...", 'N', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_newdrawer");
    wbm_add_ent(0, "Open Parent", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_parent");
    wbm_add_ent(0, "Close", 'K', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_close");
    wbm_add_ent(0, "Update", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_update");
    wbm_add_ent(0, "Select Contents", 'A', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_selectall");
    wbm_add_ent(0, "Clean Up", '.', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_cleanup");
    wbm_add_ent(0, "Snapshot", 0, WBM_KIND_ACTION, 0, WBM_ACT_NONE, "");
    wbm_add_ent(1, "Window", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_snap_win");
    wbm_add_ent(1, "All", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_snap_all");
    wbm_add_ent(0, "Show", 0, WBM_KIND_ACTION, 0, WBM_ACT_NONE, "");
    wbm_add_ent(1, "Only Icons", 0, WBM_KIND_SELECTOR, 1, WBM_ACT_BUILTIN, "win_show_icons");
    wbm_add_ent(1, "All Files", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_BUILTIN, "win_show_all");
    wbm_add_ent(0, "View By", 0, WBM_KIND_ACTION, 0, WBM_ACT_NONE, "");
    wbm_add_ent(1, "Icon", 0, WBM_KIND_SELECTOR, 1, WBM_ACT_BUILTIN, "win_view_icon");
    wbm_add_ent(1, "Name", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_BUILTIN, "win_view_name");
    wbm_add_ent(1, "Date", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_BUILTIN, "win_view_date");
    wbm_add_ent(1, "Size", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_BUILTIN, "win_view_size");

    /* 2: Icons */
    wbm_add_menu("Icons");
    wbm_add_ent(0, "Open", 'O', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_open");
    wbm_add_ent(0, "Information...", 'I', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_info");
    wbm_add_ent(0, "Snapshot", 'S', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_snap");
    wbm_add_ent(0, "Leave Out", 'L', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_leaveout");
    wbm_add_ent(0, "Put Away", 'P', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_putaway");
    wbm_add_ent(0, "Eject", 'J', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_eject");
    wbm_add_ent(0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    wbm_add_ent(0, "Empty Trash", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "empty_trash");

    /* 3: Tools */
    wbm_add_menu("Tools");
    wbm_add_ent(0, "Shell", 'W', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "shell");
    wbm_add_ent(0, "Clock", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "clock");
    wbm_add_ent(0, "Calculator", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "calculator");
    wbm_add_ent(0, "MultiView", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "multiview");
    wbm_add_ent(0, "TextEdit", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "textedit");
    wbm_add_ent(0, "Pascal IDE (BP7)...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "bp7ide");
    wbm_add_ent(0, "FontViewer", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "fontviewer");
    wbm_add_ent(0, "Exchange", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "exchange");
    wbm_add_ent(0, "Font Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_font");
    wbm_add_ent(0, "Palette Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_palette");
    wbm_add_ent(0, "Print...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "printfiles");
    wbm_add_ent(0, "Printer Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_printer");
    wbm_add_ent(0, "Print Preview", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "print_preview");
    wbm_add_ent(0, "MIDI Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_midi");
    wbm_add_ent(0, "Scanner...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "scanner");
    wbm_add_ent(0, "Scanner Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_scanner");
    wbm_add_ent(0, "MUI Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_mui");
    wbm_add_ent(0, "MUI PSI", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "mui_psi");
    wbm_add_ent(0, "Memory Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_memory");
    wbm_add_ent(0, "ShowConfig", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "showconfig");
    wbm_add_ent(0, "ScreenMode Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_screenmode");
    wbm_add_ent(0, "Overscan Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_overscan");
    wbm_add_ent(0, "KeyShow", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "keyshow");
    wbm_add_ent(0, "Colors", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "colors");
    wbm_add_ent(0, "Find...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "find");
    wbm_add_ent(0, "AmigaMarkdown...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigamarkdown");
    wbm_add_ent(0, "AmigaJSON...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigajson");
    wbm_add_ent(0, "AmigaPDF...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigapdf");
    wbm_add_ent(0, "ResetWB", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "resetwb");
    wbm_add_ent(0, "Themes Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_themes");
    wbm_add_ent(0, "IconSets Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_iconsets");
    wbm_add_ent(0, "IconEdit / Converter...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "iconedit");
    wbm_add_ent(0, "HDToolBox (Disk & Partition Manager)...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "hdtoolbox");
    wbm_add_ent(0, "Install / Upgrade AmI x64...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "hdinstall_upgrade");
    wbm_add_ent(0, "Menu Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_menu");
    wbm_add_ent(0, "Workbench Menu Editor...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "wbmenuprefs");
    wbm_add_ent(0, "USB Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_usb");
    wbm_add_ent(0, "Task Manager...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "taskmanager");
    wbm_add_ent(0, "Device Setup...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_devicesetup");
    wbm_add_ent(0, "Bluetooth Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_bluetooth");
    wbm_add_ent(0, "Joypad Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_joypad");
    wbm_add_ent(0, "x86Apps Control...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_x86apps");
    wbm_add_ent(0, "Internet & AmigaWeb Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_internet");
    wbm_add_ent(0, "X11 / Wayland / Mesa3D Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_mesa3d");
    wbm_add_ent(0, "X11 Display Server (XaiX)...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "xaix_start");
    wbm_add_ent(0, "Wayland Compositor (aixwayland)...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "aixwayland_start");
    wbm_add_ent(0, "Mesa3D / Vulkan Demo...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "mesa3ddemo");
    wbm_add_ent(0, "AmI x64 Asm 68060 IDE...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "aixasm");
    wbm_add_ent(0, "AmI x64 PyIDE (Python 3.12)...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "aipyide");
    wbm_add_ent(0, "AmI x64 RustIDE (Rust 2021)...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "airustide");
    wbm_add_ent(0, "Open SYS:Development Drawer", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "drawer:SYS:Development");

    /* 4: Internet */
    wbm_add_menu("Internet");
    wbm_add_ent(0, "AmigaWeb Browser...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigaweb");
    wbm_add_ent(0, "AmigaWebIRC...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigawebirc");
    wbm_add_ent(0, "AmiTelnet...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amitelnet");
    wbm_add_ent(0, "AmigaFTP60...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigaftp60");
    wbm_add_ent(0, "AmiWork Hub...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amiwork");
    wbm_add_ent(0, "GDrive Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_gdrive");
    wbm_add_ent(0, "Downloads Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_downloads");
    wbm_add_ent(0, "Network / WiFi Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_network");
    wbm_add_ent(0, "Network Shares / Announce...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_shares");

    /* 5: ARexx */
    wbm_add_menu("ARexx");
    wbm_add_ent(0, "Execute ARexx...", 'R', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "arexx_exec");
    wbm_add_ent(0, "Open SYS:REXX Drawer", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "drawer:SYS:REXX");
    wbm_add_ent(0, "System Info (sysinfo.rexx)", 0, WBM_KIND_ACTION, 0, WBM_ACT_REXX, "REXX:sysinfo.rexx");
    wbm_add_ent(0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    wbm_add_ent(0, "Theme: OS 3.2", 0, WBM_KIND_SELECTOR, 1, WBM_ACT_REXX, "REXX:theme_switch.rexx OS32");
    wbm_add_ent(0, "Theme: MagicWB", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_REXX, "REXX:theme_switch.rexx MAGICWB");
    wbm_add_ent(0, "Theme: Retro 1.3", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_REXX, "REXX:theme_switch.rexx RETRO13");
    wbm_add_ent(0, "Theme: Dark", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_REXX, "REXX:theme_switch.rexx DARK");
    wbm_add_ent(0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    wbm_add_ent(0, "ARexx Guide...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "arexx_guide");

    /* 6: Help */
    wbm_add_menu("Help");
    wbm_add_ent(0, "AmI x64 Help Documentation Center...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "aixhelp");
    wbm_add_ent(0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    wbm_add_ent(0, "ROM & Shell Guide", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "help_rom");
    wbm_add_ent(0, "Desktop & Themes Guide", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "help_desktop");
    wbm_add_ent(0, "Compilers & IDE Guide", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "help_compilers");
    wbm_add_ent(0, "Libraries & Handlers Ref", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "help_libs");
    wbm_add_ent(0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    wbm_add_ent(0, "AmigaPDF Viewer...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigapdf");
    wbm_add_ent(0, "About AmI x64 v0.7", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "about");

    /* 7: Demos */
    wbm_add_menu("Demos");
    wbm_add_ent(0, "Boing Ball Demo...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "boingball");
    wbm_add_ent(0, "BOBs & Blitter Demo...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "bobsdemo");
    wbm_add_ent(0, "Pascal Sprite Demo...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "pascalsprites");
    wbm_add_ent(0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    wbm_add_ent(0, "Open SYS:Demos Drawer", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "drawer:SYS:Demos");

    g_wb_menus_loaded = TRUE;
}

static const char *wbm_kind_name(UBYTE k) {
    if (k == WBM_KIND_TOGGLE) return "toggle";
    if (k == WBM_KIND_SELECTOR) return "selector";
    if (k == WBM_KIND_SEP) return "sep";
    return "action";
}

static UBYTE wbm_parse_kind(const char *s) {
    if (!s) return WBM_KIND_ACTION;
    if (wb_stricmp(s, "toggle") == 0) return WBM_KIND_TOGGLE;
    if (wb_stricmp(s, "selector") == 0 || wb_stricmp(s, "radio") == 0) return WBM_KIND_SELECTOR;
    if (wb_stricmp(s, "sep") == 0 || wb_stricmp(s, "separator") == 0) return WBM_KIND_SEP;
    return WBM_KIND_ACTION;
}

static const char *wbm_act_name(UBYTE a) {
    if (a == WBM_ACT_BUILTIN) return "builtin";
    if (a == WBM_ACT_SYSOPT) return "sysopt";
    if (a == WBM_ACT_APP) return "app";
    if (a == WBM_ACT_CMD) return "cmd";
    if (a == WBM_ACT_REXX) return "rexx";
    return "none";
}

static UBYTE wbm_parse_act(const char *s) {
    if (!s) return WBM_ACT_NONE;
    if (wb_stricmp(s, "builtin") == 0) return WBM_ACT_BUILTIN;
    if (wb_stricmp(s, "sysopt") == 0) return WBM_ACT_SYSOPT;
    if (wb_stricmp(s, "app") == 0) return WBM_ACT_APP;
    if (wb_stricmp(s, "cmd") == 0) return WBM_ACT_CMD;
    if (wb_stricmp(s, "rexx") == 0) return WBM_ACT_REXX;
    return WBM_ACT_NONE;
}

static int wbm_split_pipe(char *line, char **fields, int max_fields) {
    int n = 0;
    char *p = line;
    while (n < max_fields) {
        fields[n++] = p;
        while (*p && *p != '|') p++;
        if (*p == '|') { *p++ = '\0'; }
        else break;
    }
    return n;
}

static BOOL wb_menu_load_from_file(const char *path) {
    UBYTE *buf = NULL;
    ULONG len = 0;
    if (wb_file_read_all(path, &buf, &len) != 0 || !buf || len == 0) {
        if (buf) wb_free(buf);
        return FALSE;
    }
    int tmp_mc = 0, tmp_ec = 0;
    char *s = (char *)buf;
    char *end = s + len;
    g_wb_menu_cnt = 0;
    g_wb_ent_cnt = 0;
    while (s < end) {
        while (s < end && (*s == '\r' || *s == '\n' || *s == ' ' || *s == '\t')) s++;
        if (s >= end) break;
        char line[256];
        size_t k = 0;
        while (s < end && *s != '\r' && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
        while (s < end && *s != '\r' && *s != '\n') s++;
        line[k] = '\0';
        if (!line[0] || line[0] == '#') continue;
        char *f[8] = { NULL };
        int nf = wbm_split_pipe(line, f, 8);
        if (nf <= 0) continue;
        if (wb_stricmp(f[0], "MENU") == 0 && nf >= 2 && f[1][0]) {
            wbm_add_menu(f[1]);
            tmp_mc++;
        } else if (wb_stricmp(f[0], "SEP") == 0 && g_wb_menu_cnt > 0) {
            wbm_add_ent(0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
            tmp_ec++;
        } else if ((wb_stricmp(f[0], "ITEM") == 0 || wb_stricmp(f[0], "SUB") == 0) && nf >= 2 && g_wb_menu_cnt > 0) {
            UBYTE is_sub = (wb_stricmp(f[0], "SUB") == 0) ? 1U : 0U;
            const char *lbl = f[1];
            char sc = (nf >= 3 && f[2] && f[2][0]) ? f[2][0] : 0;
            UBYTE kind = (nf >= 4) ? wbm_parse_kind(f[3]) : WBM_KIND_ACTION;
            UBYTE chk = (nf >= 5 && f[4] && wb_atoi(f[4]) != 0) ? 1U : 0U;
            UBYTE act = (nf >= 6) ? wbm_parse_act(f[5]) : WBM_ACT_NONE;
            const char *tgt = (nf >= 7 && f[6]) ? f[6] : "";
            wbm_add_ent(is_sub, lbl, sc, kind, chk, act, tgt);
            tmp_ec++;
        }
    }
    wb_free(buf);
    if (tmp_mc <= 0 || tmp_ec <= 0) {
        g_wb_menu_cnt = 0;
        g_wb_ent_cnt = 0;
        return FALSE;
    }
    g_wb_menus_loaded = TRUE;
    return TRUE;
}

static void wbm_clean_field(char *dst, size_t cap, const char *src) {
    size_t j = 0;
    if (!cap) return;
    if (src) {
        for (size_t i = 0; src[i] && j + 1 < cap; i++) {
            char c = src[i];
            if (c == '|' || c == '\r' || c == '\n') c = ' ';
            dst[j++] = c;
        }
    }
    dst[j] = '\0';
}

int wb_desktop_export_menus(const char *path) {
    if (!path || !path[0]) path = WB_MENU_ENV_CFG;
    if (!g_wb_menus_loaded) wb_menu_populate_defaults();
    char *out = (char *)wb_zalloc(24576U);
    if (!out) return -1;
    size_t o = 0;
    const char *hdr = "# AmI x64 Workbench Menus\n";
    size_t hl = wb_strlen(hdr);
    wb_memcpy(out + o, hdr, hl);
    o += hl;
    for (int m = 0; m < g_wb_menu_cnt; m++) {
        char mt[32];
        wbm_clean_field(mt, sizeof(mt), g_wb_menus[m].title);
        int n = wb_snprintf(out + o, 24576U - o, "MENU|%s\n", mt);
        if (n > 0 && o + (size_t)n < 24576U) o += (size_t)n;
        for (int i = 0; i < g_wb_ent_cnt; i++) {
            const wb_menu_ent_t *e = &g_wb_entries[i];
            if (e->menu_idx != m) continue;
            if (!e->is_sub && e->kind == WBM_KIND_SEP) {
                int sn = wb_snprintf(out + o, 24576U - o, "SEP\n");
                if (sn > 0 && o + (size_t)sn < 24576U) o += (size_t)sn;
            } else {
                char lb[44], tg[100], scs[2];
                wbm_clean_field(lb, sizeof(lb), e->label);
                wbm_clean_field(tg, sizeof(tg), e->target);
                scs[0] = (e->shortcut >= 32 && e->shortcut < 127 && e->shortcut != '|') ? e->shortcut : '\0';
                scs[1] = '\0';
                int en = wb_snprintf(out + o, 24576U - o, "%s|%s|%s|%s|%d|%s|%s\n",
                                     e->is_sub ? "SUB" : "ITEM",
                                     lb, scs, wbm_kind_name(e->kind),
                                     e->checked ? 1 : 0,
                                     wbm_act_name(e->act_type), tg);
                if (en > 0 && o + (size_t)en < 24576U) o += (size_t)en;
            }
        }
    }
    if (wb_strnicmp(path, "ENVARC:", 7) == 0) (void)vfs_mkdir("ENVARC:Sys");
    else if (wb_strnicmp(path, "ENV:", 4) == 0) (void)vfs_mkdir("ENV:Sys");
    int rc = vfs_write_all(path, out, (uint32_t)o);
    wb_free(out);
    return rc;
}

static int wb_sysopt_get_checked(const char *opt) {
    if (!opt || !opt[0]) return -1;
    if (wb_stricmp(opt, "backdrop") == 0) return g_wb_prefs.backdrop ? 1 : 0;
    if (wb_stricmp(opt, "mm_enabled") == 0) return g_wb_prefs.mm_enabled ? 1 : 0;
    if (wb_stricmp(opt, "mm_drop_shadow") == 0) return g_wb_prefs.mm_drop_shadow ? 1 : 0;
    if (wb_stricmp(opt, "mm_sticky") == 0) return g_wb_prefs.mm_sticky ? 1 : 0;
    if (wb_stricmp(opt, "mm_remember_last") == 0) return g_wb_prefs.mm_remember_last ? 1 : 0;
    if (wb_stricmp(opt, "mm_keyboard_nav") == 0) return g_wb_prefs.mm_keyboard_nav ? 1 : 0;
    if (wb_stricmp(opt, "icon_font_aa") == 0) return g_wb_prefs.icon_font_aa ? 1 : 0;
    if (wb_stricmp(opt, "icon_font_shadow") == 0) return g_wb_prefs.icon_font_shadow ? 1 : 0;
    if (wb_stricmp(opt, "sys_font_aa") == 0) return g_wb_prefs.sys_font_aa ? 1 : 0;
    if (wb_stricmp(opt, "sys_font_shadow") == 0) return g_wb_prefs.sys_font_shadow ? 1 : 0;
    if (wb_stricmp(opt, "menu_font_aa") == 0) return g_wb_prefs.menu_font_aa ? 1 : 0;
    if (wb_stricmp(opt, "menu_font_shadow") == 0) return g_wb_prefs.menu_font_shadow ? 1 : 0;
    if (wb_stricmp(opt, "opaque_drag") == 0) return g_wb_prefs.opaque_drag ? 1 : 0;
    if (wb_stricmp(opt, "show_clock_in_bar") == 0) return g_wb_prefs.show_clock_in_bar ? 1 : 0;
    if (wb_stricmp(opt, "wb_show_pc_vols") == 0) return g_wb_prefs.wb_show_pc_vols ? 1 : 0;
    if (wb_stricmp(opt, "wb_borderless") == 0) return g_wb_prefs.wb_borderless ? 1 : 0;
    if (wb_stricmp(opt, "title_gradient") == 0) return g_wb_prefs.title_gradient ? 1 : 0;
    if (wb_stricmp(opt, "snd_audio_beep") == 0) return g_wb_prefs.snd_audio_beep ? 1 : 0;
    if (wb_strnicmp(opt, "theme:", 6) == 0) {
        const char *tv = opt + 6;
        int want = -1;
        if (wb_stricmp(tv, "os32") == 0) want = 2;
        else if (wb_stricmp(tv, "magicwb") == 0) want = 1;
        else if (wb_stricmp(tv, "retro13") == 0 || wb_stricmp(tv, "os13") == 0) want = 0;
        else if (wb_stricmp(tv, "dark") == 0) want = 4;
        else if (tv[0] >= '0' && tv[0] <= '9') want = wb_atoi(tv);
        if (want >= 0) return (g_wb_prefs.theme_id == want) ? 1 : 0;
    }
    if (wb_strnicmp(opt, "iconset:", 8) == 0) {
        return (wb_stricmp(g_wb_prefs.iconset_slug, opt + 8) == 0) ? 1 : 0;
    }
    return -1;
}

static void wb_sysopt_apply(const char *opt, BOOL state) {
    if (!opt || !opt[0]) return;
    if (wb_stricmp(opt, "backdrop") == 0) {
        g_wb_prefs.backdrop = state;
        wb_desktop_set_status(state ? "AmI x64 v0.7 Backdrop enabled." : "AmI x64 v0.7 Backdrop disabled.");
        wb_desktop_redraw_all();
    } else if (wb_stricmp(opt, "mm_enabled") == 0) {
        g_wb_prefs.mm_enabled = state;
        intuition_set_magicmenu_opts(g_wb_prefs.mm_enabled, g_wb_prefs.mm_sticky, g_wb_prefs.mm_style,
                                     g_wb_prefs.mm_drop_shadow, g_wb_prefs.mm_remember_last,
                                     g_wb_prefs.mm_keyboard_nav, g_wb_prefs.mm_highlight_style,
                                     g_wb_prefs.mm_opacity_pct ? g_wb_prefs.mm_opacity_pct : 96);
    } else if (wb_stricmp(opt, "mm_drop_shadow") == 0) {
        g_wb_prefs.mm_drop_shadow = state;
        intuition_set_magicmenu_opts(g_wb_prefs.mm_enabled, g_wb_prefs.mm_sticky, g_wb_prefs.mm_style,
                                     g_wb_prefs.mm_drop_shadow, g_wb_prefs.mm_remember_last,
                                     g_wb_prefs.mm_keyboard_nav, g_wb_prefs.mm_highlight_style,
                                     g_wb_prefs.mm_opacity_pct ? g_wb_prefs.mm_opacity_pct : 96);
    } else if (wb_stricmp(opt, "mm_sticky") == 0) {
        g_wb_prefs.mm_sticky = state;
        intuition_set_magicmenu_opts(g_wb_prefs.mm_enabled, g_wb_prefs.mm_sticky, g_wb_prefs.mm_style,
                                     g_wb_prefs.mm_drop_shadow, g_wb_prefs.mm_remember_last,
                                     g_wb_prefs.mm_keyboard_nav, g_wb_prefs.mm_highlight_style,
                                     g_wb_prefs.mm_opacity_pct ? g_wb_prefs.mm_opacity_pct : 96);
    } else if (wb_stricmp(opt, "mm_remember_last") == 0) {
        g_wb_prefs.mm_remember_last = state;
        intuition_set_magicmenu_opts(g_wb_prefs.mm_enabled, g_wb_prefs.mm_sticky, g_wb_prefs.mm_style,
                                     g_wb_prefs.mm_drop_shadow, g_wb_prefs.mm_remember_last,
                                     g_wb_prefs.mm_keyboard_nav, g_wb_prefs.mm_highlight_style,
                                     g_wb_prefs.mm_opacity_pct ? g_wb_prefs.mm_opacity_pct : 96);
    } else if (wb_stricmp(opt, "mm_keyboard_nav") == 0) {
        g_wb_prefs.mm_keyboard_nav = state;
        intuition_set_magicmenu_opts(g_wb_prefs.mm_enabled, g_wb_prefs.mm_sticky, g_wb_prefs.mm_style,
                                     g_wb_prefs.mm_drop_shadow, g_wb_prefs.mm_remember_last,
                                     g_wb_prefs.mm_keyboard_nav, g_wb_prefs.mm_highlight_style,
                                     g_wb_prefs.mm_opacity_pct ? g_wb_prefs.mm_opacity_pct : 96);
    } else if (wb_stricmp(opt, "icon_font_aa") == 0) {
        g_wb_prefs.icon_font_aa = state;
        intuition_set_font_fx(g_wb_prefs.icon_font_aa, g_wb_prefs.icon_font_shadow,
                              g_wb_prefs.sys_font_aa, g_wb_prefs.sys_font_shadow,
                              g_wb_prefs.menu_font_aa, g_wb_prefs.menu_font_shadow);
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "icon_font_shadow") == 0) {
        g_wb_prefs.icon_font_shadow = state;
        intuition_set_font_fx(g_wb_prefs.icon_font_aa, g_wb_prefs.icon_font_shadow,
                              g_wb_prefs.sys_font_aa, g_wb_prefs.sys_font_shadow,
                              g_wb_prefs.menu_font_aa, g_wb_prefs.menu_font_shadow);
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "sys_font_aa") == 0) {
        g_wb_prefs.sys_font_aa = state;
        intuition_set_font_fx(g_wb_prefs.icon_font_aa, g_wb_prefs.icon_font_shadow,
                              g_wb_prefs.sys_font_aa, g_wb_prefs.sys_font_shadow,
                              g_wb_prefs.menu_font_aa, g_wb_prefs.menu_font_shadow);
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "sys_font_shadow") == 0) {
        g_wb_prefs.sys_font_shadow = state;
        intuition_set_font_fx(g_wb_prefs.icon_font_aa, g_wb_prefs.icon_font_shadow,
                              g_wb_prefs.sys_font_aa, g_wb_prefs.sys_font_shadow,
                              g_wb_prefs.menu_font_aa, g_wb_prefs.menu_font_shadow);
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "menu_font_aa") == 0) {
        g_wb_prefs.menu_font_aa = state;
        intuition_set_font_fx(g_wb_prefs.icon_font_aa, g_wb_prefs.icon_font_shadow,
                              g_wb_prefs.sys_font_aa, g_wb_prefs.sys_font_shadow,
                              g_wb_prefs.menu_font_aa, g_wb_prefs.menu_font_shadow);
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "menu_font_shadow") == 0) {
        g_wb_prefs.menu_font_shadow = state;
        intuition_set_font_fx(g_wb_prefs.icon_font_aa, g_wb_prefs.icon_font_shadow,
                              g_wb_prefs.sys_font_aa, g_wb_prefs.sys_font_shadow,
                              g_wb_prefs.menu_font_aa, g_wb_prefs.menu_font_shadow);
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "opaque_drag") == 0) {
        g_wb_prefs.opaque_drag = state;
    } else if (wb_stricmp(opt, "show_clock_in_bar") == 0) {
        g_wb_prefs.show_clock_in_bar = state;
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "wb_show_pc_vols") == 0) {
        g_wb_prefs.wb_show_pc_vols = state;
        wb_desktop_set_show_pc_vols(state);
    } else if (wb_stricmp(opt, "wb_borderless") == 0) {
        g_wb_prefs.wb_borderless = state;
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "title_gradient") == 0) {
        g_wb_prefs.title_gradient = state;
        intuition_redraw_all();
    } else if (wb_stricmp(opt, "snd_audio_beep") == 0) {
        g_wb_prefs.snd_audio_beep = state;
    } else if (wb_strnicmp(opt, "theme:", 6) == 0 && state) {
        const char *tv = opt + 6;
        int tid = -1;
        if (wb_stricmp(tv, "os32") == 0) tid = 2;
        else if (wb_stricmp(tv, "magicwb") == 0) tid = 1;
        else if (wb_stricmp(tv, "retro13") == 0 || wb_stricmp(tv, "os13") == 0) tid = 0;
        else if (wb_stricmp(tv, "dark") == 0) tid = 4;
        else if (tv[0] >= '0' && tv[0] <= '9') tid = wb_atoi(tv);
        if (tid >= 0) {
            (void)wb_apply_theme_id(tid, TRUE, FALSE);
            wb_desktop_apply_prefs();
        }
    } else if (wb_strnicmp(opt, "iconset:", 8) == 0 && state) {
        wb_strncpy(g_wb_prefs.iconset_slug, opt + 8, sizeof(g_wb_prefs.iconset_slug) - 1);
        wb_pref_save_iconset_pair(FALSE);
        wb_desktop_reload_icons();
    }
}

static struct Menu *wb_build_menu_strip(void) {
    int n = 0;
    for (int m = 0; m < g_wb_menu_cnt && n < WB_MAX_MENUS + WB_MAX_ENTRIES; m++) {
        g_wb_nm[n].nm_Type = NM_TITLE;
        g_wb_nm[n].nm_Pad = 0;
        g_wb_nm[n].nm_Label = (STRPTR)g_wb_menus[m].title;
        g_wb_nm[n].nm_CommKey = NULL;
        g_wb_nm[n].nm_Flags = 0;
        g_wb_nm[n].nm_MutualExclude = 0;
        g_wb_nm[n].nm_UserData = NULL;
        n++;

        /* Track ordinal indices and NM indices for mutual exclusion */
        int item_ord = 0;
        int sub_ord = 0;
        int item_nm[WB_MAX_ENTRIES];
        int item_ent[WB_MAX_ENTRIES];
        int item_ord_arr[WB_MAX_ENTRIES];
        int n_items_in_menu = 0;

        for (int i = 0; i < g_wb_ent_cnt && n < WB_MAX_MENUS + WB_MAX_ENTRIES; i++) {
            wb_menu_ent_t *e = &g_wb_entries[i];
            if (e->menu_idx != m) continue;

            if (e->act_type == WBM_ACT_SYSOPT && (e->kind == WBM_KIND_TOGGLE || e->kind == WBM_KIND_SELECTOR)) {
                int sv = wb_sysopt_get_checked(e->target);
                if (sv >= 0) e->checked = (UBYTE)sv;
            }

            if (e->is_sub) {
                g_wb_nm[n].nm_Type = NM_SUB;
                g_wb_nm[n].nm_Pad = 0;
                g_wb_nm[n].nm_Label = (e->kind == WBM_KIND_SEP) ? NM_BARLABEL : (STRPTR)e->label;
                if (e->kind != WBM_KIND_SEP && e->shortcut) {
                    g_wb_nm_sc[n][0] = e->shortcut;
                    g_wb_nm_sc[n][1] = '\0';
                    g_wb_nm[n].nm_CommKey = (STRPTR)g_wb_nm_sc[n];
                } else {
                    g_wb_nm[n].nm_CommKey = NULL;
                }
                UWORD fl = 0;
                if (e->kind == WBM_KIND_TOGGLE) {
                    fl = CHECKIT | MENUTOGGLE | (e->checked ? CHECKED : 0);
                } else if (e->kind == WBM_KIND_SELECTOR) {
                    fl = CHECKIT | (e->checked ? CHECKED : 0);
                }
                g_wb_nm[n].nm_Flags = fl;
                g_wb_nm[n].nm_MutualExclude = 0;
                g_wb_nm[n].nm_UserData = (APTR)(uintptr_t)(i + 1);
                item_nm[n_items_in_menu] = n;
                item_ent[n_items_in_menu] = i;
                item_ord_arr[n_items_in_menu] = sub_ord++;
                n_items_in_menu++;
                n++;
            } else {
                sub_ord = 0;
                g_wb_nm[n].nm_Type = NM_ITEM;
                g_wb_nm[n].nm_Pad = 0;
                g_wb_nm[n].nm_Label = (e->kind == WBM_KIND_SEP) ? NM_BARLABEL : (STRPTR)e->label;
                if (e->kind != WBM_KIND_SEP && e->shortcut) {
                    g_wb_nm_sc[n][0] = e->shortcut;
                    g_wb_nm_sc[n][1] = '\0';
                    g_wb_nm[n].nm_CommKey = (STRPTR)g_wb_nm_sc[n];
                } else {
                    g_wb_nm[n].nm_CommKey = NULL;
                }
                UWORD fl = 0;
                if (e->kind == WBM_KIND_TOGGLE) {
                    fl = CHECKIT | MENUTOGGLE | (e->checked ? CHECKED : 0);
                } else if (e->kind == WBM_KIND_SELECTOR) {
                    fl = CHECKIT | (e->checked ? CHECKED : 0);
                }
                g_wb_nm[n].nm_Flags = fl;
                g_wb_nm[n].nm_MutualExclude = 0;
                g_wb_nm[n].nm_UserData = (APTR)(uintptr_t)(i + 1);
                item_nm[n_items_in_menu] = n;
                item_ent[n_items_in_menu] = i;
                item_ord_arr[n_items_in_menu] = item_ord++;
                n_items_in_menu++;
                n++;
            }
        }

        /* Auto-compute MutualExclude bitmasks for contiguous selector runs at same level */
        for (int a = 0; a < n_items_in_menu; ) {
            wb_menu_ent_t *ea = &g_wb_entries[item_ent[a]];
            if (ea->kind != WBM_KIND_SELECTOR) { a++; continue; }
            UBYTE lvl = ea->is_sub;
            int b = a;
            ULONG mask = 0;
            while (b < n_items_in_menu) {
                wb_menu_ent_t *eb = &g_wb_entries[item_ent[b]];
                if (eb->is_sub != lvl || eb->kind != WBM_KIND_SELECTOR) break;
                if (item_ord_arr[b] < 32) mask |= (1UL << (ULONG)item_ord_arr[b]);
                b++;
            }
            for (int k = a; k < b; k++) {
                if (item_ord_arr[k] < 32) {
                    g_wb_nm[item_nm[k]].nm_MutualExclude = (LONG)(mask & ~(1UL << (ULONG)item_ord_arr[k]));
                }
            }
            a = b;
        }
    }

    g_wb_nm[n].nm_Type = NM_END;
    g_wb_nm[n].nm_Pad = 0;
    g_wb_nm[n].nm_Label = NULL;
    g_wb_nm[n].nm_CommKey = NULL;
    g_wb_nm[n].nm_Flags = 0;
    g_wb_nm[n].nm_MutualExclude = 0;
    g_wb_nm[n].nm_UserData = NULL;
    return CreateMenusA(g_wb_nm, NULL);
}

void wb_handle_menu_pick(UWORD code);

static void wb_reattach_menus(struct Menu *new_menu) {
    struct Menu *old_menu = g_wb_menu;
    g_wb_menu = new_menu;
    intuition_open_menu_preview(NULL, -1);
    intuition_set_default_menu(new_menu, wb_handle_menu_pick);
    if (g_shell_win) SetMenuStrip(g_shell_win, new_menu);
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i] && g_drawers[i]->win) {
            SetMenuStrip(g_drawers[i]->win, new_menu);
        }
    }
    if (old_menu) FreeMenus(old_menu);
    intuition_redraw_all();
}

int wb_desktop_reload_menus(void) {
    if (!wb_menu_load_from_file(WB_MENU_ENV_CFG)) {
        if (!wb_menu_load_from_file(WB_MENU_ENVARC_CFG)) {
            wb_menu_populate_defaults();
        }
        (void)wb_desktop_export_menus(WB_MENU_ENV_CFG);
    }
    struct Menu *nm = wb_build_menu_strip();
    if (!nm) return -1;
    wb_reattach_menus(nm);
    return g_wb_menu_cnt;
}

int wb_desktop_reset_menus(BOOL save_envarc) {
    wb_menu_populate_defaults();
    (void)wb_desktop_export_menus(WB_MENU_ENV_CFG);
    if (save_envarc) (void)wb_desktop_export_menus(WB_MENU_ENVARC_CFG);
    struct Menu *nm = wb_build_menu_strip();
    if (!nm) return -1;
    wb_reattach_menus(nm);
    wb_desktop_set_status("Workbench menus reset to defaults (8 menus).");
    return g_wb_menu_cnt;
}

int wb_desktop_get_menu_summary(char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    if (!g_wb_menus_loaded) wb_menu_populate_defaults();
    int n = wb_snprintf(out, cap, "MENUS=%d:", g_wb_menu_cnt);
    size_t o = (n > 0 && (size_t)n < cap) ? (size_t)n : 0;
    for (int m = 0; m < g_wb_menu_cnt; m++) {
        int wn = wb_snprintf(out + o, cap - o, "%s%s", (m > 0) ? "," : "", g_wb_menus[m].title);
        if (wn <= 0 || o + (size_t)wn >= cap) break;
        o += (size_t)wn;
    }
    return g_wb_menu_cnt;
}

int wb_desktop_show_menu(int menu_idx) {
    if (!g_wb_menu) return -1;
    intuition_open_menu_preview(g_wb_menu, menu_idx);
    return 0;
}

static int wbm_find_entry(int m_idx, int it_idx, int sub_idx) {
    if (m_idx < 0 || m_idx >= g_wb_menu_cnt || it_idx < 0) return -1;
    int cur_it = -1;
    int cur_sub = -1;
    for (int i = 0; i < g_wb_ent_cnt; i++) {
        const wb_menu_ent_t *e = &g_wb_entries[i];
        if (e->menu_idx != m_idx) continue;
        if (!e->is_sub) {
            cur_it++;
            cur_sub = -1;
            if (cur_it == it_idx && sub_idx < 0) return i;
        } else {
            cur_sub++;
            if (cur_it == it_idx && cur_sub == sub_idx) return i;
        }
    }
    return -1;
}

static void wbm_expand_state(char *dst, size_t cap, const char *src, BOOL state) {
    size_t j = 0;
    if (!cap) return;
    if (!src) { dst[0] = '\0'; return; }
    for (size_t i = 0; src[i] && j + 1 < cap; ) {
        if (wb_strnicmp(src + i, "%STATE%", 7) == 0) {
            dst[j++] = state ? '1' : '0';
            i += 7;
        } else {
            dst[j++] = src[i++];
        }
    }
    dst[j] = '\0';
}

static void wb_empty_trash(void) {
    fs_dirent_t *ents = (fs_dirent_t *)wb_zalloc(sizeof(fs_dirent_t) * 64U);
    int removed = 0;
    if (ents) {
        int n = vfs_readdir("SYS:Trashcan", ents, 64);
        for (int i = 0; i < n; i++) {
            if (wb_strcmp(ents[i].name, ".") == 0 || wb_strcmp(ents[i].name, "..") == 0) continue;
            if (ents[i].is_dir) continue;
            char fp[160];
            wb_snprintf(fp, sizeof(fp), "SYS:Trashcan/%s", ents[i].name);
            if (vfs_unlink(fp) == 0) removed++;
        }
        wb_free(ents);
    }
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i] && wb_stricmp(g_drawers[i]->path, "SYS:Trashcan") == 0) {
            drawer_scan(g_drawers[i]);
        }
    }
    char msg[64];
    wb_snprintf(msg, sizeof(msg), "Trashcan emptied (%d item(s) removed).", removed);
    wb_desktop_set_status(msg);
    intuition_redraw_all();
}

static void wbm_exec_builtin(const char *t, struct Window *aw, drawer_win_t *dw) {
    if (!t || !t[0]) return;
    if (wb_strnicmp(t, "drawer:", 7) == 0) { wb_desktop_open_drawer(t + 7); return; }
    if (wb_strcmp(t, "execute") == 0) { open_execute_dialog(); return; }
    if (wb_strcmp(t, "redraw_all") == 0 || wb_strcmp(t, "update_all") == 0 || wb_strcmp(t, "resetwb") == 0) {
        populate_desktop_icons(); intuition_redraw_all(); return;
    }
    if (wb_strcmp(t, "last_msg") == 0) {
        struct EasyStruct es = { sizeof(es), 0, "Last Message", g_last_msg, "OK" };
        EasyRequestArgs(NULL, &es, NULL, NULL);
        return;
    }
    if (wb_strcmp(t, "about") == 0) { open_about_dialog(); return; }
    if (wb_strcmp(t, "quit") == 0) { g_wb_quit_req = TRUE; return; }
    if (wb_strcmp(t, "win_newdrawer") == 0 && dw) {
        char np[160]; wb_snprintf(np, sizeof(np), "%s/Unnamed", dw->path);
        vfs_mkdir(np); drawer_scan(dw); intuition_redraw_all(); return;
    }
    if (wb_strcmp(t, "win_parent") == 0 && dw) {
        char pp[160]; wb_strncpy(pp, dw->path, 159);
        char *sl = NULL; for (char *p = pp; *p; p++) if (*p == '/') sl = p;
        if (sl) *sl = 0; else { char *cl = wb_strchr(pp, ':'); if (cl) cl[1] = 0; }
        wb_desktop_open_drawer(pp); return;
    }
    if (wb_strcmp(t, "win_close") == 0 && aw) {
        if (aw->OnClose) aw->OnClose(aw); else CloseWindow(aw); return;
    }
    if (wb_strcmp(t, "win_update") == 0 && dw) { drawer_scan(dw); intuition_redraw_all(); return; }
    if (wb_strcmp(t, "win_selectall") == 0 && dw) {
        for (int i = 0; i < dw->item_cnt; i++) dw->items[i].selected = TRUE;
        intuition_redraw_all(); return;
    }
    if (wb_strcmp(t, "win_cleanup") == 0 && dw) { drawer_scan(dw); intuition_redraw_all(); return; }
    if ((wb_strcmp(t, "win_snap_win") == 0 || wb_strcmp(t, "win_snap_all") == 0) && dw) {
        struct DiskObject *dd = GetDiskObjectNew(dw->path);
        if (dd && dd->do_DrawerData) {
            dd->do_DrawerData->dd_NewWindow.LeftEdge = dw->win->LeftEdge;
            dd->do_DrawerData->dd_NewWindow.TopEdge = dw->win->TopEdge;
            dd->do_DrawerData->dd_NewWindow.Width = dw->win->Width;
            dd->do_DrawerData->dd_NewWindow.Height = dw->win->Height;
            dd->do_DrawerData->dd_Flags = dw->show_all ? DDFLAGS_SHOWALL : DDFLAGS_SHOWICONS;
            PutDiskObject(dw->path, dd);
            wb_desktop_set_status("Drawer snapshot saved.");
        }
        if (dd) FreeDiskObject(dd);
        return;
    }
    if (wb_strcmp(t, "win_show_icons") == 0 && dw) { dw->show_all = FALSE; drawer_scan(dw); intuition_redraw_all(); return; }
    if (wb_strcmp(t, "win_show_all") == 0 && dw)   { dw->show_all = TRUE;  drawer_scan(dw); intuition_redraw_all(); return; }
    if (wb_strcmp(t, "win_view_icon") == 0 && dw)  { dw->view_mode = 0; drawer_scan(dw); intuition_redraw_all(); return; }
    if (wb_strcmp(t, "win_view_name") == 0 && dw)  { dw->view_mode = 1; drawer_sort_items(dw); intuition_redraw_all(); return; }
    if (wb_strcmp(t, "win_view_date") == 0 && dw)  { dw->view_mode = 2; drawer_sort_items(dw); intuition_redraw_all(); return; }
    if (wb_strcmp(t, "win_view_size") == 0 && dw)  { dw->view_mode = 3; drawer_sort_items(dw); intuition_redraw_all(); return; }
    if (wb_strnicmp(t, "icon_", 5) == 0) {
        const char *sel_path = NULL; BOOL sel_dir = FALSE;
        WORD sel_x = 0, sel_y = 0;
        if (dw) {
            for (int i = 0; i < dw->item_cnt; i++) {
                if (dw->items[i].selected) {
                    sel_path = dw->items[i].fullpath; sel_dir = dw->items[i].is_dir;
                    sel_x = dw->items[i].x; sel_y = dw->items[i].y; break;
                }
            }
        } else {
            for (int i = 0; i < g_desk_cnt; i++) {
                if (g_desk_icons[i].selected) {
                    sel_path = g_desk_icons[i].path;
                    sel_dir = (g_desk_icons[i].wb_type == WBDISK || g_desk_icons[i].wb_type == WBDRAWER);
                    sel_x = g_desk_icons[i].x; sel_y = g_desk_icons[i].y; break;
                }
            }
        }
        if (sel_path) {
            if (wb_strcmp(t, "icon_open") == 0) {
                if (sel_dir) wb_desktop_open_drawer(sel_path); else wb_desktop_open_file(sel_path);
            } else if (wb_strcmp(t, "icon_info") == 0) {
                open_icon_info_dialog(sel_path);
            } else if (wb_strcmp(t, "icon_snap") == 0) {
                struct DiskObject *dob = GetDiskObjectNew(sel_path);
                if (dob) {
                    dob->do_CurrentX = sel_x; dob->do_CurrentY = sel_y;
                    PutDiskObject(sel_path, dob); FreeDiskObject(dob);
                    wb_desktop_set_status("Icon position snapshotted to .info.");
                }
            } else if (wb_strcmp(t, "icon_leaveout") == 0) {
                UBYTE *bd = NULL; ULONG bd_len = 0; BOOL exists = FALSE;
                (void)wb_file_read_all("SYS:.backdrop", &bd, &bd_len);
                if (bd && wb_strstr((const char *)bd, sel_path)) exists = TRUE;
                if (!exists) {
                    char outbuf[2048]; size_t cur = 0;
                    if (bd && bd_len > 0) {
                        cur = bd_len < sizeof(outbuf) - 160 ? bd_len : sizeof(outbuf) - 160;
                        wb_memcpy(outbuf, bd, cur);
                        if (cur > 0 && outbuf[cur - 1] != '\n') outbuf[cur++] = '\n';
                    }
                    int wn = wb_snprintf(outbuf + cur, sizeof(outbuf) - cur, "%s\n", sel_path);
                    if (wn > 0) (void)vfs_write_all("SYS:.backdrop", outbuf, (uint32_t)(cur + (size_t)wn));
                }
                if (bd) wb_free(bd);
                populate_desktop_icons(); intuition_redraw_all();
                wb_desktop_set_status("Icon left out on AmI x64 v0.7.");
            } else if (wb_strcmp(t, "icon_putaway") == 0) {
                UBYTE *bd = NULL; ULONG bd_len = 0;
                if (wb_file_read_all("SYS:.backdrop", &bd, &bd_len) == 0 && bd) {
                    char outbuf[2048]; size_t o = 0; char *s = (char *)bd;
                    while (*s) {
                        while (*s == '\r' || *s == '\n') s++;
                        if (!*s) break;
                        char line[128]; size_t k = 0;
                        while (*s && *s != '\r' && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
                        line[k] = '\0';
                        if (wb_stricmp(line, sel_path) != 0 && o + k + 2 < sizeof(outbuf)) {
                            wb_memcpy(outbuf + o, line, k); o += k; outbuf[o++] = '\n';
                        }
                    }
                    (void)vfs_write_all("SYS:.backdrop", outbuf, (uint32_t)o);
                    wb_free(bd);
                }
                populate_desktop_icons(); intuition_redraw_all();
                wb_desktop_set_status("Icon put away from AmI x64 v0.7.");
            } else if (wb_strcmp(t, "icon_eject") == 0) {
                wb_desktop_eject_drive(sel_path);
            }
        }
        return;
    }
    if (wb_strcmp(t, "empty_trash") == 0) { wb_empty_trash(); return; }
    if (wb_strcmp(t, "shell") == 0) { wb_shell_open(); return; }
    if (wb_strcmp(t, "clock") == 0) { wb_app_clock(); return; }
    if (wb_strcmp(t, "calculator") == 0) { wb_app_calculator(); return; }
    if (wb_strcmp(t, "multiview") == 0) { wb_app_multiview(NULL); return; }
    if (wb_strcmp(t, "textedit") == 0) { wb_app_textedit("SYS:Samples/readme.txt"); return; }
    if (wb_strcmp(t, "bp7ide") == 0) { wb_app_bp7ide(NULL); return; }
    if (wb_strcmp(t, "fontviewer") == 0) { wb_app_fontviewer(); return; }
    if (wb_strcmp(t, "exchange") == 0) { wb_app_exchange(); return; }
    if (wb_strcmp(t, "prefs_font") == 0) { wb_app_prefs_font(); return; }
    if (wb_strcmp(t, "prefs_palette") == 0) { wb_app_prefs_palette(); return; }
    if (wb_strcmp(t, "printfiles") == 0) { wb_app_printfiles(NULL); return; }
    if (wb_strcmp(t, "prefs_printer") == 0) { wb_app_prefs_printer(); return; }
    if (wb_strcmp(t, "print_preview") == 0) { wb_app_print_preview(NULL, NULL, NULL, 0, 0); return; }
    if (wb_strcmp(t, "prefs_midi") == 0) { wb_app_prefs_midi(); return; }
    if (wb_strcmp(t, "scanner") == 0) { wb_app_scanner(); return; }
    if (wb_strcmp(t, "prefs_scanner") == 0) { wb_app_prefs_scanner(); return; }
    if (wb_strcmp(t, "prefs_mui") == 0) { wb_app_prefs_mui(); return; }
    if (wb_strcmp(t, "mui_psi") == 0) { wb_app_mui_psi(); return; }
    if (wb_strcmp(t, "prefs_memory") == 0) { wb_app_prefs_memory(); return; }
    if (wb_strcmp(t, "showconfig") == 0) { wb_app_showconfig(); return; }
    if (wb_strcmp(t, "prefs_screenmode") == 0) { wb_app_prefs_screenmode(); return; }
    if (wb_strcmp(t, "prefs_overscan") == 0) { wb_app_prefs_overscan(); return; }
    if (wb_strcmp(t, "keyshow") == 0) { wb_app_keyshow(); return; }
    if (wb_strcmp(t, "colors") == 0) { wb_app_colors(); return; }
    if (wb_strcmp(t, "find") == 0) { wb_app_find(); return; }
    if (wb_strcmp(t, "amigamarkdown") == 0) { wb_app_amigamarkdown(NULL); return; }
    if (wb_strcmp(t, "amigajson") == 0) { wb_app_amigajson(NULL); return; }
    if (wb_strcmp(t, "amigapdf") == 0) { wb_app_amigapdf(NULL); return; }
    if (wb_strcmp(t, "prefs_themes") == 0) { wb_app_prefs_themes(); return; }
    if (wb_strcmp(t, "prefs_iconsets") == 0) { wb_app_prefs_iconsets(); return; }
    if (wb_strcmp(t, "iconedit") == 0) { wb_app_iconedit(NULL); return; }
    if (wb_strcmp(t, "hdtoolbox") == 0) { wb_app_hdtoolbox_tab(HDTB_TAB_PARTITION); return; }
    if (wb_strcmp(t, "hdinstall_upgrade") == 0) { wb_app_hdtoolbox_tab(HDTB_TAB_INSTALL); return; }
    if (wb_strcmp(t, "prefs_menu") == 0) { wb_app_prefs_menu(); return; }
    if (wb_strcmp(t, "wbmenuprefs") == 0) { wb_app_wbmenuprefs(NULL); return; }
    if (wb_strcmp(t, "prefs_usb") == 0) { wb_app_prefs_usb(); return; }
    if (wb_strcmp(t, "taskmanager") == 0) { wb_app_taskmanager(); return; }
    if (wb_strcmp(t, "prefs_devicesetup") == 0) { wb_app_prefs_devicesetup(); return; }
    if (wb_strcmp(t, "prefs_bluetooth") == 0) { wb_app_prefs_bluetooth(); return; }
    if (wb_strcmp(t, "prefs_joypad") == 0) { wb_app_prefs_joypad(); return; }
    if (wb_strcmp(t, "prefs_x86apps") == 0) { wb_app_prefs_x86apps(); return; }
    if (wb_strcmp(t, "prefs_internet") == 0) { wb_app_prefs_internet(); return; }
    if (wb_strcmp(t, "prefs_mesa3d") == 0) { wb_app_prefs_mesa3d(); return; }
    if (wb_strcmp(t, "xaix_start") == 0) { (void)posix_spawn_async("/usr/bin/XaiX", ""); return; }
    if (wb_strcmp(t, "aixwayland_start") == 0) { (void)posix_spawn_async("/usr/bin/aixwayland", ""); return; }
    if (wb_strcmp(t, "mesa3ddemo") == 0) { wb_app_mesa3ddemo(NULL); return; }
    if (wb_strcmp(t, "aixasm") == 0) { wb_app_aixasm(NULL); return; }
    if (wb_strcmp(t, "aipyide") == 0) { wb_app_aipyide(NULL); return; }
    if (wb_strcmp(t, "airustide") == 0) { wb_app_airustide(NULL); return; }
    if (wb_strcmp(t, "amigaweb") == 0) { wb_app_amigaweb(NULL); return; }
    if (wb_strcmp(t, "amigawebirc") == 0) { wb_app_amigawebirc(NULL); return; }
    if (wb_strcmp(t, "amitelnet") == 0) { wb_app_amitelnet(NULL); return; }
    if (wb_strcmp(t, "amigaftp60") == 0) { wb_app_amigaftp60(NULL); return; }
    if (wb_strcmp(t, "amiwork") == 0) { wb_app_amiwork(NULL); return; }
    if (wb_strcmp(t, "prefs_gdrive") == 0) { wb_app_prefs_gdrive(); return; }
    if (wb_strcmp(t, "prefs_downloads") == 0) { wb_app_prefs_downloads(); return; }
    if (wb_strcmp(t, "prefs_network") == 0) { wb_app_prefs_network(); return; }
    if (wb_strcmp(t, "prefs_shares") == 0) { wb_app_prefs_shares(); return; }
    if (wb_strcmp(t, "arexx_exec") == 0) { open_arexx_dialog(); return; }
    if (wb_strcmp(t, "arexx_guide") == 0) { wb_app_amigaguide("SYS:Locale/Help/english/ARexx.guide"); return; }
    if (wb_strcmp(t, "aixhelp") == 0) { wb_app_aixhelp(NULL); return; }
    if (wb_strcmp(t, "help_rom") == 0) { wb_app_aixhelp("--manual rom-shell"); return; }
    if (wb_strcmp(t, "help_desktop") == 0) { wb_app_aixhelp("--manual desktop-themes"); return; }
    if (wb_strcmp(t, "help_compilers") == 0) { wb_app_aixhelp("--manual aixdev-conv"); return; }
    if (wb_strcmp(t, "help_libs") == 0) { wb_app_aixhelp("--manual custom-libs"); return; }
    if (wb_strcmp(t, "boingball") == 0) { wb_app_boingball(NULL); return; }
    if (wb_strcmp(t, "bobsdemo") == 0) { wb_app_bobsdemo(NULL); return; }
    if (wb_strcmp(t, "pascalsprites") == 0) { wb_app_pascalsprites(NULL); return; }
}

static void wbm_sync_menu_item_flag(int m_idx, int it_idx, int sub_idx, BOOL checked) {
    if (!g_wb_menu) return;
    UWORD code = FULLMENUNUM(m_idx, it_idx, sub_idx >= 0 ? sub_idx : NOSUB);
    struct MenuItem *mi = ItemAddress(g_wb_menu, code);
    if (!mi) return;
    if (checked) mi->Flags |= CHECKED;
    else mi->Flags &= (UWORD)~CHECKED;
}

static void wbm_sync_selector_group(int ent_idx) {
    const wb_menu_ent_t *target = &g_wb_entries[ent_idx];
    UBYTE m_idx = target->menu_idx;
    UBYTE lvl = target->is_sub;
    int start = ent_idx, end = ent_idx;
    while (start > 0 && g_wb_entries[start - 1].menu_idx == m_idx &&
           g_wb_entries[start - 1].is_sub == lvl &&
           g_wb_entries[start - 1].kind == WBM_KIND_SELECTOR) start--;
    while (end + 1 < g_wb_ent_cnt && g_wb_entries[end + 1].menu_idx == m_idx &&
           g_wb_entries[end + 1].is_sub == lvl &&
           g_wb_entries[end + 1].kind == WBM_KIND_SELECTOR) end++;
    for (int k = start; k <= end; k++) {
        g_wb_entries[k].checked = (k == ent_idx) ? 1U : 0U;
    }
    /* Sync Intuition flags across menu */
    int cur_it = -1, cur_sub = -1;
    for (int i = 0; i < g_wb_ent_cnt; i++) {
        const wb_menu_ent_t *e = &g_wb_entries[i];
        if (e->menu_idx != m_idx) continue;
        if (!e->is_sub) { cur_it++; cur_sub = -1; }
        else { cur_sub++; }
        if (i >= start && i <= end) {
            wbm_sync_menu_item_flag(m_idx, cur_it, e->is_sub ? cur_sub : -1, (i == ent_idx));
        }
    }
}

static void wbm_dispatch_entry(int ent_idx, int m_idx, int it_idx, int sub_idx, BOOL from_arx) {
    if (ent_idx < 0 || ent_idx >= g_wb_ent_cnt) return;
    wb_menu_ent_t *e = &g_wb_entries[ent_idx];
    if (e->kind == WBM_KIND_SEP) return;
    struct Window *aw = intuition_active_window();
    drawer_win_t *dw = find_drawer_by_win(aw);

    BOOL new_state = e->checked ? TRUE : FALSE;
    if (e->kind == WBM_KIND_TOGGLE) {
        if (from_arx) {
            new_state = !e->checked;
        } else {
            /* Intuition finish_menu_pick already XORed CHECKED on MenuItem */
            struct MenuItem *mi = g_wb_menu ? ItemAddress(g_wb_menu, FULLMENUNUM(m_idx, it_idx, sub_idx >= 0 ? sub_idx : NOSUB)) : NULL;
            new_state = mi ? ((mi->Flags & CHECKED) != 0) : !e->checked;
        }
        e->checked = new_state ? 1U : 0U;
        wbm_sync_menu_item_flag(m_idx, it_idx, sub_idx, new_state);
        (void)vfs_write_all("ENV:WBMENU_STATE", new_state ? "1" : "0", 1);
    } else if (e->kind == WBM_KIND_SELECTOR) {
        new_state = TRUE;
        wbm_sync_selector_group(ent_idx);
        (void)vfs_write_all("ENV:WBMENU_STATE", "1", 1);
    }

    if (e->act_type == WBM_ACT_BUILTIN) {
        wbm_exec_builtin(e->target, aw, dw);
    } else if (e->act_type == WBM_ACT_SYSOPT) {
        wb_sysopt_apply(e->target, new_state);
    } else if (e->act_type == WBM_ACT_APP) {
        if (e->target[0]) {
            char ex[128];
            wbm_expand_state(ex, sizeof(ex), e->target, new_state);
            char app[64];
            size_t ai = 0;
            const char *p = ex;
            while (*p == ' ') p++;
            while (*p && *p != ' ' && ai + 1 < sizeof(app)) app[ai++] = *p++;
            app[ai] = '\0';
            while (*p == ' ') p++;
            if (app[0] == '/' || wb_strchr(app, ':')) {
                wb_desktop_spawn_app(app, *p ? p : "");
            } else {
                wb_launch_named_app(app, *p ? p : NULL);
            }
        }
    } else if (e->act_type == WBM_ACT_CMD) {
        if (e->target[0]) {
            char ex[160];
            wbm_expand_state(ex, sizeof(ex), e->target, new_state);
            wb_desktop_run_command(ex);
        }
    } else if (e->act_type == WBM_ACT_REXX) {
        if (e->target[0]) {
            char ex[160], cmd[176];
            wbm_expand_state(ex, sizeof(ex), e->target, new_state);
            if (wb_strnicmp(ex, "RX ", 3) == 0) wb_desktop_run_command(ex);
            else { wb_snprintf(cmd, sizeof(cmd), "RX %s", ex); wb_desktop_run_command(cmd); }
        }
    }
    if (e->kind == WBM_KIND_TOGGLE || e->kind == WBM_KIND_SELECTOR) {
        (void)wb_desktop_export_menus(WB_MENU_ENV_CFG);
    }
}

void wb_handle_menu_pick(UWORD code) {
    if (code == MENUNULL) return;
    int m = (int)MENUNUM(code), it = (int)ITEMNUM(code), sub = (int)SUBNUM(code);
    int ent_idx = wbm_find_entry(m, it, (sub == NOSUB) ? -1 : sub);
    if (ent_idx >= 0) wbm_dispatch_entry(ent_idx, m, it, (sub == NOSUB) ? -1 : sub, FALSE);
}

int wb_desktop_trigger_menu(int menu_idx, int item_idx, int sub_idx) {
    if (!g_wb_menus_loaded) wb_menu_populate_defaults();
    int ent_idx = wbm_find_entry(menu_idx, item_idx, sub_idx);
    if (ent_idx < 0) return -1;
    wbm_dispatch_entry(ent_idx, menu_idx, item_idx, sub_idx, TRUE);
    return 0;
}

typedef struct wbs_entry {
    char name[48];
    int  pri;
    BOOL popup;
    BOOL has_cx_pri;
    int  cx_pri;
    char popkey[48];
} wbs_entry_t;

static void wb_run_wbstartup(void) {
    fs_dirent_t *ents = (fs_dirent_t *)wb_zalloc(sizeof(fs_dirent_t) * 32U);
    wbs_entry_t *items = (wbs_entry_t *)wb_zalloc(sizeof(wbs_entry_t) * 32U);
    if (!ents || !items) {
        if (ents) wb_free(ents);
        if (items) wb_free(items);
        return;
    }
    int n = vfs_readdir("SYS:WBStartup", ents, 32);
    int cnt = 0;
    for (int i = 0; i < n && cnt < 32; i++) {
        if (ents[i].is_dir) continue;
        if (wb_strcmp(ents[i].name, ".") == 0 || wb_strcmp(ents[i].name, "..") == 0) continue;
        size_t nl = wb_strlen(ents[i].name);
        if (nl > 5 && wb_stricmp(ents[i].name + nl - 5, ".info") == 0) continue;
        char fp[160];
        wb_snprintf(fp, sizeof(fp), "SYS:WBStartup/%s", ents[i].name);
        wbs_entry_t *e = &items[cnt++];
        wb_strncpy(e->name, ents[i].name, 47);
        e->pri = 0;
        e->popup = FALSE;
        e->has_cx_pri = FALSE;
        e->cx_pri = 0;
        e->popkey[0] = '\0';
        struct DiskObject *dob = GetDiskObject(fp);
        if (dob) {
            for (int k = 0; k < dob->do_ToolTypeCount; k++) {
                const char *tt = dob->do_ToolTypes ? dob->do_ToolTypes[k] : NULL;
                if (!tt) continue;
                if (wb_strnicmp(tt, "STARTPRI=", 9) == 0) e->pri = wb_atoi(tt + 9);
                else if (wb_strnicmp(tt, "CX_PRIORITY=", 12) == 0) {
                    e->has_cx_pri = TRUE;
                    e->cx_pri = wb_atoi(tt + 12);
                } else if (wb_strnicmp(tt, "CX_POPKEY=", 10) == 0) {
                    wb_strncpy(e->popkey, tt + 10, sizeof(e->popkey) - 1);
                    e->popkey[sizeof(e->popkey) - 1] = '\0';
                } else if (wb_strnicmp(tt, "CX_POPUP=", 9) == 0) {
                    if (wb_stricmp(tt + 9, "YES") == 0 || wb_stricmp(tt + 9, "TRUE") == 0) e->popup = TRUE;
                }
            }
            FreeDiskObject(dob);
        }
    }
    for (int i = 0; i < cnt - 1; i++) {
        for (int j = i + 1; j < cnt; j++) {
            if (items[j].pri > items[i].pri) {
                wbs_entry_t tmp = items[i]; items[i] = items[j]; items[j] = tmp;
            }
        }
    }
    for (int i = 0; i < cnt; i++) {
        char fp[160];
        wb_snprintf(fp, sizeof(fp), "SYS:WBStartup/%s", items[i].name);
        UBYTE magic[4]; uint32_t got = 0;
        if (vfs_read_at(fp, 0, magic, 4, &got) == 0 && got == 4 &&
            magic[0] == 0 && magic[1] == 0 && magic[2] == 0x03 && magic[3] == 0xF3) {
            extern int hunk_amiga_exec_wb(const char *path, const char *arg_path_opt);
            (void)hunk_amiga_exec_wb(fp, NULL);
        } else {
            if (items[i].has_cx_pri || items[i].popkey[0]) {
                wb_cx_set_broker_opts(items[i].name, items[i].has_cx_pri ? items[i].cx_pri : 999,
                                      items[i].popkey[0] ? items[i].popkey : NULL);
            }
            cx_broker_command(items[i].name, CXCMD_ENABLE);
            if (items[i].popup) cx_broker_command(items[i].name, CXCMD_APPEAR);
        }
    }
    wb_free(items);
    wb_free(ents);
}

/* ==================== AmI x64 Launch Splash & Whoosh Dissolve ==================== */
#ifdef PFS3_FREESTANDING
static float splash_sin01(float u) {
    /* Bhaskara I approximation for sin(pi * u), u in [0, 1] (<0.17% err) */
    if (u <= 0.0f || u >= 1.0f) return 0.0f;
    float p = 4.0f * u * (1.0f - u);
    return (4.0f * p) / (5.0f - p);
}

static float splash_sin_turn(float turn) {
    /* sin(2*pi*turn) via Bhaskara I, zero libm dependency */
    turn = turn - (float)((int)turn);
    if (turn < 0.0f) turn += 1.0f;
    if (turn < 0.5f) return splash_sin01(turn * 2.0f);
    return -splash_sin01((turn - 0.5f) * 2.0f);
}

static void splash_ser_puts(const char *s) {
    while (s && *s) kcon_serial_putc_raw(*s++);
}

static void splash_play_pcm_stereo16(const UBYTE *pcm, ULONG bytes, ULONG sr) {
    if (!pcm || bytes < 4U) return;
    if (sr < 8000U || sr > 48000U) sr = 22050U;
    pv_w32(KPV_AUD_BASE + 0x04, sr);
    pv_w32(KPV_AUD_BASE + 0x08, (2U << 8) | 16U); /* stereo 16-bit LE */
    pv_w32(KPV_AUD_BASE + 0x00, 1); /* open */
    pv_w32(KPV_AUD_BASE + 0x0C, k68_pv_buf_to_pa(pcm));
    pv_w32(KPV_AUD_BASE + 0x10, bytes);
    pv_w32(KPV_AUD_BASE + 0x00, 2); /* write_pcm (async DMA) */
    pv_w32(KPV_AUD_BASE + 0x00, 3); /* close */
}

static UBYTE *splash_load_whoosh_wav(ULONG *out_bytes, ULONG *out_rate, ULONG *out_alloc_sz) {
    *out_bytes = 0; *out_rate = 22050U; *out_alloc_sz = 0;
    fs_stat_t st;
    const char *path = "SYS:Prefs/Presets/amix64_whoosh.wav";
    if (vfs_stat(path, &st) != 0) {
        path = "/sys/Prefs/Presets/amix64_whoosh.wav";
        if (vfs_stat(path, &st) != 0) return NULL;
    }
    if (st.size <= 44U || st.size > 512U * 1024U) return NULL;
    ULONG sz = (ULONG)st.size;
    UBYTE *buf = (UBYTE *)exec_alloc_mem(sz, MEMF_ANY);
    if (!buf) return NULL;
    uint32_t got = 0;
    if (vfs_read_all(path, buf, sz, &got) != 0 || got <= 44U ||
        buf[0] != 'R' || buf[1] != 'I' || buf[2] != 'F' || buf[3] != 'F') {
        exec_free_mem(buf, sz);
        return NULL;
    }
    ULONG sr = (ULONG)buf[24] | ((ULONG)buf[25] << 8) | ((ULONG)buf[26] << 16) | ((ULONG)buf[27] << 24);
    ULONG data_sz = (ULONG)buf[40] | ((ULONG)buf[41] << 8) | ((ULONG)buf[42] << 16) | ((ULONG)buf[43] << 24);
    if (44U + data_sz > got) data_sz = got - 44U;
    *out_bytes = data_sz;
    *out_rate = (sr >= 8000U && sr <= 48000U) ? sr : 22050U;
    *out_alloc_sz = sz;
    return buf;
}

static void wb_play_whoosh_sfx(const UBYTE *preloaded_wav, ULONG wav_bytes, ULONG wav_rate) {
    if (g_tray_muted) return;
    if (preloaded_wav && wav_bytes >= 4U) {
        splash_play_pcm_stereo16(preloaded_wav + 44, wav_bytes, wav_rate);
        return;
    }
    const ULONG sr = 22050U;
    const ULONG frames = 17200U; /* ~0.78 s stereo */
    const ULONG bytes = frames * 4U;
    UBYTE *pcm = (UBYTE *)exec_alloc_mem(bytes, MEMF_ANY);
    if (!pcm) return;

    ULONG rng = 0x5A17C3D1U;
    float lp_l = 0.0f, bp_l = 0.0f, lp_r = 0.0f, bp_r = 0.0f;
    float phase = 0.0f;
    const float q = 0.42f;
    const float inv_n = 1.0f / (float)(frames - 1U);

    for (ULONG i = 0; i < frames; i++) {
        float t = (float)i * inv_n;
        float s_env = splash_sin01(t);
        float env = s_env * (0.45f + 0.55f * s_env) * (1.0f - 0.14f * t);
        float sw = splash_sin01(t * (0.82f + 0.18f * t));
        float fc = 180.0f + 2420.0f * sw * (0.65f + 0.35f * sw);
        float fn = fc / (float)sr;
        if (fn > 0.35f) fn = 0.35f;
        float f = 6.283185f * fn;
        if (f > 1.35f) f = 1.35f;

        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        float nl = ((float)(rng & 0xFFFFU) / 32768.0f) - 1.0f;
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        float nr = ((float)(rng & 0xFFFFU) / 32768.0f) - 1.0f;

        float hp_l = nl - lp_l - q * bp_l;
        bp_l += f * hp_l;
        lp_l += f * bp_l;
        float hp_r = nr - lp_r - q * bp_r;
        bp_r += f * hp_r;
        lp_r += f * bp_r;

        phase += (240.0f + 760.0f * sw) / (float)sr;
        if (phase >= 1.0f) phase -= 1.0f;
        float shimmer = 0.14f * splash_sin_turn(phase) * sw * sw;

        float pan = 0.25f + 0.50f * t;
        float pan_l = (1.0f - 0.55f * pan) * 1.05f;
        float pan_r = (0.45f + 0.55f * pan) * 1.05f;

        float sl = (bp_l * 0.85f + lp_l * 0.22f + shimmer) * env * pan_l;
        float sr_s = (bp_r * 0.85f + lp_r * 0.22f + shimmer) * env * pan_r;
        if (sl > 1.0f) sl = 1.0f; else if (sl < -1.0f) sl = -1.0f;
        if (sr_s > 1.0f) sr_s = 1.0f; else if (sr_s < -1.0f) sr_s = -1.0f;

        int iv_l = (int)(sl * 24000.0f);
        int iv_r = (int)(sr_s * 24000.0f);
        ULONG off = i * 4U;
        pcm[off]      = (UBYTE)(iv_l & 0xFF);
        pcm[off + 1U] = (UBYTE)((iv_l >> 8) & 0xFF);
        pcm[off + 2U] = (UBYTE)(iv_r & 0xFF);
        pcm[off + 3U] = (UBYTE)((iv_r >> 8) & 0xFF);
    }

    splash_play_pcm_stereo16(pcm, bytes, sr);
    exec_free_mem(pcm, bytes);
}

static inline ULONG splash_be32(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}

static void splash_blend_px(ULONG *dst, ULONG src, ULONG alpha255) {
    if (alpha255 == 0U) return;
    if (alpha255 >= 255U) { *dst = 0xFF000000U | (src & 0x00FFFFFFU); return; }
    ULONG d = *dst;
    ULONG inv = 255U - alpha255;
    ULONG r = (((src >> 16) & 0xFFU) * alpha255 + ((d >> 16) & 0xFFU) * inv) >> 8;
    ULONG g = (((src >> 8)  & 0xFFU) * alpha255 + ((d >> 8)  & 0xFFU) * inv) >> 8;
    ULONG b = ((src & 0xFFU)         * alpha255 + (d & 0xFFU)         * inv) >> 8;
    *dst = 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void splash_draw_pill(struct Screen *scr, LONG cx, LONG y, const char *txt, ULONG opacity) {
    if (!scr || !txt || opacity == 0U) return;
    struct BitMap *bm = gfx_get_screen_bm();
    if (!bm || !bm->bm_ARGB) return;
    LONG sw = (LONG)bm->bm_Width, sh = (LONG)bm->bm_Height;
    LONG len = (LONG)wb_strlen(txt);
    LONG tw = (LONG)TextLength(&scr->RastPort, txt, (ULONG)len);
    if (tw < len * 6) tw = len * 7;
    LONG bl = (scr->RastPort.Font && scr->RastPort.Font->tf_Baseline > 0)
                  ? (LONG)scr->RastPort.Font->tf_Baseline : 10;
    LONG pw = tw + 36;
    LONG ph = bl + 16;
    if (ph < 26) ph = 26;
    LONG px = cx - pw / 2;
    LONG py = y;
    if (px < 4) px = 4;
    if (py + ph >= sh - 4) py = sh - ph - 4;
    if (px + pw > sw - 4) pw = sw - 4 - px;
    ULONG bg_a = (188U * opacity) >> 8;
    ULONG bd_a = (220U * opacity) >> 8;
    for (LONG r = 0; r < ph; r++) {
        LONG yy = py + r;
        if (yy < 0 || yy >= sh) continue;
        LONG inset = (r == 0 || r == ph - 1) ? 6 : ((r == 1 || r == ph - 2) ? 3 : ((r == 2 || r == ph - 3) ? 1 : 0));
        for (LONG c = inset; c < pw - inset; c++) {
            LONG xx = px + c;
            if (xx < 0 || xx >= sw) continue;
            BOOL border = (r == 0 || r == ph - 1 || c == inset || c == pw - inset - 1);
            splash_blend_px(&bm->bm_ARGB[yy * (LONG)bm->bm_Stride + xx],
                            border ? 0xFF6BA8FFU : 0xFF0E1B33U,
                            border ? bd_a : bg_a);
        }
    }
    if (opacity >= 96U) {
        LONG text_x = px + (pw - tw) / 2;
        LONG text_y = py + (ph + bl) / 2 - 1;
        gfx_draw_text_argb(&scr->RastPort, text_x, text_y, txt, -1, 0xFFFFFFFFU, 0, FALSE);
    }
}

static void splash_composite(ULONG *fb, LONG sw, LONG sh, LONG stride,
                             const ULONG *logo, LONG lw, LONG lh,
                             LONG dx, LONG dy, ULONG fade255, int drift_y, BOOL use_bayer) {
    static const UBYTE bayer4[16] = {
         0,  8,  2, 10,
        12,  4, 14,  6,
         3, 11,  1,  9,
        15,  7, 13,  5
    };
    const LONG sh_ox = 5, sh_oy = 6;
    LONG y0 = dy - drift_y;
    if (!use_bayer && fade255 > 32U) {
        ULONG sh_fade = (fade255 * 105U) >> 8;
        for (LONG r = 0; r < lh; r++) {
            LONG sy = y0 + r + sh_oy;
            if (sy < 0 || sy >= sh) continue;
            ULONG *drow = fb + sy * stride;
            const ULONG *srow = logo + r * lw;
            for (LONG c = 0; c < lw; c++) {
                LONG sx = dx + c + sh_ox;
                if (sx < 0 || sx >= sw) continue;
                ULONG a = (srow[c] >> 24) & 0xFFU;
                if (a < 24U) continue;
                ULONG sa = (a * sh_fade) >> 8;
                splash_blend_px(&drow[sx], 0xFF000000U, sa);
            }
        }
    }
    for (LONG r = 0; r < lh; r++) {
        LONG sy = y0 + r;
        if (sy < 0 || sy >= sh) continue;
        ULONG *drow = fb + sy * stride;
        const ULONG *srow = logo + r * lw;
        for (LONG c = 0; c < lw; c++) {
            LONG sx = dx + c;
            if (sx < 0 || sx >= sw) continue;
            ULONG spx = srow[c];
            ULONG a = (spx >> 24) & 0xFFU;
            if (a == 0U) continue;
            if (use_bayer) {
                ULONG thr = (ULONG)bayer4[((r & 3) << 2) | (c & 3)] * 16U;
                if (fade255 <= thr) continue;
                if (fade255 < thr + 24U) {
                    ULONG edge = ((fade255 - thr) * 255U) / 24U;
                    a = (a * edge) >> 8;
                }
            }
            ULONG eff_a = (a * fade255) >> 8;
            splash_blend_px(&drow[sx], spx, eff_a);
        }
    }
}

static int wb_show_launch_splash(struct Screen *scr) {
    int first_ser = -1;
    if (!scr) return -1;
    struct BitMap *bm = gfx_get_screen_bm();
    if (!bm || !bm->bm_ARGB) return -1;

    fs_stat_t st_logo;
    const char *logo_path = "SYS:Prefs/Presets/amix64_splash.argb";
    if (vfs_stat(logo_path, &st_logo) != 0) {
        logo_path = "/sys/Prefs/Presets/amix64_splash.argb";
        if (vfs_stat(logo_path, &st_logo) != 0) {
            splash_ser_puts("[SPLASH] missing logo file\n");
            return -1;
        }
    }
    if (st_logo.size < 16U || st_logo.size > (4U * 1024U * 1024U)) return -1;
    uint32_t raw_cap = (uint32_t)st_logo.size;
    uint8_t *raw = (uint8_t *)exec_alloc_mem(raw_cap, MEMF_ANY);
    uint32_t raw_len = 0;
    if (!raw) { splash_ser_puts("[SPLASH] raw alloc fail\n"); return -1; }
    if (vfs_read_all(logo_path, raw, raw_cap, &raw_len) != 0 || raw_len < 16U ||
        raw[0] != 'A' || raw[1] != 'M' || raw[2] != 'I' || raw[3] != 'X') {
        splash_ser_puts("[SPLASH] bad logo header\n");
        exec_free_mem(raw, raw_cap);
        return -1;
    }
    ULONG lw0 = splash_be32(raw + 4);
    ULONG lh0 = splash_be32(raw + 8);
    if (lw0 < 16U || lh0 < 16U || lw0 > 1024U || lh0 > 1024U ||
        raw_len < 16U + lw0 * lh0 * 4U) {
        exec_free_mem(raw, raw_cap);
        return -1;
    }

    LONG sw = (LONG)bm->bm_Width, sh = (LONG)bm->bm_Height;
    LONG stride = (LONG)bm->bm_Stride;
    ULONG *src_logo = (ULONG *)(raw + 16);
    LONG lw = (LONG)lw0, lh = (LONG)lh0;
    ULONG *scaled = NULL;
    ULONG scaled_sz = 0;

    LONG max_w = (sw * 74) / 100;
    LONG max_h = (sh * 62) / 100;
    if (lw > max_w || lh > max_h) {
        LONG nw = lw, nh = lh;
        if (nw > max_w) { nh = (nh * max_w) / nw; nw = max_w; }
        if (nh > max_h) { nw = (nw * max_h) / nh; nh = max_h; }
        if (nw < 32) nw = 32;
        if (nh < 16) nh = 16;
        scaled_sz = (ULONG)((size_t)nw * (size_t)nh * 4U);
        scaled = (ULONG *)exec_alloc_mem(scaled_sz, MEMF_ANY);
        if (scaled) {
            for (LONG r = 0; r < nh; r++) {
                LONG sy = (r * lh) / nh;
                for (LONG c = 0; c < nw; c++) {
                    LONG sx = (c * lw) / nw;
                    scaled[r * nw + c] = src_logo[sy * lw + sx];
                }
            }
            src_logo = scaled;
            lw = nw;
            lh = nh;
        }
    }

    LONG dx = (sw - lw) / 2;
    LONG dy = (sh - lh) / 2 - 12;
    if (dx < 0) dx = 0;
    if (dy < 20) dy = 20;

    LONG bx = dx - 8; if (bx < 0) bx = 0;
    LONG by = dy - 28; if (by < 0) by = 0;
    LONG bx1 = dx + lw + 16; if (bx1 > sw) bx1 = sw;
    LONG by1 = dy + lh + 64; if (by1 > sh) by1 = sh;
    LONG bw = bx1 - bx, bh = by1 - by;
    ULONG bg_sz = (ULONG)((size_t)bw * (size_t)bh * 4U);
    ULONG *bg = (ULONG *)exec_alloc_mem(bg_sz, MEMF_ANY);
    if (!bg) {
        splash_ser_puts("[SPLASH] bg alloc fail\n");
        if (scaled) exec_free_mem(scaled, scaled_sz);
        exec_free_mem(raw, raw_cap);
        return -1;
    }
    for (LONG r = 0; r < bh; r++) {
        wb_memcpy(bg + r * bw, bm->bm_ARGB + (by + r) * stride + bx, (size_t)bw * 4U);
    }

    /* Render centered AmI x64 logo over live Workbench desktop */
    const char *prompt = "Press any key or click mouse to continue";
    LONG pill_y = dy + lh + 18;
    if (pill_y + 28 > sh) pill_y = sh - 30;
    splash_composite(bm->bm_ARGB, sw, sh, stride, src_logo, lw, lh, dx, dy, 255U, 0, FALSE);
    splash_draw_pill(scr, sw / 2, pill_y, prompt, 255U);
    gfx_invalidate_rect(bx, by, bw, bh);
    gfx_present();

    /* Preload stereo whoosh WAV while waiting for key/mouse so dissolve fires instantaneously */
    ULONG wav_bytes = 0, wav_rate = 22050U, wav_alloc = 0;
    UBYTE *wav_buf = splash_load_whoosh_wav(&wav_bytes, &wav_rate, &wav_alloc);

    splash_ser_puts("[SPLASH] READY\n");

    /* Hold centred on screen until mouse button or key press (or serial byte) */
    BOOL dismissed = FALSE;
    while (!dismissed) {
        while (pv_r32(KPV_HID_BASE + 0x00) != 0) {
            ULONG type = pv_r32(KPV_HID_BASE + 0x04);
            (void)pv_r32(KPV_HID_BASE + 0x08);
            (void)pv_r32(KPV_HID_BASE + 0x0C);
            ULONG btns = pv_r32(KPV_HID_BASE + 0x10);
            if (type == 1U) { /* KEY_DOWN */
                dismissed = TRUE;
                break;
            }
            if ((type == 3U || type == 5U) && (btns & 7U) != 0U) { /* Mouse button press */
                dismissed = TRUE;
                break;
            }
        }
        if (dismissed) break;
        int sc = kcon_serial_try_getc();
        if (sc >= 0) {
            first_ser = sc;
            dismissed = TRUE;
            break;
        }
        for (volatile int d = 0; d < 2500; d++) {}
    }

    splash_ser_puts("[SPLASH] DISMISS\n");

    /* Fire async stereo whoosh sound via Intel HDA / AC'97 / Paula */
    wb_play_whoosh_sfx(wav_buf, wav_bytes, wav_rate);

    /* Smooth Bayer + alpha dissolve paced to real time alongside the whoosh (~680 ms) */
    const int n_frames = 8;
    const ULONG total_ms = 680U;
    ULONG t0 = wb_millis();
    for (int f = 1; f < n_frames; f++) {
        ULONG elapsed = wb_millis() - t0;
        ULONG u_num = (elapsed > (ULONG)((f * total_ms) / (ULONG)n_frames))
                          ? (elapsed > total_ms ? total_ms : elapsed)
                          : (ULONG)((f * total_ms) / (ULONG)n_frames);
        float u = (float)u_num / (float)total_ms;
        if (u >= 0.96f) break;
        float rem = (1.0f - u) * (1.0f - u * 0.25f);
        if (rem < 0.0f) rem = 0.0f;
        ULONG fade = (ULONG)(rem * 255.0f);
        int drift = (int)(u * u * 14.0f);

        for (LONG r = 0; r < bh; r++) {
            wb_memcpy(bm->bm_ARGB + (by + r) * stride + bx, bg + r * bw, (size_t)bw * 4U);
        }
        if (fade > 0U) {
            splash_composite(bm->bm_ARGB, sw, sh, stride, src_logo, lw, lh, dx, dy, fade, drift, TRUE);
            if (u < 0.30f) {
                ULONG pf = (ULONG)((1.0f - u / 0.30f) * 255.0f);
                splash_draw_pill(scr, sw / 2, pill_y + drift / 2, prompt, pf);
            }
        }
        gfx_invalidate_rect(bx, by, bw, bh);
        gfx_present();

        ULONG target_ms = t0 + (ULONG)((f * total_ms) / (ULONG)n_frames);
        while ((LONG)(target_ms - wb_millis()) > 0) {
            for (volatile int d = 0; d < 800; d++) {}
        }
    }

    /* Restore clean Workbench background and drain trailing button-up / key-up */
    for (LONG r = 0; r < bh; r++) {
        wb_memcpy(bm->bm_ARGB + (by + r) * stride + bx, bg + r * bw, (size_t)bw * 4U);
    }
    while (pv_r32(KPV_HID_BASE + 0x00) != 0) {
        (void)pv_r32(KPV_HID_BASE + 0x04);
        (void)pv_r32(KPV_HID_BASE + 0x08);
        (void)pv_r32(KPV_HID_BASE + 0x0C);
        (void)pv_r32(KPV_HID_BASE + 0x10);
    }

    if (wav_buf) exec_free_mem(wav_buf, wav_alloc);
    exec_free_mem(bg, bg_sz);
    if (scaled) exec_free_mem(scaled, scaled_sz);
    exec_free_mem(raw, raw_cap);
    splash_ser_puts("[SPLASH] DONE\n");
    return first_ser;
}
#endif

/* ==================== Multi-Threaded Workbench Workers ==================== */
static void wb_mt_enqueue_drawer_scan(drawer_win_t *dw) {
    if (!dw) return;
    int slot = -1;
    for (int i = 0; i < MAX_DRAWERS; i++) {
        if (g_drawers[i] == dw) { slot = i; break; }
    }
    if (slot < 0) return;
#ifdef PFS3_FREESTANDING
    if (g_wb_mt_active && !g_wb_mt_stop) {
        int next = (g_wb_scan_h + 1) % WB_SCAN_Q_SZ;
        if (next != g_wb_scan_t) {
            dw->scanning = TRUE;
            g_wb_scan_q[g_wb_scan_h].dw   = dw;
            g_wb_scan_q[g_wb_scan_h].gen  = dw->gen;
            g_wb_scan_q[g_wb_scan_h].slot = slot;
            g_wb_scan_h = next;
            g_wb_mt_jobs++;
            return;
        }
    }
#endif
    drawer_scan(dw);
}

static BOOL wb_mt_is_lifecycle_cmd(const char *cmd) {
    if (!cmd) return TRUE;
    while (*cmd == ' ' || *cmd == '\t') cmd++;
    char w[16]; size_t i = 0;
    while (cmd[i] && cmd[i] != ' ' && cmd[i] != '\t' && i + 1 < sizeof(w)) { w[i] = cmd[i]; i++; }
    w[i] = '\0';
    if (wb_stricmp(w, "QUIT") == 0 || wb_stricmp(w, "ENDWB") == 0 ||
        wb_stricmp(w, "LOADWB") == 0 || wb_stricmp(w, "REBOOT") == 0 ||
        wb_stricmp(w, "SHUTDOWN") == 0 || wb_stricmp(w, "POWEROFF") == 0) {
        return TRUE;
    }
    return FALSE;
}

static BOOL wb_mt_submit_cmd(const char *cmd, BOOL from_ser) {
#ifdef PFS3_FREESTANDING
    if (!g_wb_mt_active || g_wb_mt_stop || g_wb_cmd_busy || g_wb_cmd_pending) return FALSE;
    if (!cmd || !cmd[0] || wb_mt_is_lifecycle_cmd(cmd)) return FALSE;
    if (!exec_is_root_task()) return FALSE; /* never nest from inside Workbench.Cmd */
    wb_strncpy(g_wb_cmd_line, cmd, sizeof(g_wb_cmd_line) - 1);
    g_wb_cmd_line[sizeof(g_wb_cmd_line) - 1] = '\0';
    g_wb_cmd_from_ser = from_ser;
    g_wb_cmd_done = FALSE;
    g_wb_cmd_need_prompt = FALSE;
    g_wb_cmd_pending = TRUE;
    g_wb_mt_jobs++;
    return TRUE;
#else
    (void)cmd; (void)from_ser;
    return FALSE;
#endif
}

#ifdef PFS3_FREESTANDING
static void wb_worker_thread_fn(void *arg) {
    (void)arg;
    ULONG last_hp_ms = wb_millis();
    while (!g_wb_mt_stop) {
        if (g_wb_scan_t != g_wb_scan_h) {
            wb_scan_req_t req = g_wb_scan_q[g_wb_scan_t];
            g_wb_scan_t = (g_wb_scan_t + 1) % WB_SCAN_Q_SZ;
            if (req.slot >= 0 && req.slot < MAX_DRAWERS &&
                g_drawers[req.slot] == req.dw && req.dw->gen == req.gen) {
                g_wb_mt_scans++;
                drawer_scan(req.dw);
            }
            continue;
        }
        ULONG now = wb_millis();
        if ((ULONG)(now - last_hp_ms) >= 500U) {
            last_hp_ms = now;
            if (vfs_poll_hotplug(false) > 0) {
                g_wb_hotplug_dirty = TRUE;
                g_wb_mt_jobs++;
            }
        }
        (void)exec_yield();
    }
}

static void wb_cmd_thread_fn(void *arg) {
    (void)arg;
    while (!g_wb_mt_stop) {
        if (g_wb_cmd_pending) {
            g_wb_cmd_pending = FALSE;
            g_wb_cmd_busy = TRUE;
            g_wb_mt_cmds++;
            g_last_rc = dos_run_command_line(g_wb_cmd_line);
            g_wb_cmd_busy = FALSE;
            g_wb_cmd_need_prompt = TRUE;
            g_wb_cmd_done = TRUE;
        }
        (void)exec_yield();
    }
}
#endif

static void wb_mt_pump_ui_once(void) {
    intuition_poll_input();
    intuition_process_tick();
    intuition_flush_redraw(FALSE);
    if (g_wb_hotplug_dirty) {
        g_wb_hotplug_dirty = FALSE;
        populate_desktop_icons();
        intuition_request_redraw();
    }
    if (g_wb_cmd_done && g_wb_cmd_need_prompt && !g_wb_cmd_from_ser) {
        g_wb_cmd_need_prompt = FALSE;
        g_shell_in_cmd = FALSE;
        if (!g_wb_quit_req) shell_print_prompt();
        intuition_request_redraw();
    }
    if (g_shell_dirty) shell_flush_if_due(FALSE);
}

/* ==================== Main LoadWB Event Loop ==================== */
int wb_desktop_run(void) {
    if (g_wb_running) return 0;
    g_wb_running = TRUE;
    g_wb_quit_req = FALSE;
    g_wb_mt_stop = FALSE;
    g_wb_mt_active = FALSE;
    g_wb_hotplug_dirty = FALSE;
    g_wb_scan_h = 0; g_wb_scan_t = 0;
    g_wb_cmd_pending = FALSE; g_wb_cmd_busy = FALSE; g_wb_cmd_done = FALSE;

    intuition_init();
    datatypes_init();
    commodities_init();
    workbench_lib_init();

    struct TagItem st[] = {
        { SA_Title, (ULONG)(uintptr_t)"AmI x64 v0.7" },
        { TAG_DONE, 0 }
    };
    g_wb_scr = OpenScreenTagList(NULL, st);
    wb_prefs_apply_all();
    wb_desktop_apply_prefs();
    wb_desktop_reload_menus();
    intuition_set_default_menu(g_wb_menu, wb_handle_menu_pick);
    intuition_set_bar_tray_cb(wb_tray_draw, wb_tray_click);

    intuition_set_desktop_redraw(desktop_redraw);
    intuition_set_menu_active_query(desktop_click);
    intuition_set_desktop_drag(desktop_drag_move, desktop_drag_up);
    intuition_set_desktop_rmb_cb(desktop_rmb);
    intuition_register_iconified_appicon(on_win_iconified, on_win_uniconified);

    wb_commodities_register_defaults();
    wb_commodities_ext_register();
    wb_run_wbstartup();
    populate_desktop_icons();
    wb_shell_open();
    kcon_set_gui_sink(wb_shell_putc, wb_shell_clear, shell_try_getc);

    kcon_puts("AmI x64 v0.7 active! Fonts: Bitmap/Intellifont/TTF/OTF.\n");
    kcon_puts("Right-click top bar for menus, double-click icons, or type commands here.\n");
    shell_print_prompt();

    update_bar_info();
    intuition_redraw_all();

    char ser_line[384];
    int ser_len = 0;

#ifdef PFS3_FREESTANDING
    {
        int pending_sc = wb_show_launch_splash(g_wb_scr);
        intuition_redraw_all();
        if (pending_sc >= 32 && pending_sc < 127) {
            ser_line[ser_len++] = (char)pending_sc;
        }
    }
    /* Spawn dedicated Multi-Threaded Workbench Exec tasks */
    {
        struct Task *self = exec_find_task(NULL);
        if (self) self->tc_Node.ln_Pri = 5; /* Workbench.UI keeps highest interactive responsiveness */
        struct Task *wt = exec_spawn_kernel_task("Workbench.Worker", 0, 49152U, wb_worker_thread_fn, NULL);
        struct Task *ct = exec_spawn_kernel_task("Workbench.Cmd",   -1, 65536U, wb_cmd_thread_fn, NULL);
        if (wt && ct) {
            g_wb_mt_active = TRUE;
        }
    }
#endif

    while (!g_wb_quit_req) {
        wb_mt_pump_ui_once();
        /* Poll serial console so automated QEMU/host scripts execute seamlessly inside AmI x64 Shell! */
        int sc, sc_n = 0;
        while (sc_n++ < 64 && (sc = kcon_serial_try_getc()) >= 0) {
            if (sc == '\r' || sc == '\n') {
                ser_line[ser_len] = 0;
                ser_len = 0;
                if (ser_line[0]) {
                    extern void dos_history_record(const char *line);
                    dos_history_record(ser_line);
                    kcon_puts(ser_line); kcon_putc('\n');
                    g_shell_in_cmd = TRUE;
#ifdef PFS3_FREESTANDING
                    if (wb_mt_submit_cmd(ser_line, TRUE)) {
                        while (!g_wb_cmd_done && !g_wb_quit_req) {
                            wb_mt_pump_ui_once();
                            (void)exec_yield_any();
                        }
                        g_wb_cmd_need_prompt = FALSE;
                    } else {
                        g_last_rc = dos_run_command_line(ser_line);
                    }
#else
                    g_last_rc = dos_run_command_line(ser_line);
#endif
                    g_shell_in_cmd = FALSE;
                    if (!g_wb_quit_req) shell_print_prompt();
                } else {
                    kcon_putc('\n');
                    shell_print_prompt();
                }
            } else if (sc == '\b' || sc == 127) {
                if (ser_len > 0) ser_len--;
            } else if (sc >= 32 && sc < 127 && ser_len < (int)sizeof(ser_line) - 1) {
                ser_line[ser_len++] = (char)sc;
            }
        }
        update_bar_info();
        if (!g_wb_mt_active) {
            static ULONG s_last_hp_ms = 0;
            ULONG now_hp = wb_millis();
            if ((ULONG)(now_hp - s_last_hp_ms) >= 500U) {
                s_last_hp_ms = now_hp;
                (void)vfs_poll_hotplug(false);
            }
        }
#ifdef PFS3_FREESTANDING
        if (exec_has_other_tasks()) {
            (void)exec_yield_any();
        }
        if (!posix_in_user_syscall() && posix_has_runnable()) {
            (void)posix_enter_scheduler();
            intuition_request_redraw();
        }
#endif
        if (g_shell_dirty) shell_flush_if_due(FALSE);
        if (!exec_has_other_tasks()) {
            for (volatile int i = 0; i < 400; i++) {}
        }
    }

#ifdef PFS3_FREESTANDING
    /* Stop Multi-Threaded Workbench background tasks cleanly before tearing down UI */
    g_wb_mt_stop = TRUE;
    g_wb_mt_active = FALSE;
    for (int i = 0; i < 16 && exec_has_other_tasks(); i++) {
        (void)exec_yield_any();
    }
#endif

    /* Clean exit back to fullscreen AmigaDOS CLI */
    drive_ctx_close();
    intuition_set_desktop_rmb_cb(NULL);
    kcon_set_gui_sink(NULL, NULL, NULL);
    for (int i = 0; i < MAX_DRAWERS; i++) if (g_drawers[i]) drawer_on_close(g_drawers[i]->win);
    if (g_shell_win) { CloseWindow(g_shell_win); g_shell_win = NULL; }
    if (g_wb_menu) { intuition_set_default_menu(NULL, NULL); FreeMenus(g_wb_menu); g_wb_menu = NULL; }
    if (g_icon_tf)  { CloseFont(g_icon_tf);  g_icon_tf = NULL; }
    if (g_scr_tf)   { CloseFont(g_scr_tf);   g_scr_tf = NULL; }
    if (g_shell_tf) { CloseFont(g_shell_tf); g_shell_tf = NULL; }
    for (int i = 0; i < g_desk_cnt; i++) if (g_desk_icons[i].dob) FreeDiskObject(g_desk_icons[i].dob);
    g_desk_cnt = 0;
    CloseScreen(g_wb_scr); g_wb_scr = NULL;
    g_wb_running = FALSE;
    kcon_clear();
    kcon_puts("Returned to AmI x64 Shell. Type 'LoadWB' to relaunch AmI x64 v0.7.\n");
    return 0;
}
