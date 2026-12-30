/* Clean-room Workbench Menu Editor Preferences (WBMenuPrefs / MenuEditor)
 * Native MC68060 Workbench GUI using toolbar.library v47.1 pull-down menus
 * and docked GlowIcon toolbar. Edits ENV:Sys/wbmenus.cfg & ENVARC:Sys/wbmenus.cfg
 * and live-reloads Workbench menus via SYS_AMIGA_LVO op 41 (AMIGA_LVO_WB_MENU_CTL).
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define WBM_INIT_W      940
#define WBM_INIT_H      620
#define WBM_CHROME_H    56  /* 22 px menu bar + 34 px GlowIcon toolbar */
#define WBM_CHAR_W      8
#define WBM_CHAR_H      16

#define WBM_MAX_MENUS   20
#define WBM_MAX_ENTRIES 220

#define WBM_KIND_ACTION   0
#define WBM_KIND_TOGGLE   1
#define WBM_KIND_SELECTOR 2
#define WBM_KIND_SEP      3

#define WBM_ACT_NONE      0
#define WBM_ACT_BUILTIN   1
#define WBM_ACT_SYSOPT    2
#define WBM_ACT_APP       3
#define WBM_ACT_CMD       4
#define WBM_ACT_REXX      5

#define ENV_SYS_DIR       "/ram/ENV/Sys"
#define ENV_CFG_PATH      "/ram/ENV/Sys/wbmenus.cfg"
#define ENVARC_SYS_DIR    "/sys/Prefs/Env-Archive/Sys"
#define ENVARC_CFG_PATH   "/sys/Prefs/Env-Archive/Sys/wbmenus.cfg"

/* Palette (Amiga OS 3.2 modern dark-slate + cobalt accent) */
#define COL_BG         0xFF202A38U
#define COL_PANEL      0xFF283446U
#define COL_PANEL_HDR  0xFF1A2330U
#define COL_BORDER     0xFF475569U
#define COL_BORDER_HI  0xFF64748BU
#define COL_FIELD_BG   0xFF151C26U
#define COL_FIELD_FOC  0xFF0F2544U
#define COL_TEXT       0xFFE2E8F0U
#define COL_TEXT_DIM   0xFF94A3B8U
#define COL_SEL_BG     0xFF2563EBU
#define COL_SEL_FG     0xFFFFFFFFU
#define COL_BTN_BG     0xFF334155U
#define COL_BTN_PRI    0xFF1D4ED8U
#define COL_BTN_WARN   0xFF991B1BU
#define COL_BTN_OK     0xFF166534U
#define COL_BADGE_INT  0xFF475569U
#define COL_BADGE_OPT  0xFF0E7490U
#define COL_BADGE_APP  0xFF4338CAU
#define COL_BADGE_CMD  0xFFB45309U
#define COL_BADGE_ARX  0xFF7E22CEU
#define COL_ACCENT     0xFF38BDF8U
#define COL_TICK       0xFF4ADE80U

typedef struct {
    char title[28];
} menu_hdr_t;

typedef struct {
    uint8_t menu_idx;
    uint8_t is_sub;
    uint8_t kind;
    uint8_t checked;
    uint8_t act_type;
    char    shortcut;
    char    label[40];
    char    target[96];
} menu_ent_t;

/* Inspector focus fields */
enum {
    FOC_NONE = 0,
    FOC_MENU_TITLE = 1,
    FOC_LABEL = 2,
    FOC_SHORTCUT = 3,
    FOC_TARGET = 4
};

typedef struct {
    int x, y, w, h, id;
} hit_box_t;

#define MAX_HITS 96

typedef struct {
    menu_hdr_t menus[WBM_MAX_MENUS];
    int        menu_cnt;
    menu_ent_t entries[WBM_MAX_ENTRIES];
    int        ent_cnt;
    int        sel_menu;
    int        sel_ent;     /* global index in entries[], -1 if none */
    int        menu_scroll;
    int        item_scroll;
    int        focus;
    int        dirty;
    int        running;
    int        needs_redraw;
    char       status[128];
    hit_box_t  hits[MAX_HITS];
    int        hit_cnt;
} app_st_t;

static uint32_t *g_fb = NULL;
static size_t g_fb_cap = 0;
static int g_w = WBM_INIT_W;
static int g_h = WBM_INIT_H - WBM_CHROME_H;

/* ==================== Drawing Helpers ==================== */
static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static int ensure_fb(int w, int h) {
    if (w < 640) w = 640;
    if (w > 1280) w = 1280;
    if (h < 420) h = 420;
    if (h > 960) h = 960;
    size_t need = (size_t)w * (size_t)h;
    if (!g_fb || need > g_fb_cap) {
        uint32_t *nb = (uint32_t *)realloc(g_fb, need * sizeof(uint32_t));
        if (!nb) return -1;
        g_fb = nb;
        g_fb_cap = need;
    }
    g_w = w; g_h = h;
    return 0;
}

static void rect_f(int x, int y, int w, int h, uint32_t col) {
    if (!g_fb || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > g_w) w = g_w - x;
    if (y + h > g_h) h = g_h - y;
    for (int yy = 0; yy < h; yy++) {
        uint32_t *row = g_fb + (y + yy) * g_w + x;
        for (int xx = 0; xx < w; xx++) row[xx] = col;
    }
}

static void rect_o(int x, int y, int w, int h, uint32_t col) {
    rect_f(x, y, w, 1, col);
    rect_f(x, y + h - 1, w, 1, col);
    rect_f(x, y, 1, h, col);
    rect_f(x + w - 1, y, 1, h, col);
}

static void draw_ch(int x, int y, unsigned char c, uint32_t col) {
    if (!g_fb || c < 32 || c > 126) return;
    const uint8_t *g = g_bp_ascii_8x16[c - 32];
    for (int r = 0; r < 16; r++) {
        int py = y + r;
        if (py < 0 || py >= g_h) continue;
        uint8_t bits = g[r];
        for (int b = 0; b < 8; b++) {
            if (bits & (0x80U >> b)) {
                int px = x + b;
                if (px >= 0 && px < g_w) g_fb[py * g_w + px] = col;
            }
        }
    }
}

static void draw_str(int x, int y, const char *s, uint32_t col, int max_chars) {
    if (!s) return;
    int n = 0;
    while (*s && (max_chars < 0 || n < max_chars)) {
        draw_ch(x, y, (unsigned char)*s++, col);
        x += WBM_CHAR_W;
        n++;
    }
}

static void add_hit(app_st_t *st, int x, int y, int w, int h, int id) {
    if (st->hit_cnt < MAX_HITS) {
        st->hits[st->hit_cnt].x = x;
        st->hits[st->hit_cnt].y = y;
        st->hits[st->hit_cnt].w = w;
        st->hits[st->hit_cnt].h = h;
        st->hits[st->hit_cnt].id = id;
        st->hit_cnt++;
    }
}

static void draw_btn(app_st_t *st, int x, int y, int w, int h, const char *lbl, uint32_t bg, int id) {
    rect_f(x, y, w, h, bg);
    rect_o(x, y, w, h, COL_BORDER_HI);
    int len = (int)strlen(lbl);
    int maxc = (w - 8) / WBM_CHAR_W;
    if (len > maxc) len = maxc;
    int tx = x + (w - len * WBM_CHAR_W) / 2;
    int ty = y + (h - WBM_CHAR_H) / 2;
    draw_str(tx, ty, lbl, COL_TEXT, maxc);
    if (id > 0) add_hit(st, x, y, w, h, id);
}

static void draw_field(app_st_t *st, int x, int y, int w, int h, const char *val, int foc_id, int hit_id) {
    int focused = (st->focus == foc_id);
    rect_f(x, y, w, h, focused ? COL_FIELD_FOC : COL_FIELD_BG);
    rect_o(x, y, w, h, focused ? COL_ACCENT : COL_BORDER);
    int maxc = (w - 10) / WBM_CHAR_W;
    draw_str(x + 5, y + (h - WBM_CHAR_H) / 2, val ? val : "", COL_TEXT, maxc);
    if (focused) {
        int len = val ? (int)strlen(val) : 0;
        if (len > maxc) len = maxc;
        rect_f(x + 5 + len * WBM_CHAR_W, y + 4, 2, h - 8, COL_ACCENT);
    }
    if (hit_id > 0) add_hit(st, x, y, w, h, hit_id);
}

/* ==================== Data Model Helpers ==================== */
static void st_add_menu(app_st_t *st, const char *title) {
    if (st->menu_cnt >= WBM_MAX_MENUS) return;
    menu_hdr_t *mh = &st->menus[st->menu_cnt++];
    memset(mh, 0, sizeof(*mh));
    strncpy(mh->title, title ? title : "Menu", sizeof(mh->title) - 1);
}

static void st_add_ent(app_st_t *st, uint8_t m_idx, uint8_t is_sub, const char *lbl,
                       char sc, uint8_t kind, uint8_t chk, uint8_t act, const char *tgt) {
    if (m_idx >= (uint8_t)st->menu_cnt || st->ent_cnt >= WBM_MAX_ENTRIES) return;
    menu_ent_t *e = &st->entries[st->ent_cnt++];
    memset(e, 0, sizeof(*e));
    e->menu_idx = m_idx;
    e->is_sub = is_sub;
    e->kind = kind;
    e->checked = chk ? 1U : 0U;
    e->act_type = act;
    e->shortcut = sc;
    strncpy(e->label, lbl ? lbl : "", sizeof(e->label) - 1);
    strncpy(e->target, tgt ? tgt : "", sizeof(e->target) - 1);
}

