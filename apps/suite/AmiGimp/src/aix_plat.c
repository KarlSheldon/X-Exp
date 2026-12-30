/* Native AmI x64 OS (MC68060 POSIX + AmigaOS Bridge) backend for AmiGimp 3.2
 * Features:
 *   - Direct RTG ARGB32 Workbench window blitting (amiga_wb_win_blit)
 *   - Native window-attached pull-down menus (toolbar.library)
 *   - Enhanced 16-unit system clipboard (amiga_clip_write_ex / read_ex)
 *   - Native 55+ Amiga DataTypes image & text import (amiga_dt_decode_argb / text)
 *   - Live public ARexx port (AMIGIMP.1)
 */
#include "ag.h"
#include "amigaos68k/amiga_lvo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int aix_clip_write(int unit, const uint8_t *data, size_t len)
{
    if (!data || len == 0) return 0;
    if (unit < 0 || unit >= AMIGA_CLIP_MAX_UNITS) unit = 0;
    return amiga_clip_write_ex(unit, data, (unsigned long)len, 0UL, "AmiGimp") >= 0 ? 1 : 0;
}

static int aix_clip_read(int unit, uint8_t **out, size_t *out_len)
{
    amiga_clip_info_t info;
    uint8_t *buf;
    int got;
    if (!out || !out_len) return 0;
    *out = NULL; *out_len = 0;
    if (unit < 0 || unit >= AMIGA_CLIP_MAX_UNITS) unit = 0;
    if (amiga_clip_get_info(unit, &info) != 0 || info.len == 0) return 0;
    buf = (uint8_t *)malloc(info.len);
    if (!buf) return 0;
    got = amiga_clip_read_ex(unit, 0UL, buf, info.len, 0UL, NULL);
    if (got <= 0) { free(buf); return 0; }
    *out = buf;
    *out_len = (size_t)got;
    return 1;
}

static int aix_dt_load_picture(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    amiga_dt_info_t info;
    uint32_t *buf;
    size_t max_px = 1024U * 1024U;
    if (!path || !out_argb || !out_w || !out_h) return 0;
    *out_argb = NULL; *out_w = 0; *out_h = 0;
    buf = (uint32_t *)malloc(max_px * 4U);
    if (!buf) return 0;
    memset(&info, 0, sizeof(info));
    if (amiga_dt_decode_argb(path, &info, buf, (unsigned long)(max_px * 4U)) == 0 &&
        info.w > 0 && info.h > 0) {
        *out_argb = buf;
        *out_w = (int)info.w;
        *out_h = (int)info.h;
        return 1;
    }
    free(buf);
    return 0;
}

static int aix_dt_load_text(const char *path, char **out_text, size_t *out_len)
{
    amiga_dt_info_t info;
    char *buf;
    size_t cap = 65536U;
    if (!path || !out_text || !out_len) return 0;
    *out_text = NULL; *out_len = 0;
    buf = (char *)calloc(1, cap);
    if (!buf) return 0;
    memset(&info, 0, sizeof(info));
    if (amiga_dt_decode_text(path, &info, buf, (unsigned long)(cap - 1U)) == 0 && buf[0]) {
        *out_text = buf;
        *out_len = strlen(buf);
        return 1;
    }
    free(buf);
    return 0;
}

static int aix_file_req(AgApp *app, const char *title, int save, char *out_path, size_t cap)
{
    char init_dir[160] = "/sys/Apps/AmiGimp";
    char init_file[96] = "";
    (void)app;
    if (!out_path || cap == 0) return 0;
    if (out_path[0]) {
        const char *sl = strrchr(out_path, '/');
        if (sl) {
            size_t dl = (size_t)(sl - out_path);
            if (dl >= sizeof(init_dir)) dl = sizeof(init_dir) - 1;
            memcpy(init_dir, out_path, dl);
            init_dir[dl] = '\0';
            snprintf(init_file, sizeof(init_file), "%s", sl + 1);
        } else {
            snprintf(init_file, sizeof(init_file), "%s", out_path);
        }
    }
    return amiga_wb_file_req(title, save, init_dir, init_file, out_path, (unsigned long)cap) > 0 ? 1 : 0;
}

static uint32_t qual_to_ag_mods(uint32_t q)
{
    uint32_t m = 0;
    if (q & 0x0003U) m |= AG_MOD_SHIFT;   /* IEQUALIFIER_LSHIFT | RSHIFT */
    if (q & 0x0008U) m |= AG_MOD_CTRL;    /* IEQUALIFIER_CONTROL */
    if (q & 0x0030U) m |= AG_MOD_ALT;     /* IEQUALIFIER_LALT | RALT */
    if (q & 0x00C0U) m |= AG_MOD_AMIGA;   /* IEQUALIFIER_LCOMMAND | RCOMMAND */
    return m;
}

