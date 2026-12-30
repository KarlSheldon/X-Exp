/* Clean-room MicroEMACS 4.0 (MEmacs) Workbench GUI & VT100 CLI frontend for MC68060
 * Uses toolbar.library v47.1 window-attached pull-down menus & docked GlowIcon toolbar.
 */
#define _POSIX_C_SOURCE 200809L
#include "me.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define ME_INIT_W   960
#define ME_INIT_H   640
#define ME_CHROME_H 56 /* 22 px menu bar + 34 px top toolbar */
#define ME_TAB_H    22
#define ME_MODEL_H  20
#define ME_MINI_H   24
#define ME_SB_W     12
#define ME_CHAR_W   8
#define ME_CHAR_H   16
#define ME_GUTTER_CHARS 6

/* Amiga Intuition qualifiers */
#define Q_LSHIFT  0x0001U
#define Q_RSHIFT  0x0002U
#define Q_CTRL    0x0008U
#define Q_LALT    0x0010U
#define Q_RALT    0x0020U

const me_theme_t g_me_themes[4] = {
    { /* 0: Classic Amiga Workbench MEmacs */
        "Workbench",
        0xFF1E293BU, 0xFFE2E8F0U, 0xFF172030U, 0xFF64748BU,
        0xFF273449U, 0xFF2563EBU, 0xFFF59E0BU, 0xFF0F172AU,
        0xFFCBD5E1U, 0xFF0F172AU, 0xFF475569U,
        0xFF334155U, 0xFF1E293BU, 0xFFFFFFFFU, 0xFFCBD5E1U,
        0xFF0F172AU, 0xFFF8FAFCU, 0xFF0F172AU, 0xFF64748BU,
        0xFF7DD3FCU, 0xFF86EFACU, 0xFF94A3B8U, 0xFFFCA5A5U, 0xFFD8B4FEU, 0xFFFDE047U
    },
    { /* 1: Paper Light */
        "Light",
        0xFFFFFFFFU, 0xFF1E293BU, 0xFFF1F5F9U, 0xFF64748BU,
        0xFFF8FAFCU, 0xFFBFDBFEU, 0xFF1D4ED8U, 0xFFFFFFFFU,
        0xFF1E3A8AU, 0xFFFFFFFFU, 0xFFBFDBFEU,
        0xFFE2E8F0U, 0xFFFFFFFFU, 0xFF0F172AU, 0xFF475569U,
        0xFFF1F5F9U, 0xFF0F172AU, 0xFFE2E8F0U, 0xFF94A3B8U,
        0xFF0369A1U, 0xFF15803DU, 0xFF64748BU, 0xFFB91C1CU, 0xFF7E22CEU, 0xFF0F766EU
    },
    { /* 2: Obsidian Dark */
        "Dark",
        0xFF111318U, 0xFFE5E7EBU, 0xFF0B0D11U, 0xFF6B7280U,
        0xFF1A1D24U, 0xFF374151U, 0xFF38BDF8U, 0xFF0B0D11U,
        0xFF374151U, 0xFFF9FAFBU, 0xFF9CA3AFU,
        0xFF1F2937U, 0xFF111318U, 0xFFFFFFFFU, 0xFF9CA3AFU,
        0xFF0B0D11U, 0xFFE5E7EBU, 0xFF0B0D11U, 0xFF4B5563U,
        0xFF60A5FAU, 0xFF4ADE80U, 0xFF6B7280U, 0xFFFB923CU, 0xFFC084FCU, 0xFF2DD4BFU
    },
    { /* 3: Retro Amber/Green Terminal */
        "Terminal",
        0xFF07150CU, 0xFF86EFACU, 0xFF040E08U, 0xFF22C55EU,
        0xFF0C2314U, 0xFF14532DU, 0xFF4ADE80U, 0xFF041008U,
        0xFF16A34AU, 0xFF041008U, 0xFF052E16U,
        0xFF0A1F12U, 0xFF07150CU, 0xFFBBF7D0U, 0xFF4ADE80U,
        0xFF040E08U, 0xFFBBF7D0U, 0xFF040E08U, 0xFF15803DU,
        0xFFBBF7D0U, 0xFFFDE047U, 0xFF166534U, 0xFFFDBA74U, 0xFF67E8F9U, 0xFF86EFACU
    }
};

static uint32_t *g_fb = NULL;
static size_t g_fb_cap = 0;
static int g_w = ME_INIT_W;
static int g_h = ME_INIT_H - ME_CHROME_H;
static int g_mouse_drag = 0;

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static int ensure_fb(int w, int h) {
    if (w < 320) w = 320;
    if (w > 1280) w = 1280;
    if (h < 200) h = 200;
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
        x += ME_CHAR_W;
        n++;
    }
}

