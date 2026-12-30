/* Native AmI x64 OS (MC68060 POSIX + AmigaOS Bridge) backend for AiSheet 1.0
 * Features:
 *   - Direct RTG ARGB32 Workbench window blitting (amiga_wb_win_blit)
 *   - Native window-attached pull-down menus (toolbar.library)
 *   - Enhanced 16-unit system clipboard (amiga_clip_write_ex / read_ex)
 *   - Native 55+ Amiga DataTypes image & text import (amiga_dt_decode_argb / text)
 *   - Native host memory query (amiga_mem_query)
 *   - Live public ARexx port (AISHEET.1)
 */
#include "aisheet.h"
#include "font_data.h"
#include "amigaos68k/amiga_lvo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int s_wb_win = -1;
static int s_rexx_h = -1;
static int s_clip_unit = 0;
static int s_hold_ms = 0;
static int s_elapsed = 0;
static int s_printed_ready = 0;

static void attach_as_menus(int wb_win)
{
    amiga_wb_menu_spec_t ms;
    int n = 0;
    memset(&ms, 0, sizeof(ms));
    ms.menu_count = 5;
    strcpy(ms.menu_titles[0], "Project");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Format");
    strcpy(ms.menu_titles[3], "Data");
    strcpy(ms.menu_titles[4], "Help");
    #define MI(m, fl, sc, lb) do { \
        ms.items[n].menu_idx = (m); ms.items[n].flags = (fl); \
        ms.items[n].shortcut = (sc); snprintf(ms.items[n].label, 40, "%s", (lb)); n++; \
    } while (0)
    MI(0, 0, 'N', "New");
    MI(0, 0, 'O', "Open...");
    MI(0, 0, 'S', "Save");
    MI(0, 0, 'P', "Print...");
    MI(0, 0, 0,   "Export PDF...");
    MI(0, 1, 0,   "");
    MI(0, 0, 'Q', "Quit");
    MI(1, 0, 'Z', "Undo");
    MI(1, 1, 0,   "");
    MI(1, 0, 'X', "Cut");
    MI(1, 0, 'C', "Copy");
    MI(1, 0, 'V', "Paste");
    MI(1, 0, 'A', "Select All");
    MI(2, 0, 'B', "Bold");
    MI(2, 0, 'I', "Italic");
    MI(2, 0, 'U', "Underline");
    MI(3, 0, 0,   "Sort Ascending");
    MI(3, 0, 0,   "Insert Chart");
    MI(4, 0, '?', "About AiSheet");
    #undef MI
    ms.item_count = (uint32_t)n;
    (void)amiga_wb_win_chrome(wb_win, 0, &ms, 1);
}

static int menu_to_as_cmd(uint32_t code)
{
    int m = (int)(code & 0x1FU), it = (int)((code >> 5) & 0x3FU);
    if (m == 0) {
        if (it == 0) return AS_CMD_NEW;
        if (it == 1) return AS_CMD_OPEN;
        if (it == 2) return AS_CMD_SAVE;
        if (it == 3) return AS_CMD_PRINT;
        if (it == 4) return AS_CMD_EXPORT_PDF_SHEET;
        if (it == 6) return AS_CMD_QUIT;
    } else if (m == 1) {
        if (it == 0) return AS_CMD_UNDO;
        if (it == 2) return AS_CMD_CUT;
        if (it == 3) return AS_CMD_COPY;
        if (it == 4) return AS_CMD_PASTE;
        if (it == 5) return AS_CMD_SELECT_ALL;
    } else if (m == 2) {
        if (it == 0) return AS_CMD_STYLE_BOLD;
        if (it == 1) return AS_CMD_STYLE_ITALIC;
        if (it == 2) return AS_CMD_STYLE_UNDER;
    } else if (m == 3) {
        if (it == 0) return AS_CMD_SORT_ASC;
        if (it == 1) return AS_CMD_INS_CHART_BAR;
    } else if (m == 4) {
        return AS_CMD_ABOUT;
    }
    return 0;
}

int as_plat_print_doc(AsApp *app)
{
    if (s_wb_win < 0 || !app) return 0;
    if (amiga_wb_print_window(s_wb_win, "AiSheet Workbook", 0, 0) >= 0) {
        snprintf(app->status_msg, sizeof(app->status_msg), "Sent sheet to Printer Requester");
        return 1;
    }
    return 0;
}

static unsigned int qual_to_as_mods(uint32_t q)
{
    unsigned int m = 0;
    if (q & 0x0003U) m |= AS_MOD_SHIFT;
    if (q & 0x0008U) m |= AS_MOD_CTRL;
    if (q & 0x00C0U) m |= AS_MOD_AMIGA;
    return m;
}

