/* AmI x64 Clipboard Preferences v47.2 (/usr/bin/clipprefs, SYS:Prefs/Clipboard)
 * Authentic AmigaOS 3.2 Prefs editor controlling the kernel enhanced clipboard:
 *   - 4 cards: History & Storage, Units & AmigaOS Formats, Privacy & Formatting, Interface & Live Status
 *   - Bottom Save / Use / Defaults / Cancel bar + Project/Edit window menus
 *   - ARexx port CLIPPREFS.1 (GET, SET, SAVE, USE, DEFAULTS, QUIT)
 */
#include "clip_shared.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct clipprefs_app {
    int  wb_win;
    int  rexx_handle;
    char rexx_port[40];
    int  win_w, win_h;
    uint32_t *fb;
    int  running;
    int  dirty;

    amiga_clip_prefs_t prefs;
    amiga_clip_prefs_t orig;
    int  active_units;
    uint32_t total_mem;
    int  hist_cnt;
    int  focus_field; /* 0=none, 1=ignored_apps, 2=hotkey */
    char status[160];
} clipprefs_app_t;

static void prefs_defaults(amiga_clip_prefs_t *p) {
    memset(p, 0, sizeof(*p));
    p->enabled             = 1U;
    p->max_history         = 64U;
    p->max_item_kb         = 1024U;
    p->default_unit        = 0U;
    p->monitor_all_units   = 1U;
    p->persist_history     = 1U;
    p->dedupe              = 1U;
    p->auto_ftxt_wrap      = 0U;
    p->auto_ftxt_unwrap    = 1U;
    p->strip_formatting    = 0U;
    p->trim_whitespace     = 0U;
    p->sync_posix_x11      = 1U;
    p->paused              = 0U;
    p->clear_sensitive_sec = 0U;
    p->theme               = 0U;
    strcpy(p->hotkey, "ctrl alt v");
    strcpy(p->ignored_apps, "PasswordSafe,Keychain");
}

static void refresh_stats(clipprefs_app_t *a) {
    a->active_units = 0;
    a->total_mem = 0;
    for (int u = 0; u < AMIGA_CLIP_MAX_UNITS; u++) {
        amiga_clip_info_t info;
        if (amiga_clip_get_info(u, &info) == 0) {
            if (info.len > 0) a->active_units++;
            if (u == 0) {
                a->hist_cnt = (int)info.hist_count;
                a->total_mem = info.total_mem_bytes;
            }
        }
    }
}

static void attach_menus(clipprefs_app_t *a) {
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.menu_count = 2;
    strcpy(ms.menu_titles[0], "Project");
    strcpy(ms.menu_titles[1], "Edit");
    int n = 0;
    #define MI(m, fl, sc, lb) do { \
        ms.items[n].menu_idx = (m); ms.items[n].flags = (fl); \
        ms.items[n].shortcut = (sc); snprintf(ms.items[n].label, 40, "%s", (lb)); n++; \
    } while (0)
    MI(0, 0, 'S', "Save to ENVARC:");
    MI(0, 0, 'U', "Use (Session Only)");
    MI(0, 0, 'P', "Print...");
    MI(0, 1, 0,   "");
    MI(0, 0, '?', "About Clipboard Prefs");
    MI(0, 1, 0,   "");
    MI(0, 0, 'Q', "Quit");
    MI(1, 0, 'D', "Reset to Defaults");
    MI(1, 0, 'L', "Last Saved");
    MI(1, 0, 'R', "Restore");
    MI(1, 1, 0,   "");
    MI(1, 0, 'X', "Cut");
    MI(1, 0, 'C', "Copy");
    MI(1, 0, 'V', "Paste");
    #undef MI
    ms.item_count = (uint32_t)n;
    (void)amiga_wb_win_chrome(a->wb_win, 0, &ms, 1);
}

static void draw_toggle(uint32_t *fb, int W, int H, int x, int y, int w,
                        const char *label, uint32_t on, const clip_palette_t *pal) {
    clip_fb_bevel(fb, W, H, x, y, 22, 18, on ? pal->good : pal->panel_alt, pal->border_hi, pal->btn_sh);
    clip_fb_text(fb, W, H, x + 7, y + 1, on ? "x" : " ", on ? 0xFFFFFFFFU : pal->text_dim, 1);
    clip_fb_text(fb, W, H, x + 28, y + 1, label, pal->text, (w - 30) / 8);
}