static int rawkey_to_ag_key(uint32_t rk)
{
    switch (rk & 0x7FU) {
    case 0x4C: return AG_KEY_UP;
    case 0x4D: return AG_KEY_DOWN;
    case 0x4E: return AG_KEY_RIGHT;
    case 0x4F: return AG_KEY_LEFT;
    case 0x46: return AG_KEY_DELETE;
    case 0x41: return AG_KEY_BACKSPACE;
    case 0x42: return AG_KEY_TAB;
    case 0x44: return AG_KEY_RETURN;
    case 0x45: return AG_KEY_ESC;
    default:   return AG_KEY_NONE;
    }
}

static void attach_ag_menus(int wb_win)
{
    amiga_wb_menu_spec_t ms;
    int n = 0;
    memset(&ms, 0, sizeof(ms));
    ms.menu_count = 6;
    strcpy(ms.menu_titles[0], "File");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Select");
    strcpy(ms.menu_titles[3], "Layer");
    strcpy(ms.menu_titles[4], "Filters");
    strcpy(ms.menu_titles[5], "Help");
    #define MI(m, fl, sc, lb) do { \
        ms.items[n].menu_idx = (m); ms.items[n].flags = (fl); \
        ms.items[n].shortcut = (sc); snprintf(ms.items[n].label, 40, "%s", (lb)); n++; \
    } while (0)
    MI(0, 0, 'N', "New");
    MI(0, 0, 'O', "Open...");
    MI(0, 0, 'S', "Save (.xcf)");
    MI(0, 0, 'W', "Save As...");
    MI(0, 0, 'P', "Print...");
    MI(0, 1, 0,   "");
    MI(0, 0, 'Q', "Quit");
    MI(1, 0, 'Z', "Undo");
    MI(1, 0, 'Y', "Redo");
    MI(1, 1, 0,   "");
    MI(1, 0, 'X', "Cut (IFF Clip)");
    MI(1, 0, 'C', "Copy (IFF Clip)");
    MI(1, 0, 'V', "Paste (IFF Clip)");
    MI(2, 0, 'A', "Select All");
    MI(2, 0, 0,   "Select None");
    MI(3, 0, 0,   "New Layer");
    MI(3, 0, 0,   "Duplicate Layer");
    MI(3, 0, 0,   "Flatten Image");
    MI(4, 0, 0,   "Gaussian Blur");
    MI(4, 0, 0,   "Sharpen");
    MI(4, 0, 0,   "Desaturate");
    MI(5, 0, '?', "About AmiGimp 3.2");
    #undef MI
    ms.item_count = (uint32_t)n;
    (void)amiga_wb_win_chrome(wb_win, 0, &ms, 1);
}

#define AG_CMD_PRINT_WIN 9999

static int menu_to_ag_cmd(uint32_t code)
{
    int m = (int)(code & 0x1FU), it = (int)((code >> 5) & 0x3FU);
    if (m == 0) {
        if (it == 0) return AG_CMD_NEW;
        if (it == 1) return AG_CMD_OPEN;
        if (it == 2) return AG_CMD_SAVE_XCF;
        if (it == 3) return AG_CMD_SAVE_AS;
        if (it == 4) return AG_CMD_PRINT_WIN;
        if (it == 6) return AG_CMD_QUIT;
    } else if (m == 1) {
        if (it == 0) return AG_CMD_UNDO;
        if (it == 1) return AG_CMD_REDO;
        if (it == 3) return AG_CMD_CUT;
        if (it == 4) return AG_CMD_COPY;
        if (it == 5) return AG_CMD_PASTE;
    } else if (m == 2) {
        if (it == 0) return AG_CMD_SEL_ALL;
        if (it == 1) return AG_CMD_SEL_NONE;
    } else if (m == 3) {
        if (it == 0) return AG_CMD_LAYER_NEW;
        if (it == 1) return AG_CMD_LAYER_DUP;
        if (it == 2) return AG_CMD_IMG_FLATTEN;
    } else if (m == 4) {
        if (it == 0) return AG_CMD_FLT_BLUR;
        if (it == 1) return AG_CMD_FLT_SHARPEN;
        if (it == 2) return AG_CMD_COL_DESATURATE;
    } else if (m == 5) {
        return AG_CMD_ABOUT;
    }
    return 0;
}