static int rawkey_to_as_key(uint32_t rk)
{
    switch (rk & 0x7FU) {
    case 0x4C: return AS_KEY_UP;
    case 0x4D: return AS_KEY_DOWN;
    case 0x4F: return AS_KEY_LEFT;
    case 0x4E: return AS_KEY_RIGHT;
    case 0x70: return AS_KEY_HOME;
    case 0x71: return AS_KEY_END;
    case 0x48: case 0x3F: return AS_KEY_PGUP;
    case 0x49: case 0x1F: return AS_KEY_PGDN;
    case 0x41: return AS_KEY_BACKSPACE;
    case 0x46: return AS_KEY_DELETE;
    case 0x44: return AS_KEY_RETURN;
    case 0x42: return AS_KEY_TAB;
    case 0x45: return AS_KEY_ESC;
    case 0x50: return AS_KEY_F1;
    case 0x51: return AS_KEY_F2;
    case 0x58: return AS_KEY_F9;
    default:   return 0;
    }
}

int as_plat_init(AsApp *app)
{
    const char *henv = getenv("AIX_HOLD_MS");
    s_hold_ms = (henv && henv[0]) ? atoi(henv) : 0;
    s_elapsed = 0;
    s_printed_ready = 0;

    if (access("support", F_OK) != 0 && access("/sys/Apps/AiSheet/support", F_OK) == 0) {
        (void)chdir("/sys/Apps/AiSheet");
    }

    int w = (app->win_w > 0) ? app->win_w : 960;
    int h = (app->win_h > 0) ? app->win_h : 620;
    if (w > 980) w = 980;
    if (h > 640) h = 640;
    app->win_w = w; app->win_h = h;

    s_wb_win = amiga_wb_win_open_at("AiSheet 1.0 (AmI x64 OS RTG)", 24, 24,
                                    (unsigned long)w, (unsigned long)h, AMIGA_WB_WIN_MENU);
    if (s_wb_win < 0) return 0;
    attach_as_menus(s_wb_win);

    amiga_wb_event_t ev;
    while (amiga_wb_win_poll_event(s_wb_win, &ev, 0) > 0) {
        if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 320 && ev.h >= 200) {
            app->win_w = (int)ev.w;
            app->win_h = (int)ev.h;
        }
    }

    s_rexx_h = amiga_rexx_port_open("AISHEET", app->arexx_port, sizeof(app->arexx_port));
    return 1;
}

void as_plat_shutdown(AsApp *app)
{
    (void)app;
    if (s_rexx_h >= 0) { amiga_rexx_port_close(s_rexx_h); s_rexx_h = -1; }
    if (s_wb_win >= 0) { amiga_wb_win_close(s_wb_win); s_wb_win = -1; }
}

void as_plat_present(AsApp *app)
{
    if (s_wb_win < 0 || !app || !app->fb || app->fb_w <= 0 || app->fb_h <= 0) return;
    (void)amiga_wb_win_blit(s_wb_win, app->fb, (unsigned long)app->fb_w, (unsigned long)app->fb_h);
    if (!s_printed_ready) {
        s_printed_ready = 1;
        printf("[AISHEET-READY] WIN=%dx%d SHEETS=%d PORT=%s\n",
               app->fb_w, app->fb_h, app->wb ? app->wb->sheet_count : 0,
               app->arexx_port[0] ? app->arexx_port : "AISHEET.1");
        fflush(stdout);
    }
}

