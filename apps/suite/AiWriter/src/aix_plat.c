/* Native AmI x64 OS (MC68060 POSIX + AmigaOS Bridge) backend for AiWriter 1.0
 * Features:
 *   - Direct RTG ARGB32 Workbench window blitting (amiga_wb_win_blit)
 *   - Native window-attached pull-down menus (toolbar.library)
 *   - Enhanced 16-unit system clipboard (amiga_clip_write_ex / read_ex)
 *   - Native 55+ Amiga DataTypes image & text import (amiga_dt_decode_argb / text)
 *   - Live public ARexx port (AIWRITER.1)
 */
#include "fw.h"
#include "amigaos68k/amiga_lvo.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

void fw_plat_get_datetime(char *date_out, size_t dcap, char *time_out, size_t tcap)
{
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) {
        if (date_out && dcap) strftime(date_out, dcap, "%m/%d/%Y", tm);
        if (time_out && tcap) strftime(time_out, tcap, "%H:%M", tm);
    } else {
        if (date_out && dcap) fw_strlcpy(date_out, FW_DATE, dcap);
        if (time_out && tcap) fw_strlcpy(time_out, "12:00", tcap);
    }
}

int fw_plat_file_exists(const char *path)
{
    struct stat st;
    if (!path || !*path) return 0;
    return stat(path, &st) == 0;
}

int fw_plat_backup_file(const char *path)
{
    char bak[300];
    FILE *src, *dst;
    uint8_t buf[4096];
    size_t n;
    if (!path || !*path) return 0;
    snprintf(bak, sizeof(bak), "%s.BAK", path);
    src = fopen(path, "rb");
    if (!src) return 0;
    dst = fopen(bak, "wb");
    if (!dst) { fclose(src); return 0; }
    while ((n = fread(buf, 1, sizeof(buf), src)) > 0) fwrite(buf, 1, n, dst);
    fclose(dst);
    fclose(src);
    return 1;
}

int fw_plat_list_dir(const char *dir, FwDirEntry *out, int max_out)
{
    DIR *d;
    struct dirent *de;
    int cnt = 0;
    if (!out || max_out <= 0) return 0;
    d = opendir(dir && *dir ? dir : ".");
    if (!d) return 0;
    while (cnt < max_out && (de = readdir(d)) != NULL) {
        char full[512];
        struct stat st;
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        snprintf(full, sizeof(full), "%s/%s", dir && *dir ? dir : ".", de->d_name);
        fw_strlcpy(out[cnt].name, de->d_name, sizeof(out[cnt].name));
        out[cnt].is_dir = 0;
        out[cnt].size = 0;
        if (stat(full, &st) == 0) {
            out[cnt].is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
            out[cnt].size = (uint32_t)st.st_size;
        }
        cnt++;
    }
    closedir(d);
    return cnt;
}

int fw_plat_parse_workbench(void *wbstartup, FwOptions *opts, FwPrefs *prefs)
{
    (void)wbstartup; (void)opts; (void)prefs;
    return 0;
}

int fw_plat_file_dialog(FwApp *app, int save_mode, const char *title,
                        const char *init_dir, char *out_path, size_t out_cap)
{
    (void)app;
    if (!out_path || out_cap == 0) return 0;
    return amiga_wb_file_req(title, save_mode, init_dir, "", out_path, (unsigned long)out_cap) > 0 ? 1 : 0;
}

int fw_plat_clip_write(int unit, const uint8_t *iff_data, size_t iff_len)
{
    if (unit < 0 || unit >= AMIGA_CLIP_MAX_UNITS) unit = 0;
    if (!iff_data || iff_len == 0) { (void)amiga_clip_clear(unit); return 1; }
    return amiga_clip_write_ex(unit, iff_data, (unsigned long)iff_len, 0UL, "AiWriter") >= 0 ? 1 : 0;
}

int fw_plat_clip_read(int unit, uint8_t **out_iff, size_t *out_len)
{
    amiga_clip_info_t info;
    uint8_t *buf;
    int got;
    if (!out_iff || !out_len) return 0;
    *out_iff = NULL; *out_len = 0;
    if (unit < 0 || unit >= AMIGA_CLIP_MAX_UNITS) unit = 0;
    if (amiga_clip_get_info(unit, &info) != 0 || info.len == 0) return 0;
    buf = (uint8_t *)malloc(info.len);
    if (!buf) return 0;
    got = amiga_clip_read_ex(unit, 0UL, buf, info.len, 0UL, NULL);
    if (got <= 0) { free(buf); return 0; }
    *out_iff = buf;
    *out_len = (size_t)got;
    return 1;
}

