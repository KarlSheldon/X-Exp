/* AmI x64 Opus - Directory Opus style dual-panel file manager for AmI x64 / AmigaOS 68k
 * Features:
 *   - Window-attached pull-down menus & docked top GlowIcon toolbar (toolbar.library)
 *   - Side-by-side dual lister panels with volume bars, editable path bars, sort & multi-select
 *   - Definable 4-page x 16-button (64 total) bottom button bank saved to ENV:/ENVARC:Sys/aixopus.cfg
 *   - Full in-app Button Editor supporting BUILTIN ops, SHELL commands, AREXX scripts, and APP launches
 *     with placeholders {f}, {F}, {n}, {s}, {d}, {u}
 *   - ARexx automation port (AIXOPUS.1)
 */
#define _POSIX_C_SOURCE 200809L
#include "opus.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

/* Hit-box IDs */
enum {
    HID_NONE = 0,
    HID_PANE_HDR_L = 10,
    HID_PANE_HDR_R,
    HID_PATH_L,
    HID_PATH_R,
    HID_PARENT_L,
    HID_PARENT_R,
    HID_SORT_L,
    HID_SORT_R,
    HID_VOL_L,       /* aux = vol index */
    HID_VOL_R,
    HID_ROW_L,       /* aux = entry index */
    HID_ROW_R,
    HID_SCR_UP_L,
    HID_SCR_DN_L,
    HID_SCR_UP_R,
    HID_SCR_DN_R,
    HID_BANK_TAB,    /* aux = 0..3 */
    HID_BANK_EDIT_TG,
    HID_BANK_SAVE,
    HID_BANK_RESET,
    HID_BANK_BTN,    /* aux = global btn idx 0..63 */
    /* Modal controls */
    HID_M_OK = 100,
    HID_M_CANCEL,
    HID_M_FIELD,     /* aux = field idx */
    HID_M_BTYPE,     /* cycle OPUS_ACT_* */
    HID_M_BSWATCH,   /* aux = swatch idx */
    HID_M_BFLAG,     /* aux = OPUS_BF_* */
    HID_M_BTEST,
    HID_M_BCLEAR,
    HID_M_VHEX,
    HID_M_VUP,
    HID_M_VDN,
    HID_M_PBIT       /* aux = chmod bit */
};

static uint32_t *g_fb = NULL;
static size_t g_fb_cap = 0;
static int g_w = OPUS_INIT_W;
static int g_h = OPUS_INIT_H - OPUS_CHROME_H;

static const struct { const char *lbl, *path; } g_vols[6] = {
    { "SYS:", "/sys" },
    { "RAM:", "/ram" },
    { "DH0:", "/sys" },
    { "DH1:", "/mnt/dh1" },
    { "GDR:", "/mnt/gdrive" },
    { "/",    "/" }
};

static const char *g_act_names[4] = { "BUILTIN", "SHELL", "AREXX", "APP" };
static const uint32_t g_act_cols[4] = { 0xFF38BDF8U, 0xFFFBBF24U, 0xFFC084FCU, 0xFF4ADE80U };
static const char *g_bank_names[OPUS_BANK_PAGES] = { "B1:FileOps", "B2:Apps/Rx", "B3:User", "B4:User" };
static const char *g_sort_names[4] = { "Name", "Size", "Date", "Type" };

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static int ensure_fb(int w, int h) {
    if (w < OPUS_MIN_W) w = OPUS_MIN_W;
    if (w > 1280) w = 1280;
    if (h < OPUS_MIN_H - OPUS_CHROME_H) h = OPUS_MIN_H - OPUS_CHROME_H;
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

static void rect_dim(int x, int y, int w, int h) {
    if (!g_fb) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > g_w) w = g_w - x;
    if (y + h > g_h) h = g_h - y;
    for (int yy = 0; yy < h; yy++) {
        uint32_t *row = g_fb + (y + yy) * g_w + x;
        for (int xx = 0; xx < w; xx++) {
            uint32_t p = row[xx];
            uint32_t r = ((p >> 16) & 0xFFU) >> 1;
            uint32_t g = ((p >> 8) & 0xFFU) >> 1;
            uint32_t b = (p & 0xFFU) >> 1;
            row[xx] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }
}

static void rect_bevel(int x, int y, int w, int h, uint32_t bg, uint32_t hi, uint32_t lo) {
    rect_f(x, y, w, h, bg);
    rect_f(x, y, w, 1, hi);
    rect_f(x, y, 1, h, hi);
    rect_f(x, y + h - 1, w, 1, lo);
    rect_f(x + w - 1, y, 1, h, lo);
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
        x += OPUS_CHAR_W;
        n++;
    }
}

static void draw_str_c(int x, int y, int w, const char *s, uint32_t col) {
    if (!s) return;
    int maxc = (w - 4) / OPUS_CHAR_W;
    if (maxc < 1) return;
    int l = (int)strlen(s);
    if (l > maxc) l = maxc;
    int tx = x + (w - l * OPUS_CHAR_W) / 2;
    draw_str(tx, y, s, col, maxc);
}

static void add_hit(opus_app_t *app, int x, int y, int w, int h, int id, int aux) {
    if (app->hit_cnt < OPUS_MAX_HITS) {
        opus_hit_t *ht = &app->hits[app->hit_cnt++];
        ht->x = x; ht->y = y; ht->w = w; ht->h = h; ht->id = id; ht->aux = aux;
    }
}

static void draw_btn(opus_app_t *app, int x, int y, int w, int h, const char *lbl,
                     uint32_t bg, uint32_t fg, int id, int aux) {
    rect_bevel(x, y, w, h, bg, COL_BEVEL_HI, COL_BEVEL_LO);
    draw_str_c(x, y + (h - OPUS_CHAR_H) / 2, w, lbl, fg);
    if (id != HID_NONE) add_hit(app, x, y, w, h, id, aux);
}

/* ==================== Window Chrome: Pull-Down Menus & Top GlowIcon Toolbar ==================== */
static void sync_edit_tb_tile(opus_app_t *app) {
    if (app->win < 0) return;
    unsigned long fl = 0x0014UL | (app->edit_bank_mode ? 0x0008UL : 0UL);
    (void)amiga_wb_win_chrome(app->win, 4, (void *)(uintptr_t)OTB_EDIT_BANK, fl);
}

static void setup_chrome(opus_app_t *app) {
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 6;
    strcpy(ms.menu_titles[0], "Project");
    strcpy(ms.menu_titles[1], "Files");
    strcpy(ms.menu_titles[2], "Listers");
    strcpy(ms.menu_titles[3], "Buttons");
    strcpy(ms.menu_titles[4], "Tools");
    strcpy(ms.menu_titles[5], "Edit");
    int k = 0;
    /* Project (0) */
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open Selected");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "View Text");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "View Hex");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Edit (MEmacs)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open WB Drawer");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save Config");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Reload Config");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "About AmI x64 Opus");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");
    /* Files (1) */
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Copy -> Dest");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Copy As...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Move -> Dest");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Rename...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Clone");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "MakeDir...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Delete...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "GetSize");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Protect...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "File / DT Info");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Archive ZIP...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Archive LHA...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Extract Archive");
    /* Listers (2) */
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Select All");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Select None");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Invert Selection");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Select Pattern...");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Swap Left/Right");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Dest = Source");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Parent Dir");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Go To Path...");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Sort by Name");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Sort by Size");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Sort by Date");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Toggle Hidden");
    /* Buttons (3) */
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Bank 1: FileOps");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Bank 2: Apps/Rx");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Bank 3: User");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Toggle Edit Mode");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Edit Bank Btn 1");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Save Button Bank");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Reset Defaults...");
    /* Tools (4) */
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Find Files...");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Shell Command...");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Run ARexx...");
    /* Edit (5) */
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Cut Path");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Copy Path");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Paste Path");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(app->win, 0, &ms, 1);

    /* Top Docked GlowIcon Toolbar: 10 buttons * 92 + 9*4 + 8 = 964 px inside 1000 px */
    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 92; tb.tile_h = 26; tb.pad = 4; tb.gap = 4; tb.count = 10;
    const struct { uint16_t id, icon; const char *lbl, *tip; } btns[10] = {
        { OTB_PARENT,    19, "Parent",  "Parent directory" },
        { OTB_RELOAD,    8,  "Reload",  "Rescan both listers" },
        { OTB_SWAP,      18, "Swap",    "Swap left/right panes" },
        { OTB_COPY,      6,  "Copy",    "Copy selected to dest" },
        { OTB_MOVE,      7,  "Move",    "Move selected to dest" },
        { OTB_MKDIR,     24, "MkDir",   "Create new drawer" },
        { OTB_DELETE,    5,  "Delete",  "Delete selected" },
        { OTB_VIEW,      10, "View",    "View selected file" },
        { OTB_EDIT_BANK, 14, "EditBtn", "Toggle button bank edit mode" },
        { OTB_SAVE_CFG,  3,  "Save",    "Save bank & pane prefs" }
    };
    for (int i = 0; i < 10; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = (btns[i].id == OTB_EDIT_BANK) ? 0x0014 : 0x0010;
        tb.tiles[i].gfx_type = 3;
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strcpy(tb.tiles[i].label, btns[i].lbl);
        strcpy(tb.tiles[i].tooltip, btns[i].tip);
    }
    (void)amiga_wb_win_chrome(app->win, 1, &tb, 0);
    sync_edit_tb_tile(app);
}