static void layout_windows(me_ed_t *ed) {
    int area_y = ME_TAB_H;
    int area_h = g_h - ME_TAB_H - ME_MINI_H;
    if (area_h < ME_MODEL_H + ME_CHAR_H) area_h = ME_MODEL_H + ME_CHAR_H;
    int nw = ed->nwins > 0 ? ed->nwins : 1;
    int base_h = area_h / nw;
    int rem = area_h % nw;
    int y = area_y;
    int gw = ed->show_linenum ? (ME_GUTTER_CHARS * ME_CHAR_W) : 4;
    for (int i = 0; i < nw; i++) {
        me_win_t *w = &ed->wins[i];
        w->y = y;
        w->h = base_h + (i == nw - 1 ? rem : 0);
        w->vis_rows = (w->h - ME_MODEL_H) / ME_CHAR_H;
        if (w->vis_rows < 1) w->vis_rows = 1;
        w->vis_cols = (g_w - gw - ME_SB_W - 4) / ME_CHAR_W;
        if (w->vis_cols < 8) w->vis_cols = 8;
        y += w->h;
    }
}

static const char *lang_label(int lang) {
    switch (lang) {
        case ME_LANG_C:        return "C";
        case ME_LANG_ASM:      return "ASM";
        case ME_LANG_PASCAL:   return "PAS";
        case ME_LANG_AREXX:    return "REXX";
        case ME_LANG_SHELL:    return "SH";
        case ME_LANG_MARKDOWN: return "TXT";
        default:               return "FUND";
    }
}

static uint32_t tok_color(const me_theme_t *th, uint8_t t) {
    switch (t) {
        case ME_TOK_KEYWORD: return th->tok_kw;
        case ME_TOK_STRING:  return th->tok_str;
        case ME_TOK_COMMENT: return th->tok_cmt;
        case ME_TOK_NUMBER:  return th->tok_num;
        case ME_TOK_PREPROC: return th->tok_pp;
        case ME_TOK_TYPE:    return th->tok_type;
        default:             return th->fg;
    }
}

static void render_tab_bar(me_ed_t *ed, const me_theme_t *th) {
    rect_f(0, 0, g_w, ME_TAB_H, th->tab_bg);
    int tx = 2;
    me_buf_t *cur = me_cur_buf(ed);
    for (int i = 0; i < ed->nbufs && tx < g_w - 40; i++) {
        me_buf_t *b = ed->bufs[i];
        char lbl[36];
        snprintf(lbl, sizeof(lbl), "%s%s", b->name, b->modified ? "*" : "");
        int tw = (int)strlen(lbl) * ME_CHAR_W + 16;
        if (tw > 160) tw = 160;
        if (tx + tw > g_w - 4) break;
        int act = (b == cur);
        rect_f(tx, 2, tw, ME_TAB_H - 2, act ? th->tab_act_bg : th->tab_bg);
        rect_o(tx, 2, tw, ME_TAB_H - 2, act ? th->cursor_bg : th->gutter_fg);
        draw_str(tx + 8, 3, lbl, act ? th->tab_act_fg : th->tab_fg, (tw - 12) / ME_CHAR_W);
        tx += tw + 2;
    }
}