int fw_plat_clip_inspect(int unit, char *form_id_out, size_t *size_out)
{
    uint8_t hdr[16];
    amiga_clip_info_t info;
    if (form_id_out) form_id_out[0] = '\0';
    if (size_out) *size_out = 0;
    if (unit < 0 || unit >= AMIGA_CLIP_MAX_UNITS) unit = 0;
    if (amiga_clip_get_info(unit, &info) != 0 || info.len < 12) return 0;
    if (amiga_clip_read_ex(unit, 0UL, hdr, 12UL, 0UL, NULL) < 12) return 0;
    if (memcmp(hdr, "FORM", 4) != 0) return 0;
    if (form_id_out) {
        form_id_out[0] = (char)hdr[8]; form_id_out[1] = (char)hdr[9];
        form_id_out[2] = (char)hdr[10]; form_id_out[3] = (char)hdr[11];
        form_id_out[4] = '\0';
    }
    if (size_out) *size_out = info.len;
    return 1;
}

void fw_plat_clip_clear(int unit)
{
    if (unit < 0 || unit >= AMIGA_CLIP_MAX_UNITS) unit = 0;
    (void)amiga_clip_clear(unit);
}

int fw_plat_dt_probe(const char *path, char *group_out, size_t gcap, char *name_out, size_t ncap)
{
    amiga_dt_info_t info;
    if (group_out && gcap) group_out[0] = '\0';
    if (name_out && ncap) name_out[0] = '\0';
    if (!path || amiga_dt_probe(path, &info) != 0 || info.group_id == 0) return 0;
    if (group_out && gcap) fw_strlcpy(group_out, info.group_id == 0x70696374UL ? "picture" : "data", gcap);
    if (name_out && ncap) fw_strlcpy(name_out, info.base_name[0] ? info.base_name : "datatype", ncap);
    return 1;
}