static void draw_stepper(uint32_t *fb, int W, int H, int x, int y, int lw,
                         const char *label, const char *val, const clip_palette_t *pal) {
    clip_fb_text(fb, W, H, x, y + 2, label, pal->text, lw / 8);
    int bx = x + lw;
    clip_fb_btn(fb, W, H, bx, y, 24, 20, "-", pal, 0);
    clip_fb_rect(fb, W, H, bx + 26, y, 80, 20, pal->panel);
    clip_fb_frame(fb, W, H, bx + 26, y, 80, 20, pal->border_hi);
    clip_fb_text_center(fb, W, H, bx + 26, y, 80, 20, val, pal->text);
    clip_fb_btn(fb, W, H, bx + 108, y, 24, 20, "+", pal, 0);
}

static void render_ui(clipprefs_app_t *a) {
    if (!a->fb || a->win_w <= 0 || a->win_h <= 0) return;
    int W = a->win_w, H = a->win_h;
    uint32_t *fb = a->fb;
    clip_palette_t pal = clip_get_palette((int)(a->prefs.theme <= 2U ? a->prefs.theme : 0U));

    clip_fb_rect(fb, W, H, 0, 0, W, H, pal.bg);

    /* Header strip */
    clip_fb_rect(fb, W, H, 0, 0, W, 34, pal.panel_alt);
    clip_fb_text(fb, W, H, 14, 9, "Clipboard Preferences  -  AmI x64 Enhanced Clipboard v47.2 (16 Units / 64 History)", pal.text, (W - 28) / 8);
    clip_fb_rect(fb, W, H, 0, 34, W, 1, pal.border);

    int pad = 12;
    int cw = (W - pad * 3) / 2;
    int ch = (H - 35 - 64 - pad * 3) / 2;
    if (ch < 140) ch = 140;

    int x0 = pad, x1 = pad * 2 + cw;
    int y0 = 46,  y1 = 46 + ch + pad;

    /* Card 1: History & Storage */
    clip_fb_bevel(fb, W, H, x0, y0, cw, ch, pal.card, pal.border_hi, pal.btn_sh);
    clip_fb_text(fb, W, H, x0 + 10, y0 + 8, "1. History & Storage", pal.accent, (cw - 20) / 8);
    clip_fb_rect(fb, W, H, x0 + 10, y0 + 27, cw - 20, 1, pal.border);
    draw_toggle(fb, W, H, x0 + 12, y0 + 36, cw - 24, "Enable system clipboard history", a->prefs.enabled, &pal);
    draw_toggle(fb, W, H, x0 + 12, y0 + 60, cw - 24, "Persist history to ENVARC:", a->prefs.persist_history, &pal);
    draw_toggle(fb, W, H, x0 + 12, y0 + 84, cw - 24, "Deduplicate consecutive copies", a->prefs.dedupe, &pal);
    char vb[32];
    snprintf(vb, sizeof(vb), "%u", (unsigned)a->prefs.max_history);
    draw_stepper(fb, W, H, x0 + 12, y0 + 112, 138, "Max history:", vb, &pal);
    snprintf(vb, sizeof(vb), "%u KiB", (unsigned)a->prefs.max_item_kb);
    draw_stepper(fb, W, H, x0 + 12, y0 + 138, 138, "Max item size:", vb, &pal);

    /* Card 2: Units & AmigaOS Formats */
    clip_fb_bevel(fb, W, H, x1, y0, cw, ch, pal.card, pal.border_hi, pal.btn_sh);
    clip_fb_text(fb, W, H, x1 + 10, y0 + 8, "2. Units & AmigaOS Formats", pal.accent, (cw - 20) / 8);
    clip_fb_rect(fb, W, H, x1 + 10, y0 + 27, cw - 20, 1, pal.border);
    draw_toggle(fb, W, H, x1 + 12, y0 + 36, cw - 24, "Monitor all 16 units (CLIP:0..15)", a->prefs.monitor_all_units, &pal);
    draw_toggle(fb, W, H, x1 + 12, y0 + 60, cw - 24, "Auto-wrap text as IFF FTXT", a->prefs.auto_ftxt_wrap, &pal);
    draw_toggle(fb, W, H, x1 + 12, y0 + 84, cw - 24, "Auto-unwrap IFF FTXT on read", a->prefs.auto_ftxt_unwrap, &pal);
    draw_toggle(fb, W, H, x1 + 12, y0 + 108, cw - 24, "Sync POSIX / X11 / Wayland", a->prefs.sync_posix_x11, &pal);
    snprintf(vb, sizeof(vb), "CLIP:%u", (unsigned)a->prefs.default_unit);
    draw_stepper(fb, W, H, x1 + 12, y0 + 136, 138, "Default unit:", vb, &pal);

    /* Card 3: Privacy & Formatting */
    clip_fb_bevel(fb, W, H, x0, y1, cw, ch, pal.card, pal.border_hi, pal.btn_sh);
    clip_fb_text(fb, W, H, x0 + 10, y1 + 8, "3. Privacy & Formatting", pal.accent, (cw - 20) / 8);
    clip_fb_rect(fb, W, H, x0 + 10, y1 + 27, cw - 20, 1, pal.border);
    draw_toggle(fb, W, H, x0 + 12, y1 + 36, cw - 24, "Strip rich formatting on copy", a->prefs.strip_formatting, &pal);
    draw_toggle(fb, W, H, x0 + 12, y1 + 60, cw - 24, "Trim leading/trailing whitespace", a->prefs.trim_whitespace, &pal);
    draw_toggle(fb, W, H, x0 + 12, y1 + 84, cw - 24, "Pause capture (privacy mode)", a->prefs.paused, &pal);
    if (a->prefs.clear_sensitive_sec == 0) strcpy(vb, "Off");
    else snprintf(vb, sizeof(vb), "%u s", (unsigned)a->prefs.clear_sensitive_sec);
    draw_stepper(fb, W, H, x0 + 12, y1 + 112, 138, "Auto-clear:", vb, &pal);
    clip_fb_text(fb, W, H, x0 + 12, y1 + 140, "Ignored apps:", pal.text, 14);
    clip_fb_rect(fb, W, H, x0 + 122, y1 + 137, cw - 134, 22, pal.panel);
    clip_fb_frame(fb, W, H, x0 + 122, y1 + 137, cw - 134, 22, a->focus_field == 1 ? pal.accent : pal.border_hi);
    clip_fb_text(fb, W, H, x0 + 128, y1 + 140, a->prefs.ignored_apps, pal.text, (cw - 146) / 8);

    /* Card 4: Interface & Live Status */
    clip_fb_bevel(fb, W, H, x1, y1, cw, ch, pal.card, pal.border_hi, pal.btn_sh);
    clip_fb_text(fb, W, H, x1 + 10, y1 + 8, "4. Interface & Live Status", pal.accent, (cw - 20) / 8);
    clip_fb_rect(fb, W, H, x1 + 10, y1 + 27, cw - 20, 1, pal.border);
    static const char *const tnames[3] = { "Dark Slate", "Crisp Light", "Amiga 3.2" };
    draw_stepper(fb, W, H, x1 + 12, y1 + 36, 138, "UI Theme:", tnames[a->prefs.theme % 3U], &pal);
    clip_fb_text(fb, W, H, x1 + 12, y1 + 66, "Popup hotkey:", pal.text, 14);
    clip_fb_rect(fb, W, H, x1 + 122, y1 + 63, cw - 134, 22, pal.panel);
    clip_fb_frame(fb, W, H, x1 + 122, y1 + 63, cw - 134, 22, a->focus_field == 2 ? pal.accent : pal.border_hi);
    clip_fb_text(fb, W, H, x1 + 128, y1 + 66, a->prefs.hotkey, pal.text, (cw - 146) / 8);
    char sl[96];
    char sz[24];
    clip_fmt_bytes(a->total_mem, sz, sizeof(sz));
    snprintf(sl, sizeof(sl), "Active units:  %d / %d", a->active_units, AMIGA_CLIP_MAX_UNITS);
    clip_fb_text(fb, W, H, x1 + 12, y1 + 98, sl, pal.text_dim, (cw - 24) / 8);
    snprintf(sl, sizeof(sl), "History items: %d / %u", a->hist_cnt, (unsigned)a->prefs.max_history);
    clip_fb_text(fb, W, H, x1 + 12, y1 + 118, sl, pal.text_dim, (cw - 24) / 8);
    snprintf(sl, sizeof(sl), "Memory usage:  %s", sz);
    clip_fb_text(fb, W, H, x1 + 12, y1 + 138, sl, pal.good, (cw - 24) / 8);

    /* Bottom Action Bar */
    int bar_y = H - 62;
    clip_fb_rect(fb, W, H, 0, bar_y, W, 38, pal.panel_alt);
    clip_fb_rect(fb, W, H, 0, bar_y, W, 1, pal.border);
    int bw = 104, bgap = (W - bw * 4) / 5;
    clip_fb_btn(fb, W, H, bgap,               bar_y + 6, bw, 26, "Save",     &pal, 1);
    clip_fb_btn(fb, W, H, bgap * 2 + bw,      bar_y + 6, bw, 26, "Use",      &pal, 0);
    clip_fb_btn(fb, W, H, bgap * 3 + bw * 2,  bar_y + 6, bw, 26, "Defaults", &pal, 0);
    clip_fb_btn(fb, W, H, bgap * 4 + bw * 3,  bar_y + 6, bw, 26, "Cancel",   &pal, 0);

    /* Status line */
    clip_fb_rect(fb, W, H, 0, H - 24, W, 24, pal.status_bg);
    clip_fb_rect(fb, W, H, 0, H - 24, W, 1, pal.border);
    clip_fb_text(fb, W, H, 10, H - 20, a->status, pal.text, (W - 20) / 8);

    (void)amiga_wb_win_blit(a->wb_win, fb, (unsigned long)W, (unsigned long)H);
    a->dirty = 0;
}