static void render_window(me_ed_t *ed, int wi, const me_theme_t *th) {
    me_win_t *w = &ed->wins[wi];
    me_buf_t *b = w->buf;
    int active = (wi == ed->cur_win);
    if (active) me_win_ensure_visible(w);

    int text_h = w->h - ME_MODEL_H;
    int gw = ed->show_linenum ? (ME_GUTTER_CHARS * ME_CHAR_W) : 4;
    int text_x = gw + 4;
    rect_f(0, w->y, g_w, text_h, th->bg);
    if (ed->show_linenum) rect_f(0, w->y, gw, text_h, th->gutter_bg);

    int r1 = -1, c1 = 0, r2 = -1, c2 = 0;
    int has_sel = (me_region_bounds(b, &r1, &c1, &r2, &c2) == 0 && active);

    /* Walk to top_row while tracking block-comment state for C */
    int in_cmt = 0;
    me_line_t *ln = b->head;
    int r = 0;
    uint8_t dummy_tok[512];
    while (ln && r < w->top_row) {
        if (ed->show_syntax && b->lang == ME_LANG_C) {
            int l = ln->len < 511 ? ln->len : 511;
            me_syntax_highlight_line(b, ln->text, l, dummy_tok, &in_cmt);
        }
        ln = ln->next; r++;
    }

    uint8_t toks[1024];
    for (int vr = 0; vr < w->vis_rows && ln; vr++, ln = ln->next, r++) {
        int py = w->y + vr * ME_CHAR_H;
        if (py + ME_CHAR_H > w->y + text_h) break;
        int is_cur = (active && r == w->dot_row);
        if (is_cur) rect_f(text_x, py, g_w - text_x - ME_SB_W, ME_CHAR_H, th->curline_bg);

        if (ed->show_linenum) {
            char gnum[12];
            snprintf(gnum, sizeof(gnum), "%4d ", r + 1);
            draw_str(2, py, gnum, is_cur ? th->cursor_bg : th->gutter_fg, 5);
        }

        int slen = ln->len < 1023 ? ln->len : 1023;
        if (ed->show_syntax && b->lang != ME_LANG_NONE) {
            me_syntax_highlight_line(b, ln->text, slen, toks, &in_cmt);
        } else {
            memset(toks, ME_TOK_NORMAL, (size_t)slen);
        }

        for (int vc = 0; vc < w->vis_cols; vc++) {
            int ci = w->left_col + vc;
            int px = text_x + vc * ME_CHAR_W;
            int in_sel = 0;
            if (has_sel && r >= r1 && r <= r2) {
                if (r1 == r2) in_sel = (ci >= c1 && ci < c2);
                else if (r == r1) in_sel = (ci >= c1);
                else if (r == r2) in_sel = (ci < c2);
                else in_sel = 1;
            }
            if (in_sel) rect_f(px, py, ME_CHAR_W, ME_CHAR_H, th->sel_bg);
            int at_cur = (is_cur && ci == w->dot_col);
            if (at_cur) rect_f(px, py, ME_CHAR_W, ME_CHAR_H, th->cursor_bg);
            if (ci < ln->len) {
                char ch = ln->text[ci];
                if (ch == '\t') ch = ' ';
                uint32_t fg = at_cur ? th->cursor_fg : (in_sel ? 0xFFFFFFFFU : tok_color(th, ci < slen ? toks[ci] : ME_TOK_NORMAL));
                draw_ch(px, py, (unsigned char)ch, fg);
            }
        }
    }

    /* Scrollbar */
    int sbx = g_w - ME_SB_W;
    rect_f(sbx, w->y, ME_SB_W, text_h, th->sb_bg);
    if (b->line_count > 0 && text_h > 16) {
        int th_h = (text_h * w->vis_rows) / b->line_count;
        if (th_h < 18) th_h = 18;
        if (th_h > text_h) th_h = text_h;
        int max_top = b->line_count - w->vis_rows;
        if (max_top < 1) max_top = 1;
        int ty = w->y + (w->top_row * (text_h - th_h)) / max_top;
        if (ty < w->y) ty = w->y;
        if (ty + th_h > w->y + text_h) ty = w->y + text_h - th_h;
        rect_f(sbx + 2, ty + 1, ME_SB_W - 4, th_h - 2, th->sb_thumb);
    }

    /* Inverse-video MicroEMACS Mode Line */
    int my = w->y + text_h;
    rect_f(0, my, g_w, ME_MODEL_H, active ? th->modeline_bg : th->tab_bg);
    char modes[64] = "";
    if (b->modes & MD_CMODE) strcat(modes, " C");
    if (b->modes & MD_WRAP) strcat(modes, " WRAP");
    if (b->modes & MD_EXACT) strcat(modes, " EXACT");
    if (b->modes & MD_OVER) strcat(modes, " OVER");
    if (b->modes & MD_MAGIC) strcat(modes, " MAGIC");
    if (b->modes & MD_VIEW) strcat(modes, " VIEW");
    if (ed->show_syntax && b->lang != ME_LANG_NONE && !(b->lang == ME_LANG_C && (b->modes & MD_CMODE))) { strcat(modes, " "); strcat(modes, lang_label(b->lang)); }
    int pct = b->line_count > 1 ? ((w->dot_row * 100) / (b->line_count - 1)) : 100;
    char ml[256];
    snprintf(ml, sizeof(ml), "=%c= MEmacs 4.0 (%s) == %s == L:%d/%d C:%d (%d%%) %s%s",
             b->modified ? '*' : '=',
             modes[0] ? modes + 1 : "FUND",
             b->filename[0] ? b->filename : b->name,
             w->dot_row + 1, b->line_count, w->dot_col + 1, pct,
             ed->macro_rec ? "[REC] " : "",
             active ? "==" : "--");
    draw_str(4, my + 2, ml, active ? th->modeline_fg : th->tab_fg, (g_w - 8) / ME_CHAR_W);
}

static void render_minibuffer(me_ed_t *ed, const me_theme_t *th) {
    int y = g_h - ME_MINI_H;
    rect_f(0, y, g_w, ME_MINI_H, th->mini_bg);
    rect_f(0, y, g_w, 1, th->gutter_fg);
    if (ed->prompt_kind != ME_PROMPT_NONE) {
        char line[360];
        snprintf(line, sizeof(line), "%s%s_", ed->prompt_label, ed->prompt_buf);
        draw_str(6, y + 4, line, th->cursor_bg, (g_w - 12) / ME_CHAR_W);
    } else {
        draw_str(6, y + 4, ed->status_msg, th->mini_fg, (g_w - 12) / ME_CHAR_W);
    }
}