int as_plat_poll_event(AsApp *app, AsEvent *ev)
{
    amiga_wb_event_t wev;
    if (!ev) return 0;
    memset(ev, 0, sizeof(*ev));

    if (s_rexx_h >= 0) {
        char rcmd[256], rres[256];
        int mid = amiga_rexx_port_poll(s_rexx_h, rcmd, sizeof(rcmd));
        if (mid > 0) {
            int rc = as_ui_exec_arexx_line(app, rcmd, rres, sizeof(rres));
            (void)amiga_rexx_port_reply(s_rexx_h, mid, rc, rres);
            app->need_redraw = 1;
        }
    }

    if (s_wb_win >= 0 && amiga_wb_win_poll_event(s_wb_win, &wev, 25) > 0) {
        unsigned int mods = qual_to_as_mods(wev.qual);
        if (wev.type == AMIGA_WB_EV_CLOSE) { ev->type = AS_EV_QUIT; return 1; }
        if (wev.type == AMIGA_WB_EV_RESIZE && wev.w >= 320 && wev.h >= 200) {
            ev->type = AS_EV_RESIZE; ev->w = (int)wev.w; ev->h = (int)wev.h; return 1;
        }
        if (wev.type == AMIGA_WB_EV_MENUPICK) {
            int cmd = menu_to_as_cmd(wev.code);
            if (cmd) { ev->type = AS_EV_MENU; ev->cmd = cmd; return 1; }
        }
        if (wev.type == AMIGA_WB_EV_MOUSE_DOWN) { ev->type = AS_EV_MOUSEDOWN; ev->x = wev.x; ev->y = wev.y; ev->mod = mods; return 1; }
        if (wev.type == AMIGA_WB_EV_MOUSE_MOVE) { ev->type = AS_EV_MOUSEMOVE; ev->x = wev.x; ev->y = wev.y; ev->mod = mods; return 1; }
        if (wev.type == AMIGA_WB_EV_MOUSE_UP)   { ev->type = AS_EV_MOUSEUP;   ev->x = wev.x; ev->y = wev.y; ev->mod = mods; return 1; }
        if (wev.type == AMIGA_WB_EV_RAWKEY) {
            int k = rawkey_to_as_key(wev.code);
            if (k) { ev->type = AS_EV_KEY; ev->key = k; ev->mod = mods; return 1; }
        }
        if (wev.type == AMIGA_WB_EV_KEY) {
            uint32_t c = wev.code;
            ev->type = AS_EV_KEY;
            ev->mod = mods;
            if (c == '\r' || c == '\n') ev->key = AS_KEY_RETURN;
            else if (c == '\b' || c == 127) ev->key = AS_KEY_BACKSPACE;
            else if (c == '\t') ev->key = AS_KEY_TAB;
            else if (c == 0x1B) ev->key = AS_KEY_ESC;
            else {
                if ((mods & AS_MOD_CTRL) && c >= 1 && c <= 26) c = 'a' + (c - 1);
                ev->key = (int)(c & 0x7FU);
            }
            return 1;
        }
    }

    if (s_hold_ms > 0) {
        s_elapsed += 25;
        if (s_elapsed >= s_hold_ms) { ev->type = AS_EV_QUIT; return 1; }
    }
    return 0;
}

void as_plat_set_title(AsApp *app, const char *title) { (void)app; (void)title; }
void as_plat_sync_toolbar(AsApp *app) { (void)app; }
int  as_plat_file_dialog(AsApp *app, const char *title, int save, char *path_out, size_t cap)
{
    (void)app;
    if (!path_out || cap == 0) return 0;
    return amiga_wb_file_req(title, save, "/sys/Apps/AiSheet", path_out, path_out, (unsigned long)cap) > 0 ? 1 : 0;
}
int  as_plat_font_dialog(AsApp *app, char *font_name_out, size_t cap, int *size_out)
{ (void)app; (void)font_name_out; (void)cap; (void)size_out; return 0; }

size_t as_plat_avail_mem(void)
{
    amiga_mem_info_t mi;
    if (amiga_mem_query(&mi) == 0 && mi.exec_free_bytes > 0) return (size_t)mi.exec_free_bytes;
    return 64U * 1024U * 1024U;
}

void as_plat_get_date(int *year, int *month, int *day)
{
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (tm) {
        if (year) *year = tm->tm_year + 1900;
        if (month) *month = tm->tm_mon + 1;
        if (day) *day = tm->tm_mday;
    } else {
        if (year) *year = 2026;
        if (month) *month = 12;
        if (day) *day = 29;
    }
}

int as_plat_file_exists(const char *path)
{
    struct stat st;
    return (path && *path && stat(path, &st) == 0);
}

void as_plat_clip_set_unit(int unit) { s_clip_unit = (unit >= 0 && unit < AMIGA_CLIP_MAX_UNITS) ? unit : 0; }
int  as_plat_clip_get_unit(void) { return s_clip_unit; }

int as_plat_clip_write_text(const char *text)
{
    if (!text) return 0;
    return amiga_clip_write_ex(s_clip_unit, text, (unsigned long)strlen(text), 0UL, "AiSheet") >= 0 ? 1 : 0;
}

char *as_plat_clip_read_text(void)
{
    amiga_clip_info_t info;
    if (amiga_clip_get_info(s_clip_unit, &info) != 0 || info.len == 0) return NULL;
    char *buf = (char *)malloc(info.len + 1U);
    if (!buf) return NULL;
    int got = amiga_clip_read_ex(s_clip_unit, 0UL, buf, info.len, AMIGA_CLIPF_UNWRAP_FTXT, NULL);
    if (got <= 0) { free(buf); return NULL; }
    buf[got] = '\0';
    return buf;
}