/* ==================== Modal Openers ==================== */
void opus_open_btn_editor(opus_app_t *app, int btn_idx) {
    if (btn_idx < 0 || btn_idx >= OPUS_BANK_TOTAL) return;
    app->edit_btn_idx = btn_idx;
    app->edit_btn_tmp = app->btns[btn_idx];
    app->modal = MODAL_BTN_EDIT;
    app->modal_focus = 0; /* 0=label, 1=cmd */
    app->needs_redraw = 1;
}

void opus_open_prompt(opus_app_t *app, int kind, const char *title, const char *prompt, const char *initial) {
    app->prm_kind = kind;
    snprintf(app->modal_title, sizeof(app->modal_title), "%s", title ? title : "Input");
    snprintf(app->modal_prompt, sizeof(app->modal_prompt), "%s", prompt ? prompt : "Value:");
    snprintf(app->modal_buf, sizeof(app->modal_buf), "%s", initial ? initial : "");
    app->modal = MODAL_PROMPT;
    app->modal_focus = 0;
    app->needs_redraw = 1;
}

void opus_open_confirm(opus_app_t *app, int kind, int aux, const char *title, const char *msg) {
    app->cfm_kind = kind;
    app->cfm_aux = aux;
    snprintf(app->modal_title, sizeof(app->modal_title), "%s", title ? title : "Confirm");
    snprintf(app->modal_prompt, sizeof(app->modal_prompt), "%s", msg ? msg : "Are you sure?");
    app->modal = MODAL_CONFIRM;
    app->needs_redraw = 1;
}

void opus_open_protect(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0) { opus_set_status(app, COL_WARN, "Protect: nothing selected"); return; }
    opus_join_path(src->path, src->entries[idx].name, app->prot_path, sizeof(app->prot_path));
    app->prot_mode = src->entries[idx].mode & 0777U;
    app->modal = MODAL_PROTECT;
    app->needs_redraw = 1;
}

/* ==================== Layout Metrics ==================== */
static void layout_metrics(int *pane_y, int *pane_h, int *bank_hdr_y, int *bank_y, int *btn_h, int *status_y) {
    *status_y = g_h - 22;
    *btn_h = 28;
    *bank_y = *status_y - (OPUS_BANK_ROWS * (*btn_h) + 6);
    *bank_hdr_y = *bank_y - 24;
    *pane_y = 4;
    *pane_h = *bank_hdr_y - *pane_y - 4;
    if (*pane_h < 160) *pane_h = 160;
}

static int pane_visible_rows(int pane_h) {
    int list_h = pane_h - 22 - 22 - 22 - 18; /* hdr + vol + path + colhdr */
    int rows = list_h / 18;
    return rows > 2 ? rows : 2;
}

/* ==================== Rendering ==================== */
static void render_pane(opus_app_t *app, int idx, int px, int py, int pw, int ph) {
    opus_pane_t *p = &app->pane[idx];
    int is_act = (app->active == idx);
    int hd_id = (idx == 0) ? HID_PANE_HDR_L : HID_PANE_HDR_R;
    int path_id = (idx == 0) ? HID_PATH_L : HID_PATH_R;
    int par_id = (idx == 0) ? HID_PARENT_L : HID_PARENT_R;
    int sort_id = (idx == 0) ? HID_SORT_L : HID_SORT_R;
    int vol_id = (idx == 0) ? HID_VOL_L : HID_VOL_R;
    int row_id = (idx == 0) ? HID_ROW_L : HID_ROW_R;
    int su_id = (idx == 0) ? HID_SCR_UP_L : HID_SCR_UP_R;
    int sd_id = (idx == 0) ? HID_SCR_DN_L : HID_SCR_DN_R;

    rect_f(px, py, pw, ph, COL_PANEL_BG);

    /* 1. Active / Inactive pane header bar */
    uint32_t hbg = is_act ? COL_PANE_SRC_HD : COL_PANE_DST_HD;
    rect_f(px, py, pw, 22, hbg);
    char hdr[96], fsz[24], ssz[24];
    opus_fmt_size(p->free_bytes, fsz, sizeof(fsz));
    opus_fmt_size(p->sel_bytes, ssz, sizeof(ssz));
    if (p->sel_count > 0) {
        snprintf(hdr, sizeof(hdr), "%s  %d/%d sel (%s)  Free:%s",
                 is_act ? "SRC" : "DST", p->sel_count, p->count, ssz, fsz);
    } else {
        snprintf(hdr, sizeof(hdr), "%s  %d item(s)  Free:%s",
                 is_act ? "SRC" : "DST", p->count, fsz);
    }
    draw_str(px + 6, py + 3, hdr, is_act ? 0xFFFFFFFFU : COL_TEXT_DIM, (pw - 130) / OPUS_CHAR_W);
    add_hit(app, px, py, pw - 118, 22, hd_id, idx);

    /* Quick Parent + Sort chips on header */
    draw_btn(app, px + pw - 116, py + 2, 34, 18, "..", 0xFF334155U, COL_TEXT, par_id, idx);
    char slbl[16];
    snprintf(slbl, sizeof(slbl), "%s%c", g_sort_names[p->sort_mode], p->sort_desc ? 'v' : '^');
    draw_btn(app, px + pw - 78, py + 2, 74, 18, slbl, 0xFF334155U, COL_TEXT_DIR, sort_id, idx);

    /* 2. Quick volume strip */
    int vy = py + 22;
    rect_f(px, vy, pw, 22, COL_VOL_BG);
    int vx = px + 3;
    int vw = (pw - 6 - 5 * 3) / 6;
    for (int v = 0; v < 6; v++) {
        uint32_t vbg = (strcmp(p->path, g_vols[v].path) == 0) ? 0xFF0E7490U : 0xFF2E3C50U;
        draw_btn(app, vx, vy + 2, vw, 18, g_vols[v].lbl, vbg, COL_TEXT, vol_id, v);
        vx += vw + 3;
    }

    /* 3. Editable path bar */
    int path_y = vy + 22;
    rect_f(px + 2, path_y + 2, pw - 4, 18, p->path_focused ? COL_PATH_FOC : COL_PATH_BG);
    rect_o(px + 2, path_y + 2, pw - 4, 18, p->path_focused ? COL_PANE_SRC_BD : COL_PANE_DST_BD);
    const char *ptxt = p->path_focused ? p->path_edit : p->path;
    int pmax = (pw - 14) / OPUS_CHAR_W;
    if ((int)strlen(ptxt) > pmax && !p->path_focused) ptxt += (int)strlen(ptxt) - pmax;
    draw_str(px + 6, path_y + 3, ptxt, COL_TEXT, pmax);
    if (p->path_focused) {
        int cx = px + 6 + ((int)strlen(p->path_edit) < pmax ? (int)strlen(p->path_edit) : pmax) * OPUS_CHAR_W;
        rect_f(cx, path_y + 4, 2, 14, COL_EDIT_GLOW);
    }
    add_hit(app, px + 2, path_y + 2, pw - 4, 18, path_id, idx);

    /* 4. Column header row */
    int cy = path_y + 22;
    int sb_w = 16;
    int list_w = pw - sb_w - 2;
    int name_w = list_w - 204;
    if (name_w < 120) name_w = 120;
    rect_f(px + 1, cy, pw - 2, 18, 0xFF1F2B3CU);
    draw_str(px + 6, cy + 1, "Name", COL_TEXT_DIM, name_w / OPUS_CHAR_W);
    draw_str(px + 6 + name_w, cy + 1, "Size", COL_TEXT_DIM, 7);
    draw_str(px + 6 + name_w + 56, cy + 1, "Prot", COL_TEXT_DIM, 5);
    draw_str(px + 6 + name_w + 104, cy + 1, "Modified", COL_TEXT_DIM, 11);

    /* 5. Scrolling file rows */
    int ly = cy + 18;
    int vis = pane_visible_rows(ph);
    int list_h = ph - (ly - py) - 1;
    if (p->scroll > p->count - vis) p->scroll = p->count - vis;
    if (p->scroll < 0) p->scroll = 0;

    for (int r = 0; r < vis; r++) {
        int ei = p->scroll + r;
        int ry = ly + r * 18;
        if (ry + 18 > py + ph) break;
        if (ei >= p->count) {
            rect_f(px + 1, ry, list_w, 18, (r & 1) ? COL_PANEL_ALT : COL_PANEL_BG);
            continue;
        }
        const opus_entry_t *e = &p->entries[ei];
        uint32_t rbg = e->selected ? COL_SEL_BG : ((r & 1) ? COL_PANEL_ALT : COL_PANEL_BG);
        rect_f(px + 1, ry, list_w, 18, rbg);
        if (is_act && ei == p->cursor) rect_o(px + 1, ry, list_w, 18, COL_CUR_BD);

        uint32_t fg = e->selected ? COL_SEL_FG :
                      e->is_dir ? COL_TEXT_DIR :
                      e->is_link ? COL_TEXT_LNK :
                      e->is_exec ? COL_TEXT_EXE : COL_TEXT;
        /* Tiny type tag + filename */
        char nm[OPUS_MAX_NAME + 6];
        if (e->is_dir) snprintf(nm, sizeof(nm), "[D] %s", e->name);
        else snprintf(nm, sizeof(nm), "    %s", e->name);
        draw_str(px + 4, ry + 1, nm, fg, (name_w - 4) / OPUS_CHAR_W);

        char sz[16], md[16], dt[20];
        if (e->is_dir) strcpy(sz, "<DIR>");
        else opus_fmt_size(e->size, sz, sizeof(sz));
        opus_fmt_mode(e->mode, e->is_dir, md, sizeof(md));
        opus_fmt_date(e->mtime, dt, sizeof(dt));
        uint32_t mfg = e->selected ? COL_SEL_FG : COL_TEXT_DIM;
        draw_str(px + 6 + name_w, ry + 1, sz, e->is_dir && !e->selected ? COL_TEXT_DIR : mfg, 7);
        draw_str(px + 6 + name_w + 56, ry + 1, md, mfg, 5);
        draw_str(px + 6 + name_w + 104, ry + 1, dt, mfg, 11);
        add_hit(app, px + 1, ry, list_w, 18, row_id, ei);
    }

    /* 6. Scrollbar on right edge of pane */
    int sbx = px + pw - sb_w - 1;
    rect_f(sbx, ly, sb_w, list_h, 0xFF0D141FU);
    draw_btn(app, sbx, ly, sb_w, 16, "^", 0xFF283446U, COL_TEXT, su_id, idx);
    draw_btn(app, sbx, ly + list_h - 16, sb_w, 16, "v", 0xFF283446U, COL_TEXT, sd_id, idx);
    int tr_y = ly + 17, tr_h = list_h - 34;
    if (tr_h > 10 && p->count > 0) {
        int th = (p->count > vis) ? (tr_h * vis) / p->count : tr_h;
        if (th < 14) th = 14;
        int max_s = (p->count > vis) ? (p->count - vis) : 1;
        int ty = tr_y + (p->scroll * (tr_h - th)) / max_s;
        rect_bevel(sbx + 2, ty, sb_w - 4, th, is_act ? 0xFF38BDF8U : 0xFF475569U, COL_BEVEL_HI, COL_BEVEL_LO);
    }

    /* Pane border */
    rect_o(px, py, pw, ph, is_act ? COL_PANE_SRC_BD : COL_PANE_DST_BD);
}