static void st_populate_defaults(app_st_t *st) {
    st->menu_cnt = 0;
    st->ent_cnt = 0;

    /* 0: Workbench */
    st_add_menu(st, "Workbench");
    st_add_ent(st, 0, 0, "Backdrop", 'B', WBM_KIND_TOGGLE, 1, WBM_ACT_SYSOPT, "backdrop");
    st_add_ent(st, 0, 0, "Execute Command...", 'E', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "execute");
    st_add_ent(st, 0, 0, "Redraw All", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "redraw_all");
    st_add_ent(st, 0, 0, "Update All", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "update_all");
    st_add_ent(st, 0, 0, "Last Message", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "last_msg");
    st_add_ent(st, 0, 0, "About...", '?', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "about");
    st_add_ent(st, 0, 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 0, 0, "Quit...", 'Q', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "quit");

    /* 1: Window */
    st_add_menu(st, "Window");
    st_add_ent(st, 1, 0, "New Drawer...", 'N', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_newdrawer");
    st_add_ent(st, 1, 0, "Open Parent", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_parent");
    st_add_ent(st, 1, 0, "Close", 'K', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_close");
    st_add_ent(st, 1, 0, "Update", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_update");
    st_add_ent(st, 1, 0, "Select Contents", 'A', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_selectall");
    st_add_ent(st, 1, 0, "Clean Up", '.', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_cleanup");
    st_add_ent(st, 1, 0, "Snapshot", 0, WBM_KIND_ACTION, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 1, 1, "Window", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_snap_win");
    st_add_ent(st, 1, 1, "All", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "win_snap_all");
    st_add_ent(st, 1, 0, "Show", 0, WBM_KIND_ACTION, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 1, 1, "Only Icons", 0, WBM_KIND_SELECTOR, 1, WBM_ACT_BUILTIN, "win_show_icons");
    st_add_ent(st, 1, 1, "All Files", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_BUILTIN, "win_show_all");
    st_add_ent(st, 1, 0, "View By", 0, WBM_KIND_ACTION, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 1, 1, "Icon", 0, WBM_KIND_SELECTOR, 1, WBM_ACT_BUILTIN, "win_view_icon");
    st_add_ent(st, 1, 1, "Name", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_BUILTIN, "win_view_name");
    st_add_ent(st, 1, 1, "Date", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_BUILTIN, "win_view_date");
    st_add_ent(st, 1, 1, "Size", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_BUILTIN, "win_view_size");

    /* 2: Icons */
    st_add_menu(st, "Icons");
    st_add_ent(st, 2, 0, "Open", 'O', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_open");
    st_add_ent(st, 2, 0, "Information...", 'I', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_info");
    st_add_ent(st, 2, 0, "Snapshot", 'S', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_snap");
    st_add_ent(st, 2, 0, "Leave Out", 'L', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_leaveout");
    st_add_ent(st, 2, 0, "Put Away", 'P', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "icon_putaway");
    st_add_ent(st, 2, 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 2, 0, "Empty Trash", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "empty_trash");

    /* 3: Tools */
    st_add_menu(st, "Tools");
    st_add_ent(st, 3, 0, "Shell", 'W', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "shell");
    st_add_ent(st, 3, 0, "Clock", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "clock");
    st_add_ent(st, 3, 0, "Calculator", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "calculator");
    st_add_ent(st, 3, 0, "MultiView", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "multiview");
    st_add_ent(st, 3, 0, "TextEdit", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "textedit");
    st_add_ent(st, 3, 0, "Pascal IDE (BP7)...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "bp7ide");
    st_add_ent(st, 3, 0, "FontViewer", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "fontviewer");
    st_add_ent(st, 3, 0, "Exchange", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "exchange");
    st_add_ent(st, 3, 0, "Font Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_font");
    st_add_ent(st, 3, 0, "Palette Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_palette");
    st_add_ent(st, 3, 0, "Print...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "printfiles");
    st_add_ent(st, 3, 0, "Printer Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_printer");
    st_add_ent(st, 3, 0, "Print Preview", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "print_preview");
    st_add_ent(st, 3, 0, "MIDI Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_midi");
    st_add_ent(st, 3, 0, "Scanner...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "scanner");
    st_add_ent(st, 3, 0, "Scanner Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_scanner");
    st_add_ent(st, 3, 0, "MUI Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_mui");
    st_add_ent(st, 3, 0, "MUI PSI", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "mui_psi");
    st_add_ent(st, 3, 0, "Memory Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_memory");
    st_add_ent(st, 3, 0, "ShowConfig", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "showconfig");
    st_add_ent(st, 3, 0, "ScreenMode Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_screenmode");
    st_add_ent(st, 3, 0, "Overscan Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_overscan");
    st_add_ent(st, 3, 0, "KeyShow", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "keyshow");
    st_add_ent(st, 3, 0, "Colors", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "colors");
    st_add_ent(st, 3, 0, "Find...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "find");
    st_add_ent(st, 3, 0, "AmigaMarkdown...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigamarkdown");
    st_add_ent(st, 3, 0, "AmigaJSON...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigajson");
    st_add_ent(st, 3, 0, "AmigaPDF...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigapdf");
    st_add_ent(st, 3, 0, "ResetWB", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "resetwb");
    st_add_ent(st, 3, 0, "Themes Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_themes");
    st_add_ent(st, 3, 0, "IconSets Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_iconsets");
    st_add_ent(st, 3, 0, "Menu Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_menu");
    st_add_ent(st, 3, 0, "Workbench Menu Editor...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "wbmenuprefs");
    st_add_ent(st, 3, 0, "USB Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_usb");
    st_add_ent(st, 3, 0, "Task Manager...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "taskmanager");
    st_add_ent(st, 3, 0, "Device Setup...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_devicesetup");
    st_add_ent(st, 3, 0, "Bluetooth Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_bluetooth");
    st_add_ent(st, 3, 0, "Joypad Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_joypad");
    st_add_ent(st, 3, 0, "x86Apps Control...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_x86apps");
    st_add_ent(st, 3, 0, "AmI x64 Asm 68060 IDE...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "aixasm");

    /* 4: Internet */
    st_add_menu(st, "Internet");
    st_add_ent(st, 4, 0, "AmigaWeb Browser...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigaweb");
    st_add_ent(st, 4, 0, "AmigaWebIRC...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigawebirc");
    st_add_ent(st, 4, 0, "AmiTelnet...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amitelnet");
    st_add_ent(st, 4, 0, "AmigaFTP60...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigaftp60");
    st_add_ent(st, 4, 0, "AmiWork Hub...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amiwork");
    st_add_ent(st, 4, 0, "GDrive Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_gdrive");
    st_add_ent(st, 4, 0, "Downloads Prefs", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_downloads");
    st_add_ent(st, 4, 0, "Network / WiFi Prefs...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_network");
    st_add_ent(st, 4, 0, "Network Shares / Announce...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "prefs_shares");

    /* 5: ARexx */
    st_add_menu(st, "ARexx");
    st_add_ent(st, 5, 0, "Execute ARexx...", 'R', WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "arexx_exec");
    st_add_ent(st, 5, 0, "Open SYS:REXX Drawer", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "drawer:SYS:REXX");
    st_add_ent(st, 5, 0, "System Info (sysinfo.rexx)", 0, WBM_KIND_ACTION, 0, WBM_ACT_REXX, "REXX:sysinfo.rexx");
    st_add_ent(st, 5, 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 5, 0, "Theme: OS 3.2", 0, WBM_KIND_SELECTOR, 1, WBM_ACT_REXX, "REXX:theme_switch.rexx OS32");
    st_add_ent(st, 5, 0, "Theme: MagicWB", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_REXX, "REXX:theme_switch.rexx MAGICWB");
    st_add_ent(st, 5, 0, "Theme: Retro 1.3", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_REXX, "REXX:theme_switch.rexx RETRO13");
    st_add_ent(st, 5, 0, "Theme: Dark", 0, WBM_KIND_SELECTOR, 0, WBM_ACT_REXX, "REXX:theme_switch.rexx DARK");
    st_add_ent(st, 5, 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 5, 0, "ARexx Guide...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "arexx_guide");

    /* 6: Help */
    st_add_menu(st, "Help");
    st_add_ent(st, 6, 0, "AmI x64 Help Documentation Center...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "aixhelp");
    st_add_ent(st, 6, 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 6, 0, "ROM & Shell Guide", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "help_rom");
    st_add_ent(st, 6, 0, "Desktop & Themes Guide", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "help_desktop");
    st_add_ent(st, 6, 0, "Compilers & IDE Guide", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "help_compilers");
    st_add_ent(st, 6, 0, "Libraries & Handlers Ref", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "help_libs");
    st_add_ent(st, 6, 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 6, 0, "AmigaPDF Viewer...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "amigapdf");
    st_add_ent(st, 6, 0, "About AmI x64 v0.7", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "about");

    /* 7: Demos */
    st_add_menu(st, "Demos");
    st_add_ent(st, 7, 0, "Boing Ball Demo...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "boingball");
    st_add_ent(st, 7, 0, "BOBs & Blitter Demo...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "bobsdemo");
    st_add_ent(st, 7, 0, "Pascal Sprite Demo...", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "pascalsprites");
    st_add_ent(st, 7, 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
    st_add_ent(st, 7, 0, "Open SYS:Demos Drawer", 0, WBM_KIND_ACTION, 0, WBM_ACT_BUILTIN, "drawer:SYS:Demos");
}

static const char *kind_name(uint8_t k) {
    if (k == WBM_KIND_TOGGLE) return "toggle";
    if (k == WBM_KIND_SELECTOR) return "selector";
    if (k == WBM_KIND_SEP) return "sep";
    return "action";
}
static const char *kind_label(uint8_t k) {
    if (k == WBM_KIND_TOGGLE) return "Toggle (Tick)";
    if (k == WBM_KIND_SELECTOR) return "Selector (Radio)";
    if (k == WBM_KIND_SEP) return "Separator";
    return "Action";
}
static uint8_t parse_kind(const char *s) {
    if (!s) return WBM_KIND_ACTION;
    if (strcasecmp(s, "toggle") == 0) return WBM_KIND_TOGGLE;
    if (strcasecmp(s, "selector") == 0 || strcasecmp(s, "radio") == 0) return WBM_KIND_SELECTOR;
    if (strcasecmp(s, "sep") == 0 || strcasecmp(s, "separator") == 0) return WBM_KIND_SEP;
    return WBM_KIND_ACTION;
}
static const char *act_name(uint8_t a) {
    if (a == WBM_ACT_BUILTIN) return "builtin";
    if (a == WBM_ACT_SYSOPT) return "sysopt";
    if (a == WBM_ACT_APP) return "app";
    if (a == WBM_ACT_CMD) return "cmd";
    if (a == WBM_ACT_REXX) return "rexx";
    return "none";
}
static const char *act_label(uint8_t a) {
    if (a == WBM_ACT_BUILTIN) return "Built-in";
    if (a == WBM_ACT_SYSOPT) return "System Option";
    if (a == WBM_ACT_APP) return "App Launcher";
    if (a == WBM_ACT_CMD) return "Shell Command";
    if (a == WBM_ACT_REXX) return "ARexx Script";
    return "None (Header)";
}
static uint8_t parse_act(const char *s) {
    if (!s) return WBM_ACT_NONE;
    if (strcasecmp(s, "builtin") == 0) return WBM_ACT_BUILTIN;
    if (strcasecmp(s, "sysopt") == 0) return WBM_ACT_SYSOPT;
    if (strcasecmp(s, "app") == 0) return WBM_ACT_APP;
    if (strcasecmp(s, "cmd") == 0) return WBM_ACT_CMD;
    if (strcasecmp(s, "rexx") == 0) return WBM_ACT_REXX;
    return WBM_ACT_NONE;
}

static void clean_field(char *dst, size_t cap, const char *src) {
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

static int split_pipe(char *line, char **fields, int max_f) {
    int n = 0;
    char *p = line;
    while (n < max_f) {
        fields[n++] = p;
        while (*p && *p != '|') p++;
        if (*p == '|') *p++ = '\0';
        else break;
    }
    return n;
}

static void mkdir_p(const char *path) {
    char tmp[160];
    strncpy(tmp, path, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0755);
            *p = '/';
        }
    }
    (void)mkdir(tmp, 0755);
}

static int load_cfg_file(app_st_t *st, const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;
    st->menu_cnt = 0;
    st->ent_cnt = 0;
    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n')) line[--len] = '\0';
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p || *p == '#') continue;
        char *f[8] = { NULL };
        int nf = split_pipe(p, f, 8);
        if (nf <= 0) continue;
        if (strcasecmp(f[0], "MENU") == 0 && nf >= 2 && f[1][0]) {
            st_add_menu(st, f[1]);
        } else if (strcasecmp(f[0], "SEP") == 0 && st->menu_cnt > 0) {
            st_add_ent(st, (uint8_t)(st->menu_cnt - 1), 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
        } else if ((strcasecmp(f[0], "ITEM") == 0 || strcasecmp(f[0], "SUB") == 0) && nf >= 2 && st->menu_cnt > 0) {
            uint8_t is_sub = (strcasecmp(f[0], "SUB") == 0) ? 1U : 0U;
            char sc = (nf >= 3 && f[2] && f[2][0]) ? f[2][0] : 0;
            uint8_t kind = (nf >= 4) ? parse_kind(f[3]) : WBM_KIND_ACTION;
            uint8_t chk = (nf >= 5 && f[4] && atoi(f[4]) != 0) ? 1U : 0U;
            uint8_t act = (nf >= 6) ? parse_act(f[5]) : WBM_ACT_NONE;
            const char *tgt = (nf >= 7 && f[6]) ? f[6] : "";
            st_add_ent(st, (uint8_t)(st->menu_cnt - 1), is_sub, f[1], sc, kind, chk, act, tgt);
        }
    }
    fclose(fp);
    if (st->menu_cnt <= 0 || st->ent_cnt <= 0) return -1;
    return 0;
}

static int save_cfg_file(const app_st_t *st, const char *dir, const char *path) {
    if (dir && dir[0]) mkdir_p(dir);
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;
    fprintf(fp, "# AmI x64 Workbench Menus\n");
    for (int m = 0; m < st->menu_cnt; m++) {
        char mt[32];
        clean_field(mt, sizeof(mt), st->menus[m].title);
        fprintf(fp, "MENU|%s\n", mt);
        for (int i = 0; i < st->ent_cnt; i++) {
            const menu_ent_t *e = &st->entries[i];
            if (e->menu_idx != m) continue;
            if (!e->is_sub && e->kind == WBM_KIND_SEP) {
                fprintf(fp, "SEP\n");
            } else {
                char lb[44], tg[100], scs[2];
                clean_field(lb, sizeof(lb), e->label);
                clean_field(tg, sizeof(tg), e->target);
                scs[0] = (e->shortcut >= 32 && e->shortcut < 127 && e->shortcut != '|') ? e->shortcut : '\0';
                scs[1] = '\0';
                fprintf(fp, "%s|%s|%s|%s|%d|%s|%s\n",
                        e->is_sub ? "SUB" : "ITEM",
                        lb, scs, kind_name(e->kind), e->checked ? 1 : 0, act_name(e->act_type), tg);
            }
        }
    }
    fclose(fp);
    return 0;
}

static void select_first_ent_in_menu(app_st_t *st, int m) {
    st->sel_ent = -1;
    st->item_scroll = 0;
    for (int i = 0; i < st->ent_cnt; i++) {
        if (st->entries[i].menu_idx == m) { st->sel_ent = i; break; }
    }
}

static int count_ents_in_menu(const app_st_t *st, int m) {
    int c = 0;
    for (int i = 0; i < st->ent_cnt; i++) if (st->entries[i].menu_idx == m) c++;
    return c;
}

static int find_ent_ordinal(const app_st_t *st, int ent_idx, int *out_it, int *out_sub) {
    if (ent_idx < 0 || ent_idx >= st->ent_cnt) return -1;
    int m = st->entries[ent_idx].menu_idx;
    int ci = -1, cs = -1;
    for (int i = 0; i <= ent_idx; i++) {
        if (st->entries[i].menu_idx != m) continue;
        if (!st->entries[i].is_sub) { ci++; cs = -1; }
        else cs++;
    }
    if (out_it) *out_it = ci;
    if (out_sub) *out_sub = cs;
    return m;
}

static void insert_ent_after(app_st_t *st, int pos, uint8_t m_idx, uint8_t is_sub, const char *lbl,
                             char sc, uint8_t kind, uint8_t chk, uint8_t act, const char *tgt) {
    if (st->ent_cnt >= WBM_MAX_ENTRIES || m_idx >= (uint8_t)st->menu_cnt) return;
    if (pos < 0 || pos > st->ent_cnt) {
        pos = 0;
        for (int i = 0; i < st->ent_cnt; i++) {
            if (st->entries[i].menu_idx <= m_idx) pos = i + 1;
        }
    }
    for (int i = st->ent_cnt; i > pos; i--) st->entries[i] = st->entries[i - 1];
    st->ent_cnt++;
    menu_ent_t *e = &st->entries[pos];
    memset(e, 0, sizeof(*e));
    e->menu_idx = m_idx;
    e->is_sub = is_sub;
    e->kind = kind;
    e->checked = chk ? 1U : 0U;
    e->act_type = act;
    e->shortcut = sc;
    strncpy(e->label, lbl ? lbl : "", sizeof(e->label) - 1);
    strncpy(e->target, tgt ? tgt : "", sizeof(e->target) - 1);
    st->sel_ent = pos;
    st->dirty = 1;
    st->needs_redraw = 1;
}

static void delete_sel_menu(app_st_t *st) {
    if (st->menu_cnt <= 1 || st->sel_menu < 0 || st->sel_menu >= st->menu_cnt) return;
    int dm = st->sel_menu;
    int w = 0;
    for (int i = 0; i < st->ent_cnt; i++) {
        if (st->entries[i].menu_idx == dm) continue;
        menu_ent_t e = st->entries[i];
        if (e.menu_idx > dm) e.menu_idx--;
        st->entries[w++] = e;
    }
    st->ent_cnt = w;
    for (int m = dm; m + 1 < st->menu_cnt; m++) st->menus[m] = st->menus[m + 1];
    st->menu_cnt--;
    if (st->sel_menu >= st->menu_cnt) st->sel_menu = st->menu_cnt - 1;
    select_first_ent_in_menu(st, st->sel_menu);
    snprintf(st->status, sizeof(st->status), "Deleted menu #%d.", dm + 1);
    st->dirty = 1;
    st->needs_redraw = 1;
}

static void move_sel_menu(app_st_t *st, int dir) {
    int a = st->sel_menu;
    int b = a + dir;
    if (a < 0 || b < 0 || b >= st->menu_cnt) return;
    menu_hdr_t tmp = st->menus[a];
    st->menus[a] = st->menus[b];
    st->menus[b] = tmp;
    for (int i = 0; i < st->ent_cnt; i++) {
        if (st->entries[i].menu_idx == a) st->entries[i].menu_idx = (uint8_t)b;
        else if (st->entries[i].menu_idx == b) st->entries[i].menu_idx = (uint8_t)a;
    }
    st->sel_menu = b;
    st->dirty = 1;
    st->needs_redraw = 1;
    snprintf(st->status, sizeof(st->status), "Moved menu '%s'.", st->menus[b].title);
}

static void delete_sel_ent(app_st_t *st) {
    if (st->sel_ent < 0 || st->sel_ent >= st->ent_cnt) return;
    int de = st->sel_ent;
    int dm = st->entries[de].menu_idx;
    for (int i = de; i + 1 < st->ent_cnt; i++) st->entries[i] = st->entries[i + 1];
    st->ent_cnt--;
    if (de < st->ent_cnt && st->entries[de].menu_idx == dm) st->sel_ent = de;
    else if (de > 0 && st->entries[de - 1].menu_idx == dm) st->sel_ent = de - 1;
    else select_first_ent_in_menu(st, dm);
    st->dirty = 1;
    st->needs_redraw = 1;
    snprintf(st->status, sizeof(st->status), "Deleted entry.");
}

static void move_sel_ent(app_st_t *st, int dir) {
    int i = st->sel_ent;
    if (i < 0 || i >= st->ent_cnt) return;
    int m = st->entries[i].menu_idx;
    int j = i + dir;
    if (j < 0 || j >= st->ent_cnt || st->entries[j].menu_idx != m) return;
    menu_ent_t tmp = st->entries[i];
    st->entries[i] = st->entries[j];
    st->entries[j] = tmp;
    st->sel_ent = j;
    st->dirty = 1;
    st->needs_redraw = 1;
}

static void sync_selector_checked(app_st_t *st, int ent_idx) {
    if (ent_idx < 0 || ent_idx >= st->ent_cnt) return;
    menu_ent_t *t = &st->entries[ent_idx];
    if (t->kind != WBM_KIND_SELECTOR || !t->checked) return;
    int s = ent_idx, e = ent_idx;
    while (s > 0 && st->entries[s - 1].menu_idx == t->menu_idx &&
           st->entries[s - 1].is_sub == t->is_sub &&
           st->entries[s - 1].kind == WBM_KIND_SELECTOR) s--;
    while (e + 1 < st->ent_cnt && st->entries[e + 1].menu_idx == t->menu_idx &&
           st->entries[e + 1].is_sub == t->is_sub &&
           st->entries[e + 1].kind == WBM_KIND_SELECTOR) e++;
    for (int k = s; k <= e; k++) st->entries[k].checked = (k == ent_idx) ? 1U : 0U;
}

static void do_use(app_st_t *st) {
    if (save_cfg_file(st, ENV_SYS_DIR, ENV_CFG_PATH) == 0) {
        int rc = amiga_wb_menu_ctl(AMIGA_WBM_RELOAD, 0, 0, 0);
        st->dirty = 0;
        snprintf(st->status, sizeof(st->status), "Applied live (%d menus) -> ENV:Sys/wbmenus.cfg [rc=%d]", st->menu_cnt, rc);
    } else {
        snprintf(st->status, sizeof(st->status), "Error writing %s (errno=%d)", ENV_CFG_PATH, errno);
    }
    st->needs_redraw = 1;
}

static void do_save(app_st_t *st) {
    int r1 = save_cfg_file(st, ENV_SYS_DIR, ENV_CFG_PATH);
    int r2 = save_cfg_file(st, ENVARC_SYS_DIR, ENVARC_CFG_PATH);
    if (r1 == 0 && r2 == 0) {
        int rc = amiga_wb_menu_ctl(AMIGA_WBM_RELOAD, 0, 0, 0);
        st->dirty = 0;
        snprintf(st->status, sizeof(st->status), "Saved ENV:/ENVARC: (%d menus, live reload rc=%d).", st->menu_cnt, rc);
    } else {
        snprintf(st->status, sizeof(st->status), "Save error: ENV=%d ENVARC=%d", r1, r2);
    }
    st->needs_redraw = 1;
}

static void do_reset_defaults(app_st_t *st) {
    st_populate_defaults(st);
    st->sel_menu = 0;
    select_first_ent_in_menu(st, 0);
    (void)save_cfg_file(st, ENV_SYS_DIR, ENV_CFG_PATH);
    (void)save_cfg_file(st, ENVARC_SYS_DIR, ENVARC_CFG_PATH);
    int rc = amiga_wb_menu_ctl(AMIGA_WBM_RESET, 1, 0, 0);
    st->dirty = 0;
    snprintf(st->status, sizeof(st->status), "Reset to original 8 Workbench menus [rc=%d].", rc);
    st->needs_redraw = 1;
}

static void do_load_initial(app_st_t *st) {
    (void)amiga_wb_menu_ctl(AMIGA_WBM_EXPORT, 0, 0, 0);
    if (load_cfg_file(st, ENV_CFG_PATH) == 0) {
        snprintf(st->status, sizeof(st->status), "Loaded %d menus (%d entries) from ENV:Sys/wbmenus.cfg.", st->menu_cnt, st->ent_cnt);
    } else if (load_cfg_file(st, ENVARC_CFG_PATH) == 0) {
        snprintf(st->status, sizeof(st->status), "Loaded %d menus (%d entries) from ENVARC:Sys/wbmenus.cfg.", st->menu_cnt, st->ent_cnt);
    } else {
        st_populate_defaults(st);
        snprintf(st->status, sizeof(st->status), "Loaded default %d Workbench menus.", st->menu_cnt);
    }
    st->sel_menu = 0;
    select_first_ent_in_menu(st, 0);
}

/* ==================== Pull-Down Menus & Toolbar ==================== */
static void setup_chrome(int win) {
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 5;
    strcpy(ms.menu_titles[0], "Project");
    strcpy(ms.menu_titles[1], "Menus");
    strcpy(ms.menu_titles[2], "Items");
    strcpy(ms.menu_titles[3], "Presets");
    strcpy(ms.menu_titles[4], "Edit");
    int k = 0;
    /* Project (6) */
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Reload Live");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Use (Apply Live)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save (ENVARC)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Export CFG");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Reset to Default");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");
    /* Menus (5) */
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Add Menu");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Rename Menu");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Delete Menu");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Move Menu Left");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Move Menu Right");
    /* Items (9) */
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Add Item");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Add Sub-Item");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Add Toggle");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Add Selector");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Add Separator");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Delete Entry");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Move Up");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Move Down");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Toggle Sub-Item");
    /* Presets (4) */
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Backdrop Toggle");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Clock App");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Shell Echo Cmd");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "ARexx SysInfo");
    /* Edit (3) */
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Cut");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Copy");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Paste");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    /* Docked GlowIcon Toolbar: 10 buttons * 86 + 9 * 4 + 8 = 904 px inside 940 px */
    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 86; tb.tile_h = 26; tb.pad = 4; tb.gap = 4; tb.count = 10;
    const struct { uint16_t id, icon; const char *lbl, *tip; } btns[10] = {
        { 1,  1,  "+Menu",   "Add custom top-level menu" },
        { 2,  2,  "+Item",   "Add action menu item" },
        { 3,  20, "+Sub",    "Add sub-item" },
        { 4,  15, "+Toggle", "Add checkmark toggle item" },
        { 5,  14, "+Select", "Add mutually-exclusive selector" },
        { 6,  11, "+Sep",    "Add separator bar" },
        { 7,  5,  "Delete",  "Delete selected entry" },
        { 8,  8,  "Reset",   "Restore original 8 menus" },
        { 9,  10, "Use",     "Apply live (ENV:)" },
        { 10, 3,  "Save",    "Save persistently (ENVARC:)" }
    };
    for (int i = 0; i < 10; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010;
        tb.tiles[i].gfx_type = 3;
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strcpy(tb.tiles[i].label, btns[i].lbl);
        strcpy(tb.tiles[i].tooltip, btns[i].tip);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);
}

/* ==================== Hit-ID Action Constants ==================== */
#define ID_MENU_BASE   100
#define ID_ITEM_BASE   200
#define ID_BTN_ADDM    10
#define ID_BTN_DELM    11
#define ID_BTN_MOVML   12
#define ID_BTN_MOVMR   13
#define ID_BTN_ADDI    20
#define ID_BTN_ADDS    21
#define ID_BTN_DELI    22
#define ID_BTN_MOVIU   23
#define ID_BTN_MOVID   24
#define ID_BTN_ISCRU   25
#define ID_BTN_ISCRD   26
#define ID_FOC_MTITLE  30
#define ID_FOC_LABEL   31
#define ID_FOC_SC      32
#define ID_FOC_TARGET  33
#define ID_CYC_LEVEL   40
#define ID_CYC_KIND    41
#define ID_CYC_CHK     42
#define ID_CYC_ACT     43
#define ID_PRE_BD      50
#define ID_PRE_CLK     51
#define ID_PRE_ECHO    52
#define ID_PRE_RX      53
#define ID_ACT_TEST    60
#define ID_ACT_RESET   61
#define ID_ACT_USE     62
#define ID_ACT_SAVE    63

static void handle_action(app_st_t *st, int id) {
    if (id == ID_BTN_ADDM) {
        if (st->menu_cnt < WBM_MAX_MENUS) {
            char nm[28];
            snprintf(nm, sizeof(nm), "Custom%d", st->menu_cnt + 1);
            st_add_menu(st, nm);
            st->sel_menu = st->menu_cnt - 1;
            insert_ent_after(st, -1, (uint8_t)st->sel_menu, 0, "New Item", 0, WBM_KIND_ACTION, 0, WBM_ACT_CMD, "Echo Hello");
            snprintf(st->status, sizeof(st->status), "Added menu '%s'.", nm);
            st->focus = FOC_MENU_TITLE;
        }
    } else if (id == ID_BTN_DELM) {
        delete_sel_menu(st);
    } else if (id == ID_BTN_MOVML) {
        move_sel_menu(st, -1);
    } else if (id == ID_BTN_MOVMR) {
        move_sel_menu(st, 1);
    } else if (id == ID_BTN_ADDI) {
        int pos = (st->sel_ent >= 0) ? st->sel_ent + 1 : -1;
        insert_ent_after(st, pos, (uint8_t)st->sel_menu, 0, "New Item", 0, WBM_KIND_ACTION, 0, WBM_ACT_APP, "Clock");
        st->focus = FOC_LABEL;
        snprintf(st->status, sizeof(st->status), "Added action item.");
    } else if (id == ID_BTN_ADDS) {
        int pos = (st->sel_ent >= 0) ? st->sel_ent + 1 : -1;
        insert_ent_after(st, pos, (uint8_t)st->sel_menu, 1, "New Sub-Item", 0, WBM_KIND_ACTION, 0, WBM_ACT_CMD, "Echo Sub");
        st->focus = FOC_LABEL;
        snprintf(st->status, sizeof(st->status), "Added sub-item.");
    } else if (id == ID_BTN_DELI) {
        delete_sel_ent(st);
    } else if (id == ID_BTN_MOVIU) {
        move_sel_ent(st, -1);
    } else if (id == ID_BTN_MOVID) {
        move_sel_ent(st, 1);
    } else if (id == ID_BTN_ISCRU) {
        if (st->item_scroll > 0) st->item_scroll--;
    } else if (id == ID_BTN_ISCRD) {
        st->item_scroll++;
    } else if (id == ID_FOC_MTITLE) {
        st->focus = FOC_MENU_TITLE;
    } else if (id == ID_FOC_LABEL) {
        st->focus = FOC_LABEL;
    } else if (id == ID_FOC_SC) {
        st->focus = FOC_SHORTCUT;
    } else if (id == ID_FOC_TARGET) {
        st->focus = FOC_TARGET;
    } else if (id == ID_CYC_LEVEL && st->sel_ent >= 0) {
        st->entries[st->sel_ent].is_sub ^= 1U;
        st->dirty = 1;
    } else if (id == ID_CYC_KIND && st->sel_ent >= 0) {
        menu_ent_t *e = &st->entries[st->sel_ent];
        e->kind = (uint8_t)((e->kind + 1) % 4);
        if (e->kind == WBM_KIND_SEP) { strcpy(e->label, "---"); e->act_type = WBM_ACT_NONE; e->target[0] = '\0'; }
        else if (strcmp(e->label, "---") == 0) strcpy(e->label, "Item");
        if (e->kind == WBM_KIND_SELECTOR && e->checked) sync_selector_checked(st, st->sel_ent);
        st->dirty = 1;
    } else if (id == ID_CYC_CHK && st->sel_ent >= 0) {
        menu_ent_t *e = &st->entries[st->sel_ent];
        e->checked = e->checked ? 0U : 1U;
        if (e->kind == WBM_KIND_SELECTOR && e->checked) sync_selector_checked(st, st->sel_ent);
        st->dirty = 1;
    } else if (id == ID_CYC_ACT && st->sel_ent >= 0) {
        menu_ent_t *e = &st->entries[st->sel_ent];
        e->act_type = (uint8_t)((e->act_type + 1) % 6);
        st->dirty = 1;
    } else if (id == ID_PRE_BD) {
        int pos = (st->sel_ent >= 0) ? st->sel_ent + 1 : -1;
        insert_ent_after(st, pos, (uint8_t)st->sel_menu, 0, "Toggle Backdrop", 0, WBM_KIND_TOGGLE, 1, WBM_ACT_SYSOPT, "backdrop");
        snprintf(st->status, sizeof(st->status), "Inserted SysOpt Backdrop toggle.");
    } else if (id == ID_PRE_CLK) {
        int pos = (st->sel_ent >= 0) ? st->sel_ent + 1 : -1;
        insert_ent_after(st, pos, (uint8_t)st->sel_menu, 0, "Launch Clock", 0, WBM_KIND_ACTION, 0, WBM_ACT_APP, "Clock");
        snprintf(st->status, sizeof(st->status), "Inserted Clock app launcher.");
    } else if (id == ID_PRE_ECHO) {
        int pos = (st->sel_ent >= 0) ? st->sel_ent + 1 : -1;
        insert_ent_after(st, pos, (uint8_t)st->sel_menu, 0, "Run Shell Echo", 0, WBM_KIND_ACTION, 0, WBM_ACT_CMD, "Echo WBMenuPrefs OK");
        snprintf(st->status, sizeof(st->status), "Inserted Shell Echo command.");
    } else if (id == ID_PRE_RX) {
        int pos = (st->sel_ent >= 0) ? st->sel_ent + 1 : -1;
        insert_ent_after(st, pos, (uint8_t)st->sel_menu, 0, "Run SysInfo ARexx", 0, WBM_KIND_ACTION, 0, WBM_ACT_REXX, "REXX:sysinfo.rexx");
        snprintf(st->status, sizeof(st->status), "Inserted ARexx SysInfo script.");
    } else if (id == ID_ACT_TEST && st->sel_ent >= 0) {
        do_use(st);
        int ci = 0, cs = -1;
        int mi = find_ent_ordinal(st, st->sel_ent, &ci, &cs);
        int rc = amiga_wb_menu_ctl(AMIGA_WBM_TRIGGER, mi, ci, cs);
        snprintf(st->status, sizeof(st->status), "Triggered (%d,%d,%d) live [rc=%d].", mi, ci, cs, rc);
    } else if (id == ID_ACT_RESET) {
        do_reset_defaults(st);
    } else if (id == ID_ACT_USE) {
        do_use(st);
    } else if (id == ID_ACT_SAVE) {
        do_save(st);
    } else if (id >= ID_MENU_BASE && id < ID_MENU_BASE + WBM_MAX_MENUS) {
        st->sel_menu = id - ID_MENU_BASE;
        select_first_ent_in_menu(st, st->sel_menu);
    } else if (id >= ID_ITEM_BASE && id < ID_ITEM_BASE + WBM_MAX_ENTRIES) {
        int ord = id - ID_ITEM_BASE;
        int seen = 0;
        for (int i = 0; i < st->ent_cnt; i++) {
            if (st->entries[i].menu_idx != st->sel_menu) continue;
            if (seen == ord) { st->sel_ent = i; break; }
            seen++;
        }
    }
    st->needs_redraw = 1;
}

static void handle_toolbar(app_st_t *st, uint16_t id) {
    int pos = (st->sel_ent >= 0) ? st->sel_ent + 1 : -1;
    switch (id) {
        case 1: handle_action(st, ID_BTN_ADDM); break;
        case 2: handle_action(st, ID_BTN_ADDI); break;
        case 3: handle_action(st, ID_BTN_ADDS); break;
        case 4:
            insert_ent_after(st, pos, (uint8_t)st->sel_menu, 0, "Toggle Opt", 0, WBM_KIND_TOGGLE, 1, WBM_ACT_SYSOPT, "backdrop");
            snprintf(st->status, sizeof(st->status), "Added Toggle (checkmark) item.");
            break;
        case 5:
            insert_ent_after(st, pos, (uint8_t)st->sel_menu, 0, "Choice A", 0, WBM_KIND_SELECTOR, 1, WBM_ACT_CMD, "Echo CHOICE_A");
            snprintf(st->status, sizeof(st->status), "Added Selector (radio) item.");
            break;
        case 6:
            insert_ent_after(st, pos, (uint8_t)st->sel_menu, 0, "---", 0, WBM_KIND_SEP, 0, WBM_ACT_NONE, "");
            snprintf(st->status, sizeof(st->status), "Added separator bar.");
            break;
        case 7: handle_action(st, ID_BTN_DELI); break;
        case 8: do_reset_defaults(st); break;
        case 9: do_use(st); break;
        case 10: do_save(st); break;
        default: break;
    }
    st->needs_redraw = 1;
}

static void handle_menu(int win, app_st_t *st, int mn, int it) {
    if (mn == 0) {
        if (it == 0) do_load_initial(st);
        else if (it == 1) do_use(st);
        else if (it == 2) do_save(st);
        else if (it == 3) { (void)save_cfg_file(st, ENV_SYS_DIR, ENV_CFG_PATH); strcpy(st->status, "Exported ENV:Sys/wbmenus.cfg"); }
        else if (it == 4) do_reset_defaults(st);
        else if (it == 5) {
            (void)amiga_wb_print_window(win, "Workbench Menu Configuration", 0, 0);
            strcpy(st->status, "Opened Print dialog (PDF default if no printer)");
        }
        else if (it == 6) st->running = 0;
    } else if (mn == 1) {
        if (it == 0) handle_action(st, ID_BTN_ADDM);
        else if (it == 1) st->focus = FOC_MENU_TITLE;
        else if (it == 2) delete_sel_menu(st);
        else if (it == 3) move_sel_menu(st, -1);
        else if (it == 4) move_sel_menu(st, 1);
    } else if (mn == 2) {
        if (it == 0) handle_toolbar(st, 2);
        else if (it == 1) handle_toolbar(st, 3);
        else if (it == 2) handle_toolbar(st, 4);
        else if (it == 3) handle_toolbar(st, 5);
        else if (it == 4) handle_toolbar(st, 6);
        else if (it == 5) delete_sel_ent(st);
        else if (it == 6) move_sel_ent(st, -1);
        else if (it == 7) move_sel_ent(st, 1);
        else if (it == 8) handle_action(st, ID_CYC_LEVEL);
    } else if (mn == 3) {
        if (it == 0) handle_action(st, ID_PRE_BD);
        else if (it == 1) handle_action(st, ID_PRE_CLK);
        else if (it == 2) handle_action(st, ID_PRE_ECHO);
        else if (it == 3) handle_action(st, ID_PRE_RX);
    } else if (mn == 4) {
        char *buf = NULL;
        size_t cap = 0;
        if (st->focus == FOC_MENU_TITLE && st->sel_menu >= 0 && st->sel_menu < st->menu_cnt) {
            buf = st->menus[st->sel_menu].title; cap = sizeof(st->menus[st->sel_menu].title);
        } else if (st->sel_ent >= 0 && st->sel_ent < st->ent_cnt) {
            menu_ent_t *e = &st->entries[st->sel_ent];
            if (st->focus == FOC_LABEL) { buf = e->label; cap = sizeof(e->label); }
            else if (st->focus == FOC_TARGET) { buf = e->target; cap = sizeof(e->target); }
        }
        if (buf && cap > 1) {
            if (it == 0) {
                (void)amiga_clip_write_ex(0, buf, (unsigned long)strlen(buf), 0, "WBMenuPrefs");
                buf[0] = '\0';
                strcpy(st->status, "Cut field to clipboard");
            } else if (it == 1) {
                (void)amiga_clip_write_ex(0, buf, (unsigned long)strlen(buf), 0, "WBMenuPrefs");
                strcpy(st->status, "Copied field to clipboard");
            } else if (it == 2) {
                char clip[160];
                int n = amiga_clip_read(0, clip, sizeof(clip) - 1);
                if (n > 0) {
                    clip[n] = '\0';
                    strncpy(buf, clip, cap - 1);
                    buf[cap - 1] = '\0';
                    strcpy(st->status, "Pasted from clipboard");
                }
            }
        }
    }
    st->needs_redraw = 1;
}

static void handle_key_char(app_st_t *st, int ch) {
    char *buf = NULL;
    size_t cap = 0;
    if (st->focus == FOC_MENU_TITLE && st->sel_menu >= 0 && st->sel_menu < st->menu_cnt) {
        buf = st->menus[st->sel_menu].title; cap = sizeof(st->menus[st->sel_menu].title);
    } else if (st->sel_ent >= 0 && st->sel_ent < st->ent_cnt) {
        menu_ent_t *e = &st->entries[st->sel_ent];
        if (st->focus == FOC_LABEL) { buf = e->label; cap = sizeof(e->label); }
        else if (st->focus == FOC_TARGET) { buf = e->target; cap = sizeof(e->target); }
        else if (st->focus == FOC_SHORTCUT) {
            if (ch == '\b' || ch == 127) e->shortcut = 0;
            else if (ch >= 33 && ch < 127 && ch != '|') e->shortcut = (char)toupper(ch);
            st->dirty = 1; st->needs_redraw = 1;
            return;
        }
    }
    if (!buf) return;
    size_t len = strlen(buf);
    if (ch == '\b' || ch == 127) {
        if (len > 0) buf[len - 1] = '\0';
        st->dirty = 1;
    } else if (ch == '\r' || ch == '\n') {
        st->focus = (st->focus % 4) + 1;
    } else if (ch >= 32 && ch < 127 && ch != '|' && len + 1 < cap) {
        buf[len] = (char)ch;
        buf[len + 1] = '\0';
        st->dirty = 1;
    }
    st->needs_redraw = 1;
}

/* ==================== Renderer ==================== */
static void render_gui(int win, app_st_t *st) {
    st->hit_cnt = 0;
    rect_f(0, 0, g_w, g_h, COL_BG);

    /* Pane 1: MENUS (left) */
    int p1x = 8, p1y = 8, p1w = 206, p1h = g_h - 56;
    rect_f(p1x, p1y, p1w, p1h, COL_PANEL);
    rect_o(p1x, p1y, p1w, p1h, COL_BORDER);
    rect_f(p1x + 1, p1y + 1, p1w - 2, 24, COL_PANEL_HDR);
    char hdr1[40];
    snprintf(hdr1, sizeof(hdr1), "MENUS (%d/%d)", st->menu_cnt, WBM_MAX_MENUS);
    draw_str(p1x + 8, p1y + 5, hdr1, COL_ACCENT, 24);

    int mrows = (p1h - 62) / 22;
    if (mrows < 1) mrows = 1;
    if (st->sel_menu >= st->menu_scroll + mrows) st->menu_scroll = st->sel_menu - mrows + 1;
    if (st->sel_menu < st->menu_scroll) st->menu_scroll = st->sel_menu;
    for (int r = 0; r < mrows; r++) {
        int mi = st->menu_scroll + r;
        if (mi >= st->menu_cnt) break;
        int ry = p1y + 28 + r * 22;
        int sel = (mi == st->sel_menu);
        rect_f(p1x + 4, ry, p1w - 8, 20, sel ? COL_SEL_BG : ((r & 1) ? 0xFF243040U : COL_PANEL));
        char rowt[36];
        snprintf(rowt, sizeof(rowt), "%d. %s", mi + 1, st->menus[mi].title);
        draw_str(p1x + 8, ry + 2, rowt, sel ? COL_SEL_FG : COL_TEXT, 20);
        char cnts[8];
        snprintf(cnts, sizeof(cnts), "%d", count_ents_in_menu(st, mi));
        draw_str(p1x + p1w - 26, ry + 2, cnts, sel ? COL_SEL_FG : COL_TEXT_DIM, 3);
        add_hit(st, p1x + 4, ry, p1w - 8, 20, ID_MENU_BASE + mi);
    }
    int b1y = p1y + p1h - 30;
    draw_btn(st, p1x + 6,   b1y, 58, 24, "+Menu", COL_BTN_PRI, ID_BTN_ADDM);
    draw_btn(st, p1x + 68,  b1y, 46, 24, "Del",   COL_BTN_WARN, ID_BTN_DELM);
    draw_btn(st, p1x + 118, b1y, 38, 24, "<",     COL_BTN_BG, ID_BTN_MOVML);
    draw_btn(st, p1x + 160, b1y, 38, 24, ">",     COL_BTN_BG, ID_BTN_MOVMR);

    /* Pane 2: ITEMS & SUB-ITEMS (middle) */
    int p2x = 222, p2y = 8, p2w = 320, p2h = g_h - 56;
    rect_f(p2x, p2y, p2w, p2h, COL_PANEL);
    rect_o(p2x, p2y, p2w, p2h, COL_BORDER);
    rect_f(p2x + 1, p2y + 1, p2w - 2, 24, COL_PANEL_HDR);
    char hdr2[48];
    int mcnt = count_ents_in_menu(st, st->sel_menu);
    snprintf(hdr2, sizeof(hdr2), "ITEMS: %s (%d)", st->menus[st->sel_menu].title, mcnt);
    draw_str(p2x + 8, p2y + 5, hdr2, COL_ACCENT, 32);
    draw_btn(st, p2x + p2w - 50, p2y + 3, 22, 18, "^", COL_BTN_BG, ID_BTN_ISCRU);
    draw_btn(st, p2x + p2w - 25, p2y + 3, 22, 18, "v", COL_BTN_BG, ID_BTN_ISCRD);

    int irows = (p2h - 62) / 22;
    if (irows < 1) irows = 1;
    int max_scr = (mcnt > irows) ? (mcnt - irows) : 0;
    if (st->item_scroll > max_scr) st->item_scroll = max_scr;
    if (st->item_scroll < 0) st->item_scroll = 0;

    /* Ensure selected item is visible */
    int sel_ord = -1;
    int ord = 0;
    for (int i = 0; i < st->ent_cnt; i++) {
        if (st->entries[i].menu_idx != st->sel_menu) continue;
        if (i == st->sel_ent) sel_ord = ord;
        ord++;
    }
    if (sel_ord >= 0) {
        if (sel_ord < st->item_scroll) st->item_scroll = sel_ord;
        if (sel_ord >= st->item_scroll + irows) st->item_scroll = sel_ord - irows + 1;
    }

    ord = 0;
    int drawn = 0;
    for (int i = 0; i < st->ent_cnt && drawn < irows; i++) {
        if (st->entries[i].menu_idx != st->sel_menu) continue;
        if (ord < st->item_scroll) { ord++; continue; }
        const menu_ent_t *e = &st->entries[i];
        int ry = p2y + 28 + drawn * 22;
        int sel = (i == st->sel_ent);
        rect_f(p2x + 4, ry, p2w - 8, 20, sel ? COL_SEL_BG : ((drawn & 1) ? 0xFF243040U : COL_PANEL));
        if (e->kind == WBM_KIND_SEP) {
            rect_f(p2x + 12, ry + 9, p2w - 56, 2, sel ? COL_SEL_FG : COL_BORDER_HI);
            draw_str(p2x + p2w - 38, ry + 2, "SEP", COL_TEXT_DIM, 3);
        } else {
            int tx = p2x + 8 + (e->is_sub ? 16 : 0);
            if (e->is_sub) draw_str(p2x + 8, ry + 2, "->", sel ? COL_SEL_FG : COL_TEXT_DIM, 2);
            if (e->kind == WBM_KIND_TOGGLE) {
                draw_str(tx, ry + 2, e->checked ? "[*]" : "[ ]", e->checked ? COL_TICK : COL_TEXT_DIM, 3);
                tx += 26;
            } else if (e->kind == WBM_KIND_SELECTOR) {
                draw_str(tx, ry + 2, e->checked ? "(o)" : "( )", e->checked ? COL_TICK : COL_TEXT_DIM, 3);
                tx += 26;
            }
            int avail = (p2x + p2w - 48 - tx) / WBM_CHAR_W;
            if (avail < 4) avail = 4;
            draw_str(tx, ry + 2, e->label, sel ? COL_SEL_FG : COL_TEXT, avail);
            uint32_t bcol = COL_BADGE_INT;
            const char *btxt = "INT";
            if (e->act_type == WBM_ACT_NONE) { bcol = 0xFF334155U; btxt = e->is_sub ? "---" : "HDR"; }
            else if (e->act_type == WBM_ACT_SYSOPT) { bcol = COL_BADGE_OPT; btxt = "OPT"; }
            else if (e->act_type == WBM_ACT_APP) { bcol = COL_BADGE_APP; btxt = "APP"; }
            else if (e->act_type == WBM_ACT_CMD) { bcol = COL_BADGE_CMD; btxt = "CMD"; }
            else if (e->act_type == WBM_ACT_REXX) { bcol = COL_BADGE_ARX; btxt = "ARX"; }
            rect_f(p2x + p2w - 38, ry + 2, 32, 16, bcol);
            draw_str(p2x + p2w - 34, ry + 2, btxt, COL_SEL_FG, 3);
        }
        add_hit(st, p2x + 4, ry, p2w - 8, 20, ID_ITEM_BASE + ord);
        ord++;
        drawn++;
    }
    int b2y = p2y + p2h - 30;
    draw_btn(st, p2x + 6,   b2y, 58, 24, "+Item", COL_BTN_PRI, ID_BTN_ADDI);
    draw_btn(st, p2x + 68,  b2y, 56, 24, "+Sub",  COL_BTN_BG, ID_BTN_ADDS);
    draw_btn(st, p2x + 128, b2y, 54, 24, "Del",   COL_BTN_WARN, ID_BTN_DELI);
    draw_btn(st, p2x + 186, b2y, 60, 24, "Up",    COL_BTN_BG, ID_BTN_MOVIU);
    draw_btn(st, p2x + 250, b2y, 62, 24, "Down",  COL_BTN_BG, ID_BTN_MOVID);

    /* Pane 3: INSPECTOR (right) */
    int p3x = 550, p3y = 8, p3w = g_w - 558, p3h = g_h - 56;
    rect_f(p3x, p3y, p3w, p3h, COL_PANEL);
    rect_o(p3x, p3y, p3w, p3h, COL_BORDER);
    rect_f(p3x + 1, p3y + 1, p3w - 2, 24, COL_PANEL_HDR);
    draw_str(p3x + 8, p3y + 5, "INSPECTOR", COL_ACCENT, 20);

    int ix = p3x + 12;
    int iw = p3w - 24;
    int iy = p3y + 34;

    draw_str(ix, iy, "Menu Title:", COL_TEXT_DIM, 20);
    iy += 18;
    draw_field(st, ix, iy, iw, 24, st->menus[st->sel_menu].title, FOC_MENU_TITLE, ID_FOC_MTITLE);
    iy += 34;

    rect_f(ix, iy, iw, 1, COL_BORDER);
    iy += 10;

    if (st->sel_ent >= 0 && st->sel_ent < st->ent_cnt) {
        menu_ent_t *e = &st->entries[st->sel_ent];
        draw_str(ix, iy, "Item Label:", COL_TEXT_DIM, 20);
        draw_str(ix + iw - 74, iy, "Hotkey:", COL_TEXT_DIM, 8);
        iy += 18;
        draw_field(st, ix, iy, iw - 82, 24, e->label, FOC_LABEL, ID_FOC_LABEL);
        char scb[4] = { e->shortcut ? e->shortcut : '\0', '\0', '\0', '\0' };
        draw_field(st, ix + iw - 74, iy, 74, 24, scb, FOC_SHORTCUT, ID_FOC_SC);
        iy += 34;

        draw_str(ix, iy, "Level:", COL_TEXT_DIM, 10);
        draw_str(ix + 128, iy, "Item Kind:", COL_TEXT_DIM, 14);
        iy += 18;
        draw_btn(st, ix, iy, 118, 24, e->is_sub ? "Sub-Item" : "Top Item", COL_BTN_BG, ID_CYC_LEVEL);
        draw_btn(st, ix + 128, iy, iw - 128, 24, kind_label(e->kind), COL_BTN_BG, ID_CYC_KIND);
        iy += 34;

        draw_str(ix, iy, "Tick / State:", COL_TEXT_DIM, 14);
        draw_str(ix + 128, iy, "Action Type:", COL_TEXT_DIM, 14);
        iy += 18;
        draw_btn(st, ix, iy, 118, 24,
                 (e->kind == WBM_KIND_TOGGLE || e->kind == WBM_KIND_SELECTOR) ? (e->checked ? "Checked [x]" : "Unchecked [ ]") : "N/A",
                 (e->checked && (e->kind == WBM_KIND_TOGGLE || e->kind == WBM_KIND_SELECTOR)) ? COL_BTN_OK : COL_BTN_BG,
                 ID_CYC_CHK);
        draw_btn(st, ix + 128, iy, iw - 128, 24, act_label(e->act_type), COL_BTN_BG, ID_CYC_ACT);
        iy += 34;

        draw_str(ix, iy, "Target (SysOpt / App / Cmd / ARexx):", COL_TEXT_DIM, 42);
        iy += 18;
        draw_field(st, ix, iy, iw, 24, e->target, FOC_TARGET, ID_FOC_TARGET);
        iy += 28;
        draw_str(ix, iy, "Tip: %STATE% -> 1/0; ENV:WBMENU_STATE set", COL_TEXT_DIM, 44);
        iy += 26;
    } else {
        draw_str(ix, iy + 20, "No entry selected. Click +Item or +Sub.", COL_TEXT_DIM, 40);
        iy += 196;
    }

    rect_f(ix, iy, iw, 1, COL_BORDER);
    iy += 10;
    draw_str(ix, iy, "Quick Presets (insert into active menu):", COL_ACCENT, 42);
    iy += 20;
    int pw = (iw - 12) / 4;
    draw_btn(st, ix,                iy, pw, 24, "Backdrop", COL_BADGE_OPT, ID_PRE_BD);
    draw_btn(st, ix + pw + 4,       iy, pw, 24, "Clock",    COL_BADGE_APP, ID_PRE_CLK);
    draw_btn(st, ix + (pw + 4) * 2, iy, pw, 24, "Echo",     COL_BADGE_CMD, ID_PRE_ECHO);
    draw_btn(st, ix + (pw + 4) * 3, iy, pw, 24, "SysInfo",  COL_BADGE_ARX, ID_PRE_RX);
    iy += 36;

    draw_str(ix, iy, "Live Workbench Actions:", COL_ACCENT, 30);
    iy += 20;
    draw_btn(st, ix, iy, 174, 28, "Test Selected Item", COL_BTN_BG, ID_ACT_TEST);
    draw_btn(st, ix + 182, iy, iw - 182, 28, "Reset to Default", COL_BTN_WARN, ID_ACT_RESET);
    iy += 36;
    draw_btn(st, ix, iy, 174, 30, "Use (Apply Live)", COL_BTN_PRI, ID_ACT_USE);
    draw_btn(st, ix + 182, iy, iw - 182, 30, "Save (ENVARC:)", COL_BTN_OK, ID_ACT_SAVE);

    /* Status bar */
    int sy = g_h - 40;
    rect_f(0, sy, g_w, 40, COL_PANEL_HDR);
    rect_f(0, sy, g_w, 1, COL_BORDER);
    draw_str(12, sy + 4, st->status, st->dirty ? 0xFFFDE047U : COL_TEXT, (g_w - 24) / WBM_CHAR_W);
    char foot[128];
    snprintf(foot, sizeof(foot), "Menus: %d | Entries: %d | Config: ENV:Sys/wbmenus.cfg & ENVARC:Sys/wbmenus.cfg | %s",
             st->menu_cnt, st->ent_cnt, st->dirty ? "MODIFIED" : "SAVED");
    draw_str(12, sy + 21, foot, COL_TEXT_DIM, (g_w - 24) / WBM_CHAR_W);

    (void)amiga_wb_win_blit(win, g_fb, (unsigned long)g_w, (unsigned long)g_h);
    st->needs_redraw = 0;
}

/* ==================== ARexx Command Handler ==================== */
static int handle_rexx_cmd(app_st_t *st, const char *cmd, char *res, size_t rsz) {
    if (!cmd || !cmd[0]) { snprintf(res, rsz, "ERR empty"); return 10; }
    char verb[32];
    size_t vi = 0;
    const char *p = cmd;
    while (*p == ' ' || *p == '\t') p++;
    while (*p && *p != ' ' && *p != '\t' && vi + 1 < sizeof(verb)) verb[vi++] = *p++;
    verb[vi] = '\0';
    while (*p == ' ' || *p == '\t') p++;

    if (strcasecmp(verb, "STATUS") == 0) {
        snprintf(res, rsz, "MENUS=%d ENTRIES=%d SEL_MENU=%d SEL_ENT=%d DIRTY=%d",
                 st->menu_cnt, st->ent_cnt, st->sel_menu, st->sel_ent, st->dirty);
        return 0;
    }
    if (strcasecmp(verb, "MENUS") == 0) {
        size_t o = 0; res[0] = '\0';
        for (int m = 0; m < st->menu_cnt; m++) {
            int n = snprintf(res + o, rsz - o, "%s%s", m > 0 ? "," : "", st->menus[m].title);
            if (n <= 0 || o + (size_t)n >= rsz) break;
            o += (size_t)n;
        }
        return 0;
    }
    if (strcasecmp(verb, "SELECTMENU") == 0) {
        int idx = atoi(p);
        if (idx < 0 || idx >= st->menu_cnt) { snprintf(res, rsz, "ERR bad menu"); return 10; }
        st->sel_menu = idx; select_first_ent_in_menu(st, idx); st->needs_redraw = 1;
        snprintf(res, rsz, "OK %d %s", idx, st->menus[idx].title);
        return 0;
    }
    if (strcasecmp(verb, "SELECTITEM") == 0) {
        int ti = atoi(p);
        const char *q = strchr(p, ' ');
        int ts = q ? atoi(q + 1) : -1;
        int ci = -1, cs = -1;
        for (int i = 0; i < st->ent_cnt; i++) {
            if (st->entries[i].menu_idx != st->sel_menu) continue;
            if (!st->entries[i].is_sub) { ci++; cs = -1; if (ci == ti && ts < 0) { st->sel_ent = i; st->needs_redraw = 1; snprintf(res, rsz, "OK %d", i); return 0; } }
            else { cs++; if (ci == ti && cs == ts) { st->sel_ent = i; st->needs_redraw = 1; snprintf(res, rsz, "OK %d", i); return 0; } }
        }
        snprintf(res, rsz, "ERR item not found"); return 10;
    }
    if (strcasecmp(verb, "ADDMENU") == 0) {
        if (!*p || st->menu_cnt >= WBM_MAX_MENUS) { snprintf(res, rsz, "ERR cannot add menu"); return 10; }
        st_add_menu(st, p);
        st->sel_menu = st->menu_cnt - 1;
        st->sel_ent = -1;
        st->dirty = 1; st->needs_redraw = 1;
        snprintf(res, rsz, "OK %d %s", st->sel_menu, st->menus[st->sel_menu].title);
        return 0;
    }
    if (strcasecmp(verb, "RENAMEMENU") == 0) {
        int idx = atoi(p);
        const char *q = strchr(p, ' ');
        if (!q || idx < 0 || idx >= st->menu_cnt) { snprintf(res, rsz, "ERR usage"); return 10; }
        while (*q == ' ') q++;
        strncpy(st->menus[idx].title, q, sizeof(st->menus[idx].title) - 1);
        st->dirty = 1; st->needs_redraw = 1;
        snprintf(res, rsz, "OK %d %s", idx, st->menus[idx].title);
        return 0;
    }
    if (strcasecmp(verb, "DELMENU") == 0) {
        st->sel_menu = atoi(p);
        delete_sel_menu(st);
        snprintf(res, rsz, "OK MENUS=%d", st->menu_cnt);
        return 0;
    }
    if (strcasecmp(verb, "ADDITEM") == 0 || strcasecmp(verb, "ADDSUB") == 0) {
        uint8_t is_sub = (strcasecmp(verb, "ADDSUB") == 0) ? 1U : 0U;
        char copy[220];
        strncpy(copy, p, sizeof(copy) - 1); copy[sizeof(copy) - 1] = '\0';
        char *f[8] = { NULL };
        int nf = split_pipe(copy, f, 8);
        if (nf < 1 || !f[0][0]) { snprintf(res, rsz, "ERR empty label"); return 10; }
        char sc = (nf >= 2 && f[1] && f[1][0]) ? f[1][0] : 0;
        uint8_t kind = (nf >= 3) ? parse_kind(f[2]) : WBM_KIND_ACTION;
        uint8_t chk = (nf >= 4 && f[3] && atoi(f[3]) != 0) ? 1U : 0U;
        uint8_t act = (nf >= 5) ? parse_act(f[4]) : WBM_ACT_NONE;
        const char *tgt = (nf >= 6 && f[5]) ? f[5] : "";
        int pos = (st->sel_ent >= 0) ? st->sel_ent + 1 : -1;
        insert_ent_after(st, pos, (uint8_t)st->sel_menu, is_sub, f[0], sc, kind, chk, act, tgt);
        if (kind == WBM_KIND_SELECTOR && chk) sync_selector_checked(st, st->sel_ent);
        snprintf(res, rsz, "OK %d %s", st->sel_ent, st->entries[st->sel_ent].label);
        return 0;
    }
    if (strcasecmp(verb, "SETITEM") == 0 && st->sel_ent >= 0) {
        char copy[220];
        strncpy(copy, p, sizeof(copy) - 1); copy[sizeof(copy) - 1] = '\0';
        char *f[8] = { NULL };
        int nf = split_pipe(copy, f, 8);
        menu_ent_t *e = &st->entries[st->sel_ent];
        if (nf >= 1 && f[0][0]) strncpy(e->label, f[0], sizeof(e->label) - 1);
        if (nf >= 2) e->shortcut = f[1][0];
        if (nf >= 3 && f[2][0]) e->kind = parse_kind(f[2]);
        if (nf >= 4 && f[3][0]) e->checked = atoi(f[3]) ? 1U : 0U;
        if (nf >= 5 && f[4][0]) e->act_type = parse_act(f[4]);
        if (nf >= 6) strncpy(e->target, f[5], sizeof(e->target) - 1);
        if (e->kind == WBM_KIND_SELECTOR && e->checked) sync_selector_checked(st, st->sel_ent);
        st->dirty = 1; st->needs_redraw = 1;
        snprintf(res, rsz, "OK %s", e->label);
        return 0;
    }
    if (strcasecmp(verb, "DELITEM") == 0) { delete_sel_ent(st); snprintf(res, rsz, "OK"); return 0; }
    if (strcasecmp(verb, "MOVEITEM") == 0) { move_sel_ent(st, strcasecmp(p, "UP") == 0 ? -1 : 1); snprintf(res, rsz, "OK"); return 0; }
    if (strcasecmp(verb, "USE") == 0) { do_use(st); snprintf(res, rsz, "OK MENUS=%d", st->menu_cnt); return 0; }
    if (strcasecmp(verb, "SAVE") == 0) { do_save(st); snprintf(res, rsz, "OK MENUS=%d", st->menu_cnt); return 0; }
    if (strcasecmp(verb, "RESET") == 0) { do_reset_defaults(st); snprintf(res, rsz, "OK MENUS=%d", st->menu_cnt); return 0; }
    if (strcasecmp(verb, "PREVIEW") == 0) {
        int mi = *p ? atoi(p) : -1;
        int rc = amiga_wb_menu_ctl(AMIGA_WBM_SHOW, mi, 0, 0);
        snprintf(res, rsz, "OK SHOW=%d RC=%d", mi, rc);
        return 0;
    }
    if (strcasecmp(verb, "QUIT") == 0) { st->running = 0; snprintf(res, rsz, "OK"); return 0; }
    snprintf(res, rsz, "ERR unknown verb %s", verb);
    return 10;
}

/* ==================== Self-Test ==================== */
static int run_self_test(void) {
    static app_st_t st;
    memset(&st, 0, sizeof(st));
    st_populate_defaults(&st);
    int fail = 0;
    if (st.menu_cnt != 8) { printf("FAIL: default menu_cnt=%d != 8\n", st.menu_cnt); fail++; }
    if (strcmp(st.menus[0].title, "Workbench") != 0) { printf("FAIL: menu 0 title\n"); fail++; }
    if (strcmp(st.menus[7].title, "Demos") != 0) { printf("FAIL: menu 7 title\n"); fail++; }

    char res[256];
    handle_rexx_cmd(&st, "ADDMENU Custom", res, sizeof(res));
    if (st.menu_cnt != 9) { printf("FAIL: ADDMENU cnt=%d\n", st.menu_cnt); fail++; }
    handle_rexx_cmd(&st, "ADDITEM Toggle Opt|T|toggle|1|sysopt|backdrop", res, sizeof(res));
    handle_rexx_cmd(&st, "ADDITEM Mode A||selector|1|cmd|Echo A", res, sizeof(res));
    handle_rexx_cmd(&st, "ADDITEM Mode B||selector|1|cmd|Echo B", res, sizeof(res));
    handle_rexx_cmd(&st, "ADDITEM ---||sep|0|none|", res, sizeof(res));
    handle_rexx_cmd(&st, "ADDITEM Run Clock||action|0|app|Clock", res, sizeof(res));
    handle_rexx_cmd(&st, "ADDITEM Echo Test||action|0|cmd|Echo OK", res, sizeof(res));
    handle_rexx_cmd(&st, "ADDITEM SysInfo||action|0|rexx|REXX:sysinfo.rexx", res, sizeof(res));
    if (count_ents_in_menu(&st, 8) != 7) { printf("FAIL: custom ent count=%d\n", count_ents_in_menu(&st, 8)); fail++; }

    /* Verify mutual exclusion cleared Mode A when Mode B checked */
    int found_a = -1, found_b = -1;
    for (int i = 0; i < st.ent_cnt; i++) {
        if (st.entries[i].menu_idx != 8) continue;
        if (strcmp(st.entries[i].label, "Mode A") == 0) found_a = st.entries[i].checked;
        if (strcmp(st.entries[i].label, "Mode B") == 0) found_b = st.entries[i].checked;
    }
    if (found_a != 0 || found_b != 1) { printf("FAIL: mutex A=%d B=%d\n", found_a, found_b); fail++; }

    /* Round-trip serialize/parse via /tmp */
    if (save_cfg_file(&st, "/tmp", "/tmp/wbmenus_test.cfg") != 0) { printf("FAIL: save\n"); fail++; }
    static app_st_t st2;
    memset(&st2, 0, sizeof(st2));
    if (load_cfg_file(&st2, "/tmp/wbmenus_test.cfg") != 0) { printf("FAIL: load\n"); fail++; }
    if (st2.menu_cnt != 9 || st2.ent_cnt != st.ent_cnt) { printf("FAIL: roundtrip %d/%d\n", st2.menu_cnt, st2.ent_cnt); fail++; }
    (void)unlink("/tmp/wbmenus_test.cfg");

    /* Reset restores only original 8 menus */
    st_populate_defaults(&st2);
    if (st2.menu_cnt != 8) { printf("FAIL: reset cnt=%d\n", st2.menu_cnt); fail++; }

    if (fail == 0) {
        printf("[WBMENUPREFS-SELFTEST] PASS menus=8 custom=9 entries=%d roundtrip=OK mutex=OK reset=OK\n", st.ent_cnt);
        return 0;
    }
    printf("[WBMENUPREFS-SELFTEST] FAIL count=%d\n", fail);
    return 1;
}

/* ==================== Main Entry ==================== */
int main(int argc, char **argv) {
    int self_test = 0, reset_only = 0, hold_ms = 0;
    const char *rx_cmds[24];
    int n_rx = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) self_test = 1;
        else if (strcmp(argv[i], "--reset-defaults") == 0) reset_only = 1;
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--rexx-cmd") == 0 && i + 1 < argc && n_rx < 24) rx_cmds[n_rx++] = argv[++i];
    }
    if (self_test) return run_self_test();

    static app_st_t st;
    memset(&st, 0, sizeof(st));
    st.running = 1;
    st.needs_redraw = 1;
    if (reset_only) {
        do_reset_defaults(&st);
        printf("[WBMENUPREFS-RESET] %s\n", st.status);
        return 0;
    }

    do_load_initial(&st);
    for (int i = 0; i < n_rx && st.running; i++) {
        char res[256]; res[0] = '\0';
        int rc = handle_rexx_cmd(&st, rx_cmds[i], res, sizeof(res));
        printf("[WBMENUPREFS-RX] %s => rc=%d res=%s\n", rx_cmds[i], rc, res);
    }
    fflush(stdout);
    if (!st.running) return 0;

    if (ensure_fb(WBM_INIT_W, WBM_INIT_H - WBM_CHROME_H) != 0) return 1;
    int win = amiga_wb_win_open("Workbench Menu Editor (WBMenuPrefs)", WBM_INIT_W, WBM_INIT_H, AMIGA_WB_WIN_MENU);
    if (win < 0) {
        printf("[WBMENUPREFS] No Workbench window; menus=%d entries=%d\n", st.menu_cnt, st.ent_cnt);
        return 0;
    }
    setup_chrome(win);

    char rx_name[32] = { 0 };
    int rx_h = amiga_rexx_port_open("WBMENUPREFS", rx_name, sizeof(rx_name));
    render_gui(win, &st);
    printf("[WBMENUPREFS-READY] port=%s menus=%d entries=%d\n", rx_h >= 0 ? rx_name : "none", st.menu_cnt, st.ent_cnt);
    fflush(stdout);

    uint32_t t0 = now_ms();
    while (st.running) {
        if (hold_ms > 0 && (int)(now_ms() - t0) >= hold_ms) break;
        if (rx_h >= 0) {
            char rx_cmd[512], rx_res[256];
            int mid = amiga_rexx_port_poll(rx_h, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                int rrc = handle_rexx_cmd(&st, rx_cmd, rx_res, sizeof(rx_res));
                amiga_rexx_port_reply(rx_h, mid, rrc, rx_res);
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 30) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                st.running = 0;
            } else if (ev.type == AMIGA_WB_EV_RESIZE) {
                if (ev.w >= 640 && ev.h >= 420 && ((int)ev.w != g_w || (int)ev.h != g_h)) {
                    ensure_fb((int)ev.w, (int)ev.h);
                    st.needs_redraw = 1;
                }
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                handle_toolbar(&st, (uint16_t)ev.code);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                handle_menu(win, &st, (int)(ev.code & 0x1FU), (int)((ev.code >> 5) & 0x3FU));
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                for (int i = st.hit_cnt - 1; i >= 0; i--) {
                    const hit_box_t *h = &st.hits[i];
                    if (ev.x >= h->x && ev.x < h->x + h->w && ev.y >= h->y && ev.y < h->y + h->h) {
                        handle_action(&st, h->id);
                        break;
                    }
                }
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                handle_key_char(&st, (int)(ev.code & 0xFFU));
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                if (ev.code == 0x4C && st.sel_ent > 0) {
                    for (int k = st.sel_ent - 1; k >= 0; k--) {
                        if (st.entries[k].menu_idx == st.sel_menu) { st.sel_ent = k; break; }
                    }
                    st.needs_redraw = 1;
                } else if (ev.code == 0x4D && st.sel_ent >= 0) {
                    for (int k = st.sel_ent + 1; k < st.ent_cnt; k++) {
                        if (st.entries[k].menu_idx == st.sel_menu) { st.sel_ent = k; break; }
                    }
                    st.needs_redraw = 1;
                } else if (ev.code == 0x41) {
                    handle_key_char(&st, '\b');
                }
            }
        }
        if (st.needs_redraw) render_gui(win, &st);
    }

    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    amiga_wb_win_close(win);
    free(g_fb);
    return 0;
}