static void render_picker(me_ed_t *ed, const me_theme_t *th) {
    int ow = g_w - 160; if (ow > 580) ow = 580; if (ow < 300) ow = 300;
    int oh = g_h - 100; if (oh > 420) oh = 420; if (oh < 200) oh = 200;
    int ox = (g_w - ow) / 2, oy = (g_h - oh) / 2;
    rect_f(ox, oy, ow, oh, th->gutter_bg);
    rect_o(ox, oy, ow, oh, th->cursor_bg);
    rect_f(ox + 1, oy + 1, ow - 2, 24, th->sel_bg);
    char hdr[160];
    snprintf(hdr, sizeof(hdr), "%s: %s  (Enter=Open, Tab=Type Path, Esc=Cancel)",
             ed->picker_mode == 1 ? "Insert" : (ed->picker_mode == 2 ? "Save As" : "Open"),
             ed->picker_dir);
    draw_str(ox + 8, oy + 4, hdr, 0xFFFFFFFFU, (ow - 16) / ME_CHAR_W);
    int rows = (oh - 36) / 18;
    if (ed->picker_sel < ed->picker_scroll) ed->picker_scroll = ed->picker_sel;
    if (ed->picker_sel >= ed->picker_scroll + rows) ed->picker_scroll = ed->picker_sel - rows + 1;
    for (int i = 0; i < rows && ed->picker_scroll + i < ed->picker_count; i++) {
        int idx = ed->picker_scroll + i;
        me_picker_ent_t *e = &ed->picker_ents[idx];
        int ry = oy + 28 + i * 18;
        if (idx == ed->picker_sel) rect_f(ox + 2, ry, ow - 4, 17, th->sel_bg);
        char ln[128];
        if (e->is_dir) snprintf(ln, sizeof(ln), "[DIR]  %s", e->name);
        else snprintf(ln, sizeof(ln), "       %-38s %8u B", e->name, (unsigned)e->size);
        draw_str(ox + 8, ry + 1, ln, idx == ed->picker_sel ? 0xFFFFFFFFU : th->fg, (ow - 16) / ME_CHAR_W);
    }
}

static void render_overlay(me_ed_t *ed, const me_theme_t *th) {
    int ow = 560, oh = 300;
    if (ow > g_w - 40) ow = g_w - 40;
    if (oh > g_h - 40) oh = g_h - 40;
    int ox = (g_w - ow) / 2, oy = (g_h - oh) / 2;
    rect_f(ox, oy, ow, oh, th->gutter_bg);
    rect_o(ox, oy, ow, oh, th->cursor_bg);
    rect_f(ox + 1, oy + 1, ow - 2, 24, th->sel_bg);
    const char *title = (ed->overlay == 1) ? "About MicroEMACS 4.0 (MC68060)" : "MicroEMACS Quick Reference";
    draw_str(ox + 10, oy + 4, title, 0xFFFFFFFFU, (ow - 20) / ME_CHAR_W);
    static const char *const about_lines[] = {
        "MEmacs 4.0 - Clean-room MicroEMACS 3.10 port for MC68060",
        "AmI x64 v0.7  |  ARexx Port: MEMACS",
        "",
        "Features:",
        " * Full doubly-linked multi-buffer editing + undo/redo",
        " * Up to 8 horizontal split windows + kill ring",
        " * Literal & POSIX regex search / query-replace",
        " * Syntax highlighting: C/C++, ASM, Pascal, ARexx, SH, MD",
        " * Keyboard macros, fill-paragraph, fence match, shell cmd",
        " * Window-attached menus & GlowIcon toolbar (toolbar.library)",
        " * Amiga path support (SYS:, RAM:, T:, S:, C:, DH0:)",
        "",
        "Press Esc / Space / Enter or click to close.", NULL
    };
    static const char *const guide_lines[] = {
        "Motion:   C-f/b/n/p  Arrows  C-a/e  M-f/b  C-v/M-v  M-</>",
        "Edit:     C-d/BS  M-d  C-k (kill)  C-y (yank)  M-y (pop)",
        "Region:   C-Spc / M-. (mark)  C-w (cut)  M-w (copy)  C-_",
        "Search:   C-s (fwd)  C-r (rev)  M-s (next)  M-R / M-%",
        "Files:    C-x C-f (open)  C-x C-s (save)  C-x C-w (as)",
        "Buffers:  C-x b (switch)  C-x x (next)  C-x C-b (list)",
        "Windows:  C-x 2 (split)  C-x 1 (only)  C-x o  C-x 0",
        "Tools:    M-x (cmd)  C-x ( / ) / e (macro)  C-x ! (shell)",
        "Help:     F1 (all bindings)  F9 (theme)  C-x C-c (quit)",
        "",
        "Use the top menus or GlowIcon toolbar anytime!",
        "",
        "Press Esc / Space / Enter or click to close.", NULL
    };
    const char *const *lines = (ed->overlay == 1) ? about_lines : guide_lines;
    for (int i = 0; lines[i]; i++) {
        draw_str(ox + 16, oy + 36 + i * 18, lines[i], th->fg, (ow - 32) / ME_CHAR_W);
    }
}

static void render_gui(int win, me_ed_t *ed) {
    const me_theme_t *th = &g_me_themes[ed->theme & 3];
    layout_windows(ed);
    render_tab_bar(ed, th);
    for (int i = 0; i < ed->nwins; i++) render_window(ed, i, th);
    render_minibuffer(ed, th);
    if (ed->picker_active) render_picker(ed, th);
    if (ed->overlay) render_overlay(ed, th);
    amiga_wb_win_blit(win, g_fb, (unsigned long)g_w, (unsigned long)g_h);
    ed->dirty = 0;
}