int ag_plat_run(AgApp *app)
{
    int wb_win, rexx_h, hold_ms = 0, elapsed = 0;
    const char *henv = getenv("AIX_HOLD_MS");
    if (henv && henv[0]) hold_ms = atoi(henv);

    app->plat_file_req        = aix_file_req;
    app->plat_clip_write      = aix_clip_write;
    app->plat_clip_read       = aix_clip_read;
    app->plat_dt_load_picture = aix_dt_load_picture;
    app->plat_dt_load_text    = aix_dt_load_text;

    if (access("support", F_OK) != 0 && access("/sys/Apps/AmiGimp/support", F_OK) == 0) {
        (void)chdir("/sys/Apps/AmiGimp");
    }

    int w = app->win_w > 0 ? app->win_w : 960;
    int h = app->win_h > 0 ? app->win_h : 620;
    if (w > 980) w = 980;
    if (h > 640) h = 640;
    app->win_w = w; app->win_h = h;

    wb_win = amiga_wb_win_open_at("AmiGimp 3.2 (AmI x64 OS RTG)", 20, 26,
                                  (unsigned long)w, (unsigned long)h, AMIGA_WB_WIN_MENU);
    if (wb_win < 0) {
        fprintf(stderr, "AmiGimp: failed to open Workbench window\n");
        return 1;
    }
    attach_ag_menus(wb_win);

    amiga_wb_event_t ev;
    while (amiga_wb_win_poll_event(wb_win, &ev, 0) > 0) {
        if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 320 && ev.h >= 200) {
            app->win_w = (int)ev.w;
            app->win_h = (int)ev.h;
        }
    }

    rexx_h = amiga_rexx_port_open("AMIGIMP", app->opts.arexx_port, sizeof(app->opts.arexx_port));
    app->running = 1;
    app->dirty_composite = 1;
    app->dirty_render = 1;

    ag_render_app(app);
    if (app->fb && app->fb_w > 0 && app->fb_h > 0) {
        (void)amiga_wb_win_blit(wb_win, app->fb, (unsigned long)app->fb_w, (unsigned long)app->fb_h);
    }
    app->dirty_render = 0;

    printf("[AMIGIMP-READY] WIN=%dx%d IMG=%dx%d LAYERS=%d PORT=%s\n",
           app->fb_w, app->fb_h, app->img.w, app->img.h, app->img.layer_count,
           app->opts.arexx_port[0] ? app->opts.arexx_port : "AMIGIMP.1");
    fflush(stdout);

    while (app->running) {
        int got = amiga_wb_win_poll_event(wb_win, &ev, 25);
        if (got > 0) {
            uint32_t mods = qual_to_ag_mods(ev.qual);
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                app->running = 0;
            } else if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 320 && ev.h >= 200) {
                app->win_w = (int)ev.w;
                app->win_h = (int)ev.h;
                app->dirty_render = 1;
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int cmd = menu_to_ag_cmd(ev.code);
                if (cmd == AG_CMD_PRINT_WIN) {
                    (void)amiga_wb_print_window(wb_win, "AmiGimp Artwork", 0, 0);
                    snprintf(app->status_msg, sizeof(app->status_msg), "Sent image to Printer Requester");
                    app->dirty_render = 1;
                } else if (cmd) ag_exec_cmd(app, cmd);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                ag_handle_mouse_down(app, ev.x, ev.y, 0, mods, 0);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_MOVE) {
                ag_handle_mouse_move(app, ev.x, ev.y, mods);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_UP) {
                ag_handle_mouse_up(app, ev.x, ev.y, 0);
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                int k = rawkey_to_ag_key(ev.code);
                if (k != AG_KEY_NONE) ag_handle_key(app, k, 0, mods);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                char ch = (char)(ev.code & 0xFFU);
                if (ch == 16 || ((mods & AG_MOD_CTRL) && (ch == 'p' || ch == 'P'))) {
                    (void)amiga_wb_print_window(wb_win, "AmiGimp Artwork", 0, 0);
                    snprintf(app->status_msg, sizeof(app->status_msg), "Opened Print dialog (PDF default if no printer)");
                    app->dirty_render = 1;
                    continue;
                }
                int k = AG_KEY_NONE;
                if (ch == '\r' || ch == '\n') k = AG_KEY_RETURN;
                else if (ch == '\b' || ch == 127) k = AG_KEY_BACKSPACE;
                else if (ch == '\t') k = AG_KEY_TAB;
                else if (ch == 0x1B) k = AG_KEY_ESC;
                ag_handle_key(app, k, ch, mods);
            }
        }
        if (rexx_h >= 0) {
            char rcmd[256], rres[256];
            int mid = amiga_rexx_port_poll(rexx_h, rcmd, sizeof(rcmd));
            if (mid > 0) {
                int rc = ag_arexx_exec(app, rcmd, rres, sizeof(rres));
                (void)amiga_rexx_port_reply(rexx_h, mid, rc, rres);
                app->dirty_render = 1;
            }
        }
        if (app->dirty_render || app->dirty_composite) {
            ag_render_app(app);
            if (app->fb && app->fb_w > 0 && app->fb_h > 0) {
                (void)amiga_wb_win_blit(wb_win, app->fb, (unsigned long)app->fb_w, (unsigned long)app->fb_h);
            }
            app->dirty_render = 0;
        }
        if (hold_ms > 0) {
            elapsed += 25;
            if (elapsed >= hold_ms) break;
        }
    }

    if (rexx_h >= 0) amiga_rexx_port_close(rexx_h);
    amiga_wb_win_close(wb_win);
    return 0;
}