int fw_plat_dt_load_picture(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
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

int fw_plat_dt_load_text(const char *path, char **out_text, size_t *out_len)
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

int fw_plat_dt_clip_picture(int unit, uint32_t **out_argb, int *out_w, int *out_h)
{
    uint8_t *data = NULL;
    size_t len = 0;
    int ok = 0;
    if (!fw_plat_clip_read(unit, &data, &len) || !data || len < 16) { free(data); return 0; }
    FILE *f = fopen("/tmp/fw_clip_img.dat", "wb");
    if (f) {
        fwrite(data, 1, len, f);
        fclose(f);
        ok = fw_plat_dt_load_picture("/tmp/fw_clip_img.dat", out_argb, out_w, out_h);
    }
    free(data);
    return ok;
}

int fw_plat_arexx_set_var(FwApp *app, const char *name, const char *val) { (void)app; (void)name; (void)val; return 0; }
int fw_plat_arexx_get_var(FwApp *app, const char *name, char *out, size_t cap) { (void)app; (void)name; if (out && cap) out[0] = '\0'; return 0; }
int fw_plat_arexx_launch(FwApp *app, const char *script_or_cmd, int is_string) { (void)app; (void)script_or_cmd; (void)is_string; return 0; }
void fw_plat_arexx_window_op(FwApp *app, int op) { (void)app; (void)op; }
void fw_plat_shutdown(void) {}

static int s_fw_wb_win = -1;

int fw_plat_print_doc(FwApp *app)
{
    char err[128] = "";
    if (s_fw_wb_win < 0 || !app) return 0;
    fw_layout_compute(&app->layout, &app->doc);
    (void)fw_export_pdf(&app->doc, &app->layout, "/tmp/aiwriter_print.pdf", err, sizeof(err));
    if (amiga_wb_print_window(s_fw_wb_win, "AiWriter Document", 0, 0) >= 0) {
        fw_ui_set_status(app, "Sent document to Printer Requester");
        return 1;
    }
    fw_ui_set_status(app, "Print requester failed");
    return 0;
}

static void attach_fw_menus(int wb_win)
{
    amiga_wb_menu_spec_t ms;
    int n = 0;
    memset(&ms, 0, sizeof(ms));
    ms.menu_count = 5;
    strcpy(ms.menu_titles[0], "Project");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Type");
    strcpy(ms.menu_titles[3], "View");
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
    MI(1, 1, 0,   "");
    MI(1, 0, 'K', "Spell Check (UK)");
    MI(2, 0, 'B', "Bold");
    MI(2, 0, 'I', "Italic");
    MI(2, 0, 'U', "Underline");
    MI(2, 1, 0,   "");
    MI(2, 0, 0,   "Align Left");
    MI(2, 0, 0,   "Align Center");
    MI(2, 0, 0,   "Align Right");
    MI(2, 0, 0,   "Justify Full");
    MI(3, 0, '+', "Zoom In");
    MI(3, 0, '-', "Zoom Out");
    MI(3, 0, '0', "Fit Width");
    MI(4, 0, '?', "About AiWriter");
    #undef MI
    ms.item_count = (uint32_t)n;
    (void)amiga_wb_win_chrome(wb_win, 0, &ms, 1);
}

static int menu_to_fw_cmd(uint32_t code)
{
    int m = (int)(code & 0x1FU), it = (int)((code >> 5) & 0x3FU);
    if (m == 0) {
        if (it == 0) return FW_CMD_NEW;
        if (it == 1) return FW_CMD_OPEN;
        if (it == 2) return FW_CMD_SAVE;
        if (it == 3) return FW_CMD_PRINT;
        if (it == 4) return FW_CMD_EXPORT_PDF;
        if (it == 6) return FW_CMD_QUIT;
    } else if (m == 1) {
        if (it == 0) return FW_CMD_UNDO;
        if (it == 2) return FW_CMD_CUT;
        if (it == 3) return FW_CMD_COPY;
        if (it == 4) return FW_CMD_PASTE;
        if (it == 5) return FW_CMD_SELECT_ALL;
        if (it == 7) return FW_CMD_SPELLER;
    } else if (m == 2) {
        if (it == 0) return FW_CMD_STYLE_BOLD;
        if (it == 1) return FW_CMD_STYLE_ITALIC;
        if (it == 2) return FW_CMD_STYLE_UNDER;
        if (it == 4) return FW_CMD_ALIGN_LEFT;
        if (it == 5) return FW_CMD_ALIGN_CENTER;
        if (it == 6) return FW_CMD_ALIGN_RIGHT;
        if (it == 7) return FW_CMD_ALIGN_FULL;
    } else if (m == 3) {
        if (it == 0) return FW_CMD_ZOOM_IN;
        if (it == 1) return FW_CMD_ZOOM_OUT;
        if (it == 2) return FW_CMD_VIEW_FIT_WIDTH;
    } else if (m == 4) {
        return FW_CMD_ABOUT;
    }
    return 0;
}

static int rawkey_to_fw_key(uint32_t rk)
{
    switch (rk & 0x7FU) {
    case 0x4F: return FW_KEY_LEFT;
    case 0x4E: return FW_KEY_RIGHT;
    case 0x4C: return FW_KEY_UP;
    case 0x4D: return FW_KEY_DOWN;
    case 0x41: return FW_KEY_BACKSPACE;
    case 0x46: return FW_KEY_DELETE;
    case 0x44: return FW_KEY_RETURN;
    case 0x42: return FW_KEY_TAB;
    case 0x45: return FW_KEY_ESC;
    case 0x70: return FW_KEY_HOME;
    case 0x71: return FW_KEY_END;
    case 0x48: case 0x3F: return FW_KEY_PGUP;
    case 0x49: case 0x1F: return FW_KEY_PGDN;
    case 0x50: return FW_KEY_F1;
    case 0x51: return FW_KEY_F2;
    case 0x52: return FW_KEY_F3;
    case 0x53: return FW_KEY_F4;
    case 0x54: return FW_KEY_F5;
    case 0x55: return FW_KEY_F6;
    case 0x56: return FW_KEY_F7;
    case 0x57: return FW_KEY_F8;
    case 0x58: return FW_KEY_F9;
    case 0x59: return FW_KEY_F10;
    default:   return FW_KEY_NONE;
    }
}

static unsigned long fw_now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (unsigned long)(ts.tv_sec * 1000UL + (unsigned long)(ts.tv_nsec / 1000000L));
    }
    return 0UL;
}

__attribute__((constructor))
static void aix_auto_chdir_aiwriter(void)
{
    if (access("support", F_OK) != 0 && access("/sys/Apps/AiWriter/support", F_OK) == 0) {
        (void)chdir("/sys/Apps/AiWriter");
    }
}