int as_plat_clip_write_ilbm(const uint32_t *argb, int w, int h)
{
    uint8_t *iff = NULL; size_t len = 0;
    if (!as_img_encode_ilbm_mem(argb, w, h, &iff, &len) || !iff) return 0;
    int ok = amiga_clip_write_ex(s_clip_unit, iff, (unsigned long)len, 0UL, "AiSheet") >= 0 ? 1 : 0;
    free(iff);
    return ok;
}

int as_plat_clip_read_ilbm(uint32_t **argb_out, int *w_out, int *h_out)
{
    amiga_clip_info_t info;
    if (!argb_out || !w_out || !h_out) return 0;
    if (amiga_clip_get_info(s_clip_unit, &info) != 0 || info.len < 16) return 0;
    uint8_t *buf = (uint8_t *)malloc(info.len);
    if (!buf) return 0;
    int got = amiga_clip_read_ex(s_clip_unit, 0UL, buf, info.len, 0UL, NULL);
    int ok = (got > 0) ? as_img_decode_ilbm_mem(buf, (size_t)got, argb_out, w_out, h_out) : 0;
    free(buf);
    return ok;
}

int as_plat_dt_import_image(const char *path, uint32_t **argb_out, int *w_out, int *h_out)
{
    amiga_dt_info_t info;
    size_t max_px = 1024U * 1024U;
    if (!path || !argb_out || !w_out || !h_out) return 0;
    uint32_t *buf = (uint32_t *)malloc(max_px * 4U);
    if (!buf) return 0;
    memset(&info, 0, sizeof(info));
    if (amiga_dt_decode_argb(path, &info, buf, (unsigned long)(max_px * 4U)) == 0 &&
        info.w > 0 && info.h > 0) {
        *argb_out = buf; *w_out = (int)info.w; *h_out = (int)info.h;
        return 1;
    }
    free(buf);
    return 0;
}

int as_plat_dt_import_text(const char *path, char **text_out)
{
    if (text_out) *text_out = NULL;
    if (!path || !text_out) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); return 0; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[nr] = '\0';
    *text_out = buf;
    return 1;
}

int as_plat_dt_export_image(const char *path, const uint32_t *argb, int w, int h)
{
    return as_img_save_ilbm(path, argb, w, h);
}

int as_plat_dt_export_text(const char *path, const char *text) { (void)path; (void)text; return 0; }

typedef struct AixWbFont { char name[48]; int size; } AixWbFont;

int as_plat_wb_font_scan(void (*cb)(const char *name, int size, void *ud), void *ud)
{
    if (!cb) return 0;
    cb("topaz.font", 8, ud);
    return 1;
}

void *as_plat_wb_font_open(const char *name, int size)
{
    if (!name || !*name) return NULL;
    AixWbFont *f = (AixWbFont *)calloc(1, sizeof(AixWbFont));
    if (!f) return NULL;
    as_strlcpy(f->name, name, sizeof(f->name));
    f->size = size > 0 ? size : 8;
    return f;
}

void as_plat_wb_font_close(void *handle) { free(handle); }

int as_plat_wb_font_render(void *handle, char ch, uint8_t style_flags,
                           uint8_t **alpha_out, int *w_out, int *h_out,
                           int *left_out, int *top_out, int *adv_out)
{
    (void)handle;
    unsigned char uc = (unsigned char)ch;
    if (uc < 32 || uc > 126) uc = '?';
    const uint8_t *g = as_font_8x8[uc - 32];
    int bold = (style_flags & AS_STYLE_BOLD) ? 1 : 0;
    int ital = (style_flags & AS_STYLE_ITALIC) ? 2 : 0;
    int w = 8 + bold + ital, h = 8;
    uint8_t *alpha = (uint8_t *)calloc((size_t)w * (size_t)h, 1);
    if (!alpha) return 0;
    for (int y = 0; y < 8; y++) {
        uint8_t row = g[y];
        int sx = ital ? ((7 - y) / 4) : 0;
        for (int x = 0; x < 8; x++) {
            if (row & (0x80 >> x)) {
                int ox = x + sx;
                if (ox < w) alpha[y * w + ox] = 255;
                if (bold && ox + 1 < w) alpha[y * w + ox + 1] = 255;
            }
        }
    }
    *alpha_out = alpha; *w_out = w; *h_out = h;
    *left_out = 0; *top_out = 7; *adv_out = 8 + bold;
    return 1;
}

int as_plat_arexx_run_script(AsApp *app, const char *path)
{
    return as_ui_exec_arexx_file(app, path);
}