static void setup_chrome(int win) {
    /* Window-attached Pull-Down Menu Bar (6 menus, 44 items) */
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 6;
    strcpy(ms.menu_titles[0], "File");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Search");
    strcpy(ms.menu_titles[3], "Buffers");
    strcpy(ms.menu_titles[4], "Tools");
    strcpy(ms.menu_titles[5], "Help");
    int k = 0;
    /* File (8) */
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "New Buffer");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open File... (C-x C-f)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Insert File... (C-x C-i)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save (C-x C-s)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save As... (C-x C-w)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print Buffer");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Revert File");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit (C-x C-c)");
    /* Edit (9) */
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Undo (C-_)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Redo");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Cut Region (C-w)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Copy Region (M-w)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Paste / Yank (C-y)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Kill Line (C-k)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Set Mark (C-Spc)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Select All");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Fill Paragraph (M-q)");
    /* Search (6) */
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Find Forward... (C-s)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Find Backward... (C-r)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Find Next (M-s)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Replace... (M-R)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Query Replace... (M-%)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Go to Line... (M-g)");
    /* Buffers (8) */
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Switch Buffer... (C-x b)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Next Buffer (C-x x)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "List Buffers (C-x C-b)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Kill Buffer (C-x k)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Split Window (C-x 2)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Single Window (C-x 1)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Other Window (C-x o)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Close Window (C-x 0)");
    /* Tools (8) */
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Execute M-x...");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Start Macro (C-x ()");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Stop Macro (C-x ))");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Play Macro (C-x e)");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Match Fence (M-])");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Word Count");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Shell Command (C-x !)");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Toggle Syntax");
    /* Help (5) */
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Cycle Theme (F9)");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Toggle Line Numbers");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Key Bindings (F1)");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Quick Guide");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "About MicroEMACS");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    /* Docked GlowIcon Top Toolbar (14 buttons, fits comfortably in 960 px) */
    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 62; tb.tile_h = 26; tb.pad = 4; tb.gap = 3; tb.count = 14;
    const struct { uint16_t id, icon; const char *lbl; const char *tip; } btns[14] = {
        { 1,  1,  "New",   "New buffer" },
        { 2,  2,  "Open",  "Open file (C-x C-f)" },
        { 3,  3,  "Save",  "Save file (C-x C-s)" },
        { 4,  5,  "Cut",   "Cut region (C-w)" },
        { 5,  6,  "Copy",  "Copy region (M-w)" },
        { 6,  7,  "Paste", "Paste / Yank (C-y)" },
        { 7,  8,  "Undo",  "Undo (C-_)" },
        { 8,  9,  "Redo",  "Redo" },
        { 9,  10, "Find",  "Search forward (C-s)" },
        { 10, 14, "Repl",  "Query replace (M-%)" },
        { 11, 24, "Bufs",  "List buffers (C-x C-b)" },
        { 12, 20, "Split", "Split window (C-x 2)" },
        { 13, 15, "Macro", "Play/Record macro" },
        { 14, 22, "Help",  "Quick reference (F1)" }
    };
    for (int i = 0; i < 14; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010; /* TBF_SHOWLABEL */
        tb.tiles[i].gfx_type = 3;   /* TBG_BUILTIN */
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strcpy(tb.tiles[i].label, btns[i].lbl);
        strcpy(tb.tiles[i].tooltip, btns[i].tip);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);
}

static void handle_toolbar(int win, me_ed_t *ed, uint16_t id) {
    (void)win;
    switch (id) {
        case 1:  cmd_new_buf(ed, 1); break;
        case 2: {
            char chosen[256];
            if (amiga_wb_open_file_dialog("Open File", "/sys", "*.*", chosen, sizeof(chosen)) > 0)
                (void)cmd_open_file_direct(ed, chosen);
            break;
        }
        case 3:  cmd_save_file(ed, 1); break;
        case 4:  cmd_kill_region(ed, 1); break;
        case 5:  cmd_copy_region(ed, 1); break;
        case 6:  cmd_yank(ed, 1); break;
        case 7:  cmd_undo(ed, 1); break;
        case 8:  cmd_redo(ed, 1); break;
        case 9:  cmd_search_fwd(ed, 1); break;
        case 10: cmd_query_replace(ed, 1); break;
        case 11: cmd_list_buffers(ed, 1); break;
        case 12: cmd_split_win(ed, 1); break;
        case 13:
            if (ed->macro_rec) cmd_end_macro(ed, 1);
            else if (ed->macro_len > 0) cmd_exec_macro(ed, 1);
            else cmd_begin_macro(ed, 1);
            break;
        case 14: cmd_quick_guide(ed, 1); break;
        default: break;
    }
    ed->dirty = 1;
}