static int apply_kv(clipprefs_app_t *a, const char *key, const char *val) {
    uint32_t v = (uint32_t)strtoul(val, NULL, 10);
    if (strcasecmp(key, "enabled") == 0) a->prefs.enabled = v ? 1U : 0U;
    else if (strcasecmp(key, "max_history") == 0) a->prefs.max_history = (v < 4U ? 4U : (v > 64U ? 64U : v));
    else if (strcasecmp(key, "max_item_kb") == 0) a->prefs.max_item_kb = (v < 64U ? 64U : (v > 4096U ? 4096U : v));
    else if (strcasecmp(key, "default_unit") == 0) a->prefs.default_unit = v % AMIGA_CLIP_MAX_UNITS;
    else if (strcasecmp(key, "monitor_all_units") == 0) a->prefs.monitor_all_units = v ? 1U : 0U;
    else if (strcasecmp(key, "persist_history") == 0) a->prefs.persist_history = v ? 1U : 0U;
    else if (strcasecmp(key, "dedupe") == 0) a->prefs.dedupe = v ? 1U : 0U;
    else if (strcasecmp(key, "auto_ftxt_wrap") == 0) a->prefs.auto_ftxt_wrap = v ? 1U : 0U;
    else if (strcasecmp(key, "auto_ftxt_unwrap") == 0) a->prefs.auto_ftxt_unwrap = v ? 1U : 0U;
    else if (strcasecmp(key, "strip_formatting") == 0) a->prefs.strip_formatting = v ? 1U : 0U;
    else if (strcasecmp(key, "trim_whitespace") == 0) a->prefs.trim_whitespace = v ? 1U : 0U;
    else if (strcasecmp(key, "sync_posix_x11") == 0) a->prefs.sync_posix_x11 = v ? 1U : 0U;
    else if (strcasecmp(key, "paused") == 0) a->prefs.paused = v ? 1U : 0U;
    else if (strcasecmp(key, "clear_sensitive_sec") == 0) a->prefs.clear_sensitive_sec = v;
    else if (strcasecmp(key, "theme") == 0) a->prefs.theme = v % 3U;
    else if (strcasecmp(key, "hotkey") == 0) snprintf(a->prefs.hotkey, sizeof(a->prefs.hotkey), "%s", val);
    else if (strcasecmp(key, "ignored_apps") == 0) snprintf(a->prefs.ignored_apps, sizeof(a->prefs.ignored_apps), "%s", val);
    else return -1;
    a->dirty = 1;
    return 0;
}