static void render_button_bank(opus_app_t *app, int bank_hdr_y, int bank_y, int btn_h) {
    /* Bank switcher strip */
    rect_f(0, bank_hdr_y, g_w, 24, 0xFF141C28U);
    int bx = 6;
    for (int p = 0; p < OPUS_BANK_PAGES; p++) {
        int active = (app->bank_page == p);
        draw_btn(app, bx, bank_hdr_y + 2, 94, 20, g_bank_names[p],
                 active ? 0xFF0284C7U : 0xFF253244U,
                 active ? 0xFFFFFFFFU : COL_TEXT_DIM, HID_BANK_TAB, p);
        bx += 98;
    }
    const char *hint = app->edit_bank_mode
                       ? "EDIT MODE: Click button to edit"
                       : "Shift+Click / Edit Mode to edit";
    draw_str(bx + 10, bank_hdr_y + 4, hint, app->edit_bank_mode ? COL_EDIT_GLOW : COL_TEXT_DIM,
             (g_w - bx - 290) / OPUS_CHAR_W);

    draw_btn(app, g_w - 270, bank_hdr_y + 2, 96, 20,
             app->edit_bank_mode ? "[EDIT: ON]" : "Edit Mode",
             app->edit_bank_mode ? 0xFFB45309U : 0xFF334155U, 0xFFFFFFFFU, HID_BANK_EDIT_TG, 0);
    draw_btn(app, g_w - 168, bank_hdr_y + 2, 86, 20,
             app->cfg_dirty ? "Save *" : "Save Bank",
             app->cfg_dirty ? 0xFF166534U : 0xFF253244U, 0xFFFFFFFFU, HID_BANK_SAVE, 0);
    draw_btn(app, g_w - 76, bank_hdr_y + 2, 70, 20, "Reset", 0xFF4B2020U, 0xFFFFFFFFU, HID_BANK_RESET, 0);

    /* 2 rows x 8 definable DOpus buttons */
    rect_f(0, bank_y - 2, g_w, OPUS_BANK_ROWS * btn_h + 8, 0xFF0E1520U);
    int gap = 4, pad = 6;
    int bw = (g_w - pad * 2 - gap * (OPUS_BANK_COLS - 1)) / OPUS_BANK_COLS;
    int base = app->bank_page * OPUS_BANK_PER_PG;
    for (int r = 0; r < OPUS_BANK_ROWS; r++) {
        for (int c = 0; c < OPUS_BANK_COLS; c++) {
            int gidx = base + r * OPUS_BANK_COLS + c;
            const opus_btn_t *b = &app->btns[gidx];
            int x = pad + c * (bw + gap);
            int y = bank_y + r * (btn_h + 2);
            uint32_t bg = g_opus_swatches[b->color_idx % OPUS_SWATCH_CNT];
            uint32_t hi = app->edit_bank_mode ? COL_EDIT_GLOW : COL_BEVEL_HI;
            rect_bevel(x, y, bw, btn_h - 1, bg, hi, COL_BEVEL_LO);
            /* Action type indicator bar on left edge (cyan=builtin, amber=shell, purple=ARexx, green=app) */
            rect_f(x + 2, y + 3, 3, btn_h - 7, g_act_cols[b->type & 3]);
            draw_str_c(x + 5, y + (btn_h - 1 - OPUS_CHAR_H) / 2, bw - 7,
                       b->label[0] ? b->label : "(empty)",
                       b->cmd[0] ? 0xFFFFFFFFU : COL_TEXT_DIM);
            add_hit(app, x, y, bw, btn_h - 1, HID_BANK_BTN, gidx);
        }
    }
}