static void handle_menu(int win, me_ed_t *ed, int mn, int it) {
    switch (mn) {
        case 0: /* File */
            if (it == 0) cmd_new_buf(ed, 1);
            else if (it == 1) {
                char chosen[256];
                if (amiga_wb_open_file_dialog("Open File", "/sys", "*.*", chosen, sizeof(chosen)) > 0)
                    (void)cmd_open_file_direct(ed, chosen);
            } else if (it == 2) {
                me_open_picker(ed, 1, NULL);
            } else if (it == 3) cmd_save_file(ed, 1);
            else if (it == 4) {
                char chosen[256];
                me_buf_t *b = me_cur_buf(ed);
                if (amiga_wb_save_file_dialog("Save File As", "/sys", b ? b->name : "untitled.txt", "*.*", chosen, sizeof(chosen)) > 0) {
                    if (b) {
                        strncpy(b->filename, chosen, sizeof(b->filename) - 1);
                        b->filename[sizeof(b->filename) - 1] = '\0';
                        cmd_save_file(ed, 1);
                    }
                }
            } else if (it == 5) {
                (void)amiga_wb_print_window(win, me_cur_buf(ed)->name, ME_TAB_H,
                                            (unsigned long)(g_h - ME_TAB_H - ME_MINI_H));
                me_set_status(ed, "Sent '%s' to printer", me_cur_buf(ed)->name);
            } else if (it == 6) cmd_revert_buffer(ed, 1);
            else if (it == 7) cmd_quit(ed, 1);
            break;
        case 1: /* Edit */
            if (it == 0) cmd_undo(ed, 1);
            else if (it == 1) cmd_redo(ed, 1);
            else if (it == 2) cmd_kill_region(ed, 1);
            else if (it == 3) cmd_copy_region(ed, 1);
            else if (it == 4) cmd_yank(ed, 1);
            else if (it == 5) cmd_kill_line(ed, 1);
            else if (it == 6) cmd_set_mark(ed, 1);
            else if (it == 7) cmd_select_all(ed, 1);
            else if (it == 8) cmd_fill_paragraph(ed, 1);
            break;
        case 2: /* Search */
            if (it == 0) cmd_search_fwd(ed, 1);
            else if (it == 1) cmd_search_rev(ed, 1);
            else if (it == 2) cmd_hunt_fwd(ed, 1);
            else if (it == 3) cmd_replace_string(ed, 1);
            else if (it == 4) cmd_query_replace(ed, 1);
            else if (it == 5) cmd_goto_line(ed, 1);
            break;
        case 3: /* Buffers */
            if (it == 0) cmd_select_buffer(ed, 1);
            else if (it == 1) cmd_next_buffer(ed, 1);
            else if (it == 2) cmd_list_buffers(ed, 1);
            else if (it == 3) cmd_kill_buffer(ed, 1);
            else if (it == 4) cmd_split_win(ed, 1);
            else if (it == 5) cmd_only_win(ed, 1);
            else if (it == 6) cmd_other_win(ed, 1);
            else if (it == 7) cmd_delete_win(ed, 1);
            break;
        case 4: /* Tools */
            if (it == 0) cmd_exec_named(ed, 1);
            else if (it == 1) cmd_begin_macro(ed, 1);
            else if (it == 2) cmd_end_macro(ed, 1);
            else if (it == 3) cmd_exec_macro(ed, 1);
            else if (it == 4) cmd_match_fence(ed, 1);
            else if (it == 5) cmd_count_words(ed, 1);
            else if (it == 6) cmd_shell_cmd(ed, 1);
            else if (it == 7) cmd_toggle_syntax(ed, 1);
            break;
        case 5: /* Help */
            if (it == 0) cmd_cycle_theme(ed, 1);
            else if (it == 1) cmd_toggle_linenum(ed, 1);
            else if (it == 2) cmd_describe_bindings(ed, 1);
            else if (it == 3) cmd_quick_guide(ed, 1);
            else if (it == 4) cmd_about(ed, 1);
            break;
        default: break;
    }
    ed->dirty = 1;
}

static void place_cursor_from_mouse(me_ed_t *ed, int mx, int my, int set_mark) {
    int gw = ed->show_linenum ? (ME_GUTTER_CHARS * ME_CHAR_W) : 4;
    for (int i = 0; i < ed->nwins; i++) {
        me_win_t *w = &ed->wins[i];
        if (my >= w->y && my < w->y + w->h - ME_MODEL_H) {
            if (ed->cur_win != i) {
                me_win_sync_to_buf(me_cur_win(ed));
                ed->cur_win = i;
                me_win_sync_from_buf(w);
            }
            if (mx >= g_w - ME_SB_W && w->buf->line_count > w->vis_rows) {
                int max_top = w->buf->line_count - w->vis_rows;
                int rel = my - w->y;
                int th = w->h - ME_MODEL_H;
                w->top_row = (rel * max_top) / (th > 1 ? th : 1);
                if (w->top_row < 0) w->top_row = 0;
                if (w->top_row > max_top) w->top_row = max_top;
                return;
            }
            int row = w->top_row + (my - w->y) / ME_CHAR_H;
            int col = w->left_col + (mx - (gw + 4)) / ME_CHAR_W;
            if (row < 0) row = 0;
            if (row >= w->buf->line_count) row = w->buf->line_count - 1;
            me_line_t *ln = me_buf_line_at(w->buf, row);
            if (col < 0) col = 0;
            if (ln && col > ln->len) col = ln->len;
            w->dot_row = row; w->dot_line = ln; w->dot_col = col;
            if (set_mark) { w->mark_row = row; w->mark_line = ln; w->mark_col = col; w->mark_set = 1; }
            me_win_sync_to_buf(w);
            return;
        }
    }
}