static int handle_arexx(clipprefs_app_t *a, const char *cmd, char *res, size_t rcap) {
    if (!cmd || !res || rcap == 0) return 10;
    res[0] = '\0';
    if (strncmp(cmd, "GET", 3) == 0) {
        snprintf(res, rcap, "enabled=%u max_history=%u max_item_kb=%u default_unit=%u ftxt_wrap=%u paused=%u theme=%u",
                 (unsigned)a->prefs.enabled, (unsigned)a->prefs.max_history,
                 (unsigned)a->prefs.max_item_kb, (unsigned)a->prefs.default_unit,
                 (unsigned)a->prefs.auto_ftxt_wrap, (unsigned)a->prefs.paused,
                 (unsigned)a->prefs.theme);
        return 0;
    }
    if (strncmp(cmd, "SET ", 4) == 0) {
        char key[40], val[128];
        if (sscanf(cmd + 4, "%39s %127[^\r\n]", key, val) >= 2 && apply_kv(a, key, val) == 0) {
            snprintf(res, rcap, "OK %s=%s", key, val);
            return 0;
        }
        snprintf(res, rcap, "ERR BADKEY");
        return 5;
    }
    if (strncmp(cmd, "SAVE", 4) == 0) {
        (void)amiga_clip_set_prefs(&a->prefs, 1);
        a->orig = a->prefs;
        snprintf(a->status, sizeof(a->status), "Saved preferences to ENVARC:Clipboard/prefs.ini");
        snprintf(res, rcap, "SAVED");
        a->dirty = 1;
        return 0;
    }
    if (strncmp(cmd, "USE", 3) == 0) {
        (void)amiga_clip_set_prefs(&a->prefs, 0);
        snprintf(a->status, sizeof(a->status), "Applied preferences for current session");
        snprintf(res, rcap, "APPLIED");
        a->dirty = 1;
        return 0;
    }
    if (strncmp(cmd, "DEFAULTS", 8) == 0) {
        prefs_defaults(&a->prefs);
        snprintf(a->status, sizeof(a->status), "Reset to default clipboard preferences");
        snprintf(res, rcap, "DEFAULTS");
        a->dirty = 1;
        return 0;
    }
    if (strncmp(cmd, "QUIT", 4) == 0) { a->running = 0; snprintf(res, rcap, "BYE"); return 0; }
    snprintf(res, rcap, "ERR UNKNOWN");
    return 10;
}