/* ==================== Modal Rendering ==================== */
static void draw_field(opus_app_t *app, int x, int y, int w, const char *val, int focused, int field_id) {
    rect_f(x, y, w, 22, focused ? COL_FIELD_FOC : COL_FIELD_BG);
    rect_o(x, y, w, 22, focused ? COL_PANE_SRC_BD : COL_BEVEL_HI);
    int maxc = (w - 10) / OPUS_CHAR_W;
    const char *show = val ? val : "";
    if ((int)strlen(show) > maxc) show += (int)strlen(show) - maxc;
    draw_str(x + 5, y + 3, show, COL_TEXT, maxc);
    if (focused) {
        int cur = (int)strlen(show);
        rect_f(x + 5 + cur * OPUS_CHAR_W, y + 4, 2, 14, COL_EDIT_GLOW);
    }
    add_hit(app, x, y, w, 22, HID_M_FIELD, field_id);
}

static void render_modal(opus_app_t *app) {
    if (app->modal == MODAL_NONE) return;
    /* Clear background hit-boxes so modal captures all clicks cleanly */
    app->hit_cnt = 0;
    rect_dim(0, 0, g_w, g_h);

    if (app->modal == MODAL_BTN_EDIT) {
        int mw = 640, mh = 326;
        int mx = (g_w - mw) / 2, my = (g_h - mh) / 2;
        rect_bevel(mx, my, mw, mh, COL_MODAL_BG, COL_BEVEL_HI, COL_BEVEL_LO);
        rect_f(mx + 1, my + 1, mw - 2, 26, COL_MODAL_HDR);
        char ht[80];
        snprintf(ht, sizeof(ht), "Edit Bank Button #%d  (Bank %d, Slot %d)",
                 app->edit_btn_idx + 1, (app->edit_btn_idx / OPUS_BANK_PER_PG) + 1,
                 (app->edit_btn_idx % OPUS_BANK_PER_PG) + 1);
        draw_str(mx + 10, my + 6, ht, COL_TEXT_DIR, 68);

        int y = my + 38;
        draw_str(mx + 14, y + 3, "Label :", COL_TEXT, 8);
        draw_field(app, mx + 92, y, 220, app->edit_btn_tmp.label, app->modal_focus == 0, 0);

        draw_str(mx + 336, y + 3, "Type :", COL_TEXT, 7);
        draw_btn(app, mx + 396, y, 130, 22, g_act_names[app->edit_btn_tmp.type & 3],
                 g_act_cols[app->edit_btn_tmp.type & 3], 0xFF0B111AU, HID_M_BTYPE, 0);
        draw_str(mx + 532, y + 3, "(click)", COL_TEXT_DIM, 8);

        y += 34;
        draw_str(mx + 14, y + 3, "Command :", COL_TEXT, 10);
        draw_field(app, mx + 92, y, mw - 108, app->edit_btn_tmp.cmd, app->modal_focus == 1, 1);

        y += 28;
        draw_str(mx + 92, y, "Placeholders: {f}=first  {F}=all sel  {n}=name  {s}=src  {d}=dest", COL_TEXT_DIM, 66);
        y += 18;
        draw_str(mx + 92, y, "Builtin: COPY MOVE RENAME CLONE MKDIR DELETE GETSIZE INFO READ HEX", COL_TEXT_DIM, 66);
        y += 18;
        draw_str(mx + 92, y, "         ZIP LHA EXTRACT PROTECT FIND TOUCH ALL NONE INVERT SWAP", COL_TEXT_DIM, 66);

        y += 26;
        draw_str(mx + 14, y + 3, "Color :", COL_TEXT, 8);
        int sx = mx + 92;
        for (int s = 0; s < OPUS_SWATCH_CNT; s++) {
            rect_bevel(sx, y, 60, 22, g_opus_swatches[s],
                       (app->edit_btn_tmp.color_idx == s) ? 0xFFFFFFFFU : COL_BEVEL_HI, COL_BEVEL_LO);
            draw_str_c(sx, y + 3, 60, g_opus_swatch_names[s], 0xFFFFFFFFU);
            if (app->edit_btn_tmp.color_idx == s) rect_o(sx - 1, y - 1, 62, 24, COL_EDIT_GLOW);
            add_hit(app, sx, y, 60, 22, HID_M_BSWATCH, s);
            sx += 65;
        }

        y += 34;
        draw_str(mx + 14, y + 3, "Flags :", COL_TEXT, 8);
        const struct { uint8_t bit; const char *lbl; } fls[4] = {
            { OPUS_BF_RESCAN_SRC, "Rescan Src" },
            { OPUS_BF_RESCAN_DST, "Rescan Dst" },
            { OPUS_BF_CONFIRM,    "Confirm"    },
            { OPUS_BF_BG,         "Background" }
        };
        int fx = mx + 92;
        for (int f = 0; f < 4; f++) {
            int on = (app->edit_btn_tmp.flags & fls[f].bit) != 0;
            char flbl[24];
            snprintf(flbl, sizeof(flbl), "%c %s", on ? 'X' : '_', fls[f].lbl);
            draw_btn(app, fx, y, 126, 22, flbl, on ? 0xFF0E7490U : 0xFF334155U, 0xFFFFFFFFU, HID_M_BFLAG, fls[f].bit);
            fx += 132;
        }

        y = my + mh - 42;
        draw_btn(app, mx + 14, y, 110, 28, "Save Btn", 0xFF166534U, 0xFFFFFFFFU, HID_M_OK, 0);
        draw_btn(app, mx + 134, y, 110, 28, "Test / Run", 0xFF1D4ED8U, 0xFFFFFFFFU, HID_M_BTEST, 0);
        draw_btn(app, mx + 254, y, 90, 28, "Clear", 0xFF991B1BU, 0xFFFFFFFFU, HID_M_BCLEAR, 0);
        draw_btn(app, mx + mw - 114, y, 100, 28, "Cancel", 0xFF334155U, 0xFFFFFFFFU, HID_M_CANCEL, 0);
        return;
    }

    if (app->modal == MODAL_PROMPT) {
        int mw = 520, mh = 152;
        int mx = (g_w - mw) / 2, my = (g_h - mh) / 2;
        rect_bevel(mx, my, mw, mh, COL_MODAL_BG, COL_BEVEL_HI, COL_BEVEL_LO);
        rect_f(mx + 1, my + 1, mw - 2, 26, COL_MODAL_HDR);
        draw_str(mx + 10, my + 6, app->modal_title, COL_TEXT_DIR, 60);
        draw_str(mx + 14, my + 40, app->modal_prompt, COL_TEXT, 60);
        draw_field(app, mx + 14, my + 64, mw - 28, app->modal_buf, 1, 0);
        draw_btn(app, mx + mw - 224, my + 106, 98, 28, "OK", 0xFF166534U, 0xFFFFFFFFU, HID_M_OK, 0);
        draw_btn(app, mx + mw - 114, my + 106, 98, 28, "Cancel", 0xFF334155U, 0xFFFFFFFFU, HID_M_CANCEL, 0);
        return;
    }

    if (app->modal == MODAL_CONFIRM) {
        int mw = 480, mh = 136;
        int mx = (g_w - mw) / 2, my = (g_h - mh) / 2;
        rect_bevel(mx, my, mw, mh, COL_MODAL_BG, COL_EDIT_GLOW, COL_BEVEL_LO);
        rect_f(mx + 1, my + 1, mw - 2, 26, COL_MODAL_HDR);
        draw_str(mx + 10, my + 6, app->modal_title, COL_WARN, 54);
        draw_str(mx + 14, my + 46, app->modal_prompt, COL_TEXT, 56);
        draw_btn(app, mx + mw - 224, my + 90, 98, 28, "Yes / OK", 0xFF991B1BU, 0xFFFFFFFFU, HID_M_OK, 0);
        draw_btn(app, mx + mw - 114, my + 90, 98, 28, "Cancel", 0xFF334155U, 0xFFFFFFFFU, HID_M_CANCEL, 0);
        return;
    }

    if (app->modal == MODAL_PROTECT) {
        int mw = 440, mh = 200;
        int mx = (g_w - mw) / 2, my = (g_h - mh) / 2;
        rect_bevel(mx, my, mw, mh, COL_MODAL_BG, COL_BEVEL_HI, COL_BEVEL_LO);
        rect_f(mx + 1, my + 1, mw - 2, 26, COL_MODAL_HDR);
        draw_str(mx + 10, my + 6, "Protection Bits (RWED / POSIX)", COL_TEXT_DIR, 48);
        draw_str(mx + 14, my + 38, app->prot_path, COL_TEXT_DIM, 50);
        const struct { uint32_t bit; const char *lbl; } pbits[6] = {
            { S_IRUSR, "Owner R" }, { S_IWUSR, "Owner W" }, { S_IXUSR, "Owner E" },
            { S_IRGRP, "Group R" }, { S_IWGRP, "Group W" }, { S_IROTH, "Other R" }
        };
        for (int i = 0; i < 6; i++) {
            int bx = mx + 16 + (i % 3) * 138;
            int by = my + 68 + (i / 3) * 32;
            int on = (app->prot_mode & pbits[i].bit) != 0;
            char pl[20];
            snprintf(pl, sizeof(pl), "[%c] %s", on ? 'X' : ' ', pbits[i].lbl);
            draw_btn(app, bx, by, 130, 24, pl, on ? 0xFF0E7490U : 0xFF334155U, 0xFFFFFFFFU, HID_M_PBIT, (int)pbits[i].bit);
        }
        draw_btn(app, mx + mw - 224, my + 154, 98, 28, "Apply", 0xFF166534U, 0xFFFFFFFFU, HID_M_OK, 0);
        draw_btn(app, mx + mw - 114, my + 154, 98, 28, "Cancel", 0xFF334155U, 0xFFFFFFFFU, HID_M_CANCEL, 0);
        return;
    }

    if (app->modal == MODAL_ABOUT) {
        int mw = 500, mh = 206;
        int mx = (g_w - mw) / 2, my = (g_h - mh) / 2;
        rect_bevel(mx, my, mw, mh, COL_MODAL_BG, COL_PANE_SRC_BD, COL_BEVEL_LO);
        rect_f(mx + 1, my + 1, mw - 2, 26, COL_MODAL_HDR);
        draw_str(mx + 10, my + 6, "About AmI x64 Opus", COL_TEXT_DIR, 40);
        draw_str(mx + 16, my + 42, "AmI x64 Opus v1.0 - Directory Opus Style Manager", 0xFFFFFFFFU, 56);
        draw_str(mx + 16, my + 66, "Dual-panel file manager for AmI x64 / AmigaOS 68k", COL_TEXT, 56);
        draw_str(mx + 16, my + 90, "64 definable buttons (4 banks x 16) supporting:", COL_TEXT_DIM, 56);
        draw_str(mx + 16, my + 110, "  BUILTIN ops | SHELL cmds | AREXX | APP launch", COL_TEXT_EXE, 56);
        draw_str(mx + 16, my + 132, "ARexx port: AIXOPUS.1 | Config: ENVARC:Sys/aixopus.cfg", COL_TEXT_DIM, 58);
        draw_btn(app, mx + mw - 114, my + mh - 40, 98, 26, "Close", 0xFF1D4ED8U, 0xFFFFFFFFU, HID_M_CANCEL, 0);
        return;
    }

    if (app->modal == MODAL_VIEWER) {
        int mw = g_w - 60, mh = g_h - 48;
        int mx = 30, my = 24;
        rect_bevel(mx, my, mw, mh, COL_MODAL_BG, COL_PANE_SRC_BD, COL_BEVEL_LO);
        rect_f(mx + 1, my + 1, mw - 2, 26, COL_MODAL_HDR);
        draw_str(mx + 10, my + 6, app->view_info, COL_TEXT_DIR, (mw - 290) / OPUS_CHAR_W);
        draw_btn(app, mx + mw - 270, my + 3, 76, 20, app->view_hex ? "Text" : "Hex", 0xFF1D4ED8U, 0xFFFFFFFFU, HID_M_VHEX, 0);
        draw_btn(app, mx + mw - 188, my + 3, 44, 20, "Up", 0xFF334155U, 0xFFFFFFFFU, HID_M_VUP, 0);
        draw_btn(app, mx + mw - 138, my + 3, 44, 20, "Dn", 0xFF334155U, 0xFFFFFFFFU, HID_M_VDN, 0);
        draw_btn(app, mx + mw - 88, my + 3, 78, 20, "Close", 0xFF991B1BU, 0xFFFFFFFFU, HID_M_CANCEL, 0);

        int ty = my + 34, th = mh - 44;
        rect_f(mx + 8, ty, mw - 16, th, 0xFF0A0F18U);
        int rows = th / 16;
        int maxc = (mw - 28) / OPUS_CHAR_W;
        if (!app->view_buf || app->view_len == 0) {
            draw_str(mx + 14, ty + 6, "(empty)", COL_TEXT_DIM, 20);
        } else if (app->view_hex) {
            size_t off = (size_t)app->view_scroll * 16U;
            for (int r = 0; r < rows && off < app->view_len; r++, off += 16U) {
                char line[128];
                int n = snprintf(line, sizeof(line), "%06lX: ", (unsigned long)off);
                for (int b = 0; b < 16; b++) {
                    if (off + b < app->view_len) n += snprintf(line + n, sizeof(line) - n, "%02X ", (unsigned char)app->view_buf[off + b]);
                    else n += snprintf(line + n, sizeof(line) - n, "   ");
                }
                line[n++] = ' ';
                for (int b = 0; b < 16 && off + b < app->view_len && n + 2 < (int)sizeof(line); b++) {
                    unsigned char ch = (unsigned char)app->view_buf[off + b];
                    line[n++] = (ch >= 32 && ch < 127) ? (char)ch : '.';
                }
                line[n] = '\0';
                draw_str(mx + 14, ty + 4 + r * 16, line, COL_TEXT, maxc);
            }
        } else {
            int cur_line = 0, drawn = 0;
            const char *p = app->view_buf, *end = app->view_buf + app->view_len;
            while (p < end && drawn < rows) {
                const char *nl = (const char *)memchr(p, '\n', (size_t)(end - p));
                size_t ll = nl ? (size_t)(nl - p) : (size_t)(end - p);
                if (ll > 0 && p[ll - 1] == '\r') ll--;
                if (cur_line >= app->view_scroll) {
                    char tmp[180];
                    if (ll >= sizeof(tmp)) ll = sizeof(tmp) - 1;
                    memcpy(tmp, p, ll); tmp[ll] = '\0';
                    draw_str(mx + 14, ty + 4 + drawn * 16, tmp, COL_TEXT, maxc);
                    drawn++;
                }
                cur_line++;
                p = nl ? nl + 1 : end;
            }
        }
    }
}