static void handle_mouse_down(me_ed_t *ed, int mx, int my) {
    if (ed->overlay) { ed->overlay = 0; ed->dirty = 1; return; }
    if (ed->picker_active) {
        int ow = g_w - 160; if (ow > 580) ow = 580; if (ow < 300) ow = 300;
        int oh = g_h - 100; if (oh > 420) oh = 420; if (oh < 200) oh = 200;
        int ox = (g_w - ow) / 2, oy = (g_h - oh) / 2;
        if (mx < ox || mx >= ox + ow || my < oy || my >= oy + oh) {
            ed->picker_active = 0;
        } else if (my >= oy + 28) {
            int idx = ed->picker_scroll + (my - (oy + 28)) / 18;
            if (idx >= 0 && idx < ed->picker_count) {
                ed->picker_sel = idx;
                me_picker_activate(ed);
            }
        }
        ed->dirty = 1;
        return;
    }
    if (my < ME_TAB_H) {
        int tx = 2;
        for (int i = 0; i < ed->nbufs && tx < g_w - 40; i++) {
            me_buf_t *b = ed->bufs[i];
            char lbl[36];
            snprintf(lbl, sizeof(lbl), "%s%s", b->name, b->modified ? "*" : "");
            int tw = (int)strlen(lbl) * ME_CHAR_W + 16;
            if (tw > 160) tw = 160;
            if (mx >= tx && mx < tx + tw) { me_win_switch_buf(ed, b); ed->dirty = 1; return; }
            tx += tw + 2;
        }
        return;
    }
    if (my < g_h - ME_MINI_H) {
        place_cursor_from_mouse(ed, mx, my, 0);
        g_mouse_drag = 1;
        ed->dirty = 1;
    }
}

/* ==================== ANSI/VT100 Terminal Fallback (-nw) ==================== */
static int run_cli_mode(me_ed_t *ed) {
    struct termios oldt, rawt;
    int tty = isatty(STDIN_FILENO);
    if (tty && tcgetattr(STDIN_FILENO, &oldt) == 0) {
        rawt = oldt;
        rawt.c_lflag &= (tcflag_t)~(ICANON | ECHO | ISIG);
        rawt.c_iflag &= (tcflag_t)~(IXON | ICRNL);
        tcsetattr(STDIN_FILENO, TCSANOW, &rawt);
    }
    ed->wins[0].vis_rows = 22;
    ed->wins[0].vis_cols = 78;
    while (ed->running) {
        me_win_t *w = me_cur_win(ed);
        me_win_ensure_visible(w);
        printf("\x1b[H\x1b[2J");
        me_line_t *ln = me_buf_line_at(w->buf, w->top_row);
        for (int r = 0; r < 22; r++) {
            if (ln) { printf("%.*s", 78, ln->text); ln = ln->next; }
            printf("\x1b[K\r\n");
        }
        printf("\x1b[7m=%c= MEmacs 4.0 == %s == L:%d/%d C:%d ==\x1b[0m\x1b[K\r\n%s\x1b[K",
               w->buf->modified ? '*' : '=', w->buf->name, w->dot_row + 1, w->buf->line_count,
               w->dot_col + 1, ed->prompt_kind ? ed->prompt_buf : ed->status_msg);
        fflush(stdout);
        unsigned char c = 0;
        if (read(STDIN_FILENO, &c, 1) != 1) break;
        if (c == 27) {
            unsigned char s[2];
            if (read(STDIN_FILENO, s, 1) == 1 && s[0] == '[' && read(STDIN_FILENO, s + 1, 1) == 1) {
                if (s[1] == 'A') me_handle_key(ed, ME_KEY_UP);
                else if (s[1] == 'B') me_handle_key(ed, ME_KEY_DOWN);
                else if (s[1] == 'C') me_handle_key(ed, ME_KEY_RIGHT);
                else if (s[1] == 'D') me_handle_key(ed, ME_KEY_LEFT);
                continue;
            }
        }
        me_handle_key(ed, (int)c);
    }
    if (tty) tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    printf("\x1b[2J\x1b[H");
    return 0;
}