int fw_plat_run_gui(FwApp *app)
{
    int wb_win, rexx_h, hold_ms = 0, elapsed = 0;
    unsigned long last_click_ms = 0;
    int last_cx = -100, last_cy = -100;
    const char *henv = getenv("AIX_HOLD_MS");
    if (henv && henv[0]) hold_ms = atoi(henv);

    aix_auto_chdir_aiwriter();

    int w = app->win_w > 0 ? app->win_w : 960;
    int h = app->win_h > 0 ? app->win_h : 620;
    if (w > 980) w = 980;
    if (h > 640) h = 640;
    app->win_w = w; app->win_h = h;

    wb_win = amiga_wb_win_open_at("AiWriter 1.0 (AmI x64 OS RTG)", 16, 24,
                                  (unsigned long)w, (unsigned long)h, AMIGA_WB_WIN_MENU);
    if (wb_win < 0) {
        fprintf(stderr, "AiWriter: failed to open Workbench window\n");
        return 1;
    }
    s_fw_wb_win = wb_win;
    attach_fw_menus(wb_win);

    amiga_wb_event_t ev;
    while (amiga_wb_win_poll_event(wb_win, &ev, 0) > 0) {
        if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 320 && ev.h >= 200) {
            app->win_w = (int)ev.w;
            app->win_h = (int)ev.h;
        }
    }

    rexx_h = amiga_rexx_port_open("AIWRITER", app->arexx_port_name, sizeof(app->arexx_port_name));
    app->arexx_port_active = (rexx_h >= 0);
    app->running = 1;
    app->dirty_render = 1;

    fw_render(app);
    if (app->fb) (void)amiga_wb_win_blit(wb_win, app->fb, (unsigned long)app->win_w, (unsigned long)app->win_h);
    app->dirty_render = 0;

    printf("[AIWRITER-READY] WIN=%dx%d WORDS=%d PORT=%s\n",
           app->win_w, app->win_h, app->dict.word_count,
           app->arexx_port_name[0] ? app->arexx_port_name : "AIWRITER.1");
    fflush(stdout);

    while (app->running) {
        int got = amiga_wb_win_poll_event(wb_win, &ev, 25);
        if (got > 0) {
            int shift   = (ev.qual & 0x0003U) != 0;   /* IEQUALIFIER_LSHIFT | RSHIFT */
            int ctrl    = (ev.qual & 0x0008U) != 0;   /* IEQUALIFIER_CONTROL */
            int alt     = (ev.qual & 0x0030U) != 0;   /* IEQUALIFIER_LALT | RALT */
            int r_amiga = (ev.qual & 0x00C0U) != 0;   /* IEQUALIFIER_LCOMMAND | RCOMMAND */
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                app->running = 0;
            } else if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 320 && ev.h >= 200) {
                app->win_w = (int)ev.w;
                app->win_h = (int)ev.h;
                app->dirty_render = 1;
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int cmd = menu_to_fw_cmd(ev.code);
                if (cmd) (void)fw_exec_command(app, cmd);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                unsigned long now = fw_now_ms();
                int dx = ev.x - last_cx, dy = ev.y - last_cy;
                int dbl = (now > 0 && now - last_click_ms <= 350UL && dx >= -6 && dx <= 6 && dy >= -6 && dy <= 6);
                last_click_ms = dbl ? 0UL : now;
                last_cx = ev.x; last_cy = ev.y;
                fw_ui_mouse_down(app, ev.x, ev.y, 0, shift, dbl);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_MOVE) {
                fw_ui_mouse_move(app, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_UP) {
                fw_ui_mouse_up(app, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                int sk = rawkey_to_fw_key(ev.code);
                if (sk != FW_KEY_NONE) fw_ui_key_down(app, 0, sk, shift, ctrl, alt, r_amiga);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                uint32_t ch = ev.code;
                int sk = FW_KEY_NONE;
                if (ch == '\r' || ch == '\n') sk = FW_KEY_RETURN;
                else if (ch == '\b' || ch == 127) sk = FW_KEY_BACKSPACE;
                else if (ch == '\t') sk = FW_KEY_TAB;
                else if (ch == 0x1B) sk = FW_KEY_ESC;
                /* Support Ctrl+A/C/X/V/Z/S/O/N/P as Amiga shortcuts in POSIX mode */
                int eff_cmd = r_amiga;
                int eff_ch = (int)(ch & 0x7FU);
                if (ctrl && eff_ch >= 1 && eff_ch <= 26) {
                    eff_ch = 'a' + (eff_ch - 1);
                    eff_cmd = 1;
                } else if (ctrl && eff_ch >= 'A' && eff_ch <= 'z') {
                    eff_cmd = 1;
                }
                fw_ui_key_down(app, eff_ch, sk, shift, ctrl, alt, eff_cmd);
            }
        }
        if (rexx_h >= 0) {
            char rcmd[256], rres[256];
            int mid = amiga_rexx_port_poll(rexx_h, rcmd, sizeof(rcmd));
            if (mid > 0) {
                int rc = fw_arexx_exec(app, rcmd, rres, sizeof(rres));
                (void)amiga_rexx_port_reply(rexx_h, mid, rc, rres);
                app->dirty_render = 1;
            }
        }
        if (app->dirty_render) {
            fw_render(app);
            if (app->fb) (void)amiga_wb_win_blit(wb_win, app->fb, (unsigned long)app->win_w, (unsigned long)app->win_h);
            app->dirty_render = 0;
        }
        if (hold_ms > 0) {
            elapsed += 25;
            if (elapsed >= hold_ms) break;
        }
    }

    if (rexx_h >= 0) amiga_rexx_port_close(rexx_h);
    amiga_wb_win_close(wb_win);
    s_fw_wb_win = -1;
    return 0;
}