void opus_render(opus_app_t *app) {
    app->hit_cnt = 0;
    rect_f(0, 0, g_w, g_h, COL_BG);

    int pane_y, pane_h, bank_hdr_y, bank_y, btn_h, status_y;
    layout_metrics(&pane_y, &pane_h, &bank_hdr_y, &bank_y, &btn_h, &status_y);
    int pw = (g_w - 14) / 2;
    render_pane(app, 0, 4, pane_y, pw, pane_h);
    render_pane(app, 1, 10 + pw, pane_y, g_w - pw - 14, pane_h);
    render_button_bank(app, bank_hdr_y, bank_y, btn_h);

    /* Status footer */
    rect_f(0, status_y, g_w, 22, COL_STATUS_BG);
    rect_f(0, status_y, g_w, 1, COL_BEVEL_HI);
    draw_str(8, status_y + 3, app->status, app->status_col ? app->status_col : COL_TEXT, (g_w - 180) / OPUS_CHAR_W);
    char rbadge[48];
    snprintf(rbadge, sizeof(rbadge), "ARexx:%s", app->rx_name[0] ? app->rx_name : "off");
    draw_str(g_w - 160, status_y + 3, rbadge, COL_TEXT_DIM, 20);

    render_modal(app);
    if (app->win >= 0) {
        amiga_wb_win_blit(app->win, g_fb, (unsigned long)g_w, (unsigned long)g_h);
    }
    app->needs_redraw = 0;
}