int main(int argc, char **argv) {
    int cli_mode = 0, init_line = 0, hold_ms = 0;
    const char *open_path = NULL;
    const char *rexx_cmds[16];
    int n_rexx_cmds = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) return me_run_self_test();
        if (strcmp(argv[i], "--version") == 0) { puts(MEMACS_VERSION); return 0; }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("%s\nUsage: memacs [options] [file]\n"
                   "  -nw, --cli       Terminal (VT100) mode\n"
                   "  +N, --line N     Jump to line N\n"
                   "  --rexx-cmd CMD   Run ARexx command on startup (repeatable)\n"
                   "  --hold-ms N      Auto-close GUI after N ms\n"
                   "  --self-test      Run built-in unit tests\n", MEMACS_VERSION);
            return 0;
        }
        if (strcmp(argv[i], "-nw") == 0 || strcmp(argv[i], "--cli") == 0) cli_mode = 1;
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--rexx-cmd") == 0 && i + 1 < argc) {
            if (n_rexx_cmds < 16) rexx_cmds[n_rexx_cmds++] = argv[++i];
            else i++;
        }
        else if (strcmp(argv[i], "--line") == 0 && i + 1 < argc) init_line = atoi(argv[++i]);
        else if (argv[i][0] == '+' && argv[i][1]) init_line = atoi(argv[i] + 1);
        else if (!open_path) open_path = argv[i];
    }

    me_ed_t ed;
    me_ed_init(&ed);
    if (open_path && open_path[0]) {
        cmd_open_file_direct(&ed, open_path);
        if (init_line > 0) {
            char gbuf[32];
            snprintf(gbuf, sizeof(gbuf), "GOTO %d", init_line);
            char res[64];
            me_handle_rexx_cmd(&ed, gbuf, res, sizeof(res));
        }
    } else {
        const char *welcome =
            "/* Welcome to MicroEMACS 4.0 (MEmacs) for AmI x64 v0.7 */\n"
            "/* Use the top pull-down menus, GlowIcon toolbar, or classic keybindings! */\n"
            "\n"
            "#include <stdio.h>\n"
            "\n"
            "int main(void) {\n"
            "    printf(\"Hello from MicroEMACS on MC68060!\\n\");\n"
            "    return 0;\n"
            "}\n";
        me_buf_t *b = me_cur_buf(&ed);
        me_buf_load_from_mem(b, welcome, (int)strlen(welcome));
        b->lang = ME_LANG_C;
        b->modes |= MD_CMODE;
        b->modified = 0;
        me_win_sync_from_buf(me_cur_win(&ed));
    }

    if (cli_mode) {
        int rc = run_cli_mode(&ed);
        me_ed_free(&ed);
        return rc;
    }

    if (ensure_fb(ME_INIT_W, ME_INIT_H - ME_CHROME_H) != 0) {
        me_ed_free(&ed);
        return 1;
    }
    int win = amiga_wb_win_open("MicroEMACS 4.0 (MEmacs)", ME_INIT_W, ME_INIT_H, AMIGA_WB_WIN_MENU);
    if (win < 0) {
        int rc = run_cli_mode(&ed);
        me_ed_free(&ed);
        free(g_fb);
        return rc;
    }

    setup_chrome(win);
    char rx_name[32] = {0};
    int rx_h = amiga_rexx_port_open("MEMACS", rx_name, sizeof(rx_name));
    for (int i = 0; i < n_rexx_cmds && ed.running; i++) {
        char rx_res[256];
        rx_res[0] = '\0';
        int rrc = me_handle_rexx_cmd(&ed, rexx_cmds[i], rx_res, sizeof(rx_res));
        printf("[MEMACS-RX] %s => rc=%d res=%s\n", rexx_cmds[i], rrc, rx_res);
        ed.dirty = 1;
    }
    render_gui(win, &ed);
    printf("[MEMACS-READY] port=%s buf=%s lines=%d cmds=%d\n",
           rx_h >= 0 ? rx_name : "none", me_cur_buf(&ed)->name, me_cur_buf(&ed)->line_count, g_me_cmd_count);
    fflush(stdout);

    uint32_t t0 = now_ms();
    while (ed.running) {
        if (hold_ms > 0 && (int)(now_ms() - t0) >= hold_ms) break;
        if (rx_h >= 0) {
            char rx_cmd[512], rx_res[256];
            int mid = amiga_rexx_port_poll(rx_h, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                int rrc = me_handle_rexx_cmd(&ed, rx_cmd, rx_res, sizeof(rx_res));
                amiga_rexx_port_reply(rx_h, mid, rrc, rx_res);
                ed.dirty = 1;
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 30) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                ed.running = 0;
            } else if (ev.type == AMIGA_WB_EV_RESIZE) {
                if (ev.w >= 320 && ev.h >= 200 && ((int)ev.w != g_w || (int)ev.h != g_h)) {
                    ensure_fb((int)ev.w, (int)ev.h);
                    ed.dirty = 1;
                }
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                handle_toolbar(win, &ed, (uint16_t)ev.code);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                handle_menu(win, &ed, (int)(ev.code & 0x1FU), (int)((ev.code >> 5) & 0x3FU));
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                handle_mouse_down(&ed, ev.x, ev.y);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_MOVE && g_mouse_drag) {
                place_cursor_from_mouse(&ed, ev.x, ev.y, !me_cur_win(&ed)->mark_set);
                ed.dirty = 1;
            } else if (ev.type == AMIGA_WB_EV_MOUSE_UP) {
                g_mouse_drag = 0;
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                int k = (int)(ev.code & 0xFFU);
                if (ev.qual & (Q_LALT | Q_RALT)) k = ME_KEY_META(k);
                else if ((ev.qual & Q_CTRL) && k >= 'a' && k <= 'z') k = ME_KEY_CTRL(k);
                me_handle_key(&ed, k);
                ed.dirty = 1;
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                int k = 0;
                switch (ev.code) {
                    case 0x4C: k = ME_KEY_UP; break;
                    case 0x4D: k = ME_KEY_DOWN; break;
                    case 0x4E: k = ME_KEY_RIGHT; break;
                    case 0x4F: k = ME_KEY_LEFT; break;
                    case 0x46: k = ME_KEY_DEL; break;
                    case 0x41: k = ME_KEY_BS; break;
                    case 0x5F: k = ME_KEY_F(1); break;
                    default:
                        if (ev.code >= 0x50 && ev.code <= 0x59) k = ME_KEY_F((int)(ev.code - 0x4F));
                        break;
                }
                if (k) { me_handle_key(&ed, k); ed.dirty = 1; }
            }
        }
        if (ed.dirty) render_gui(win, &ed);
    }

    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    amiga_wb_win_close(win);
    me_ed_free(&ed);
    free(g_fb);
    return 0;
}