static void handle_mouse(clipprefs_app_t *a, int x, int y) {
    int W = a->win_w, H = a->win_h;
    int pad = 12;
    int cw = (W - pad * 3) / 2;
    int ch = (H - 35 - 64 - pad * 3) / 2;
    if (ch < 140) ch = 140;
    int x0 = pad, x1 = pad * 2 + cw;
    int y0 = 46,  y1 = 46 + ch + pad;
    a->focus_field = 0;

    /* Card 1 */
    if (x >= x0 && x < x0 + cw && y >= y0 && y < y0 + ch) {
        int ry = y - y0;
        if (ry >= 36 && ry < 56) a->prefs.enabled ^= 1U;
        else if (ry >= 60 && ry < 80) a->prefs.persist_history ^= 1U;
        else if (ry >= 84 && ry < 104) a->prefs.dedupe ^= 1U;
        else if (ry >= 112 && ry < 132) {
            if (x >= x0 + 150 && x < x0 + 174 && a->prefs.max_history > 4U) a->prefs.max_history -= 4U;
            else if (x >= x0 + 258 && x < x0 + 282 && a->prefs.max_history < 64U) a->prefs.max_history += 4U;
        } else if (ry >= 138 && ry < 158) {
            if (x >= x0 + 150 && x < x0 + 174 && a->prefs.max_item_kb > 64U) a->prefs.max_item_kb /= 2U;
            else if (x >= x0 + 258 && x < x0 + 282 && a->prefs.max_item_kb < 4096U) a->prefs.max_item_kb *= 2U;
        }
        a->dirty = 1;
        return;
    }
    /* Card 2 */
    if (x >= x1 && x < x1 + cw && y >= y0 && y < y0 + ch) {
        int ry = y - y0;
        if (ry >= 36 && ry < 56) a->prefs.monitor_all_units ^= 1U;
        else if (ry >= 60 && ry < 80) a->prefs.auto_ftxt_wrap ^= 1U;
        else if (ry >= 84 && ry < 104) a->prefs.auto_ftxt_unwrap ^= 1U;
        else if (ry >= 108 && ry < 128) a->prefs.sync_posix_x11 ^= 1U;
        else if (ry >= 136 && ry < 156) {
            if (x >= x1 + 150 && x < x1 + 174) a->prefs.default_unit = (a->prefs.default_unit + 15U) % 16U;
            else if (x >= x1 + 258 && x < x1 + 282) a->prefs.default_unit = (a->prefs.default_unit + 1U) % 16U;
        }
        a->dirty = 1;
        return;
    }
    /* Card 3 */
    if (x >= x0 && x < x0 + cw && y >= y1 && y < y1 + ch) {
        int ry = y - y1;
        if (ry >= 36 && ry < 56) a->prefs.strip_formatting ^= 1U;
        else if (ry >= 60 && ry < 80) a->prefs.trim_whitespace ^= 1U;
        else if (ry >= 84 && ry < 104) a->prefs.paused ^= 1U;
        else if (ry >= 112 && ry < 132) {
            static const uint32_t timers[4] = { 0, 30, 60, 300 };
            int ti = 0;
            for (int k = 0; k < 4; k++) if (timers[k] == a->prefs.clear_sensitive_sec) ti = k;
            if (x >= x0 + 150 && x < x0 + 174) ti = (ti + 3) % 4;
            else if (x >= x0 + 258 && x < x0 + 282) ti = (ti + 1) % 4;
            a->prefs.clear_sensitive_sec = timers[ti];
        } else if (ry >= 137 && ry < 160) a->focus_field = 1;
        a->dirty = 1;
        return;
    }
    /* Card 4 */
    if (x >= x1 && x < x1 + cw && y >= y1 && y < y1 + ch) {
        int ry = y - y1;
        if (ry >= 36 && ry < 56) {
            if (x >= x1 + 150 && x < x1 + 174) a->prefs.theme = (a->prefs.theme + 2U) % 3U;
            else if (x >= x1 + 258 && x < x1 + 282) a->prefs.theme = (a->prefs.theme + 1U) % 3U;
        } else if (ry >= 63 && ry < 86) a->focus_field = 2;
        a->dirty = 1;
        return;
    }
    /* Bottom action bar */
    int bar_y = H - 62;
    if (y >= bar_y + 6 && y < bar_y + 32) {
        int bw = 104, bgap = (W - bw * 4) / 5;
        if (x >= bgap && x < bgap + bw) {
            (void)amiga_clip_set_prefs(&a->prefs, 1);
            a->orig = a->prefs;
            snprintf(a->status, sizeof(a->status), "Saved to ENVARC:Clipboard/prefs.ini");
            a->running = 0;
        } else if (x >= bgap * 2 + bw && x < bgap * 2 + bw * 2) {
            (void)amiga_clip_set_prefs(&a->prefs, 0);
            snprintf(a->status, sizeof(a->status), "Applied for current session");
            a->running = 0;
        } else if (x >= bgap * 3 + bw * 2 && x < bgap * 3 + bw * 3) {
            prefs_defaults(&a->prefs);
            snprintf(a->status, sizeof(a->status), "Loaded defaults");
            a->dirty = 1;
        } else if (x >= bgap * 4 + bw * 3 && x < bgap * 4 + bw * 4) {
            a->running = 0;
        }
    }
}