/* ==================== Event Dispatch ==================== */
static void handle_modal_ok(opus_app_t *app) {
    if (app->modal == MODAL_BTN_EDIT) {
        app->btns[app->edit_btn_idx] = app->edit_btn_tmp;
        app->cfg_dirty = 1;
        app->modal = MODAL_NONE;
        opus_set_status(app, COL_OK, "Updated button #%d ('%s') - click Save Bank to persist",
                        app->edit_btn_idx + 1, app->btns[app->edit_btn_idx].label);
        return;
    }
    if (app->modal == MODAL_CONFIRM) {
        int k = app->cfm_kind, aux = app->cfm_aux;
        app->modal = MODAL_NONE;
        if (k == CFM_DELETE) opus_op_delete(app);
        else if (k == CFM_RESET_BANK) {
            opus_init_default_banks(app);
            opus_set_status(app, COL_OK, "Restored default Directory Opus button banks");
        } else if (k == CFM_EXEC_BTN) opus_exec_button(app, aux, 1);
        app->needs_redraw = 1;
        return;
    }
    if (app->modal == MODAL_PROTECT) {
        if (chmod(app->prot_path, (mode_t)app->prot_mode) == 0) {
            opus_pane_rescan(&app->pane[app->active]);
            opus_set_status(app, COL_OK, "Updated protection bits on %s", app->prot_path);
        } else {
            opus_set_status(app, COL_ERR, "chmod failed");
        }
        app->modal = MODAL_NONE;
        return;
    }
    if (app->modal == MODAL_PROMPT) {
        int k = app->prm_kind;
        char val[256];
        snprintf(val, sizeof(val), "%s", app->modal_buf);
        app->modal = MODAL_NONE;
        if (k == PRM_MKDIR) opus_op_mkdir(app, val);
        else if (k == PRM_RENAME) opus_op_rename(app, val);
        else if (k == PRM_COPY_AS) opus_op_copy(app, val);
        else if (k == PRM_SELECT_PAT) {
            int n = opus_pane_select_pattern(&app->pane[app->active], val);
            opus_set_status(app, COL_OK, "Selected %d matching '%s'", n, val);
        } else if (k == PRM_FIND) opus_op_find(app, val);
        else if (k == PRM_SHELL_CMD) {
            char exp[768]; opus_expand_cmd(app, val, exp, sizeof(exp));
            opus_exec_shell(app, exp, 0);
            opus_pane_rescan(&app->pane[app->active]);
        } else if (k == PRM_AREXX_CMD) {
            char exp[768]; opus_expand_cmd(app, val, exp, sizeof(exp));
            opus_exec_arexx(app, exp);
        } else if (k == PRM_ARCHIVE_ZIP) opus_op_archive(app, "zip", val);
        else if (k == PRM_ARCHIVE_LHA) opus_op_archive(app, "lha", val);
        else if (k == PRM_GOTO_PATH) {
            opus_pane_set_path(&app->pane[app->active], val, 1);
            opus_set_status(app, COL_TEXT, "%s", app->pane[app->active].path);
        }
        app->needs_redraw = 1;
        return;
    }
    app->modal = MODAL_NONE;
    app->needs_redraw = 1;
}

static void handle_toolbar(opus_app_t *app, uint16_t tid) {
    switch (tid) {
        case OTB_PARENT:    opus_exec_builtin(app, "PARENT"); break;
        case OTB_RELOAD:    opus_exec_builtin(app, "RESCAN"); break;
        case OTB_SWAP:      opus_exec_builtin(app, "SWAP"); break;
        case OTB_COPY:      opus_exec_builtin(app, "COPY"); break;
        case OTB_MOVE:      opus_exec_builtin(app, "MOVE"); break;
        case OTB_MKDIR:     opus_exec_builtin(app, "MKDIR"); break;
        case OTB_DELETE:
            opus_open_confirm(app, CFM_DELETE, 0, "Confirm Delete", "Delete selected item(s) from source pane?");
            break;
        case OTB_VIEW:      opus_exec_builtin(app, "READ"); break;
        case OTB_EDIT_BANK:
            opus_exec_builtin(app, "EDITMODE");
            sync_edit_tb_tile(app);
            break;
        case OTB_SAVE_CFG:  opus_save_config(app, 1); break;
        default: break;
    }
    app->needs_redraw = 1;
}

static void handle_menu(opus_app_t *app, int mn, int it) {
    if (mn == 0) {
        switch (it) {
            case 0: opus_op_open_selected(app); break;
            case 1: opus_op_open_viewer(app, 0); break;
            case 2: opus_op_open_viewer(app, 1); break;
            case 3: opus_exec_app(app, "/usr/bin/memacs {f}", 1); break;
            case 4: opus_exec_builtin(app, "OPENWB"); break;
            case 5: opus_save_config(app, 1); break;
            case 6: opus_load_config(app); opus_set_status(app, COL_OK, "Reloaded config"); break;
            case 7: {
                opus_pane_t *p = &app->pane[app->active];
                if (p->cursor >= 0 && p->cursor < p->count && !p->entries[p->cursor].is_dir) {
                    char fp[512];
                    snprintf(fp, sizeof(fp), "%s/%s", p->path, p->entries[p->cursor].name);
                    (void)amiga_wb_print_file(fp);
                    opus_set_status(app, COL_OK, "Printing file (PDF default if no printer)");
                } else {
                    (void)amiga_wb_print_window(app->win, "AmI x64 Opus", 0, 0);
                    opus_set_status(app, COL_OK, "Printing lister (PDF default if no printer)");
                }
                break;
            }
            case 8: app->modal = MODAL_ABOUT; break;
            case 9: app->running = 0; break;
        }
    } else if (mn == 1) {
        switch (it) {
            case 0: opus_op_copy(app, NULL); break;
            case 1: opus_exec_builtin(app, "COPYAS"); break;
            case 2: opus_op_move(app); break;
            case 3: opus_exec_builtin(app, "RENAME"); break;
            case 4: opus_op_clone(app); break;
            case 5: opus_exec_builtin(app, "MKDIR"); break;
            case 6: opus_open_confirm(app, CFM_DELETE, 0, "Confirm Delete", "Delete selected item(s) from source pane?"); break;
            case 7: opus_op_getsize(app); break;
            case 8: opus_open_protect(app); break;
            case 9: opus_op_info(app); break;
            case 10: opus_exec_builtin(app, "ZIP"); break;
            case 11: opus_exec_builtin(app, "LHA"); break;
            case 12: opus_op_extract(app); break;
        }
    } else if (mn == 2) {
        opus_pane_t *p = &app->pane[app->active];
        switch (it) {
            case 0: opus_exec_builtin(app, "ALL"); break;
            case 1: opus_exec_builtin(app, "NONE"); break;
            case 2: opus_exec_builtin(app, "INVERT"); break;
            case 3: opus_open_prompt(app, PRM_SELECT_PAT, "Select Pattern", "Glob pattern (e.g. *.c):", "*.txt"); break;
            case 4: opus_exec_builtin(app, "SWAP"); break;
            case 5: opus_exec_builtin(app, "CLONEPANE"); break;
            case 6: opus_exec_builtin(app, "PARENT"); break;
            case 7: opus_open_prompt(app, PRM_GOTO_PATH, "Go To Directory", "Path (POSIX or SYS:/RAM:/DH1:):", p->path); break;
            case 8: p->sort_mode = OPUS_SORT_NAME; opus_pane_rescan(p); break;
            case 9: p->sort_mode = OPUS_SORT_SIZE; opus_pane_rescan(p); break;
            case 10: p->sort_mode = OPUS_SORT_DATE; opus_pane_rescan(p); break;
            case 11: p->show_hidden = !p->show_hidden; opus_pane_rescan(p); break;
        }
    } else if (mn == 3) {
        switch (it) {
            case 0: case 1: case 2: app->bank_page = it; break;
            case 3: opus_exec_builtin(app, "EDITMODE"); sync_edit_tb_tile(app); break;
            case 4: opus_open_btn_editor(app, app->bank_page * OPUS_BANK_PER_PG); break;
            case 5: opus_save_config(app, 1); break;
            case 6: opus_open_confirm(app, CFM_RESET_BANK, 0, "Reset Buttons", "Restore default Directory Opus button banks?"); break;
        }
    } else if (mn == 4) {
        switch (it) {
            case 0: opus_exec_builtin(app, "FIND"); break;
            case 1: opus_exec_builtin(app, "SHELL"); break;
            case 2: opus_exec_builtin(app, "AREXX"); break;
        }
    } else if (mn == 5) {
        opus_pane_t *p = &app->pane[app->active];
        if (it == 0 || it == 1) {
            char txt[512];
            txt[0] = '\0';
            if (p->cursor >= 0 && p->cursor < p->count) {
                snprintf(txt, sizeof(txt), "%s/%s", p->path, p->entries[p->cursor].name);
            } else {
                strncpy(txt, p->path, sizeof(txt) - 1);
                txt[sizeof(txt) - 1] = '\0';
            }
            (void)amiga_clip_write_ex(0, txt, (unsigned long)strlen(txt), 0, "AiXOpus");
            opus_set_status(app, COL_TEXT, it == 0 ? "Cut path to clipboard: %s" : "Copied path to clipboard: %s", txt);
        } else if (it == 2) {
            char clip[256];
            int n = amiga_clip_read(0, clip, sizeof(clip) - 1);
            if (n > 0) {
                clip[n] = '\0';
                opus_pane_set_path(p, clip, 1);
                opus_set_status(app, COL_TEXT, "Navigated to clipboard path: %s", clip);
            }
        }
    }
    app->needs_redraw = 1;
}

static void handle_click(opus_app_t *app, int x, int y, uint32_t code, uint32_t qual) {
    int hit_id = HID_NONE, aux = 0;
    for (int i = app->hit_cnt - 1; i >= 0; i--) {
        const opus_hit_t *h = &app->hits[i];
        if (x >= h->x && x < h->x + h->w && y >= h->y && y < h->y + h->h) {
            hit_id = h->id; aux = h->aux; break;
        }
    }
    if (app->modal != MODAL_NONE) {
        switch (hit_id) {
            case HID_M_OK: handle_modal_ok(app); break;
            case HID_M_CANCEL: app->modal = MODAL_NONE; app->needs_redraw = 1; break;
            case HID_M_FIELD: app->modal_focus = aux; app->needs_redraw = 1; break;
            case HID_M_BTYPE: app->edit_btn_tmp.type = (uint8_t)((app->edit_btn_tmp.type + 1) & 3); app->needs_redraw = 1; break;
            case HID_M_BSWATCH: app->edit_btn_tmp.color_idx = (uint8_t)aux; app->needs_redraw = 1; break;
            case HID_M_BFLAG: app->edit_btn_tmp.flags ^= (uint8_t)aux; app->needs_redraw = 1; break;
            case HID_M_BTEST: {
                app->btns[app->edit_btn_idx] = app->edit_btn_tmp;
                app->cfg_dirty = 1;
                app->modal = MODAL_NONE;
                opus_exec_button(app, app->edit_btn_idx, 1);
                break;
            }
            case HID_M_BCLEAR:
                snprintf(app->edit_btn_tmp.label, sizeof(app->edit_btn_tmp.label), "Empty");
                app->edit_btn_tmp.cmd[0] = '\0';
                app->needs_redraw = 1;
                break;
            case HID_M_VHEX: app->view_hex = !app->view_hex; app->view_scroll = 0; app->needs_redraw = 1; break;
            case HID_M_VUP: if (app->view_scroll > 0) app->view_scroll -= 8; if (app->view_scroll < 0) app->view_scroll = 0; app->needs_redraw = 1; break;
            case HID_M_VDN: app->view_scroll += 8; app->needs_redraw = 1; break;
            case HID_M_PBIT: app->prot_mode ^= (uint32_t)aux; app->needs_redraw = 1; break;
            default: break;
        }
        return;
    }

    int is_alt_click = (code == 0x69U || code == 0x6AU || (qual & 0x03U) != 0); /* RMB / MMB / Shift */
    app->pane[0].path_focused = 0;
    app->pane[1].path_focused = 0;

    switch (hit_id) {
        case HID_PANE_HDR_L: app->active = 0; break;
        case HID_PANE_HDR_R: app->active = 1; break;
        case HID_PATH_L:
            app->active = 0; app->pane[0].path_focused = 1;
            memcpy(app->pane[0].path_edit, app->pane[0].path, OPUS_MAX_PATH);
            app->pane[0].path_edit[OPUS_MAX_PATH - 1] = '\0';
            break;
        case HID_PATH_R:
            app->active = 1; app->pane[1].path_focused = 1;
            memcpy(app->pane[1].path_edit, app->pane[1].path, OPUS_MAX_PATH);
            app->pane[1].path_edit[OPUS_MAX_PATH - 1] = '\0';
            break;
        case HID_PARENT_L: app->active = 0; opus_pane_parent(&app->pane[0]); break;
        case HID_PARENT_R: app->active = 1; opus_pane_parent(&app->pane[1]); break;
        case HID_SORT_L:
        case HID_SORT_R: {
            int pi = (hit_id == HID_SORT_L) ? 0 : 1;
            app->active = pi;
            opus_pane_t *p = &app->pane[pi];
            if (p->sort_desc) { p->sort_desc = 0; p->sort_mode = (p->sort_mode + 1) & 3; }
            else p->sort_desc = 1;
            opus_pane_rescan(p);
            break;
        }
        case HID_VOL_L:
        case HID_VOL_R: {
            int pi = (hit_id == HID_VOL_L) ? 0 : 1;
            app->active = pi;
            opus_pane_set_path(&app->pane[pi], g_vols[aux].path, 1);
            opus_set_status(app, COL_TEXT, "%s (%d items)", app->pane[pi].path, app->pane[pi].count);
            break;
        }
        case HID_ROW_L:
        case HID_ROW_R: {
            int pi = (hit_id == HID_ROW_L) ? 0 : 1;
            app->active = pi;
            opus_pane_t *p = &app->pane[pi];
            if (aux >= 0 && aux < p->count) {
                uint32_t t = now_ms();
                int dbl = (p->last_click_row == aux && (t - p->last_click_ms) < 420U);
                p->last_click_row = aux; p->last_click_ms = t;
                p->cursor = aux;
                if (dbl) {
                    p->entries[aux].selected = 1;
                    opus_pane_recalc_sel(p);
                    opus_op_open_selected(app);
                } else {
                    p->entries[aux].selected = !p->entries[aux].selected;
                    opus_pane_recalc_sel(p);
                }
            }
            break;
        }
        case HID_SCR_UP_L: app->pane[0].scroll -= 5; if (app->pane[0].scroll < 0) app->pane[0].scroll = 0; break;
        case HID_SCR_DN_L: app->pane[0].scroll += 5; break;
        case HID_SCR_UP_R: app->pane[1].scroll -= 5; if (app->pane[1].scroll < 0) app->pane[1].scroll = 0; break;
        case HID_SCR_DN_R: app->pane[1].scroll += 5; break;
        case HID_BANK_TAB: app->bank_page = aux & 3; break;
        case HID_BANK_EDIT_TG:
            app->edit_bank_mode = !app->edit_bank_mode;
            sync_edit_tb_tile(app);
            opus_set_status(app, app->edit_bank_mode ? COL_WARN : COL_TEXT,
                            app->edit_bank_mode ? "Button EDIT mode ON: click any bank button to configure" : "Button EDIT mode OFF");
            break;
        case HID_BANK_SAVE: opus_save_config(app, 1); break;
        case HID_BANK_RESET:
            opus_open_confirm(app, CFM_RESET_BANK, 0, "Reset Buttons", "Restore default Directory Opus button banks?");
            break;
        case HID_BANK_BTN:
            if (app->edit_bank_mode || is_alt_click) opus_open_btn_editor(app, aux);
            else opus_exec_button(app, aux, 0);
            break;
        default: break;
    }
    app->needs_redraw = 1;
}

static void edit_buf_char(char *buf, size_t cap, int ch) {
    size_t l = strlen(buf);
    if (ch == '\b' || ch == 127) {
        if (l > 0) buf[l - 1] = '\0';
    } else if (ch >= 32 && ch < 127 && l + 1 < cap) {
        buf[l] = (char)ch;
        buf[l + 1] = '\0';
    }
}