int main(int argc, char **argv) {
    int hold_ms = 0, open_menu = -1;
    int cli_save = 0, cli_use = 0;
    const char *init_rexx[8];
    int init_rexx_cnt = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "SAVE") == 0) cli_save = 1;
        else if (strcmp(argv[i], "USE") == 0) cli_use = 1;
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--open-menu") == 0 && i + 1 < argc) open_menu = atoi(argv[++i]);
        else if (strcmp(argv[i], "--rexx") == 0 && i + 1 < argc) {
            if (init_rexx_cnt < 8) init_rexx[init_rexx_cnt++] = argv[++i];
            else i++;
        }
    }

    clipprefs_app_t *a = (clipprefs_app_t *)calloc(1, sizeof(*a));
    if (!a) return 1;
    (void)amiga_clip_get_prefs(&a->prefs);
    a->orig = a->prefs;
    if (cli_save || cli_use) {
        (void)amiga_clip_set_prefs(&a->prefs, cli_save ? 1 : 0);
        printf("Clipboard prefs %s\n", cli_save ? "saved to ENVARC:" : "applied");
        free(a);
        return 0;
    }

    a->win_w = 720;
    a->win_h = 468;
    a->wb_win = amiga_wb_win_open_at("Clipboard Preferences", 90, 44,
                                       (unsigned long)a->win_w, (unsigned long)a->win_h,
                                       AMIGA_WB_WIN_MENU);
    if (a->wb_win < 0) {
        fprintf(stderr, "clipprefs: failed to open Workbench window\n");
        free(a);
        return 1;
    }
    attach_menus(a);

    amiga_wb_event_t ev;
    while (amiga_wb_win_poll_event(a->wb_win, &ev, 0) > 0) {
        if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 200 && ev.h >= 150) {
            a->win_w = (int)ev.w;
            a->win_h = (int)ev.h;
        }
    }

    a->fb = (uint32_t *)calloc((size_t)a->win_w * (size_t)a->win_h, 4U);
    a->rexx_handle = amiga_rexx_port_open("CLIPPREFS", a->rexx_port, sizeof(a->rexx_port));
    a->running = 1;
    refresh_stats(a);
    snprintf(a->status, sizeof(a->status), "Ready | ARexx %s | ENVARC:Clipboard/prefs.ini",
             a->rexx_port[0] ? a->rexx_port : "CLIPPREFS.1");

    for (int ri = 0; ri < init_rexx_cnt; ri++) {
        char rres[256]; rres[0] = '\0';
        int rc = handle_arexx(a, init_rexx[ri], rres, sizeof(rres));
        printf("[CLIPPREFS-REXX] RC=%d RES=%s\n", rc, rres);
        fflush(stdout);
    }

    render_ui(a);
    if (open_menu >= 0) (void)amiga_wb_win_chrome(a->wb_win, 6, NULL, (unsigned long)open_menu);
    printf("[CLIPPREFS-READY] WIN=%dx%d PORT=%s\n",
           a->win_w, a->win_h, a->rexx_port[0] ? a->rexx_port : "CLIPPREFS.1");
    fflush(stdout);

    int elapsed = 0;
    while (a->running) {
        int got = amiga_wb_win_poll_event(a->wb_win, &ev, 25);
        if (got > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) a->running = 0;
            else if (ev.type == AMIGA_WB_EV_RESIZE && ev.w >= 200 && ev.h >= 150) {
                uint32_t *nfb = (uint32_t *)realloc(a->fb, (size_t)ev.w * (size_t)ev.h * 4U);
                if (nfb) { a->fb = nfb; a->win_w = (int)ev.w; a->win_h = (int)ev.h; a->dirty = 1; }
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                handle_mouse(a, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int m = (int)(ev.code & 0x1FU), it = (int)((ev.code >> 5) & 0x3FU);
                if (m == 0) {
                    if (it == 0) { (void)amiga_clip_set_prefs(&a->prefs, 1); a->orig = a->prefs; snprintf(a->status, sizeof(a->status), "Saved preferences"); a->dirty = 1; }
                    else if (it == 1) { (void)amiga_clip_set_prefs(&a->prefs, 0); snprintf(a->status, sizeof(a->status), "Applied preferences"); a->dirty = 1; }
                    else if (it == 2) {
                        (void)amiga_wb_print_window(a->wb_win, "AmI x64 Clipboard Preferences", 0, 0);
                        snprintf(a->status, sizeof(a->status), "Opened Print dialog (PDF default if no printer)");
                        a->dirty = 1;
                    }
                    else if (it == 4) { snprintf(a->status, sizeof(a->status), "AmI x64 Clipboard Preferences v47.2 | ARexx CLIPPREFS.1"); a->dirty = 1; }
                    else if (it == 6) a->running = 0;
                } else if (m == 1) {
                    if (it == 0) { prefs_defaults(&a->prefs); snprintf(a->status, sizeof(a->status), "Reset to defaults"); a->dirty = 1; }
                    else if (it == 1) { (void)amiga_clip_get_prefs(&a->prefs); snprintf(a->status, sizeof(a->status), "Loaded last saved"); a->dirty = 1; }
                    else if (it == 2) { a->prefs = a->orig; snprintf(a->status, sizeof(a->status), "Restored initial values"); a->dirty = 1; }
                    else if (it == 4 || it == 5 || it == 6) {
                        char *dst = (a->focus_field == 2) ? a->prefs.hotkey : a->prefs.ignored_apps;
                        size_t cap = (a->focus_field == 2) ? sizeof(a->prefs.hotkey) : sizeof(a->prefs.ignored_apps);
                        if (it == 4) {
                            (void)amiga_clip_write_ex(0, dst, (unsigned long)strlen(dst), 0, "ClipPrefs");
                            dst[0] = '\0'; a->dirty = 1;
                            snprintf(a->status, sizeof(a->status), "Cut field to clipboard");
                        } else if (it == 5) {
                            (void)amiga_clip_write_ex(0, dst, (unsigned long)strlen(dst), 0, "ClipPrefs");
                            snprintf(a->status, sizeof(a->status), "Copied field to clipboard");
                        } else {
                            char clip[128];
                            int n = amiga_clip_read(0, clip, sizeof(clip) - 1);
                            if (n > 0) {
                                clip[n] = '\0';
                                strncpy(dst, clip, cap - 1); dst[cap - 1] = '\0';
                                a->dirty = 1;
                                snprintf(a->status, sizeof(a->status), "Pasted from clipboard");
                            }
                        }
                    }
                }
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                uint32_t ch = ev.code;
                if (a->focus_field == 1 || a->focus_field == 2) {
                    char *dst = (a->focus_field == 1) ? a->prefs.ignored_apps : a->prefs.hotkey;
                    size_t cap = (a->focus_field == 1) ? sizeof(a->prefs.ignored_apps) : sizeof(a->prefs.hotkey);
                    size_t len = strlen(dst);
                    if (ch == '\r' || ch == '\n' || ch == 0x1B) a->focus_field = 0;
                    else if ((ch == '\b' || ch == 127) && len > 0) dst[len - 1] = '\0';
                    else if (ch >= 32 && ch < 127 && len + 1 < cap) { dst[len] = (char)ch; dst[len + 1] = '\0'; }
                    a->dirty = 1;
                } else if (ch == 'q' || ch == 'Q' || ch == 0x1B) {
                    a->running = 0;
                }
            }
        }
        if (a->rexx_handle >= 0) {
            char rcmd[256], rres[256];
            int mid = amiga_rexx_port_poll(a->rexx_handle, rcmd, sizeof(rcmd));
            if (mid > 0) {
                int rc = handle_arexx(a, rcmd, rres, sizeof(rres));
                (void)amiga_rexx_port_reply(a->rexx_handle, mid, rc, rres);
            }
        }
        if (a->dirty) render_ui(a);
        if (hold_ms > 0) {
            elapsed += 25;
            if (elapsed >= hold_ms) break;
        }
    }

    if (a->rexx_handle >= 0) amiga_rexx_port_close(a->rexx_handle);
    free(a->fb);
    amiga_wb_win_close(a->wb_win);
    free(a);
    return 0;
}