static void handle_key(opus_app_t *app, int ch) {
    if (app->modal != MODAL_NONE) {
        if (ch == 27) { app->modal = MODAL_NONE; app->needs_redraw = 1; return; }
        if (ch == '\r' || ch == '\n') { handle_modal_ok(app); return; }
        if (app->modal == MODAL_BTN_EDIT) {
            if (ch == '\t') { app->modal_focus ^= 1; app->needs_redraw = 1; return; }
            if (app->modal_focus == 0) edit_buf_char(app->edit_btn_tmp.label, sizeof(app->edit_btn_tmp.label), ch);
            else edit_buf_char(app->edit_btn_tmp.cmd, sizeof(app->edit_btn_tmp.cmd), ch);
            app->needs_redraw = 1;
        } else if (app->modal == MODAL_PROMPT) {
            edit_buf_char(app->modal_buf, sizeof(app->modal_buf), ch);
            app->needs_redraw = 1;
        }
        return;
    }

    opus_pane_t *p = &app->pane[app->active];
    if (p->path_focused) {
        if (ch == 27) { p->path_focused = 0; app->needs_redraw = 1; return; }
        if (ch == '\r' || ch == '\n') {
            p->path_focused = 0;
            opus_pane_set_path(p, p->path_edit, 1);
            opus_set_status(app, COL_TEXT, "%s (%d items)", p->path, p->count);
            return;
        }
        edit_buf_char(p->path_edit, sizeof(p->path_edit), ch);
        app->needs_redraw = 1;
        return;
    }

    if (ch == '\t') { app->active = 1 - app->active; app->needs_redraw = 1; }
    else if (ch == '\r' || ch == '\n') opus_op_open_selected(app);
    else if (ch == ' ') {
        if (p->cursor >= 0 && p->cursor < p->count) {
            p->entries[p->cursor].selected = !p->entries[p->cursor].selected;
            if (p->cursor + 1 < p->count) p->cursor++;
            opus_pane_recalc_sel(p);
            app->needs_redraw = 1;
        }
    } else if (ch == 'q' || ch == 'Q') app->running = 0;
    else if (ch == 'e' || ch == 'E') { opus_exec_builtin(app, "EDITMODE"); sync_edit_tb_tile(app); }
    else if (ch == 's' || ch == 'S') opus_exec_builtin(app, "SWAP");
    else if (ch == 'c' || ch == 'C') opus_op_copy(app, NULL);
    else if (ch == 'm' || ch == 'M') opus_op_move(app);
    else if (ch == 'r' || ch == 'R') opus_exec_builtin(app, "RESCAN");
    else if (ch == '/') opus_pane_parent(p);
    else if (ch >= '1' && ch <= '4') { app->bank_page = ch - '1'; app->needs_redraw = 1; }
}

int main(int argc, char **argv) {
    opus_app_t *app = (opus_app_t *)calloc(1, sizeof(opus_app_t));
    if (!app) return 1;
    app->running = 1;
    app->needs_redraw = 1;
    app->win = -1;
    app->rx_h = -1;

    opus_init_default_banks(app);
    opus_pane_set_path(&app->pane[0], "/sys", 1);
    opus_pane_set_path(&app->pane[1], "/ram", 1);
    (void)opus_load_config(app);

    int hold_ms = 0, open_menu = -1, edit_btn_cli = -1;
    const char *rx_cmds[16]; int n_rx = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--left") == 0 && i + 1 < argc) opus_pane_set_path(&app->pane[0], argv[++i], 1);
        else if (strcmp(argv[i], "--right") == 0 && i + 1 < argc) opus_pane_set_path(&app->pane[1], argv[++i], 1);
        else if (strcmp(argv[i], "--bank") == 0 && i + 1 < argc) {
            int b = atoi(argv[++i]) - 1;
            if (b >= 0 && b < OPUS_BANK_PAGES) app->bank_page = b;
        } else if (strcmp(argv[i], "--edit-btn") == 0 && i + 1 < argc) edit_btn_cli = atoi(argv[++i]);
        else if (strcmp(argv[i], "--open-menu") == 0 && i + 1 < argc) open_menu = atoi(argv[++i]);
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--rexx") == 0 && i + 1 < argc && n_rx < 16) rx_cmds[n_rx++] = argv[++i];
    }

    for (int i = 0; i < n_rx && app->running; i++) {
        char res[256] = { 0 };
        int rc = opus_handle_rexx_cmd(app, rx_cmds[i], res, sizeof(res));
        printf("[AIXOPUS-RX] %s => rc=%d res=%s\n", rx_cmds[i], rc, res);
    }
    fflush(stdout);
    if (!app->running) { free(app->view_buf); free(app); return 0; }

    if (ensure_fb(OPUS_INIT_W, OPUS_INIT_H - OPUS_CHROME_H) != 0) { free(app); return 1; }
    app->win = amiga_wb_win_open("AmI x64 Opus - Dual-Panel File Manager", OPUS_INIT_W, OPUS_INIT_H, AMIGA_WB_WIN_MENU);
    if (app->win < 0) {
        printf("[AIXOPUS] No Workbench window; L=%s(%d) R=%s(%d)\n",
               app->pane[0].path, app->pane[0].count, app->pane[1].path, app->pane[1].count);
        free(g_fb); free(app->view_buf); free(app);
        return 0;
    }
    setup_chrome(app);
    app->rx_h = amiga_rexx_port_open("AIXOPUS", app->rx_name, sizeof(app->rx_name));
    opus_set_status(app, COL_TEXT, "Ready | Click buttons to run, Shift+Click or Edit Mode to customize");
    if (edit_btn_cli >= 0 && edit_btn_cli < OPUS_BANK_TOTAL) opus_open_btn_editor(app, edit_btn_cli);
    opus_render(app);
    if (open_menu >= 0) (void)amiga_wb_win_chrome(app->win, 6, NULL, (unsigned long)open_menu);
    printf("[AIXOPUS-READY] port=%s L=%s(%d) R=%s(%d) bank=%d\n",
           app->rx_h >= 0 ? app->rx_name : "none",
           app->pane[0].path, app->pane[0].count,
           app->pane[1].path, app->pane[1].count,
           app->bank_page + 1);
    fflush(stdout);

    uint32_t t0 = now_ms();
    while (app->running) {
        if (hold_ms > 0 && (int)(now_ms() - t0) >= hold_ms) break;
        if (app->rx_h >= 0) {
            char rc_buf[512], rr_buf[256];
            int mid = amiga_rexx_port_poll(app->rx_h, rc_buf, sizeof(rc_buf));
            if (mid > 0) {
                int rrc = opus_handle_rexx_cmd(app, rc_buf, rr_buf, sizeof(rr_buf));
                amiga_rexx_port_reply(app->rx_h, mid, rrc, rr_buf);
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(app->win, &ev, 30) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) app->running = 0;
            else if (ev.type == AMIGA_WB_EV_RESIZE) {
                if (ev.w >= OPUS_MIN_W && ev.h >= 360) {
                    ensure_fb((int)ev.w, (int)ev.h);
                    app->needs_redraw = 1;
                }
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                handle_toolbar(app, (uint16_t)ev.code);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                handle_menu(app, (int)(ev.code & 0x1FU), (int)((ev.code >> 5) & 0x3FU));
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                handle_click(app, ev.x, ev.y, ev.code, ev.qual);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                handle_key(app, (int)(ev.code & 0xFFU));
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                if (app->modal == MODAL_VIEWER) {
                    if (ev.code == 0x4C && app->view_scroll > 0) app->view_scroll -= 3;
                    else if (ev.code == 0x4D) app->view_scroll += 3;
                    if (app->view_scroll < 0) app->view_scroll = 0;
                    app->needs_redraw = 1;
                } else if (app->modal == MODAL_NONE) {
                    opus_pane_t *p = &app->pane[app->active];
                    int pane_y, pane_h, bh, by, bth, sy;
                    layout_metrics(&pane_y, &pane_h, &bh, &by, &bth, &sy);
                    int vis = pane_visible_rows(pane_h);
                    if (ev.code == 0x4C && p->cursor > 0) {
                        p->cursor--;
                        if (p->cursor < p->scroll) p->scroll = p->cursor;
                        app->needs_redraw = 1;
                    } else if (ev.code == 0x4D && p->cursor + 1 < p->count) {
                        p->cursor++;
                        if (p->cursor >= p->scroll + vis) p->scroll = p->cursor - vis + 1;
                        app->needs_redraw = 1;
                    } else if (ev.code == 0x41) {
                        handle_key(app, '\b');
                    }
                }
            }
        }
        if (app->needs_redraw) opus_render(app);
    }

    if (app->rx_h >= 0) amiga_rexx_port_close(app->rx_h);
    amiga_wb_win_close(app->win);
    free(app->view_buf);
    free(g_fb);
    free(app);
    return 0;
}
